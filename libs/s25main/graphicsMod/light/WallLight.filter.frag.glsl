// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D image;
uniform sampler2D mask;
uniform vec2 invSize;
uniform float k;
uniform float kBright;
uniform float shoulder;
uniform float range;
uniform float view;
// Share of the shadow of other objects on a pixel (receivedOn 1: the green channel without the cover of the effects in
// alpha, castShadow): no sunny side there
uniform sampler2D received;
uniform float receivedOn;
#include "core/glsl/color.glsl"
void main()
{
    vec2 uv = gl_FragCoord.xy * invSize;
    vec4 c = texture2D(image, uv);
    float a = floor(texture2D(mask, uv).a * 255.0 + 0.5);
    if(view > 0.5)
    {
        gl_FragColor = vec4(vec3(a > 126.5 ? 128.0 / 255.0 : (128.0 + 2.0 * (a - 63.0)) / 255.0), 1.0);
        return;
    }
    // No light (alpha 127 and above: bodies without a map, nothing drawn) or neutral: the pixel stays exactly as it is
    if(a > 126.5 || abs(a - 63.0) < 0.5)
    {
        gl_FragColor = c;
        return;
    }
    float w = clamp(2.0 * (a - 63.0) / 127.0 * range, -range, range);
    // k on the shadow side, kBright on the sunny side (Curve)
    vec4 rec = receivedOn > 0.5 ? texture2D(received, uv) : vec4(0.0);
    float sun = 1.0 - rec.g * (1.0 - rec.a);
    float e = w < 0.0 ? k * w : kBright * w * sun;
    vec3 lin = toLinear(c.rgb);
    float g = exp2(e);
    if(e > 0.0 && shoulder > 0.0)
    {
        // Soft shoulder on the gain of the brightest channel (Reinhard): approaches white, no clipping
        float m = max(max(lin.r, lin.g), lin.b);
        float d = m * (g - 1.0);
        float m2 = m + d / (1.0 + shoulder * d / max(1.0 - m, 1e-6));
        g = m > 0.0 ? m2 / max(m, 1e-12) : g;
    }
    vec3 lit = clamp(lin * g, 0.0, 1.0);
    gl_FragColor = vec4(toSrgb(lit), c.a);
}
