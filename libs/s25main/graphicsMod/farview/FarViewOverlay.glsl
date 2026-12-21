// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Overlay of the views of the far view (FarViewOverlay.h), included by the colour pass of the map look. It needs
// planOrigin and planScale (the pixel of the map at a pixel of the screen) and the sampler cover.
// Spots: fvA = (x, y in pixels of the map, radius, strength), fvB = (colour rgb, kind). Kinds: 0 a soft round light
// on
// the ground (radius in pixels), 1 lines of the strength (radius = reach in nodes), 2 an aura of the reach (nodes),
// 3 a mark that shines over everything (pixels), 4 an even band of a reach with a fixed edge (radius in nodes as the
// game counts them, strength the opacity inside of the edge), 5 a band whose fill lies on the water only, 6 the circle of
// the map table (radius in pixels, strength the power), 7 a band as 4 without its fill: a strong edge with a glow
// inwards, 8 the mark of an enemy on the map table (radius in pixels, strength its opacity), 9 and 10 the
// plate of a workshop on the map table with gears or with ears of corn (radius across in whole pixels, half of it in
// depth, its fraction the productivity; colour that of the productivity, strength the opacity), 11 to 14 the circle
// as 6 with the ornament of a nation instead of the ticks: a meander, a zigzag, waves, rosettes.
#ifndef GRAPHICS_MOD_FAR_VIEW_OVERLAY_GLSL
#define GRAPHICS_MOD_FAR_VIEW_OVERLAY_GLSL

#define FV_MAX 96
uniform int fvCount;
uniform vec4 fvA[FV_MAX];
uniform vec4 fvB[FV_MAX];
// Width of the edge in pixels of the map, colour inside of it, flicker, merge (0 maximum, 1 sum of the field)
uniform vec4 fvP;
uniform float fvTime;

// Pixels of the map per node of the radius of a reach (lines, aura, band) beyond which a spot is skipped, across and
// down (the field of an aura is below 3 % there; FarViewOverlay::getExtent gives the code the same)
const float FV_EXTENT_X = 80.0;
const float FV_EXTENT_Y = 40.0;

// Value of the aura field at its rim, and the ln of it (the field falls as T ^ (r ^ 4) with r the distance in reaches)
const float FV_RIM = 0.4;
const float FV_LN_RIM = 0.9163;

float fvHash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float fvNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(fvHash(i), fvHash(i + vec2(1.0, 0.0)), f.x), mix(fvHash(i + vec2(0.0, 1.0)), fvHash(i + vec2(1.0, 1.0)), f.x), f.y);
}

// Glow of a power: dark red matt, orange, gold, white hot (the brightness only rises; FarViewOverlay::getGlowColour)
vec3 fvGlow(float power)
{
    float p = clamp(power, 0.0, 1.0) * 3.0;
    vec3 c0 = vec3(0.38, 0.07, 0.05);
    vec3 c1 = vec3(0.90, 0.36, 0.07);
    vec3 c2 = vec3(1.00, 0.74, 0.22);
    vec3 c3 = vec3(1.00, 0.96, 0.82);
    if(p < 1.0)
        return mix(c0, c1, p);
    if(p < 2.0)
        return mix(c1, c2, p - 1.0);
    return mix(c2, c3, p - 2.0);
}

// Distance in nodes as a rounded hexagon (the reach of the land), its gradient in nodes per pixel in g
float fvReach(vec2 d, out vec2 g)
{
    vec2 a = abs(d);
    float v = a.y / 28.0;
    float h = (a.x + a.y) / 56.0;
    float s = v * v * v * v + h * h * h * h;
    float r = sqrt(sqrt(s));
    float r3 = max(r * r * r, 1e-4);
    g = vec2(h * h * h * sign(d.x) / 56.0, (v * v * v / 28.0 + h * h * h / 56.0) * sign(d.y)) / r3;
    return r;
}

// Width of the fixed edge of a band in pixels of the screen, and its opacity
const float FV_BAND_EDGE_PX = 2.0;
const float FV_BAND_EDGE_ALPHA = 0.85;
// A band as a rim like the line of a front on a map of war: a strong outer line, a thin inner line, ticks across
// between them every FV_BAND_RIM_TICK_PX, and a glow inwards from the inner line falling to a third over
// FV_BAND_RIM_GLOW_PX at FV_BAND_RIM_GLOW_GAIN times the opacity of the band (pixels of the screen, more when near)
const float FV_BAND_RIM_EDGE_PX = 2.5;
const float FV_BAND_RIM_EDGE_ALPHA = 0.95;
const float FV_BAND_RIM_INNER_PX = 8.0;
const float FV_BAND_RIM_INNER_ALPHA = 0.8;
const float FV_BAND_RIM_TICK_PX = 9.0;
const float FV_BAND_RIM_TICK_ALPHA = 0.7;
const float FV_BAND_RIM_GLOW_PX = 14.0;
const float FV_BAND_RIM_GLOW_GAIN = 1.5;
const float FV_BAND_RIM_LINE = 0.9;

// A plate under a workshop, engraved as the circle of the map table: width of the dark seam outside of it in pixels of
// the screen (FarViewOverlay.cpp keeps it within PLINTH_EDGE_BEYOND_PX at the farthest zoom)
const float FV_PLINTH_SEAM_PX = 3.0;

// Distance in nodes as the game counts it (World::CalcDistance, FarViewOverlay::getNodeDistance), a hexagon flat at the
// top and the bottom; px the pixels of the map per node across its edge there
float fvNodes(vec2 d, out float px)
{
    vec2 a = abs(d);
    float rows = a.y / 28.0;
    float across = a.x / 56.0 + rows * 0.5;
    // (across the slanted sides a node is 56 pixels along the row and 28 down: 56 / sqrt(2) across the edge)
    px = rows >= across ? 28.0 : 39.6;
    return max(rows, across);
}

// The circle of the map table (FarViewMapTable): share of its light (0 none)
uniform float fvRune;

