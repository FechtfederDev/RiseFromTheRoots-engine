// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying vec2 vWorld;
varying float vShade;
varying vec4 vNodes;
varying vec4 vEnd0;
varying vec4 vEnd1;
varying vec4 vSplit;
void main()
{
    gl_Position = ftransform();
    vWorld = gl_Vertex.xy;
    vShade = gl_Color.r;
    vNodes = gl_MultiTexCoord0;
    vEnd0 = gl_MultiTexCoord1;
    vEnd1 = gl_MultiTexCoord2;
    vSplit = gl_MultiTexCoord3;
}
