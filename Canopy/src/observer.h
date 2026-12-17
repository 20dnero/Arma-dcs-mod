#pragma once
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include "reticle.h"
#include <string>
#pragma comment(lib,"dinput8.lib")
#pragma comment(lib,"dxguid.lib")

// Snapshot of the user's two centered Warthog axes. Approximate the DCS
// curve by blending linear and cubic response after deadzone removal.
inline double filteredAxis(double x){
    constexpr double deadzone=.03,curve=.30,saturationX=1,saturationY=.30;
    double a=std::clamp((fabs(x)-deadzone)/(saturationX-deadzone),0.,1.);
    return std::copysign(saturationY*a*(1-curve+curve*a*a),x);
}

struct Observer {
    winrt::com_ptr<IDirectInput8W> api;
    winrt::com_ptr<IDirectInputDevice8W> stick,flight;
    HWND window{};
    double yaw=0,pitch=0,previous=0,retry=0,lastSend=0,neutralAt=0,repeatAt=0;
    bool open=false,online=false,sending=false,flightOnline=false,forward=true,narrow=false;
    int zoom=1,mode=0,token=0,serial=0,stepIndex=0,previousZoom=0;
    bool lastWide=false,lastReset=false;
    canopy::ReticleFeedback reticle;
    canopy::ReticleBinding reticleBinding;
    std::wstring reticleConfig;
    void loadReticleBinding(){
        wchar_t home[32768]{};
        DWORD n=GetEnvironmentVariableW(L"USERPROFILE",home,DWORD(sizeof home/sizeof *home));
        if(!n || n>=sizeof home/sizeof *home)return;
        reticleConfig=std::wstring(home)+L"\\Saved Games\\DCS.Canopy\\reticle.ini";
        UINT b=GetPrivateProfileIntW(L"Reticle",L"TmsForwardButton",0,reticleConfig.c_str());
        reticleBinding.setButton(b>=1&&b<=128?int(b)-1:-1);
        printf("TGP reticle TMS Forward button=%d (0 means unbound)\n",reticleBinding.button+1);
    }
    void learnReticleBinding(){
        reticle.clear();
        reticleBinding.learn();
        puts("TGP reticle: press the desired X56 TMS Forward button after releasing other buttons.");
    }
    void pollReticle(double t,const DIJOYSTATE2* joy){
        auto event=reticleBinding.sample(joy?joy->rgbButtons:nullptr);
        if(event==canopy::ReticleBinding::Event::Bound){
            bool saved=!reticleConfig.empty() &&
                WritePrivateProfileStringW(L"Reticle",L"TmsForwardButton",
                    std::to_wstring(reticleBinding.button+1).c_str(),reticleConfig.c_str())!=0;
            printf("TGP reticle TMS Forward learned: button %d, saved=%d\n",reticleBinding.button+1,int(saved));
        }else if(event==canopy::ReticleBinding::Event::Press && open)reticle.confirm(t);
    }
    void reset(){
        forward=true;token=0;neutralAt=0;
        reticle.clear();reticleBinding.cancel();
    }
    void setZoom(int i){
        stepIndex=std::clamp(i,0,2);
        zoom=(1<<stepIndex)*(narrow?2:1);
    }
    void buttons(double t,bool more,bool less,bool change,bool home){
        if(change&&!lastWide){narrow=!narrow;setZoom(stepIndex);}
        if(home&&!lastReset)reset();
        int delta=int(more)-int(less);
        if(delta && (delta!=previousZoom||t>=repeatAt)){
            setZoom(stepIndex+delta);
            repeatAt=t+(delta==previousZoom?.24:.42);
        }
        previousZoom=delta;lastWide=change;lastReset=home;
    }
    static BOOL CALLBACK find(const DIDEVICEINSTANCEW* item,void* context){
        auto& o=*static_cast<Observer*>(context);
        auto match=[&](const wchar_t* name){
            return !_wcsicmp(item->tszProductName,name)||!_wcsicmp(item->tszInstanceName,name);
        };
        bool throttle=match(L"Throttle - HOTAS Warthog")||item->guidProduct.Data1==0x0404044f;
        bool x56=match(L"Saitek Pro Flight X-56 Rhino Stick")||match(L"Logitech X56 H.O.T.A.S. Stick")||
                 (wcsstr(item->tszProductName,L"X-56") && wcsstr(item->tszProductName,L"Stick"));
        if((!throttle&&!x56)||(throttle?bool(o.stick):bool(o.flight)))return DIENUM_CONTINUE;
        winrt::com_ptr<IDirectInputDevice8W> dev;
        if(FAILED(o.api->CreateDevice(item->guidInstance,dev.put(),nullptr)) ||
           FAILED(dev->SetDataFormat(&c_dfDIJoystick2)) ||
           FAILED(dev->SetCooperativeLevel(o.window,DISCL_NONEXCLUSIVE|DISCL_BACKGROUND)))return DIENUM_CONTINUE;
        if(throttle){
            for(DWORD offset:{DWORD(DIJOFS_X),DWORD(DIJOFS_Y)}){
                DIPROPRANGE r{{sizeof(DIPROPRANGE),sizeof(DIPROPHEADER),offset,DIPH_BYOFFSET},-32767,32767};
                if(FAILED(dev->SetProperty(DIPROP_RANGE,&r.diph)))return DIENUM_CONTINUE;
            }
            o.stick=std::move(dev);
        }else o.flight=std::move(dev);
        printf("Camera input %ls %s\n",item->tszProductName,throttle?"JOY_X JOY_Y China Hat 11/12":"DMS 11/13");
        return o.stick&&o.flight?DIENUM_STOP:DIENUM_CONTINUE;
    }
    bool poll(double t,double& x,double& y){
        if((!stick||!flight)&&t>=retry){
            retry=t+5;
            if(!api && FAILED(DirectInput8Create(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,IID_IDirectInput8W,api.put_void(),nullptr)))return false;
            api->EnumDevices(DI8DEVCLASS_GAMECTRL,find,this,DIEDFL_ATTACHEDONLY);
        }
        auto read=[](auto& dev,DIJOYSTATE2& state){
            if(!dev)return false;
            if(FAILED(dev->Acquire())||FAILED(dev->Poll())||FAILED(dev->GetDeviceState(sizeof state,&state))){
                dev=nullptr;state={};return false;
            }
            return true;
        };
        DIJOYSTATE2 throttle{},joy{};
        flightOnline=read(flight,joy);
        bool ready=read(stick,throttle);
        // DCS button numbers are one-based.
        buttons(t,joy.rgbButtons[10]!=0,joy.rgbButtons[12]!=0,throttle.rgbButtons[10]!=0,throttle.rgbButtons[11]!=0);
        pollReticle(t,flightOnline?&joy:nullptr);
        x=filteredAxis(throttle.lX/32767.);y=filteredAxis(throttle.lY/32767.);
        return ready;
    }
    void pan(double dt,double x,double y){
        double step=std::clamp(dt,0.,.05)*180./zoom;
        yaw=std::remainder(yaw+step*x,360.);
        pitch=std::clamp(pitch-step*y,-89.95,89.95);
    }
    void look(double x,double y,double z){
        constexpr double deg=57.29577951308232;
        yaw=atan2(x,y)*deg;
        pitch=std::clamp(atan2(z,hypot(x,y))*deg,-89.95,89.95);
    }
    void steer(double t,double x,double y,const CockpitFrame& f,const ViewFeedback& view){
        if(forward){
            auto& u=f.up;auto& r=f.right;
            look(u[1]*r[2]-u[2]*r[1],u[2]*r[0]-u[0]*r[2],u[0]*r[1]-u[1]*r[0]);
        }else if(token && view.token==token && t-view.time<.4){
            look(view.x,view.y,view.z);
        }
        if(x!=0||y!=0){
            reticle.clear();
            forward=false;token=0;neutralAt=t;
            pan(t-previous,x,y);
        }else if(!forward && !token && t-neutralAt>=.08){
            // One acquisition per release, even if the first packet is dropped.
            serial=serial%99999+1;token=serial;
        }
    }
    void tick(double t,SOCKET socket,bool focus,const CockpitFrame& f,const ViewFeedback& view){
        bool active=open&&focus;
        if(!active){reticle.clear();reticleBinding.cancel();}
        if(!active&&!sending)return;
        if(active==sending && t-lastSend<.008)return;
        double x=0,y=0;
        online=active&&poll(t,x,y);
        if(active)steer(t,x,y,f,view);
        previous=t;
        if(!active){
            if(stick)stick->Unacquire();
            if(flight)flight->Unacquire();
            previousZoom=0;flightOnline=false;
        }
        char packet[128];
        // The image mode tells Arma which thermal look to render for this camera.
        int n=snprintf(packet,sizeof packet,"V3 %.6f %.5f %.5f %d %d %d",t,yaw,pitch,active?zoom:0,token,std::clamp(mode,0,2));
        auto dest=canopy::local(49731);
        sendto(socket,packet,n,0,(sockaddr*)&dest,sizeof dest);
        sending=active;lastSend=t;
    }
};
