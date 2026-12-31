#include "cat.hpp"
#include "engine.hpp"
#include "log.hpp"
#include <module.h>
#include <core.h>
#include <config.h>
#include <gui/gui.h>
#include <signal_path/signal_path.h>
#include <signal_path/sink.h>
#include <imgui.h>
#include <portaudio.h>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <cstdio>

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
        int id=-1;
        std::string name=cableName();
        for(int i=0;i<Pa_GetDeviceCount();i++) {
            auto* d=Pa_GetDeviceInfo(i);
            if(d && name==d->name && d->maxOutputChannels>=2) {id=i;break;}
        }
        if(id<0) {setRxState("Stereo cable not found");return;}
        PaStreamParameters out{};out.device=id;out.channelCount=2;out.sampleFormat=paFloat32;
        out.suggestedLatency=Pa_GetDeviceInfo(id)->defaultLowOutputLatency;
        if(Pa_OpenStream(&audio,nullptr,&out,48000,256,paNoFlag,nullptr,nullptr)!=paNoError) {audio=nullptr;setRxState("Cannot open cable output at 48 kHz");return;}
        if(Pa_StartStream(audio)!=paNoError) {Pa_CloseStream(audio);audio=nullptr;setRxState("Cannot start cable output");return;}
        setRxState("Running · left channel");
        stopping=false;stream->sinkOut->clearReadStop();
        thread=std::thread([this] {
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
                if(Pa_WriteStream(audio,samples.data(),n)<0 && !stopping) {setRxState("Audio write failed");break;}
            }
        });
    }
    void stop() override {
        stopping=true;
        if(thread.joinable()) {stream->sinkOut->stopReader();thread.join();}
        if(audio) {Pa_AbortStream(audio);Pa_CloseStream(audio);audio=nullptr;}
        setRxState("Stopped");
    }
    void menuHandler() override { ImGui::TextUnformatted("QO-100 RX: cable left channel"); }
};

class BridgeModule : public ModuleManager::Instance {
    std::string name, address="192.168.2.227", error;
    char addressBuf[128]{};
    int port=4535;
    CatState catState;
    CatServer cat{catState};
    TxEngine tx{catState};
    bool enabled=true, initialized=false, registered=false, catRunning=false, armRequested=false, confirm=false;
    std::vector<std::string> devices;
    void registerSink() {
        if(registered) return;
        SinkManager::SinkProvider p{};p.create=CableSink::create;p.ctx=this;
        sigpath::sinkManager.registerSinkProvider("QO100 RX Left",p);registered=true;
    }
    void unregisterSink() {
        if(registered) {sigpath::sinkManager.unregisterSinkProvider("QO100 RX Left");registered=false;}
    }
    void startCat() {
        if(!catRunning) {
            catRunning=cat.start(port);
            if(!catRunning) {error="CAT: "+cat.error();bridgeLog(error);}
            else {error.clear();bridgeLog("CAT listening on "+std::to_string(port));}
        }
    }
    void save() {
        cfg.acquire();cfg.conf["address"]=address;cfg.conf["device"]=cableName();
        cfg.conf["port"]=port;cfg.conf["frequency"]=catState.frequency.load();cfg.release(true);
    }
    static void draw(void* ctx) {static_cast<BridgeModule*>(ctx)->menu();}
    void menu() {
        ImGui::Text("CAT 127.0.0.1:%d: %s",port,catRunning ? "listening" : "stopped");
        ImGui::Text("Client: %s",catState.connected.load() ? "connected" : "none");
        ImGui::Text("Dial: %.6f MHz",catState.frequency.load()/1e6);
        ImGui::Text("TX: %s",tx.status().c_str());
        ImGui::Text("RX left / TX right: %s",cableName().c_str());
        ImGui::Text("RX sink: %s",getRxState().c_str());
        if(!armRequested) {
            if(ImGui::InputText("Pluto IP",addressBuf,sizeof(addressBuf))) {address=addressBuf;save();}
            if(ImGui::BeginCombo("Stereo cable",cableName().c_str())) {
                for(const auto& d:devices) if(ImGui::Selectable(d.c_str(),d==cableName())) {setCable(d);save();}
                ImGui::EndCombo();
            }
            if(!catRunning && ImGui::InputInt("CAT port",&port)) {
                if(port<1 || port>65535) port=4535;
                save();
            }
        }
        if(!catRunning && ImGui::Button("Start CAT")) startCat();
        if(catRunning && !armRequested && ImGui::Button("Stop CAT")) {cat.stop();catRunning=false;}
        if(armRequested) {
            if(ImGui::Button("Disarm TX")) {tx.stop();armRequested=false;}
        } else {
            ImGui::Checkbox("Confirm TX2 arming",&confirm);
            if(confirm && catRunning && ImGui::Button("Arm TX2")) {
                armRequested=tx.start(address,cableName());confirm=false;
            }
        }
        ImGui::TextUnformatted("RX sink: select QO100 RX Left for the radio audio stream.");
        if(!error.empty()) ImGui::TextWrapped("%s",error.c_str());
    }
public:
    explicit BridgeModule(std::string n) : name(std::move(n)) {
        cfg.acquire();
        if(cfg.conf.contains("address")) address=cfg.conf["address"].get<std::string>();
        if(cfg.conf.contains("device")) setCable(cfg.conf["device"].get<std::string>());
        if(cfg.conf.contains("port")) {int p=cfg.conf["port"].get<int>();if(p>0 && p<=65535) port=p;}
        if(cfg.conf.contains("frequency")) {
            auto f=cfg.conf["frequency"].get<int64_t>();
            if(f>=2400040000LL && f<=2400077000LL) catState.frequency=f;
        }
        cfg.release(true);
        snprintf(addressBuf,sizeof(addressBuf),"%s",address.c_str());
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
    void postInit() override { if(enabled && initialized) {registerSink();startCat();} }
    void enable() override {enabled=true;if(initialized) {registerSink();startCat();}}
    void disable() override {enabled=false;confirm=false;tx.stop();armRequested=false;cat.stop();catRunning=false;unregisterSink();bridgeLog("Module disabled");}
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
