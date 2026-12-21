// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform vec2 uPeriod;
uniform vec2 uBase[3];
uniform vec2 uRot[3];
uniform vec2 uShift[3];
uniform float uShadeScale;
uniform sampler2D uTexture;
uniform vec2 uTexel;
uniform float uStones;
// Factor on the color of the stones (cobbles of the ground at the lava, terrainLavaGround)
uniform vec3 uStoneTone;
// HD stones (hdGround::findLava, color in RGB, cover in A): ground position -> uv of the texture (row major 2 x 2); 0:
// the stones of the texture of the terrain
uniform vec4 uStoneHdUv;
uniform float uSeam;
uniform vec4 uProfile;
uniform vec2 uFlow;
uniform float uPulse;
uniform vec2 uCrustCells;
uniform vec2 uRim;
uniform vec2 uRimBreaks[3];
uniform float uRimReach;
uniform float uSeamWidth;
uniform sampler2D uCells;
uniform sampler2D uRandom;
uniform vec3 uAsh;
uniform vec4 uRimLook;
uniform vec2 uBright;
uniform float uRimSoft;
uniform vec4 uSear;
varying vec2 vGround;
varying float vShade;
varying vec2 vTex;
varying vec4 vField;
varying vec4 vGeom;
varying vec3 vBary;
varying vec3 vStream;
varying vec4 vGroundColor;

// The sun as on the water surface, onto the crust (a small scale model: matte rock, a little sheen)
#include "core/glsl/sun.glsl"
const float NODE_PX = 56.0;
const float RANDOM_SIZE = 256.0;
// Colors: rock of the crust (basalt), charred ground and rock at the rim
const vec3 CRUST = vec3(0.10, 0.083, 0.074);
const vec3 CHAR = vec3(0.105, 0.088, 0.075);
#ifdef LAVA_BASALT
// Detail of the rock (lavaSurface DETAIL_*): r a noise (cells of about 12 ground pixels at k 1), gb its derivative per
// texel, a the distance to the small cracks (0 on a crack, cells of 16 ground pixels at k 1); DETAIL_SIZE texels
// repeated uDetailTiles times across the map
uniform sampler2D uDetail;
uniform vec2 uDetailTiles;
const float DETAIL_SIZE = 256.0;
const float DETAIL_BAKE_RANGE = 1.5;
const float DETAIL_SLOPE_RANGE = 0.5;
// Basalt: dark grey, a little warm, and the rust of old crust
const vec3 BASALT = vec3(0.080, 0.080, 0.082);
const vec3 BASALT_RUST = vec3(0.15, 0.085, 0.06);
// Sheen of fresh glassy crust, light grey-blue
const vec3 BASALT_SHEEN = vec3(0.55, 0.58, 0.64);
// The viewer: from the front and above
const vec3 VIEW = vec3(0.0, 0.55, 0.835);
// Share of the warp of the smooth plates
const float BASALT_WARP = 0.4;
#if defined(LAVA_STONES_MELT) || defined(LAVA_STONES_CRUST)
#define LAVA_STONES_OWN
// Factor on the color of the stones of lava with stones: the tone of the cobbles of the ground next to the lava
// (measured on the lit tops of both: red to green 0.98 against 0.87, blue to green about the same), a little darker
const vec3 STONE_GROUND_TONE = vec3(1.0, 0.88, 0.86);
#endif
#ifdef LAVA_STONES_CRUST
const float STONES_WARM = 0.3;
const float STONES_CLOSE = 0.08;
const float STONES_COOL = 0.35;
// Brightness of the crust in the tone of the scorched rock of the rim (uSear), so its plates match the rim
const float CRUST_RIM_BRIGHT = 1.15;
#endif

// Detail at ground position g with k repeats per repeat of the texture: x the noise, yz its derivative per ground
// pixel, w the distance to the small cracks
vec4 detailAt(vec2 g, float k)
{
    vec4 t = texture2D(uDetail, g / uPeriod * uDetailTiles * k);
    vec2 texelPx = uPeriod / (uDetailTiles * DETAIL_SIZE * k);
    return vec4((t.r * 2.0 - 1.0) * DETAIL_BAKE_RANGE, (t.gb * 2.0 - 1.0) * DETAIL_SLOPE_RANGE / texelPx, t.a);
}

// Torn edges of the plates: a fine warp of the position the plates are looked up at (ground pixels)
vec2 tear(vec2 g)
{
    return vec2(detailAt(g, 1.0).x, detailAt(g + vec2(83.0, 29.0), 1.0).x) * 2.4
           + vec2(detailAt(g + vec2(17.0, 41.0), 4.0).x, detailAt(g + vec2(5.0, 67.0), 4.0).x) * 0.8;
}

// Rock of the crust at a position moving with it: x relief (ground pixels), yz its derivative per ground pixel, w
// distance to the small cracks (0 on a crack)
vec4 basaltRock(vec2 g)
{
    vec4 a = detailAt(g, 0.5);
    vec4 b = detailAt(g + vec2(37.0, 91.0), 1.0);
    vec4 c = detailAt(g + vec2(13.0, 57.0), 2.0);
    vec4 d = detailAt(g + vec2(71.0, 5.0), 4.0);
    return vec4(a.xyz * 1.1 + b.xyz * 0.6 + c.xyz * 0.35 + d.xyz * 0.25, b.w);
}
#endif
// Value of noise layer k at g (ground pixels)
float layer(int k, vec2 g)
{
    return worldNoise(g / uPeriod * uBase[k] + uShift[k], uBase[k], uRot[k]).x;
}

