// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// Look fade: the old picture (sharp t0, blurred t1) fades into the new one (sharp t2, blurred t3)
uniform sampler2D t0;
uniform sampler2D t1;
uniform sampler2D t2;
uniform sampler2D t3;
uniform vec2 invSize;  // 1 / size of the screen
uniform vec3 weights;  // blur of the old picture, share of the new one, blur of the new one (lookFade::Weights)

void main()
{
    vec2 uv = gl_FragCoord.xy * invSize;
    vec3 oldPicture = mix(texture2D(t0, uv).rgb, texture2D(t1, uv).rgb, weights.x);
    vec3 newPicture = mix(texture2D(t2, uv).rgb, texture2D(t3, uv).rgb, weights.z);
    gl_FragColor = vec4(mix(oldPicture, newPicture, weights.y), 1.0);
}
