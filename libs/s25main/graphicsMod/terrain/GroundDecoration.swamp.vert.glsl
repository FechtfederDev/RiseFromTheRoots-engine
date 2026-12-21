// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform vec3 uWind;
varying vec2 vLocal;
varying vec4 vClump;
varying vec4 vRand;
varying float vSway;
void main()
{
    gl_Position = ftransform();
    vec2 root = gl_MultiTexCoord1.xy;
    vLocal = gl_Vertex.xy - root;
    vClump = vec4(gl_MultiTexCoord1.zw, gl_Color.g, gl_Color.r);
    vRand = gl_MultiTexCoord2;
    vSway = uWind.z * sin(uWind.x + dot(root, vec2(-0.045, 0.027))) * (0.6 + 0.4 * sin(uWind.y + root.x * 0.011 + root.y * 0.004));
}
