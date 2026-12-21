// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying vec2 vUv;
varying vec4 vColor;
void main()
{
    gl_Position = ftransform();
    vUv = gl_MultiTexCoord0.xy;
    vColor = gl_Color;
}
