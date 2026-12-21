// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying vec4 vLine;
varying float vShade;
void main()
{
    gl_Position = ftransform();
    vLine = gl_MultiTexCoord0;
    vShade = gl_Color.r;
}
