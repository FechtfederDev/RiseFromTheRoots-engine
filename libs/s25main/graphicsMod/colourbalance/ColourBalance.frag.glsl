// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D image; // the world drawn so far
// RGBA8: red = layer, green = share of ground (swampShare), blue = strength of a cast shadow
uniform sampler2D mask;
uniform vec2 invSize;
// Per class (building, foliage, ground): shadow lift (1 = 100 %), contrast change, saturation factor, hue turn (cos, sin);
// median and dark end of L*
uniform vec3 shadow;
uniform vec3 contrast;
uniform vec3 saturation;
uniform vec3 hueCos;
uniform vec3 hueSin;
uniform vec3 median;
uniform vec3 darkEnd;
// L* points added to the ground and the foliage at L* 50, less towards black and white (a parabola, keeps both ends),
// chroma in proportion; buildings and cast shadows keep their tones
uniform float midtones;
#include "core/glsl/color.glsl"

const float BUILDING = 5.0;
const float TREE = 8.0;
const float TERRAIN = 1.0;
const float WATER = 2.0;
// Green on terrain and water where a swamp fades into the water: from this (not ground) up to 255 (ground); below it
// the layer alone decides (swampShare::MASK_NONE)
const float SHARE_NONE = 16.0;
// A pixel with a cast shadow of this strength (of 255) or more belongs to no class: light, not material
const float SHADOW_LIMIT = 32.0;
const float DARK_LIMIT = 8.0;

// How much a pixel of the mask belongs to the class: 0 building, 1 foliage, 2 ground
float memberOf(vec2 uv, int cls)
{
    vec4 m = texture2D(mask, uv);
    if(m.b * 255.0 >= SHADOW_LIMIT)
        return 0.0;
    float layer = floor(m.r * 255.0 + 0.5);
    if(cls == 0)
        return float(layer == BUILDING);
    if(cls == 1)
        return float(layer == TREE);
    float green = floor(m.g * 255.0 + 0.5);
    if(green < SHARE_NONE || (layer != TERRAIN && layer != WATER))
        return float(layer == TERRAIN);
    return smoothstep(SHARE_NONE, 255.0, green);
}

// Share of the class around the pixel (3x3 neighbourhood, binomial weights, softens the borders of the class)
float share(vec2 uv, int cls)
{
    float sum = 0.0;
    for(int y = -1; y <= 1; y++)
    {
        for(int x = -1; x <= 1; x++)
        {
            float weight = (2.0 - abs(float(x))) * (2.0 - abs(float(y)));
            sum += weight * memberOf(uv + vec2(float(x), float(y)) * invSize, cls);
        }
    }
    return sum / 16.0;
}

void main()
{
    vec2 uv = gl_FragCoord.xy * invSize;
    vec4 c = texture2D(image, uv);
    vec3 lab = toLab(c.rgb);
    vec3 out_lab = lab;
    float lifted = 0.0;
    for(int cls = 0; cls < 3; cls++)
    {
        float w = share(uv, cls);
        if(cls > 0)
            lifted += w;
        if(w <= 0.0 || lab.x <= DARK_LIMIT)
            continue;
        float med = median[cls];
        float l = lab.x;
        float dark = clamp((med - l) / max(med - darkEnd[cls], 1.0), 0.0, 1.0);
        dark = dark * dark * (3.0 - 2.0 * dark);
        l *= 1.0 + shadow[cls] * dark;
        l = med + (l - med) * (1.0 + contrast[cls]);
        vec2 ab = saturation[cls] * vec2(lab.y * hueCos[cls] - lab.z * hueSin[cls],
                                          lab.y * hueSin[cls] + lab.z * hueCos[cls]);
        out_lab = mix(out_lab, vec3(clamp(l, 0.0, 100.0), ab), w);
    }
    // The colour grows with the lightness (same saturation), a lifted tone does not get pale
    float lift = midtones * lifted * out_lab.x * (100.0 - out_lab.x) / 2500.0;
    out_lab.yz *= (out_lab.x + lift) / max(out_lab.x, 1.0);
    out_lab.x += lift;
    gl_FragColor = vec4(fromLab(out_lab), c.a);
}
