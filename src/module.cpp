#include "cat.hpp"
#include "engine.hpp"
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
#include <string>
#include <thread>
#include <vector>
#include <cstdio>
#include <cmath>
#include <dlfcn.h>
#include <string>

SDRPP_MOD_INFO{
    "qo100_bridge", "QO-100 PlutoSky TX2 bridge and stereo cable RX sink",
    "QO-100 Bridge contributors", 0, 1, 0, 1
};

static ConfigManager cfg;
static std::mutex deviceMutex;
static std::string cable="VB-Cable";
static std::string rxState="Stopped";
static std::string cableName() { std::lock_guard<std::mutex> l(deviceMutex); return cable; }
static void setCable(const std::string& s) { std::lock_guard<std::mutex> l(deviceMutex); cable=s; }
static void setRxState(const std::string& s) { std::lock_guard<std::mutex> l(deviceMutex); rxState=s; }
static std::string getRxState() { std::lock_guard<std::mutex> l(deviceMutex); return rxState; }

class CableSink : public SinkManager::Sink {
    SinkManager::Stream* stream;
    PaStream* audio=nullptr;
    std::thread thread;
    std::atomic<bool> stopping{false};
public:
    explicit CableSink(SinkManager::Stream* s) : stream(s) { stream->setSampleRate(48000); }
    ~CableSink() override { stop(); }
    static SinkManager::Sink* create(SinkManager::Stream* s,std::string,void*) { return new CableSink(s); }
    void start() override {
        if(thread.joinable()) return;
        stopping=false;stream->sinkOut->clearReadStop();
        setRxState("Opening cable");
        thread=std::thread([this] {
            int id=-1;
            std::string name=cableName();
            for(int i=0;i<Pa_GetDeviceCount();i++) {
                auto* d=Pa_GetDeviceInfo(i);
                if(d && name==d->name && d->maxOutputChannels>=2) {id=i;break;}
            }
            if(id<0) {setRxState("Stereo cable not found");return;}
            PaStreamParameters out{};out.device=id;out.channelCount=2;out.sampleFormat=paFloat32;
            out.suggestedLatency=Pa_GetDeviceInfo(id)->defaultLowOutputLatency;
            if(Pa_OpenStream(&audio,nullptr,&out,48000,256,paNoFlag,nullptr,nullptr)!=paNoError) {
                audio=nullptr;setRxState("Cannot open cable output at 48 kHz");return;
            }
            if(stopping || Pa_StartStream(audio)!=paNoError) {
                Pa_CloseStream(audio);audio=nullptr;setRxState("Cannot start cable output");return;
            }
            setRxState("Running · left channel");
            std::vector<float> samples;
            while(!stopping) {
                int n=stream->sinkOut->read();
                if(n<0) break;
                samples.resize(2*n);
                for(int i=0;i<n;i++) {
                    const auto v=stream->sinkOut->readBuf[i];
                    samples[2*i]=(v.l+v.r)*0.5f;
                    samples[2*i+1]=0;
                }
                stream->sinkOut->flush();
                PaError result=Pa_WriteStream(audio,samples.data(),n);
                // Blocking PortAudio streams can report an underflow after
                // accepting the samples. Continue receiving in that case.
                if(result!=paNoError && result!=paOutputUnderflowed && !stopping) {
                    std::string detail=std::string(Pa_GetErrorText(result))+" ("+std::to_string(result)+")";
                    setRxState("Audio write failed: "+detail);
                    bridgeLog("RX sink: "+detail);
                    break;
                }
            }
            Pa_AbortStream(audio);Pa_CloseStream(audio);audio=nullptr;
        });
    }
    void stop() override {
        stopping=true;
        if(thread.joinable()) {stream->sinkOut->stopReader();thread.join();}
        setRxState("Stopped");
    }
    void menuHandler() override { ImGui::TextUnformatted("QO-100 RX: cable left channel"); }
};

// The Pluto source exports its selected network address. Resolve it from the
// already-loaded sibling module, so no second device selection is maintained.
static std::string selectedPlutoIp() {
    Dl_info info{};
    if (!dladdr((const void*)&selectedPlutoIp, &info) || !info.dli_fname) return {};
    std::string path(info.dli_fname);
    auto slash=path.find_last_of('/');
    if(slash==std::string::npos) return {};
    path=path.substr(0,slash+1)+"plutosdr_source.dylib";
    void* handle=dlopen(path.c_str(),RTLD_LAZY|RTLD_NOLOAD);
    if(!handle) return {};
    using GetIp=int (*)(char*,size_t);
    auto get=(GetIp)dlsym(handle,"qo100_pluto_selected_ip");
    char ip[64]{};
    bool ok=get && get(ip,sizeof(ip));
    dlclose(handle);
    return ok ? std::string(ip) : std::string();
}

class BridgeModule : public ModuleManager::Instance {
    std::string name, error;
    std::string bindAddress="127.0.0.1";
    char bindBuf[64]{};
    int port=4533;
    int txPort=2;
    float txGain=-30.0f;
    CatState catState;
    CatServer cat{catState};
    TxEngine tx{catState};
    bool enabled=true, initialized=false, registered=false, catRunning=false;
    std::atomic<bool> monitorStop{true};
    std::thread monitor;
    std::atomic<bool> armRequested{false};
    void startMonitor() {
        if(monitor.joinable() || !catRunning) return;
        monitorStop=false;
        std::string device=cableName();
        int selectedPort=txPort;
        monitor=std::thread([this,device,selectedPort] {
            std::string last;
            while(!monitorStop.load()) {
                std::string ip=selectedPlutoIp();
                if(ip!=last) {
                    tx.stop(); armRequested=false;
                    last=ip;
                    if(!ip.empty()) armRequested=tx.start(ip,device,selectedPlutoIp,selectedPort);
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            tx.stop(); armRequested=false;
        });
    }
    void stopMonitor() {
        monitorStop=true;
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
        cfg.conf["tx_gain_db"]=txGain;cfg.conf["tx_port"]=txPort;cfg.conf["bind_address"]=bindAddress;cfg.conf["port"]=port;cfg.conf["frequency"]=catState.frequency.load();cfg.release(true);
    }
    static void draw(void* ctx) {static_cast<BridgeModule*>(ctx)->menu();}
    void menu() {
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
        auto dbfs=[](float peak) {return peak>0.00001f ? 20.0f*std::log10(peak) : -100.0f;};
        ImGui::Text("Cable input L/R: %.1f / %.1f dBFS",dbfs(tx.inputLeft()),dbfs(tx.inputRight()));
        ImGui::Text("RX sink: %s",getRxState().c_str());
        ImGui::TextWrapped("Last TX event: %s",tx.lastEvent().c_str());
        if(!catRunning) {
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
                else {startCat();save();}
            }
        } else {
            if(bindAddress!="127.0.0.1") ImGui::TextWrapped("Warning: CAT has no authentication. Use only a trusted network.");
            if(ImGui::Button("Stop")) {
                stopMonitor();
                cat.stop();catRunning=false;error.clear();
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
        if(cfg.conf.contains("device")) setCable(cfg.conf["device"].get<std::string>());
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
            startCat();
        }
    }
    void enable() override {enabled=true;if(initialized) {registerSink();startCat();}}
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
