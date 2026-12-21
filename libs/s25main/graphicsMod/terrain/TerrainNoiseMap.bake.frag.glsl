// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// The noise map over one map period (terrainNoiseMap): texel i holds terrainNoiseOf at the ground position
// (i + 0.5) * uTexelPx, mapped from -1..1 to 0..1
uniform vec2 uTexelPx;

void main()
{
    gl_FragColor = 0.5 + 0.5 * terrainNoiseOf(gl_FragCoord.xy * uTexelPx);
}
