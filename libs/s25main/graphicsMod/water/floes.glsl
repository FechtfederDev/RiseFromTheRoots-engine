// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: a few single ice floes of the ice of the ground (water_floes, prototype;
// waterSurface::PART_FLOES). The share of floes of the corners (vSwamp: the shore distance is built with the floes as
// its share, ShoreDistance::isFloeShare) fades over several nodes; where it is, some cells of a lattice fixed to the
// world get one floe each, more of them the higher the share (about as many as on the original texture of the ice
// floes, a quarter of the water), the open water stays between them. A floe keeps its place and only sways a little
// to and fro and tilts with it; its top is the texture of the ice of the ground (the HD ground of the ice terrain,
// waterSurface::FloeIce) without a rim of its own, as the ice next to it, its side shows below it. Far out (floes of
// a few pixels) only their mean color stays.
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
// Hexagonal lattice of the floes in ground pixels (rows FLOE_ROW cells apart, every other one shifted by half a cell,
// so all six neighbours are one cell away): at most one floe per cell, its center in the middle FLOE_JITTER of it
const float FLOE_CELL_PX = 20.0;
const float FLOE_ROW = 0.8660254;
const float FLOE_JITTER = 0.05;
// Radius of a floe as a share of the cell (smallest, added at most); its straight edges lie FLOE_EDGE_NEAR to
// FLOE_EDGE_NEAR + FLOE_EDGE_RANGE radii from its center. The farthest edge, the side below it and the sway stay
// inside half the smallest distance of two centers, so floes never touch (test IceFloesNeverTouch)
const float FLOE_RADIUS = 0.26;
const float FLOE_RADIUS_RANGE = 0.08;
const float FLOE_EDGE_NEAR = 0.85;
const float FLOE_EDGE_RANGE = 0.2;
// Share of the cells with a floe where the share of floes of the corners is FLOE_FULL or more (on the ice floes of
// the map the share is a third to a half, it fades out over the water around them): the floes then cover about a
// quarter of the water as on the original texture
const float FLOE_CELLS = 1.0;
const float FLOE_FULL = 0.35;
// Straight edges of a floe
const int FLOE_SIDES = 7;
// Sway: shift in ground pixels along and across, tilt in radians, change of the light with the tilt
const float FLOE_SWAY_ALONG_PX = 0.8;
const float FLOE_SWAY_ACROSS_PX = 0.4;
const float FLOE_TILT = 0.025;
const float FLOE_TILT_LIGHT = 0.05;
// Side of a floe below its top in ground pixels (up to a quarter more on the side it tilts to), its brightness
// against the top
const float FLOE_SIDE_PX = 1.0;
const float FLOE_SIDE_DARK = 0.8;
// Thin snow on the top: patches of this size in ground pixels, their largest share, its color
const float FLOE_SNOW_PX = 4.0;
const float FLOE_SNOW = 0.2;
const vec3 FLOE_SNOW_COLOR = vec3(0.86, 0.91, 0.95);
// Share of the water a floe covers on average (its mean area against that of a cell of the lattice): the mean color
// far out
const float FLOE_COVER = 0.27;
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
        d = max(d, dot(q, vec2(cos(a), sin(a))) - radius * (FLOE_EDGE_NEAR + FLOE_EDGE_RANGE * h.y));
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
        float row0 = floor(p.y / FLOE_ROW);
        // The floe of the cells around closest to here (three rows, three cells each): distance to the border of its
        // top and of its side, its shift and tilt now
        float best = 8.0 * FLOE_CELL_PX;
        float bestSide = best;
        vec2 bestShift = vec2(0.0);
        float bestTilt = 0.0;
        float found = 0.0;
        for(int j = -1; j <= 1; j++)
        {
            float row = row0 + float(j);
            float rowShift = 0.5 * mod(row, 2.0);
            float col0 = floor(p.x - rowShift);
            for(int i = -1; i <= 1; i++)
            {
                vec2 cell = vec2(col0 + float(i), row);
                vec2 h = floeHash2(cell);
                // (a floe where the hash of its cell is below the share, smaller close to the limit; the share does
                // not move)
                float present = smoothstep(h.x, h.x + 0.15, FLOE_CELLS * min(floeShare / FLOE_FULL, 1.0));
                if(present <= 0.0)
                    continue;
                vec2 s = floeHash2(cell + vec2(31.0, 17.0));
                float phase = 6.2831853 * h.y;
                vec2 shift = vec2(FLOE_SWAY_ALONG_PX * sin(uFloeLook.x + phase),
                                  FLOE_SWAY_ACROSS_PX * sin(uFloeLook.y + 1.7 * phase));
                float tilt = sin(uFloeLook.x + phase + 1.3);
                vec2 center = vec2(cell.x + 0.5 + rowShift, (row + 0.5) * FLOE_ROW) + FLOE_JITTER * (s - 0.5);
                vec2 q = vGround - center * FLOE_CELL_PX - shift;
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
            }
        }
        // (none on the water line over land and beach, at ice they stay)
        float keep = mix(1.0, smoothstep(0.02, 0.1, colorShore), uEdge);
        float aa = max(footprint, 0.5);
        float top = (1.0 - smoothstep(-aa, aa, best)) * found * keep;
        float side = (1.0 - smoothstep(-aa, aa, bestSide)) * found * keep * (1.0 - top);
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
        vec3 near = mix(color, ice * FLOE_SIDE_DARK, side);
        near = mix(near, mix(ice, FLOE_SNOW_COLOR, snow), top);
        // Far out the floes get too small: their mean color only (no flicker)
        float far = smoothstep(0.12, 0.3, fwidth(p.x));
        vec3 mean = mix(color, uFloeMean, FLOE_COVER * FLOE_CELLS * min(floeShare / FLOE_FULL, 1.0) * keep);
        color = mix(near, mean, far);
    }
#endif
#endif
