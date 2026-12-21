// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying vec2 vUv;
void main()
{
    vUv = gl_MultiTexCoord0.xy;
    gl_Position = gl_Vertex;
}
