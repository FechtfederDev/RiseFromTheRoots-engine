// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform float uGroundY;
uniform float uEdge;
varying float vSwamp;
varying vec2 vGround;
varying float vShade;
varying float vShore;
varying vec2 vFlow;
varying float vLand;
varying vec2 vTex;
varying vec4 vEdge;
varying vec4 vKeep;
varying vec4 vGeom;
varying vec4 vSurf;
// Level water (water_natural level): the shade of the node relative to level ground and how level the water lies there
// (ShoreDistance::setLevelShade), on unit 2 with the share of swamp, in the water layer of the coast on green and blue
varying vec2 vLevel;
void main()
{
    gl_Position = ftransform();
    vSurf = gl_MultiTexCoord4;
    vTex = gl_MultiTexCoord0.xy;
    vEdge = gl_MultiTexCoord2;
    vGeom = gl_MultiTexCoord3;
    vKeep = vec4(2.0 * gl_Color.a - 1.0, gl_MultiTexCoord0.xyz);
    vGround = vec2(gl_Vertex.x, gl_Vertex.y * uGroundY);
    vShade = gl_Color.r;
    vShore = gl_MultiTexCoord1.x;
    vFlow = gl_MultiTexCoord1.yz;
    vLand = gl_MultiTexCoord1.w;
    // Share of swamp: the water layer of the coast carries it with its other values on unit 0, the triangles of the
    // terrain on unit 2
    vSwamp = uEdge > 0.5 ? gl_MultiTexCoord0.w : gl_MultiTexCoord2.x;
    vLevel = uEdge > 0.5 ? gl_Color.gb : gl_MultiTexCoord2.yz;
}
