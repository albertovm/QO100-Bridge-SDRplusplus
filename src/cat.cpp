#include "cat.hpp"
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <cmath>
#include <fcntl.h>
#include <poll.h>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

static constexpr int64_t loHz=2400040000LL, hiHz=2400077000LL;
static const char* dumpState =
"0\n"
"1\n"
"0\n"
"2400040000.000000 2400077000.000000 0x4 -1 -1 0x1 0x1f\n"
"0 0 0 0 0 0 0\n"
"2400040000.000000 2400077000.000000 0x4 5000 100000 0x1 0x1f\n"
"0 0 0 0 0 0 0\n"
"0x4 1\n"
"0x0 0\n"
"0 0\n"
"0xc 2400\n"
"0xc 1800\n"
"0xc 3000\n"
"0xc 0\n"
"0x2 500\n"
"0x2 2400\n"
"0x2 50\n"
"0x2 0\n"
"0x10 300\n"
"0x10 2400\n"
"0x10 50\n"
"0x10 0\n"
"0x1 8000\n"
"0x1 2400\n"
"0x1 10000\n"
"0x20 15000\n"
"0x20 8000\n"
"0x40 230000\n"
"0 0\n"
"9990\n"
"9990\n"
"10000\n"
"0\n"
"10 \n"
"10 20 30 \n"
"0x0\n"
"0x0\n"
"0x0\n"
"0x0\n"
"0x0\n"
"0x0\n";

