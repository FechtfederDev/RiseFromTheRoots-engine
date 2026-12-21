// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// Look of the snow (terrainSnow): the color from the mean color of the texture (and a little of the texture), a fine
// grain, soft drifts lit from the side of the light, cool hollows, warm light and blue shade. One lookup of a noise
// texture (NOISE_UNIT); the shading of the original is mixed with the slope light of the field by the caller.
uniform float uSnowOn;
uniform vec3 uSnowMean;
// grain, drift, hollow, source
uniform vec4 uSnowParam;
// softness of the border of the snow layer, shift of the border by a coarse noise, share of the slope light of the field
uniform vec3 uSnowEdge;
uniform sampler2D uSnowNoise;
uniform vec4 uSnowUv;
const vec3 SNOW_COOL = vec3(0.86, 0.93, 1.07);
const vec3 SNOW_WARM = vec3(1.03, 1.0, 0.94);
vec3 terrainSnow(vec3 texColor, vec2 g, float light)
{
    vec3 base = mix(uSnowMean, texColor, uSnowParam.w);
    vec3 c = base;
    if(uSnowOn > 1.5)
    {
        // r: value noise 46 px, g: 17 px, b: grain, a: slope of the drifts towards the light
        vec4 n = texture2D(uSnowNoise, vec2(dot(uSnowUv.xy, g), dot(uSnowUv.zw, g)));
        float coarse = 2.0 * n.r - 1.0;
        float fine = 2.0 * n.g - 1.0;
        float grain = 2.0 * n.b - 1.0;
        float lit = 2.0 * n.a - 1.0;
        // Soft patches of a slightly lighter and darker snow
        c *= 1.0 + 0.03 * coarse + 0.015 * fine;
        // Hollows (the exposure of the field, bent by the noise so the triangles do not show): a cool tint, darker
        float hollow = 1.0 - smoothstep(0.1, 0.55, vMount.y + 0.15 * coarse + 0.08 * fine);
        c = mix(c, c * vec3(0.9, 0.95, 1.08) * 0.94, uSnowParam.z * hollow);
        // Drifts: a lit and a dark flank each, more on the steeper ground
        c *= 1.0 + uSnowParam.y * lit * mix(0.7, 1.0, vMount.w);
        c *= 1.0 + uSnowParam.x * grain;
    }
    // Warm light and blue shade
    c *= mix(SNOW_COOL, SNOW_WARM, smoothstep(0.5, 1.2, light));
    return c;
}