const float FV_TAU = 6.2831853;
// The circle lies on the ground: its height is half its width, as the rows of the nodes are half as high as wide
const float FV_RUNE_FLAT = 2.0;
// Radius of the outer and the inner ring as shares of the radius of the light, the ticks between them (and every
// FV_RUNE_LONG_EVERY a long one, the four quarters as on the cross of a surveyor)
const float FV_RUNE_RING = 0.80;
const float FV_RUNE_INNER = 0.64;
const float FV_RUNE_TICKS = 24.0;
const float FV_RUNE_LONG_EVERY = 6.0;
const float FV_RUNE_LONG_OUT = 0.10;
// The ring of the ticks turns a quarter in a loop (so the long ticks meet again at the end of it), the light on the
// ring once in a loop with a tail of this share of a turn
const float FV_RUNE_TURN = 0.25;
const float FV_RUNE_TAIL = 0.16;
// The wave of light runs from the middle to the ring in this share of a loop, then the ring flashes and fades
const float FV_RUNE_WAVE = 0.55;
const float FV_RUNE_FLASH_FADE = 5.0;
// Brightness of a single private and at the full power, share of the soft light on the ground under it
const float FV_RUNE_LEAST = 0.45;
const float FV_RUNE_GROUND = 0.55;
// Sparks: most per circle (the weakest has FV_RUNE_SPARKS_LEAST), how high they rise in pixels of the map, seconds
// of the life of one
const int FV_RUNE_SPARKS = 5;
const float FV_RUNE_SPARKS_LEAST = 2.0;
const float FV_RUNE_RISE = 46.0;
const float FV_RUNE_SPARK_S = 3.0;
// The engraved lines are this many pixels of the map wide, at least a pixel of the screen
const float FV_RUNE_LINE = 0.9;

// The ornaments of the nations (FarViewMapTable): 1 with them, then the ticks too fade out far away
uniform float fvRuneNation;
// The ornament fades out while the band between the rings gets narrower on the screen than the second of these pixels
// and is gone below the first (FarViewMapTable ORNAMENT_LOD_FROM_PX, ORNAMENT_LOD_FULL_PX)
const float FV_ORNAMENT_LOD_FROM_PX = 6.0;
const float FV_ORNAMENT_LOD_FULL_PX = 12.0;
// An ornament is engraved fainter than the rings: it tells nothing, only the nation; a faint fill in its shapes
const float FV_ORNAMENT_INK = 0.6;
const float FV_ORNAMENT_FILL = 0.12;
// Repeats of an ornament round the circle (a quarter of them, as the circle turns a quarter in a loop): the meander,
// the zigzag and the waves nearly square between the rings, the rosettes wider
const float FV_ORNAMENT_CELLS = 28.0;
const float FV_ORNAMENT_ROSETTES = 16.0;

// A strong circle (FarViewMapTable): world pixels its ornament rises at most and its motes; it rises from the power
// FV_RUNE_STRONG_FROM on and all of the height from FV_RUNE_STRONG_FULL (FarViewMapTable STRONG_FROM, STRONG_FULL)
uniform vec2 fvRuneRise;
const float FV_RUNE_STRONG_FROM = 0.5;
const float FV_RUNE_STRONG_FULL = 0.8;
// The ornament risen floats a little with the pulse, down by this share of its height and up again in a loop; it
// shines with this share of the light of the circle, and the engraving left on the ground keeps this share
const float FV_RUNE_FLOAT = 0.2;
const float FV_RUNE_RISEN_LIGHT = 1.1;
const float FV_RUNE_RISEN_GROUND = 0.5;
// Motes of light rising from the ornament risen (FarViewMapTable MAX_MOTES at most), seconds of the life of one; they
// rise as far as the sparks above the ring, so within the reach of the spot
const int FV_RUNE_MOTES = 16;
const float FV_RUNE_MOTE_S = 4.0;

// The grid of the map table (FarViewMapTable): opacity of its lines (0 none), nodes across a cell, width of a line in
// pixels of the screen, pixels of the screen per pixel of the interface
uniform vec4 fvGrid;
// A cell of the grid round a node is the hexagon whose corners are the middles of the six triangles of the terrain at
// the node, pointed at the top: 56 pixels wide, two thirds of a row high at the corners. In a space with the height
// stretched by FV_GRID_STRETCH the cells are regular.
const float FV_GRID_STRETCH = 1.7320508;
const vec3 FV_GRID_COLOUR = vec3(0.62, 0.72, 0.82);
// The altitudes of the nodes under the grid (FarViewMapTable): a texel per node, red the altitude / 255; the area is
// (x, y of its first node as the world view counts them, columns, rows), without columns the grid lies flat
uniform sampler2D fvGround;
uniform vec4 fvGroundArea;
// A node is TR_W pixels of the map from the next in its row, a row TR_H below the other, every other row half a node
// aside; the altitude lifts a node HEIGHT_FACTOR pixels each, flat land has FV_FLAT_ALTITUDE
const float FV_NODE_PX = 56.0;
const float FV_ROW_PX = 28.0;
const float FV_HEIGHT_PX = 5.0;
const float FV_FLAT_ALTITUDE = 10.0;
// Steps to find the ground a pixel shows, each going this share of the way (less than all of it, so that a steep
// slope does not swing to and fro)
const int FV_GROUND_STEPS = 5;
const float FV_GROUND_STEP = 0.75;

float fvNodeAltitude(vec2 node)
{
    vec2 uv = (node - fvGroundArea.xy + 0.5) / fvGroundArea.zw;
    return texture2D(fvGround, uv).r * 255.0;
}

// The altitude of the ground at the point p of the flat map (the rows without their altitudes), as the triangles of the
// terrain lie between their nodes. In units skewed by the half node between the rows the nodes of a row and of the
// next are a square, split along one diagonal or the other.
float fvGroundAltitude(vec2 p)
{
    float row = floor(p.y / FV_ROW_PX);
    float t = p.y / FV_ROW_PX - row;
    float isOdd = mod(row, 2.0);
    // (the next row lies half a node to the right of an even row, to the left of an odd one)
    float aside = 0.5 - isOdd;
    float u = p.x / FV_NODE_PX - isOdd * 0.5 - t * aside;
    float i = floor(u);
    float f = u - i;
    float h00 = fvNodeAltitude(vec2(i, row));
    float h10 = fvNodeAltitude(vec2(i + 1.0, row));
    float h01 = fvNodeAltitude(vec2(i, row + 1.0));
    float h11 = fvNodeAltitude(vec2(i + 1.0, row + 1.0));
    if(aside > 0.0)
    {
        if(f + t <= 1.0)
            return h00 + f * (h10 - h00) + t * (h01 - h00);
        return h11 + (1.0 - f) * (h01 - h11) + (1.0 - t) * (h10 - h11);
    }
    if(f >= t)
        return h00 + f * (h10 - h00) + t * (h11 - h10);
    return h00 + t * (h01 - h00) + f * (h11 - h01);
}

