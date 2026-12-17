#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <charconv>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <string_view>
#include <algorithm>

namespace canopy {
inline double now() {
    FILETIME f; GetSystemTimePreciseAsFileTime(&f);
    ULARGE_INTEGER i; i.LowPart=f.dwLowDateTime; i.HighPart=f.dwHighDateTime;
    return double(i.QuadPart-116444736000000000ull)*1e-7;
}
inline sockaddr_in local(unsigned short port) {
    sockaddr_in a{}; a.sin_family=AF_INET; a.sin_addr.s_addr=htonl(INADDR_LOOPBACK); a.sin_port=htons(port); return a;
}
inline SOCKET openPort(unsigned short port) {
    SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(s==INVALID_SOCKET)return s;
    sockaddr_in a=local(port); u_long nonblocking=1; int exclusive=1;
    if(setsockopt(s,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(const char*)&exclusive,sizeof(exclusive)) ||
       ioctlsocket(s,FIONBIO,&nonblocking) || bind(s,(sockaddr*)&a,sizeof(a))){
        closesocket(s);return INVALID_SOCKET;
    }
    return s;
}
inline bool number(std::string_view &v,double& n){
    while(!v.empty() && v.front()==' ')v.remove_prefix(1);
    if(v.empty())return false;
    auto [end,ec]=std::from_chars(v.data(),v.data()+v.size(),n);
    if(ec!=std::errc{} || !std::isfinite(n))return false;
    v.remove_prefix(end-v.data());
    return v.empty() || v.front()==' ';
}
struct Pose {
    double seq=0,t=0,p[3]{},d[3]{},u[3]{},fov=0;
    bool parse(std::string_view v,double clock){
        if(!v.starts_with("C1 "))return false;
        v.remove_prefix(3);
        if(!number(v,seq)||!number(v,t)||seq<1||seq>1e9||floor(seq)!=seq||clock-t>.35||t-clock>.1)return false;
        for(auto& x:p)if(!number(v,x)||fabs(x)>250000)return false;
        for(auto& x:d)if(!number(v,x)||fabs(x)>1.01)return false;
        for(auto& x:u)if(!number(v,x)||fabs(x)>1.01)return false;
        if(!number(v,fov)||!v.empty()||fov<5||fov>165)return false;
        double dd=0,uu=0,du=0;
        for(int i=0;i<3;++i){dd+=d[i]*d[i];uu+=u[i]*u[i];du+=d[i]*u[i];}
        return fabs(dd-1)<.02 && fabs(uu-1)<.02 && fabs(du)<.015;
    }
    bool fresh(double clock)const{return seq>0 && clock-t<.35 && t-clock<.1;}
};
struct Zoom { double time=0,hfov=0; };
// G1: cumulative DCS cannon rounds with the muzzle, gun line and aircraft velocity in the Arma frame.
struct GunSample {
    double total=0,t=0,m[3]{},b[3]{},v[3]{};
    bool parse(std::string_view v_){
        if(!v_.starts_with("G1 "))return false;
        v_.remove_prefix(3);
        if(!number(v_,total)||!number(v_,t)||total<0||total>1e9||floor(total)!=total||t<=0)return false;
        for(auto& x:m)if(!number(v_,x)||fabs(x)>250000)return false;
        for(auto& x:b)if(!number(v_,x)||fabs(x)>1.01)return false;
        for(auto& x:v)if(!number(v_,x)||fabs(x)>1500)return false;
        double bb=b[0]*b[0]+b[1]*b[1]+b[2]*b[2];
        return v_.empty() && fabs(bb-1)<.02;
    }
};
struct Burst { int rounds=0; GunSample at; double age=0,span=0; };
// Turns the running total into bursts. Old, repeated, reordered or restarted totals spawn nothing.
struct GunFeed {
    bool known=false; double total=0,t=0;
    bool take(const GunSample& g,double clock,Burst& out){
        if(known && g.t<=t)return false;
        bool fresh=clock-g.t<.35 && g.t-clock<.1;
        if(!known || g.total<total || !fresh){known=fresh||known;total=g.total;t=g.t;return false;}
        // The GAU-8 fires about 65 rounds a second, so a burst after an idle gap is not spread over the gap.
        double n=g.total-total, span=std::clamp(g.t-t,0.,std::min(.1,n*.02));
        total=g.total;t=g.t;
        if(n<=0)return false;
        out={int(std::min(n,200.)),g,std::max(0.,clock-g.t),span};
        return true;
    }
};
// Stops once max bursts are found, so callers never drop a burst that does not fit their reply.
template<class F> inline int drainGun(SOCKET s,GunFeed& feed,double clock,int max,F&& emit){
    int found=0;
    for(int i=0;i<128 && found<max;i++){
        char buf[384];
        int n=recv(s,buf,sizeof buf,0);
        if(n==SOCKET_ERROR){ if(WSAGetLastError()==WSAEMSGSIZE)continue; break; }
        GunSample g;Burst b;
        if(g.parse({buf,size_t(n)}) && feed.take(g,clock,b)){emit(b);++found;}
    }
    return found;
}
// R3: the direction Arma rendered for the independent camera, its hold state and, while it
// holds a surface point, the slant range, the point's height above sea level and its Arma grid.
struct ViewFeedback {
    double time=0,x=0,y=1,z=0;
    int token=0;
    bool pinned=false;
    double range=-1,elevation=0,east=0,north=0;
    bool parse(std::string_view v,double t){
        if(!v.starts_with("R3 "))return false;
        v.remove_prefix(3);
        double n,a,b,c,h,extra[4]{-1,0,0,0};
        if(!number(v,n)||!number(v,a)||!number(v,b)||!number(v,c)||!number(v,h)||
           n<0||n>99999||floor(n)!=n||fabs(a*a+b*b+c*c-1)>.01||(h!=0&&h!=1))return false;
        if(!v.empty()){
            for(auto& e:extra)if(!number(v,e))return false;
            if(!v.empty()||(extra[0]!=-1&&(extra[0]<0||extra[0]>50000))||fabs(extra[1])>10000||
               fabs(extra[2])>250000||fabs(extra[3])>250000)return false;
        }
        *this={t,a,b,c,int(n),h==1,extra[0],extra[1],extra[2],extra[3]};return true;
    }
};
// P1: whether a cockpit display shows the TGP page in A-G, and which display.
struct PageState {
    double time=-1; int shown=0,display=-1;
    bool parse(std::string_view v,double clock){
        if(!v.starts_with("P1 "))return false;
        v.remove_prefix(3);
        double t,s,d;
        if(!number(v,t)||!number(v,s)||!number(v,d)||!v.empty()||(s!=0&&s!=1)||
           d<-1||d>99||floor(d)!=d||fabs(t-clock)>.35||t<time)return false;
        time=t;shown=int(s);display=int(d);return true;
    }
    // -1 when DCS has not reported recently, so manual control stays in charge.
    int state(double clock)const{return clock-time<1?shown:-1;}
};
struct ObserverView {
    double time=0,yaw=0,pitch=0,zoom=0,token=0;
    double mode=2; // image: 0 white-hot thermal, 1 black-hot thermal, 2 CCD (visible)
    bool active(double t)const{return zoom>0 && fabs(t-time)<.35;}
};
inline bool drain(SOCKET s,Pose& latest,double clock,Zoom* zoom=nullptr,ObserverView* view=nullptr){
    bool changed=false;
    for(int i=0;i<64;i++){
        char buf[384];
        int n=recv(s,buf,sizeof buf,0);
        if(n==SOCKET_ERROR){ if(WSAGetLastError()==WSAEMSGSIZE)continue; break; }
        std::string_view msg(buf,size_t(n));
        if(view && msg.starts_with("V3 ")){
            msg.remove_prefix(3);
            ObserverView v;
            bool fields=number(msg,v.time)&&number(msg,v.yaw)&&number(msg,v.pitch)&&number(msg,v.zoom)&&number(msg,v.token);
            if(fields && !msg.empty())fields=number(msg,v.mode)&&(v.mode==0||v.mode==1||v.mode==2);
            if(fields && msg.empty() && fabs(v.time-clock)<.35 && v.time>=view->time
                && fabs(v.yaw)<=180 && fabs(v.pitch)<=90 && v.token>=0 && v.token<=99999 && floor(v.token)==v.token && (v.zoom==0||v.zoom==1||v.zoom==2||v.zoom==4||v.zoom==8))
                *view=v;
            continue;
        }
        if(zoom && msg.starts_with("Z1 ")){
            msg.remove_prefix(3);
            double t,fov;
            if(number(msg,t)&&number(msg,fov)&&msg.empty()&&fabs(t-clock)<.35&&fov>=5&&fov<=165&&t>=zoom->time)
                *zoom={t,fov};
            continue;
        }
        Pose tmp;
        if(tmp.parse({buf,size_t(n)},clock) && (tmp.t>latest.t || !latest.fresh(clock))){
            latest=tmp;changed=true;
        }
    }
    return changed;
}
}
// Shared with observer.h, bridge.cpp and render_test.cpp, which name it unqualified.
using canopy::ViewFeedback;
