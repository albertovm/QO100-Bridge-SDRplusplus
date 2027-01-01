#include "engine.hpp"
#include "log.hpp"
#include "iio.h"
#include "tx_dsp.h"
#include "audio_capture_ring.hpp"
#include <portaudio.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <ctime>
#include <vector>

// Metering only. The raw right-channel peak still controls the TX gate.
class PeakHold {
    using Clock=std::chrono::steady_clock;
    float value=-100.0f;
    Clock::time_point last{}, holdUntil{};
public:
    float update(float peak, Clock::time_point now) {
        float db=peak>0.00001f ? std::max(-100.0f,20.0f*std::log10(peak)) : -100.0f;
        if(db>=value) {
            value=db;
            holdUntil=now+std::chrono::seconds(1);
        } else if(now>holdUntil) {
            auto from=std::max(last,holdUntil);
            float seconds=std::chrono::duration<float>(now-from).count();
            value=std::max(db,value-18.0f*seconds);
            if(value<=db) holdUntil=now+std::chrono::seconds(1);
        }
        last=now;
        return value;
    }
};

static int captureCallback(const void* input,void*,unsigned long frames,
                           const PaStreamCallbackTimeInfo*,PaStreamCallbackFlags,void* context) {
    static_cast<AudioCaptureRing*>(context)->push(static_cast<const float*>(input),frames);
    return paContinue;
}

