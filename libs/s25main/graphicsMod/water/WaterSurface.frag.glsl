// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// Water surface: waves from 6 layers of gradient noise in ground coordinates (world pixels, y unfolded), each on a
// differently rotated lattice (graphicsMod/WorldNoise) and slightly warped, so no grid or axis shows;
// light from the front left as the shadows of the original graphics, colors from the original water texture.
// Core of the family water: the building blocks are files of their own (water/<part>.glsl), included at the
// docking points below in the order of the core and compiled in only where their part is on (WATER_<PART> 1, a
// program per combination, waterSurface::Part). Without a variant (benchmarks) every part is in.
#ifndef WATER_VARIANT
#define WATER_WAVES 1
#define WATER_SEA 1
#define WATER_SURF 1
#define WATER_SWAMP 1
#define WATER_MUD 1
#define WATER_RIVER 1
#define WATER_WAKE 1
#define WATER_FLOES 1
#define WATER_SNOW 1
#define WATER_NATURAL 1
#endif
// Docking points of the parts: while the core includes their files, WATER_AT names the point (the order
// is the core's, a part cannot change it)
#define WATER_AT_DECL 1
#define WATER_AT_VIEW 2
#define WATER_AT_OPEN 3
#define WATER_AT_FIELD 4
#define WATER_AT_SHARE 5
#define WATER_AT_EDGE_KIND 6
#define WATER_AT_EDGE_LINE 7
#define WATER_AT_EDGE_ALPHA 8
#define WATER_AT_EDGE_SWASH 9
#define WATER_AT_EDGE_FILM 10
#define WATER_AT_MUD 11
#define WATER_AT_FLOW 12
#define WATER_AT_FLOW_SHIFT 13
#define WATER_AT_RIPPLES 14
#define WATER_AT_NORMAL 15
#define WATER_AT_COLOR 16
#define WATER_AT_LIGHT 17
#define WATER_AT_CRESTS 18
#define WATER_AT_FOAM 19
#define WATER_AT_EDGE_FOAM 20
#define WATER_AT_EDGE_SWASH_PASS 21
#define WATER_AT_SHADE 22
uniform vec2 uPeriod;
uniform vec2 uBase[6];
uniform vec2 uRot[6];
uniform vec2 uShift[6];
uniform vec3 uColor;
uniform float uShadeScale;
// Style of the water: 0 first version, 0.5 somewhat darker, 1 clearly darker and muted
uniform float uDark;
// Depth: 0 open water darker only as far as dark figures keep their contrast, 1 dark (small lakes too, deep sea)
uniform float uDepth;
// Coast: phase (0..1) of the surge carrying waves and foam towards the shore and back
uniform float uFlowPhase;
uniform float uWaveHeight;
uniform float uFoam;
// 1: the texture on unit 0 shows ice floes on water (winter): the floes stay from it, the water between them is drawn
uniform float uFloes;
// 1: water layer of the coast (ShoreEdgeVertex): vEdge = (weight, sum of the weights up to it, two barycentric
// coordinates), vKeep = (keep in the middle -1..1, share of ice around, packed edges: waterSurface::packShoreEdges,
// share of sand around)
uniform float uEdge;
// How the water meets the shore per kind of shore (sand, land, ice; waterSurface::CoastProfile): (line, run, amp,
// soft), (wet, wetDark, film, scatter), (bank, lip, foam, broken)
uniform vec4 uCoast[9];
// Edge of ice (waterSurface::ICE_EDGE_BIAS, ICE_NODE_RADIUS) and its breaks (cell size in ground pixels, offset)
uniform vec2 uIceEdge;
uniform vec2 uIceBreaks[3];
uniform vec3 uSwampShallow;
uniform vec2 uSwampShift[6];
// Surf and open sea of the greenland (waterSurface::SURF_STAGES): (surf, spray, ripple, color), 0 = as before.
// vSurf: sand of the nearest shore, open water in front (ShoreDistance::getNodeSurf), position on the ground plane in
// node spacings. The surf distance (nodes from the shore, negative on land) comes from the texture uSurfTexture
// (ShoreDistance::getSurfTexture, uSurfTextureSize texels), filtered with a cubic B-spline: smooth, independent of the
// triangles
uniform vec4 uSurf;
// Colors of the open sea (uSurf.w; waterSurface::getSeaColors per landscape): at the shore, far out, the shallows in
// front of a beach
uniform vec3 uSeaColor[3];
varying vec4 vSurf;
uniform sampler2D uSurfTexture;
uniform vec2 uSurfTextureSize;
// Flow of the rivers (graphicsMod::riverFlow): (no surf where the water flows, data view), 0 = as before. The field is
// the texture uRiverTexture (riverFlow::Field::getTexture: direction times strength on red and green, the strength on
// blue, on alpha half how narrow calm water is and 0.5 + half how wild flowing water is), RIVER_TEXELS per node spacing, filtered linearly by the hardware
uniform vec2 uRiver;
// Look of the flowing water (water_river 2, 3; riverFlow::getLevel): (waves flow along the river 0/1, whitewater where it
// runs steep, streaks of foam along the banks, phase 0..1 of the flow cycle), 0 = as before
uniform vec4 uRiverFlow;
uniform sampler2D uTexture;
varying vec4 vEdge;
varying vec4 vKeep;
// Border of the water at the corners (bits per direction from the corner, triangleBorder::getRays), cell: 1 for the
// second triangle of a node (corners node, south east, east) plus 2 for water
varying vec4 vGeom;
varying vec2 vGround;
varying float vShade;
varying float vShore;
// Direction to the nearest shore on the ground plane (about unit length near the shore, short in the middle of a channel)
varying vec2 vFlow;
// Distance to the nearest land or beach shore (as vShore, but ice does not count: water goes on under it)
varying float vLand;
varying vec2 vTex;

