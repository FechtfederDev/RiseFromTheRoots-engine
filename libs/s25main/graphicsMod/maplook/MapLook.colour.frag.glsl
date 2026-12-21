// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// Colours of the map look (graphicsMod::mapLook::applyColour does the same per pixel for the paler world)
uniform sampler2D image;
// What covers each pixel: r a building, flag or figure, g the body of a road, b the light of a road
uniform sampler2D cover;
// Light of the glow added onto the world
uniform sampler2D glow;
uniform vec2 invSize;
// Share of the colour kept, contrast of the brightness around pivot, share of the colour the pixels in the colour of
// a player keep at least, share of their colour the roads keep at least
uniform float colour;
uniform float contrast;
uniform float colourKept;
uniform float roadKept;
uniform float pivot;
// Warm grey the world grows paler towards, divided by its brightness
uniform vec3 paper;
// Warm light added onto the roads
uniform vec3 roadLight;
// Player colours divided by their brightest channel; a pixel is in one from saturation.x, fully from .y, when its
// tint lies closer than hue.x to it, not from hue.y on
uniform vec3 playerTints[8];
uniform int numPlayerTints;
uniform vec2 saturation;
uniform vec2 hue;
const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);
// Style of the map: 0 the world grows paler towards the paper, 1 a sepia plan drawn in ink (MapLook.sepia.glsl), 2 the
// colours stay and only the light is added
uniform int style;
#include "maplook/MapLook.sepia.glsl"

void main()
{
    vec2 uv = gl_FragCoord.xy * invSize;
    vec3 rgb = texture2D(image, uv).rgb;
    vec3 covered = texture2D(cover, uv).rgb;
    float luma = dot(rgb, LUMA);
    float high = max(rgb.r, max(rgb.g, rgb.b));
    float low = min(rgb.r, min(rgb.g, rgb.b));
    float sat = high > 0.0 ? (high - low) / high : 0.0;
    vec3 tint = high > 0.0 ? rgb / high : vec3(0.0);
    float closest = 1e9;
    for(int i = 0; i < 8; i++)
    {
        if(i < numPlayerTints)
            closest = min(closest, distance(tint, playerTints[i]));
    }
    float player = smoothstep(saturation.x, saturation.y, sat) * (1.0 - smoothstep(hue.x, hue.y, closest));
    float keep = mix(colour, max(colour, colourKept), player);
    keep = mix(keep, max(keep, roadKept), covered.g);
    keep = mix(keep, 1.0, covered.r);
    float shift = (luma - pivot) * (contrast - 1.0) * (1.0 - covered.r);
    vec3 grey = luma * paper;
    vec3 roadLit = roadLight * (covered.b * (1.0 - covered.r));
    vec3 glowLit = texture2D(glow, uv).rgb;
    vec3 light = roadLit + glowLit;
    if(style == 1)
        gl_FragColor = vec4(clamp(sepiaPlan(uv, rgb, covered, player, roadLit, glowLit), 0.0, 1.0), 1.0);
    else if(style == 2)
        gl_FragColor = vec4(clamp(rgb + light, 0.0, 1.0), 1.0);
    else
        gl_FragColor = vec4(clamp(grey + (rgb - grey) * keep + shift + light, 0.0, 1.0), 1.0);
}
