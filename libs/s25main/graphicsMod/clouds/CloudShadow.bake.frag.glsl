// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// Pattern map of the cloud shadows: both layers over one map period, texel i at (i + 0.5) * invSize map periods
#include "clouds/CloudShadow.pattern.glsl"
uniform vec2 cells;
uniform vec2 invSize;

void main()
{
    gl_FragColor = vec4(0.5 + 0.5 * cloudLayersOf(gl_FragCoord.xy * invSize, cells), 0.5, 1.0);
}