// The point of the flat map whose ground the pixel w of the map shows: the ground is drawn higher by its altitude, so
// the point lies that far below w
vec2 fvGroundPoint(vec2 w)
{
    vec2 p = vec2(w.x, w.y + FV_FLAT_ALTITUDE * FV_HEIGHT_PX);
    if(fvGroundArea.z <= 0.0)
        return p;
    for(int i = 0; i < FV_GROUND_STEPS; i++)
        p.y += FV_GROUND_STEP * (w.y + fvGroundAltitude(p) * FV_HEIGHT_PX - p.y);
    return p;
}

// Opacity of the line of the grid at the point flat of the flat map (fvGroundPoint), screenPx the pixels of the map
// per pixel of the screen
float fvGridLine(vec2 flat, float screenPx)
{
    float nodes = max(fvGrid.y, 1.0);
    vec2 p = vec2(flat.x, flat.y * FV_GRID_STRETCH) / nodes;
    // Centres every 56 pixels along a row and every other row, the rows between them half a cell aside
    vec2 cell = vec2(56.0, 56.0 * FV_GRID_STRETCH);
    vec2 a = mod(p, cell) - cell * 0.5;
    vec2 b = mod(p - cell * 0.5, cell) - cell * 0.5;
    vec2 g = dot(a, a) < dot(b, b) ? a : b;
    vec2 q = abs(g);
    // Distance to the edge across its normal; the normal in pixels of the map is longer as the height is stretched
    vec2 slanted = vec2(0.5, 0.8660254);
    float side = dot(q, slanted);
    float edge = 28.0 - max(q.x, side);
    float perMap = q.x >= side ? 1.0 : length(vec2(slanted.x, slanted.y * FV_GRID_STRETCH));
    float px = edge * nodes / perMap / screenPx;
    // A line fvGrid.z pixels wide on its edge as much of a pixel at px as it covers (a box filter: a thin line stays a
    // faint pixel wide instead of breaking up while the map scrolls)
    float width = max(fvGrid.z, 0.01);
    float covered = clamp((1.0 + width) * 0.5 - px, 0.0, min(width, 1.0));
    // (a cell as wide in pixels of the interface as a node at zoom 1 or wider has the full opacity, smaller ones at a
    // far zoom fade by their width, so that the lines of the many cells do not cover the map)
    float cellZoom = nodes / (screenPx * max(fvGrid.w, 0.01));
    return fvGrid.x * covered * min(cellZoom, 1.0);
}

// Distance in pixels of the screen of p to the segment from a to b, scale the pixels per unit along each axis
float fvSegmentPx(vec2 p, vec2 a, vec2 b, vec2 scale)
{
    vec2 pa = (p - a) * scale;
    vec2 ba = (b - a) * scale;
    float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
    return length(pa - ba * h);
}

// Distance in pixels of the screen of the offset q from a centre to a circle of radius rr round it (scale as above)
float fvRingPx(vec2 q, float rr, vec2 scale)
{
    float len = max(length(q), 1e-4);
    return abs(len - rr) / max(length((q / len) / scale), 1e-4);
}

// An engraved line at this distance in pixels of the screen
float fvEngraved(float px)
{
    return 1.0 - smoothstep(0.5, 1.4, px);
}

// The ornament of a nation (1 meander, 2 zigzag, 3 waves, 4 rosettes) in the band between the rings of a circle: its
// lines (x) and the fill of its shapes (y). q is the place in the band: along it in its cells (the fraction the place
// in a cell), across from the inner ring (0) to the outer (1); scale the pixels of the screen per cell and per band,
// aspect the width of a cell on the ground in bands.
vec2 fvOrnament(int ornament, vec2 q, vec2 scale, float aspect)
{
    float x = fract(q.x);
    float y = q.y;
    vec2 p = vec2(x, y);
    if(ornament == 1)
    {
        // A meander: up from the inner ring, along the top and turning in twice as a key
        float d = fvSegmentPx(p, vec2(0.0, 0.0), vec2(0.0, 0.85), scale);
        d = min(d, fvSegmentPx(p, vec2(1.0, 0.0), vec2(1.0, 0.85), scale));
        d = min(d, fvSegmentPx(p, vec2(0.0, 0.85), vec2(0.75, 0.85), scale));
        d = min(d, fvSegmentPx(p, vec2(0.75, 0.85), vec2(0.75, 0.28), scale));
        d = min(d, fvSegmentPx(p, vec2(0.75, 0.28), vec2(0.25, 0.28), scale));
        d = min(d, fvSegmentPx(p, vec2(0.25, 0.28), vec2(0.25, 0.57), scale));
        d = min(d, fvSegmentPx(p, vec2(0.25, 0.57), vec2(0.5, 0.57), scale));
        return vec2(fvEngraved(d), 0.0);
    }
    if(ornament == 2)
    {
        // A zigzag over triangles standing on the inner ring, a dot in each triangle between them
        float d = fvSegmentPx(p, vec2(0.0, 0.12), vec2(0.5, 0.88), scale);
        d = min(d, fvSegmentPx(p, vec2(0.5, 0.88), vec2(1.0, 0.12), scale));
        float top = 0.12 + 0.76 * (1.0 - abs(2.0 * x - 1.0));
        float fill = step(0.0, y) * (1.0 - smoothstep(-0.5, 0.5, (y - top) * scale.y));
        float spot = min(length((p - vec2(0.0, 0.7)) * scale), length((p - vec2(1.0, 0.7)) * scale));
        return vec2(max(fvEngraved(d), 1.0 - smoothstep(0.8, 1.8, spot)), fill);
    }
    // (the shapes round a middle in units of the band on the ground, a cell aspect of them wide)
    vec2 g = vec2(x * aspect, y);
    vec2 unit = vec2(scale.x / aspect, scale.y);
    if(ornament == 3)
    {
        // Waves of the sea as scales: rows of rings half a band apart and half a band wide, the lower rows in front
        vec2 c = vec2(0.5 * aspect, 0.0);
        if(length(g - c) >= 0.5)
        {
            c = vec2(x < 0.5 ? 0.0 : aspect, 0.5);
            if(length(g - c) >= 0.5)
                c = vec2(0.5 * aspect, 1.0);
        }
        float d = min(fvRingPx(g - c, 0.5, unit), min(fvRingPx(g - c, 0.34, unit), fvRingPx(g - c, 0.18, unit)));
        return vec2(fvEngraved(d) * step(0.0, y) * step(y, 1.0), 0.0);
    }
    // Rosettes of eight petals with a dot in the middle, a double bar between them
    vec2 o = g - vec2(0.5 * aspect, 0.5);
    float len = max(length(o), 1e-4);
    float petal = 0.36 * (0.62 + 0.38 * abs(cos(4.0 * atan(o.y, o.x))));
    float perUnit = 1.0 / max(length((o / len) / unit), 1e-4);
    float d = abs(len - petal) * perUnit;
    float middle = 1.0 - smoothstep(-0.5, 0.5, (len - 0.08) * perUnit);
    float bars = min(fvSegmentPx(p, vec2(0.04, 0.2), vec2(0.04, 0.8), scale),
                     fvSegmentPx(p, vec2(0.96, 0.2), vec2(0.96, 0.8), scale));
    float inside = 1.0 - smoothstep(-0.5, 0.5, (len - petal) * perUnit);
    return vec2(max(max(fvEngraved(d), middle), fvEngraved(bars)), inside);
}

