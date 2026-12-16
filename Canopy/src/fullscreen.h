#pragma once
// Keep the game's own client and the overlay on the same physical pixels. No exclusive swap chain.
struct Borderless {
    HWND wnd;
    WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
    LONG_PTR oldStyle=0;
    bool active=false;
    explicit Borderless(HWND game):wnd(game){}
    void set(bool on){
        if(active==on||!IsWindow(wnd))return;
        if(on){
            MONITORINFO mon{sizeof(MONITORINFO)};
            if(!GetMonitorInfoW(MonitorFromWindow(wnd,MONITOR_DEFAULTTONEAREST),&mon))return;
            RECT r=mon.rcMonitor;
            if(!GetWindowPlacement(wnd,&placement))return;
            oldStyle=GetWindowLongPtrW(wnd,GWL_STYLE);
            LONG_PTR style=(oldStyle & ~LONG_PTR(WS_OVERLAPPEDWINDOW)) | WS_POPUP;
            SetLastError(0);
            if(!SetWindowLongPtrW(wnd,GWL_STYLE,style) && GetLastError()!=0){
                fprintf(stderr,"Cannot set borderless mode. Both games and Canopy should run at the same privilege level.\n");return;
            }
            active=true;
            if(!SetWindowPos(wnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
                             SWP_NOACTIVATE|SWP_NOZORDER|SWP_FRAMECHANGED|SWP_NOOWNERZORDER))set(false);
        }else {
            SetWindowLongPtrW(wnd,GWL_STYLE,oldStyle);
            SetWindowPlacement(wnd,&placement);
            SetWindowPos(wnd,nullptr,0,0,0,0,SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOMOVE|SWP_NOSIZE|SWP_FRAMECHANGED);
            active=false;
        }
        printf("Borderless %s\n",active?"on":"off");
    }
    ~Borderless(){set(false);}
};
