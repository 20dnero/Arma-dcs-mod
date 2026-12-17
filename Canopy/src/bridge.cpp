#include "capture.h"
#include "fullscreen.h"
#include "observer.h"
#include "pages.h"
#include <share.h>
#include <array>
#include <numbers>
using namespace canopy;
constexpr double rad=std::numbers::pi/180.0;
struct Games {
    HWND d=nullptr,a=nullptr;
    static BOOL CALLBACK find(HWND w,LPARAM param){
        if(!IsWindowVisible(w))return TRUE;
        wchar_t title[2048]{};GetWindowTextW(w,title,2048);
        bool d=!wcscmp(title,L"DCS.Canopy"),a=wcsstr(title,L"Canopy.Altis")!=nullptr;
        if(!a&&!d)return TRUE;
        DWORD pid;GetWindowThreadProcessId(w,&pid);
        winrt::handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
        if(!h)return TRUE;
        wchar_t path[2048];DWORD n=2048;if(!QueryFullProcessImageNameW(h.get(),0,path,&n))return TRUE;
        auto& obj=*reinterpret_cast<Games*>(param);
        auto file=fs::path(path).filename();
        if(d&&!_wcsicmp(file.c_str(),L"DCS.exe"))obj.d=w;
        if(a&&!_wcsicmp(file.c_str(),L"arma3_x64.exe"))obj.a=w;
        return TRUE;
    }
};
struct Link {
    SOCKET eye=INVALID_SOCKET,info=INVALID_SOCKET;
    Pose pose;
    double hfov=0,lastSent=0,viewTime=0,seq=0;
    int current=-1,feedback=0;
    State state;
    ViewFeedback feedbackView;
    double glassTime=0;
    PageState page;
    void readEye(double t){
        for(int i=0;i<64;i++){
            char bytes[512];
            int n=recv(eye,bytes,sizeof bytes,0);
            if(n==SOCKET_ERROR)break;
            std::string_view packet(bytes,size_t(n));
            if(packet.starts_with("P1 ")){page.parse(packet,t);continue;}
            auto cut=packet.find('|');
            Pose next;
            if(!next.parse(packet.substr(0,cut),t)||(pose.fresh(t)&&next.t<=pose.t))continue;
            pose=next;
            CockpitFrame frame;
            if(cut==packet.npos || !frame.read(packet.substr(cut+1),pose)){
                glassTime=0;continue;
            }
            if(t-glassTime>.25)for(auto& entry:state.glass)entry={};
            for(int k=7;k>0;k--)state.glass[k]=state.glass[k-1];
            state.glass[0]=frame;glassTime=t;
        }
    }
    Link(){
        WSADATA ws{}; if(WSAStartup(MAKEWORD(2,2),&ws))throw std::runtime_error("Winsock failed");
        eye=openPort(49732);info=openPort(49733);
        if(eye==INVALID_SOCKET||info==INVALID_SOCKET)throw std::runtime_error("Canopy ports busy. Close the other compositor.");
        state.control[2]=float(tan(39*rad));state.control[3]=1;
    }
    ~Link(){closesocket(eye);closesocket(info);WSACleanup();}
    void zoom(double t,double f){
        if(!std::isfinite(f)||f<5||f>165)return;
        if(fabs(f-hfov)>.01 || t-lastSent>.15) {
            char text[96];int n=snprintf(text,sizeof text,"Z1 %.6f %.4f",t,f);auto dest=local(49731);
            sendto(eye,text,n,0,(sockaddr*)&dest,sizeof dest);
            lastSent=t; hfov=f;
        }
        state.control[2]=float(tan(.5*f*rad));
    }
    void update(double t){
        readEye(t);
        for(int i=0;i<128;i++){
            char buf[400];int n=recv(info,buf,sizeof buf,0);if(n<0)break;
            std::string_view v(buf,size_t(n));
            if(v.starts_with("R3 ")){feedbackView.parse(v,t);continue;}
            if(!v.starts_with("A1 "))continue;
            v.remove_prefix(3);double val[10]{};bool ok=true;
            for(auto& x:val)if(!number(v,x)){ok=false;break;}
            if(!ok||!v.empty()||val[0]<0||val[0]>=64||floor(val[0])!=val[0]||val[1]<.01||val[2]<.01||
               val[1]>16||val[2]>16||val[9]<0||val[9]>1e9)continue;
            View m{};double dd=0,uu=0,du=0;
            for(int j=0;j<3;j++){double d=val[3+j],u=val[6+j];m.d[j]=float(d);m.u[j]=float(u);dd+=d*d;uu+=u*u;du+=d*u;}
            if(fabs(dd-1)>.01||fabs(uu-1)>.01||fabs(du)>.01)continue;
            current=int(val[0]);m.d[3]=float(val[1]);m.u[3]=float(val[2]);
            state.views[current]=state.views[64]=m;seq=val[9];viewTime=t;++feedback;
        }
    }
};
// Read only the nine camera texels and the Arma frame mark, asynchronously.
// The vertex shader decodes the current image directly on the GPU.
struct Meter {
    struct Slot{com_ptr<ID3D11Texture2D> buf;bool busy=false;};
    Slot ring[4];int write=0;
    int good=0,bad=0,marks=0,tag=-1,observers=0;
    double values[9]{},delta=0;
    void measure(Gpu& g,Capture& d,Capture& a,Link& l,double t){
        auto ctx=g.ctx.get();
        for(int j=0;j<4;++j){
            auto& r=ring[(write+j)%4];if(!r.busy)continue;
            D3D11_MAPPED_SUBRESOURCE m{};
            HRESULT hr=ctx->Map(r.buf.get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
            if(hr==DXGI_ERROR_WAS_STILL_DRAWING)continue;check_hresult(hr);
            auto bytes=(BYTE*)m.pData;
            bool ok=true;
            for(int k=0;k<9;k++){
                auto b=bytes+k*4;
                if(abs(int(b[0])-173)>2)ok=false;
                values[k]=(double(b[2])*256+b[1])/65535.;
            }
            auto b=bytes+m.RowPitch+2*4;
            tag=-1;bool observer=false;
            if(b[6*20+2]>200&&b[7*20+2]<50){
                observer=b[9*20+2]>128;observers+=observer;
                tag=0;for(int i=0;i<6;i++)tag|=int(b[i*20+2]>128)<<i;
                ++marks;
            }
            ctx->Unmap(r.buf.get(),0);r.busy=false;
            if(observer)tag=-1; // an observer frame carries no outside camera
            if(ok&&fabs(values[0]-.25)<.0001&&values[1]>.01&&values[1]<1){
                ++good;l.zoom(t,2*atan(values[1]*4)/rad);
                double dot=0;auto& view=l.state.views[tag<0?64:tag];
                for(int i=0;i<3;i++)dot+=(2*values[3+i]-1)*view.d[i];
                delta=acos(std::clamp(dot,-1.,1.))/rad;
            }else ++bad;
        }
        auto& r=ring[write];
        if(r.busy)return;
        if(!r.buf)r.buf=g.texture(64,2,true);
        D3D11_BOX first{96,3,0,105,4,1},second{96,2,0,151,3,1};
        ctx->CopySubresourceRegion(r.buf.get(),0,0,0,0,d.tex.get(),0,&first);
        ctx->CopySubresourceRegion(r.buf.get(),0,0,1,0,a.tex.get(),0,&second);
        r.busy=true;write=(write+1)%4;
    }
};
int run(int argc,wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if(argc==2 && !wcscmp(argv[1],L"--check-camera")){
        Observer o;
        o.window=CreateWindowW(L"STATIC",L"Canopy input check",WS_POPUP,0,0,1,1,nullptr,nullptr,nullptr,nullptr);
        double x=0,y=0;
        bool ok=o.window&&o.poll(now(),x,y);
        printf("Warthog connected=%d filtered axes %.4f %.4f\n",int(ok),x,y);
        printf("X56 connected=%d\n",int(o.flightOnline));
        if(o.flight)o.flight->Unacquire();
        if(o.stick)o.stick->Unacquire();
        DestroyWindow(o.window);return ok?0:2;
    }
    if(!cap::GraphicsCaptureSession::IsSupported())throw std::runtime_error("Windows Graphics Capture unavailable");
    const auto root=fs::absolute(argv[0]).parent_path().parent_path();
    auto shader=root/L"src"/L"blend.hlsl",routing=root/L"src"/L"route.hlsl";
    bool diag=false,warp=true,check=false,full=false;
    double limit=0;
    for(int i=1;i<argc;i++){
        std::wstring arg=argv[i];
        if(arg==L"--diagnose")diag=true;
        else if(arg==L"--check")check=true;
        else if(arg==L"--fullscreen")full=true;
        else if(arg==L"--baseline")shader=root/L"DCS"/L"Baseline"/L"blend.hlsl";
        else if(arg==L"--log"){
            FILE* f=nullptr;
            freopen_s(&f,"frames.log","w",stdout);
            freopen_s(&f,"errors.log","w",stderr);
        }
        else if(arg==L"--no-warp")warp=false;
        else if(arg==L"--seconds"&&i+1<argc)limit=_wtof(argv[++i]);
    }
    setvbuf(stdout,nullptr,_IONBF,0);
    if(check){Gpu gpu;Router testRouter(gpu,routing);Display show(gpu,shader);puts("D3D11 device, WGC support, shader compilation and swap chain OK.");return 0;}
    puts("Canopy | Altis  -  waiting for DCS.Canopy and Arma 3. Ctrl+Alt+F9 toggles the view. Ctrl+Alt+F10 exits Canopy.");
    Games games;auto start=now();
    while(!(games.a&&games.d)){
        games={}; EnumWindows(Games::find,reinterpret_cast<LPARAM>(&games));if(now()-start>360)throw std::runtime_error("Timed out waiting for the two local test windows.");
        Sleep(200);
    }
    Borderless mode(games.d);
    if(full)mode.set(true);
    Link l;Gpu gpu;Display display(gpu,shader,games.d);Router router(gpu,routing);
    winrt::handle wake(CreateEventW(nullptr,FALSE,FALSE,nullptr));
    Capture d(gpu,games.d,wake.get()),a(gpu,games.a,wake.get());
    Meter meter;
    bool enabled=true,exit=false;
    RegisterHotKey(display.wnd,1,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,VK_F9);
    RegisterHotKey(display.wnd,2,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,VK_F10);
    RegisterHotKey(display.wnd,3,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,VK_F11);
    Observer observer;observer.window=display.wnd;
    bool revised=shader.parent_path().filename()==L"src";
    observer.open=false;
    observer.loadReticleBinding();
    bool fallbackDown=false;
    int lastPage=-1;
    DWORD gamePID=0;
    GetWindowThreadProcessId(games.d,&gamePID);
    auto focused=[&](){
        DWORD pid=0;
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        return gamePID!=0 && pid==gamePID;
    };
    auto toggle=[&](){
        observer.open=!observer.open;
        if(observer.open)observer.reset();
        else {observer.reticle.clear();observer.reticleBinding.cancel();}
        printf("Camera requested=%d\n",int(observer.open));
    };
    // Canopy's TGP page, redrawn only when its content changes.
    Canvas tgpCanvas(512,512);
    std::vector<uint32_t> tgpPixels;
    TgpPage tgpLast;bool tgpDrawn=false;
    auto tgpPage=[&](double t){
        TgpPage p;
        p.mode=observer.mode;p.zoom=observer.zoom;p.narrow=observer.narrow;p.online=observer.online;
        auto& feed=l.feedbackView;
        bool live=observer.sending && t-feed.time<.4;
        p.area=live && feed.pinned;
        if(!live && !observer.sending)observer.reticle.clear();
        // Reticle confirmation is deliberately local to this page. The view feed
        // and its AREA/INR state are left unchanged.
        p.reticleConfirmed=live && observer.reticle.active;
        p.reticleStep=p.reticleConfirmed?observer.reticle.step(t):0;
        p.bindTms=observer.reticleBinding.learning;
        if(p.area){
            // Range is shown to a tenth of a nautical mile, the rest to a metre.
            p.range=feed.range<0?-1:std::round(feed.range/185.2)*185.2;
            p.height=std::round(feed.elevation);p.east=std::round(feed.east);p.north=std::round(feed.north);
        }
        auto& f=l.state.glass[0];
        if(live && f.headUp[3]>.5){
            // Aircraft axes in the Arma frame, as the HUD cue uses them.
            double r[3]{f.right[0],f.right[1],f.right[2]},u[3]{f.up[0],f.up[1],f.up[2]},d[3]{feed.x,feed.y,feed.z};
            double n[3]{u[1]*r[2]-u[2]*r[1],u[2]*r[0]-u[0]*r[2],u[0]*r[1]-u[1]*r[0]};
            auto dot=[](const double* a,const double* b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
            p.aimed=true;
            p.heading=atan2(d[0],d[1])/rad;
            p.azimuth=atan2(dot(d,r),dot(d,n))/rad;
            p.elevation=asin(std::clamp(dot(d,u),-1.,1.))/rad;
        }
        // Quantize what moves every frame, so the page is redrawn only when it would look different.
        auto step=[](double v,double q){return std::round(v/q)*q;};
        p.heading=step(p.heading,.5);p.azimuth=step(p.azimuth,.5);p.elevation=step(p.elevation,.5);
        if(tgpDrawn && p==tgpLast)return;
        tgpLast=p;tgpDrawn=true;
        drawTgp(tgpCanvas,p);
        tgpCanvas.pack(tgpPixels);
        display.page(tgpPixels.data(),512);
    };
    if(revised)for(int id=4;id<=8;++id)
        if(!RegisterHotKey(display.wnd,id,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,VK_F8-(id-4)))
            fprintf(stderr,"Camera hotkey Ctrl+Alt+F%d unavailable\n",12-id);
    double last=now(),begin=last,live=0,prior=0;
    int frames=0,shots=0;
    std::vector<double> gaps;
    l.state.control[3]=warp?1.f:0.f;
    while(IsWindow(games.d)&&IsWindow(games.a)&&!exit){
        HANDLE event=wake.get();MsgWaitForMultipleObjectsEx(1,&event,60,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT || (msg.message==WM_HOTKEY&&msg.wParam==2))exit=true;
            if(msg.message==WM_HOTKEY&&msg.wParam==1)enabled=!enabled;
            if(msg.message==WM_HOTKEY&&msg.wParam==3)mode.set(!mode.active);
            if(msg.message==WM_HOTKEY && focused()){
                if(msg.wParam==4)toggle();
                if(msg.wParam==5 && observer.open)observer.setZoom((observer.stepIndex+1)%3);
                if(msg.wParam==6 && observer.open)observer.mode=(observer.mode+1)%3;
                if(msg.wParam==7 && observer.open)observer.learnReticleBinding();
                if(msg.wParam==8 && observer.open && observer.sending){
                    if(observer.reticle.active)observer.reticle.clear();
                    else observer.reticle.confirm(now());
                }
            }
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        double t=now();if(limit>0&&t-begin>=limit)break;
        l.update(t);
        bool fresh=d.get();
        if(a.get())router.route(a.view.get(),a.width,a.height);
        bool allowed=enabled && IsWindowVisible(games.d) && !IsIconic(games.d) && !IsIconic(games.a) &&
                     t-d.last<.55 && t-a.last<.55 && t-l.viewTime<.55 && l.seq>0;
        bool inGame=focused();
        bool fallback=revised && (GetAsyncKeyState(VK_CONTROL)&0x8000) &&
            (GetAsyncKeyState(VK_SHIFT)&0x8000) && (GetAsyncKeyState(VK_F8)&0x8000);
        if(fallback && !fallbackDown && inGame)toggle();
        fallbackDown=fallback;
        // Follow the DCS TGP page. The keyboard toggles still override until the page changes again.
        int tgp=l.page.state(t);
        if(revised && tgp>=0 && tgp!=lastPage){
            if(lastPage>=0 && bool(tgp)!=observer.open)toggle();
            else if(lastPage<0 && tgp==1 && !observer.open)toggle();
            lastPage=tgp;
        }
        observer.tick(t,l.eye,allowed && inGame && t-l.glassTime<.25,l.state.glass[0],l.feedbackView);
        if(!allowed)display.show(false);
        if(fresh && d.view && a.view && router.outside()){
            meter.measure(gpu,d,a,l,t);
            if(allowed){
                if(!live)live=t;
                fs::path shot;
                if(diag && shots<3 && t-live>std::array<double,3>{2.,10.,23.}[shots]){
                    shot=L"flight-"+std::to_wstring(++shots)+L".png";
                }
                display.show(true);
                auto& panel=l.state.panel;
                panel[2]=observer.open && t-l.glassTime<.25?1.f:0.f;panel[3]=float(a.height)/a.width;
                l.state.style[0]=float(observer.mode);l.state.style[1]=float(observer.zoom);
                l.state.style[2]=observer.online?1.f:0.f;
                auto& feed=l.feedbackView;
                auto& cue=l.state.direction;
                cue[0]=float(feed.x);cue[1]=float(feed.y);cue[2]=float(feed.z);
                cue[3]=observer.sending && t-feed.time<.4 ? (feed.pinned?2.f:1.f) : 0.f;
                l.state.style[3]=observer.narrow?1.f:0.f;
                if(panel[2]>.5)tgpPage(t);
                display.render(d,router.outside(),router.observer(),l.state,shot);
                ++frames;
                if(diag && !shot.empty() && GetForegroundWindow()==games.d){
                    DwmFlush();
                    auto r=clientBounds(display.wnd);
                    HDC screen=GetDC(nullptr);
                    int pink=0,black=0,total=0;
                    for(int row=1;row<6;++row)for(int col=1;col<12;++col){
                        POINT pt{r.left+(r.right-r.left)*col/12,r.top+(r.bottom-r.top)*row/6};
                        auto w=WindowFromPoint(pt);
                        if(w!=games.d && w!=display.wnd)continue;
                        auto c=GetPixel(screen,pt.x,pt.y);
                        if(c==CLR_INVALID)continue;
                        ++total;black+=(c==0);pink+=(GetRValue(c)>238 && GetBValue(c)>238 && GetGValue(c)<100);
                    }
                    ReleaseDC(nullptr,screen);
                    printf("Presentation check: game samples=%d pink=%d black=%d visible=%d origin=%ld,%ld\n",total,pink,black,IsWindowVisible(display.wnd),r.left,r.top);
                }
                if(prior)gaps.push_back((t-prior)*1000);prior=t;
            }else {prior=0;gpu.ctx->Flush();}
        }
        if(t-last>=2){
            double span=t-last;
            if(FILE* status=_fsopen("camera.log","a",_SH_DENYWR)){
                fprintf(status,"%.1fs panel=%d focus=%d allowed=%d sending=%d stick=%d camera=%.1f/s output=%.1f/s zoom=%dx yaw=%.2f pitch=%.2f x56=%d narrow=%d forward=%d pin=%d feedback=%d glass=%d tgp=%d/%d eye=%.4f,%.4f,%.4f\n",
                    t-begin,int(observer.open),int(inGame),int(allowed),int(observer.sending),int(observer.online),
                    meter.observers/span,frames/span,observer.zoom,observer.yaw,observer.pitch,int(observer.flightOnline),int(observer.narrow),int(observer.forward),int(l.state.direction[3]==2),int(l.state.direction[3]>0),int(t-l.glassTime<.25),l.page.state(t),l.page.display,
                    l.state.glass[0].look[3],l.state.glass[0].right[3],l.state.glass[0].up[3]);
                fclose(status);
            }
            std::sort(gaps.begin(),gaps.end());
            auto pct=[&](size_t p){return gaps.empty()?0.:gaps[(gaps.size()-1)*p/100];};
            auto& m=l.state.views[64];
            printf("%.2f output=%.1f dcs=%.1f altis=%.1f SQF=%.1f gap50/95=%.1f/%.1fms seq=%.0f/%.0f hfov=%.2f meta=%d/%d tag=%d/%d tx=%.4f/%.4f turn=%.2f visible=%d observer=%.1f/s zoom=%.0f\n",
                t-begin,frames/span,d.count/span,a.count/span,l.feedback/span,pct(50),pct(95),
                l.pose.seq,l.seq,l.hfov,meter.good,meter.bad,meter.marks,meter.tag,meter.values[1]*4,m.d[3],meter.delta,int(display.visible),meter.observers/span,l.state.style[1]);
            if(diag)printf(" cam %.4f %.4f %.4f %.4f %.4f %.4f  vs  %.4f %.4f %.4f %.4f %.4f %.4f  stamp %.5f ty=%.5f\n",
                2*meter.values[3]-1,2*meter.values[4]-1,2*meter.values[5]-1,2*meter.values[6]-1,2*meter.values[7]-1,2*meter.values[8]-1,
                m.d[0],m.d[1],m.d[2],m.u[0],m.u[1],m.u[2],meter.values[0],meter.values[2]*4);
            gaps.clear();l.feedback=frames=a.count=d.count=meter.good=meter.bad=meter.marks=meter.observers=0;last=t;
        }
    }
    display.show(false);puts("Canopy closed.");return 0;
}
int wmain(int argc,wchar_t** argv){
    try{return run(argc,argv);}
    catch(winrt::hresult_error const& e){fprintf(stderr,"Graphics error %08X: %ls\n",unsigned(e.code().value),e.message().c_str());}
    catch(std::exception const& e){fprintf(stderr,"Canopy error: %s\n",e.what());}
    return 1;
}
