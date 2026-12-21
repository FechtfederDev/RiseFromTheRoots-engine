// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: the swamp of the greenland as standing water (water_swamp;
// waterSurface::PART_SWAMP).
#if WATER_SWAMP
#if WATER_AT == WATER_AT_DECL
// Swamp (greenland, waterSurface::setSwamp): uSwamp = (1 if drawn with swamp, height of its ripples, 0, 0),
// its colors at the shore and in its middle; its wave layers drift with uSwampShift (much slower); its shore
// (waterSurface::COAST_SWAMP) as uCoast. vSwamp: share of swamp of the water at the corners
uniform vec4 uSwamp;
uniform vec3 uSwampDeep;
uniform vec4 uCoastSwamp[3];
varying float vSwamp;
#endif
#if WATER_AT == WATER_AT_SHARE
    if(uSwamp.x > 0.5 && vSwamp > 0.001)
    {
        float s = min(vSwamp, 1.0);
        float both = s * (1.0 - s);
        if(both > 0.0)
        {
            float fineS = worldNoise(vGround * uBase[2] / uPeriod + vec2(13.0, 7.0), uBase[2], uRot[2]).x;
            s += 1.1 * both * (0.6 * stillB + 0.4 * fineS);
        }
        // (soft: the share already fades over several nodes)
        swamp = smoothstep(0.0, 1.0, s);
    }
#endif
#if WATER_AT == WATER_AT_EDGE_KIND
        if(swamp > 0.0)
        {
            coastA = mix(coastA, uCoastSwamp[0], swamp);
            coastB = mix(coastB, uCoastSwamp[1], swamp);
            coastC = mix(coastC, uCoastSwamp[2], swamp);
        }
#endif
#if WATER_AT == WATER_AT_RIPPLES
    // (the swamp: low ripples drifting very slowly)
    if(swamp > 0.0)
        waveLayers(warped, 1.0, footprint, swamp, uSwamp.y, 1.0, grad, swell, detail);
#endif
#if WATER_AT == WATER_AT_COLOR
    if(swamp > 0.0)
    {
        // (the middle within about a node from its shore)
        swampBody = mix(uSwampShallow, uSwampDeep, smoothstep(0.0, 0.14, shore + 0.03 * still));
        // (deeper and shallower spots, still)
        swampBody *= 0.9 + 0.2 * smoothstep(-0.6, 0.6, stillB);
        body = mix(body, swampBody, swamp);
    }
#endif
#if WATER_AT == WATER_AT_LIGHT
    // Swamp: still water mirrors the sky, dull and grey over the dark water, in soft patches that drift with its slow
    // ripples (clouds): so it reads as water, not as mud
    if(swamp > 0.0)
    {
        float mirror = 0.07 + 0.11 * smoothstep(-0.5, 0.6, swell + 0.35 * stillA);
        color = mix(color, vec3(0.56, 0.6, 0.62) * (0.92 + 0.16 * detail), mirror * swamp);
    }
#endif
#endif
