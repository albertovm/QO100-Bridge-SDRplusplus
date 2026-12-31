#include "log.hpp"
#include <chrono>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>

static std::mutex logMutex;
static std::string path;
static time_t lastCheck=0;
static void maintain() {
    time_t now=time(nullptr);
    if(path.empty() || now-lastCheck<60) return;
    lastCheck=now;
    struct stat st{};
    if(stat(path.c_str(),&st)!=0) return;
#ifdef __APPLE__
    time_t created=st.st_birthtimespec.tv_sec;
#else
    time_t created=st.st_ctime;
#endif
    if((created>0 && now-created>=7*24*3600) || st.st_size>=100000000) unlink(path.c_str());
}
void bridgeLogInit(const std::string& directory) {
    std::lock_guard<std::mutex> lock(logMutex);
    path=directory+"/qo100_bridge.log";lastCheck=0;maintain();
}
void bridgeLog(const std::string& message) {
    std::lock_guard<std::mutex> lock(logMutex);
    if(path.empty()) return;
    maintain();
    struct stat st{};
    if(stat(path.c_str(),&st)==0 && st.st_size+(long)message.size()+32>=100000000) unlink(path.c_str());
    FILE* f=fopen(path.c_str(),"a");if(!f) return;
    time_t now=time(nullptr);struct tm tm{};localtime_r(&now,&tm);
    char stamp[32];strftime(stamp,sizeof(stamp),"%Y-%m-%d %H:%M:%S",&tm);
    fprintf(f,"%s %s\n",stamp,message.c_str());fclose(f);
}