// Share of the ornament of a circle of the radius, screenPx the pixels of the map per pixel of the screen
float fvOrnamentShare(float radius, float screenPx)
{
    return smoothstep(FV_ORNAMENT_LOD_FROM_PX, FV_ORNAMENT_LOD_FULL_PX,
                      radius * (FV_RUNE_RING - FV_RUNE_INNER) / screenPx);
}

// The ornament of a circle between its rings at the offset d from its middle (radius in pixels, phase of the pulse):
// the turning ticks with their studs (0) or that of a nation; its lines (x) and the fill of its shapes (y), faded out
// far away with the ornaments of the nations
vec2 fvCircleOrnament(vec2 d, float radius, float phase, int ornament, float screenPx)
{
    vec2 e = vec2(d.x, d.y * FV_RUNE_FLAT);
    float r = length(e);
    float slope = r > 1e-3 ? length(vec2(e.x, e.y * FV_RUNE_FLAT)) / r : 1.0;
    float line = max(1.0, FV_RUNE_LINE / screenPx);
    float perPx = 1.0 / (slope * screenPx * line);
    float ringR = radius * FV_RUNE_RING;
    float innerR = radius * FV_RUNE_INNER;
    float turn = atan(e.y, e.x) / FV_TAU;
    float share = fvRuneNation > 0.5 ? fvOrnamentShare(radius, screenPx) : 1.0;
    if(ornament == 0)
    {
        float tickTurn = (turn - phase * FV_RUNE_TURN) * FV_RUNE_TICKS;
        float tick = floor(tickTurn + 0.5);
        float tickPx = abs(tickTurn - tick) / FV_RUNE_TICKS * FV_TAU * r / (screenPx * line);
        bool isLong = mod(tick, FV_RUNE_LONG_EVERY) < 0.5;
        float from = isLong ? innerR : mix(innerR, ringR, 0.4);
        float to = isLong ? ringR + radius * FV_RUNE_LONG_OUT : ringR;
        float tickA = (1.0 - smoothstep(0.6, 1.5, tickPx)) * step(from, r) * step(r, to);
        // (a stud at the end of each long tick, as the stones of a surveyor mark the quarters)
        float studPx = length(vec2(tickPx, (r - to) * perPx));
        float studA = isLong ? 1.0 - smoothstep(1.2, 2.4, studPx) : 0.0;
        return vec2(max(studA * share, tickA * 0.9 * share), 0.0);
    }
    // (pixels of the screen per unit of the arc at this place: the circle is flat, along it a unit is longer at the
    // sides)
    float alongSlope = r > 1e-3 ? length(vec2(e.y, e.x * FV_RUNE_FLAT)) / r : 1.0;
    float cells = ornament == 4 ? FV_ORNAMENT_ROSETTES : FV_ORNAMENT_CELLS;
    float band = ringR - innerR;
    vec2 q = vec2((turn - phase * FV_RUNE_TURN) * cells, (r - innerR) / band);
    vec2 scale = vec2(FV_TAU * r / (cells * alongSlope * screenPx * line), band * perPx);
    vec2 o = fvOrnament(ornament, q, scale, FV_TAU * r / (cells * band)) * share * step(innerR, r) * step(r, ringR);
    return vec2(o.x * FV_ORNAMENT_INK, o.y);
}

// Layer over: premultiplied top over the layers below
vec4 fvOver(vec4 below, vec3 colour, float alpha)
{
    return vec4(colour * alpha + below.rgb * (1.0 - alpha), alpha + below.a * (1.0 - alpha));
}

