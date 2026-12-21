// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying vec2 vLocal;
void main()
{
    gl_Position = ftransform();
    vLocal = gl_MultiTexCoord0.xy;
}