#include "core/glsl/sun.glsl"
const vec3 VIEW = vec3(0.0, 0.62, 0.78);
// Wave height per cell size: equal slopes on all scales
const float STEEPNESS = 0.038;
// Nodes per unit of the shore distance (ShoreDistance::UNIT_DISTANCE)
const float UNIT_NODES = 8.0;
// Warp of the wave layers in ground pixels (breaks up regular shapes of the noise)
const float WARP_PX = 18.0;
// Coast: reach of the surge in nodes from the shore (full, gone; waterSurface::COAST_FULL_NODES, COAST_NODES)
const float COAST_FULL = 0.25;
const float COAST_END = 0.9;
// Coast: ground pixels waves and foam surge towards the shore and back (at unit flow, waterSurface::SURGE_PX)
const float SURGE_PX = 9.0;
// Coast: cycles of the phase of the surge per unit of the still noise (neighbouring stretches of the shore surge at
// different times)
const float SURGE_SPREAD = 0.4;
// Coast: foam lines per node of shore distance
const float FOAM_RINGS = 2.5;
// Ground pixels per node spacing (about: 56 across, 28 * GROUND_Y_SCALE down)
const float NODE_PX = 52.0;
const float SWASH_FILM = 0.07;
// Ice shore (winter): calm strip in nodes without waves and foam, waves back in full over the next ICE_CALM_FADE nodes
// (waterSurface::ICE_CALM_NODES, ICE_CALM_FADE_NODES)
const float ICE_CALM = 0.05;
const float ICE_CALM_FADE = 0.08;




#if WATER_NATURAL
// water_natural (water/natural.glsl): slope of the large wave layers and of the fine chop added to the fine ones (sea),
// share of the large and of the fine layers left on calm water (calm), set before the layers are computed; (1, 0, 1, 1)
// as before
vec4 naturalSlope = vec4(1.0, 0.0, 1.0, 1.0);
#endif
// Wave layers at p, drifting with the sea (drift 1) or not (0), weighted by w into grad, swell and detail; waves of the
// given height, drifting as the water (swampSet 0) or as the swamp (1)
void waveLayers(vec2 p, float drift, float footprint, float w, float height, float swampSet, inout vec2 grad,
                inout float swell, inout float detail)
{
    for(int k = 0; k < 6; k++)
    {
        vec2 perPx = uBase[k] / uPeriod;
        float cellPx = length(uRot[k]) / perPx.x;
        float fade = 1.0 - smoothstep(0.15, 0.45, footprint / cellPx);
        // Layers finer than a few screen pixels are not computed (zoomed out; swell and detail never are)
        if(fade <= 0.0)
            continue;
        vec2 shift = swampSet > 0.5 ? uSwampShift[k] : uShift[k];
        vec3 n = worldNoise(p * perPx + drift * shift, uBase[k], uRot[k]);
        float steep = 1.0 + 0.2 * float(k);
#if WATER_NATURAL
        // (the large folds weaker, the fine layers steeper by the chop: as an own layer of the same size would add)
        if(swampSet < 0.5)
            steep = k < 3 ? steep * naturalSlope.x * naturalSlope.z
                          : sqrt(steep * steep * naturalSlope.x * naturalSlope.x + naturalSlope.y * naturalSlope.y)
                              * naturalSlope.w;
#endif
        grad += w * height * STEEPNESS * steep * cellPx * fade * n.yz * perPx;
        if(k == 1)
            swell += w * n.x;
        if(k == 3)
            detail += w * n.x;
    }
}







#include "water/foam.glsl"
#include "water/shoreDistance.glsl"
#define WATER_AT WATER_AT_DECL
#include "water/waves.glsl"
#include "water/sea.glsl"
#include "water/surf.glsl"
#include "water/swamp.glsl"
#include "water/mud.glsl"
#include "water/river.glsl"
#include "water/wake.glsl"
#include "water/floes.glsl"
#include "water/snowShore.glsl"
#include "water/natural.glsl"
#undef WATER_AT