// The same with the derivative per base unit (yz): a smooth random vector field for warping
vec3 layer3(int k, vec2 g)
{
    return worldNoise(g / uPeriod * uBase[k] + uShift[k], uBase[k], uRot[k]);
}

// Signed distance to the border of the lava in node spacings (positive in lava); nodes on the border keep ground
// around them (lavaSurface::getBorderSignedDistance, the rays of the corners packed into one float)
float borderSignedDistance()
{
    float pk = floor(vGeom.x + 0.5);
    float r2 = floor(pk / 4096.0);
    float r1 = floor((pk - r2 * 4096.0) / 64.0);
    float r0 = pk - r2 * 4096.0 - r1 * 64.0;
    return triangleBorderDistance(vec3(r0, r1, r2), floor(vGeom.y + 0.5), vBary, uRim.y);
}

// Four random values of a wrapped lattice cell c (whole numbers) from the table (RANDOM_SIZE texels, repeated), for
// the scale "salt": cheaper than hashing
vec4 randomCell(vec2 c, float salt)
{
    return texture2D(uRandom, (c + vec2(salt * 7.0, salt * 3.0) + 0.5) / RANDOM_SIZE);
}

// Random value (0..1, tilted within the cell) of the cell whose point is nearest to g (cells of about sizePx ground
// pixels, a whole number across the map): angular pieces fixed to the world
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
            vec4 r = randomCell(mod(i + o, n), sizePx);
            vec2 at = o + 0.1 + 0.8 * r.xy;
            float dd = dot(at - f, at - f);
            // (without branches: take this cell's value where it is the nearest so far)
            float nearer = step(dd, best);
            vec2 tilt = vec2(r.w, fract(r.z * 13.7)) - 0.5;
            value = mix(value, r.z + 1.2 * dot(tilt, f - at), nearer);
            best = min(best, dd);
        }
    }
    value = clamp(value, 0.0, 1.0);
    return value * value;
}

// Plates of the crust: cells of a jittered lattice (a whole number across the map, uCrustCells) around g. Returns the
// distance to the nearest border between two plates (second minus first distance, in cells) and a random value of the
// plate. The random offset and value of each cell come from a texture of uCrustCells texels (repeated: it wraps with
// the map), cheaper than hashing nine cells.
vec2 plates(vec2 g)
{
    vec2 q = g / uPeriod * uCrustCells;
    vec2 i = floor(q);
    vec2 f = q - i;
    vec2 inv = 1.0 / uCrustCells;
    float f1 = 9.0;
    float f2 = 9.0;
    float id = 0.0;
    for(int y = -1; y <= 1; y++)
    {
        for(int x = -1; x <= 1; x++)
        {
            vec2 o = vec2(float(x), float(y));
            vec3 cell = texture2D(uCells, (i + o + 0.5) * inv).rgb;
            vec2 at = o + 0.12 + 0.76 * cell.rg - f;
            float dd = dot(at, at);
            // (without branches: the second nearest is the smaller of the old second and max(old first, this))
            float nearer = step(dd, f1);
            f2 = min(f2, max(f1, dd));
            f1 = min(f1, dd);
            id = mix(id, cell.b, nearer);
        }
    }
    return vec2(sqrt(f2) - sqrt(f1), id);
}

// Glow color of molten rock at temperature t (0 dark red .. 1 yellow white)
vec3 glowColor(float t)
{
    t = clamp(t, 0.0, 1.2);
    vec3 c = mix(vec3(0.30, 0.015, 0.0), vec3(0.78, 0.10, 0.01), smoothstep(0.0, 0.35, t));
    c = mix(c, vec3(1.0, 0.38, 0.04), smoothstep(0.3, 0.7, t));
    return mix(c, vec3(1.0, 0.80, 0.38), smoothstep(0.7, 1.15, t));
}

// Ember speckles: a few tiny glowing points on charred ground near the lava (cells of 6 ground pixels, fixed to the
// world), each with its own slow flicker
float embers(vec2 g, float phase)
{
    vec2 n = max(floor(uPeriod / 6.0 + 0.5), 1.0);
    vec2 q = g / uPeriod * n;
    vec2 c = mod(floor(q), n);
    vec4 r = randomCell(c, 1.0);
    vec2 f = fract(q) - (0.25 + 0.5 * r.xy);
    float on = step(0.86, r.z);
    float flicker = 0.55 + 0.45 * sin(6.2831853 * (phase + r.w));
    return on * flicker * (1.0 - smoothstep(0.06, 0.2, length(f)));
}

// Rim from the ground (soft border): factor of the ground at distance d outside the logical border (nodes, 0
// inside the lava triangles): scorched towards the border (uSear: darker and warmer; patchy with the grain), fading out
// over the width of the seam, and lit by the glow of the lava close to it
vec3 searFactor(float grain)
{
    // (scorched darker at the border on both sides, so the lit ground and the mean color of the rim rock meet in a dark
    // char instead of in a light step)
    float dark = uRimSoft > 0.5 ? 0.62 : 1.0;
    return dark * (1.0 - (1.0 - uSear.rgb) * clamp(1.0 + 0.45 * grain, 0.4, 1.5));
}
vec3 scorch(float d, float width, float grain, float warm, float heat)
{
    float burnt = 1.0 - smoothstep(0.0, width, max(d, 0.0));
    return mix(vec3(1.0), searFactor(grain), burnt * burnt * (3.0 - 2.0 * burnt)) + glowColor(heat * 0.4 + 0.15) * warm;
}

