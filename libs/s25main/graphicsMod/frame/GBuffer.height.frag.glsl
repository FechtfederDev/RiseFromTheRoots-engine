// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
varying float height;
varying float swamp;
void main()
{
    // Green: 0 (no object), the swamp drawn as water 1 (id 65535, only with the extras of the water reflections)
    gl_FragData[0] = vec4(floor(clamp(height, 0.0, 1023.0) * 64.0 + 0.5) / 65535.0, step(0.5, swamp), 0.0, 0.0);
}
