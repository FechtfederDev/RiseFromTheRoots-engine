// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: a few single ice floes of the ice of the ground (water_floes;
// waterSurface::PART_FLOES). The share of floes of the corners (vSwamp: the shore distance is built with the floes as
// its share, ShoreDistance::isFloeShare) fades over several nodes; where it is, some cells of a lattice fixed to the
// world get one floe each, more of them the higher the share (about as many as on the original texture of the ice
// floes, a quarter of the water), the open water stays between them. A floe keeps its place and only sways a little
// to and fro and tilts with it; its top is the texture of the ice of the ground (the HD ground of the ice terrain,
// waterSurface::FloeIce) without a rim of its own, as the ice next to it, its side shows below it. Far out (floes of
// a few pixels) only their mean color stays. Drift ice (water_floes_pack): instead loose floes of many sizes with
// open water between them, larger ones deep in large fields (floeDrift), and the water of the field is calm: no wave
// trains, swell, flow or surge under the floes, only low small waves between them.
#if WATER_FLOES
#if WATER_AT == WATER_AT_DECL
// uFloeLook = (phase of the sway, phase of its motion across in radians, 1 with the texture of the ice, -)
uniform vec4 uFloeLook;
// uFloePack = (1 drift ice, share of floes around from which large floes form, size of the largest floes in ground
// pixels, share of the water covered where the field is full), waterSurface::getFloePack
uniform vec4 uFloePack;
// Texture of the ice, ground position -> its uv (row major 2 x 2), factor on its color; mean color of the ice
uniform sampler2D uFloeTexture;
uniform vec4 uFloeUv;
uniform vec3 uFloeTint;
uniform vec3 uFloeMean;
#if !WATER_SWAMP
varying float vSwamp;
#endif
// Hexagonal lattice of the floes in ground pixels (rows FLOE_ROW cells apart, every other one shifted by half a cell,
// so all six neighbours are one cell away): at most one floe per cell, its center in the middle FLOE_JITTER of it
const float FLOE_CELL_PX = 20.0;
const float FLOE_ROW = 0.8660254;
const float FLOE_JITTER = 0.05;
// Radius of a floe as a share of the cell (smallest, added at most); its straight edges lie FLOE_EDGE_NEAR to
// FLOE_EDGE_NEAR + FLOE_EDGE_RANGE radii from its center. The farthest edge, the side below it and the sway stay
// inside half the smallest distance of two centers, so floes never touch (test IceFloesNeverTouch)
const float FLOE_RADIUS = 0.26;
const float FLOE_RADIUS_RANGE = 0.08;
const float FLOE_EDGE_NEAR = 0.85;
const float FLOE_EDGE_RANGE = 0.2;
// Share of the cells with a floe where the share of floes of the corners is FLOE_FULL or more (on the ice floes of
// the map the share is a third to a half, it fades out over the water around them): the floes then cover about a
// quarter of the water as on the original texture
const float FLOE_CELLS = 1.0;
const float FLOE_FULL = 0.35;
// No floes where the smooth share of floes is not above this
const float FLOE_SHARE_MIN = 0.001;
// Straight edges of a floe
const int FLOE_SIDES = 7;
// Sway: shift in ground pixels along and across, tilt in radians, change of the light with the tilt
const float FLOE_SWAY_ALONG_PX = 0.8;
const float FLOE_SWAY_ACROSS_PX = 0.4;
const float FLOE_TILT = 0.025;
const float FLOE_TILT_LIGHT = 0.05;
// Side of a floe below its top in ground pixels (up to a quarter more on the side it tilts to), its brightness
// against the top
const float FLOE_SIDE_PX = 1.0;
const float FLOE_SIDE_DARK = 0.8;
// Thin snow on the top: patches of this size in ground pixels, their largest share, its color
const float FLOE_SNOW_PX = 4.0;
const float FLOE_SNOW = 0.2;
const vec3 FLOE_SNOW_COLOR = vec3(0.86, 0.91, 0.95);
// Share of the water a floe covers on average (its mean area against that of a cell of the lattice): the mean color
// far out
const float FLOE_COVER = 0.27;
// The ice of the ground a little whiter and bluer (as the material of the ice of the terrain surface, ICE_PALE)
const float FLOE_PALE = 0.4;
// Packed ice: share of the small waves left between the floes where the field is full (the wave trains, the swell, the
// flow of a river and the surge stop there)
const float FLOE_PACK_CALM = 0.35;

