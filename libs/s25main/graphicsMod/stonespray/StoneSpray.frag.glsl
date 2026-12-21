// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// Spray of the waves at the stones of the shore (stonespray/StoneSpray.h): a streak (a spindle along the flight of the
// drop, pointed at both ends, the head brighter than the tail), a soft cloud of mist or flat foam, tinted with the
// colour of the water, never pure white. Every shape fades to nothing before the rim of its quad, no edge shows
varying vec3 vSpray;  // position in the quad (x along the length, y across, -1 to 1) and the opacity
varying vec2 vShape;  // length to width ratio (at least 1) and the softness 0 to 1 (1: cloud or foam)
void main()
{
    float aspect = max(vShape.x, 1.0);
    float a;
    float tone;
    if(vShape.y >= 0.75 && vShape.y < 0.85)
    {
        // a piece of a band of foam (stoneSpray::BAND_SOFT): soft across only, the pieces join along the band
        float d = abs(vSpray.y);
        a = vSpray.z * (1.0 - smoothstep(0.25, 1.0, d));
        tone = 0.6 * d;
    }
    else if(vShape.y >= 0.85 && vShape.y < 0.95)
    {
        // a piece of foam lying on the water (stoneSpray::FOAM_SOFT): flat inside, a soft rim
        float d = length(vec2(vSpray.x, vSpray.y));
        a = vSpray.z * (1.0 - smoothstep(0.35, 1.0, d));
        tone = 0.6 * d;
    }
    else if(vShape.y >= 0.95)
    {
        // soft cloud or foam: the distance to the middle in the quad (an ellipse for flat foam), falling off smoothly
        float d = length(vec2(vSpray.x, vSpray.y));
        float f = 1.0 - smoothstep(0.0, 1.0, d);
        a = vSpray.z * f * f;
        tone = d;
    }
    else if(aspect < 1.5)
    {
        // droplet: small, round, soft
        float d = length(vec2(vSpray.x, vSpray.y));
        a = vSpray.z * (1.0 - smoothstep(0.2, 1.0, d));
        tone = d;
    }
    else
    {
        // streak: t from the tail (0) to the head (1), a spindle that is pointed at both ends
        float t = 0.5 + 0.5 * vSpray.x;
        float w = pow(max(sin(3.14159 * pow(clamp(t, 0.0, 1.0), 0.75)), 0.0), 0.7);
        float across = abs(vSpray.y) / max(w, 0.02);
        a = vSpray.z * (1.0 - smoothstep(0.15, 1.0, across)) * mix(0.25, 1.0, pow(t, 0.8));
        tone = across;
    }
    if(a <= 0.003)
        discard;
    // the colour of the water breaks through: the core a light grey-blue white, the rim and the tail more bluish
    gl_FragColor = vec4(mix(vec3(0.9, 0.96, 0.98), vec3(0.62, 0.8, 0.9), smoothstep(0.3, 1.0, tone)), min(a, 0.85));
}
