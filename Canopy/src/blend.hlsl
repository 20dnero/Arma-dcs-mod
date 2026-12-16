Texture2D<float4> cockpit : register(t0);
Texture2D<float4> altis : register(t1);
SamplerState s : register(s0);

struct Camera { float4 forwardX; float4 upY; };
cbuffer State : register(b0) {
    Camera views[65];
    // 64 tagged frames + most recent. control = width, height, fall-back tangent, enable warp.
    float4 control;
};
struct Vertex {
    float4 p : SV_POSITION;
    float3 sampleDir : TEXCOORD0;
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
float4 PS(Vertex v):SV_TARGET {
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
    return float4(lerp(c,glass,cover),1);
}
