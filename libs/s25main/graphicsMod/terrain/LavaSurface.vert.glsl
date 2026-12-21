// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform float uGroundY;
uniform vec2 uPeriod;
uniform vec2 uBase[3];
uniform vec2 uRot[3];
uniform vec2 uShift[3];
varying vec2 vGround;
varying float vShade;
varying vec2 vTex;
varying vec4 vField;
varying vec4 vGeom;
varying vec3 vBary;
varying vec3 vStream;
varying vec4 vGroundColor;
void main()
{
    gl_Position = ftransform();
    vTex = gl_MultiTexCoord0.xy;
    vGround = vec2(gl_Vertex.x, gl_Vertex.y * uGroundY);
    vShade = gl_Color.r;
    vField = gl_MultiTexCoord1;
    vGeom = gl_MultiTexCoord2;
    // (color of the ground next to the corner, premultiplied by whether it is known: interpolates to the known ones)
    vGroundColor = vec4(gl_MultiTexCoord3.rgb * gl_MultiTexCoord3.a, gl_MultiTexCoord3.a);
    float k = gl_MultiTexCoord2.z;
    vBary = vec3(k < 0.5 ? 1.0 : 0.0, (k > 0.5 && k < 1.5) ? 1.0 : 0.0, k > 1.5 ? 1.0 : 0.0);
    // Hot streams (noise layer 0, cells of about 4 nodes): smooth enough to be interpolated between the corners
    vStream = worldNoise(vGround / uPeriod * uBase[0] + uShift[0], uBase[0], uRot[0]);
}