// The circle of the map table at the offset d from its middle, a the spot (radius in whole pixels with the phase of
// the pulse as the fraction in z, power in w), seed its own place of the sparks, ornament that of its nation (0 the
// ticks), screenPx the pixels of the map per pixel of the screen
void fvRuneCircle(vec2 d, vec4 a, vec3 colour, float seed, int ornament, float screenPx, inout vec4 ink,
                  inout vec3 add, inout vec3 mark)
{
    float radius = floor(a.z);
    float phase = fract(a.z);
    float power = clamp(a.w, 0.0, 1.0);
    float bright = fvRune * mix(FV_RUNE_LEAST, 1.0, power);
    vec2 e = vec2(d.x, d.y * FV_RUNE_FLAT);
    float r = length(e);
    // (pixels of the screen per unit of r: the circle is flat, across it a unit is shorter)
    float slope = r > 1e-3 ? length(vec2(e.x, e.y * FV_RUNE_FLAT)) / r : 1.0;
    // (pixels of the screen per unit of r divided by the width of a line: the lines grow with the zoom)
    float line = max(1.0, FV_RUNE_LINE / screenPx);
    float perPx = 1.0 / (slope * screenPx * line);
    float ringR = radius * FV_RUNE_RING;
    float innerR = radius * FV_RUNE_INNER;
    float turn = atan(e.y, e.x) / FV_TAU;

    // Soft light on the ground, breathing with the wave
    float rr = r * r / (radius * radius);
    float wave = phase < FV_RUNE_WAVE ? phase / FV_RUNE_WAVE : 1.0;
    float flash = phase < FV_RUNE_WAVE ? 0.0 : exp(-(phase - FV_RUNE_WAVE) * FV_RUNE_FLASH_FADE);
    if(rr < 1.0)
    {
        float f = (1.0 - rr) * (1.0 - rr);
        add = max(add, colour * bright * FV_RUNE_GROUND * f * (0.7 + 0.3 * (flash + (1.0 - wave))));
    }
    // The wave of light from the middle to the ring
    if(phase < FV_RUNE_WAVE)
    {
        float front = (r - ringR * wave) / (radius * 0.07);
        add = max(add, colour * bright * exp(-front * front) * (1.0 - wave * 0.6));
    }
    // Engraved rings and the ornament between them
    float ringA = 1.0 - smoothstep(0.6, 1.6, abs(r - ringR) * perPx);
    float innerA = 1.0 - smoothstep(0.3, 1.1, abs(r - innerR) * perPx);
    float linesA = min(fvRune, 1.0) * mix(0.55, 0.95, power) * (1.0 + 0.5 * flash);
    vec2 ornamentA = fvCircleOrnament(d, radius, phase, ornament, screenPx);
    // A strong circle: its ornament rises into the air and shines over everything, a fainter engraving stays below
    float risen = fvRuneRise.x > 0.0 || fvRuneRise.y > 0.0 ? smoothstep(FV_RUNE_STRONG_FROM, FV_RUNE_STRONG_FULL, power)
                                                          : 0.0;
    float lift = fvRuneRise.x * risen * (1.0 - FV_RUNE_FLOAT * (0.5 - 0.5 * cos(FV_TAU * phase)));
    if(risen > 0.0 && fvRuneRise.x > 0.0)
    {
        vec2 up = fvCircleOrnament(d + vec2(0.0, lift), radius, phase, ornament, screenPx);
        mark = max(mark, colour * bright * FV_RUNE_RISEN_LIGHT * risen * max(up.x, up.y * FV_ORNAMENT_FILL));
        ornamentA *= mix(1.0, FV_RUNE_RISEN_GROUND, risen);
    }
    if(ornamentA.y > 0.0)
        ink = fvOver(ink, colour, clamp(ornamentA.y * FV_ORNAMENT_FILL * linesA, 0.0, 1.0));
    float lines = max(max(ringA, innerA * 0.75), ornamentA.x);
    ink = fvOver(ink, colour, clamp(lines * linesA, 0.0, 1.0));
    // The ring glows a little, the light running round it with its tail behind it more
    float behind = fract(phase - turn);
    float ringPx = abs(r - ringR) * perPx;
    float halo = 1.0 - smoothstep(0.0, 6.0, ringPx);
    float near = 1.0 - smoothstep(0.0, 3.0, ringPx);
    add = max(add, colour * bright
                     * (halo * (0.25 + 0.5 * flash) + exp(-behind / FV_RUNE_TAIL) * near * 1.2 + ringA * flash * 0.8));
    // Sparks rising from the ring, a new place in every loop of their own
    float sparks = mix(FV_RUNE_SPARKS_LEAST, float(FV_RUNE_SPARKS), power);
    for(int k = 0; k < FV_RUNE_SPARKS; k++)
    {
        float own = fvHash(vec2(seed * 97.0, float(k) * 13.0));
        float life = fvTime / FV_RUNE_SPARK_S + own;
        float t = fract(life);
        float at = fvHash(vec2(floor(life), own * 31.0 + seed)) * FV_TAU;
        vec2 start = vec2(cos(at), sin(at) / FV_RUNE_FLAT) * ringR;
        vec2 spark = start + vec2(sin(t * 5.0 + own * 6.0) * 3.0, -t * FV_RUNE_RISE);
        float px = length(d - spark) / (screenPx * line);
        float sparkA = (1.0 - smoothstep(0.5, 1.6, px)) * sin(3.14159265 * t) * clamp(sparks - float(k), 0.0, 1.0);
        mark = max(mark, colour * bright * sparkA);
    }
    // Motes of light rising from the ornament risen of a strong circle, slower and finer than the sparks
    float motes = fvRuneRise.y * risen;
    for(int k = 0; k < FV_RUNE_MOTES; k++)
    {
        if(float(k) >= motes)
            break;
        float own = fvHash(vec2(seed * 53.0 + 7.0, float(k) * 17.0));
        float life = fvTime / FV_RUNE_MOTE_S + own;
        float t = fract(life);
        float at = fvHash(vec2(floor(life) + 0.5, own * 23.0 + seed)) * FV_TAU;
        float across = mix(FV_RUNE_INNER, FV_RUNE_RING, fvHash(vec2(own * 41.0, floor(life))));
        vec2 start = vec2(cos(at), sin(at) / FV_RUNE_FLAT) * radius * across - vec2(0.0, lift);
        vec2 mote = start + vec2(sin(t * 3.0 + own * 9.0) * 2.0, -t * (FV_RUNE_RISE - fvRuneRise.x));
        float px = length(d - mote) / (screenPx * line);
        float moteA = (1.0 - smoothstep(0.3, 1.2, px)) * sin(3.14159265 * t) * clamp(motes - float(k), 0.0, 1.0);
        mark = max(mark, mix(colour, vec3(1.0), 0.35) * bright * moteA);
    }
}

