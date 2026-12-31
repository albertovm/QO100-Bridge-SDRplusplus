#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

struct CatState {
    std::atomic<int64_t> frequency{2400060000LL};
    std::atomic<bool> ptt{false};
    std::atomic<bool> armed{false};
    std::atomic<bool> connected{false};
};
class CatServer {
public:
    explicit CatServer(CatState& state) : state(state) {}
    ~CatServer() { stop(); }
    bool start(int port);
    void stop();
    std::string command(const std::string& line, bool& quit);
    const std::string& error() const { return err; }
private:
    CatState& state;
    std::atomic<bool> stopping{false};
    std::thread worker;
    int listener = -1;
    std::string err;
    void serve();
};
