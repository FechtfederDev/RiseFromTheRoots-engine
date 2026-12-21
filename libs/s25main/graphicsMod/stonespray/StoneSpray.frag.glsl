// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// Spray of the waves at the stones of the shore (stonespray/StoneSpray.h): a streak (a capsule along the flight of the
// drop, the head bright, the tail thinning out), a flat patch of foam or a soft cloud of mist, white with a slightly
// blue edge
varying vec3 vSpray;  // position in the quad (x along the length, y across, -1 to 1) and the opacity
varying vec2 vShape;  // length to width ratio (at least 1) and the softness of the edge 0 to 1
void main()
{
    float aspect = max(vShape.x, 1.0);
    vec2 p = vec2(vSpray.x * aspect, vSpray.y);
    float body = aspect - 1.0;
    float d = length(vec2(p.x - clamp(p.x, -body, body), p.y));
    float a = vSpray.z * (1.0 - smoothstep(0.55 * (1.0 - vShape.y), 1.0, d));
    // the head (front in flight) stronger than the tail
    a *= mix(1.0, mix(0.45, 1.0, 0.5 + 0.5 * vSpray.x), step(1.5, aspect));
    if(a <= 0.003)
        discard;
    gl_FragColor = vec4(mix(vec3(0.98, 0.995, 1.0), vec3(0.8, 0.91, 0.97), smoothstep(0.4, 1.0, d)), a);
}