// Soft border (no hard edges): the distance from the border is shifted by noise in the
// world, the same on the ground side (seam) and in the lava triangles (rim), so the scorched band wanders along the
// border and neither it nor the rock behind it follows the polygon
float borderWander(vec2 g)
{
    return 0.2 * (layer(1, g * 0.9 + vec2(37.0, 11.0)) + 0.7 * layer(1, g * 2.3 + vec2(7.0, 59.0))
                  + 0.4 * layer(1, g * 5.9 + vec2(23.0, 3.0)));
}

void main()
{
    float shade = vShade * uShadeScale;
    // Glow is hardly touched by the shading of the terrain, but darkens in the fog of war and vanishes where invisible
    float glowShade = sqrt(clamp(shade, 0.0, 1.0));
    float foot = max(fwidth(vGround.x), 0.05) / NODE_PX;
    // (no border at the corners: far inside or outside, skip the distance)
    float s = vGeom.x > 0.5 ? borderSignedDistance() : (vGeom.y > 1.5 ? 2.0 : -2.0);
    // (soft border: triangles with a border know the distance only up to about 0.87 nodes, beyond it "s" jumps to the
    // far value of the triangles without one, which cut the rim along straight triangle edges: so it is carried to
    // far inside smoothly over 0.55 to 0.85)
    if(uRimSoft > 0.5 && vGeom.x > 0.5 && s > 0.0)
        s += 2.0 * smoothstep(0.55, 0.85, s);
    // Still noise (phases of pulse and flow, width of the seam) and its derivative (warp of the plates)
    vec3 stillN = layer3(2, vGround);
    float still = stillN.x;
    float pulse = 0.5 + 0.5 * sin(6.2831853 * (uPulse + 0.35 * still));
    float crust = uProfile.x;
    float heat = uProfile.y;
    float glow = uProfile.z;
    // Charred ground and rock at the rim: its color by the landscape (light ash next to the light mountains of the
    // greenland, dark in the wasteland), brighter with the brightness stage
    vec3 ashColor = uAsh * (0.5 + 0.5 * uBright.x);
    // Rim from the ground: wider scorch and lip; the glow of the lava on the ground at distance d outside
    float seamWide = uRimSoft > 0.5 ? 1.45 : 1.0;
    float seamWidth = uSeamWidth * uRimLook.w * seamWide;
    float warmBase = glow * uBright.y * (0.6 + uProfile.w * (pulse - 0.5)) * 0.15;

    if(uSeam > 0.5 && uRimSoft > 0.5)
    {
        // Seam on the ground next to the lava, made from the ground itself: a factor on what is drawn (blended with
        // the color of the ground: its texture stays), scorched and lit by the glow, a few embers right at the border
        float d = -s;
        if(uRimSoft > 0.5)
            d += borderWander(vGround);
        if(d > 1.25 * seamWidth)
            discard;
        float grain = layer(1, vGround + vec2(71.0, 29.0));
        float width = seamWidth * (0.65 + 0.45 * still + 0.2 * grain);
        float burnt = 1.0 - smoothstep(0.0, width, d);
        // (the warm glow near the border fades over at least a couple of screen pixels: below that its own width
        // dips under one AA pixel and the ground would show a hard bright fringe instead of a soft glow)
        vec3 m = scorch(d, width, grain, warmBase * exp(-d / max(0.15 * seamWidth, 2.0 * foot)), heat);
        m += glowColor(heat * 0.8 + 0.2) * glow * embers(vGround, uPulse * 3.0) * burnt * burnt * burnt * 1.5;
        m = clamp(m, 0.0, 2.0);
        vec3 dm = abs(m - 1.0);
        if(max(dm.r, max(dm.g, dm.b)) < 0.004)
            discard;
        // (the blending gives ground * (color + 1 - alpha): factors above 1 through alpha below 1)
        float excess = max(max(m.r, max(m.g, m.b)) - 1.0, 0.0);
        gl_FragColor = vec4(max(m - excess, 0.0), 1.0 - excess);
        return;
    }
    if(uSeam > 0.5)
    {
        // Seam on the ground next to the lava: charred ash towards the border with a few embers, the glow of the lava
        // on it. uRimLook.x: how the ash fades (1 linear and soft, 0.5 dark far out), uRimLook.w: width factor
        float d = -s;
        float seamWidth = uSeamWidth * uRimLook.w;
        if(d > 1.6 * seamWidth)
            discard;
        float grain = layer(1, vGround + vec2(71.0, 29.0));
        float width = seamWidth * (0.65 + 0.45 * still + 0.2 * grain);
        float burnt = 1.0 - smoothstep(0.0, width, d);
        float lit = 0.95 * pow(burnt, uRimLook.x);
        float warm = glow * uBright.y * (0.6 + uProfile.w * (pulse - 0.5)) * exp(-d / (0.3 * seamWidth)) * 0.16;
        vec3 ash = ashColor * (1.0 + 0.3 * grain) * shade;
        vec3 ember = glowColor(heat * 0.8 + 0.2) * glow * glowShade * embers(vGround, uPulse * 3.0) * burnt * burnt;
        vec3 color = ash * lit + glowColor(heat * 0.4) * warm * glowShade + ember;
        if(lit + warm < 0.004)
            discard;
        // (premultiplied: the glow adds light, the charred ground covers)
        gl_FragColor = vec4(color, lit);
        return;
    }

    // Lava with stones: the stones of the texture stay, the lava (red in the texture) flows around them. Stone or lava
    // per texel, interpolated between the texels: smooth outlines instead of texel steps. (First, so the plates are
    // left out under the stones.)
    float cover = 0.0;
    float stone = 0.0;
    float stoneTh = 0.0;
#ifdef LAVA_STONES_CRUST
    // (distance to the ground, wandering with the noise)
    float stoneBorder = s;
#endif
    vec3 stoneColor = vec3(0.0);
    if(uStones > 0.5)
    {
        vec3 texColor;
        if(uStoneHdUv.x > 0.0)
        {
            // (fixed to the world like the HD ground, filtered by the mipmaps of the texture)
            vec4 hd = texture2D(uTexture, vec2(dot(uStoneHdUv.xy, vGround), dot(uStoneHdUv.zw, vGround)));
            stone = hd.a;
            texColor = hd.rgb;
        } else
        {
            vec2 tc2 = vTex / uTexel - 0.5;
            vec2 ti = floor(tc2);
            vec2 tf = tc2 - ti;
            vec3 c00 = texture2D(uTexture, (ti + vec2(0.5, 0.5)) * uTexel).rgb;
            vec3 c10 = texture2D(uTexture, (ti + vec2(1.5, 0.5)) * uTexel).rgb;
            vec3 c01 = texture2D(uTexture, (ti + vec2(0.5, 1.5)) * uTexel).rgb;
            vec3 c11 = texture2D(uTexture, (ti + vec2(1.5, 1.5)) * uTexel).rgb;
            vec4 st4 = vec4(c00.r - max(c00.g, c00.b), c10.r - max(c10.g, c10.b), c01.r - max(c01.g, c01.b),
                            c11.r - max(c11.g, c11.b));
            st4 = 1.0 - smoothstep(0.06, 0.2, st4);
            stone = mix(mix(st4.x, st4.y, tf.x), mix(st4.z, st4.w, tf.x), tf.y);
            texColor = mix(texture2D(uTexture, vTex).rgb, (c00 + c10 + c01 + c11) * 0.25, 0.4);
        }
        // Towards plain lava the stones get fewer (share of lava with stones around the corners), no straight cut
#ifdef LAVA_STONES_CRUST
        // (the share runs linearly over a triangle and the stones are flat on top: frayed by noise in the world, so
        // the stones end in an irregular line instead of being cut along a straight one)
        float stoneShare = vGeom.w + 0.2 * layer(1, vGround * 1.1 + vec2(17.0, 43.0))
                           + 0.14 * layer(1, vGround * 2.9 + vec2(2.0, 31.0));
        stoneTh = 0.5 + 0.6 * (1.0 - smoothstep(0.55, 0.95, stoneShare));
#else
        stoneTh = 0.5 + 0.6 * (1.0 - smoothstep(0.55, 0.95, vGeom.w));
#endif
        float saa = max(fwidth(stone), 0.02);
        cover = smoothstep(stoneTh - saa, stoneTh + saa, stone);
        // (next to the ground the texture itself goes on: no rim, no seam, the edges of the terrain stay as in the
        // original; the nodes on the border keep their stones)
#ifdef LAVA_STONES_CRUST
        // (the lava closes towards the ground over a band wandering with the noise, not along the straight lines of
        // the triangles)
        stoneBorder = s + borderWander(vGround);
        cover = max(cover, 1.0 - smoothstep(-foot, STONES_CLOSE + foot, stoneBorder));
#else
        cover = max(cover, 1.0 - smoothstep(-foot, foot, s));
#endif
        stoneColor = texColor * shade * uStoneTone;
    }
    // (the plates are left out only where the pixel is all stone)
    bool lavaShows = cover < 0.999;

    // Flow: the crust moves along the flow of its node (flow map with two phases a half cycle apart; the phase varies
    // with the still noise, so the crust does not reset everywhere at once)
    vec2 flow = vField.yz;
#ifdef LAVA_BASALT
    // (the phase varies with the large hot streams instead of the still noise: a phase changing over a short distance
    // shears the rock and the plates into streaks)
    float ph0 = fract(uFlow.x + 0.5 * vStream.x);
#else
    float ph0 = fract(uFlow.x + 0.6 * still);
#endif
    float ph1 = fract(ph0 + 0.5);
    // (each phase alone for most of its cycle, both only while one melts into the other: half the cost)
    float w0 = smoothstep(0.38, 0.62, 1.0 - abs(2.0 * ph0 - 1.0));
    // Hot streams drifting slowly (computed per corner); their derivative gives a slight wobble of the surface
    vec3 streamN = vStream;
    // The warp of the plates stays in place while they move through it: the plates deform slowly as they flow
    vec2 warp = 16.0 * stillN.yz + 0.35 * streamN.yz;
    vec2 g0 = vGround - flow * (ph0 - 0.5) * uFlow.y + warp;
    vec2 g1 = vGround - flow * (ph1 - 0.5) * uFlow.y + warp + vec2(113.0, 71.0);
#ifdef LAVA_BASALT
    // (the rock moves with the plates: looked up at the flowed positions, the two phases mixed like the cracks)
    // (both phases outside of branches: the mipmaps need the derivatives of the positions in uniform control flow)
    // (without the warp of the plates, which would whirl the rock into rings; the plates get a weaker one, their edges
    // stay straighter, as the plates of a crust break)
    vec2 drift0 = vGround - flow * (ph0 - 0.5) * uFlow.y;
    vec2 drift1 = vGround - flow * (ph1 - 0.5) * uFlow.y + vec2(113.0, 71.0);
    vec4 rk = mix(basaltRock(drift1 + vec2(29.0, 13.0)), basaltRock(drift0), w0);
    g0 = drift0 + BASALT_WARP * warp;
    g1 = drift1 + BASALT_WARP * warp;
    g0 += tear(g0);
    g1 += tear(g1);
#endif
    vec2 pl0 = vec2(0.0);
    vec2 pl1 = vec2(0.0);
    if(w0 > 0.0 && lavaShows)
        pl0 = plates(g0);
    if(w0 < 1.0 && lavaShows)
        pl1 = plates(g1);
    // (the distance fields of both phases are mixed, not the colors: the cracks melt from one pattern into the other)
    float edge = mix(pl1.x, pl0.x, w0);
    float plateId = w0 > 0.5 ? pl0.y : pl1.y;
    // Surface of the crust: a little bump per plate (no noise of its own, it would have to move with the plates)
    float fine = 1.2 * (plateId - 0.5) * smoothstep(0.0, 0.3, edge);

    // Distance into the lava from its visible edge in node spacings: the logical border (s) and, to round off the steps
    // of the triangles, the interpolated share of lava around the corners (tips of lava between ground get rim rock),
    // both broken into angular pieces (only near the border, the breaks cost). The edge wanders up to uRimLook.y nodes
    // further into the lava with the still noise, so the straight edges of the triangles do not show (never out of
    // the lava: the logical border stays). Lava with stones has no rim: its stones reach the ground as in the texture.
    float wander = uRimLook.y * clamp(0.5 + 0.6 * still + 0.4 * streamN.x, 0.0, 1.0);
    float rimFar = uRimReach + uRimLook.y + foot;
    // Rim from the ground: beyond the breaks "inside" goes on from the border with all of them at their
    // largest (faded in before) instead of jumping to far inside, since the rim rock is about as light as the ground and
    // a jump showed as a step in the crust. (The share of the corners is left out there: from 0.99 on it keeps
    // "inside" above the width of the cooling crust anyway.) The old rim keeps the jump (bit-exact).
    bool smoothRim = uStones < 0.5 && uRimSoft > 0.5;
    float breaksMax = uRimReach - uRim.x;
    float inside = smoothRim ? s - uRim.x - breaksMax - wander : 2.0;
    if(uStones < 0.5 && (s < rimFar || vField.w < 0.99))
    {
        // (a scale whose offset is smaller than about half a screen pixel is left out: zoomed out it does not show)
        float breaks = uRimBreaks[0].y * breakCell(vGround, uRimBreaks[0].x);
        if(uRimBreaks[1].y > 0.5 * foot)
            breaks += uRimBreaks[1].y * breakCell(vGround, uRimBreaks[1].x);
        if(uRimBreaks[2].y > 0.5 * foot)
            breaks += uRimBreaks[2].y * breakCell(vGround, uRimBreaks[2].x);
        if(smoothRim)
            breaks = mix(breaks, breaksMax, smoothstep(rimFar - 0.1, rimFar, s));
        // (soft border: the lava share of the corners runs linearly over a triangle, so its iso-lines are straight
        // glowing edges inside the lava: frayed by noise in the world, about +-0.2 of the share)
        float shareFray = uRimSoft > 0.5
                              ? 0.16 * (layer(1, vGround * 1.1 + vec2(17.0, 43.0)) + 0.7 * layer(1, vGround * 2.9 + vec2(2.0, 31.0)))
                              : 0.0;
        inside = min(s - uRim.x - breaks - wander, (vField.w - 0.53 + shareFray) * 1.75 - breaks - wander + 0.05 * still);
    }
    // Frayed edge: the molten edge wanders with fine noise in the world on top of the angular breaks (the
    // breaks are larger with the soft border, see getRimReach), so neither the lip nor the cooled crust follows the
    // polygon (noise layers have a mean around 0 and reach about +-1)
    if(smoothRim)
        inside -= 0.02 * (1.6 + layer(1, vGround * 1.9 + vec2(13.0, 5.0)) + 0.6 * layer(1, vGround * 4.3 + vec2(3.0, 41.0)));
    // (soft border: a coarser wander of the molten edge on top, pieces of cooled rock and tongues of lava)
    if(uRimSoft > 0.5)
        inside -= 0.03 * (1.2 + layer(1, vGround * 0.7 + vec2(41.0, 17.0)) + 0.5 * layer(1, vGround * 1.5 + vec2(9.0, 23.0)));
    // AA width of the rim: one AA pixel (foot) let the lip and the cooled crust collapse into a 2-3 px bright fringe
    // (measured on captured frames), so at least 3 screen pixels, wider at
    // the rounded corners, where the interpolated lava share of the corners (vField.w) compresses a lot of geometry
    // into a narrow band of "inside". (Its derivative, not the one of "inside" itself: "inside" jumps between
    // triangles with and without a border nearby, which gave light lines along the triangle edges inside the lava.)
    float insideAA = min(max(3.0 * foot, 1.75 * fwidth(vField.w)), 12.0 * foot);

    // Temperature: hotter towards the middle of the lava, hot streams drifting slowly, the pulse. Far out on wide lava
    // (uRimLook.z: from about 2 nodes off the rim on, like the deep water) the lava is redder, with less crust.
    float depth = vField.x;
    float far = uRimLook.z * smoothstep(1.8, 4.2, depth);
    float stream = streamN.x + 0.3 * still;
    float t = heat + 0.2 * smoothstep(0.2, 2.5, depth) * (1.0 - far) - 0.1 + 0.45 * stream + uProfile.w * (pulse - 0.5);
    t = mix(t, 0.42 + 0.25 * stream + uProfile.w * (pulse - 0.5), 0.6 * far);
#ifdef LAVA_STONES_CRUST
    // (lava with stones lies at the edge of the lava, where the crust is thick: a little warmer between the stones, so
    // its cracks still read as lava, and cooler again towards the ground, where its crust closes; faded in with the
    // share of lava with stones, plain lava stays as it is)
    if(uStones > 0.5)
    {
        float stoneArea = smoothstep(0.55, 0.95, vGeom.w);
        t += stoneArea * STONES_WARM * (1.0 - smoothstep(0.3, 0.8, t)) * smoothstep(0.2, 0.7, stoneBorder);
        t -= stoneArea * STONES_COOL * (1.0 - smoothstep(0.0, 0.5, stoneBorder));
    }
#endif
    // Thickness of the crust: thin where hot. Thick crust has hairline cracks, thin crust wide glowing channels, where
    // it is hottest the plates melt into pools of molten rock with a few floating pieces (hot lava as in the
    // greenland: the crust breaks up into floes).
    // The lava cools at its edge: the crust closes towards the rim.
    // (over half a node: no wider, since triangles without a border at their corners, at least 0.87 nodes off it, skip
    // the distance, and "inside" would jump there while the crust still cools)
    float coolWidth = 0.5;
    float cool = 1.0 - smoothstep(0.0, coolWidth, inside);
    float thickRaw = crust + 0.55 - 1.1 * t + 0.2 * (plateId - 0.5) + 0.9 * cool - 0.55 * far;
    float thick = clamp(thickRaw, 0.0, 1.0);
    float pool = smoothstep(-0.15, 0.25, -thickRaw);
    float width = mix(0.34, 0.012, smoothstep(0.0, 1.0, thick)) + 0.8 * pool;
    float aa = max(fwidth(edge), 0.004);
    float molten = 1.0 - smoothstep(width - aa, width + aa, edge);
    float tc = t + 0.4 * (1.0 - clamp(edge / max(width, 0.001), 0.0, 1.0)) - 0.12;
#ifdef LAVA_BASALT
    // Molten surface: darker skins cool on it and drift with it, the cracks hottest in their middle and uneven along
    // them
    // (a film of cooler skin in the cells of the small cracks, torn open along them, more where the lava is cooler)
    float film = smoothstep(0.3, 0.75, rk.w) * (0.4 + 0.4 * thick) * (1.0 - 0.5 * pool)
                 * smoothstep(0.15, 0.6, edge / max(width, 0.001));
    float skinB = smoothstep(0.15, 0.7, rk.x) * (1.0 - 0.6 * pool);
    tc += 0.1 * rk.x - 0.25 * skinB - 0.4 * film;
#endif
    vec3 hot = glowColor(tc) * glow * glowShade * uBright.y;
    // Rim, one branch for both looks (as far as the crust cools: one branch is cheaper than two, and the rim rock has
    // no step in color where the crust still shows it). From the ground (soft border): the mean color of the
    // ground next to the corners (carried into the lava), scorched as the seam at the border, without ground nearby
    // (only lava and water) the ash of the landscape; up to the molten lava the scorched ground goes on (continuous
    // with the seam at the logical border), a narrow glowing lip at the molten lava, a few embers. Gate and blend use
    // insideAA (>= 3 AA pixels, wider at the rounded corners), so the fade is never narrower on screen than at a
    // straight edge. The old rim (lava_rim 0, the previous look): charred crust and ash over one AA pixel.
    vec3 rimRock = ashColor;
    vec3 rim = vec3(0.0);
    bool fromGround = uRimSoft > 0.5;
    float rimAA = fromGround ? insideAA : foot;
    if(inside < max(coolWidth, rimAA))
    {
        float grain = layer(1, vGround + vec2(71.0, 29.0));
        vec3 ember = glowColor(heat * 0.8 + 0.2) * glow * glowShade * embers(vGround, uPulse * 3.0);
        if(fromGround)
        {
            vec3 ground = ashColor;
            if(vGroundColor.a > 0.01)
            {
                vec3 known = vGroundColor.rgb / vGroundColor.a;
                rimRock = known * searFactor(grain);
                ground = known * scorch(0.0, 1.0, grain, warmBase, heat);
                if(uRimSoft > 0.5)
                {
                    // The same wandering scorch as on the ground side: continuous over the border, no step in color
                    float dB = max(-s + borderWander(vGround), 0.0);
                    float widthB = seamWidth * (0.65 + 0.45 * still + 0.2 * grain);
                    rimRock = known * scorch(dB, widthB, grain, 0.0, heat);
                    ground = known * scorch(dB, widthB, grain, warmBase * exp(-dB / max(0.15 * seamWidth, 2.0 * foot)), heat);
                }
            }
            float lipWidth = max(uSear.w * seamWide, 2.0 * insideAA);
            float lipBreak = 1.0;
            if(smoothRim)
            {
                // Frayed lip: glowing pieces and gaps along the edge, wider and narrower with the noise, and the rock
                // between border and lava as grainy as the ground (and a little darker the further in)
                float n1 = layer(1, vGround * 0.45 + vec2(29.0, 7.0));
                float n2 = layer(1, vGround * 1.3 + vec2(5.0, 17.0));
                lipBreak = 0.2 + 0.8 * smoothstep(-0.25, 0.35, n1 + 0.3 * n2);
                lipWidth *= 0.8 + 0.5 * clamp(n2 + 0.5, 0.0, 1.0);
                float depthBurn = mix(1.0, 0.9, smoothstep(0.03, 0.4, s));
                float fine = 1.0 + 0.25 * layer(1, vGround * 1.7 + vec2(61.0, 3.0)) + 0.15 * layer(1, vGround * 4.1);
                // (a little darker right at the border, where the mean color of the ground is lighter than the ground
                // itself next to the scorch)
                depthBurn *= mix(0.9, 1.0, smoothstep(0.0, 0.3, s));
                ground *= depthBurn * fine;
                rimRock *= depthBurn * fine;
            }
            rim = ground * shade;
            if(uRimSoft > 0.5)
            {
                // Wide soft lip: the glow fades out over several AA pixels towards the border, and wanders with the noise
                lipWidth *= 1.8;
                lipBreak *= smoothstep(-0.1, 0.25, s + borderWander(vGround));
            }
            rim += glowColor(heat * 0.6 + 0.2) * glow * glowShade * uBright.y * 0.6 * lipBreak
                   * exp(min(inside, 0.0) / lipWidth);
            rim += ember * 0.5;
        } else
        {
            // (old rim: ash at the logical border, where the seam on the ground goes on, into cooled crust towards the
            // lava: no band of ash along the lava)
            rim = mix(ashColor, CRUST * uBright.x, smoothstep(0.0, 0.1 + uRimLook.y, s)) * (1.0 + 0.3 * grain) * shade;
            rim += ember * 0.8;
        }
    }

#ifdef LAVA_BASALT
    // Crust of basalt: plates raised a little with broken edges, rough rock (rough clinker where the crust is thick and
    // old, smooth glassy ropes where it is thin and young), small cracks; the relief lit by the sun with a sheen on the
    // young crust. The glow bleeds from the cracks into the crust, redder the further out.
    float young = 1.0 - smoothstep(0.15, 0.85, thick);
    float plateTop = smoothstep(0.0, 0.1, edge - width);
    float smallCrack = (1.0 - smoothstep(0.04, 0.12, rk.w)) * plateTop;
    // (the edges of the plates from the smooth distance field, the rock from the derivative in the texture)
    vec2 dGround = vec2(dFdx(vGround.x), dFdy(vGround.y));
    dGround = sign(dGround) * max(abs(dGround), vec2(1e-4));
    vec2 slopeB = vec2(dFdx(plateTop), dFdy(plateTop)) / dGround * 1.8 + rk.yz * mix(1.0, 0.5, young);
    vec3 nB = normalize(vec3(-slopeB.x, -slopeB.y, 1.0));
    vec3 sunB = normalize(SUN_LIGHT);
    float lightB = 0.35 + 1.0 * max(dot(nB, sunB), 0.0);
    float sheen = pow(max(dot(nB, normalize(sunB + VIEW)), 0.0), 24.0) * (0.05 + 0.25 * young);
    float grainB = clamp(0.5 + rk.x * 0.3, 0.0, 1.0);
    vec3 basalt = BASALT * uBright.x * (0.75 + 0.4 * grainB + 0.25 * (plateId - 0.5));
#ifdef LAVA_STONES_CRUST
    // (warmer and less blue like the scorched rock of the rim, as light as it)
    basalt *= uSear.rgb * (3.0 * CRUST_RIM_BRIGHT / (uSear.r + uSear.g + uSear.b));
#endif
    basalt = mix(basalt, BASALT_RUST * uBright.x, 0.25 * smoothstep(0.6, 0.9, plateId) * thick);
    vec3 rock = mix(basalt, rimRock * (0.8 + 0.4 * grainB), cool) * lightB * shade * (1.0 - 0.5 * smallCrack);
    rock += BASALT_SHEEN * sheen * shade * (1.0 - cool);
    float outB = max(edge - width, 0.0);
    float bleed = exp(-outB / (0.03 + 0.04 * grainB)) * (0.4 + 0.8 * grainB) * (1.0 - 0.55 * thick);
    rock += glowColor(t * 0.8 - 0.25 * smoothstep(0.0, 0.12, outB)) * glow * glowShade * uBright.y * 0.75 * bleed;
    rock += glowColor(t * 0.55) * glow * glowShade * uBright.y * smallCrack * 0.6 * young * young;
    rock += glowColor(t * 0.5) * glow * glowShade * uBright.y * (0.1 * young * young * young + 0.3 * pool);
#else
    // Crust: dark rock, plates a little raised and bumpy (light from the front left), warm near the glowing cracks
    float h = smoothstep(0.0, 0.25, edge - width);
    vec2 slope = vec2(dFdx(h), dFdy(h)) * 2.5 + 0.35 * vec2(dFdx(fine), dFdy(fine));
    vec3 n = normalize(vec3(-slope.x, slope.y, 1.0));
    float light = 0.72 + 0.55 * max(dot(n, normalize(SUN_LIGHT)), 0.0);
    // (towards the edge the crust turns into the charred rock of the rim and the ground)
    vec3 rock = mix(CRUST * uBright.x * (0.75 + 0.5 * plateId + 0.35 * fine), rimRock * (1.0 + 0.3 * fine), cool)
                * light * shade;
    rock += glowColor(t * 0.75) * glow * glowShade * uBright.y * 0.6 * exp(-max(edge - width, 0.0) / 0.06)
            * (1.0 - 0.6 * thick);
    // (thin crust glows through a little)
    rock += glowColor(t * 0.5) * glow * glowShade * uBright.y * (0.22 * (1.0 - thick) * (1.0 - thick) + 0.3 * pool);
#endif
    vec3 lava = mix(rock, hot, molten);

    // Rim: cooled, charred rock between the logical border and the lava, glowing a little towards the lava, embers
    vec3 color = lava;
    if(inside < rimAA)
        color = mix(rim, lava, smoothstep(-rimAA, rimAA, inside));

    if(uStones > 0.5)
    {
        // Charred, glowing seam around each stone; the narrow lava between the stones is hot and molten (the stones
        // hold no crust), with a few dark skins
        float seam = 1.0 - smoothstep(stoneTh, stoneTh + 0.3, stone);
        float seamGlow = 0.6;
#ifdef LAVA_STONES_MELT
        // (skins drift close to some stones: the gap of molten lava around them is narrower or wider with the noise,
        // and so is the glow on their edge)
        float gapReach = 0.08 + 0.3 * clamp(0.5 + 0.6 * rk.x, 0.0, 1.0);
        seamGlow *= smoothstep(0.08, 0.3, gapReach);
#endif
#ifdef LAVA_STONES_CRUST
        // (the edge of a stone glows where a crack of the crust runs into it, and stays dark against the crust)
        seamGlow *= 0.15 + 0.85 * molten;
#endif
#ifdef LAVA_STONES_OWN
        stoneColor *= STONE_GROUND_TONE;
#endif
        stoneColor = mix(stoneColor, CHAR * uBright.x * shade + glowColor(heat * 0.7 + 0.1) * glow * glowShade
                                                                  * uBright.y * seamGlow * seam,
                         0.85 * seam);
#if defined(LAVA_STONES_CRUST)
        // The stones lie in the lava as it is everywhere else: its crust, cracks and glow go on between them in the
        // same pattern fixed to the world, so lava with stones meets plain lava without a seam
        vec3 between = color;
#elif defined(LAVA_STONES_MELT)
        // The stones are the cobbles of the ground broken up: no plates of the crust between them (a second pattern of
        // plates under the stones), only melt with skins drifting on it. Close to a stone the lava is still molten.
        float gap = smoothstep(stoneTh - gapReach, stoneTh, stone);
        // Skins drifting with the lava, shaped by the coarse relief (large outlines, frayed a little by the fine one)
        float coarse = mix(detailAt(drift1 + vec2(29.0, 13.0), 0.5).x, detailAt(drift0, 0.5).x, w0) + 0.25 * rk.x;
        float tearLine = 0.0;
        float skinCover = smoothstep(0.18, 0.3, coarse + 0.15 * rk.x) * (1.0 - 0.6 * pool);
        skinCover *= 1.0 - gap;
        // Skin: black glassy rock, wrinkled by the fine relief, with a sheen; darker than the matte stones and dull red
        // where it is thin
        vec3 nS = normalize(vec3(-1.8 * rk.y, -1.8 * rk.z, 1.0));
        float lightS = 0.35 + 1.0 * max(dot(nS, normalize(SUN_LIGHT)), 0.0);
        float sheenS = pow(max(dot(nS, normalize(normalize(SUN_LIGHT) + VIEW)), 0.0), 24.0) * 0.25;
        float grainS = clamp(0.5 + rk.x * 0.3, 0.0, 1.0);
        vec3 skinRock = (BASALT * uBright.x * 0.85 * (0.7 + 0.6 * grainS) * lightS + BASALT_SHEEN * sheenS) * shade;
        skinRock += glowColor(t * 0.6) * glow * glowShade * uBright.y * 0.6 * (1.0 - smoothstep(0.2, 0.8, skinCover));
        vec3 melt = glowColor(t + 0.1 + 0.15 * gap + 0.1 * tearLine - 0.25 * film) * glow * glowShade * uBright.y;
        vec3 between = mix(color, mix(melt, skinRock, skinCover), smoothstep(0.55, 0.95, vGeom.w));
#else
        float skin = smoothstep(0.1, 0.3, edge) * 0.5;
#ifdef LAVA_BASALT
        // (the skins and the film of the molten lava also between the stones)
        skin = max(skin, 0.6 * smoothstep(0.3, 0.75, rk.w) + 0.3 * skinB);
#endif
        vec3 between = mix(color, glowColor(t + 0.12 - 0.3 * skin) * glow * glowShade * uBright.y,
                           smoothstep(0.55, 0.95, vGeom.w) * (0.35 + 0.5 * smoothstep(0.05, 0.4, stone)));
#endif
        color = mix(between, stoneColor, cover);
    }
    gl_FragColor = vec4(color, 1.0);
}
