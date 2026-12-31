#include "engine.hpp"
#include "log.hpp"
#include "iio.h"
#include "tx_dsp.h"
#include <portaudio.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

void TxEngine::setStatus(std::string s) {
    std::lock_guard<std::mutex> l(mutex); message=std::move(s); bridgeLog("TX: "+message);
}
std::string TxEngine::status() { std::lock_guard<std::mutex> l(mutex); return message; }
bool TxEngine::start(std::string address, std::string device) {
    if(worker.joinable()) return false;
    state.ptt=false; state.armed=false; stopping=false;
    setStatus("Connecting");
    worker=std::thread(&TxEngine::run,this,std::move(address),std::move(device)); return true;
}
void TxEngine::stop() {
    state.armed=false; state.ptt=false; stopping=true;
    if(worker.joinable()) worker.join();
    transmitting=false; setStatus("Disarmed");
}
void TxEngine::run(std::string address, std::string device) {
    iio_context* ctx=nullptr; iio_channel* lo=nullptr; iio_channel* g0=nullptr; iio_channel* g1=nullptr;
    iio_channel* tx[4]{}; iio_buffer* buf=nullptr; PaStream* audio=nullptr;
    bool pa=false, haveGains=false; double old0=-10,old1=-10;
    auto fail=[this](const char* s){setStatus(s);state.armed=false;state.ptt=false;};
    auto power=[&](bool down){return lo && iio_channel_attr_write_bool(lo,"powerdown",down)>=0;};
    auto gain=[](iio_channel* c,double v){return c && iio_channel_attr_write_double(c,"hardwaregain",v)>=0;};
    do {
        if(Pa_Initialize()!=paNoError) {fail("Audio initialization failed");break;} pa=true;
        int dev=-1;
        for(int i=0;i<Pa_GetDeviceCount();++i) {
            auto* d=Pa_GetDeviceInfo(i);
            if(d && device==d->name && d->maxInputChannels>=2) {dev=i;break;}
        }
        if(dev<0) {fail("Stereo input device not found");break;}
        ctx=iio_create_context_from_uri(("ip:"+address).c_str());
        if(!ctx) {fail("PlutoSky connection failed");break;}
        iio_context_set_timeout(ctx,2000);
        auto* phy=iio_context_find_device(ctx,"ad9361-phy");
        auto* dac=iio_context_find_device(ctx,"cf-ad9361-dds-core-lpc");
        if(!phy || !dac) {fail("TX devices missing");break;}
        lo=iio_device_find_channel(phy,"altvoltage1",true);
        g0=iio_device_find_channel(phy,"voltage0",true);
        g1=iio_device_find_channel(phy,"voltage1",true);
        if(!lo || !g0 || !g1 || !power(true)) {fail("Cannot confirm TX powerdown");break;}
        for(int i=0;i<4;i++) {char n[20];snprintf(n,sizeof(n),"voltage%d",i);tx[i]=iio_device_find_channel(dac,n,true);}
        if(!tx[0]||!tx[1]||!tx[2]||!tx[3]) {fail("TX channels missing");break;}
        long long rate=0;
        if(iio_channel_attr_read_longlong(g1,"sampling_frequency",&rate)<0 || rate<1000000 || rate>10000000) {fail("Invalid TX sample rate");break;}
        haveGains=iio_channel_attr_read_double(g0,"hardwaregain",&old0)>=0 &&
                  iio_channel_attr_read_double(g1,"hardwaregain",&old1)>=0;
        if(!haveGains) {fail("Cannot read TX gains");break;}
        PaStreamParameters in{};in.device=dev;in.channelCount=2;in.sampleFormat=paFloat32;
        in.suggestedLatency=Pa_GetDeviceInfo(dev)->defaultLowInputLatency;
        if(Pa_OpenStream(&audio,&in,nullptr,48000,192,paNoFlag,nullptr,nullptr)!=paNoError ||
           Pa_StartStream(audio)!=paNoError) {fail("Cannot open stereo audio input");break;}
        QDsp dsp; qinit(&dsp);
        const size_t count=(size_t)llround(rate*192.0/48000.0);
        std::vector<float> samples(384);
        bool blocked=false; int64_t activeHz=0;
        int silentBlocks=0;
        std::chrono::steady_clock::time_point started;
        state.armed=true;setStatus("Armed · waiting for CAT PTT");
        while(!stopping) {
            auto e=Pa_ReadStream(audio,samples.data(),192);
            if(e!=paNoError && e!=paInputOverflowed) {fail("Audio stream failed");break;}
            bool on=state.ptt.load(); int64_t f=state.frequency.load();
            float peak=0;
            for(int i=0;i<192;i++) peak=std::max(peak,std::fabs(samples[2*i+1]));
            silentBlocks=peak>0.001f ? 0 : std::min(silentBlocks+1,1000);
            if(!on) blocked=false;
            bool timeout=transmitting && std::chrono::steady_clock::now()-started>std::chrono::seconds(20);
            if(transmitting && (!on || f!=activeHz || timeout || silentBlocks>125)) {
                if(timeout || f!=activeHz || silentBlocks>125) blocked=true;
                if(!power(true)) {fail("WARNING: TX powerdown unconfirmed");break;}
                iio_buffer_destroy(buf);buf=nullptr;
                for(auto* c:tx) iio_channel_disable(c);
                gain(g0,old0);gain(g1,old1);
                transmitting=false;setStatus("Armed · waiting for CAT PTT");
            }
            if(on && !transmitting && !blocked && peak>0.001f) {
                if(f<2400040000LL || f>2400077000LL) {blocked=true;continue;}
                if(!power(true) || !gain(g0,-89.75) || !gain(g1,0) ||
                   iio_channel_attr_write_longlong(lo,"frequency",f)<0) {fail("TX configuration failed");break;}
                for(auto* c:tx) iio_channel_enable(c);
                buf=iio_device_create_buffer(dac,count,false);
                if(!buf || !power(false)) {fail("TX buffer/power failed");break;}
                qinit(&dsp);activeHz=f;started=std::chrono::steady_clock::now();
                transmitting=true;setStatus("Transmitting on TX2");
            }
            if(!transmitting) continue;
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
                memcpy(p[0]+n*step,&z,2);memcpy(p[1]+n*step,&z,2);
                memcpy(p[2]+n*step,&si,2);memcpy(p[3]+n*step,&sq,2);
            }
            while(pushed<192) {qpush(&dsp,iv[pushed],qv[pushed]);pushed++;}
            if(iio_buffer_push(buf)<0) {fail("IIO TX push failed; disarmed");break;}
        }
    } while(false);
    state.armed=false;state.ptt=false;
    if(lo && !power(true)) setStatus("WARNING: TX powerdown unconfirmed");
    if(buf) iio_buffer_destroy(buf);
    if(haveGains) {gain(g0,old0);gain(g1,old1);}
    transmitting=false;
    if(audio) {Pa_AbortStream(audio);Pa_CloseStream(audio);}
    if(ctx) iio_context_destroy(ctx);
    if(pa) Pa_Terminate();
}
