// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: flow of the rivers, whitewater, foam along the banks and the data view
// (water_river, water_river_view; waterSurface::PART_RIVER).
#if WATER_RIVER
#if WATER_AT == WATER_AT_DECL
uniform sampler2D uRiverTexture;
uniform vec2 uRiverTextureSize;
// Texture of the flow of the rivers (riverFlow::TEXELS)
const float RIVER_TEXELS = 2.0;
// Flowing water (water_river 2, 3; waterSurface::RIVER_PERIOD_S): ground pixels the water moves in one cycle at full
// strength; phase offset per unit of the still noise (neighbouring stretches cross-fade at different times); strength
// from which whitewater shows (and full); nodes from the shore the streaks of foam along the banks cover
const float RIVER_SHIFT_PX = 70.0;
const float RIVER_PHASE_SPREAD = 0.35;
const float RIVER_WHITE_FROM = 0.5;
const float RIVER_WHITE_FULL = 0.95;
const float RIVER_BANK_NODES = 0.22;
// Whitewater where the flow speeds up: strength compared with this many nodes upstream
const float RIVER_RAMP_NODES = 0.8;
// Streaks of the foam: ground pixels between the four samples of the coarser lace along the flow
const float RIVER_STREAK_PX = 14.0;
// Flow of the rivers at a position on the ground plane in node spacings (see uRiverTexture)
vec4 riverField(vec2 pos)
{
    return texture2D(uRiverTexture, vec2(pos.x, pos.y / SURF_ROW) * RIVER_TEXELS / uRiverTextureSize);
}
#endif
#if WATER_AT == WATER_AT_VIEW
    // Data view of the flow of the rivers (water_river_view): the hue is the direction (red to the right, yellow up,
    // green and cyan to the left, blue and magenta down the screen), the brightness its strength; calm water dark blue
    // where it is narrow, grey where it is wide (sea, wide lakes). The layer of the coast (narrow rivers lie mostly in
    // it) half transparent over the land, not the second pass over the roads.
    if(uRiver.y > 0.0)
    {
        if(uEdge > 1.5)
            discard;
        vec4 r = riverField(vSurf.zw);
        vec2 d = 2.0 * r.rg - 1.0;
        float h = atan(-d.y, d.x) / 6.2831853;
        vec3 hue = clamp(abs(mod(h * 6.0 + vec3(0.0, 4.0, 2.0), 6.0) - 3.0) - 1.0, 0.0, 1.0);
        vec3 calm = mix(vec3(0.42), vec3(0.06, 0.1, 0.42), clamp(2.0 * r.a, 0.0, 1.0));
        gl_FragColor =
          vec4(mix(calm, hue, clamp(1.5 * r.b, 0.0, 1.0)) * (0.55 + 0.45 * r.b), uEdge > 0.5 ? 0.6 : 1.0);
        return;
    }
#endif
#if WATER_AT == WATER_AT_FIELD
    // (the field: direction times strength 0.5 + 0.5 * d on red and green, strength on blue, see uRiverTexture)
    vec4 river = vec4(0.5, 0.5, 0.0, 0.0);
    if(uRiver.x > 0.0 || uRiverFlow.x > 0.0)
        river = riverField(vSurf.zw);
    if(uRiver.x > 0.0)
    {
        riverCalm = uRiver.x * river.b;
        surfOpen *= 1.0 - riverCalm;
    }
#endif
#if WATER_AT == WATER_AT_FLOW
    if(uRiverFlow.x > 0.0)
    {
        flowing = clamp(river.b, 0.0, 1.0) * (1.0 - swamp);
        carry *= 1.0 - smoothstep(0.0, 0.3, flowing);
    }
#endif
#if WATER_AT == WATER_AT_FLOW_SHIFT
    if(flowing > 0.0)
    {
        riverShift = RIVER_SHIFT_PX * (2.0 * river.rg - 1.0);
        float ph = uRiverFlow.w + RIVER_PHASE_SPREAD * stillA;
        riverPhase = vec2(fract(ph), fract(ph + 0.5));
        float wa = 1.0 - abs(2.0 * riverPhase.x - 1.0);
        // (two samples that hardly part are not flatter than one: no lift of the contrast there)
        float norm = mix(1.0, inversesqrt(wa * wa + (1.0 - wa) * (1.0 - wa)), smoothstep(8.0, 40.0, length(riverShift)));
        riverWeight = vec2(wa, 1.0 - wa) * norm;
    }
