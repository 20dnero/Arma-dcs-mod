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
inline bool drain(SOCKET s,Pose& latest,double clock,Zoom* zoom=nullptr){
    bool changed=false;
    for(int i=0;i<64;i++){
        char buf[384];
        int n=recv(s,buf,sizeof buf,0);
        if(n==SOCKET_ERROR){ if(WSAGetLastError()==WSAEMSGSIZE)continue; break; }
        std::string_view msg(buf,size_t(n));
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