void main()
{
    // Negative shore distance: edge between two water terrains, the surface continues below
    if(vShore < -0.5)
        discard;
#define WATER_AT WATER_AT_VIEW
#include "water/river.glsl"
#include "water/mud.glsl"
#undef WATER_AT
    // Coverage of the original texture (edges of the water over land blend in with it)
    float alpha = texture2D(uTexture, vTex).a;
    // Edge of the water on the land: see below, after the noise
    // Ground pixels per screen pixel: fade out wave layers finer than a few screen pixels (zoomed out)
    float footprint = max(length(fwidth(vGround)), 1e-3);
    // Noise fixed to the world (does not move with the waves): breaks up the lines of equal depth, bends the crests
    // and warps the wave layers
    // (lattices of the two coarsest wave layers, mirrored: other angles than the waves)
    float stillA = worldNoise(vGround * uBase[0] / uPeriod, uBase[0], uRot[0].yx).x;
    float stillB = worldNoise(vGround * uBase[1] / uPeriod + vec2(17.0, 5.0), uBase[1], uRot[1].yx).x;
    float still = 0.7 * stillA + 0.3 * stillB;
    vec2 warped = vGround + WARP_PX * vec2(stillA, stillB);
    // Surf distance (water_surf): nodes from the shore, smooth across the triangle edges (see uSurfTexture), and its
    // gradient on the ground plane (nodes per node spacing) from the derivatives on the screen
    float surfD = 0.0;
    // (also for the streaks of foam along the banks of the rivers, water_river 2, 3)
    if(uSurf.x > 0.0 || uRiverFlow.z > 0.0)
        surfD = surfDistance(vSurf.zw);
    float surfDW = fwidth(surfD);
    vec2 posDx = dFdx(vSurf.zw), posDy = dFdy(vSurf.zw);
    float surfDet = posDx.x * posDy.y - posDx.y * posDy.x;
    vec2 surfGrad = abs(surfDet) > 1e-12 ? vec2(dFdx(surfD) * posDy.y - posDx.y * dFdy(surfD),
                                               posDx.x * dFdy(surfD) - dFdx(surfD) * posDy.x) / surfDet : vec2(0.0);
    // Rocky shore (water_surf_rock): the rock of the nearest shore, and the burst of white water where a breaker hits
    // the rock, once per cycle with the surge: it shoots up the screen from the water line over the water behind a
    // rock that faces away and falls back, on the land it stays at the foot of the rock; along the line a band of white
    // water in any direction
    float rock = 0.0;
    float rockHit = 0.0;
    float rockBurst = 0.0;
    // (rocks break the waves even in a sheltered bay: the strength of the surf there at least ROCK_OPEN)
    // (water_river: no surf where the water flows, the more the stronger)
    float surfOpen = vSurf.y;
    // (the phase of the surge of this coast: uFlowPhase, slower at calm inland water, water/natural.glsl)
    float coastPhase = uFlowPhase;
    // (how open the water is for its waves: 1, in the winter less in ponds and small lakes, see water/surf.glsl)
    float openWater = 1.0;
    float riverCalm = 0.0;
#define WATER_AT WATER_AT_OPEN
#include "water/surf.glsl"
#include "water/natural.glsl"
#undef WATER_AT
#define WATER_AT WATER_AT_FIELD
#include "water/river.glsl"
#include "water/surf.glsl"
#undef WATER_AT
    // Swamp: its share of the water, where swamp and open water meet the border meanders with the still noise (it is
    // one surface, only the color and the motion change)
    float swamp = 0.0;
#define WATER_AT WATER_AT_SHARE
#include "water/swamp.glsl"
#include "water/floes.glsl"
#undef WATER_AT
    // Edge of the water on a land triangle: the water line meanders with the still noise and runs up and back with the
    // surge (the same phase as the coast below); above the highest line a wet band stays. How depends on the kind of
    // shore (sand, land, ice), mixed by the shares around the nodes.
    float edgeV = 0.0;
    float edgeLine = 0.0;
    float edgeD = 0.0;
    float edgeWet = 0.0;
    float surgeUp = 0.0;
    float fleck = 0.0;
    float bank = 0.0;
    float rim = 0.0;
    // (water_mud_bank: coverage of the bank of the sunken mud on the land)
    float mudBankCover = 0.0;
    float shallowFront = 0.0;
    float swashAmount = 0.0;
    float swashA = 0.0;
    float swashFoam = 0.0;
    float swashCarpet = 0.0;
    float swashWet = 0.0;
    float swashDepth = 0.0;
    // (water_surf: the phase of the crest the sheet of the swash carries on the beach and the index of that crest,
    // below 0 where the crest is the one at the fragment)
    float swashCrestQ = -1.0;
    float swashCrestN = 0.0;
    float edgeFine = 0.0;
    vec4 coastA = vec4(0.0);
    vec4 coastB = vec4(0.0);
    vec4 coastC = vec4(0.0);
    if(uEdge > 0.5)
    {
        float edgeIce = vKeep.y;
        vec3 kind = vec3(vKeep.w * (1.0 - edgeIce), (1.0 - vKeep.w) * (1.0 - edgeIce), edgeIce);
        coastA = kind.x * uCoast[0] + kind.y * uCoast[3] + kind.z * uCoast[6];
        coastB = kind.x * uCoast[1] + kind.y * uCoast[4] + kind.z * uCoast[7];
        coastC = kind.x * uCoast[2] + kind.y * uCoast[5] + kind.z * uCoast[8];
#define WATER_AT WATER_AT_EDGE_KIND
#include "water/swamp.glsl"
#include "water/snowShore.glsl"
#undef WATER_AT
        float middle = 27.0 * vEdge.z * vEdge.w * max(1.0 - vEdge.z - vEdge.w, 0.0);
        float fine = worldNoise(vGround * uBase[2] / uPeriod + vec2(3.0, 11.0), uBase[2], uRot[2].yx).x;
        edgeFine = fine;
        float meander = 0.55 * stillA + 0.2 * stillB + 0.25 * fine;
        float f10 = 0.0;
        float scattered = meander;
        if(coastB.w > 0.0)
        {
            // Scattered on several scales: bays (the coarse layers), smaller bulges, and narrow spits of sand along the
            // zero lines of another layer; all fixed to the world, on rotated lattices (no node grid shows)
            float f20 = worldNoise(vGround * uBase[3] / uPeriod + vec2(7.0, 2.0), uBase[3], uRot[3].yx).x;
            float r41 = worldNoise(vGround * uBase[2] / uPeriod + vec2(19.0, 29.0), uBase[2], uRot[2]).x;
            float spit = pow(max(1.0 - 2.5 * abs(r41 + 0.25 * f20), 0.0), 3.0);
            scattered = 0.42 * stillA + 0.15 * stillB + 0.2 * fine + 0.23 * f20;
            // (more contrast: the sum of the layers keeps close to 0 otherwise)
            scattered = clamp(sign(scattered) * pow(min(abs(scattered) * 1.3, 1.0), 0.7) - 0.6 * spit + 0.1, -1.0, 1.0);
            f10 = worldNoise(vGround * uBase[4] / uPeriod + vec2(5.0, 13.0), uBase[4], uRot[4].yx).x;
        }
        float share = vEdge.y > 1e-4 ? vEdge.x / vEdge.y : 1.0;
        // Middle of the edges between two water (land) triangles stays water (land): 4 b_j b_k is 1 in the middle of the
        // edge opposite corner i and 0 on the other edges, so both triangles at an edge agree
        vec3 b = vec3(vEdge.z, vEdge.w, max(1.0 - vEdge.z - vEdge.w, 0.0));
        float code = floor(vKeep.z + 0.5);
        vec3 e = vec3(mod(code, 3.0), mod(floor(code / 3.0), 3.0), floor(code / 9.0)) - 1.0;
        e *= mix(vec3(EDGE_INNER_LAND), vec3(EDGE_INNER_WATER), step(0.0, e));
        float inner = 4.0 * (e.x * b.y * b.z + e.y * b.x * b.z + e.z * b.x * b.y);
        float base = share + EDGE_KEEP * vKeep.x * middle + inner;
        // (scattered only close to the smooth line: bays and spits stay attached to the shore, no loose flecks of sand
        // in the water or of water on the land)
        float near = 1.0 - smoothstep(0.04, 0.1, abs(base + coastA.z * meander - coastA.x + 0.5 * coastA.y));
        float wiggle = coastA.z * mix(meander, scattered, coastB.w * near);
        edgeV = base + wiggle;
        // Edge of ice: along the border of the water triangles on its water side (what is ice stays ice, figures on
        // the nodes of the border stand on ice), broken into angular pieces on three scales (finer ones fade out when
        // zoomed out) instead of the smooth line of the shares
        float broken = dot(kind, vec3(uCoast[2].w, uCoast[5].w, uCoast[8].w));
        if(broken > 0.0)
        {
            float jag = uIceEdge.x;
            for(int k = 0; k < 3; k++)
                jag += uIceBreaks[k].y * (1.0 - smoothstep(0.25, 0.5, footprint / uIceBreaks[k].x))
                       * breakCell(vGround, uIceBreaks[k].x);
            edgeV = mix(edgeV, 0.5 + 0.5 * (shoreSignedDistance(b) - jag), broken);
        }
        float phase = 6.2831853 * (coastPhase + SURGE_SPREAD * (stillA + 0.5 * stillB));
        surgeUp = 0.5 + 0.5 * sin(phase);
        edgeLine = coastA.x - coastA.y * surgeUp;
        edgeD = edgeV - edgeLine;
        // (at least what a screen pixel covers: a hard edge stays smooth, no steps)
        float soft = max(coastA.w, 0.7 * fwidth(edgeV));
#define WATER_AT WATER_AT_EDGE_LINE
#include "water/natural.glsl"
#include "water/surf.glsl"
#undef WATER_AT
        alpha = smoothstep(-soft, soft, edgeD);
#define WATER_AT WATER_AT_EDGE_ALPHA
#include "water/mud.glsl"
#undef WATER_AT
#define WATER_AT WATER_AT_EDGE_SWASH
#include "water/surf.glsl"
#include "water/natural.glsl"
#undef WATER_AT
        // Flat beach: thin, clear water at the front over the sand, its width broken up (flat spots); wider and
        // clearer with the swash (no hard edge where the water meets the sand)
        float film = coastB.z + SWASH_FILM * clamp(swashAmount, 0.0, 1.0) * kind.x;
        if(film > 0.0)
        {
            // (the width stays positive: smoothstep with a negative width let the ground show through far out in
            // the water, loose flecks of sand)
            shallowFront = 1.0 - smoothstep(0.0, film * max(1.0 + 0.6 * f10 + 0.3 * stillB, 0.25), edgeD);
            float clearUp = (0.55 + 0.2 * clamp(swashAmount, 0.0, 1.0) * kind.x) * shallowFront;
#define WATER_AT WATER_AT_EDGE_FILM
#include "water/surf.glsl"
#undef WATER_AT
            alpha *= 1.0 - clearUp;
        }
        // Above the highest line: wet band, wet flecks further up (scattered), the bank of a steep shore
        float top = coastA.x - coastA.y;
        // (at a steep grass shore the wet zone is irregular: patches reach further up or stop short, no clean band)
        // (both end before the far side of the layer, where the water layer ends: no cut along the triangle edge)
        float wetWidth = min(coastB.x * max(1.0 + coastC.x * (0.8 * f10 + 0.5 * fine), 0.15), top - 0.06);
        if(coastB.x > 1e-4)
            edgeWet = smoothstep(top - wetWidth, top - 0.3 * wetWidth, edgeV);
        float fleckFrom = top - min(coastB.x, top - 0.12);
        fleck = coastB.w * smoothstep(0.35, 0.65, f10 + 0.3 * fine)
                * smoothstep(fleckFrom - 0.09, fleckFrom - 0.03, edgeV) * (1.0 - edgeWet);
        // (none on the beach: wet flecks behind its band would be too strong there)
        fleck *= 1.0 - kind.x * (1.0 - swamp);
        bank = coastC.x * smoothstep(top - 0.045, top - 0.012, edgeV);
        // Lip of ice: a faint, broken highlight on the edge of the ice right above the water (the top of a small step)
        rim = coastC.y * smoothstep(-0.03, -0.012, edgeD) * (0.5 + 0.5 * smoothstep(-0.4, 0.4, fine));
        if(alpha <= 0.0 && edgeWet <= 0.0 && fleck <= 0.0 && bank <= 0.0 && rim <= 0.0 && swashA <= 0.0 && swashFoam <= 0.0
           && swashWet <= 0.0 && mudBankCover <= 0.0)
            discard;
        // (the pass of the swash over the roads: only where there is swash and the water above does not cover it, it
        // lies under the water: the same pixels as the test of its coverage at the end, before the costly waves)
        if(uEdge > 1.5 && ((swashA <= 0.0 && swashFoam <= 0.0 && swashWet <= 0.0) || alpha >= 0.998))
            discard;
    }
    vec2 grad = vec2(0.0);
    float swell = 0.0;
    float detail = 0.0;
#define WATER_AT WATER_AT_MUD
#include "water/mud.glsl"
#undef WATER_AT
    // Coast (up to about COAST_END nodes from the shore): surge and backwash. The waves drift with the sea as out there
    // and are carried towards the nearest shore and back along vFlow, smoothly, fading out with the distance; the phase
    // of the surge varies along the shore by the still noise, so the map does not pulse as one. Where two shores are
    // close, vFlow is short between them (the directions cancel), so no spring shows in the middle.
    float nodesOut = vShore * UNIT_NODES;
    // Ice shore (winter): the nearest shore is ice where land and beach are further away (0 without ice). There
    // the waves keep off the ice by a narrow calm strip, surge and foam start at its outer edge.
    float ice = smoothstep(0.15, 0.5, (vLand - vShore) * UNIT_NODES);
    float calm = mix(1.0, smoothstep(ICE_CALM, ICE_CALM + ICE_CALM_FADE, nodesOut), ice);
    float calmNodes = ICE_CALM * ice;
    nodesOut -= calmNodes;
    // (no surge on the standing water of a swamp)
    float coast = (1.0 - smoothstep(COAST_FULL, COAST_END, nodesOut + 0.15 * stillA)) * (1.0 - swamp);
    float surge = sin(6.2831853 * (coastPhase + SURGE_SPREAD * (stillA + 0.5 * stillB)));
    // Ground pixels the water is carried towards the shore now (negative: back)
    vec2 carry = SURGE_PX * surge * coast * vFlow;
    // Flowing water (water_river 2, 3): the water runs down the river instead of surging towards its banks
    float flowing = 0.0;
#define WATER_AT WATER_AT_FLOW
#include "water/natural.glsl"
#include "water/river.glsl"
#include "water/floes.glsl"
#undef WATER_AT
    vec2 p = warped;
    if(coast > 0.0)
        p -= carry;
    // (flowmap: two samples of the waves carried down the river half a cycle apart, each faded out while its phase
    // wraps, so nothing jumps; the cycle starts at other times in neighbouring stretches, the weights keep the contrast)
    vec2 riverShift = vec2(0.0);
    vec2 riverPhase = vec2(0.0);
    vec2 riverWeight = vec2(1.0, 0.0);
#define WATER_AT WATER_AT_FLOW_SHIFT
#include "water/river.glsl"
#include "water/floes.glsl"
#include "water/natural.glsl"
#undef WATER_AT
    if(swamp < 1.0)
    {
        if(flowing > 0.0)
        {
            waveLayers(p - riverPhase.x * riverShift, 1.0, footprint, (1.0 - swamp) * riverWeight.x, uWaveHeight, 0.0,
                       grad, swell, detail);
            waveLayers(p - riverPhase.y * riverShift, 1.0, footprint, (1.0 - swamp) * riverWeight.y, uWaveHeight, 0.0,
                       grad, swell, detail);
        } else
            waveLayers(p, 1.0, footprint, 1.0 - swamp, uWaveHeight, 0.0, grad, swell, detail);
    }
#define WATER_AT WATER_AT_RIPPLES
#include "water/swamp.glsl"
#undef WATER_AT
    grad *= calm;

    float crest = 0.0;
    float lift = 0.0;
    float capDens = 0.0;
    float swellGlint = 1.0;
    float slick = 0.0;
#define WATER_AT WATER_AT_NORMAL
#include "water/waves.glsl"
#include "water/surf.glsl"
#include "water/river.glsl"
#include "water/wake.glsl"
#include "water/natural.glsl"
#undef WATER_AT
    vec3 normal = normalize(vec3(-grad, 1.0));
    vec3 light = normalize(SUN_LIGHT);
    vec3 view = normalize(VIEW);

    // Distance to the shore for the colors (0 at the shore, 1 from 8 nodes on), broken up so the triangles do not show.
    // Only land and beach shores make the water lighter: next to ice the water has the color it has under the ice (the
    // distance to land, so no lighter rim and no steps along the ice).
    float colorShore = vLand;
    float shore = clamp(colorShore + 0.07 * swell + 0.025 * detail, 0.0, 1.0);
    // Open water: darker from a third of a node out (small lakes and channels too, the coast keeps its color), the deep
    // sea much darker from about 2 nodes (depth 1: from 0.6 and 7 nodes), smooth, with the still noise against
    // contour lines
    float nodes = colorShore * UNIT_NODES;
    nodes += 1.2 * still * smoothstep(0.3, 2.0, nodes);
    float open = smoothstep(mix(0.6, 0.3, uDepth), mix(3.0, 2.0, uDepth), nodes);
    float abyss = smoothstep(mix(7.0, 2.0, uDepth), mix(16.0, 8.0, uDepth), nodes);
    // Style: darker, muted blue-green, deeper towards the middle, fewer reflections
    float luma = dot(uColor, vec3(0.3, 0.55, 0.15));
    vec3 base = mix(uColor, luma * vec3(0.74, 1.0, 0.94), 0.5 * uDark) * (1.0 - 0.3 * uDark);
    vec3 shallow = mix(base, vec3(0.36, 0.60, 0.56) * (1.0 - 0.3 * uDark), 0.22) * (1.08 - 0.1 * uDark);
    vec3 mid = base * vec3(0.9, 0.96, 1.02);
    vec3 deep = base * mix(vec3(0.85, 0.92, 0.98), vec3(0.52, 0.68, 0.66), uDark);
    vec3 body = mix(shallow, mid, smoothstep(0.0, 0.3, shore));
    body = mix(body, deep, smoothstep(0.25, 1.0, shore));
    // Open water clearly darker, the deep sea darker still; the floor keeps figures and shadows on it readable
    vec3 dark = body * mix(mix(vec3(0.86, 0.9, 0.94), vec3(0.48, 0.56, 0.62), uDepth),
                           mix(vec3(0.32, 0.4, 0.46), vec3(0.28, 0.36, 0.42), uDepth), abyss);
    body = mix(body, max(dark, base * mix(mix(0.55, 0.3, uDepth), mix(0.33, 0.3, uDepth), abyss)), open);
    // Swamp: brown-green moor water, shallow (not the dark of open water), a little darker away from its shore
    vec3 swampBody = uSwampShallow;
#define WATER_AT WATER_AT_COLOR
#include "water/swamp.glsl"
#include "water/sea.glsl"
#include "water/surf.glsl"
#include "water/floes.glsl"
#include "water/natural.glsl"
#undef WATER_AT
    body *= 0.84 + 0.32 * dot(normal, light) + lift;

    vec3 sky = mix(base * 1.35, vec3(0.72, 0.79, 0.85) * (1.0 - 0.35 * uDark), 0.45);
    // (a swamp reflects the sky duller, without the blue of the water)
    sky = mix(sky, mix(swampBody * 1.4, vec3(0.6, 0.63, 0.64), 0.45), swamp);
    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(normal, view), 0.0), 5.0);
    // (weaker at the coast: no broad bright patches there, the foam below gives the light details)
    vec3 color = mix(body, sky, min(fresnel * 2.0, 0.6) * (1.0 - 0.45 * uDark) * (1.0 - mix(0.2, 0.4, uDepth) * open - 0.25 * abyss)
                                    * (1.0 - 0.5 * coast) * (1.0 - 0.35 * swamp));
    float glint = pow(max(dot(normal, normalize(light + view)), 0.0), 70.0) * swellGlint;
    color += vec3(1.0, 0.95, 0.84) * glint * 0.6 * (1.0 - 0.5 * uDark) * (1.0 - 0.4 * swamp);
