#include "cat.hpp"
#include "engine.hpp"
#include "audio_capture_ring.hpp"
#include "log.hpp"
#include <module.h>
#include <core.h>
#include <config.h>
#include <gui/gui.h>
#include <gui/smgui.h>
#include <signal_path/signal_path.h>
#include <signal_path/sink.h>
#include <imgui.h>
#include <portaudio.h>
#include <atomic>
#include <algorithm>
#include <mutex>
#include <condition_variable>
#include <string>
#include <thread>
#include <vector>
#include <cstdio>
#include <cmath>
#include <chrono>
#include <fstream>
#include <regex>
#include <arpa/inet.h>
#include <string>

SDRPP_MOD_INFO{
    "qo100_bridge", "QO-100 PlutoSky TX2 bridge and stereo cable RX sink",
    "QO-100 Bridge contributors", 0, 1, 0, 1
};

static ConfigManager cfg;
static std::mutex deviceMutex;
static std::string cable="VB-Cable";
static std::string rxState="Stopped";
static std::string listenDevice;
static std::string listenState="Off";
static std::atomic<bool> listenEnabled{false};
static std::atomic<unsigned> listenRevision{0};
static std::atomic<uint64_t> radioSinkStops{0};
static std::condition_variable monitorWake;
static std::mutex monitorWaitMutex;
static std::string cableName() { std::lock_guard<std::mutex> l(deviceMutex); return cable; }
static void setCable(const std::string& s) { std::lock_guard<std::mutex> l(deviceMutex); cable=s; }
static void setRxState(const std::string& s) { std::lock_guard<std::mutex> l(deviceMutex); rxState=s; }
static std::string getRxState() { std::lock_guard<std::mutex> l(deviceMutex); return rxState; }

static int playbackCallback(const void*,void* output,unsigned long frames,
                            const PaStreamCallbackTimeInfo*,PaStreamCallbackFlags,void* context) {
    auto* dst=static_cast<float*>(output);
    size_t n=static_cast<AudioCaptureRing*>(context)->popAvailable(dst,frames);
    std::fill(dst+2*n,dst+2*frames,0.0f);
    return paContinue;
}

static std::string getListenDevice() {
    std::lock_guard<std::mutex> l(deviceMutex);
    return listenDevice;
}
static void setListenState(const std::string& state) {
    std::lock_guard<std::mutex> l(deviceMutex);
    listenState=state;
}
static std::string getListenState() {
    std::lock_guard<std::mutex> l(deviceMutex);
    return listenState;
}

static void configureListen(bool enabled,const std::string& device) {
    {
        std::lock_guard<std::mutex> l(deviceMutex);
        listenDevice=device;
        listenEnabled=enabled;
        listenRevision.fetch_add(1);
    }
    cfg.acquire();
    cfg.conf["listen_enabled"]=enabled;
    cfg.conf["listen_device"]=device;
    cfg.release(true);
}

