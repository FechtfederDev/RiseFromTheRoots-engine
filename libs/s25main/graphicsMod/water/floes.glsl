// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: a few single ice floes of the ice of the ground (water_floes, prototype;
// waterSurface::PART_FLOES). The share of floes of the corners (vSwamp: the shore distance is built with the floes as
// its share, ShoreDistance::isFloeShare) fades over several nodes; where it is, some cells of a lattice fixed to the
// world get one floe each, more of them the higher the share, the open water stays between them. A floe keeps its
// place and only sways a little to and fro and tilts with it; its top is the texture of the ice of the ground (the HD
// ground of the ice terrain, waterSurface::FloeIce) with a frosted rim, its side shows below it. Far out (floes of a
// few pixels) only their mean color stays.
#if WATER_FLOES
#if WATER_AT == WATER_AT_DECL
// uFloeLook = (phase of the sway, phase of its motion across in radians, 1 with the texture of the ice, -)
uniform vec4 uFloeLook;
// Texture of the ice, ground position -> its uv (row major 2 x 2), factor on its color; mean color of the ice
uniform sampler2D uFloeTexture;
uniform vec4 uFloeUv;
uniform vec3 uFloeTint;
uniform vec3 uFloeMean;
#if !WATER_SWAMP
varying float vSwamp;
#endif
// Lattice of the floes in ground pixels: at most one floe per cell, its center in the middle FLOE_JITTER of the cell
const float FLOE_CELL_PX = 48.0;
const float FLOE_JITTER = 0.34;
// Radius of a floe as a share of the cell (smallest, added at most): its edges reach at most 1.2 radii and its side
// lies below it, so floes of neighbouring cells never touch ((1 - FLOE_JITTER) / 2 cells > 1.2 radii and the side)
const float FLOE_RADIUS = 0.13;
const float FLOE_RADIUS_RANGE = 0.1;
// Share of the cells with a floe where the share of floes of the corners is FLOE_FULL or more ("a few floes"; on the
// ice floes of the map the share is a third to a half, it fades out over the water around them)
const float FLOE_CELLS = 0.6;
const float FLOE_FULL = 0.35;
// Straight edges of a floe
const int FLOE_SIDES = 7;
// Sway: shift in ground pixels (along, across), tilt in radians, change of the light with the tilt
const vec2 FLOE_SWAY_PX = vec2(1.1, 0.5);
const float FLOE_TILT = 0.025;
const float FLOE_TILT_LIGHT = 0.05;
// Side of a floe below its top in ground pixels, its brightness against the top; width of the frosted rim in ground
// pixels, its color and strength; how far the lighter ice under the water shows around a floe in ground pixels
const float FLOE_SIDE_PX = 1.6;
const float FLOE_SIDE_DARK = 0.8;
const float FLOE_RIM_PX = 1.4;
const vec3 FLOE_RIM = vec3(0.86, 0.91, 0.95);
const float FLOE_RIM_STRENGTH = 0.35;
// Thin snow on the top: patches of this size in ground pixels, their largest share of white
const float FLOE_SNOW_PX = 5.0;
const float FLOE_SNOW = 0.3;
const float FLOE_UNDER_PX = 3.5;
// The ice of the ground a little whiter and bluer (as the material of the ice of the terrain surface, ICE_PALE)
const float FLOE_PALE = 0.4;

vec2 floeHash2(vec2 c)
{
    return fract(sin(vec2(dot(c, vec2(127.1, 311.7)), dot(c, vec2(269.5, 183.3)))) * 43758.5453);
}

// Smooth value noise 0..1 on a lattice of cells of one unit
float floeNoise(vec2 p)
{
    vec2 c = floor(p);
    vec2 f = p - c;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(floeHash2(c).x, floeHash2(c + vec2(1.0, 0.0)).x, f.x),
               mix(floeHash2(c + vec2(0.0, 1.0)).x, floeHash2(c + vec2(1.0, 1.0)).x, f.x), f.y);
}

// Signed distance of q (ground pixels from the center of a floe) to its border in ground pixels (< 0 inside): a plate
// broken off with FLOE_SIDES straight edges of their own direction and distance per shape seed s, turned by angle
float floeBorder(vec2 q, float angle, float radius, vec2 s)
{
    float d = -radius;
    for(int k = 0; k < FLOE_SIDES; k++)
    {
        float fk = float(k);
        vec2 h = floeHash2(s * 97.0 + vec2(fk, 3.0 * fk));
        float a = angle + 6.2831853 * (fk + 0.8 * (h.x - 0.5)) / float(FLOE_SIDES);
        d = max(d, dot(q, vec2(cos(a), sin(a))) - radius * (0.7 + 0.5 * h.y));
    }
    return d;
}
#endif
#if WATER_AT == WATER_AT_SHARE
    // Share of floes of the water here (soft: the share already fades over several nodes)
    float floeShare = smoothstep(0.0, 1.0, min(vSwamp, 1.0));