#define WATER_AT WATER_AT_LIGHT
#include "water/surf.glsl"
#include "water/swamp.glsl"
#include "water/natural.glsl"
#undef WATER_AT

    // Foam on the crests of the wave trains, broken up by the small waves
    vec3 foamColor = vec3(0.84, 0.87, 0.85) * (1.0 - 0.15 * uDark);
#define WATER_AT WATER_AT_CRESTS
#include "water/waves.glsl"
#undef WATER_AT
    // Foam at the coast: thin broken lines along the shore, carried towards it and back with the surge (lines of equal
    // shore distance moved by the surge), only in a narrow band at the shore, broken into pieces by the coast waves. The
    // width of a line is set in ground pixels (from the slope of the distance), so it stays a thin line where the
    // distance hardly changes; there (between shore nodes, middle of a channel) the lines fade out.
    {
        // (from the outer edge of the calm strip along ice)
        float nodesFromShore = vShore * UNIT_NODES - calmNodes;
        // Slope of the distance: about 1 where it grows by one node per node spacing
        float slope = fwidth(vShore * UNIT_NODES) / footprint * NODE_PX;
        float band = smoothstep(0.35, 0.7, slope) * (1.0 - smoothstep(0.2 * uFoam, 0.6 * uFoam, nodesFromShore + 0.12 * swell))
                     * mix(1.0, smoothstep(0.0, 0.04, nodesFromShore), ice) * (1.0 - swamp);
        float ph = fract(FOAM_RINGS * (nodesFromShore + 0.04 * stillA + length(carry) * sign(surge) / NODE_PX));
        float px = min(ph, 1.0 - ph) * NODE_PX / (FOAM_RINGS * max(slope, 0.35));
        float line = 1.0 - smoothstep(0.6, 0.6 + max(footprint, 1.0), px);
        float pieces = smoothstep(0.05, 0.35, detail + 0.35 * swell);
        float foam = line * band * pieces;
#if WATER_NATURAL
        // (water_natural surf: no lines of equal shore distance, the torn surf follows the water line instead)
        foam *= 1.0 - uNatural.z;
#endif
        color = mix(color, foamColor, foam * 0.5 * uFoam * (1.0 - 0.3 * uDark));
    }
