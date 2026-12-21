// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying float height;
varying float swamp;
void main()
{
    gl_Position = ftransform();
    height = gl_MultiTexCoord0.x;
    swamp = gl_MultiTexCoord0.y;
}
