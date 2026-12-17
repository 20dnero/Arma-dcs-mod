// Exercise the real extension on a separate loopback port. Safe while flying.
#define CANOPY_CAMERA_PORT 49741
#define CANOPY_GUN_PORT 49744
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
static void sendLocal(const std::string& str,unsigned short port=CANOPY_CAMERA_PORT){
    auto dest=local(port);
    require(sendto(sender,str.data(),int(str.size()),0,(sockaddr*)&dest,sizeof dest)==int(str.size()),"local send");
}
static std::string shot(int total,double t){
    return "G1 "+std::to_string(total)+" "+std::to_string(t)+" 10507.5 14503.25 851.5 0.8944272 0.4472136 0 120.5 60.25 -3";
}
static int bursts(const std::string& reply){
    int n=0,depth=0;for(char c:reply){if(c=='['&&++depth==2)++n;if(c==']')--depth;}return depth?-1:n;
}
static void gunChecks(){
    auto t=now(); GunSample g;
    require(g.parse(shot(5,t)),"gun packet");
    require(!g.parse(shot(5,t)+" 1"),"gun trailing data");
    require(!g.parse("G1 5 "+std::to_string(t)+" 1 1 1 1 1 0 0 0 0"),"gun line not unit");
    require(!g.parse("G1 5.5 "+std::to_string(t)+" 1 1 1 1 0 0 0 0 0"),"fractional total");
    require(!g.parse("G1 5 "+std::to_string(t)+" 1 1 1 1 0 0 0 0 9000"),"implausible velocity");
    GunFeed f;Burst b;
    GunSample base;base.parse(shot(100,t));
    require(!f.take(base,t,b),"first total is the baseline");
    GunSample h;h.parse(shot(103,t+.016));
    require(f.take(h,t+.02,b)&&b.rounds==3&&fabs(b.span-.016)<1e-6&&b.age>=0,"rounds since baseline");
    require(!f.take(h,t+.02,b),"repeated packet spawns nothing");
    GunSample old;old.parse(shot(110,t+.010));
    require(!f.take(old,t+.02,b),"reordered packet ignored");
    GunSample re;re.parse(shot(2,t+.03));
    require(!f.take(re,t+.03,b),"restarted export is a new baseline");
    GunSample late;late.parse(shot(50,t+.04));
    require(!f.take(late,t+1,b),"stale rounds are consumed, not replayed");
    GunSample next;next.parse(shot(52,t+1.0));
    require(f.take(next,t+1.0,b)&&b.rounds==2,"resumes after stale packets");
    GunSample gap;gap.parse(shot(53,t+2.0));
    require(f.take(gap,t+2.0,b)&&b.rounds==1&&fabs(b.span-.02)<1e-9,"burst after idle gap is not spread over the gap");

    require(call("gun")=="[]","gun port empty");
    t=now();
    sendLocal(shot(40,t),CANOPY_GUN_PORT);Sleep(5);
    require(call("gun")=="[]","live baseline");
    sendLocal(shot(41,t+.001),CANOPY_GUN_PORT);sendLocal(shot(41,t+.002),CANOPY_GUN_PORT);
    sendLocal("garbage",CANOPY_GUN_PORT);sendLocal(shot(43,t+.003),CANOPY_GUN_PORT);Sleep(5);
    auto r=call("gun");
    require(bursts(r)==2 && r.starts_with("[[1,[10507.500,14503.250,851.500],[0.8944272,0.4472136,0.0000000],[120.500,60.250,-3.000],")
        && r.find("],[2,[")!=std::string::npos,"live bursts in order");
    require(call("gun")=="[]","bursts are not replayed");
    for(int i=0;i<40;i++)sendLocal(shot(44+i,t+.004+i*.0001),CANOPY_GUN_PORT);
    Sleep(5);
    char small[700]{};RVExtension(small,sizeof small,"gun");
    std::string first=small;
    require(first.size()<sizeof small && bursts(first)==3,"reply limited to its buffer");
    int rest=0;for(int i=0;i<20;i++){auto more=call("gun");rest+=bursts(more);}
    require(rest==37,"remaining bursts kept for later calls");
    require(call("eye")=="[]","camera unaffected by gun traffic");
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
    gunChecks();
    {
        PageState page;auto n=now();
        require(page.state(n)==-1,"page unknown before DCS reports");
        require(page.parse("P1 "+std::to_string(n)+" 1 6",n)&&page.state(n)==1&&page.display==6,"TGP page shown");
        require(!page.parse("P1 "+std::to_string(n-.01)+" 0 6",n)&&page.state(n)==1,"older page report ignored");
        require(!page.parse("P1 "+std::to_string(n)+" 2 6",n)&&!page.parse("P1 "+std::to_string(n)+" 1 6.5",n)
            &&!page.parse("P1 "+std::to_string(n)+" 1 6 x",n)&&!page.parse("P1 "+std::to_string(n-1)+" 0 -1",n),"invalid page reports");
        require(page.parse("P1 "+std::to_string(n+.01)+" 0 -1",n)&&page.state(n)==0,"TGP page closed");
        require(page.state(n+2)==-1,"silent export returns control to the keyboard");
    }
    auto stamp=std::to_string(now());
    sendLocal("V3 "+stamp+" 60 -22 8 42");
    Sleep(5);require(call("eye")=="[]","independent view never changes eye");
    require(call("view")=="[60.00000,-22.00000,8,42]","free camera");
    sendLocal("V3 "+stamp+" 0 91 5 42");Sleep(5);call("eye");
    require(call("view")=="[60.00000,-22.00000,8,42]","invalid view ignored");
    sendLocal("V3 "+std::to_string(now())+" 0 0 0 0");Sleep(5);call("eye");
    require(call("view")=="[]","camera off");
    require(!ObserverView{1,0,0,1}.active(1.5),"camera timeout");
    char tiny[3]={1,1,1};RVExtension(tiny,3,"gun");require(!strcmp(tiny,"[]"),"short gun buffer");
    closesocket(sender);call("close");
    require(call("ready")=="OK","reopen after scenario exit");call("close");
    printf("PASS - %d transport, packet validation, extension, gun and projection checks.\n",checks);
}
