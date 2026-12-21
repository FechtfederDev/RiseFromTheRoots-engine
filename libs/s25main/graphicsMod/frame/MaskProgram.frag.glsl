// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
#include "frame/MaskProgram.output.glsl"

void main()
{
    gl_FragData[0] = maskOutput();
    gl_FragData[1] = vec4(0.0);
}
