#include "cat.hpp"
#include <csignal>
#include <chrono>
#include <thread>
#include <cstdlib>
#include <cstring>
static volatile sig_atomic_t done=0;
static void stop(int) {done=1;}
int main(int argc,char** argv) {
    std::signal(SIGINT,stop);std::signal(SIGTERM,stop);
    CatState state;CatServer server(state);
    if(argc>2 && !std::strcmp(argv[2],"--armed-test")) state.armed=true;
    if(!server.start(argc>1 ? std::atoi(argv[1]) : 14535)) return 1;
    while(!done) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    server.stop();
}