vec2 floeHash2(vec2 c)
{
    return fract(sin(vec2(dot(c, vec2(127.1, 311.7)), dot(c, vec2(269.5, 183.3)))) * 43758.5453);
}

// Smooth value noise 0..1 on a lattice of cells of one unit
float floeNoise(vec2 p)
{
    vec2 c = floor(p);
    vec2 f = p - c;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(floeHash2(c).x, floeHash2(c + vec2(1.0, 0.0)).x, f.x),
               mix(floeHash2(c + vec2(0.0, 1.0)).x, floeHash2(c + vec2(1.0, 1.0)).x, f.x), f.y);
}

// Center of the floe of a cell of the lattice in cells, its center in the middle jitter of the cell along both axes
vec2 floeCenter(vec2 cell, float jitter)
{
    return vec2(cell.x + 0.5 + 0.5 * mod(cell.y, 2.0), (cell.y + 0.5) * FLOE_ROW)
           + jitter * (floeHash2(cell + vec2(31.0, 17.0)) - 0.5);
}

// Signed distance of q (ground pixels from the center of a floe) to its border in ground pixels (< 0 inside): a plate
// broken off with FLOE_SIDES straight edges of their own direction and distance per shape seed s, turned by angle
float floeBorder(vec2 q, float angle, float radius, vec2 s)
{
    float d = -radius;
    for(int k = 0; k < FLOE_SIDES; k++)
    {
        float fk = float(k);
        vec2 h = floeHash2(s * 97.0 + vec2(fk, 3.0 * fk));
        float a = angle + 6.2831853 * (fk + 0.8 * (h.x - 0.5)) / float(FLOE_SIDES);
        d = max(d, dot(q, vec2(cos(a), sin(a))) - radius * (FLOE_EDGE_NEAR + FLOE_EDGE_RANGE * h.y));
    }
    return d;
}

