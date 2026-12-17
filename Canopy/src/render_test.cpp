// Headless regression test for the shipping shaders. No game, capture session or desktop input.
#include "capture.h"
#include "observer.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <array>
using namespace std;
static int countTests=0;
static void test(bool expr,const char* why){
    if(!expr)throw runtime_error(why);
    ++countTests;
}
static string read(const fs::path& f){ifstream in(f);test(bool(in),"shader source missing");ostringstream b;b<<in.rdbuf();return b.str();}
static com_ptr<ID3DBlob> harness(const string& source){
    com_ptr<ID3DBlob> result,error;
    auto hr=D3DCompile(source.data(),source.size(),"test",nullptr,nullptr,"Test","ps_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,result.put(),error.put());
    if(error)cerr<<(char*)error->GetBufferPointer();
    check_hresult(hr);return result;
}
struct Pixel { unsigned char b,g,r,a; };
static_assert(sizeof(Pixel)==4);
static constexpr unsigned W=256,H=144;
static int validate(const fs::path& root){
    test(filteredAxis(.03)==0 && filteredAxis(-.025)==0,"deadzone");
    test(fabs(filteredAxis(1)-.30)<1e-8 && fabs(filteredAxis(-1)+.30)<1e-8,"axis limits");
    test(fabs(filteredAxis(.515)-.11625)<1e-8,"midpoint curve");
    Observer camera;
    camera.yaw=0;camera.pitch=0;
    camera.pan(.02,.3,-.3);
    test(fabs(camera.yaw-1.08)<1e-8 && fabs(camera.pitch-1.08)<1e-8,"right and up");
    camera.zoom=4;camera.pan(.02,-.3,.3);
    test(fabs(camera.yaw-.81)<1e-8 && fabs(camera.pitch-.81)<1e-8,"zoom compensation");
    camera.yaw=179.99;camera.pitch=89.94;camera.pan(.1,.3,-.3);
    test(camera.yaw<0 && camera.pitch==89.95,"pan wraps and pitch clamps");
    Observer o;
    CockpitFrame basis{};basis.right[0]=1;basis.up[2]=1;
    ViewFeedback sample;
    o.steer(1,0,0,basis,sample);
    test(o.forward && o.yaw==0 && o.pitch==0,"initial forward view");
    basis.right[0]=0;basis.right[1]=-1;
    o.steer(2,0,0,basis,sample);
    test(abs(o.yaw-90)<.001,"follows aircraft turn");
    o.previous=2;o.steer(2.02,.3,.3,basis,sample);
    test(!o.forward && !o.token && o.pitch<0 && o.yaw>90,"manual takeover");
    o.steer(2.2,0,0,basis,sample);
    test(o.token==1,"request one surface hold");
    test(sample.parse("R3 1 0 0.8 -0.6 1",2.25)&&sample.pinned,"surface hold");
    test(!sample.parse("R3 1 0 4 0 1",2.25),"reject invalid orientation");
    o.steer(2.26,0,0,basis,sample);
    test(o.token==1 && abs(o.pitch+36.8699)<.001,"hold follows feedback");
    o.steer(2.27,-.2,0,basis,sample);
    test(!o.token && o.yaw<0 && o.yaw>-2,"release hold without jumping");
    o.buttons(3,true,false,false,false);o.buttons(3.02,true,false,false,false);
    test(o.zoom==2,"DMS zoom single press");
    o.buttons(3.5,true,false,true,false);o.buttons(3.51,false,false,true,false);
    test(o.zoom==8 && o.narrow,"DMS repeat and narrow edge");
    o.buttons(4,false,true,false,true);
    test(o.forward && !o.token && o.zoom==4,"return to forward");
    o.buttons(5,false,false,true,false);
    test(!o.narrow && o.zoom==2,"wide retains zoom step");
    com_ptr<ID3D11Device> dev;com_ptr<ID3D11DeviceContext> ctx;
    check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,dev.put(),nullptr,ctx.put()));
    auto src=root/L"src"/L"blend.hlsl";
    auto vb=compile(src,"VS","vs_5_0"),pb=compile(src,"PS","ps_5_0");
    compile(root/L"DCS"/L"Baseline"/L"blend.hlsl","PS","ps_5_0");
    auto tag=harness(string(R"(
        #define STENCIL_COMPOSITION_COCKPIT 40
        #define STENCIL_COMPOSITION_MODEL 8
        float3 gSunDiffuse=5, gSunAmbient=2;
        float4 compose(uint materialId,int mode){
        )")+read(root/L"DCS"/L"compose.inc")+R"(
            return float4(0.4,0.4,0.4,1);
        }
        float4x4 gViewInv,gProj;
        float3 tone(uint2 uv,float3 sceneColor,float3 screenColor){
        )"+read(root/L"DCS"/L"tonemap.inc")+R"(
            return screenColor;
        }
        float4 Test(float4 p:SV_POSITION):SV_TARGET{
            uint x=(uint)p.x;
            uint material=(x<32u)?40u:((x<64u)?8u:((x<96u)?16u:56u));
            float3 s=compose(material,0).rgb;
            return float4(tone(uint2(x,12),s,(x>=180u)?float3(.03,.55,1):s),1);
        })");
    com_ptr<ID3D11VertexShader> vs;com_ptr<ID3D11PixelShader> ps,testPS;
    check_hresult(dev->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),nullptr,vs.put()));
    check_hresult(dev->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,ps.put()));
    check_hresult(dev->CreatePixelShader(tag->GetBufferPointer(),tag->GetBufferSize(),nullptr,testPS.put()));
    D3D11_TEXTURE2D_DESC desc{};desc.Format=fmt;desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;desc.Width=W;desc.Height=H;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    com_ptr<ID3D11Texture2D> air,world,out,stage,observerTex,frame,routed[2];
    for(auto* f:{&air,&world,&out,&observerTex,&frame,&routed[0],&routed[1]})check_hresult(dev->CreateTexture2D(&desc,nullptr,f->put()));
    desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    check_hresult(dev->CreateTexture2D(&desc,nullptr,stage.put()));
    com_ptr<ID3D11RenderTargetView> r1,r2;
    check_hresult(dev->CreateRenderTargetView(air.get(),nullptr,r1.put()));
    check_hresult(dev->CreateRenderTargetView(out.get(),nullptr,r2.put()));
    D3D11_VIEWPORT vp{0,0,(float)W,(float)H,0,1};ctx->RSSetViewports(1,&vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs.get(),nullptr,0);
    State state{};state.control[0]=W;state.control[1]=H;state.control[2]=1;state.control[3]=1;
    state.views[64].d[3]=1;state.views[64].u[3]=.5625;
    D3D11_BUFFER_DESC cbd{};cbd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;cbd.ByteWidth=sizeof state;
    com_ptr<ID3D11Buffer> cbuf;check_hresult(dev->CreateBuffer(&cbd,nullptr,cbuf.put()));
    ctx->UpdateSubresource(cbuf.get(),0,nullptr,&state,0,0);
    ID3D11Buffer* cb=cbuf.get();ctx->VSSetConstantBuffers(0,1,&cb);ctx->PSSetConstantBuffers(0,1,&cb);
    auto draw=[&](ID3D11RenderTargetView* target,ID3D11PixelShader* shader){
        ctx->OMSetRenderTargets(1,&target,nullptr);ctx->PSSetShader(shader,nullptr,0);ctx->Draw(3,0);ctx->OMSetRenderTargets(0,nullptr,nullptr);
    };
    auto inspect=[&](ID3D11Texture2D* surf){
        ctx->CopyResource(stage.get(),surf);D3D11_MAPPED_SUBRESOURCE m{};
        check_hresult(ctx->Map(stage.get(),0,D3D11_MAP_READ,0,&m));
        array<Pixel,W> line{};memcpy(line.data(),(BYTE*)m.pData+H/2*m.RowPitch,W*4);ctx->Unmap(stage.get(),0);return line;
    };
    draw(r1.get(),testPS.get());
    auto raw=inspect(air.get());
    test(raw[8].r==102&&raw[8].b==102,"cockpit retention");
    test(raw[48].r==102&&raw[48].b==102,"aircraft MODEL retention");
    test(raw[80].b==255&&raw[80].r<12,"sea tag");
    test(raw[135].b==255&&raw[135].r<12,"sky tag");
    test(raw[206].g>150&&raw[206].b==255,"green emission retention");
    vector<Pixel> gradient(W*H);
    for(unsigned i=0;i<W*H;i++)gradient[i]={75,120,(unsigned char)(i%W),255};
    ctx->UpdateSubresource(world.get(),0,nullptr,gradient.data(),W*4,0);
    vector<Pixel> observerImage(W*H);
    for(unsigned i=0;i<W*H;i++){BYTE x=BYTE(i%W);observerImage[i]={x,x,x,255};}
    ctx->UpdateSubresource(observerTex.get(),0,nullptr,observerImage.data(),W*4,0);
    com_ptr<ID3D11ShaderResourceView> av,wv,pv;
    check_hresult(dev->CreateShaderResourceView(air.get(),nullptr,av.put()));
    check_hresult(dev->CreateShaderResourceView(world.get(),nullptr,wv.put()));
    check_hresult(dev->CreateShaderResourceView(observerTex.get(),nullptr,pv.put()));
    ID3D11ShaderResourceView* srvs[]={av.get(),wv.get(),pv.get()};
    ctx->VSSetShaderResources(0,3,srvs);ctx->PSSetShaderResources(0,3,srvs);
    D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
    com_ptr<ID3D11SamplerState> sam;check_hresult(dev->CreateSamplerState(&sd,sam.put()));
    auto sampler=sam.get();ctx->PSSetSamplers(0,1,&sampler);
    draw(r2.get(),ps.get());auto image=inspect(out.get());
    test(image[8].r==102&&image[8].g==102,"final cockpit");
    test(image[48].r==102&&image[48].b==102,"final model");
    test(abs(image[80].r-80)<2&&image[80].g==120,"sea replacement");
    test(abs(image[135].r-135)<2&&image[135].b==75,"sky replacement");
    test(image[206].g>200&&image[206].r<130,"HUD over background");
    for(auto& p:image)test(!(p.r>228&&p.b>226&&p.g<85),"pink pixels in output");
    // Model the final filter mixing subpixel fractions of the key and a neutral frame.
    // Use a neutral world so excess blue or a blue/red fringe can be measured separately.
    vector<Pixel> edge(W*H),neutral(W*H,{148,148,148,255});
    ctx->UpdateSubresource(world.get(),0,nullptr,neutral.data(),W*4,0);
    for(int base:{16,64,144,225}){
        auto mix=[&](int end,unsigned i){return BYTE((base*(255-i)+end*i+127)/255);};
        for(unsigned i=0;i<W*H;i++){
            unsigned a=i%W;
            edge[i]={mix(255,a),mix(0,a),mix(8,a),255};
        }
        ctx->UpdateSubresource(air.get(),0,nullptr,edge.data(),W*4,0);
        draw(r2.get(),ps.get());
        auto ramp=inspect(out.get());
        test(ramp[0].b==base&&ramp[0].g==base&&ramp[0].r==base,"opaque edge changed");
        test(ramp[255].b==148&&ramp[255].g==148&&ramp[255].r==148,"background color changed");
        for(auto px:ramp){
            test(min(int(px.r),int(px.b))-px.g<12,"magenta edge");
            test(int(px.b)-max(px.r,px.g)<40,"blue edge");
        }
    }
    // Simulate a precise tagged DCS view, and a second frustum rotated 5 degrees.
    vector<Pixel> tagged(W*H,{255,0,8,255});
    auto encode=[&](int k,float v){
        auto code=(int)round(v*65535.f);tagged[3*W+96+k]={173,(BYTE)(code&255),(BYTE)(code>>8),255};
    };
    float data[]={.25f,.25f,.140625f,.5f,1,.5f,.5f,.5f,1};
    for(int i=0;i<9;i++)encode(i,data[i]);
    for(int i=0;i<8;++i)gradient[2*W+98+i*5].r=(i==6||i==1)?255:0;
    ctx->UpdateSubresource(world.get(),0,nullptr,gradient.data(),W*4,0);
    ctx->UpdateSubresource(air.get(),0,nullptr,tagged.data(),W*4,0);
    auto& f=state.views[2];f.d[0]=.08715574f;f.d[1]=.9961947f;f.d[3]=1;f.u[2]=1;f.u[3]=.5625f;
    ctx->UpdateSubresource(cbuf.get(),0,nullptr,&state,0,0);draw(r2.get(),ps.get());
    auto rotated=inspect(out.get());test(abs(rotated[128].r-117)<=1,"5 degree tagged pose correction");
    encode(1,.125f);encode(2,.0703125f);f.d[0]=0;f.d[1]=1;
    ctx->UpdateSubresource(air.get(),0,nullptr,tagged.data(),W*4,0);
    ctx->UpdateSubresource(cbuf.get(),0,nullptr,&state,0,0);draw(r2.get(),ps.get());
    auto zoomed=inspect(out.get());test(abs(zoomed[192].r-160)<=1,"2x change of tangent");
    canopy::Pose eye{};eye.d[1]=1;eye.u[2]=1;
    auto& frame0=state.glass[0];
    test(!frame0.read("D2 0 0 0 1 0 0 1 0 0",eye),"invalid display basis");
    test(frame0.read("D2 0.234006 0.2485 -0.372467 1 0 0 0 0 1",eye),"display packet");
    state.panel[2]=1;state.panel[3]=float(H)/W;
    state.style[1]=1;state.style[2]=1;
    auto samplePanel=[&](float mode){
        state.style[0]=mode;
        ctx->UpdateSubresource(cbuf.get(),0,nullptr,&state,0,0);draw(r2.get(),ps.get());
        return inspect(out.get());
    };
    auto mono=samplePanel(0),negative=samplePanel(1),rgb=samplePanel(2);
    test(mono[111].r==mono[111].g && mono[111].r<mono[143].r,"square grayscale camera");
    // Arma renders black hot itself, so the panel applies the same grayscale to every mode.
    test(mono[111].r==negative[111].r && mono[111].r==rgb[111].r,"no inversion in the compositor");
    test(abs(rgb[128].r-124)<=3 && rgb[96].r<20,"center crop and glass edge");
    test(mono[192].r==zoomed[192].r,"outside unchanged");
    test(mono[90].r==zoomed[90].r,"left of glass unchanged");
    encode(1,.25f);encode(2,.140625f);
    ctx->UpdateSubresource(air.get(),0,nullptr,tagged.data(),W*4,0);
    auto wide=samplePanel(0);
    state.panel[2]=0;
    auto wideOff=samplePanel(0);
    test(wide[104].r==wideOff[104].r && wide[117].g!=wideOff[117].g,"display follows zoom");
    state.panel[2]=1;
    state.glass[1]=frame0;
    frame0.look[0]=1;frame0.look[1]=0;
    test(samplePanel(0)[117].g==wide[117].g,"matches older head sample");
    state.glass[1]={};
    test(samplePanel(0)[117].g==wideOff[117].g,"unmatched view hidden");
    frame0.look[0]=0;frame0.look[1]=1;frame0.right[3]=.1485f;
    auto shifted=samplePanel(0);
    test(shifted[128].g==wideOff[128].g && shifted[153].g!=wideOff[153].g,"lean moves glass");
    encode(1,.125f);encode(2,.0703125f);
    ctx->UpdateSubresource(air.get(),0,nullptr,tagged.data(),W*4,0);
    state.panel[2]=0;
    test(samplePanel(0)[111].r==zoomed[111].r,"panel hidden");
    frame0.right[3]=0;state.panel[2]=1;state.direction[1]=1;state.direction[3]=1;
    auto cue=samplePanel(0);
    test(cue[135].g>200 && cue[128].g<200,"open HUD diamond at camera center");
    state.direction[1]=0;state.direction[0]=1;
    auto arrowPixels=samplePanel(0);
    test(arrowPixels[153].g>180 && arrowPixels[135].g<200,"off-axis cue");
    state.panel[2]=0;
    test(samplePanel(0)[135].g==zoomed[135].g,"HUD cue hidden when closed");
    // Frame router (route.hlsl): valid frames with mark 9 go to the observer image, other valid frames to the
    // outside image, invalid frames (mark 6 black) to neither.
    {
        auto rs=root/L"src"/L"route.hlsl";
        com_ptr<ID3D11VertexShader> rvs[2];
        for(int k=0;k<2;k++){
            auto rvb=compile(rs,k?"VSObserver":"VSOutside","vs_5_0");
            check_hresult(dev->CreateVertexShader(rvb->GetBufferPointer(),rvb->GetBufferSize(),nullptr,rvs[k].put()));
        }
        com_ptr<ID3D11PixelShader> rps;
        com_ptr<ID3D11RenderTargetView> rr[2];
        auto b=compile(rs,"PSCopy","ps_5_0");
        check_hresult(dev->CreatePixelShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,rps.put()));
        for(int k=0;k<2;k++){
            check_hresult(dev->CreateRenderTargetView(routed[k].get(),nullptr,rr[k].put()));
            float black[4]{0,0,0,1};ctx->ClearRenderTargetView(rr[k].get(),black);
        }
        com_ptr<ID3D11ShaderResourceView> fv;check_hresult(dev->CreateShaderResourceView(frame.get(),nullptr,fv.put()));
        auto send=[&](BYTE value,bool valid,bool observerFrame){
            vector<Pixel> img(W*H,{value,value,value,255});
            for(int k=0;k<10;k++){BYTE m=(k==6&&valid)||(k==9&&observerFrame)?255:0;img[2*W+98+5*k]={m,m,m,255};}
            ctx->UpdateSubresource(frame.get(),0,nullptr,img.data(),W*4,0);
            ID3D11ShaderResourceView* in=fv.get();ctx->VSSetShaderResources(0,1,&in);ctx->PSSetShaderResources(0,1,&in);
            for(int k=0;k<2;k++){ctx->VSSetShader(rvs[k].get(),nullptr,0);draw(rr[k].get(),rps.get());}
            ID3D11ShaderResourceView* none=nullptr;ctx->VSSetShaderResources(0,1,&none);ctx->PSSetShaderResources(0,1,&none);
        };
        send(40,true,false);
        test(inspect(routed[0].get())[10].r==40 && inspect(routed[1].get())[10].r==0,"outside frame routed to the outside image only");
        send(200,true,true);
        test(inspect(routed[0].get())[10].r==40 && inspect(routed[1].get())[10].r==200,"observer frame routed to the observer image only");
        send(90,false,false);send(120,false,true);
        test(inspect(routed[0].get())[10].r==40 && inspect(routed[1].get())[10].r==200,"invalid frames routed nowhere");
        ctx->VSSetShader(vs.get(),nullptr,0);
    }
    cout<<"PASS - D3D11 WARP compositor, independent camera modes, toggle and GPU routing."<<endl;
    return 0;
}
int wmain(int argc,wchar_t** argv){
    try{return validate(argc>1?fs::path(argv[1]):fs::absolute(argv[0]).parent_path().parent_path());}
    catch(winrt::hresult_error const& e){wcerr<<e.message().c_str()<<endl;}
    catch(exception const& e){cerr<<e.what()<<endl;}
    return 1;
}
