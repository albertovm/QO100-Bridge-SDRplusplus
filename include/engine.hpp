#pragma once
#include "cat.hpp"
#include <mutex>
#include <functional>
#include <string>
#include <thread>
class TxEngine {
public:
    explicit TxEngine(CatState& state) : state(state) {}
    ~TxEngine() { stop(); }
    bool start(std::string address, std::string device, std::function<std::string()> sourceIp, int txPort);
    void stop();
    std::string status();
    std::string lastEvent();
    std::atomic<bool> transmitting{false};
    void setGain(float db) { gainDb.store(db); }
    float inputLeft() const { return leftPeak.load(); }
    float inputRight() const { return rightPeak.load(); }
private:
    CatState& state;
    std::atomic<bool> stopping{false};
    std::atomic<float> gainDb{-30.0f};
    std::atomic<float> leftPeak{0}, rightPeak{0};
    std::thread worker;
    std::mutex mutex;
    std::string message="Disarmed";
    std::string event="No TX events";
    void setEvent(const std::string& reason);
    void setStatus(std::string s);
    void run(std::string address, std::string device, std::function<std::string()> sourceIp, int txPort);
};
