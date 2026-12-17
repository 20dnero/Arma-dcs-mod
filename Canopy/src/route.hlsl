// Sorts each new Arma frame into the outside image or the independent camera image (Router in capture.h).
// Arma's frame marks (init.sqf) are 5-pixel squares at x = 96 + 5k on the top row: 6 white and 7 black
// on a valid frame, 9 white on a frame rendered from the observer. A frame that is not valid goes to neither.
Texture2D<float4> frame : register(t0);
bool mark(int k) { return frame.Load(int3(98+5*k,2,0)).r>0.5; }
bool valid() { return mark(6) && !mark(7); }
float4 routeVertex(uint id, bool secondary) {
    // Cull the unused triangle before rasterization.
    if(!valid() || mark(9)!=secondary)return float4(0,0,0,1);
    return float4(id==2?3:-1, id==1?3:-1, 0, 1);
}
float4 VSOutside(uint id:SV_VertexID):SV_POSITION { return routeVertex(id,false); }
float4 VSObserver(uint id:SV_VertexID):SV_POSITION { return routeVertex(id,true); }
float4 PSCopy(float4 p:SV_POSITION):SV_TARGET {
    return frame.Load(int3(p.xy,0));
}
