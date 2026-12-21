// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// The zones of the land on the map table (FarViewMilitaryZones.h), included by FarViewOverlay.glsl after the ground and
// fvOver: the alpha of a texel of fvGround holds the code of its node. The own land is hatched by its zones, crossed
// at the border, single in the middle, not inland; the land of enemies is dotted in the colour of its owner. The
// patterns lie on the map (they move with it), their lines and dots are as thin at every zoom.
#ifndef GRAPHICS_MOD_FAR_VIEW_MILITARY_ZONES_GLSL
#define GRAPHICS_MOD_FAR_VIEW_MILITARY_ZONES_GLSL

// Opacity of the hatching of the own land and of the dots on the land of enemies (0 none)
uniform vec2 fvZones;
// Colour of each player, of the dots on his land
#define FV_LAND_PLAYERS 8
uniform vec3 fvLandColours[FV_LAND_PLAYERS];

// Codes of the nodes (militaryZones): 0 none, the own land inland, in the middle and at the border, from FV_ZONE_ENEMY
// on the land of the player code - FV_ZONE_ENEMY
const float FV_ZONE_INLAND = 1.0;
const float FV_ZONE_MIDDLE = 2.0;
const float FV_ZONE_BORDER = 3.0;
const float FV_ZONE_ENEMY = 4.0;

// The pattern (mapTable::getZonePattern): x world pixels from a line of the hatching to the next, y the width of a line
// in pixels of the interface, z world pixels from a dot on the land of enemies to the next in its row (the rows as far
// apart, every other half a step aside), w the width of a dot in pixels of the interface
uniform vec4 fvZonePattern;
// A pattern fades out while its lines or dots come closer on the screen than these pixels and is gone at half of it,
// else it would cover the map far out
const float FV_ZONE_LOD_PX = 6.0;
// The pale ink of the hatching on the plan
const vec3 FV_ZONE_COLOUR = vec3(0.88, 0.92, 0.96);
const float FV_HALF_SQRT2 = 0.70710678;

float fvNodeCode(vec2 node)
{
    vec2 uv = (node - fvGroundArea.xy + 0.5) / fvGroundArea.zw;
    return floor(texture2D(fvGround, uv).a * 255.0 + 0.5);
}

// The land at the point p of the flat map by the nodes of the triangle of the terrain round it, each by its weight
// there: x the share of the own land, y of the border, z of the border and the middle, w of the land of enemies;
// enemy the player of the node of an enemy weighing most there (-1 none)
vec4 fvLandShares(vec2 p, out float enemy)
{
    float i, row, f, t, aside;
    fvGroundSquare(p, i, row, f, t, aside);
    vec2 n0 = vec2(i, row);
    vec2 n1, n2;
    vec3 weight;
    if(aside > 0.0)
    {
        if(f + t <= 1.0)
        {
            n1 = vec2(i + 1.0, row);
            n2 = vec2(i, row + 1.0);
            weight = vec3(1.0 - f - t, f, t);
        } else
        {
            n0 = vec2(i + 1.0, row + 1.0);
            n1 = vec2(i, row + 1.0);
            n2 = vec2(i + 1.0, row);
            weight = vec3(f + t - 1.0, 1.0 - f, 1.0 - t);
        }
    } else if(f >= t)
    {
        n1 = vec2(i + 1.0, row);
        n2 = vec2(i + 1.0, row + 1.0);
        weight = vec3(1.0 - f, f - t, t);
    } else
    {
        n1 = vec2(i, row + 1.0);
        n2 = vec2(i + 1.0, row + 1.0);
        weight = vec3(1.0 - t, t - f, f);
    }
    vec3 code = vec3(fvNodeCode(n0), fvNodeCode(n1), fvNodeCode(n2));
    vec3 foe = step(FV_ZONE_ENEMY - 0.5, code);
    vec3 own = step(FV_ZONE_INLAND - 0.5, code) * (1.0 - foe);
    vec3 border = step(FV_ZONE_BORDER - 0.5, code) * own;
    vec3 middle = step(FV_ZONE_MIDDLE - 0.5, code) * own;
    vec3 foeWeight = foe * weight;
    enemy = -1.0;
    if(foeWeight.x > 0.0 && foeWeight.x >= max(foeWeight.y, foeWeight.z))
        enemy = code.x - FV_ZONE_ENEMY;
    else if(foeWeight.y > 0.0 && foeWeight.y >= foeWeight.z)
        enemy = code.y - FV_ZONE_ENEMY;
    else if(foeWeight.z > 0.0)
        enemy = code.z - FV_ZONE_ENEMY;
    return vec4(dot(own, weight), dot(border, weight), dot(middle, weight), dot(foe, weight));
}

// Share of a pattern of this step in world pixels left at screenPx pixels of the map per pixel of the screen
float fvZoneLod(float step, float screenPx)
{
    return smoothstep(0.5 * FV_ZONE_LOD_PX, FV_ZONE_LOD_PX, step / screenPx);
}

// Opacity of a line of a hatching at u, world pixels across its lines
float fvHatchLine(float u, float screenPx)
{
    float px = abs(fract(u / fvZonePattern.x + 0.5) - 0.5) * fvZonePattern.x / screenPx;
    // (as much of the pixel as the line covers, as the lines of the grid)
    float width = fvZonePattern.y * fvGrid.w;
    return clamp((1.0 + width) * 0.5 - px, 0.0, min(width, 1.0)) * fvZoneLod(fvZonePattern.x, screenPx);
}

// Opacity of a dot on the land of enemies at the pixel w of the map
float fvLandDot(vec2 w, float screenPx)
{
    vec2 cell = w / fvZonePattern.z;
    cell.x -= 0.5 * mod(floor(cell.y), 2.0);
    float px = length((fract(cell) - 0.5) * fvZonePattern.z) / screenPx;
    return clamp(0.5 * fvZonePattern.w * fvGrid.w + 0.5 - px, 0.0, 1.0) * fvZoneLod(fvZonePattern.z, screenPx);
}

vec3 fvLandColour(float player)
{
    vec3 colour = vec3(0.0);
    for(int k = 0; k < FV_LAND_PLAYERS; k++)
    {
        if(abs(float(k) - player) < 0.5)
            colour = fvLandColours[k];
    }
    return colour;
}

// The ink below with the zones of the land at the pixel w of the map over it
vec4 fvLandZones(vec2 w, float screenPx, vec4 ink)
{
    float enemy;
    vec4 share = fvLandShares(fvGroundPoint(w), enemy);
    // The edge of a land runs through its outermost nodes, where the boundary stones stand: a triangle lies in it only
    // with all its nodes; soft over a pixel of the screen outwards
    float edge = screenPx / FV_NODE_PX;
    float own = smoothstep(1.0 - edge, 1.0, share.x);
    if(fvZones.x > 0.0 && own > 0.0)
    {
        // (two zones meet where each has half of the own land)
        float slash = smoothstep(0.5 - edge, 0.5 + edge, share.z);
        float back = smoothstep(0.5 - edge, 0.5 + edge, share.y);
        float line = max(slash * fvHatchLine((w.x + w.y) * FV_HALF_SQRT2, screenPx),
                         back * fvHatchLine((w.x - w.y) * FV_HALF_SQRT2, screenPx));
        ink = fvOver(ink, FV_ZONE_COLOUR, fvZones.x * own * line);
    }
    if(fvZones.y > 0.0 && enemy >= 0.0)
    {
        float foe = smoothstep(1.0 - edge, 1.0, share.w);
        ink = fvOver(ink, fvLandColour(enemy), fvZones.y * foe * fvLandDot(w, screenPx));
    }
    return ink;
}

#endif
