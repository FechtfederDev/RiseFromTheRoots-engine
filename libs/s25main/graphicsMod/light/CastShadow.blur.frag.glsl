// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uTex;
uniform vec2 uStep;
varying vec2 vUv;
void main()
{
    vec4 sum = texture2D(uTex, vUv) * 0.2270270270;
    sum += (texture2D(uTex, vUv + uStep * 1.3846153846) + texture2D(uTex, vUv - uStep * 1.3846153846)) * 0.3162162162;
    sum += (texture2D(uTex, vUv + uStep * 3.2307692308) + texture2D(uTex, vUv - uStep * 3.2307692308)) * 0.0702702703;
    gl_FragColor = sum;
}
