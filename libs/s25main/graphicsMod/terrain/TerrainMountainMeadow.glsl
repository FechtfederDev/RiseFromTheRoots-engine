// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// Mountain meadow of the greenland (terrainMountainMeadow): rock plates (warm or cool) with a lit relief and dark
// joints, grass in the joints and in patches, moss on the rock next to the grass, in the colors of the materials of
// the original texture. Two lookups of one texture (TEXTURE_UNIT): fine (the plates) and coarse (moves the patches).
uniform float uMeadowOn;
// relief, moss, share of the original texture, half width of the border of the grass
uniform vec4 uMeadowP;
// threshold of the grass (1 - its share), share of the cool rock, unused, unused
uniform vec4 uMeadowShare;
uniform vec3 uMeadowGrass;
uniform vec3 uMeadowWarm;
uniform vec3 uMeadowCool;
uniform sampler2D uMeadowTex;
uniform vec4 uMeadowUv0;
uniform vec4 uMeadowUv1;
// Weight of the coarse lookup on the priority of the grass
const float MEADOW_SHIFT = 0.8;
vec3 terrainMountainMeadow(vec3 texColor, vec2 g)
{
    // r tone of the plate, g relief, b priority of the grass, a smooth noise
    vec4 a = texture2D(uMeadowTex, vec2(dot(uMeadowUv0.xy, g), dot(uMeadowUv0.zw, g)));
    vec4 b = texture2D(uMeadowTex, vec2(dot(uMeadowUv1.xy, g), dot(uMeadowUv1.zw, g)));
    float relief = 2.0 * a.g - 1.0;
    // Rock: a warm or a cool plate, lit flanks and dark joints
    // (the slate a little towards the warm rock: grey, not blue)
    vec3 rock = mix(uMeadowWarm, mix(uMeadowCool, uMeadowWarm, 0.3), smoothstep(-0.03, 0.03, uMeadowShare.y - a.r));
    rock *= 1.0 + uMeadowP.x * relief;
    // Grass: where its priority is above the threshold (joints and patches, moved by the coarse lookup)
    float prio = a.b + MEADOW_SHIFT * (b.a - 0.5);
    float t = uMeadowShare.x;
    float grass = smoothstep(t - uMeadowP.w, t + uMeadowP.w, prio);
    // (a little darker and drier than the grass of the texture: mountain grass)
    vec3 green = mix(uMeadowGrass * (0.8 + 0.26 * a.a), 0.7 * uMeadowWarm, 0.12) * (1.0 + 0.25 * uMeadowP.x * relief);
    // Moss: on the rock next to the grass and in a few spots, a darker olive
    float moss = uMeadowP.y * max(smoothstep(t - 0.24, t - 0.02, prio), 0.6 * smoothstep(0.62, 0.86, a.a));
    rock = mix(rock, 0.45 * rock + 0.45 * uMeadowGrass, moss);
    vec3 c = mix(rock, green, grass);
    return mix(c, texColor, uMeadowP.z);
}