#endif
#if WATER_AT == WATER_AT_NORMAL
    // Flowing water (water_river 2, 3): whitewater where the river runs steep (its strength), streaks of foam along its
    // banks (surf distance), both broken by a lace carried down the river with the waves; churned waves under the
    // whitewater. Softer and coarser zoomed out.
    float riverFoam = 0.0;
    float riverGrain = 0.0;
    float riverWhite = 0.0;
    if(flowing > 0.0 && (uRiverFlow.y > 0.0 || uRiverFlow.z > 0.0))
    {
        float zoomOut = smoothstep(1.2, 3.0, footprint);
        // (rapids: where the river is wild (alpha of the field: the slope beyond the full flow, riverFlow::WILD_FROM),
        // in patches fixed to the world, a little more where the flow speeds up (stronger than RIVER_RAMP_NODES
        // upstream))
        vec2 down = (2.0 * river.rg - 1.0) / max(river.b, 0.05);
        down /= max(length(down), 1.0);
        float accel = flowing - riverField(vSurf.zw - RIVER_RAMP_NODES * down).b;
        float wild = clamp(2.0 * river.a - 1.0, 0.0, 1.0);
        float rapids = smoothstep(0.15, 0.8, wild * (1.0 + 0.6 * stillB) + 0.4 * max(accel, 0.0));
        riverWhite = uRiverFlow.y * smoothstep(RIVER_WHITE_FROM, RIVER_WHITE_FULL, flowing) * rapids;
        float bankBand = 1.0 - smoothstep(0.0, RIVER_BANK_NODES, max(surfD, 0.0) + 0.06 * stillA);
        float riverBank = uRiverFlow.z * smoothstep(0.1, 0.4, flowing) * (0.4 + 0.6 * wild) * bankBand;
        float riverLace = 0.0;
        for(int s = 0; s < 2; s++)
        {
            vec2 q = p - (s == 0 ? riverPhase.x : riverPhase.y) * riverShift;
            // (a coarser noise smeared along the flow over about two of its cells: streaks running down the river; the
            // fine lace on it)
            float l3 = 0.0;
            for(int t = 0; t < 4; t++)
                l3 += worldNoise((q - float(t) * RIVER_STREAK_PX * down) * uBase[3] / uPeriod + uShift[3] + vec2(3.0, 7.0),
                                 uBase[3], uRot[3]).x;
            float l = 0.6 * 0.5 * l3 + 0.4 * worldNoise(q * uBase[4] / uPeriod + uShift[4] + vec2(5.0, 1.0), uBase[4], uRot[4]).x;
            float w = s == 0 ? riverWeight.x : riverWeight.y;
            riverLace += w * l;
            riverGrain += (s == 0 ? 1.0 - abs(2.0 * riverPhase.x - 1.0) : abs(2.0 * riverPhase.x - 1.0))
                          * foamGrain(q, SURF_GRAIN_PX);
        }
        riverGrain *= 1.0 - smoothstep(0.35, 0.7, footprint / SURF_GRAIN_PX);
        float lace01 = clamp(0.5 + 0.7 * riverLace + 0.2 * detail, 0.0, 1.0);
        float cover = (0.65 * riverWhite + 0.5 * riverBank) * mix(1.0, 0.6, zoomOut);
        float edge = SURF_FOAM_EDGE + 0.1 * smoothstep(0.35, 1.5, footprint / SURF_GRAIN_PX);
        riverFoam = smoothstep(SURF_FOAM_FROM - edge, SURF_FOAM_FROM + edge,
                               cover * (0.25 + 0.95 * lace01) + SURF_FOAM_GRAIN * riverGrain);
        // (the whitewater churns the surface: steeper small waves)
        grad *= 1.0 + 1.5 * riverWhite;
    }
#endif
#if WATER_AT == WATER_AT_FOAM
    // Flowing water: lighter, aerated water under the whitewater, then its foam
    if(riverFoam > 0.0 || riverWhite > 0.0)
    {
        color = mix(color, min(color * 1.2 + vec3(0.03, 0.06, 0.06), 1.0), 0.45 * riverWhite);
        color = mix(color, vec3(0.86, 0.91, 0.9) * (0.92 + 0.08 * riverGrain), riverFoam * 0.8);
    }
#endif
#endif
