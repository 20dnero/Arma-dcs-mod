// Canopy test | a nine-texel strip carries the actual per-frame camera, including optical zoom.
    [branch] if (uv.y == 3u && uv.x >= 96u && uv.x < 105u)
    {
        uint k = uv.x - 96u;
        float3 cbF = normalize(gViewInv[2].xyz * sign(gProj[2][3]));
        float3 cbU = normalize(gViewInv[1].xyz);
        float cbData[9] = {0.25, 0.25/abs(gProj[0][0]), 0.25/abs(gProj[1][1]),
                        cbF.z*.5+.5,cbF.x*.5+.5,cbF.y*.5+.5,cbU.z*.5+.5,cbU.x*.5+.5,cbU.y*.5+.5};
        uint cbCode = (uint)round(65535.0*saturate(cbData[k]));
        return float3(cbCode >> 8,cbCode & 255u,173u)/255.0;
    }
    // The tonemap pass has no bound stencil in this DCS build. Decode the HDR tag from Compose.
    [branch] if (sceneColor.b > max(0.8,sceneColor.r*3.0))
    {
        float cbGreen = max(0.0, screenColor.g - screenColor.r);
        // Match the pre-tonemap blue tag to avoid red leakage across subpixel boundaries.
        return float3(0.03137, min(0.84, cbGreen*1.5), 1.0);
    }
