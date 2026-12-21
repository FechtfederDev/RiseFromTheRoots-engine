// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
#include "core/glsl/noise.glsl"
// Glow of the lava on its surroundings (lavaglow/LavaGlow.h): the gain of the colours, blended as dst * (1 + gain)
uniform sampler2D field;   // distance to the lava per node: 1 - steps / maxReach
uniform vec2 worldCenter;  // world pixel at the centre of the view
uniform vec2 screenCenter; // centre of the view in pixels of the framebuffer (y up)
uniform float worldPerScreen;
uniform vec4 fieldMap;     // 1 / node width, 1 / node row height on the ground, 1 / field width, 1 / field height
uniform vec2 mapInvSize;   // 1 / size of the map in world pixels
uniform vec2 cells;        // cells of the pattern of the phases along the map (the pattern repeats with it)
uniform vec3 glow;         // reach in nodes, light at the lava, flicker depth
uniform vec2 time;         // turns of the two swings (periods period and SECOND_SWING_PERIODS x period), whole turns off
uniform float groundScale; // ground y = world y * groundScale
uniform float maxReach;
uniform vec3 tint;         // colour of the light
const float TAU = 6.2831853;
// The swings of the flicker as lavaGlow::getFlicker
const float FIRST_SWING_WEIGHT = 0.65;
const float SECOND_SWING_WEIGHT = 0.35;
const float SECOND_SWING_PHASE_SCALE = 1.9;
const float SECOND_SWING_PHASE_OFFSET = 0.3;

float closeness(vec2 g)
{
    float r = g.y * fieldMap.y;
    float r0 = floor(r);
    float x = g.x * fieldMap.x;
    // (odd rows are shifted half a node to the right; linear between the nodes of a row and between two rows)
    float a = texture2D(field, vec2((x - 0.5 * mod(r0, 2.0) + 0.5) * fieldMap.z, (r0 + 0.5) * fieldMap.w)).r;
    float b = texture2D(field, vec2((x - 0.5 * mod(r0 + 1.0, 2.0) + 0.5) * fieldMap.z, (r0 + 1.5) * fieldMap.w)).r;
    return mix(a, b, r - r0);
}

// Value noise 0 to 1 whose lattice repeats every period cells
float phaseNoise(vec2 p, vec2 period)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hashUnit(mod(i, period)), hashUnit(mod(i + vec2(1.0, 0.0), period)), f.x),
               mix(hashUnit(mod(i + vec2(0.0, 1.0), period)), hashUnit(mod(i + vec2(1.0, 1.0), period)), f.x), f.y);
}

void main()
{
    vec2 world = worldCenter + vec2(1.0, -1.0) * (gl_FragCoord.xy - screenCenter) * worldPerScreen;
    float dist = (1.0 - closeness(vec2(world.x, world.y * groundScale))) * maxReach;
    float near = clamp(1.0 - dist / glow.x, 0.0, 1.0);
    near *= near;
    if(near <= 0.0)
    {
        gl_FragColor = vec4(0.0);
        return;
    }
    float phase = phaseNoise(world * mapInvSize * cells, cells);
    float a = 0.5 + 0.5 * sin(TAU * (time.x + phase));
    float b = 0.5 + 0.5 * sin(TAU * (time.y + SECOND_SWING_PHASE_SCALE * phase + SECOND_SWING_PHASE_OFFSET));
    float level = FIRST_SWING_WEIGHT * a + SECOND_SWING_WEIGHT * b;
    float factor = 1.0 - glow.z * (1.0 - level);
    gl_FragColor = vec4(tint * (glow.y * near * factor), 1.0);
}
