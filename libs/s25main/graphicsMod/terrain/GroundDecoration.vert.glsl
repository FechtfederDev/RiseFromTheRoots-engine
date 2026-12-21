// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying vec2 vWorld;
varying vec3 vShadeFree;
varying vec4 vDensity;
varying vec4 vLook;
void main()
{
    gl_Position = ftransform();
    vWorld = gl_Vertex.xy;
    vShadeFree = gl_Color.rgb;
    vDensity = gl_MultiTexCoord1;
    vLook = gl_MultiTexCoord2;
}