std::string CatServer::command(const std::string& line, bool& quit) {
    std::istringstream in(line);
    std::string cmd, a, b;
    in >> cmd >> a >> b;
    if (cmd.empty()) return "";
    if (cmd[0]=='+') {
        std::string op=cmd.substr(1), request=op;
        if(op.empty() || op[0]=='+') return "RPRT -1\n";
        if(!a.empty()) request+=" "+a;
        if(!b.empty()) request+=" "+b;
        std::string result=command(request,quit);
        if(quit) return "";
        std::string name, labels;
        if(op=="f" || op=="\\get_freq") {name="get_freq";labels="Frequency";}
        else if(op=="m" || op=="\\get_mode") {name="get_mode";labels="Mode|Passband";}
        else if(op=="t" || op=="\\get_ptt") {name="get_ptt";labels="PTT";}
        else if(op=="v" || op=="\\get_vfo") {name="get_vfo";labels="VFO";}
        else if(op=="s" || op=="\\get_split_vfo") {name="get_split_vfo";labels="Split|TX VFO";}
        else if(op=="\\get_powerstat") {name="get_powerstat";labels="Power Status";}
        else if(op=="\\get_lock_mode") {name="get_lock_mode";labels="Locked";}
        else if(op=="F" || op=="\\set_freq") name="set_freq";
        else if(op=="M" || op=="\\set_mode") name="set_mode";
        else if(op=="T" || op=="\\set_ptt") name="set_ptt";
        else if(op=="V" || op=="\\set_vfo") name="set_vfo";
        else if(op=="S" || op=="\\set_split_vfo") name="set_split_vfo";
        else if(op=="l" || op=="\\get_level") name="get_level";
        else return "RPRT -11\n";
        std::string out=name+":";
        if(!a.empty()) out+=" "+a;
        if(!b.empty()) out+=" "+b;
        out+="\n";
        std::istringstream values(result); std::string value;
        std::istringstream names(labels); std::string label;
        while(std::getline(values,value)) {
            if(value.rfind("RPRT ",0)==0) {out+=value+"\n";return out;}
            if(std::getline(names,label,'|') && !label.empty()) out+=label+": ";
            out+=value+"\n";
        }
        return out+"RPRT 0\n";
    }
    if (cmd=="q" || cmd=="Q") { quit=true; return "RPRT 0\n"; }
    if (cmd=="\\dump_state") return dumpState;
    if (cmd=="\\get_lock_mode") return "0\nRPRT 0\n";
    if (cmd=="\\get_func" || cmd=="\\get_dcd") return "0\n";
    if (cmd=="\\chk_vfo") return "0\n";
    if (cmd=="\\get_powerstat" || cmd=="\\get_power_status") return "1\n";
    if (cmd=="v" || cmd=="\\get_vfo") return "VFOA\n";
    if (cmd=="f" || cmd=="\\get_freq") return std::to_string(state.frequency.load())+"\n";
    if (cmd=="m" || cmd=="\\get_mode") return "USB\n2400\n";
    if (cmd=="t" || cmd=="\\get_ptt") return state.ptt.load() ? "1\n" : "0\n";
    if (cmd=="s" || cmd=="\\get_split_vfo") return "0\nNone\n";
    if (cmd=="x" || cmd=="\\get_split_mode") return "USB\n2400\n";
    if (cmd=="i" || cmd=="\\get_split_freq") return std::to_string(state.frequency.load())+"\n";
    if (cmd=="\\get_info" || cmd=="_") return "QO100 Bridge TX2\n";
    if (cmd=="l" || cmd=="\\get_level") {
        if (a=="STRENGTH" || a=="S") return "-24\n";
        return "RPRT -11\n";
    }
    if (cmd=="F" || cmd=="\\set_freq") {
        // Invalid frequency commands must never leave a transmission active.
        auto rejectFrequency=[this]() {
            state.releasePtt();
            return std::string("RPRT -1\n");
        };
        if(a.empty() || !b.empty()) return rejectFrequency();
        try {
            size_t n=0; double value=std::stod(a,&n);
            if(n!=a.size() || !std::isfinite(value) || value<loHz || value>hiHz) return rejectFrequency();
            auto f=(int64_t)std::llround(value);
            if(state.ptt.load() && f!=state.frequency.load()) { state.releasePtt(); return "RPRT -1\n"; }
            state.frequency=f; return "RPRT 0\n";
        } catch (...) { return rejectFrequency(); }
    }
    if (cmd=="T" || cmd=="\\set_ptt") {
        if(a=="0") { state.releasePtt(); return "RPRT 0\n"; }
        if(a=="1" && state.armed.load()) { state.ptt=true; return "RPRT 0\n"; }
        return "RPRT -1\n";
    }
    if (cmd=="M" || cmd=="\\set_mode") return a=="USB" && !b.empty() ? "RPRT 0\n" : "RPRT -1\n";
    if (cmd=="V" || cmd=="\\set_vfo") return a=="VFOA" || a=="VFO" || a=="CURR" ? "RPRT 0\n" : "RPRT -1\n";
    if (cmd=="S" || cmd=="\\set_split_vfo") return a=="0" ? "RPRT 0\n" : "RPRT -1\n";
    if (cmd=="\\set_powerstat" && a=="1") return "RPRT 0\n";
    return "RPRT -11\n";
}
bool CatServer::start(int port, const std::string& address) {
    if(worker.joinable() || port<1 || port>65535) return false;
    err.clear(); stopping=false;
    listener=socket(AF_INET,SOCK_STREAM,0);
    if(listener<0) { err=strerror(errno); return false; }
    int one=1; setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one));
    fcntl(listener,F_SETFL,fcntl(listener,F_GETFL)|O_NONBLOCK);
    sockaddr_in a{}; a.sin_family=AF_INET; a.sin_port=htons(port);
    if(inet_pton(AF_INET,address.c_str(),&a.sin_addr)!=1) {
        err="Invalid IPv4 address";close(listener);listener=-1;return false;
    }
    if(bind(listener,(sockaddr*)&a,sizeof(a))<0 || listen(listener,8)<0) {
        err=strerror(errno); close(listener); listener=-1; return false;
    }
    worker=std::thread(&CatServer::serve,this); return true;
}
void CatServer::stop() {
    stopping=true;
    if(worker.joinable()) worker.join();
    if(listener>=0) { close(listener); listener=-1; }
    state.releasePtt(); state.connected=false;
}
void CatServer::serve() {
    struct Client { int fd; std::string pending, output; bool closing=false; };
    std::vector<Client> clients;
    int pttOwner=-1;
    while(!stopping) {
        std::vector<pollfd> fds{{listener,POLLIN,0}};
        for(auto& c:clients) fds.push_back({c.fd,(short)(POLLIN|(!c.output.empty()?POLLOUT:0)),0});
        int n=poll(fds.data(),fds.size(),100);
        if(n<0 && errno==EINTR) continue;
        if(n<0) break;
        if(fds[0].revents&POLLIN) {
            int fd=accept(listener,nullptr,nullptr);
            if(fd>=0) {
                if(clients.size()>=8) close(fd);
                else { fcntl(fd,F_SETFL,fcntl(fd,F_GETFL)|O_NONBLOCK); int one=1; setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&one,sizeof(one)); clients.push_back({fd,{},{}}); }
            }
        }
        for(int i=(int)fds.size()-2;i>=0;--i) {
            auto& c=clients[i]; short re=fds[i+1].revents; bool dead=(re&(POLLERR|POLLHUP|POLLNVAL))!=0;
            if(!dead && (re&POLLIN)) {
                char buf[2048]; int got=(int)recv(c.fd,buf,sizeof(buf),0);
                if(got<=0) dead=true;
                else {
                    c.pending.append(buf,got);
                    if(c.pending.size()>8192) dead=true;
                    while(!dead) {
                        auto p=c.pending.find('\n'); if(p==std::string::npos) break;
                        auto line=c.pending.substr(0,p); c.pending.erase(0,p+1);
                        if(!line.empty() && line.back()=='\r') line.pop_back();
                        std::istringstream words(line); std::string op,arg; words >> op >> arg;
                        if(!op.empty() && op[0]=='+') op=op.substr(1);
                        bool pttSet=(op=="T" || op=="\\set_ptt");
                        if(pttSet && pttOwner>=0 && pttOwner!=c.fd) {
                            if(!line.empty() && line[0]=='+') c.output+="set_ptt: "+arg+"\n";
                            c.output+="RPRT -1\n";
                        }
                        else {
                            bool quit=false; c.output+=command(line,quit);
                            if(pttSet && arg=="1" && state.ptt.load()) pttOwner=c.fd;
                            if(pttSet && arg=="0") pttOwner=-1;
                            if(quit) { c.closing=true; break; }
                        }
                        if(c.output.size()>65536) { dead=true; break; }
                    }
                }
            }
            if(!dead && (re&POLLOUT) && !c.output.empty()) {
                int sent=(int)send(c.fd,c.output.data(),c.output.size(),0);
                if(sent>0) c.output.erase(0,sent); else if(errno!=EAGAIN && errno!=EWOULDBLOCK) dead=true;
            }
            if(c.closing && c.output.empty()) dead=true;
            if(dead) {
                if(pttOwner==c.fd) {state.releasePtt();pttOwner=-1;}
                close(c.fd); clients.erase(clients.begin()+i);
            }
        }
        state.connected=!clients.empty();
    }
    for(auto& c:clients) close(c.fd);
    state.connected=false; state.releasePtt();
}
