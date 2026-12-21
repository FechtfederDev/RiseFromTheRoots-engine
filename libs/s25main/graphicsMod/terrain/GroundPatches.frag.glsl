// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// Cover of the patch (alpha: share of its neighbourhood covered, hdAssets::makeGroundPatchCover)
uniform sampler2D uCover;
varying vec4 vUvGround;
varying vec4 vColor;

#include "terrain/HdGround.glsl"

// The edge of the patch lies where the cover is EDGE_COVER, the sand fades in over EDGE_WIDTH of the cover around it.
// Noise fixed to the world moves it by up to EDGE_NOISE, in cells of EDGE_CELL ground pixels and a finer half of that,
// so the sand runs into the ground in tongues and flecks instead of along the outline of the sprite.
const float EDGE_COVER = 0.45;
const float EDGE_WIDTH = 0.5;
const float EDGE_NOISE = 0.25;
const float EDGE_CELL = 7.0;

void main()
{
    vec2 ground = vUvGround.zw;
    float cover = texture2D(uCover, vUvGround.xy).a;
    float n = 0.65 * valueNoise(ground / EDGE_CELL) + 0.35 * valueNoise(ground / (0.5 * EDGE_CELL) + vec2(17.0, 5.0));
    float edge = EDGE_COVER + EDGE_NOISE * (n - 0.5) * 2.0;
    float alpha = smoothstep(edge - 0.5 * EDGE_WIDTH, edge + 0.5 * EDGE_WIDTH, cover);
    // (nothing without the HD ground, uHdOn 0)
    gl_FragColor = vec4(min(terrainHdGround(ground) * vColor.rgb, 1.0), alpha * vColor.a * uHdOn);
}