// A separate IIO control connection keeps RF shutdown independent of a
// potentially blocking streaming push. Buffer cancellation is thread-safe in
// libiio. The mutex protects the buffer lifetime and control connection.
class PttGuard {
    CatState& state;
    std::atomic<bool>& stopping;
    iio_context* ctx=nullptr;
    iio_channel* lo=nullptr;
    iio_buffer* buffer=nullptr;
    std::mutex gate;
    std::thread watcher;
    bool running=false, rfOn=false;
    int64_t hz=0;
    uint64_t epoch=0;
    std::string stopReason;
    std::chrono::steady_clock::time_point deadline;
    bool powerDown() { return lo && iio_channel_attr_write_bool(lo,"powerdown",true)>=0; }
    void watch() {
        while(true) {
            {
                std::lock_guard<std::mutex> lock(gate);
                if(!running) return;
                if(rfOn && (stopping.load() || !state.ptt.load() || state.pttEpoch.load()!=epoch ||
                            state.frequency.load()!=hz || std::chrono::steady_clock::now()>=deadline)) {
                    auto begin=std::chrono::steady_clock::now();
                    if(stopping.load()) stopReason="Module stopped";
                    else if(!state.ptt.load() || state.pttEpoch.load()!=epoch) stopReason="PTT OFF";
                    else if(state.frequency.load()!=hz) stopReason="TX frequency changed";
                    else stopReason="TX time limit";
                    tripped=true;
                    if(buffer) iio_buffer_cancel(buffer);
                    bool ok=powerDown();
                    if(ok) rfOn=false;
                    auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now()-begin).count();
                    bridgeLog("PTT guard: "+stopReason+"; powerdown "+(ok ? "acknowledged" : "FAILED")+
                              " ("+std::to_string(ms)+" ms)");
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
public:
    std::atomic<bool> tripped{false};
    PttGuard(CatState& s,std::atomic<bool>& stop) : state(s),stopping(stop) {}
    ~PttGuard() { shutdown(); }
    bool init(const std::string& address) {
        ctx=iio_create_context_from_uri(("ip:"+address).c_str());
        if(!ctx) return false;
        iio_context_set_timeout(ctx,300);
        auto* phy=iio_context_find_device(ctx,"ad9361-phy");
        lo=phy ? iio_device_find_channel(phy,"altvoltage1",true) : nullptr;
        if(!powerDown()) return false;
        running=true;
        watcher=std::thread(&PttGuard::watch,this);
        return true;
    }
    bool enable(iio_buffer* b,int64_t f) {
        std::lock_guard<std::mutex> lock(gate);
        if(!lo || !b || stopping.load() || !state.ptt.load() || state.frequency.load()!=f) return false;
        buffer=b;hz=f;epoch=state.pttEpoch.load();tripped=false;
        deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
        if(iio_channel_attr_write_bool(lo,"powerdown",false)<0) {
            // A failed reply does not prove that the hardware stayed off.
            rfOn=true;
            if(powerDown()) rfOn=false;
            buffer=nullptr;return false;
        }
        rfOn=true;
        return true;
    }
    std::string reason() {
        std::lock_guard<std::mutex> lock(gate);
        return stopReason;
    }
    bool disable() {
        std::lock_guard<std::mutex> lock(gate);
        bool ok=!rfOn || powerDown();
        if(ok) rfOn=false;
        buffer=nullptr;
        return ok;
    }
    bool shutdown() {
        {std::lock_guard<std::mutex> lock(gate); running=false;}
        if(watcher.joinable()) watcher.join();
        bool ok=!lo || powerDown();
        if(!ok) bridgeLog("WARNING: TX powerdown unconfirmed");
        buffer=nullptr;rfOn=false;lo=nullptr;
        if(ctx) {iio_context_destroy(ctx);ctx=nullptr;}
        return ok;
    }
};

void TxEngine::setStatus(std::string s) {
    std::lock_guard<std::mutex> l(mutex); message=std::move(s); bridgeLog("TX: "+message);
}
std::string TxEngine::status() { std::lock_guard<std::mutex> l(mutex); return message; }
std::string TxEngine::lastEvent() { std::lock_guard<std::mutex> l(mutex); return event; }
void TxEngine::setEvent(const std::string& reason) {
    std::time_t now=std::time(nullptr); std::tm local{}; localtime_r(&now,&local);
    char stamp[16]{}; std::strftime(stamp,sizeof(stamp),"%H:%M:%S",&local);
    {std::lock_guard<std::mutex> l(mutex); event=std::string(stamp)+" · "+reason;}
    bridgeLog("TX event: "+reason);
}
bool TxEngine::start(std::string address, std::string device, std::function<std::string()> sourceIp, int txPort) {
    if(worker.joinable()) return false;
    state.releasePtt(); state.armed=false; stopping=false;
    setStatus("Connecting");
    worker=std::thread(&TxEngine::run,this,std::move(address),std::move(device),std::move(sourceIp),txPort); return true;
}
void TxEngine::stop() {
    requestStop();
    if(worker.joinable()) worker.join();
    transmitting=false; setStatus("Disarmed");
}
void TxEngine::run(std::string address, std::string device, std::function<std::string()> sourceIp, int txPort) {
    iio_context* ctx=nullptr; iio_channel* lo=nullptr; iio_channel* g0=nullptr; iio_channel* g1=nullptr;
    iio_channel* tx[4]{}; iio_buffer* buf=nullptr; PaStream* audio=nullptr;
    bool pa=false, haveGains=false; double old0=-10,old1=-10;
    AudioCaptureRing capture;
    auto fail=[this](const char* s){setStatus(s);setEvent(s);state.armed=false;state.releasePtt();};
    PttGuard guard(state,stopping);
    auto gain=[](iio_channel* c,double v){return c && iio_channel_attr_write_double(c,"hardwaregain",v)>=0;};
    do {
        if(address.empty() || sourceIp()!=address) {fail("Pluto Source not selected");break;}
        if(Pa_Initialize()!=paNoError) {fail("Audio initialization failed");break;} pa=true;
        int dev=-1;
        for(int i=0;i<Pa_GetDeviceCount();++i) {
            auto* d=Pa_GetDeviceInfo(i);
            if(d && device==d->name && d->maxInputChannels>=2) {dev=i;break;}
        }
        if(dev<0) {fail("Stereo input device not found");break;}
        errno=0;
        ctx=iio_create_context_from_uri(("ip:"+address).c_str());
        if(!ctx) {
            int e=errno;
            bridgeLog("IIO ip:"+address+" failed: errno="+std::to_string(e)+" ("+strerror(e)+")");
            fail("PlutoSky connection failed");break;
        }
        iio_context_set_timeout(ctx,2000);
        auto* phy=iio_context_find_device(ctx,"ad9361-phy");
        auto* dac=iio_context_find_device(ctx,"cf-ad9361-dds-core-lpc");
        if(!phy || !dac) {fail("TX devices missing");break;}
        lo=iio_device_find_channel(phy,"altvoltage1",true);
        g0=iio_device_find_channel(phy,"voltage0",true);
        g1=iio_device_find_channel(phy,"voltage1",true);
        if(!lo || !g0 || !g1 || !guard.init(address)) {fail("Cannot confirm TX powerdown");break;}
        for(int i=0;i<4;i++) {char n[20];snprintf(n,sizeof(n),"voltage%d",i);tx[i]=iio_device_find_channel(dac,n,true);}
        if(!tx[0]||!tx[1]||!tx[2]||!tx[3]) {fail("TX channels missing");break;}
        long long rate=0;
        if(iio_channel_attr_read_longlong(g1,"sampling_frequency",&rate)<0 || rate<1000000 || rate>10000000) {fail("Invalid TX sample rate");break;}
        haveGains=iio_channel_attr_read_double(g0,"hardwaregain",&old0)>=0 &&
                  iio_channel_attr_read_double(g1,"hardwaregain",&old1)>=0;
        if(!haveGains) {fail("Cannot read TX gains");break;}
        PaStreamParameters in{};in.device=dev;in.channelCount=2;in.sampleFormat=paFloat32;
        in.suggestedLatency=Pa_GetDeviceInfo(dev)->defaultLowInputLatency;
        if(Pa_OpenStream(&audio,&in,nullptr,48000,192,paNoFlag,captureCallback,&capture)!=paNoError ||
           Pa_StartStream(audio)!=paNoError) {fail("Cannot open stereo audio input");break;}
        QDsp dsp; qinit(&dsp);
        const size_t count=(size_t)llround(rate*192.0/48000.0);
        std::vector<float> samples(384);
        PeakHold leftMeter,rightMeter;
        bool blocked=false; int64_t activeHz=0;
        int silentBlocks=0;
        std::chrono::steady_clock::time_point started;
        state.armed=true;setStatus("Armed · waiting for CAT PTT");
        auto nextSourceCheck=std::chrono::steady_clock::now();
        auto lastAudio=nextSourceCheck;
        while(!stopping) {
            if(std::chrono::steady_clock::now()>=nextSourceCheck) {
                if(sourceIp()!=address) {fail("Pluto Source changed; disarmed");break;}
                nextSourceCheck=std::chrono::steady_clock::now()+std::chrono::milliseconds(100);
            }
            // Never block in Pa_ReadStream. The worker must observe stop
            // even if Core Audio stops delivering samples.
            if(!capture.pop(samples.data(),192)) {
                if(std::chrono::steady_clock::now()-lastAudio>std::chrono::seconds(2)) {
                    fail("Audio input stalled");break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            lastAudio=std::chrono::steady_clock::now();
            bool on=state.ptt.load(); int64_t f=state.frequency.load();
            float peak=0, left=0;
            for(int i=0;i<192;i++) {
                left=std::max(left,std::fabs(samples[2*i]));
                peak=std::max(peak,std::fabs(samples[2*i+1]));
            }
            auto meterTime=std::chrono::steady_clock::now();
            leftPeakDb.store(leftMeter.update(left,meterTime));
            rightPeakDb.store(rightMeter.update(peak,meterTime));
            silentBlocks=peak>0.001f ? 0 : std::min(silentBlocks+1,1000);
            if(!on) blocked=false;
            bool timeout=transmitting && std::chrono::steady_clock::now()-started>std::chrono::seconds(20);
            if(transmitting && (!on || f!=activeHz || timeout || silentBlocks>125 || guard.tripped.load())) {
                if(timeout || f!=activeHz || silentBlocks>125 || (guard.tripped.load() && on)) blocked=true;
                std::string reason=guard.tripped.load() ? guard.reason() :
                    !on ? "PTT OFF" : f!=activeHz ? "TX frequency changed" :
                    timeout ? "TX time limit" : "TX audio silence";
                setEvent(reason);
                if(!guard.disable()) {fail("WARNING: TX powerdown unconfirmed");break;}
                iio_buffer_destroy(buf);buf=nullptr;
                for(auto* c:tx) iio_channel_disable(c);
                gain(g0,old0);gain(g1,old1);
                transmitting=false;setStatus("Armed · waiting for CAT PTT");
            }
            bool starting=false;
            if(on && !transmitting && !blocked && peak>0.001f) {
                if(f<2400040000LL || f>2400077000LL) {
                    blocked=true;setEvent("TX frequency outside allowed range");continue;
                }
                float selectedGain=std::clamp(gainDb.load(),-89.75f,0.0f);
                if(!(txPort==1 ? gain(g1,-89.75) && gain(g0,selectedGain) : gain(g0,-89.75) && gain(g1,selectedGain)) ||
                   iio_channel_attr_write_longlong(lo,"frequency",f)<0) {fail("TX configuration failed");break;}
                for(auto* c:tx) iio_channel_enable(c);
                buf=iio_device_create_buffer(dac,count,false);
                if(!buf) {fail("TX buffer failed");break;}
                // Fill and submit the first block while the LO is still down.
                qinit(&dsp);activeHz=f;starting=true;
            }
            if(!transmitting && !starting) continue;
            float mono[192]; double iv[192],qv[192];
            for(int i=0;i<192;i++) mono[i]=samples[2*i+1]; // exclusively right
            qaudio(&dsp,mono,192,iv,qv);
            char* p[4];for(int j=0;j<4;j++) p[j]=(char*)iio_buffer_first(buf,tx[j]);
            ptrdiff_t step=iio_buffer_step(buf);
            if(step<=0 || !p[0] || !p[1] || !p[2] || !p[3]) {fail("Invalid IIO buffer");break;}
            int pushed=0;
            for(size_t n=0;n<count;n++) {
                double pos=(double)n*192/count;int a=(int)pos;
                while(pushed<=a && pushed<192) {qpush(&dsp,iv[pushed],qv[pushed]);pushed++;}
                double i,q;qinterp(&dsp,pos-a,&i,&q);
                double m=hypot(i,q);if(m>0.95) {i*=0.95/m;q*=0.95/m;}
                int16_t z=0,si=(int16_t)(i*32767),sq=(int16_t)(q*32767);
                if(txPort==1) {
                    memcpy(p[0]+n*step,&si,2);memcpy(p[1]+n*step,&sq,2);
                    memcpy(p[2]+n*step,&z,2);memcpy(p[3]+n*step,&z,2);
                } else {
                    memcpy(p[0]+n*step,&z,2);memcpy(p[1]+n*step,&z,2);
                    memcpy(p[2]+n*step,&si,2);memcpy(p[3]+n*step,&sq,2);
                }
            }
            while(pushed<192) {qpush(&dsp,iv[pushed],qv[pushed]);pushed++;}
            if(iio_buffer_push(buf)<0) {
                if(starting) {fail("Initial IIO TX push failed; disarmed");break;}
                if(guard.tripped.load()) {
                    setEvent(guard.reason());
                    if(!guard.disable()) {fail("WARNING: TX powerdown unconfirmed");break;}
                    iio_buffer_destroy(buf);buf=nullptr;
                    for(auto* c:tx) iio_channel_disable(c);
                    gain(g0,old0);gain(g1,old1);
                    transmitting=false;blocked=state.ptt.load();
                    setStatus("Armed · waiting for CAT PTT");
                    continue;
                }
                fail("IIO TX push failed; disarmed");break;
            }
            if(starting) {
                if(!guard.enable(buf,f)) {
                    fail("TX enable cancelled or failed; disarmed");break;
                }
                started=std::chrono::steady_clock::now();
                transmitting=true;setStatus(txPort==1 ? "Transmitting on TX1" : "Transmitting on TX2");
            }
        }
    } while(false);
    state.armed=false;state.releasePtt();
    leftPeakDb=-100;rightPeakDb=-100;
    bool powerdownConfirmed=guard.shutdown();
    if(!powerdownConfirmed) {
        setStatus("WARNING: TX powerdown unconfirmed");
        setEvent("WARNING: TX powerdown unconfirmed");
    }
    if(buf) iio_buffer_destroy(buf);
    if(haveGains && powerdownConfirmed) {gain(g0,old0);gain(g1,old1);}
    transmitting=false;
    if(audio) {Pa_AbortStream(audio);Pa_CloseStream(audio);}
    if(ctx) iio_context_destroy(ctx);
    if(pa) Pa_Terminate();
}