#endif
#if WATER_AT == WATER_AT_FOAM
    if(floeShare > 0.001)
    {
        vec2 p = vGround / FLOE_CELL_PX;
        vec2 c = floor(p);
        // The floe of the cells around closest to here: distance to the border of its top and of its side, its shift
        // and tilt now; the distance to the closest floe for the ice under the water
        float best = 8.0 * FLOE_CELL_PX;
        float bestSide = best;
        float bestUnder = best;
        vec2 bestShift = vec2(0.0);
        float bestTilt = 0.0;
        float found = 0.0;
        for(int j = -1; j <= 1; j++)
        {
            for(int i = -1; i <= 1; i++)
            {
                vec2 cell = c + vec2(float(i), float(j));
                vec2 h = floeHash2(cell);
                // (a floe where the hash of its cell is below the share, smaller close to the limit; the share does
                // not move)
                float present = smoothstep(h.x, h.x + 0.15, FLOE_CELLS * min(floeShare / FLOE_FULL, 1.0));
                if(present <= 0.0)
                    continue;
                vec2 s = floeHash2(cell + vec2(31.0, 17.0));
                float phase = 6.2831853 * h.y;
                vec2 shift = FLOE_SWAY_PX * vec2(sin(uFloeLook.x + phase), sin(uFloeLook.y + 1.7 * phase));
                float tilt = sin(uFloeLook.x + phase + 1.3);
                vec2 q = vGround - (cell + 0.5 + FLOE_JITTER * (s - 0.5)) * FLOE_CELL_PX - shift;
                float angle = 6.2831853 * s.x + FLOE_TILT * tilt;
                float radius = (FLOE_RADIUS + FLOE_RADIUS_RANGE * h.y) * FLOE_CELL_PX * (0.4 + 0.6 * present);
                float d = floeBorder(q, angle, radius, s);
                // (the side: the outline moved down by the height of the floe, higher on the side it tilts to)
                float dSide = floeBorder(q - vec2(0.0, FLOE_SIDE_PX * (1.0 + 0.25 * tilt)), angle, radius, s);
                float m = min(d, dSide);
                if(m < min(best, bestSide))
                {
                    best = d;
                    bestSide = dSide;
                    bestShift = shift;
                    bestTilt = tilt;
                    found = 1.0;
                }
                bestUnder = min(bestUnder, m);
            }
        }
        // (none on the water line over land and beach, at ice they stay)
        float keep = mix(1.0, smoothstep(0.02, 0.1, colorShore), uEdge);
        float aa = max(footprint, 0.5);
        float top = (1.0 - smoothstep(-aa, aa, best)) * found * keep;
        float side = (1.0 - smoothstep(-aa, aa, bestSide)) * found * keep * (1.0 - top);
        float rim = smoothstep(-FLOE_RIM_PX - aa, -0.3 * FLOE_RIM_PX, best);
        // Top: the ice of the ground where the floe is now (the texture moves with it), as the ice of the terrain
        // surface a little whiter and bluer, lighter or darker as the floe tilts
        vec3 ice = uFloeMean;
        vec2 g = vGround - bestShift;
        if(uFloeLook.z > 0.5)
            ice = texture2D(uFloeTexture, vec2(dot(uFloeUv.xy, g), dot(uFloeUv.zw, g))).rgb * uFloeTint;
        float l = dot(ice, vec3(0.299, 0.587, 0.114));
        ice = mix(ice, min(mix(vec3(l), ice, 0.6) * vec3(0.95, 1.02, 1.1) + 0.07, 1.0), FLOE_PALE);
        ice *= 1.0 + FLOE_TILT_LIGHT * bestTilt;
        // (snow: two scales of the noise, fixed to the floe, faded out where its patches get smaller than a pixel)
        float snow = floeNoise(g / FLOE_SNOW_PX) * 0.65 + floeNoise(g / (2.7 * FLOE_SNOW_PX) + 7.0) * 0.35;
        snow = FLOE_SNOW * smoothstep(0.55, 0.85, snow) * (1.0 - smoothstep(1.0, 2.5, footprint));
        // Under the water around a floe its ice shows lighter
        float under = (1.0 - smoothstep(0.0, FLOE_UNDER_PX, bestUnder)) * keep;
        vec3 near = mix(color, min(color * 1.12 + vec3(0.01, 0.04, 0.05), 1.0), 0.6 * under);
        near = mix(near, ice * FLOE_SIDE_DARK, side);
        near = mix(near, mix(ice, FLOE_RIM, max(FLOE_RIM_STRENGTH * rim, snow)), top);
        // Far out the floes get too small: their mean color only (no flicker)
        float far = smoothstep(0.12, 0.3, fwidth(p.x));
        vec3 mean = mix(color, uFloeMean, 0.25 * FLOE_CELLS * min(floeShare / FLOE_FULL, 1.0) * keep);
        color = mix(near, mean, far);
    }
#endif
#endif
