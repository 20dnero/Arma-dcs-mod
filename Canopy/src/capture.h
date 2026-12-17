#pragma once
#include "pose.h"
#include <d3d11_4.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <windows.graphics.capture.interop.h>
#include <string>
#include <stdexcept>
#include <vector>
#include <filesystem>
using winrt::com_ptr;
using winrt::check_hresult;
namespace cap=winrt::Windows::Graphics::Capture;
namespace dx=winrt::Windows::Graphics::DirectX;
namespace fs=std::filesystem;
using Direct=dx::Direct3D11::IDirect3DDevice;
constexpr auto fmt=DXGI_FORMAT_B8G8R8A8_UNORM;

struct Gpu {
    com_ptr<ID3D11Device> dev;
    com_ptr<ID3D11DeviceContext> ctx;
    Direct device{nullptr};
    Gpu(){
        check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                      nullptr,0,D3D11_SDK_VERSION,dev.put(),nullptr,ctx.put()));
        ctx.as<ID3D11Multithread>()->SetMultithreadProtected(TRUE);
        com_ptr<IInspectable> inspect;
        check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dev.as<IDXGIDevice>().get(),inspect.put()));
        device=inspect.as<Direct>();
    }
    com_ptr<ID3D11Texture2D> texture(UINT w,UINT h,bool read=false) {
        D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Format=fmt;d.Usage=read?D3D11_USAGE_STAGING:D3D11_USAGE_DEFAULT;
        d.BindFlags=read?0:D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags=read?D3D11_CPU_ACCESS_READ:0;
        com_ptr<ID3D11Texture2D> tex;check_hresult(dev->CreateTexture2D(&d,nullptr,tex.put()));return tex;
    }
    void save(ID3D11Texture2D* src,const fs::path& name){
        // Explicit diagnostics only. The flight path never transfers a full frame to the CPU.
        D3D11_TEXTURE2D_DESC d;src->GetDesc(&d);
        auto copy=texture(d.Width,d.Height,true);ctx->CopyResource(copy.get(),src);
        auto fac=winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
        com_ptr<IWICStream> stream;check_hresult(fac->CreateStream(stream.put()));
        check_hresult(stream->InitializeFromFilename(name.c_str(),GENERIC_WRITE));
        com_ptr<IWICBitmapEncoder> enc;check_hresult(fac->CreateEncoder(GUID_ContainerFormatPng,nullptr,enc.put()));
        check_hresult(enc->Initialize(stream.get(),WICBitmapEncoderNoCache));
        com_ptr<IWICBitmapFrameEncode> frame;check_hresult(enc->CreateNewFrame(frame.put(),nullptr));
        check_hresult(frame->Initialize(nullptr));check_hresult(frame->SetSize(d.Width,d.Height));
        auto pixel=GUID_WICPixelFormat32bppBGRA;check_hresult(frame->SetPixelFormat(&pixel));
        D3D11_MAPPED_SUBRESOURCE m{};check_hresult(ctx->Map(copy.get(),0,D3D11_MAP_READ,0,&m));
        auto hr=frame->WritePixels(d.Height,m.RowPitch,m.RowPitch*d.Height,(BYTE*)m.pData);
        ctx->Unmap(copy.get(),0);check_hresult(hr);check_hresult(frame->Commit());check_hresult(enc->Commit());
    }
};
inline RECT clientBounds(HWND w){
    RECT rc{};GetClientRect(w,&rc);
    POINT top{};ClientToScreen(w,&top);OffsetRect(&rc,top.x,top.y);return rc;
}
struct Capture {
    Gpu& gpu;
    HWND wnd;
    cap::GraphicsCaptureItem item{nullptr};
    cap::Direct3D11CaptureFramePool pool{nullptr};
    cap::GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::SizeInt32 size{};
    winrt::event_token tok{};
    com_ptr<ID3D11Texture2D> tex;
    com_ptr<ID3D11ShaderResourceView> view;
    UINT width=0,height=0;
    double last=0;
    int count=0;
    Capture(Gpu& g,HWND w,HANDLE ev):gpu(g),wnd(w) {
        auto factory=winrt::get_activation_factory<cap::GraphicsCaptureItem,IGraphicsCaptureItemInterop>();
        check_hresult(factory->CreateForWindow(w,winrt::guid_of<cap::GraphicsCaptureItem>(),winrt::put_abi(item)));
        size=item.Size();
        pool=cap::Direct3D11CaptureFramePool::CreateFreeThreaded(g.device,dx::DirectXPixelFormat::B8G8R8A8UIntNormalized,2,size);
        session=pool.CreateCaptureSession(item);
        session.IsCursorCaptureEnabled(false);
        tok=pool.FrameArrived([ev](auto&&,auto&&)noexcept{ SetEvent(ev); });
        session.StartCapture();
    }
    ~Capture(){try{pool.FrameArrived(tok);session.Close();pool.Close();}catch(...){}}
    bool get(){
        auto frame=pool.TryGetNextFrame();
        if(!frame)return false;
        if(auto newer=pool.TryGetNextFrame())frame=std::move(newer);
        auto sz=frame.ContentSize();
        if(sz.Width<100||sz.Height<100)return false;
        if(size.Width!=sz.Width || size.Height!=sz.Height){
            frame.Close();size=sz;pool.Recreate(gpu.device,dx::DirectXPixelFormat::B8G8R8A8UIntNormalized,2,size);return false;
        }
        RECT bounds{};
        if(FAILED(DwmGetWindowAttribute(wnd,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof bounds)))GetWindowRect(wnd,&bounds);
        RECT c=clientBounds(wnd);
        long ww=c.right-c.left,hh=c.bottom-c.top;
        if(ww<260||hh<200||ww>sz.Width||hh>sz.Height)return false;
        UINT x=UINT(std::clamp<long>(c.left-bounds.left,0,sz.Width-ww));
        UINT y=UINT(std::clamp<long>(c.top-bounds.top,0,sz.Height-hh));
        if(width!=UINT(ww)||height!=UINT(hh)){
            width=UINT(ww);height=UINT(hh);tex=gpu.texture(width,height);view=nullptr;
            check_hresult(gpu.dev->CreateShaderResourceView(tex.get(),nullptr,view.put()));
            printf("Capture %dx%d, client %ux%u at %u,%u\n",sz.Width,sz.Height,width,height,x,y);
        }
        auto access=frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        com_ptr<ID3D11Texture2D> src;check_hresult(access->GetInterface(__uuidof(ID3D11Texture2D),src.put_void()));
        D3D11_BOX box{x,y,0,x+width,y+height,1};
        gpu.ctx->CopySubresourceRegion(tex.get(),0,0,0,0,src.get(),0,&box);
        frame.Close();last=canopy::now();++count;return true;
    }
};
inline com_ptr<ID3DBlob> compile(const fs::path& file,const char* entry,const char* type) {
    com_ptr<ID3DBlob> result,errors;
    auto hr=D3DCompileFromFile(file.c_str(),nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,entry,type,
                 D3DCOMPILE_OPTIMIZATION_LEVEL3,0,result.put(),errors.put());
    if(errors)fprintf(stderr,"%s\n",(char*)errors->GetBufferPointer());check_hresult(hr);
    return result;
}
struct View {float d[4]{},u[4]{};};
// Last eight DCS samples. Match by the actual rendered eye orientation on the GPU.
struct CockpitFrame {
    float right[4]{},up[4]{},look[4]{},headUp[4]{};
    bool read(std::string_view v,const canopy::Pose& pose){
        if(!v.starts_with("D2 "))return false;
        v.remove_prefix(3);
        double data[9];
        for(auto& n:data)if(!canopy::number(v,n)||fabs(n)>1.01)return false;
        if(!v.empty())return false;
        double rr=0,uu=0,ru=0;
        for(int i=0;i<3;i++){
            double r=data[3+i],u=data[6+i];
            rr+=r*r;uu+=u*u;ru+=r*u;
            right[i]=float(r);up[i]=float(u);
            look[i]=float(pose.d[i]);headUp[i]=float(pose.u[i]);
        }
        if(fabs(rr-1)>.005||fabs(uu-1)>.005||fabs(ru)>.005)return false;
        right[3]=float(data[1]);up[3]=float(data[2]);look[3]=float(data[0]);headUp[3]=1;
        return true;
    }
};
struct State {View views[65]{};float control[4]{};float panel[4]{};float style[4]{};CockpitFrame glass[8]{};float direction[4]{};};
// Preserve the newest valid frame of each view independently.
struct Router {
    Gpu& g;
    com_ptr<ID3D11VertexShader> routeVS[2];
    com_ptr<ID3D11PixelShader> copyPS;
    com_ptr<ID3D11Texture2D> tex[2];
    com_ptr<ID3D11ShaderResourceView> view[2];
    com_ptr<ID3D11RenderTargetView> rtv[2];
    UINT width=0,height=0;
    Router(Gpu& gpu,const fs::path& shader):g(gpu){
        for(int i=0;i<2;++i){
            auto v=compile(shader,i?"VSObserver":"VSOutside","vs_5_0");
            check_hresult(g.dev->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,routeVS[i].put()));
        }
        auto p=compile(shader,"PSCopy","ps_5_0");
        check_hresult(g.dev->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,copyPS.put()));
    }
    ID3D11ShaderResourceView* outside()const{return view[0].get();}
    ID3D11ShaderResourceView* observer()const{return view[1].get();}
    void route(ID3D11ShaderResourceView* frame,UINT w,UINT h){
        auto ctx=g.ctx.get();
        if(w!=width||h!=height){
            D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;d.Format=fmt;
            d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
            for(int k=0;k<2;k++){
                tex[k]=nullptr;view[k]=nullptr;rtv[k]=nullptr;
                check_hresult(g.dev->CreateTexture2D(&d,nullptr,tex[k].put()));
                check_hresult(g.dev->CreateShaderResourceView(tex[k].get(),nullptr,view[k].put()));
                check_hresult(g.dev->CreateRenderTargetView(tex[k].get(),nullptr,rtv[k].put()));
                float black[4]{0,0,0,1};ctx->ClearRenderTargetView(rtv[k].get(),black);
            }
            width=w;height=h;
        }
        D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};ctx->RSSetViewports(1,&vp);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShaderResources(0,1,&frame);ctx->PSSetShaderResources(0,1,&frame);
        ctx->PSSetShader(copyPS.get(),nullptr,0);
        for(int k=0;k<2;k++){
            ID3D11RenderTargetView* target=rtv[k].get();ctx->OMSetRenderTargets(1,&target,nullptr);
            ctx->VSSetShader(routeVS[k].get(),nullptr,0);ctx->Draw(3,0);
        }
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ID3D11ShaderResourceView* none=nullptr;ctx->VSSetShaderResources(0,1,&none);ctx->PSSetShaderResources(0,1,&none);
    }
};
struct Display {
    Gpu& g;
    HWND wnd=nullptr;
    com_ptr<IDXGISwapChain1> sc;
    com_ptr<ID3D11RenderTargetView> rtv;
    com_ptr<ID3D11VertexShader> vs;
    com_ptr<ID3D11PixelShader> ps;
    com_ptr<ID3D11Buffer> cb;
    com_ptr<ID3D11SamplerState> ss;
    com_ptr<ID3D11Texture2D> symbols;
    com_ptr<ID3D11ShaderResourceView> symbolView;
    UINT symbolSize=0;
    RECT rc{};
    bool visible=false;
    Display(Gpu& gpu,const fs::path& shader,HWND owner=nullptr):g(gpu) {
        auto v=compile(shader,"VS","vs_5_0"),p=compile(shader,"PS","ps_5_0");
        check_hresult(g.dev->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,vs.put()));
        check_hresult(g.dev->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,ps.put()));
        D3D11_BUFFER_DESC b{};b.ByteWidth=sizeof(State);b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check_hresult(g.dev->CreateBuffer(&b,nullptr,cb.put()));
        D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc=D3D11_COMPARISON_NEVER;sd.MaxLOD=0;check_hresult(g.dev->CreateSamplerState(&sd,ss.put()));
        WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"CanopyLocalDisplay";
        wc.lpfnWndProc=[](HWND w,UINT msg,WPARAM a,LPARAM l)->LRESULT{
            if(msg==WM_NCHITTEST)return HTTRANSPARENT;
            if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
            if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}return DefWindowProcW(w,msg,a,l);
        };
        RegisterClassW(&wc);
        wnd=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT|WS_EX_LAYERED,
            wc.lpszClassName,L"Canopy | Altis",WS_POPUP,0,0,32,32,owner,nullptr,wc.hInstance,nullptr);
        if(!wnd)winrt::throw_last_error();
        if(!SetLayeredWindowAttributes(wnd,0,255,LWA_ALPHA))winrt::throw_last_error();
        com_ptr<IDXGIAdapter> adapter;check_hresult(g.dev.as<IDXGIDevice>()->GetAdapter(adapter.put()));
        com_ptr<IDXGIFactory2> fac;check_hresult(adapter->GetParent(__uuidof(IDXGIFactory2),fac.put_void()));
        DXGI_SWAP_CHAIN_DESC1 desc{};desc.Width=desc.Height=32;desc.Format=fmt;desc.SampleDesc.Count=1;
        desc.BufferCount=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        check_hresult(fac->CreateSwapChainForHwnd(g.dev.get(),wnd,&desc,nullptr,nullptr,sc.put()));
        fac->MakeWindowAssociation(wnd,DXGI_MWA_NO_ALT_ENTER);
        g.dev.as<IDXGIDevice1>()->SetMaximumFrameLatency(1);
    }
    ~Display(){if(IsWindow(wnd))DestroyWindow(wnd);}
    // Canopy's own display page (pages.h), premultiplied BGRA, square.
    void page(const uint32_t* pixels,UINT size){
        if(size!=symbolSize){
            D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=size;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
            d.Format=fmt;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            symbols=nullptr;symbolView=nullptr;
            check_hresult(g.dev->CreateTexture2D(&d,nullptr,symbols.put()));
            check_hresult(g.dev->CreateShaderResourceView(symbols.get(),nullptr,symbolView.put()));
            symbolSize=size;
        }
        g.ctx->UpdateSubresource(symbols.get(),0,nullptr,pixels,size*4,0);
    }
    void show(bool yes){
        if(yes==visible && !!IsWindowVisible(wnd)==yes)return;
        if(yes){
            ShowWindow(wnd,SW_SHOWNOACTIVATE);
            if(!IsWindowVisible(wnd))ShowWindow(wnd,SW_SHOWNOACTIVATE);
            SetWindowPos(wnd,HWND_TOP,0,0,0,0,SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE|SWP_SHOWWINDOW);
        }
        else ShowWindow(wnd,SW_HIDE);
        visible=IsWindowVisible(wnd)!=FALSE;
    }
    void render(Capture& d,ID3D11ShaderResourceView* world,ID3D11ShaderResourceView* observer,State& state,const fs::path& snap){
        auto r=clientBounds(d.wnd);
        if(r.right-r.left!=long(d.width)||r.bottom-r.top!=long(d.height))return;
        if(!EqualRect(&r,&rc)){
            if(r.right-r.left!=rc.right-rc.left || r.bottom-r.top!=rc.bottom-rc.top){
                g.ctx->OMSetRenderTargets(0,nullptr,nullptr); rtv=nullptr;
                check_hresult(sc->ResizeBuffers(0,d.width,d.height,DXGI_FORMAT_UNKNOWN,0));
                com_ptr<ID3D11Texture2D> back;check_hresult(sc->GetBuffer(0,__uuidof(ID3D11Texture2D),back.put_void()));
                check_hresult(g.dev->CreateRenderTargetView(back.get(),nullptr,rtv.put()));
            }
            rc=r;SetWindowPos(wnd,nullptr,r.left,r.top,d.width,d.height,SWP_NOACTIVATE|SWP_NOZORDER);
        }
        auto ctx=g.ctx.get();
        state.control[0]=float(d.width);state.control[1]=float(d.height);
        ctx->UpdateSubresource(cb.get(),0,nullptr,&state,0,0);
        D3D11_VIEWPORT vp{0,0,float(d.width),float(d.height),0,1};ctx->RSSetViewports(1,&vp);
        ID3D11RenderTargetView* output=rtv.get();ctx->OMSetRenderTargets(1,&output,nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.get(),nullptr,0);ctx->PSSetShader(ps.get(),nullptr,0);
        ID3D11ShaderResourceView* src[]={d.view.get(),world,observer,symbolView.get()};
        ctx->VSSetShaderResources(0,4,src);ctx->PSSetShaderResources(0,4,src);
        ID3D11Buffer* constants=cb.get();ctx->VSSetConstantBuffers(0,1,&constants);ctx->PSSetConstantBuffers(0,1,&constants);
        ID3D11SamplerState* sampler=ss.get();ctx->PSSetSamplers(0,1,&sampler);
        ctx->Draw(3,0);
        ID3D11ShaderResourceView* none[]={nullptr,nullptr,nullptr,nullptr};ctx->VSSetShaderResources(0,4,none);ctx->PSSetShaderResources(0,4,none);
        if(!snap.empty()){
            com_ptr<ID3D11Texture2D> back;check_hresult(sc->GetBuffer(0,__uuidof(ID3D11Texture2D),back.put_void()));
            g.save(back.get(),snap);
        }
        check_hresult(sc->Present(0,0));
    }
};
