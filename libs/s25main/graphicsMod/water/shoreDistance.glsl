// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Core of the family water: the smooth shore distance (surf distance) from its texture, the signed
// distance to the border of the water and the broken edge of ice.
#ifndef WATER_SHORE_DISTANCE_GLSL
#define WATER_SHORE_DISTANCE_GLSL
// Texture of the surf distance (ShoreDistance::SURF_TEXELS, SURF_ROW, SURF_DISTANCE_RADIUS)
const float SURF_TEXELS = 2.0;
const float SURF_ROW = 0.8660254;
const float SURF_RADIUS = 3.0;
// Surf distance at a position on the ground plane in node spacings (ShoreDistance::sampleSurfDistance): cubic B-spline
// over 4 x 4 texels (ShoreDistance::SURF_TEXELS per node spacing and per row of nodes, SURF_ROW, SURF_DISTANCE_RADIUS).
// The texels are read exactly (nearest): 16 bit on red (high byte) and green (low byte). Filtering by the hardware
// rounds an 8 bit channel to 8 bits on some drivers (llvmpipe): the high byte stepped, seams at every texel.
float surfTexel(vec2 c)
{
    return dot(texture2D(uSurfTexture, (c + 0.5) / uSurfTextureSize).rg, vec2(65280.0, 255.0) / 65535.0);
}
float surfRow(vec2 c, vec4 w)
{
    return w.x * surfTexel(c - vec2(1.0, 0.0)) + w.y * surfTexel(c) + w.z * surfTexel(c + vec2(1.0, 0.0))
           + w.w * surfTexel(c + vec2(2.0, 0.0));
}
vec4 surfWeights(float f)
{
    float f2 = f * f;
    float f3 = f2 * f;
    return vec4(1.0 - 3.0 * f + 3.0 * f2 - f3, 4.0 - 6.0 * f2 + 3.0 * f3, 1.0 + 3.0 * f + 3.0 * f2 - 3.0 * f3, f3) / 6.0;
}
float surfDistance(vec2 pos)
{
    vec2 t = vec2(pos.x, pos.y / SURF_ROW) * SURF_TEXELS - 0.5;
    vec2 i = floor(t);
    vec2 f = t - i;
    vec4 wx = surfWeights(f.x);
    vec4 wy = surfWeights(f.y);
    float v = wy.x * surfRow(i - vec2(0.0, 1.0), wx) + wy.y * surfRow(i, wx) + wy.z * surfRow(i + vec2(0.0, 1.0), wx)
              + wy.w * surfRow(i + vec2(0.0, 2.0), wx);
    return (2.0 * v - 1.0) * SURF_RADIUS;
}
// Water layer of the coast (in units of the share of water among the soft triangles around, 0.5 at a straight shore):
// how strongly lonely triangles keep their terrain in the middle (as the terrain surface). The line lies at most
// (run + amp + soft + |line - 0.5|) * 2 node spacings off the triangle edge (uCoast, waterSurface::getShoreReach).
const float EDGE_KEEP = 0.65;
// How strongly the middle of an edge between two water (land) triangles stays water (land): narrow channels stay
// connected, the shore still meanders
const float EDGE_INNER_WATER = 0.3;
const float EDGE_INNER_LAND = 0.1;
// Signed distance to the border of the water in node spacings (positive in water), nodes on the border keep ice
// around them (waterSurface::getShoreSignedDistance)
float shoreSignedDistance(vec3 b)
{
    return triangleBorderDistance(floor(vGeom.xyz + 0.5), floor(vGeom.w + 0.5), b, uIceEdge.y);
}
// Random value (0..1, tilted within the cell) of the cell whose point is nearest to g (cells of about sizePx ground pixels, a whole number
// across the map so they wrap around with it): angular pieces fixed to the world
float breakCell(vec2 g, float sizePx)
{
    vec2 n = max(floor(uPeriod / sizePx + 0.5), 1.0);
    vec2 q = g / uPeriod * n;
    vec2 i = floor(q);
    vec2 f = q - i;
    float best = 9.0;
    float value = 0.0;
    for(int y = -1; y <= 1; y++)
    {
        for(int x = -1; x <= 1; x++)
        {
            vec2 o = vec2(float(x), float(y));
            vec2 c = mod(i + o, n);
            vec2 at = o + 0.1 + 0.8 * vec2(hashUnit(c + vec2(sizePx, 3.0)), hashUnit(c + vec2(11.0, sizePx)));
            float dd = dot(at - f, at - f);
            if(dd < best)
            {
                best = dd;
                // (a random tilt per cell: the pieces of the line run at angles, not only along the triangle edge)
                vec2 tilt = vec2(hashUnit(c + vec2(23.0, sizePx)), hashUnit(c + vec2(sizePx, 29.0))) - 0.5;
                value = hashUnit(c + vec2(5.0 + sizePx, 17.0)) + 1.2 * dot(tilt, f - at);
            }
        }
    }
    // (squared: most pieces lie close to the border, a few stick out further: broken chunks, a small mean offset)
    value = clamp(value, 0.0, 1.0);
    return value * value;
}
#endif
