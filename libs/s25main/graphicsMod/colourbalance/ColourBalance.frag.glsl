// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D image; // the world drawn so far
uniform sampler2D mask;  // RGBA8: red = layer, blue = strength of a cast shadow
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
#include "core/glsl/color.glsl"

const float BUILDING = 5.0;
const float TREE = 8.0;
const float TERRAIN = 1.0;
// A pixel with a cast shadow of this strength (of 255) or more belongs to no class: light, not material
const float SHADOW_LIMIT = 32.0;
const float DARK_LIMIT = 8.0;
const vec3 WHITE = vec3(0.95047, 1.0, 1.08883);
const mat3 TO_XYZ = mat3(0.4124564, 0.2126729, 0.0193339, 0.3575761, 0.7151522, 0.1191920, 0.1804375, 0.0721750,
                         0.9503041);
const mat3 FROM_XYZ = mat3(3.2404542, -0.9692660, 0.0556434, -1.5371385, 1.8760108, -0.2040259, -0.4985314, 0.0415560,
                           1.0572252);

vec3 toLab(vec3 rgb)
{
    vec3 xyz = TO_XYZ * toLinear(rgb) / WHITE;
    vec3 f = mix((24389.0 / 27.0 * xyz + 16.0) / 116.0, pow(xyz, vec3(1.0 / 3.0)), step(vec3(216.0 / 24389.0), xyz));
    return vec3(116.0 * f.y - 16.0, 500.0 * (f.x - f.y), 200.0 * (f.y - f.z));
}

vec3 fromLab(vec3 lab)
{
    float fy = (lab.x + 16.0) / 116.0;
    vec3 f = vec3(fy + lab.y / 500.0, fy, fy - lab.z / 200.0);
    vec3 f3 = f * f * f;
    vec3 xyz = mix((116.0 * f - 16.0) / (24389.0 / 27.0), f3, step(vec3(216.0 / 24389.0), f3)) * WHITE;
    return toSrgb(clamp(FROM_XYZ * xyz, 0.0, 1.0));
}

// Class of a pixel of the mask: 0 building, 1 foliage, 2 ground, -1 none
int classAt(vec2 uv)
{
    vec4 m = texture2D(mask, uv);
    if(m.b * 255.0 >= SHADOW_LIMIT)
        return -1;
    float layer = floor(m.r * 255.0 + 0.5);
    if(layer == BUILDING)
        return 0;
    if(layer == TREE)
        return 1;
    return layer == TERRAIN ? 2 : -1;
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
            if(classAt(uv + vec2(float(x), float(y)) * invSize) == cls)
                sum += weight;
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
    for(int cls = 0; cls < 3; cls++)
    {
        float w = share(uv, cls);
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
    gl_FragColor = vec4(fromLab(out_lab), c.a);
}
