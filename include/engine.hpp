#pragma once
#include "cat.hpp"
#include <mutex>
#include <string>
#include <thread>
class TxEngine {
public:
    explicit TxEngine(CatState& state) : state(state) {}
    ~TxEngine() { stop(); }
    bool start(std::string address, std::string device);
    void stop();
    std::string status();
    std::atomic<bool> transmitting{false};
private:
    CatState& state;
    std::atomic<bool> stopping{false};
    std::thread worker;
    std::mutex mutex;
    std::string message="Disarmed";
    void setStatus(std::string s);
    void run(std::string address, std::string device);
};