// The mark of an enemy on the map table at the offset d from its middle, a the spot (radius in pixels, opacity in w):
// a ring engraved on the ground in the colour of its owner with a tick pointing in at each quarter and a faint wash
// inside. It never moves and is the same for every building.
const float FV_ENEMY_TICK = 0.3;
const float FV_ENEMY_WASH = 0.16;
void fvEnemyMark(vec2 d, vec4 a, vec3 colour, float screenPx, inout vec4 ink)
{
    vec2 e = vec2(d.x, d.y * FV_RUNE_FLAT);
    float r = length(e);
    float radius = a.z;
    float line = max(1.0, FV_RUNE_LINE / screenPx);
    float slope = r > 1e-3 ? length(vec2(e.x, e.y * FV_RUNE_FLAT)) / r : 1.0;
    float perPx = 1.0 / (slope * screenPx * line);
    float ringA = 1.0 - smoothstep(0.7, 1.7, abs(r - radius) * perPx);
    // (a tick along the axis it lies on: across it the distance to the axis)
    float across = abs(e.x) > abs(e.y) ? abs(d.y) : abs(d.x);
    float tickA = (1.0 - smoothstep(0.5, 1.4, across / (screenPx * line))) * step(radius * (1.0 - FV_ENEMY_TICK), r)
                  * step(r, radius);
    float wash = 1.0 - smoothstep(radius - screenPx * line, radius, r);
    ink = fvOver(ink, colour, wash * FV_ENEMY_WASH * a.w);
    ink = fvOver(ink, colour, max(ringA, tickA) * a.w);
}

// The plate of a workshop on the map table, engraved in the bronze of the circle of the military buildings: a gauge
// round its rim, filled with the colour of the productivity along the front from the left to the right as far as the
// workshop works, a ring of gears or of ears of corn inside of it, and a wash of the colour over the plate the stronger
// the worse the workshop works, so that one standing still stands out.
const vec3 FV_PLATE_BRONZE = vec3(0.949, 0.831, 0.604);
// Shares of the radius: the gauge between the rim and its inner line, the ring of the ornament
const float FV_PLATE_GAUGE_IN = 0.84;
const float FV_PLATE_ORNAMENT_OUT = 0.74;
const float FV_PLATE_ORNAMENT_IN = 0.54;
// The gauge has a tick every tenth of the productivity; the groove of the gauge where it is not filled is this dark
const float FV_PLATE_GAUGE_TICKS = 10.0;
const float FV_PLATE_GROOVE = 0.35;
// Opacity of the wash of a workshop standing still, fading out up to the productivity FV_PLATE_WASH_UNTIL; below
// FV_PLATE_ALARM_BELOW the rim takes the colour of the productivity; the face of the plate a dark slate, sunk into
// the table, and the light of the filled gauge
const float FV_PLATE_WASH_IDLE = 0.55;
const float FV_PLATE_WASH_UNTIL = 0.66;
const float FV_PLATE_ALARM_BELOW = 0.34;
const vec3 FV_PLATE_FACE_COLOUR = vec3(0.02, 0.025, 0.035);
const float FV_PLATE_FACE = 0.3;
const float FV_PLATE_GAUGE_GLOW = 0.35;
// Teeth of the gears round the plate and the share of a tooth of its step; ears of corn round the plate
const float FV_PLATE_TEETH = 12.0;
const float FV_PLATE_TOOTH = 0.46;
const float FV_PLATE_EARS = 16.0;
// A grain of an ear: its middle as a share of the band of the ornament out from the stalk, its length and width as
// shares of an ear, and how far it slants forward (cosine and sine)
const float FV_PLATE_GRAIN_OUT = 0.24;
const float FV_PLATE_GRAIN_LONG = 0.36;
const float FV_PLATE_GRAIN_WIDE = 0.14;
const float FV_PLATE_GRAIN_COS = 0.766;
const float FV_PLATE_GRAIN_SIN = 0.643;

