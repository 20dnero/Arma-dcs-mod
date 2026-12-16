// The air-start scenario has exactly one aircraft and no other scene models.
// Keep the aircraft's exterior-model pass as well as the separate cockpit.
    [branch] if (mode == 0 && materialId != STENCIL_COMPOSITION_COCKPIT &&
                 materialId != STENCIL_COMPOSITION_MODEL)
    {
        float cbDay = max(4.0, (gSunDiffuse.g + gSunAmbient.g) * 0.7);
        return float4(0.025 * cbDay,0.0,cbDay,1.0);
    }