#define WATER_AT WATER_AT_FOAM
#include "water/river.glsl"
#include "water/surf.glsl"
#include "water/wake.glsl"
#include "water/floes.glsl"
#include "water/natural.glsl"
#undef WATER_AT
    // Ice floes: kept from the texture where it is light (the water between them is dark there), a soft edge over one
    // step of the texture colors; fixed to the world with the texture coordinates
    if(uFloes > 0.5)
    {
        vec3 floeTex = texture2D(uTexture, vTex).rgb;
        float floe = smoothstep(0.24, 0.34, dot(floeTex, vec3(0.3, 0.55, 0.15)));
        color = mix(color, floeTex, floe);
    }
#define WATER_AT WATER_AT_SHADE
#include "water/natural.glsl"
#undef WATER_AT

    if(uEdge > 0.5)
    {
        // Breaking wave at the front of the water line on land and beach (not at ice), mostly while it runs up, in pieces
        float front = alpha * (1.0 - smoothstep(0.0, 0.05, edgeD));
        float breaking = front * coastC.z * (0.35 + 0.65 * surgeUp) * smoothstep(-0.2, 0.3, detail + 0.4 * swell);
        color = mix(color, foamColor, breaking * 0.6 * uFoam * (1.0 - 0.3 * uDark));
#define WATER_AT WATER_AT_EDGE_FOAM
#include "water/surf.glsl"
#undef WATER_AT
        // Thin water over the sand at the front of a flat beach: lighter, more turquoise (over the mud of a swamp only
        // lighter)
        vec3 thin = mix(color * 1.25 + vec3(0.04, 0.1, 0.09), color * 1.2 + vec3(0.03, 0.025, 0.01), swamp);
        color = mix(color, min(thin, 1.0), shallowFront);
        // Lip of ice: a small step with shading instead of a bright line. Where the ice lies behind the water (its edge
        // faces the viewer) the side of the ice shows as a narrow, darker and greyer face in front of the line; below
        // it and along the other edges a soft shadow in the water
        float facing = smoothstep(0.1, 0.6, -vFlow.y / max(length(vFlow), 1e-3));
        float face = coastC.y * facing * (1.0 - smoothstep(0.012, 0.028, edgeD));
        color *= 1.0 - 0.3 * coastC.y * (1.0 - smoothstep(0.0, 0.06, edgeD));
        color = mix(color, vec3(0.42, 0.52, 0.6) * (0.9 + 0.1 * edgeFine), 0.75 * face);
        // What the water leaves on the ground below it (drawn with the blending of the caller), premultiplied, one
        // layer over the other: wet band and wet flecks darker, the bank darker and browner, the rim of ice lighter;
        // the water on top
        vec3 p = vec3(0.0);
        float a = 0.0;
        float wetA = coastB.y * edgeWet * (1.0 - alpha);
        a = wetA;
        float fleckA = 0.3 * fleck;
        p *= 1.0 - fleckA;
        a = fleckA + a * (1.0 - fleckA);
        float bankA = 0.3 * bank;
        p = vec3(0.2, 0.16, 0.1) * bankA + p * (1.0 - bankA);
        a = bankA + a * (1.0 - bankA);
        float rimA = 0.2 * rim;
        p = vec3(0.86, 0.93, 1.0) * rimA + p * (1.0 - rimA);
        a = rimA + a * (1.0 - rimA);
        // Swash: the wet sand darker, the thin sheet of water over it (lighter, clear), foam at its front. Drawn in a
        // pass of its own after the roads (uEdge 2, TerrainHook::drawOverWays), so it runs over them as over the sand;
        // the water layer itself leaves it out
        if(uEdge > 1.5)
        {
            p = vec3(0.0);
            a = 0.0;
        }
#define WATER_AT WATER_AT_EDGE_SWASH_PASS
#include "water/surf.glsl"
#include "water/snowShore.glsl"
#undef WATER_AT
        if(uEdge > 1.5)
            discard;
        p = color * alpha + p * (1.0 - alpha);
        a = alpha + a * (1.0 - alpha);
        // (the face of the ice counts as covering, like the water)
        // Grass shore: small stones and tufts of grass along the edge of the water, on top (they stick out of it), up
        // to beyond the edge textures of RttR (pebbles, drawn later on top), so the line is not one clean curve. At
        // most one per cell of 7 x 7 ground pixels, in a third of the cells close to the line, fixed to the world
        if(coastC.x > 0.0)
        {
            float line = edgeLine;
            float near = smoothstep(line - 0.17, line - 0.11, edgeV) * (1.0 - smoothstep(line + 0.01, line + 0.04, edgeV));
            if(near > 0.0)
            {
                vec2 n = max(floor(uPeriod / 7.0 + 0.5), 1.0);
                vec2 q = vGround / uPeriod * n;
                vec2 i = mod(floor(q), n);
                vec2 f = fract(q);
                float h = hashUnit(i + vec2(41.0, 7.0));
                if(h < 0.34)
                {
                    vec2 at = 0.3 + 0.4 * vec2(hashUnit(i + vec2(3.0, 59.0)), hashUnit(i + vec2(61.0, 2.0)));
                    float r = 0.25 + 0.17 * hashUnit(i + vec2(13.0, 31.0));
                    vec2 o = (f - at) / r;
                    float d = length(o);
                    float aa = max(length(fwidth(q)) / r, 0.05);
                    float cover = (1.0 - smoothstep(1.0 - aa, 1.0 + aa, d)) * near * coastC.x;
                    vec3 c;
                    if(h < 0.18)
                    {
                        // tuft of grass: dark green, lighter towards its top
                        c = vec3(0.16, 0.27, 0.07) * (1.0 + 0.5 * clamp(-o.y, 0.0, 1.0));
                        cover *= 0.85;
                    } else
                    {
                        // stone: grey brown, a dome lit from the front left (towards the sun on the screen), darker
                        // below
                        vec2 toSun = normalize(SUN_ON_SCREEN * vec2(1.0, GROUND_Y_SCALE));
                        float lit = 0.75 + 0.45 * clamp(dot(o, toSun), -1.0, 1.0) * (1.0 - 0.5 * d);
                        c = vec3(0.45, 0.42, 0.36) * (0.8 + 0.4 * hashUnit(i + vec2(7.0, 17.0))) * lit;
                    }
                    p = c * cover + p * (1.0 - cover);
                    a = cover + a * (1.0 - cover);
                }
            }
        }
        if(a <= 0.002)
            discard;
        gl_FragColor = vec4(p * vShade * uShadeScale / a, a);
        return;
    }
    gl_FragColor = vec4(color * vShade * uShadeScale, alpha);
}
