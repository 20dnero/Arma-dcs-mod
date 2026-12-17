Texture2D<float4> cockpit : register(t0);
Texture2D<float4> altis : register(t1);
SamplerState s : register(s0);

struct Camera { float4 forwardX; float4 upY; };
struct CockpitFrame { float4 right,up,look,headUp; };
cbuffer State : register(b0) {
    Camera views[65];
    // 64 tagged frames + most recent. control = width, height, fall-back tangent, enable warp.
    float4 control;
    float4 panel,style;
    CockpitFrame glassFrames[8];
    float4 direction;
};
struct Vertex {
    float4 p : SV_POSITION;
    float3 sampleDir : TEXCOORD0;
    nointerpolation float4 hud : TEXCOORD3;
    float3 screenUV : TEXCOORD2;
    nointerpolation float valid : TEXCOORD1;
};
float field(int k) {
    float2 bytes = round(255* cockpit.Load(int3(96+k,3,0)).rg);
    return dot(bytes,float2(256,1))/65535.0;
}
int tagBit(int k) {
    return altis.Load(int3(98+k*5,2,0)).r>0.5 ? 1:0;
}
Vertex VS(uint id:SV_VertexID) {
    Vertex v;
    float2 ndc = float2(id==2?3:-1, id==1?3:-1);
    v.p = float4(ndc,0,1);
    float2 tt=4*float2(field(1),field(2));
    float3 d=2*float3(field(3),field(4),field(5))-1;
    float3 u=2*float3(field(6),field(7),field(8))-1;
    bool meta=abs(field(0)-0.25)<0.0001 && abs(cockpit.Load(int3(96,3,0)).b-173.0/255)<.012
            && abs(dot(d,d)-1)<.012 && abs(dot(u,u)-1)<.012 && abs(dot(d,u))<.015
            && all(tt>.025) && all(tt<4);
    v.valid=meta?1:0;
    v.hud=0;
    v.screenUV=float3(0,0,-1);
    [branch] if(meta && panel.z>.5){
        float best=.012;
        int selected=-1;
        [unroll] for(int j=0;j<8;j++){
            CockpitFrame candidate=glassFrames[j];
            float3 df=candidate.look.xyz-d,du=candidate.headUp.xyz-u;
            float err=dot(df,df)+dot(du,du)+j*.0000001;
            if(candidate.headUp.w>.5 && err<best){selected=j;best=err;}
        }
        if(selected>=0){
            CockpitFrame f=glassFrames[max(0,selected)];
            // Project the displayed camera axis through the actual DCS head
            // pose. Off-axis views become a chevron near the forward HUD edge.
            if(direction.w>.5){
                float3 r=f.right.xyz,top=f.up.xyz,nose=cross(top,r);
                float3 axis=direction.xyz;
                float depth=dot(axis,nose);
                float2 lateral=float2(dot(axis,r),dot(axis,top));
                float2 bounds=float2(.088,.072);
                float2 ratio=lateral/bounds;
                float peak=max(abs(ratio.x),abs(ratio.y));
                bool outside=peak>depth;
                if(outside)axis=nose+(r*lateral.x+top*lateral.y)/max(peak,.0001);
                float z=dot(axis,d);
                if(z>.05){
                    float2 delta=float2(dot(axis,cross(d,u)), -dot(axis,u));
                    float2 center=(.5+.5*delta/(z*tt))*control.xy;
                    float2 pointer=float2(dot(direction.xyz,cross(d,u)), -dot(direction.xyz,u))-delta*dot(direction.xyz,d)/z;
                    float angle=atan2(pointer.y,pointer.x+1e-8);
                    v.hud=float4(center,angle,outside?2:1);
                }
            }
            float3 rayWorld=d + cross(d,u)*ndc.x*tt.x + u*ndc.y*tt.y;
            float3 localRay=float3(dot(rayWorld,cross(f.up.xyz,f.right.xyz)),
                dot(rayWorld,f.right.xyz),dot(rayWorld,f.up.xyz));
            // Forward, right, up from the cockpit origin. The glass slopes 10 degrees.
            float3 centre=float3(.754006,.248500,-.372467)-float3(f.look.w,f.right.w,f.up.w);
            float3 normal=float3(.984808,0,-.173648);
            float3 down=float3(-.173648,0,-.984808);
            float plane=dot(centre,normal),den=dot(localRay,normal);
            float3 delta=localRay*plane-centre*den;
            // Interpolate homogeneous coordinates across the full screen triangle.
            // The divide in PS clips the image even when only a corner is visible.
            if(plane>.015)v.screenUV=float3(float2(delta.y,dot(delta,down))/.1302+.5*den,den);
        }
    }
    int tag=0;
    [unroll] for(int i=0;i<6;i++)tag+=tagBit(i)<<i;
    if(!tagBit(6) || tagBit(7) || views[tag].forwardX.w<.01)tag=64;
    Camera a=views[tag];
    float3 ad=a.forwardX.xyz,au=a.upY.xyz;
    float2 at=float2(a.forwardX.w,a.upY.w);
    if (!meta)tt=control.z*float2(1,control.y/control.x);
    if(any(at<.02))at=tt*1.09;
    float3 ray=float3(ndc * tt,1);
    if(meta && control.w>.5 && dot(d,ad)>.86 && dot(u,au)>.86){
        // Exact rotational reprojection. Translation stays in the engine to maintain parallax.
        float3 world=d + cross(d,u)*ray.x + u*ray.y;
        ray=float3(dot(world,cross(ad,au)),dot(world,au),dot(world,ad));
    }
    v.sampleDir=float3(ray.xy/at,ray.z);
    return v;
}
float mask(float3 c) {
    // Soft coverage for the final-pixel footprint, including post-filtered blue edge samples.
    return smoothstep(.56,.935,c.b) * (1-smoothstep(.115,.36,c.r)) * (1-smoothstep(.85,.945,c.g));
}
Texture2D<float4> scenery : register(t2);
static const uint g8=488064558u;
static const uint g1 = 146935950u;
static const uint g2 = 487657759u;
static const uint g4 = 73747426u;
static const uint gC = 520634895u;
static const uint gA = 488177201u;
static const uint gM = 599442993u;
static const uint gX = 581046609u;
static const uint gB = 1025459774u;
static const uint gW = 588830378u;
static const uint gI = 474091662u;
static const uint gN = 597481073u;
static const uint gV = 588825924u;
static const uint gR = 1025462865u;
static const uint gG = 520865326u;
static const uint gO = 488162862u;
static const uint gF = 1057964560u;
static const uint gK=590238289u;
static const uint gL = 554189343u;
static const uint gD = 1025033790u;
bool label(float2 xy,uint a,uint b,uint c){
    if(any(xy<0)||xy.x>=18||xy.y>=6)return false;
    uint2 p=uint2(xy);
    uint g=p.x<6?a:(p.x<12?b:c);
    return (p.x%6)<5 && ((g >> (29-p.y*5-min(p.x%6,4u)))&1u)!=0;
}
float4 cameraPanel(float2 q){
    float edge=min(min(q.x,1-q.x),min(q.y,1-q.y));
    float2 xy=q*200;
    float3 green=float3(.46,1,.56);
    // Small open centre brackets reference the same pixel as the HUD cue.
    float2 a=abs(xy-100);
    if(max(a.x,a.y)<5 && max(a.x,a.y)>3.9 && min(a.x,a.y)>1.6)
        return float4(green,1);
    if(edge<.055){
        bool ink=label(xy-float2(13,5),gC,gA,gM)
              || label(xy-float2(92,5),style.w>.5?gN:gW,style.w>.5?gA:gI,style.w>.5?gR:gD)
              || (direction.w>1.5 && label(xy-float2(92,189),gL,gC,gK))
              || label(xy-float2(174,5),style.y<2?g1:(style.y<4?g2:(style.y<8?g4:g8)),gX,0)
              || label(xy-float2(13,189),gO,style.z>.5?gN:gF,style.z>.5?0:gF)
              || label(xy-float2(169,189),style.x<.5?gB:(style.x<1.5?gI:gR),style.x<.5?gW:(style.x<1.5?gN:gG),style.x<.5?0:(style.x<1.5?gV:gB));
        return float4(ink?(style.z>.5?green:float3(1,.65,.2)):float3(.018,.035,.027),1);
    }
    float2 uv=.5+(q-.5)*float2(panel.w,1)*1.10;
    float3 rgb=scenery.SampleLevel(s,uv,0).rgb;
    float lum=saturate((dot(rgb,float3(.2126,.7152,.0722))-.5)*1.14+.5);
    if(style.x<1.5)rgb=style.x<.5?lum:1-lum;
    // Slightly lifted black level on the existing glass. No extra bezel.
    return float4(.022+.91*rgb,1);
}
float4 PS(Vertex v):SV_TARGET {
    float2 q=v.screenUV.xy/max(v.screenUV.z,.0001);
    [branch] if(v.screenUV.z>.001 && all(q>=0) && all(q<1))return cameraPanel(q);
    int2 p=int2(v.p.xy);
    if(v.valid && p.y==3 && p.x>=96 && p.x<105)p.y=4;
    float3 c=cockpit.Load(int3(p,0)).rgb;
    // The DCS UI dims the image (including the metadata strip) under a menu.
    float cover=mask(c);
    float excess=max(c.b - max(c.r,c.g)*1.16 - .032,0);
    c.b-=excess*.96;
    if(cover<.001) return float4(c,1);
    float2 uv=.5+float2(.5,-.5)*v.sampleDir.xy/max(v.sampleDir.z,.1);
    float3 scene=altis.SampleLevel(s,clamp(uv,float2(.001,.007),.999),0).rgb;
    float glow=saturate((c.g-.035)*1.44);
    float3 glass=scene*(1-glow*float3(.73,.06,.50))+float3(.025,.90,.20)*glow;
    if(v.hud.w>.5){
        float2 offset=(v.p.xy-v.hud.xy)/max(control.y/1080.,.75);
        float lineDist=abs(abs(offset.x)+abs(offset.y)-10)*.707;
        if(v.hud.w>1.5){
            float2 arrow=float2(cos(v.hud.z),sin(v.hud.z));
            float x=dot(offset,arrow),y=dot(offset,float2(-arrow.y,arrow.x));
            lineDist=max(abs(x+abs(y)-4)*.707,abs(y)-7);
        }
        float opacity=1-smoothstep(.48,1.48,lineDist);
        float3 color=direction.w>1.5?float3(.30,1,.42):float3(.04,.97,.24);
        glass=lerp(glass,color,opacity);
    }
    return float4(lerp(c,glass,cover),1);
}