// Packed ice (uFloePack.x): instead of the lattice of single floes loose drift ice, floes of many sizes scattered
// over the field with open water between them. Two layers fixed to the world, both of cells of a square lattice with
// their center anywhere in the middle FLOE_DRIFT_JITTER of the cell: small floes (FLOE_DRIFT_SMALL_PX) wherever the
// share of floes is, the fewer and smaller the closer to the edge of the field (no lattice to be seen, the share of
// the cells with a floe follows the density of the field), and large ones (up to uFloePack.z ground pixels across)
// where the share around is above uFloePack.y, larger and more of them the deeper into the field, reaching over the
// borders of its nodes. Small broken pieces gather around the large ones (within FLOE_DRIFT_CLUSTER of their radius
// more of them, FLOE_DRIFT_CLUSTER_CELLS of the cells), keeping FLOE_DRIFT_GAP_PX off them. Everything grows smoothly
// with the share (no bands); about uFloePack.w of the water is covered where the field is full. Flat plates with
// straight edges as broken off, the flank below the top turquoise and translucent (FLOE_DRIFT_FLANK), thicker on the
// large ones. A floe sways as a single one, the large ones less
const float FLOE_DRIFT_SMALL_PX = 26.0;
const float FLOE_DRIFT_JITTER = 0.9;
// Radius of a small floe as a share of its cell (smallest, added at most, squared random: more small ones) and the
// share of the water they cover if every cell has one
const float FLOE_DRIFT_SMALL_RADIUS = 0.12;
const float FLOE_DRIFT_SMALL_RANGE = 0.26;
const float FLOE_DRIFT_SMALL_COVER = 0.2;
// Radius of a large floe as a share of its cell (the cell is uFloePack.z / (2 * the largest radius)), the share of the
// water they cover if every cell has one, their share of the floes where the field is full
const float FLOE_DRIFT_LARGE_RADIUS = 0.1;
const float FLOE_DRIFT_LARGE_RANGE = 0.34;
const float FLOE_DRIFT_LARGE_COVER = 0.22;
const float FLOE_DRIFT_LARGE_SHARE = 0.7;
// Share of the floes (vSwamp) where the field begins and where it is full; the small floes at its edge
const float FLOE_DRIFT_EDGE = 0.03;
const float FLOE_DRIFT_FULL = 0.45;
const float FLOE_DRIFT_EDGE_SIZE = 0.45;
// Shape of a floe of the drift ice: FLOE_DRIFT_SIDES straight edges FLOE_DRIFT_EDGE_NEAR to + FLOE_DRIFT_EDGE_RANGE
// radii from its center, their directions turned by up to FLOE_DRIFT_TURN of the step between two (shards, not round
// tablets), corners cut at FLOE_DRIFT_CLIP radii, stretched along one axis by up to 1 + FLOE_DRIFT_STRETCH (same
// area); so a floe reaches at most FLOE_DRIFT_REACH radii from its center (FLOE_DRIFT_CLIP * sqrt(1 + stretch))
const int FLOE_DRIFT_SIDES = 6;
const float FLOE_DRIFT_EDGE_NEAR = 0.7;
const float FLOE_DRIFT_EDGE_RANGE = 0.35;
const float FLOE_DRIFT_TURN = 0.9;
const float FLOE_DRIFT_CLIP = 1.25;
const float FLOE_DRIFT_STRETCH = 0.7;
const float FLOE_DRIFT_REACH = 1.65;
// Open water left between a large floe and the small ones; ragged border of the floes in ground pixels per radius
const float FLOE_DRIFT_GAP_PX = 2.5;
const float FLOE_DRIFT_RAGGED = 0.03;
const float FLOE_DRIFT_CLUSTER = 0.6;
const float FLOE_DRIFT_CLUSTER_CELLS = 0.7;
// A floe grows in from nothing while the share of its cells passes FLOE_DRIFT_FADE below its hash (no popping); the
// large ones sway FLOE_DRIFT_LARGE_SWAY as much as the small ones
const float FLOE_DRIFT_FADE = 0.12;
const float FLOE_DRIFT_LARGE_SWAY = 0.5;
// Flank: its color (the ice seen through, turquoise), how much of it against the ice, its height on the large floes
// (FLOE_SIDE_PX more per FLOE_DRIFT_FLANK_PER_PX of radius, at most FLOE_DRIFT_FLANK_MAX_PX)
const vec3 FLOE_DRIFT_FLANK = vec3(0.28, 0.7, 0.82);
const float FLOE_DRIFT_FLANK_MIX = 0.6;
const float FLOE_DRIFT_FLANK_PER_PX = 25.0;
const float FLOE_DRIFT_FLANK_MAX_PX = 2.5;
// The top a little whiter than the ice of the ground (snow on it, as on drift ice): its color, how much of it (a
// tenth: the top is a touch lighter than the ice of the ground next to it; more makes the floes look white on blue ice)
const vec3 FLOE_DRIFT_WHITE = vec3(0.88, 0.94, 0.97);
const float FLOE_DRIFT_WHITEN = 0.1;
// The ice below the water around a floe, turquoise through the water: how far it reaches in ground pixels per pixel of
// the radius (at most FLOE_DRIFT_SHELF_MAX_PX), how much of the color it takes at the floe
const float FLOE_DRIFT_SHELF = 0.12;
const float FLOE_DRIFT_SHELF_MAX_PX = 6.0;
const float FLOE_DRIFT_SHELF_MIX = 0.35;
// (the ice below the water darker than the flank: seen through the water)
const float FLOE_DRIFT_SHELF_DARK = 0.7;
// Close to the land and at the outer fringe of the field a floe is smaller instead of cut where the water ends: all its
// edges are pulled in (it stays a polygon). Closer to the land than its reach (FLOE_DRIFT_REACH radii) and
// FLOE_DRIFT_COAST_PX by FLOE_DRIFT_COAST_SLOPE ground pixels per pixel, so none comes closer than FLOE_DRIFT_COAST_PX
// to the land (ice is no land here); by up to its reach as the share falls from FLOE_DRIFT_FRINGE to
// FLOE_DRIFT_FRINGE_END, so none is left where the floes are no longer drawn
const float FLOE_DRIFT_COAST_PX = 8.0;
const float FLOE_DRIFT_COAST_SLOPE = 2.0;
const float FLOE_DRIFT_FRINGE = 0.06;
const float FLOE_DRIFT_FRINGE_END = 0.025;

