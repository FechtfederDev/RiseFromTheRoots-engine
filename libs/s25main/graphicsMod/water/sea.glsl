// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: depth, ground and caustics of the natural sea (water_style 3 with the
// colors of water_surf; waterSurface::PART_SEA).
#if WATER_SEA
#if WATER_AT == WATER_AT_DECL
// Natural sea of the greenland (water_style 3, waterSurface::SEA_STYLE): (on, ground through the shallow water,
// caustics on it, -), 0 = as before. Lattices of its noise layers (waterSurface::getSeaLayers): 0 and 1 still and large
// (variation of the depth), 2 and 3 drifting by uSeaShift (caustics)
uniform vec4 uSea;
uniform vec2 uSeaBase[4];
uniform vec2 uSeaRot[4];
uniform vec2 uSeaShift[4];
// Natural sea (water_style 3): sand on the ground in front of beaches, its color under water (the water takes the red
// first), how fast the ground fades with the depth (per node from the water line), the depth scale of the open sea in
// nodes (exponential, no end where the gradient stops), the cell size of the caustics in ground pixels, their strength,
// the shift of the ground by the slope of the waves (refraction) in ground pixels
const vec3 SEA_SAND = vec3(0.74, 0.66, 0.5);
const vec3 SEA_GROUND_TINT = vec3(0.45, 0.84, 0.95);
const float SEA_CLEAR = 1.8;
const float SEA_DEPTH_NODES = 3.2;
const float SEA_CAUSTIC_PX = 15.0;
const float SEA_CAUSTIC = 0.32;
const float SEA_REFRACT_PX = 3.0;
const float WAKE_SLICK_CAUSTIC = 0.6;
#endif
#if WATER_AT == WATER_AT_COLOR
    // Natural sea (water_style 3: "the water itself more realistic and not so cartoonish"; with the
    // colors of water_surf 2, 3 below): the depth fades smoothly and varies slowly over large areas (deeper basins,
    // shallower banks) instead of lines of equal shore distance, the sand shows through the shallow water in front of
    // beaches (fading with the depth) instead of a turquoise band, with a slow net of light on it (caustics)
    if(uSea.x > 0.0 && uSurf.w > 0.0)
    {
        // (large still noise, fixed to the world: about 0.6 standard deviation, clamped)
        float v1 = worldNoise(vGround * uSeaBase[0] / uPeriod, uSeaBase[0], uSeaRot[0]).x;
        float v2 = worldNoise(vGround * uSeaBase[1] / uPeriod + vec2(11.0, 3.0), uSeaBase[1], uSeaRot[1]).x;
        float vary = clamp(1.6 * (0.65 * v1 + 0.35 * v2), -1.0, 1.0);
        // Nodes from the shore: the smooth surf distance close to it (no bends along the triangle edges), the land
        // distance further out
        float dShore = vLand * UNIT_NODES;
        if(uSurf.x > 0.0)
            dShore = mix(max(surfD, 0.0), dShore, smoothstep(2.0, 2.9, surfD));
        // Depth: the shore keeps the shallow rim, out there the basins and banks take over
        float depthN = max(dShore * (1.0 + 0.3 * vary) + 3.0 * vary * smoothstep(1.0, 5.0, dShore)
                           + 0.3 * stillA * smoothstep(0.5, 2.0, dShore), 0.0);
        float t = 1.0 - exp(-depthN / SEA_DEPTH_NODES);
        vec3 sea = mix(vec3(0.08, 0.3, 0.37), vec3(0.03, 0.19, 0.27), t);
        // (a bank far out a little lighter and greener, a basin a little darker: the sea is not one flat color)
        sea *= 1.0 - 0.18 * vary * t;
        sea = mix(sea, sea * vec3(0.94, 1.06, 0.98), 0.4 * clamp(-vary, 0.0, 1.0) * t);
        sea *= 0.9 + 0.2 * smoothstep(-0.6, 0.6, still);
        // The ground through the water in front of a beach: sand, mottled by still noise, darker patches here and
        // there, shifted a little by the slope of the waves; in front of a grass shore the water stays as it is
        float beach = clamp(vSurf.x, 0.0, 1.0) * (1.0 - swamp);
        float above = (uSurf.x > 0.0 ? max(surfD, 0.0) : dShore) * (1.0 + 0.4 * vary + 0.3 * stillB) + 0.06 * stillA;
        float clearSea = uSea.y * beach * exp(-SEA_CLEAR * max(above, 0.0));
        if(clearSea > 0.003)
        {
            vec2 gp = vGround - SEA_REFRACT_PX * grad;
            float g1 = worldNoise(gp * uBase[2] / uPeriod + vec2(23.0, 17.0), uBase[2], uRot[2]).x;
            float g2 = worldNoise(gp * uBase[3] / uPeriod + vec2(29.0, 5.0), uBase[3], uRot[3].yx).x;
            // (the fine grain fades out where it gets finer than a few screen pixels; not evaluated where it is gone)
            float fineFade = 1.0 - smoothstep(0.3, 0.7, footprint / 5.0);
            float g3 = 0.0;
            if(fineFade > 0.0)
                g3 = worldNoise(gp * uBase[5] / uPeriod + vec2(2.0, 31.0), uBase[5], uRot[5].yx).x * fineFade;
            vec3 ground = SEA_SAND * (0.94 + 0.14 * g1 + 0.09 * g2 + 0.05 * g3);
            ground = mix(ground, vec3(0.3, 0.36, 0.24), 0.5 * smoothstep(0.35, 0.7, g2 + 0.6 * g1));
            // Caustics: the zero lines of two drifting noise layers of different size and direction, each a set of
            // closed thin bright loops, together a net that moves and changes slowly; their width from the analytic
            // gradient (no derivatives in this branch), soft over about a pixel, faded out zoomed far out
            // (not evaluated where they are faded out)
            // (weaker in the calm track of a ship: the smooth surface focuses less light)
            float caustic = uSea.z * SEA_CAUSTIC * (1.0 - smoothstep(0.08, 0.2, footprint / SEA_CAUSTIC_PX))
                            * (1.0 - WAKE_SLICK_CAUSTIC * slick);
            if(caustic > 0.0)
            {
                vec3 c1 = worldNoise(gp * uSeaBase[2] / uPeriod + uSeaShift[2], uSeaBase[2], uSeaRot[2]);
                vec3 c2 = worldNoise(gp * uSeaBase[3] / uPeriod + uSeaShift[3], uSeaBase[3], uSeaRot[3]);
                float w1 = max(0.07, 0.9 * length(c1.yz * uSeaBase[2] / uPeriod) * footprint);
                float w2 = max(0.07, 0.9 * length(c2.yz * uSeaBase[3] / uPeriod) * footprint);
                float net = max(exp(-c1.x * c1.x / (w1 * w1)), 0.8 * exp(-c2.x * c2.x / (w2 * w2)));
                caustic = caustic * smoothstep(0.0, 0.5, clearSea)
                          * (0.4 + 0.6 * smoothstep(-0.4, 0.4, g1 + 0.5 * stillB));
                ground *= 1.0 + caustic * (net - 0.2);
            }
            sea = mix(sea, ground * SEA_GROUND_TINT, min(clearSea, 1.0));
        }
        body = mix(body, sea, uSurf.w * (1.0 - swamp));
    }
#if WATER_SURF
    else
#endif
#endif
#endif
