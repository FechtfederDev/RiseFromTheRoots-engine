// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Noise of the terrain fragment shader that depends only on the ground position (terrainNoiseMap): read from a map
// baked once over the map period, or computed from the noise layers (lnoise, put in front of this) without one.
uniform sampler2D uNoiseMap;
// Map periods per ground pixel to read the map at (0: no map, the noise is computed)
uniform vec2 uNoiseMapScale;

// Mask of the soft transitions: three rotated layers, the border meanders around the triangle edges
float transitionNoiseOf(vec2 g)
{
    return 0.55 * lnoise(g, 7) + 0.3 * lnoise(g, 8) + 0.15 * lnoise(g, 9);
}
// Fine brightness of the ground, drift of the border of the snow
float fineNoiseOf(vec2 g)
{
    return lnoise(g, 6);
}
// Tufts of grass on a beach and flecks of sand in the grass
float beachNoiseOf(vec2 g)
{
    return 0.6 * lnoise(g + vec2(31.0, 7.0), 9) + 0.4 * lnoise(g + vec2(3.0, 19.0), 8);
}
// Patches of the land on the rock and flecks of rock on the land
float rockNoiseOf(vec2 g)
{
    return 0.55 * lnoise(g + vec2(17.0, 41.0), 9) + 0.45 * lnoise(g + vec2(29.0, 11.0), 8);
}
// The four in the channels of the map (each in -1..1)
vec4 terrainNoiseOf(vec2 g)
{
    return vec4(transitionNoiseOf(g), fineNoiseOf(g), beachNoiseOf(g), rockNoiseOf(g));
}

vec4 readNoiseMap(vec2 g)
{
    return texture2D(uNoiseMap, g * uNoiseMapScale) * 2.0 - 1.0;
}
float transitionNoise(vec2 g)
{
    return uNoiseMapScale.x > 0.0 ? readNoiseMap(g).r : transitionNoiseOf(g);
}
float fineNoise(vec2 g)
{
    return uNoiseMapScale.x > 0.0 ? readNoiseMap(g).g : fineNoiseOf(g);
}
float beachNoise(vec2 g)
{
    return uNoiseMapScale.x > 0.0 ? readNoiseMap(g).b : beachNoiseOf(g);
}
float rockNoise(vec2 g)
{
    return uNoiseMapScale.x > 0.0 ? readNoiseMap(g).a : rockNoiseOf(g);
}
