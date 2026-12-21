// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// gl_MultiTexCoord1: where the sun ray through this point meets the ground (xy, drawing space), the height of the point
// above its foot (z, world pixels) and the length of its shadow per pixel of height (w)
varying vec2 vLands;
varying float vHeight;
varying float vLength;
void main()
{
    gl_Position = ftransform();
    gl_TexCoord[0] = gl_MultiTexCoord0;
    vec4 lands = gl_ModelViewProjectionMatrix * vec4(gl_MultiTexCoord1.xy, 0.0, 1.0);
    vLands = lands.xy / lands.w * 0.5 + 0.5;
    vHeight = gl_MultiTexCoord1.z;
    vLength = gl_MultiTexCoord1.w;
}
