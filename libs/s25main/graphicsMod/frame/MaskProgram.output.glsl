// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GRAPHICS_MOD_MASK_PROGRAM_OUTPUT_GLSL
#define GRAPHICS_MOD_MASK_PROGRAM_OUTPUT_GLSL
// Output of the sprite draws of the mask pass (MaskProgram.frag.glsl, MaskProgram.batch.frag.glsl): discards the
// fragment or returns its mask value
uniform sampler2D tex;
uniform sampler2D light;
uniform vec2 lightScale;
// Sun height (wall_light_sun_height): number of steps (0 none), and in full shadow: sunny side times x, then plus y
// steps of the mask
uniform float steps;
uniform vec2 full;
// Per draw (MaskProgram.vert.glsl): x mode (0 flat, 1 soft shadow, 2 light, 3 light with the sun height,
// maskProgram::Mode), y minAlpha, z flat: color code (r * 65536 + g * 256 + b), soft shadow: strength, light and sun:
// layer code. A value is the same at every vertex of a draw, so it reaches the fragments unchanged.
varying vec3 values;
// Light: slope (wall_light_slope), sunny side times x, then plus y steps of the mask. Sun: y of the foot of the object,
// height of half the sun on it (wallLight::getSunCenter) and width of the ramp (world pixels)
varying vec3 lightPars;
varying float objY;
vec4 maskOutput()
{
    vec4 t = texture2D(tex, gl_TexCoord[0].st);
    float mode = floor(values.x + 0.5);
    float minAlpha = values.y;
    if(mode == 1.0)
    {
        // Only black pixels are shadow, soft edges of the body are colored and stay unmarked
        if(t.a <= 0.0 || max(t.r, max(t.g, t.b)) > 4.0 / 255.0)
            discard;
        return vec4(0.0, 0.0, min(t.a * values.z, 1.0), 1.0);
    }
    if(mode == 0.0)
    {
        // The alpha test of the fixed function, which compares alpha and reference in the 8 bits of the target
        if(floor(t.a * 255.0 + 0.5) <= floor(minAlpha * 255.0 + 0.5))
            discard;
        float code = floor(values.z + 0.5);
        float r = floor(code / 65536.0);
        float g = floor((code - r * 65536.0) / 256.0);
        float b = code - r * 65536.0 - g * 256.0;
        return vec4(vec3(r, g, b) / 255.0, t.a);
    }
    if(t.a <= minAlpha)
        discard;
    // Map value v (1..255, 128 neutral) stored as 63 + round((v - 128) / 2) in 0..126 (wallLight::maskAlpha)
    float v = floor(texture2D(light, gl_TexCoord[0].st * lightScale).r * 255.0 + 0.5);
    float d = clamp(floor((v - 128.0) * 0.5 + 0.5), -63.0, 63.0);
    if(mode == 2.0)
        d = clamp(floor((d > 0.0 ? d * lightPars.x : d) + lightPars.y + 0.5), -63.0, 63.0);
    else
    {
        // Share of the sun at the height of this pixel above the foot, below the foot as at the foot
        // (wallLight::getObjectLit)
        float lit = clamp((max(lightPars.x - objY, 0.0) - lightPars.y) / lightPars.z + 0.5, 0.0, 1.0);
        if(steps > 1.5)
            lit = floor(lit * (steps - 1.0) + 0.5) / (steps - 1.0);
        d = clamp(floor((d > 0.0 ? d * mix(full.x, 1.0, lit) : d) + (1.0 - lit) * full.y + 0.5), -63.0, 63.0);
    }
    return vec4(floor(values.z + 0.5) / 255.0, 0.0, 0.0, (d + 63.0) / 255.0);
}
#endif
