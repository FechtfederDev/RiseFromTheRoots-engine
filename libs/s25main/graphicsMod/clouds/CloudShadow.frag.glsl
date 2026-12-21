// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
#include "clouds/CloudShadow.pattern.glsl"
uniform vec2 worldCenter;    // world pixel at the centre of the view
uniform vec2 screenCenter;   // centre of the view in pixels of the framebuffer (y up)
uniform float worldPerScreen;
uniform vec2 mapInvSize;     // 1 / size of the map in world pixels
uniform vec2 cells;          // cells of the large layer along the map (ground plane)
uniform vec2 driftLarge;     // shift of the layers with the wind (world pixels, wrapped into the map)
uniform vec2 driftSmall;
uniform float strength;      // darkening in linear light under a full cloud
// Both layers baked over one map period (red large, green small, -1..1 as 0..1); hasPatternMap 0: computed here
uniform sampler2D patternMap;
uniform float hasPatternMap;
// Share of the darkening per colour: the blue light of the sky still falls into the shade
const vec3 TINT = vec3(1.0, 0.97, 0.88);
// Weight of the small layer in the pattern
const float SMALL_SHARE = 0.35;
// Cloud cover: the pattern (about -0.6 .. 0.6) from COVER_FROM is shade, full from COVER_TO (soft edges)
const float COVER_FROM = -0.03;
const float COVER_TO = 0.17;

void main()
{
    // World pixel of this fragment: the screen y of the world runs down
    vec2 world = worldCenter + vec2(1.0, -1.0) * (gl_FragCoord.xy - screenCenter) * worldPerScreen;
    vec2 atLarge = (world + driftLarge) * mapInvSize;
    vec2 atSmall = (world + driftSmall) * mapInvSize;
    float large, small;
    if(hasPatternMap > 0.5)
    {
        large = texture2D(patternMap, atLarge).r * 2.0 - 1.0;
        small = texture2D(patternMap, atSmall).g * 2.0 - 1.0;
    } else
    {
        large = cloudLayersOf(atLarge, cells).x;
        small = cloudLayersOf(atSmall, cells).y;
    }
    float cloud = (1.0 - SMALL_SHARE) * large + SMALL_SHARE * small;
    float shade = smoothstep(COVER_FROM, COVER_TO, cloud);
    vec3 factor = vec3(1.0) - strength * shade * TINT;
    // The image is in sRGB: this factor darkens in linear light
    gl_FragColor = vec4(pow(factor, vec3(1.0 / 2.2)), 1.0);
}
