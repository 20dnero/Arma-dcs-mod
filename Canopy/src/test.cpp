// Exercise the real extension on a separate loopback port. Safe while flying.
#define CANOPY_CAMERA_PORT 49741
#include "extension.cpp"
#include <cstdlib>
#include <string>
#include <numbers>
static int checks=0;
static void require(bool ok,const char* area){
    if(!ok){fprintf(stderr,"FAILED: %s\n",area);exit(1);} ++checks;
}
static std::string call(const char* msg){
    char out[512]{};RVExtension(out,sizeof(out),msg);return out;
}
static SOCKET sender;
static void sendLocal(const std::string& str){
    auto dest=local(CANOPY_CAMERA_PORT);
    require(sendto(sender,str.data(),int(str.size()),0,(sockaddr*)&dest,sizeof dest)==int(str.size()),"local send");
}
static std::string packet(int i,double t){
    return "C1 "+std::to_string(i)+" "+std::to_string(t)+" 10500.25 14500.75 850 0.8944272 0.4472136 0 0 0 1 92.92";
}
int main(){
    char version[64]; RVExtensionVersion(version,sizeof version);
    require(!strcmp(version,"Canopy 1.0 x64"),"extension ABI");
    require(call("ready")=="OK" && call("eye")=="[]","bind and empty queue");
    sender=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);require(sender!=INVALID_SOCKET,"socket");
    auto t=now(); Pose p;
    require(p.parse(packet(1,t),t),"unit vectors");
    require(!p.parse(packet(1,t-1),t),"stale pose");
    require(!p.parse(packet(1,t+2),t),"future pose");
    require(!p.parse(packet(1,t)+";code",t),"trailing data");
    require(!p.parse("C1 2 nan 1 1 1 1 0 0 0 0 1 95",t),"non-finite");
    require(!p.parse("C1 2 "+std::to_string(t)+" 0 0 0 1 0 0 1 0 0 91",t),"parallel vectors");
    require(!p.parse(packet(0,t),t),"zero sequence");
    require(call("unknown")=="","invalid command");
    sendLocal(packet(3,t-1));sendLocal("garbage");Sleep(5);
    require(call("eye")=="[]","real stale queue");
    t=now();
    sendLocal(packet(15,t));sendLocal(packet(16,t+.001));sendLocal(packet(13,t-.001));Sleep(5);
    require(call("eye").starts_with("[16,[10500.250,14500.750,850.000]"),"newest by capture time");
    require(call("eye")=="[]","do not replay old frames");
    sendLocal(std::string(1000,'x'));sendLocal("Z1 "+std::to_string(t)+" 48.75");
    sendLocal(packet(17,t+.003));Sleep(5);
    require(call("eye").find(",48.7500,")!=std::string::npos,"zoom overrides fallback and survives oversized datagram");
    sendLocal("Z1 "+std::to_string(t+.001)+" nan");sendLocal(packet(18,t+.004));Sleep(5);
    require(call("eye").find(",48.7500,")!=std::string::npos,"reject invalid projection");
    for(double hfov:{20.,48.75,78.,92.9242,120.,140.}){
        for(double aspect:{16./9.,3440./1440.}){
            auto tx=tan(hfov*std::numbers::pi/360.);
            double quant=round(tx*65535./4.)*4./65535.;
            double zoomLevel=quant*1.09/(.75*aspect);
            auto restored=2*atan(zoomLevel*.75*aspect/1.09)*180./std::numbers::pi;
            require(fabs(restored-hfov)<.004,"projection encoding and overscan");
        }
    }
    char one[1]={1};RVExtension(one,1,"eye");require(!one[0],"short response buffer");
    closesocket(sender);call("close");
    require(call("ready")=="OK","reopen after scenario exit");call("close");
    printf("PASS - %d transport, packet validation, extension and projection checks.\n",checks);
}