// The plate at the offset d from its middle, a the spot (radius in whole pixels with the productivity as the fraction
// in z, opacity in w), hasEars the ornament, screenPx the pixels of the map per pixel of the screen
void fvPlate(vec2 d, vec4 a, vec3 colour, bool hasEars, float screenPx, inout vec4 ink, inout vec3 add)
{
    float radius = floor(a.z);
    float share = fract(a.z);
    float opacity = clamp(a.w, 0.0, 1.0);
    vec2 e = vec2(d.x, d.y * FV_RUNE_FLAT);
    float r = length(e);
    float slope = r > 1e-3 ? length(vec2(e.x, e.y * FV_RUNE_FLAT)) / r : 1.0;
    float line = max(1.0, FV_RUNE_LINE / screenPx);
    float perPx = 1.0 / (slope * screenPx * line);
    // (along the circle: pixels of the screen per share of a turn at this radius)
    float alongPx = FV_TAU * r / (screenPx * line);
    float turn = atan(e.y, e.x) / FV_TAU;
    float edgePx = (r - radius) * perPx;
    float inside = 1.0 - smoothstep(-0.5, 0.5, edgePx);
    // A dark seam outside of the rim lifts the plate off the ground
    float seamA = 0.5 * (1.0 - smoothstep(0.5, FV_PLINTH_SEAM_PX * slope * line, edgePx)) * (1.0 - inside);
    ink = fvOver(ink, vec3(0.05, 0.04, 0.03), seamA * opacity);
    ink = fvOver(ink, FV_PLATE_FACE_COLOUR, FV_PLATE_FACE * opacity * inside);
    float wash = FV_PLATE_WASH_IDLE * (1.0 - smoothstep(0.0, FV_PLATE_WASH_UNTIL, share));
    ink = fvOver(ink, colour, wash * opacity * inside);

    // The gauge: from the left along the front (towards the viewer, below the middle) to the right
    float gaugeIn = radius * FV_PLATE_GAUGE_IN;
    float inGauge = inside * smoothstep(-0.5, 0.5, (r - gaugeIn) * perPx);
    float along = atan(e.y, -e.x) / 3.14159265;
    float filled = step(0.0, along) * (1.0 - smoothstep(-0.5, 0.5, (along - share) * alongPx * 0.5));
    ink = fvOver(ink, vec3(0.02, 0.02, 0.03), FV_PLATE_GROOVE * opacity * inGauge * (1.0 - filled));
    ink = fvOver(ink, mix(colour, vec3(1.0), 0.15), 0.9 * opacity * inGauge * filled);
    add = max(add, colour * FV_PLATE_GAUGE_GLOW * opacity * inGauge * filled);
    float tickTurn = along * FV_PLATE_GAUGE_TICKS;
    float tickPx = abs(tickTurn - floor(tickTurn + 0.5)) / FV_PLATE_GAUGE_TICKS * alongPx * 0.5;
    float tickA = (1.0 - smoothstep(0.4, 1.2, tickPx)) * inGauge * step(0.0, along) * step(along, 1.0);

    // The engraved lines: the rim, the inner line of the gauge, the ornament
    float rimA = 1.0 - smoothstep(0.6, 1.6, abs(edgePx + 0.8));
    float gaugeA = 1.0 - smoothstep(0.3, 1.1, abs(r - gaugeIn) * perPx);
    float outR = radius * FV_PLATE_ORNAMENT_OUT;
    float inR = radius * FV_PLATE_ORNAMENT_IN;
    float ornamentA = 0.0;
    if(hasEars)
    {
        // Ears of corn round a stalk in the middle of the ring: in each a pair of grains, one to each side, slanting
        // forward from the stalk as the grains of an ear
        float stalkR = 0.5 * (outR + inR);
        float bandPx = (outR - inR) * perPx;
        float v = abs(r - stalkR) * perPx;
        float s = turn * FV_PLATE_EARS;
        float earPx = alongPx / FV_PLATE_EARS;
        vec2 p = vec2((s - floor(s) - 0.5) * earPx, v - FV_PLATE_GRAIN_OUT * bandPx);
        p = mat2(FV_PLATE_GRAIN_COS, FV_PLATE_GRAIN_SIN, -FV_PLATE_GRAIN_SIN, FV_PLATE_GRAIN_COS) * p;
        float grain = length(p / (vec2(FV_PLATE_GRAIN_LONG, FV_PLATE_GRAIN_WIDE) * earPx));
        float grainA = 1.0 - smoothstep(0.85, 1.15, grain);
        float stalkA = (1.0 - smoothstep(0.3, 1.1, v)) * 0.8;
        ornamentA = max(stalkA, grainA);
    } else
    {
        // Gears: the outline of a ring of teeth, the tops at the outer radius, the gaps at the inner one
        float s = fract(turn * FV_PLATE_TEETH) - 0.5;
        float isTooth = step(abs(s), 0.5 * FV_PLATE_TOOTH);
        float arcA = 1.0 - smoothstep(0.5, 1.4, abs(r - mix(inR, outR, isTooth)) * perPx);
        float flankPx = abs(abs(s) - 0.5 * FV_PLATE_TOOTH) * alongPx / FV_PLATE_TEETH;
        float flankA = (1.0 - smoothstep(0.5, 1.4, flankPx)) * step(inR, r) * step(r, outR);
        float hubA = 1.0 - smoothstep(0.3, 1.1, abs(r - inR * 0.82) * perPx);
        ink = fvOver(ink, FV_PLATE_BRONZE, 0.12 * opacity * isTooth * step(inR, r) * step(r, outR));
        ornamentA = max(max(arcA, flankA), hubA * 0.7);
    }
    float lines = max(max(rimA, gaugeA * 0.8), max(tickA * 0.6, ornamentA * 0.8));
    ink = fvOver(ink, FV_PLATE_BRONZE, clamp(lines * opacity * 0.9, 0.0, 1.0));
    // A workshop working badly: the rim in the colour of its productivity, wider and glowing
    float alarm = 1.0 - smoothstep(FV_PLATE_ALARM_BELOW - 0.05, FV_PLATE_ALARM_BELOW, share);
    float alarmA = alarm * (1.0 - smoothstep(1.5, 2.5, abs(edgePx + 1.5))) * inside;
    ink = fvOver(ink, colour, alarmA * opacity);
    add = max(add, colour * FV_PLATE_GAUGE_GLOW * alarmA * opacity);
}

