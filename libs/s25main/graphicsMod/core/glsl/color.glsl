// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GRAPHICS_MOD_COLOR_GLSL
#define GRAPHICS_MOD_COLOR_GLSL
// Colour of the graphics mod (core/glsl/color.glsl): the sRGB curve, exact (linear part near black)
vec3 toLinear(vec3 c)
{
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}
vec3 toSrgb(vec3 c)
{
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}
// CIE Lab (D65 white, sRGB primaries) of an sRGB colour and back; the way back clamps to the colours sRGB can show
const vec3 LAB_WHITE = vec3(0.95047, 1.0, 1.08883);
const mat3 LAB_TO_XYZ = mat3(0.4124564, 0.2126729, 0.0193339, 0.3575761, 0.7151522, 0.1191920, 0.1804375, 0.0721750,
                             0.9503041);
const mat3 LAB_FROM_XYZ = mat3(3.2404542, -0.9692660, 0.0556434, -1.5371385, 1.8760108, -0.2040259, -0.4985314,
                               0.0415560, 1.0572252);
vec3 toLab(vec3 rgb)
{
    vec3 xyz = LAB_TO_XYZ * toLinear(rgb) / LAB_WHITE;
    vec3 f = mix((24389.0 / 27.0 * xyz + 16.0) / 116.0, pow(xyz, vec3(1.0 / 3.0)), step(vec3(216.0 / 24389.0), xyz));
    return vec3(116.0 * f.y - 16.0, 500.0 * (f.x - f.y), 200.0 * (f.y - f.z));
}
vec3 fromLab(vec3 lab)
{
    float fy = (lab.x + 16.0) / 116.0;
    vec3 f = vec3(fy + lab.y / 500.0, fy, fy - lab.z / 200.0);
    vec3 f3 = f * f * f;
    vec3 xyz = mix((116.0 * f - 16.0) / (24389.0 / 27.0), f3, step(vec3(216.0 / 24389.0), f3)) * LAB_WHITE;
    return toSrgb(clamp(LAB_FROM_XYZ * xyz, 0.0, 1.0));
}
#endif
