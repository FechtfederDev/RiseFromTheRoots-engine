// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform float uPxPerWorld;
uniform float uHalfWidthPx;
uniform float uOpacity;
uniform float uDashFill;
uniform float uShadeScale;
uniform vec3 uColor;
varying vec4 vLine;
varying float vShade;
void main()
{
    float across = abs(vLine.y) * uPxPerWorld;
    float cover = clamp(uHalfWidthPx + 0.5 - across, 0.0, 1.0);
    float periodPx = vLine.z * uPxPerWorld / vLine.w;
    // A dash centered on each node (it follows the rounded bend there)
    float along = abs(fract(vLine.x * vLine.w + 0.5) - 0.5) * periodPx;
    cover *= clamp(0.5 * uDashFill * periodPx + 0.5 - along, 0.0, 1.0);
    float shade = min(vShade * uShadeScale, 1.0);
    gl_FragColor = vec4(uColor * shade, uOpacity * cover);
}