// The overlay at the pixel w of the map with the share of water there: ink (premultiplied colour, opacity) laid over the
// ground, add the light added onto it, mark the light of the marks added onto everything
void fvOverlay(vec2 w, float water, out vec4 ink, out vec3 add, out vec3 mark)
{
    ink = vec4(0.0);
    add = vec3(0.0);
    mark = vec3(0.0);
    if(fvGrid.x > 0.0)
        ink = fvOver(ink, FV_GRID_COLOUR, fvGridLine(fvGroundPoint(w), abs(planScale.x)));
    float edge = fvP.x;
    // Aura: sum and maximum of the fields, the power of the strongest and the mean by field
    float fSum = 0.0, fMax = 0.0, pWeighted = 0.0, pMax = 0.0;
    // Lines: the nearest building by its reach
    float nearR = 1e9, nearPower = 0.0, nearReach = 1.0;
    vec2 nearGrad = vec2(0.0);
    // Bands: the signed distance of the union of all to their edge in pixels of the map (positive inside), the colour and
    // opacity of the one reaching farthest
    float bandSd = -1e9, bandFill = 0.0, bandOnWater = 0.0, bandRim = 0.0;
    vec3 bandColour = vec3(0.0);
    // Plates: the one whose rim is nearest by the share of its radius, its spot and kind
    float plateNear = 1e9;
    vec4 plateA = vec4(0.0), plateB = vec4(0.0);
    vec3 plateColour = vec3(0.0);
    for(int i = 0; i < FV_MAX; i++)
    {
        if(i >= fvCount)
            break;
        vec4 a = fvA[i];
        vec4 b = fvB[i];
        vec2 d = w - a.xy;
        int kind = int(b.w + 0.5);
        if(kind == 6 || (kind >= 11 && kind <= 14))
        {
            if(abs(d.x) > a.z * 1.1 || d.y > a.z * 0.6 || d.y < -(a.z * 0.6 + FV_RUNE_RISE + 4.0))
                continue;
            fvRuneCircle(d, a, b.rgb, fvHash(a.xy), kind == 6 ? 0 : kind - 10, abs(planScale.x), ink, add, mark);
            continue;
        }
        if(kind == 8)
        {
            if(abs(d.x) > a.z + 4.0 * abs(planScale.x) || abs(d.y) > a.z * 0.5 + 4.0 * abs(planScale.x))
                continue;
            fvEnemyMark(d, a, b.rgb, abs(planScale.x), ink);
            continue;
        }
        if(kind == 0 || kind == 3)
        {
            float rr = dot(d, d) / (a.z * a.z);
            if(rr < 1.0)
            {
                float f = (1.0 - rr) * (1.0 - rr);
                if(kind == 0)
                    add = max(add, b.rgb * a.w * f);
                else
                    mark = max(mark, b.rgb * a.w * f);
            }
            continue;
        }
        if(kind == 9 || kind == 10)
        {
            float near = length(vec2(d.x, d.y * FV_RUNE_FLAT)) / max(floor(a.z), 1.0);
            if(near < plateNear)
            {
                plateNear = near;
                plateA = a;
                plateB = vec4(d, b.w, 0.0);
                plateColour = b.rgb;
            }
            continue;
        }
        if(abs(d.x) > FV_EXTENT_X * a.z || abs(d.y) > FV_EXTENT_Y * a.z)
            continue;
        if(kind == 4 || kind == 5 || kind == 7)
        {
            float px;
            float sd = (a.z - fvNodes(d, px)) * px;
            if(sd > bandSd)
            {
                bandSd = sd;
                bandFill = a.w;
                bandColour = b.rgb;
                bandOnWater = kind == 5 ? 1.0 : 0.0;
                bandRim = kind == 7 ? 1.0 : 0.0;
            }
            continue;
        }
        vec2 g;
        float r = fvReach(d, g) / a.z;
        if(kind == 2)
        {
            float f = exp(-FV_LN_RIM * r * r * r * r);
            fSum += f;
            fMax = max(fMax, f);
            pWeighted += f * a.w;
            if(r < 1.15)
                pMax = max(pMax, a.w);
        } else if(r < nearR)
        {
            nearR = r;
            nearPower = a.w;
            nearReach = a.z;
            nearGrad = g;
        }
    }
    float screenPx = abs(planScale.x);
    if(bandSd > -2.0 * screenPx)
    {
        float inside = smoothstep(-screenPx, screenPx, bandSd);
        if(bandRim > 0.5)
        {
            // (in pixels of the screen times the width of a line, which grows when near)
            float unit = screenPx * max(1.0, FV_BAND_RIM_LINE / screenPx);
            float s = bandSd / unit;
            float outerA = inside * (1.0 - smoothstep(FV_BAND_RIM_EDGE_PX, FV_BAND_RIM_EDGE_PX + 1.0, s));
            float innerA = 1.0 - smoothstep(0.5, 1.2, abs(s - FV_BAND_RIM_INNER_PX));
            float along = fract(w.x / (unit * FV_BAND_RIM_TICK_PX));
            float tickA = (1.0 - smoothstep(0.12, 0.22, abs(along - 0.5)))
                          * step(FV_BAND_RIM_EDGE_PX, s) * step(s, FV_BAND_RIM_INNER_PX);
            float glowA = step(FV_BAND_RIM_INNER_PX, s) * exp(-1.0986 * (s - FV_BAND_RIM_INNER_PX) / FV_BAND_RIM_GLOW_PX);
            ink = fvOver(ink, bandColour, min(bandFill * FV_BAND_RIM_GLOW_GAIN, 1.0) * glowA);
            ink = fvOver(ink, bandColour, max(FV_BAND_RIM_TICK_ALPHA * tickA, FV_BAND_RIM_INNER_ALPHA * innerA));
            ink = fvOver(ink, bandColour, FV_BAND_RIM_EDGE_ALPHA * outerA);
        } else
        {
            float rimA = inside
                         * (1.0 - smoothstep(FV_BAND_EDGE_PX * screenPx, (FV_BAND_EDGE_PX + 1.0) * screenPx, bandSd));
            ink = fvOver(ink, bandColour, bandFill * inside * mix(1.0, water, bandOnWater));
            ink = fvOver(ink, bandColour, FV_BAND_EDGE_ALPHA * rimA);
        }
    }
    if(plateNear < 1.5)
        fvPlate(plateB.xy, plateA, plateColour, plateB.z > 9.5, screenPx, ink, add);
    // (the derivatives are taken for every pixel, outside of the branches)
    float merge = fvP.w;
    float field = mix(fMax, fSum, merge);
    float slope = length(vec2(dFdx(field), dFdy(field)));
    if(fSum > 0.01)
    {
        // Distance to the rim in pixels of the map, positive inside; the rim breathes a little like embers
        float sd = (field - FV_RIM) / max(slope, 1e-6) * abs(planScale.x);
        sd = clamp(sd, -4.0 * edge, 4.0 * edge);
        float power = mix(pMax, pWeighted / max(fSum, 1e-4), merge);
        if(pMax <= 0.0)
            power = pWeighted / max(fSum, 1e-4);
        float lively = 0.5 + power;
        float n = fvNoise(w / 90.0 + vec2(fvTime * 0.12 * lively, -fvTime * 0.07 * lively));
        float n2 = fvNoise(w / 37.0 + vec2(-fvTime * 0.31 * lively, fvTime * 0.19));
        float flicker = fvP.z * (0.6 + 0.6 * power);
        sd += edge * 0.35 * flicker * (2.0 * n - 1.0);
        vec3 glow = fvGlow(power);
        float inside = smoothstep(0.0, edge * 0.2, sd);
        float fillA = fvP.y * smoothstep(0.0, edge * 0.6, sd);
        float rimA = inside * (1.0 - smoothstep(edge * 0.2, edge, sd)) * 0.9 * (1.0 - flicker * 0.3 * n2);
        float saumA = 0.7 * smoothstep(-edge * 0.9, -edge * 0.05, sd) * (1.0 - smoothstep(0.0, edge * 0.3, sd));
        vec3 rimColour = mix(glow, vec3(1.0, 0.95, 0.8), 0.2 + 0.2 * power) * (1.0 + 0.3 * power);
        ink = fvOver(ink, glow, fillA);
        ink = fvOver(ink, vec3(0.07, 0.03, 0.02), saumA);
        ink = fvOver(ink, rimColour, rimA);
    }
    if(nearR < 1.3)
    {
        // Lines like contour lines: one per step of the strength, the outermost at the reach of the land
        float count = 1.0 + floor(clamp(nearPower, 0.0, 1.0) * 5.0 + 0.01);
        float t = nearR * count;
        float line = clamp(floor(t + 0.5), 1.0, count);
        float qPx = abs(t - line) / max(count * length(nearGrad) / nearReach, 1e-6);
        float coreA = 1.0 - smoothstep(edge * 0.12, edge * 0.3, qPx);
        float saumA = 0.7 * (1.0 - smoothstep(edge * 0.3, edge * 0.8, qPx));
        vec3 core = mix(fvGlow(nearPower), vec3(1.0, 0.95, 0.8), 0.35);
        ink = fvOver(ink, vec3(0.07, 0.03, 0.02), saumA);
        ink = fvOver(ink, core, coreA);
    }
}

#endif
