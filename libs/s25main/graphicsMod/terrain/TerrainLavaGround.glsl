// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// Cobble ground at the lava (terrainLavaGround): tone, local contrast, relief and scorch towards the lava, from the
// brightness of the original texture (its structure stays) and the field of the closeness to the lava (NEAR_UNIT)
uniform float uLavaGround;
// Factor of the tone, extra local contrast, weight of the relief, factor at the lava
uniform vec4 uLavaGroundP;
// Size of a texel of the terrain texture and its largest texture coordinate (clamped there: no bleeding from outside
// the region of the terrain)
uniform vec2 uLavaGroundTexel;
uniform vec2 uLavaGroundTexMax;
uniform sampler2D uLavaNear;
// 1 / (node spacing x), 1 / (row spacing in ground pixels), 1 / nodes per row, 1 / rows
uniform vec4 uLavaNearMap;
#include "core/glsl/sun.glsl"
// Warm tint of the scorched ground
const vec3 LAVAG_TINT = vec3(1.0, 0.9, 0.8);
const vec3 LAVAG_LUMA = vec3(0.299, 0.587, 0.114);
// Share of the contrast and the relief zoomed in to 3x (the texture is smoothed there, its neighbours are not: the
// local contrast would bring the dithering back)
const float LAVAG_ZOOM_GAIN = 0.12;
float lavaGroundNear(vec2 g)
{
    float r = g.y * uLavaNearMap.y;
    float r0 = floor(r);
    float x = g.x * uLavaNearMap.x;
    // (odd rows are shifted half a node to the right; linear between the nodes of a row and between two rows)
    float a = texture2D(uLavaNear, vec2((x - 0.5 * mod(r0, 2.0) + 0.5) * uLavaNearMap.z, (r0 + 0.5) * uLavaNearMap.w)).r;
    float b = texture2D(uLavaNear, vec2((x - 0.5 * mod(r0 + 1.0, 2.0) + 0.5) * uLavaNearMap.z, (r0 + 1.5) * uLavaNearMap.w)).r;
    return mix(a, b, r - r0);
}
vec3 terrainLavaGround(sampler2D tex, vec3 c, vec2 uv, vec2 g, float footprint)
{
    vec3 r = c;
    if(uLavaGroundTexMax.x > 0.0)
    {
        vec2 lo = 0.5 * uLavaGroundTexel;
        vec2 hi = uLavaGroundTexMax - 0.5 * uLavaGroundTexel;
        vec2 t = uLavaGroundTexel;
        // Four neighbours (one texel away): the mean for the local contrast, their differences for the relief
        vec3 xp = texture2D(tex, clamp(uv + vec2(t.x, 0.0), lo, hi)).rgb;
        vec3 xm = texture2D(tex, clamp(uv - vec2(t.x, 0.0), lo, hi)).rgb;
        vec3 yp = texture2D(tex, clamp(uv + vec2(0.0, t.y), lo, hi)).rgb;
        vec3 ym = texture2D(tex, clamp(uv - vec2(0.0, t.y), lo, hi)).rgb;
        // (zoomed in a texel covers several screen pixels: the contrast and the relief would show as wide bands, so
        // they are weaker, full at a footprint of 1 world pixel per screen pixel; zoomed out they fade too: nearest
        // samples would shimmer when scrolling)
        float gain = mix(LAVAG_ZOOM_GAIN, 1.0, smoothstep(0.3, 1.0, footprint))
                     * (1.0 - 0.6 * smoothstep(1.2, 2.2, footprint));
        // Local contrast: the brightness against the mean of the four neighbours, the color scaled with it (hue stays)
        float l = dot(c, LAVAG_LUMA);
        float lm = 0.25 * dot(xp + xm + yp + ym, LAVAG_LUMA);
        r = c * clamp(1.0 + gain * uLavaGroundP.y * (l - lm) / max(l, 0.06), 0.4, 1.8);
        // Relief: the brightness as a height, lit where the ground rises away from the light (towards the sun on the
        // ground as in the texture, u right and v down; the difference of the heights one step to and from it from
        // the neighbours)
        vec2 toSun = normalize(SUN_LIGHT.xy);
        float lit = -toSun.x * dot(xp - xm, LAVAG_LUMA) + toSun.y * dot(ym - yp, LAVAG_LUMA);
        r *= clamp(1.0 + gain * uLavaGroundP.z * lit, 0.6, 1.5);
    }
    r *= uLavaGroundP.x;
    // Scorch towards the lava: darker and warmer
    float n = smoothstep(0.0, 1.0, lavaGroundNear(g));
    return r * mix(vec3(1.0), uLavaGroundP.w * LAVAG_TINT, n);
}