// Signed distances of q and of qSide (ground pixels from the center of a floe of the drift ice) to its border in ground
// pixels (< 0 inside), the shape of seed s turned by angle: the top of the floe and its side below it, one pass over
// the edges for both
vec2 floeShard(vec2 q, vec2 qSide, float angle, float radius, vec2 s)
{
    vec2 t = floeHash2(s * 59.0 + 3.0);
    float stretch = sqrt(1.0 + FLOE_DRIFT_STRETCH * t.x);
    vec2 axis = vec2(cos(angle), sin(angle));
    vec2 l = vec2(axis.x * q.x + axis.y * q.y, axis.x * q.y - axis.y * q.x);
    vec2 lSide = vec2(axis.x * qSide.x + axis.y * qSide.y, axis.x * qSide.y - axis.y * qSide.x);
    l = vec2(l.x / stretch, l.y * stretch);
    lSide = vec2(lSide.x / stretch, lSide.y * stretch);
    vec2 d = vec2(length(l), length(lSide)) - FLOE_DRIFT_CLIP * radius;
    for(int k = 0; k < FLOE_DRIFT_SIDES; k++)
    {
        float fk = float(k);
        vec2 h = floeHash2(s * 89.0 + vec2(fk, 5.0 * fk));
        float a = 6.2831853 * (fk + FLOE_DRIFT_TURN * (h.x - 0.5)) / float(FLOE_DRIFT_SIDES);
        vec2 n = vec2(cos(a), sin(a));
        float edge = radius * (FLOE_DRIFT_EDGE_NEAR + FLOE_DRIFT_EDGE_RANGE * h.y);
        d = max(d, vec2(dot(l, n), dot(lSide, n)) - edge);
    }
    // (back to ground pixels: never more than the true distance)
    return d / stretch;
}

// The lattices of the drift ice wrap around with the map: cells of cellPx ground pixels from its origin, the last cell
// across it takes the rest of the map (less than two cells), so a floe beyond the border is its copy from the other
// side and all others stay where they are. The cell at g, counted on over the copies of the map
vec2 floeCell(vec2 g, float cellPx)
{
    vec2 cells = max(floor(uPeriod / cellPx), 1.0);
    vec2 copy = floor(g / uPeriod);
    return min(floor((g - copy * uPeriod) / cellPx), cells - 1.0) + copy * cells;
}

// Where cell c of a lattice of cellPx lies: the cell on the map (at), how many periods of the map away (copy) and its
// width in cells (1, the last one across wider)
void floeCellPlace(vec2 c, float cellPx, out vec2 at, out vec2 copy, out vec2 width)
{
    vec2 cells = max(floor(uPeriod / cellPx), 1.0);
    copy = floor(c / cells);
    at = c - copy * cells;
    width = mix(vec2(1.0), uPeriod / cellPx - (cells - 1.0), step(cells - 0.5, at));
}

