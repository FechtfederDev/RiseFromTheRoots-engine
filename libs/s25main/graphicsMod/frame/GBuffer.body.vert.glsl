// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
attribute vec4 body;
varying vec3 node;
varying float objY;
void main()
{
    gl_Position = ftransform();
    gl_Position.z = body.w * gl_Position.w;
    gl_TexCoord[0] = gl_TextureMatrix[0] * gl_MultiTexCoord0;
    node = body.xyz;
    objY = gl_Vertex.y;
}