class CableSink : public SinkManager::Sink {
    SinkManager::Stream* stream;
    bool radio;
    std::atomic<bool> started{false};
    std::atomic<dsp::stream<dsp::stereo_t>*> preVolume{nullptr};
    PaStream* audio=nullptr;
    std::thread thread;
    std::thread listenThread;
    AudioCaptureRing listenRing;
    std::atomic<bool> stopping{false};
    void runListen() {
        PaStream* output=nullptr;
        unsigned revision=~0u;
        while(!stopping.load()) {
            unsigned next=listenRevision.load();
            if(next!=revision) {
                if(output) {Pa_AbortStream(output);Pa_CloseStream(output);output=nullptr;}
                float discarded[512];
                while(listenRing.popAvailable(discarded,256)) {}
                revision=next;
                if(listenEnabled.load()) {
                    std::string name=getListenDevice();
                    int id=paNoDevice;
                    if(name.empty()) id=Pa_GetDefaultOutputDevice();
                    else for(int i=0;i<Pa_GetDeviceCount();i++) {
                        auto* d=Pa_GetDeviceInfo(i);
                        if(d && name==d->name && d->maxOutputChannels>=2) {id=i;break;}
                    }
                    auto* d=id==paNoDevice ? nullptr : Pa_GetDeviceInfo(id);
                    // Never send the monitor back into the digital cable.
                    if(d && d->maxOutputChannels>=2 && cableName()!=d->name) {
                        PaStreamParameters p{};p.device=id;p.channelCount=2;
                        p.sampleFormat=paFloat32;p.suggestedLatency=d->defaultLowOutputLatency;
                        if(Pa_OpenStream(&output,nullptr,&p,48000,256,paNoFlag,playbackCallback,&listenRing)!=paNoError)
                            output=nullptr;
                        else if(Pa_StartStream(output)!=paNoError) {Pa_CloseStream(output);output=nullptr;}
                    }
                    if(!output) {
                        setListenState("Unavailable or digital cable selected");
                        bridgeLog("Listen output unavailable or selected digital cable");
                    } else setListenState("Running");
                } else setListenState("Off");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        if(output) {Pa_AbortStream(output);Pa_CloseStream(output);}
        setListenState("Stopped");
    }
public:
    explicit CableSink(SinkManager::Stream* s,bool isRadio) : stream(s),radio(isRadio) { stream->setSampleRate(48000); }
    ~CableSink() override { stop(); }
    static SinkManager::Sink* create(SinkManager::Stream* s,std::string name,void*) { return new CableSink(s,name=="Radio"); }
    void start() override {
        if(thread.joinable()) return;
        started=true;stopping=false;stream->sinkOut->clearReadStop();
        if(radio) listenThread=std::thread([this] {runListen();});
        setRxState("Opening cable");
        thread=std::thread([this] {
            AudioCaptureRing playback;
            int id=-1;
            std::string name=cableName();
            for(int i=0;i<Pa_GetDeviceCount();i++) {
                auto* d=Pa_GetDeviceInfo(i);
                if(d && name==d->name && d->maxOutputChannels>=2) {id=i;break;}
            }
            if(id<0) {setRxState("Stereo cable not found");return;}
            PaStreamParameters out{};out.device=id;out.channelCount=2;out.sampleFormat=paFloat32;
            out.suggestedLatency=Pa_GetDeviceInfo(id)->defaultLowOutputLatency;
            if(Pa_OpenStream(&audio,nullptr,&out,48000,256,paNoFlag,playbackCallback,&playback)!=paNoError) {
                audio=nullptr;setRxState("Cannot open cable output at 48 kHz");return;
            }
            if(stopping || Pa_StartStream(audio)!=paNoError) {
                Pa_CloseStream(audio);audio=nullptr;setRxState("Cannot start cable output");return;
            }
            setRxState("Running · left channel");
            // Bind only after opening the device successfully. Drain both
            // branches so the SDR++ splitter cannot stall.
            auto* raw=stream->bindStream();
            raw->clearReadStop();
            preVolume.store(raw);
            if(stopping) raw->stopReader();
            std::vector<float> samples;
            std::vector<float> listenSamples;
            float gainDb=0.0f;
            while(!stopping) {
                int n=stream->sinkOut->read();
                if(n<0) break;
                int rawN=raw->read();
                if(rawN<0) {stream->sinkOut->flush();break;}
                int frames=std::min(n,rawN);
                if(radio && listenEnabled.load()) {
                    listenSamples.resize(2*frames);
                    for(int i=0;i<frames;i++) {
                        auto v=stream->sinkOut->readBuf[i];
                        listenSamples[2*i]=v.l;listenSamples[2*i+1]=v.r;
                    }
                    // Monitoring must never block the digital RX path.
                    listenRing.push(listenSamples.data(),frames);
                }
                const auto* input=raw->readBuf;
                samples.resize(2*frames);
                float peak=0.0f;
                for(int i=0;i<frames;i++) {
                    const auto v=input[i];
                    peak=std::max(peak,std::fabs((v.l+v.r)*0.5f));
                }
                float gain=1.0f;
                {
                    float peakDb=peak>0.000001f ? 20.0f*std::log10(peak) : -120.0f;
                    // Track slowly and freeze in silence. Limit each block to
                    // leave 6 dB of headroom at the cable output.
                    if(peakDb>-70.0f) {
                        float target=std::clamp(-20.0f-peakDb,-60.0f,24.0f);
                        float blend=1.0f-std::exp(-float(frames)/(48000.0f*1.5f));
                        gainDb+=blend*(target-gainDb);
                    }
                    float applied=std::min(gainDb,-6.0f-peakDb);
                    gain=std::pow(10.0f,applied/20.0f);
                }
                for(int i=0;i<frames;i++) {
                    const auto v=input[i];
                    samples[2*i]=(v.l+v.r)*0.5f*gain;
                    samples[2*i+1]=0;
                }
                stream->sinkOut->flush();
                raw->flush();
                size_t sent=0;
                auto progress=std::chrono::steady_clock::now();
                while(sent<(size_t)frames && !stopping) {
                    size_t written=playback.push(samples.data()+2*sent,frames-sent);
                    sent+=written;
                    if(written) progress=std::chrono::steady_clock::now();
                    else {
                        if(std::chrono::steady_clock::now()-progress>std::chrono::seconds(2)) {
                            setRxState("Audio output stalled");
                            bridgeLog("RX sink: audio output stalled");
                            break;
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    }
                }
                if(sent<(size_t)frames) break;
            }
            Pa_AbortStream(audio);Pa_CloseStream(audio);audio=nullptr;
        });
    }
    void stop() override {
        if(started.exchange(false) && radio) {
            radioSinkStops.fetch_add(1);
            monitorWake.notify_all();
        }
        stopping=true;
        bool hadWorker=thread.joinable();
        if(hadWorker) {
            stream->sinkOut->stopReader();
            if(auto* raw=preVolume.load()) raw->stopReader();
            thread.join();
        }
        if(listenThread.joinable()) listenThread.join();
        if(auto* raw=preVolume.exchange(nullptr)) stream->unbindStream(raw);
        // stopReader is used to wake our worker. Restore the shared SDR++
        // output before the next sink starts, and discard any pending block.
        if(hadWorker) {
            stream->sinkOut->flush();
            stream->sinkOut->clearReadStop();
        }
        setRxState("Stopped");
    }
    void menuHandler() override {
        ImGui::TextUnformatted("QO-100 RX: cable left channel");
        if(!radio) return;
        bool enabled=listenEnabled.load();
        if(ImGui::Checkbox("Listen to SDR audio",&enabled)) configureListen(enabled,getListenDevice());
        std::string selected=getListenDevice();
        const char* label=selected.empty() ? "Mac default" : selected.c_str();
        if(ImGui::BeginCombo("Listen output",label)) {
            if(ImGui::Selectable("Mac default",selected.empty())) configureListen(enabled,"");
            for(int i=0;i<Pa_GetDeviceCount();i++) {
                auto* d=Pa_GetDeviceInfo(i);
                if(!d || d->maxOutputChannels<2 || cableName()==d->name) continue;
                if(ImGui::Selectable(d->name,selected==d->name)) configureListen(enabled,d->name);
            }
            ImGui::EndCombo();
        }
        if(enabled) ImGui::Text("Listen: %s",getListenState().c_str());
    }
};

// Read the stock Pluto source's saved device description in the active
// SDR++ profile. No private symbols or changes to the source are required.
static std::string selectedPlutoIp() {
    core::configManager.acquire();
    bool selected=core::configManager.conf.value("source",std::string())=="PlutoSDR";
    core::configManager.release();
    if(!selected) return {};
    static std::mutex mutex;
    static std::string cached;
    static std::chrono::steady_clock::time_point checked{};
    std::lock_guard<std::mutex> lock(mutex);
    auto now=std::chrono::steady_clock::now();
    if(now-checked<std::chrono::milliseconds(250)) return cached;
    checked=now;
    cached.clear();
    std::ifstream file(core::args["root"].s()+"/plutosdr_source_config.json");
    if(!file) return {};
    auto conf=json::parse(file,nullptr,false);
    if(!conf.is_object() || !conf.contains("device") || !conf["device"].is_string()) return {};
    std::string device=conf["device"].get<std::string>();
    static const std::regex addressRgx(R"((^|[^0-9.])([0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3})([^0-9.]|$))");
    std::smatch match;
    in_addr parsed{};
    if(std::regex_search(device,match,addressRgx) &&
       inet_pton(AF_INET,match[2].str().c_str(),&parsed)==1)
        cached=match[2].str();
    return cached;
}

class BridgeModule : public ModuleManager::Instance {
    std::string name, error;
    std::string bindAddress="127.0.0.1";
    char bindBuf[64]{};
    int port=4533;
    int txPort=2;
    std::chrono::steady_clock::time_point nextMeterUpdate{};
    int displayRxDb=-100, displayTxDb=-100;
    float txGain=-30.0f;
    CatState catState;
    CatServer cat{catState};
    TxEngine tx{catState};
    bool enabled=true, initialized=false, registered=false;
    bool desiredRunning=true;
    std::atomic<bool> sinkStopped{false};
    std::atomic<bool> catRunning{false};
    std::atomic<bool> monitorStop{true};
    std::atomic<bool> monitorDone{true};
    std::thread monitor;
    std::atomic<bool> armRequested{false};
    void startMonitor() {
        if(monitor.joinable() || !catRunning) return;
        sinkStopped=false;monitorStop=false;monitorDone=false;
        std::string device=cableName();
        int selectedPort=txPort;
        auto sinkGeneration=radioSinkStops.load();
        monitor=std::thread([this,device,selectedPort,sinkGeneration] {
            std::string last;
            while(!monitorStop.load()) {
                if(radioSinkStops.load()!=sinkGeneration) {
                    bridgeLog("Stopping bridge: Radio sink changed or stopped");
                    sinkStopped=true;
                    tx.requestStop();
                    break;
                }
                std::string ip=selectedPlutoIp();
                if(ip!=last) {
                    tx.stop(); armRequested=false;
                    last=ip;
                    if(!ip.empty()) armRequested=tx.start(ip,device,selectedPlutoIp,selectedPort);
                }
                std::unique_lock<std::mutex> lock(monitorWaitMutex);
                monitorWake.wait_for(lock,std::chrono::milliseconds(100),[&] {
                    return monitorStop.load() || radioSinkStops.load()!=sinkGeneration;
                });
            }
            tx.requestStop();
            tx.stop(); armRequested=false;
            cat.stop();catRunning=false;monitorDone=true;
        });
    }
    void stopMonitor() {
        monitorStop=true;
        tx.requestStop();
        monitorWake.notify_all();
        if(monitor.joinable()) monitor.join();
    }
    std::vector<std::string> devices;
    bool streamHandlerBound=false;
    static void onStreamRegistered(std::string stream,void* ctx) {
        if(stream=="Radio") static_cast<BridgeModule*>(ctx)->selectRadioSink();
    }
    EventHandler<std::string> streamHandler{onStreamRegistered,this};
    void selectRadioSink() {
        auto streams=sigpath::sinkManager.getStreamNames();
        if(std::find(streams.begin(),streams.end(),"Radio")!=streams.end())
            sigpath::sinkManager.setStreamSink("Radio","QO100 RX Left");
    }
    void registerSink() {
        if(registered) return;
        SinkManager::SinkProvider p{};p.create=CableSink::create;p.ctx=this;
        sigpath::sinkManager.registerSinkProvider("QO100 RX Left",p);registered=true;
        if(!streamHandlerBound) {
            sigpath::sinkManager.onStreamRegistered.bindHandler(&streamHandler);
            streamHandlerBound=true;
        }
        selectRadioSink();
    }
    void unregisterSink() {
        if(streamHandlerBound) {
            sigpath::sinkManager.onStreamRegistered.unbindHandler(&streamHandler);
            streamHandlerBound=false;
        }
        if(registered) {sigpath::sinkManager.unregisterSinkProvider("QO100 RX Left");registered=false;}
    }
    void startCat() {
        if(!catRunning) {
            catRunning=cat.start(port,bindAddress);
            if(!catRunning) {error="CAT: "+cat.error();bridgeLog(error);}
            else {error.clear();bridgeLog("CAT listening on "+bindAddress+":"+std::to_string(port));startMonitor();}
        }
    }
    void save() {
        cfg.acquire();cfg.conf.erase("address");cfg.conf["device"]=cableName();
        cfg.conf["start_on_launch"]=desiredRunning;
        cfg.conf["tx_gain_db"]=txGain;cfg.conf["tx_port"]=txPort;cfg.conf["bind_address"]=bindAddress;cfg.conf["port"]=port;cfg.conf["frequency"]=catState.frequency.load();cfg.release(true);
    }
    static void draw(void* ctx) {static_cast<BridgeModule*>(ctx)->menu();}
    void menu() {
        // Reap a completed monitor only. Never join the TX worker from
        // the render thread while Stop is still being processed.
        if(monitor.joinable() && monitorDone.load()) {
            monitor.join();
            // Persist an automatic sink stop only while the UI is still
            // running. Shutdown must retain the previous user state.
            if(sinkStopped.exchange(false)) {desiredRunning=false;save();}
        }
        std::string address=selectedPlutoIp();
        ImGui::Text("Pluto Source: %s",address.empty() ? "not selected" : address.c_str());
        ImGui::Text("CAT %s:%d: %s",bindAddress.c_str(),port,catRunning ? "listening" : "stopped");
        ImGui::Text("Client: %s",catState.connected.load() ? "connected" : "none");
        ImGui::Text("Freq. TX: %.6f MHz",catState.frequency.load()/1000000.0);
        ImGui::Text("TX output: TX%d",txPort);
        bool gainDisabled=catState.ptt.load();
        if(gainDisabled) SmGui::BeginDisabled();
        SmGui::LeftLabel("Gain Pluto");
        SmGui::FillWidth();
        if(SmGui::SliderFloatWithSteps("##qo100_tx_gain",&txGain,-89.75f,0.0f,0.25f,SmGui::FMT_STR_FLOAT_DB_TWO_DECIMAL)) {
            tx.setGain(txGain);save();
        }
        if(gainDisabled) SmGui::EndDisabled();
        ImGui::Text("TX: %s",tx.status().c_str());
        ImGui::Text("RX left / TX right: %s",cableName().c_str());
        auto now=std::chrono::steady_clock::now();
        if(now>=nextMeterUpdate) {
            displayRxDb=(int)std::lround(tx.inputLeftDb());
            displayTxDb=(int)std::lround(tx.inputRightDb());
            nextMeterUpdate=now+std::chrono::milliseconds(250);
        }
        ImGui::TextUnformatted("RX auto gain: active");
        ImGui::Text("Cable input: RX left %d / TX right %d (dBFS)",displayRxDb,displayTxDb);
        ImGui::Text("RX sink: %s",getRxState().c_str());
        ImGui::TextWrapped("Last TX event: %s",tx.lastEvent().c_str());
        if(!catRunning) {
            if(monitor.joinable()) {
                ImGui::TextUnformatted("Stopping TX and audio...");
                return;
            }
            if(ImGui::BeginCombo("Stereo cable",cableName().c_str())) {
                for(const auto& d:devices) if(ImGui::Selectable(d.c_str(),d==cableName())) {setCable(d);save();}
                ImGui::EndCombo();
            }
        }
        ImGui::Separator();
        ImGui::TextUnformatted("CAT server");
        if(!catRunning) {
            const char* ports[]={"TX1","TX2"};
            int choice=txPort-1;
            if(ImGui::Combo("TX output",&choice,ports,2)) {txPort=choice+1;save();}
            if(ImGui::InputText("Listen IP",bindBuf,sizeof(bindBuf))) bindAddress=bindBuf;
            ImGui::InputInt("Listen port",&port);
            if(ImGui::Button("Start")) {
                if(port<1 || port>65535) error="CAT: invalid port (1-65535)";
                else {startCat();desiredRunning=catRunning.load();save();}
            }
        } else {
            if(bindAddress!="127.0.0.1") ImGui::TextWrapped("Warning: CAT has no authentication. Use only a trusted network.");
            if(ImGui::Button("Stop")) {
                monitorStop=true;
                tx.requestStop();
                monitorWake.notify_all();
                catRunning=false;error.clear();
                desiredRunning=false;save();
            }
        }
        if(!catRunning && bindAddress!="127.0.0.1")
            ImGui::TextWrapped("Warning: CAT has no authentication. Use only a trusted network.");
        ImGui::TextUnformatted("RX sink: select QO100 RX Left for the radio audio stream.");
        if(!error.empty()) ImGui::TextWrapped("%s",error.c_str());
    }
public:
    explicit BridgeModule(std::string n) : name(std::move(n)) {
        cfg.acquire();
        if(cfg.conf.contains("start_on_launch") && cfg.conf["start_on_launch"].is_boolean())
            desiredRunning=cfg.conf["start_on_launch"].get<bool>();
        if(cfg.conf.contains("device")) setCable(cfg.conf["device"].get<std::string>());
        if(cfg.conf.contains("listen_enabled") && cfg.conf["listen_enabled"].is_boolean())
            listenEnabled=cfg.conf["listen_enabled"].get<bool>();
        if(cfg.conf.contains("listen_device") && cfg.conf["listen_device"].is_string())
            listenDevice=cfg.conf["listen_device"].get<std::string>();
        if(cfg.conf.contains("bind_address")) bindAddress=cfg.conf["bind_address"].get<std::string>();
        if(cfg.conf.contains("tx_gain_db") && cfg.conf["tx_gain_db"].is_number())
            txGain=std::clamp(cfg.conf["tx_gain_db"].get<float>(),-89.75f,0.0f);
        tx.setGain(txGain);
        if(cfg.conf.contains("tx_port")) {int p=cfg.conf["tx_port"].get<int>();if(p==1 || p==2) txPort=p;}
        if(cfg.conf.contains("port")) {int p=cfg.conf["port"].get<int>();if(p>0 && p<=65535) port=p;}
        if(cfg.conf.contains("frequency")) {
            auto f=cfg.conf["frequency"].get<int64_t>();
            if(f>=2400040000LL && f<=2400077000LL) catState.frequency=f;
        }
        cfg.release(true);
        snprintf(bindBuf,sizeof(bindBuf),"%s",bindAddress.c_str());
        initialized=Pa_Initialize()==paNoError;
        if(initialized) for(int i=0;i<Pa_GetDeviceCount();i++) {
            auto* d=Pa_GetDeviceInfo(i);
            if(d && d->maxInputChannels>=2 && d->maxOutputChannels>=2) devices.emplace_back(d->name);
        }
        else error="PortAudio initialization failed";
        gui::menu.registerEntry(name,draw,this,nullptr);
    }
    ~BridgeModule() override {
        disable();gui::menu.removeEntry(name);
        if(initialized) Pa_Terminate();
    }
    void postInit() override {
        if(enabled && initialized) {
            registerSink();
            if(desiredRunning) startCat();
        }
    }
    void enable() override {enabled=true;if(initialized) {registerSink();if(desiredRunning) startCat();}}
    void disable() override {enabled=false;stopMonitor();cat.stop();catRunning=false;unregisterSink();bridgeLog("Module disabled");}
    bool isEnabled() override {return enabled;}
};

MOD_EXPORT void _INIT_() {
    bridgeLogInit(core::args["root"].s());
    cfg.setPath(core::args["root"].s()+"/qo100_bridge_config.json");
    cfg.load(json::object());cfg.enableAutoSave();
}
MOD_EXPORT ModuleManager::Instance* _CREATE_INSTANCE_(std::string name) {return new BridgeModule(name);}
MOD_EXPORT void _DELETE_INSTANCE_(void* instance) {delete (BridgeModule*)instance;}
MOD_EXPORT void _END_() {cfg.disableAutoSave();cfg.save();}