// The floe of the drift ice closest to the ground position g (ground pixels, landPx from the land): distance to the
// border of its top and of its side, its shift and tilt now, how far it lies from its own copy on the map (whole
// periods of the map: its ice is that of the copy); share of the water the floes cover here on average (far out).
// found 0: none
void floeDrift(vec2 g, float share, float landPx, out float best, out float bestSide, out vec2 bestShift,
               out float bestTilt, out vec2 bestWrap, out float found, out float cover, out float shelfPx)
{
    float density = smoothstep(FLOE_DRIFT_EDGE, FLOE_DRIFT_FULL, share);
    float deep = smoothstep(uFloePack.y, 1.0, share);
    float target = uFloePack.w * density;
    // (the large floes take their share of the cover the deeper into the field, the small ones the rest of the water)
    float coverLarge = target * FLOE_DRIFT_LARGE_SHARE * deep;
    float largeP = min(coverLarge / FLOE_DRIFT_LARGE_COVER, 1.0);
    float smallP = min((target - coverLarge) / max(1.0 - coverLarge, 0.1) / FLOE_DRIFT_SMALL_COVER, 1.0);
    // (towards the edge also smaller)
    float smallSize = mix(FLOE_DRIFT_EDGE_SIZE, 1.0, density);
    cover = largeP * FLOE_DRIFT_LARGE_COVER
            + smallP * FLOE_DRIFT_SMALL_COVER * smallSize * smallSize * (1.0 - coverLarge);
    best = 1e4;
    bestSide = 1e4;
    bestShift = vec2(0.0);
    bestTilt = 0.0;
    bestWrap = vec2(0.0);
    found = 0.0;
    float bestRadius = 1.0;
    vec2 bestQ = vec2(0.0);
    vec2 bestSeed = vec2(0.0);
    // Large floes: centers and radii now (radius 0: none); the floes go on over the border of the map (floeCell)
    float largePx = uFloePack.z / (2.0 * (FLOE_DRIFT_LARGE_RADIUS + FLOE_DRIFT_LARGE_RANGE));
    vec2 a = floeCell(g, largePx);
    vec3 large[9];
    for(int j = -1; j <= 1; j++)
    {
        for(int i = -1; i <= 1; i++)
        {
            vec2 at, copy, width;
            floeCellPlace(a + vec2(float(i), float(j)), largePx, at, copy, width);
            vec2 h = floeHash2(at + vec2(53.0, 11.0));
            vec2 center = (at + 0.5 * width + FLOE_DRIFT_JITTER * (floeHash2(at + vec2(5.0, 71.0)) - 0.5) * width)
                              * largePx
                          + copy * uPeriod;
            // (a floe where the hash of the cell is below the share, growing in from nothing near the limit)
            float present = smoothstep(h.x - FLOE_DRIFT_FADE, h.x, largeP);
            float radius = present * (FLOE_DRIFT_LARGE_RADIUS + FLOE_DRIFT_LARGE_RANGE * h.y) * largePx;
            large[(j + 1) * 3 + i + 1] = vec3(center, radius);
            if(radius < 1.0)
                continue;
            vec2 s = floeHash2(at + vec2(17.0, 29.0));
            float phase = 6.2831853 * s.y;
            vec2 shift = FLOE_DRIFT_LARGE_SWAY * vec2(FLOE_SWAY_ALONG_PX * sin(uFloeLook.x + phase),
                                                      FLOE_SWAY_ACROSS_PX * sin(uFloeLook.y + 1.7 * phase));
            float tilt = FLOE_DRIFT_LARGE_SWAY * sin(uFloeLook.x + phase + 1.3);
            vec2 q = g - center - shift;
            float sidePx = min(FLOE_SIDE_PX * (1.0 + radius / FLOE_DRIFT_FLANK_PER_PX), FLOE_DRIFT_FLANK_MAX_PX);
            if(length(q) - FLOE_DRIFT_REACH * radius - sidePx > min(best, bestSide))
                continue;
            float angle = 6.2831853 * s.x + FLOE_TILT * tilt;
            vec2 shard = floeShard(q, q - vec2(0.0, sidePx * (1.0 + 0.25 * tilt)), angle, radius, s);
            float d = shard.x;
            float dSide = shard.y;
            if(min(d, dSide) < min(best, bestSide))
            {
                best = d;
                bestSide = dSide;
                bestShift = shift;
                bestTilt = tilt;
                bestRadius = radius;
                bestQ = q;
                bestSeed = s;
                bestWrap = copy * uPeriod;
                found = 1.0;
            }
        }
    }
    // Small floes, none close to a large one
    vec2 p = floeCell(g, FLOE_DRIFT_SMALL_PX);
    for(int j = -1; j <= 1; j++)
    {
        for(int i = -1; i <= 1; i++)
        {
            vec2 at, copy, width;
            floeCellPlace(p + vec2(float(i), float(j)), FLOE_DRIFT_SMALL_PX, at, copy, width);
            vec2 h = floeHash2(at);
            vec2 s = floeHash2(at + vec2(31.0, 17.0));
            vec2 center = (at + 0.5 * width + FLOE_DRIFT_JITTER * (s - 0.5) * width) * FLOE_DRIFT_SMALL_PX
                          + copy * uPeriod;
            // (close to a large floe more of them; never on it)
            float room = 1e4;
            float near = 0.0;
            for(int k = 0; k < 9; k++)
            {
                if(large[k].z > 0.0)
                {
                    float away = length(center - large[k].xy) - FLOE_DRIFT_REACH * large[k].z;
                    room = min(room, away - FLOE_DRIFT_GAP_PX);
                    near = max(near, 1.0 - smoothstep(0.0, FLOE_DRIFT_CLUSTER * large[k].z, away));
                }
            }
            float present = smoothstep(h.x - FLOE_DRIFT_FADE, h.x, max(smallP, FLOE_DRIFT_CLUSTER_CELLS * near));
            if(present <= 0.0)
                continue;
            float radius = min((FLOE_DRIFT_SMALL_RADIUS + FLOE_DRIFT_SMALL_RANGE * h.y * h.y) * FLOE_DRIFT_SMALL_PX
                                 * smallSize * (0.3 + 0.7 * present),
                               room / FLOE_DRIFT_REACH);
            if(radius < 0.5)
                continue;
            float phase = 6.2831853 * h.y;
            vec2 shift = vec2(FLOE_SWAY_ALONG_PX * sin(uFloeLook.x + phase),
                              FLOE_SWAY_ACROSS_PX * sin(uFloeLook.y + 1.7 * phase));
            float tilt = sin(uFloeLook.x + phase + 1.3);
            vec2 q = g - center - shift;
            if(length(q) - FLOE_DRIFT_REACH * radius - FLOE_SIDE_PX > min(best, bestSide))
                continue;
            float angle = 6.2831853 * s.x + FLOE_TILT * tilt;
            vec2 shard = floeShard(q, q - vec2(0.0, FLOE_SIDE_PX * (1.0 + 0.25 * tilt)), angle, radius, s);
            float d = shard.x;
            float dSide = shard.y;
            if(min(d, dSide) < min(best, bestSide))
            {
                best = d;
                bestSide = dSide;
                bestShift = shift;
                bestTilt = tilt;
                bestRadius = radius;
                bestQ = q;
                bestSeed = s;
                bestWrap = copy * uPeriod;
                found = 1.0;
            }
        }
    }
    // (a ragged border: noise fixed to the floe, as strong as a share of its radius)
    shelfPx = min(FLOE_DRIFT_SHELF * bestRadius, FLOE_DRIFT_SHELF_MAX_PX);
    if(found > 0.0)
    {
        float rag = FLOE_DRIFT_RAGGED * bestRadius * (floeNoise(bestQ / 6.0 + 40.0 * bestSeed) - 0.5);
        // (short of the land and at the fringe of the field, see FLOE_DRIFT_COAST_PX)
        float reach = FLOE_DRIFT_REACH * bestRadius;
        float pull = max(reach - FLOE_DRIFT_COAST_SLOPE * (landPx - FLOE_DRIFT_COAST_PX),
                         reach * (1.0 - smoothstep(FLOE_DRIFT_FRINGE_END, FLOE_DRIFT_FRINGE, share)));
        best += rag + max(pull, 0.0);
        bestSide += rag + max(pull, 0.0);
    }
}
#endif
#if WATER_AT == WATER_AT_SHARE
    // Share of floes of the water here (soft: the share already fades over several nodes)
    float floeShare = smoothstep(0.0, 1.0, min(vSwamp, 1.0));
    // Packed ice: how calm the water of the field is (1 where the floes are full; no trains and swell there)
    float floeCalm = uFloePack.x > 0.5 ? smoothstep(0.0, FLOE_FULL, floeShare) : 0.0;
    openWater *= 1.0 - floeCalm;
