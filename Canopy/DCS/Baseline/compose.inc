// Canopy test | keep the cockpit lighting path. The HDR buffer carries the mask through transparency.
    [branch] if (mode == 0 && materialId != STENCIL_COMPOSITION_COCKPIT)
    {
        float cbDay = max(4.0, (gSunDiffuse.g + gSunAmbient.g) * 0.7);
        return float4(0.025 * cbDay,0.0,cbDay,1.0);
    }
