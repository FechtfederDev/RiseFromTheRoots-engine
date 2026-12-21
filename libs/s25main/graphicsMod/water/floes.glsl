// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: drifting ice floes in the color of the ice (water_floes, prototype;
// waterSurface::PART_FLOES). The share of floes of the corners (vSwamp: the shore distance is built with the floes as
// its share, ShoreDistance::isFloeShare) fades over several nodes; where it is, the cells of a Voronoi pattern that
// drifts slowly over the water become floes, more and closer together the higher the share, and the water between
// them is slush instead of the dark open water. Far out (cells of a few pixels) only their mean color stays.
#if WATER_FLOES
#if WATER_AT == WATER_AT_DECL
// uFloeLook = (drift x, drift y in world pixels, 0, 0)
uniform vec4 uFloeLook;
#if !WATER_SWAMP
varying float vSwamp;
#endif
// Size of a cell of the floes in world pixels (a floe is about a third of a node, as the floes of the original)
const float FLOE_CELL_PX = 17.0;
// Top of a floe: the blue of the ice of the HD ground (boden8, ww_ice1/2), a frosted rim lighter, the slush between
const vec3 FLOE_TOP = vec3(0.24, 0.52, 0.75);
const vec3 FLOE_RIM = vec3(0.64, 0.78, 0.88);
const vec3 FLOE_SLUSH = vec3(0.22, 0.42, 0.56);

vec2 floeHash2(vec2 c)
{
    return fract(sin(vec2(dot(c, vec2(127.1, 311.7)), dot(c, vec2(269.5, 183.3)))) * 43758.5453);
}

// Voronoi cells of p (in cells): x distance to the border of the nearest cell (in cells), y and z two hashes of it
vec3 floeCells(vec2 p)
{
    vec2 c = floor(p);
    vec2 f = p - c;
    vec2 nearest = vec2(0.0);
    vec2 nearestCell = vec2(0.0);
    float best = 8.0;
    for(int j = -1; j <= 1; j++)
    {
        for(int i = -1; i <= 1; i++)
        {
            vec2 g = vec2(float(i), float(j));
            vec2 r = g + 0.15 + 0.7 * floeHash2(c + g) - f;
            float d = dot(r, r);
            if(d < best)
            {
                best = d;
                nearest = r;
                nearestCell = c + g;
            }
        }
    }
    float border = 8.0;
    for(int j = -2; j <= 2; j++)
    {
        for(int i = -2; i <= 2; i++)
        {
            vec2 g = vec2(float(i), float(j));
            vec2 r = g + 0.15 + 0.7 * floeHash2(c + g) - f;
            vec2 d = r - nearest;
            if(dot(d, d) > 1e-5)
                border = min(border, dot(0.5 * (nearest + r), normalize(d)));
        }
    }
    return vec3(border, floeHash2(nearestCell + vec2(31.0, 17.0)));
}
#endif
#if WATER_AT == WATER_AT_SHARE
    // Share of floes of the water here (soft: the share already fades over several nodes)
    float floeShare = smoothstep(0.0, 1.0, min(vSwamp, 1.0));
#endif
#if WATER_AT == WATER_AT_COLOR
    // (no dark open water between the floes: slush)
    body = mix(body, FLOE_SLUSH * (0.94 + 0.12 * stillB), 0.6 * floeShare);
#endif
#if WATER_AT == WATER_AT_FOAM
    if(floeShare > 0.001)
    {
        vec2 p = (vGround - uFloeLook.xy) / FLOE_CELL_PX;
        // (slightly bent borders, not a regular pavement)
        vec3 cell = floeCells(p + 0.14 * vec2(sin(1.9 * p.y + 0.7), sin(2.3 * p.x + 1.3)));
        // (a floe where its cell is below the share, fading in and out as it drifts over the share; the higher the
        // share, the narrower the gaps)
        // (some open water even where the share is full; none on the water line over land and beach, at ice they stay)
        float present = smoothstep(cell.y - 0.12, cell.y + 0.12, min(1.15 * floeShare, 0.82))
                        * mix(1.0, smoothstep(0.02, 0.1, colorShore), uEdge);
        float gap = (mix(0.2, 0.06, floeShare) + 0.04 * stillB) * (0.6 + 0.8 * cell.z);
        float aa = max(fwidth(cell.x), 0.01);
        float inside = smoothstep(gap - aa, gap + aa, cell.x) * present;
        float rim = inside * (1.0 - smoothstep(gap + 0.02, gap + 0.07 + aa, cell.x));
        vec3 top = FLOE_TOP * (0.93 + 0.12 * cell.z) * (0.95 + 0.08 * stillA);
        vec3 floeColor = mix(top, FLOE_RIM, 0.55 * rim);
        // (a soft shadow in the water beside the floe)
        float shadow = present * (1.0 - smoothstep(0.0, gap + aa, cell.x)) * (1.0 - inside);
        // Far out the cells get too small: their mean color only (no flicker)
        float far = smoothstep(0.12, 0.35, fwidth(p.x));
        vec3 near = mix(color * (1.0 - 0.15 * shadow), floeColor, inside);
        vec3 mean = mix(color, top, 0.6 * min(1.15 * floeShare, 1.0));
        color = mix(near, mean, far);
    }
#endif
#endif
