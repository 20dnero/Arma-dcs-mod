// Arma 3 x64 callExtension. No worker threads, file access, or incoming script code.
#include "pose.h"
using namespace canopy;
#ifndef CANOPY_CAMERA_PORT
#define CANOPY_CAMERA_PORT 49731
#endif
static SOCKET input=INVALID_SOCKET;
static Pose last;
static Zoom zoom;
static bool started;
static SRWLOCK guard=SRWLOCK_INIT;
#define RV extern "C" __declspec(dllexport) void __stdcall
RV RVExtensionVersion(char* out,int size) {
    if(size>0) snprintf(out,size,"Canopy 1.0 x64");
}
static void dispatch(char* out,int size,const char* cmd){
    if(!strcmp(cmd,"close")){
        if(input!=INVALID_SOCKET)closesocket(input);
        if(started)WSACleanup();
        started=false;input=INVALID_SOCKET;last={};zoom={};return;
    }
    if(input==INVALID_SOCKET){
        WSADATA w{};
        if(!started) started=WSAStartup(MAKEWORD(2,2),&w)==0;
        if(!started || (input=openPort(CANOPY_CAMERA_PORT))==INVALID_SOCKET){
            snprintf(out,size,"[]");return;
        }
    }
    if(!strcmp(cmd,"ready")){snprintf(out,size,"OK");return;}
    if(!strncmp(cmd,"A1 ",3)){
        // Fixed numeric camera feedback, sent only to the local compositor.
        size_t n=strnlen(cmd,320);
        if(n>3 && n<320 && strspn(cmd+3,"0123456789 .-+eE")==n-3){
            auto a=local(49733);
            sendto(input,cmd,int(n),0,(sockaddr*)&a,sizeof a);
        }
        return;
    }
    if(strcmp(cmd,"eye"))return;
    double t=now();
    if(size<256 || !drain(input,last,t,&zoom) || !last.fresh(t)){
        snprintf(out,size,"[]");return;
    }
    snprintf(out,size,"[%.0f,[%.3f,%.3f,%.3f],[%.7f,%.7f,%.7f],[%.7f,%.7f,%.7f],%.4f,%.2f]",
        last.seq,last.p[0],last.p[1],last.p[2],last.d[0],last.d[1],last.d[2],
        last.u[0],last.u[1],last.u[2],fabs(t-zoom.time)<.65?zoom.hfov:last.fov,1000*(t-last.t));
}
RV RVExtension(char* out,int size,const char* cmd){
    if(!out||size<=0||!cmd)return;
    out[0]=0;
    AcquireSRWLockExclusive(&guard);
    dispatch(out,size,cmd);
    ReleaseSRWLockExclusive(&guard);
}
