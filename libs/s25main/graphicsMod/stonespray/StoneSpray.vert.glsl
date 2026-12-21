// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying vec3 vSpray; // position in the quad (-1 to 1) and the opacity of the drop
varying vec2 vShape; // length to width ratio and softness
void main()
{
    gl_Position = gl_Vertex;
    vSpray = gl_MultiTexCoord0.xyz;
    vShape = gl_MultiTexCoord1.xy;
}
