// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// gl_MultiTexCoord1: the texel of the ground mask of the sprite (if it has one)
varying vec2 vGround;
void main()
{
    gl_Position = ftransform();
    gl_TexCoord[0] = gl_MultiTexCoord0;
    vGround = gl_MultiTexCoord1.xy;
    gl_FrontColor = gl_Color;
}