#endif
#if WATER_AT == WATER_AT_FLOW
    // (packed ice: no surge, no flow and no whitewater of a river, low small waves)
    if(floeCalm > 0.0)
    {
        carry *= 1.0 - floeCalm;
        flowing *= 1.0 - floeCalm;
        calm *= 1.0 - (1.0 - FLOE_PACK_CALM) * floeCalm;
    }
#endif
#if WATER_AT == WATER_AT_FLOW_SHIFT
    // (packed ice: the waves are not carried down the river)
    riverShift *= 1.0 - floeCalm;
#endif
#if WATER_AT == WATER_AT_FOAM
    if(floeShare > FLOE_SHARE_MIN)
    {
        vec2 p = vGround / FLOE_CELL_PX;
        float row0 = floor(p.y / FLOE_ROW);
        // The floe of the cells around closest to here (three rows, three cells each): distance to the border of its
        // top and of its side, its shift and tilt now
        float best = 8.0 * FLOE_CELL_PX;
        float bestSide = best;
        vec2 bestShift = vec2(0.0);
        float bestTilt = 0.0;
        vec2 bestWrap = vec2(0.0);
        float found = 0.0;
        float cover = FLOE_COVER * FLOE_CELLS * min(floeShare / FLOE_FULL, 1.0);
        float shelfPx = 0.0;
        if(uFloePack.x > 0.5)
            floeDrift(vGround, min(vSwamp, 1.0), colorShore * UNIT_NODES * NODE_PX, best, bestSide, bestShift, bestTilt,
                      bestWrap, found, cover, shelfPx);
        else
        {
            for(int j = -1; j <= 1; j++)
            {
                float row = row0 + float(j);
                float rowShift = 0.5 * mod(row, 2.0);
                float col0 = floor(p.x - rowShift);
                for(int i = -1; i <= 1; i++)
                {
                    vec2 cell = vec2(col0 + float(i), row);
                    vec2 h = floeHash2(cell);
                    // (a floe where the hash of its cell is below the share, smaller close to the limit; the share does
                    // not move)
                    float present = smoothstep(h.x, h.x + 0.15, FLOE_CELLS * min(floeShare / FLOE_FULL, 1.0));
                    if(present <= 0.0)
                        continue;
                    vec2 s = floeHash2(cell + vec2(31.0, 17.0));
                    float phase = 6.2831853 * h.y;
                    vec2 shift = vec2(FLOE_SWAY_ALONG_PX * sin(uFloeLook.x + phase),
                                      FLOE_SWAY_ACROSS_PX * sin(uFloeLook.y + 1.7 * phase));
                    float tilt = sin(uFloeLook.x + phase + 1.3);
                    vec2 center = vec2(cell.x + 0.5 + rowShift, (row + 0.5) * FLOE_ROW) + FLOE_JITTER * (s - 0.5);
                    vec2 q = vGround - center * FLOE_CELL_PX - shift;
                    float angle = 6.2831853 * s.x + FLOE_TILT * tilt;
                    float radius = (FLOE_RADIUS + FLOE_RADIUS_RANGE * h.y) * FLOE_CELL_PX * (0.4 + 0.6 * present);
                    float d = floeBorder(q, angle, radius, s);
                    // (the side: the outline moved down by the height of the floe, higher on the side it tilts to)
                    float dSide = floeBorder(q - vec2(0.0, FLOE_SIDE_PX * (1.0 + 0.25 * tilt)), angle, radius, s);
                    float m = min(d, dSide);
                    if(m < min(best, bestSide))
                    {
                        best = d;
                        bestSide = dSide;
                        bestShift = shift;
                        bestTilt = tilt;
                        found = 1.0;
                    }
                }
            }
        }
        // (none on the water line over land and beach, at ice they stay)
        float keep = mix(1.0, smoothstep(0.02, 0.1, colorShore), uEdge);
        float aa = max(footprint, 0.5);
        float top = (1.0 - smoothstep(-aa, aa, best)) * found * keep;
        float side = (1.0 - smoothstep(-aa, aa, bestSide)) * found * keep * (1.0 - top);
        // Top: the ice of the ground where the floe is now (the texture moves with it), as the ice of the terrain
        // surface a little whiter and bluer, lighter or darker as the floe tilts
        vec3 ice = uFloeMean;
        vec2 g = vGround - bestShift - bestWrap;
        if(uFloeLook.z > 0.5)
            ice = texture2D(uFloeTexture, vec2(dot(uFloeUv.xy, g), dot(uFloeUv.zw, g))).rgb * uFloeTint;
        float l = dot(ice, vec3(0.299, 0.587, 0.114));
        ice = mix(ice, min(mix(vec3(l), ice, 0.6) * vec3(0.95, 1.02, 1.1) + 0.07, 1.0), FLOE_PALE);
        ice *= 1.0 + FLOE_TILT_LIGHT * bestTilt;
        // (snow: two scales of the noise, fixed to the floe, faded out where its patches get smaller than a pixel)
        float snow = floeNoise(g / FLOE_SNOW_PX) * 0.65 + floeNoise(g / (2.7 * FLOE_SNOW_PX) + 7.0) * 0.35;
        snow = FLOE_SNOW * smoothstep(0.55, 0.85, snow) * (1.0 - smoothstep(1.0, 2.5, footprint));
        // (drift ice: the flank turquoise, the ice seen through, as the ice below the water around the floe; the top
        // whiter)
        vec3 flank = ice * FLOE_SIDE_DARK;
        vec3 near = color;
        if(uFloePack.x > 0.5)
        {
            flank = mix(flank, FLOE_DRIFT_FLANK, FLOE_DRIFT_FLANK_MIX);
            float shelf = shelfPx > 0.5 ? 1.0 - smoothstep(0.0, shelfPx, best) : 0.0;
            near = mix(color, FLOE_DRIFT_FLANK * FLOE_DRIFT_SHELF_DARK, FLOE_DRIFT_SHELF_MIX * shelf * found * keep);
            ice = mix(ice, FLOE_DRIFT_WHITE, FLOE_DRIFT_WHITEN);
        }
        near = mix(near, flank, side);
        near = mix(near, mix(ice, FLOE_SNOW_COLOR, snow), top);
        // Far out the floes get too small: their mean color only (no flicker)
        float far = smoothstep(0.12, 0.3, fwidth(p.x));
        vec3 mean = mix(color, uFloeMean, cover * keep);
        color = mix(near, mean, far);
    }
#endif
#endif
