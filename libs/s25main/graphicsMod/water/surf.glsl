// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: surf and open sea, swash, rocky shores and the water line under the swash
// (water_surf, water_swash, water_surf_rock, water_swash_edge; waterSurface::PART_SURF).
#if WATER_SURF
#if WATER_AT == WATER_AT_DECL
// Body of the swash (waterSurface::SWASH_STAGES): (more cover, blue, keep), 0 = as before
uniform vec3 uSwashLook;
// Surf at rocky shores (waterSurface::ROCK_SURF_STAGES): (strength of the surf at rock, white water of the breakers,
// height of their burst in nodes, spray), 0 = as before. The rock of the nearest shore is the blue channel of
// uSurfTexture (ShoreDistance::getSurfRockTexture)
uniform vec4 uSurfRock;
// Water line under the swash (waterSurface::SWASH_EDGE_STAGES): share of the smooth line, 0 = as before
uniform float uSwashEdge;
// Lace of the foam (water_surf waterSurface::SURF_LACE_STAGE, prototype): 1 threads around holes, 0 = as before
uniform float uSurfLace;
// 1: small enclosed waters stay calm (the winter): no surf even at rock, no swell, wave trains or glints in a pond
uniform float uPondCalm;
// Swash following the crest (water_swash_follow): 1 the swash continues the crest of the surf that reaches the
// water line: its front starts at the mean line in the moment the crest gets there, the foam of the crest runs on
// with it, the backwash is met by the next crest; heights from the meander of the line only, so they rise steadily up
// the beach. 0 as before
uniform float uSwashFollow;
// Whole cycles of the flow phase, modulo SURF_LACE_WAVES (waterSurface::getFlowCycle): the index of a wave counts on
// when uFlowPhase wraps, so each wave keeps its stretch of the shore
uniform float uSurfCycle;
// Surf (waterSurface::SURF_WAVE_NODES, SURF_PER_CYCLE, SURF_BREAK_NODES, SURF_FROM_NODES, SURF_GRASS)
const float SURF_WAVE = 0.42;
const float SURF_PER_CYCLE = 1.0;
const float SURF_BREAK = 0.5;
const float SURF_FROM = 1.7;
const float SURF_GRASS = 0.45;
// Strength of the surf at a shore of land (not a beach): grass, at the snow shores of the winter uSnowShore.x; share of
// the shore over which the swash runs as far as on a beach: the beach, also the snow shores (water/snowShore.glsl)
#if WATER_SNOW
#define SURF_LAND uSnowShore.x
#define SWASH_BEACH max(kind.x, snowLand)
#else
#define SURF_LAND SURF_GRASS
#define SWASH_BEACH kind.x
#endif
// Swash (waterSurface::SWASH_RUN, SWASH_DOWN, SWASH_LOBES, SWASH_UP, SWASH_BACK, SWASH_DRY, SWASH_FILM,
// SWASH_SHARE_PER_NODE, SWASH_DRAIN, SWASH_LAYER_GUARD, SWASH_LAND, SWASH_LAND_FADE, SWASH_FRONT_BULGE_PX)
const float SWASH_RUN = 0.36;
const float SWASH_DOWN = 0.2;
const float SWASH_LOBES = 1.45;
const float SWASH_UP = 0.3;
const float SWASH_BACK = 0.85;
const float SWASH_DRY = 1.2;
const float SWASH_SHARE_PER_NODE = 0.55;
const float SWASH_DRAIN = 0.45;
const float SWASH_LAYER_GUARD = 0.02;
const float SWASH_LAND = 0.75;
const float SWASH_LAND_FADE = 0.35;
const float SWASH_FRONT_BULGE_PX = 16.0;
// Phase of the trail of the crest carried by the sheet of the swash at most: no next crest on the beach
const float SWASH_CREST_Q_MAX = 0.8;
// Following the crest, the place on the mean line below a fragment: at most this far away in ground pixels (about two
// node spacings), and the least slope of the surf distance in nodes per node spacing it is taken with
const float SWASH_LINE_REACH_PX = 104.0;
const float SWASH_LINE_SLOPE_MIN = 0.25;
// (waterSurface::SWASH_ROCK_FROM, SWASH_ROCK_TO) share of rock of the land under it from which the swash thins out and
// where it is gone: it runs up beaches and grass shores, never up the rock of the mountains
const float SWASH_ROCK_FROM = 0.2;
const float SWASH_ROCK_TO = 0.5;
// (waterSurface::SWASH_MAX_COVER) and the blue of the sheet of the swash at its thin front and behind it (water_swash)
const float SWASH_MAX_COVER = 0.8;
const vec3 SWASH_BLUE_THIN = vec3(0.3, 0.56, 0.62);
const vec3 SWASH_BLUE_THICK = vec3(0.11, 0.35, 0.48);
// Breakers at the stones of the shore (waterSurface::STONE_*): like the rock, share of the cycle the burst
// rises and falls over, reach of the swash onto the land in nodes within which a stone is hit, size of the grains
// of the spray in world pixels
const float STONE_LEAD = 0.04;
const float STONE_RISE = 0.08;
const float STONE_FALL = 0.5;
const float STONE_LAND_FROM = 0.35;
const float STONE_LAND_TO = 0.8;
const float STONE_GRAIN_PX = 3.0;
const float OBSTACLE_RANGE_PX = 96.0;
// Lee of an obstacle (waterSurface::Obstacle): steps towards the sea the shader looks for it and their length in world
// pixels of the ground, how far the lee reaches behind its footprint, how much calmer the water is there; the rim of
// white water a lee side keeps as a share of the side of the sea
const int OBSTACLE_LEE_STEPS = 6;
const float OBSTACLE_LEE_STEP_PX = 15.0;
const float OBSTACLE_LEE_PX = 90.0;
const float OBSTACLE_LEE_CALM = 0.85;
const float OBSTACLE_BACK_RIM = 0.15;
// (near an obstacle the crests run into its white water and do not come out from under it: how far out they fade, in
// world pixels of the ground, and how much)
const float OBSTACLE_NEAR_PX = 30.0;
const float OBSTACLE_NEAR_CALM = 0.8;
// (white water that stays along the foot between the waves, share of the burst, and the width of its band in world
// pixels)
const float STONE_CHURN = 0.45;
const float STONE_CHURN_PX = 4.0;
// Crest before an obstacle: share of the cycle before the hit over which it runs in from OBSTACLE_CREST_PX in front of
// the foot and steepens (its face towards the obstacle narrows from OBSTACLE_CREST_FACE_PX to 0.6 of it, its back is
// OBSTACLE_CREST_BACK_PX wide), its steepest slope, the share of its height from which its top breaks into foam
const float OBSTACLE_CREST_LEAD = 0.3;
const float OBSTACLE_CREST_PX = 40.0;
const float OBSTACLE_CREST_FACE_PX = 4.0;
const float OBSTACLE_CREST_BACK_PX = 10.0;
const float OBSTACLE_CREST_SLOPE = 0.8;
const float OBSTACLE_CREST_BREAK = 0.5;
// Seam in the lee: the waves bent around both sides of an obstacle meet again on the line behind it, from
// OBSTACLE_SEAM_FROM to OBSTACLE_SEAM_TO of the length of the lee, a share OBSTACLE_SEAM_DELAY of the cycle after the
// hit at its far end; how much of the calm of the lee they lift there, the strength of its foam
const float OBSTACLE_SEAM_FROM = 0.3;
const float OBSTACLE_SEAM_TO = 1.1;
const float OBSTACLE_SEAM_DELAY = 0.35;
const float OBSTACLE_SEAM_OPEN = 0.6;
const float OBSTACLE_SEAM_FOAM = 0.6;
// Foam at an obstacle (surfObstacleFoam): sizes of the cells of its lace in ground pixels, how far it drifts back to
// the sea over a cycle, share of the density that makes the lace (torn threads and holes, closed only where densest)
const float OBSTACLE_LACE_PX = 6.0;
const float OBSTACLE_LACE_FINE_PX = 2.6;
const float OBSTACLE_FOAM_DRIFT_PX = 8.0;
const float OBSTACLE_FOAM_DENS = 0.8;
// Breakers at a rocky shore (waterSurface::ROCK_LEAD, ROCK_RISE, ROCK_FALL, ROCK_OPEN): share of the cycle the burst
// starts before the crest reaches the water line, rises and has fallen back; least strength of the surf at rock
const float ROCK_LEAD = 0.04;
const float ROCK_RISE = 0.08;
const float ROCK_FALL = 0.5;
const float ROCK_OPEN = 0.7;
// (waterSurface::ROCK_FOOT) height above the mean line of the swash in nodes up to which a breaker leaves white water
// and wet rock on the land: only at the foot of the rock, it never runs up the mountain
const float ROCK_FOOT = 0.1;
// Height of the surf in ground pixels at full strength
const float SURF_HEIGHT_PX = 1.6;
// Height of a breaking wave over its phase q (0 at the crest, rising seaward): a steep face towards the shore (q near
// 1), a long back
float surfHeight(float q)
{
    return mix(pow(1.0 - q, 2.0), 1.0, smoothstep(0.7, 1.0, q));
}
// Stones at the shore (water_surf_stone): the alpha channel of the surf texture, the signed distance to the edge of
// the foot of the nearest stone (waterSurface::Footprint), linear between the texels: 0.5 on the edge, 1 inside, 0
// OBSTACLE_RANGE_PX or more outside
float surfObstacle(vec2 pos)
{
    vec2 t = vec2(pos.x, pos.y / SURF_ROW) * SURF_TEXELS - 0.5;
    vec2 i = floor(t);
    vec2 f = t - i;
    float a = texture2D(uSurfTexture, (i + 0.5) / uSurfTextureSize).a;
    float b = texture2D(uSurfTexture, (i + vec2(1.5, 0.5)) / uSurfTextureSize).a;
    float c = texture2D(uSurfTexture, (i + vec2(0.5, 1.5)) / uSurfTextureSize).a;
    float d = texture2D(uSurfTexture, (i + 1.5) / uSurfTextureSize).a;
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
// Foam at an obstacle (water_surf_stone) at the density dens: a lace that tears into threads, holes and grains where
// it is thin and closes where it is densest (hit: the phase of the hit, seaDir: the direction to the sea). Two layers
// drift back to the sea over a cycle and cross-fade, so the foam moves away from the foot without jumping
float surfObstacleFoam(float dens, float hit, vec2 seaDir, float footprint)
{
    float foam = 0.0;
    for(int k = 0; k < 2; k++)
    {
        float ph = fract(hit + 0.5 * float(k));
        vec2 g = vGround - seaDir * (OBSTACLE_FOAM_DRIFT_PX * ph) + vec2(37.0, 11.0) * float(k);
        float big = foamCells(g, OBSTACLE_LACE_PX, 5.0 + 6.0 * float(k));
        float fine = foamCells(g + vec2(1.3, 2.1), OBSTACLE_LACE_FINE_PX, 19.0 + 4.0 * float(k));
        float weight = 1.0 - abs(2.0 * ph - 1.0);
        foam += weight * foamLace(OBSTACLE_FOAM_DENS * dens + 0.15 * foamGrain(g, SURF_GRAIN_PX), big, fine, footprint);
    }
    return foam;
}
// Rock of the nearest shore (water_surf_rock): the blue channel of the surf texture, linear between the texels
float surfRock(vec2 pos)
{
    vec2 t = vec2(pos.x, pos.y / SURF_ROW) * SURF_TEXELS - 0.5;
    vec2 i = floor(t);
    vec2 f = t - i;
    float a = texture2D(uSurfTexture, (i + 0.5) / uSurfTextureSize).b;
    float b = texture2D(uSurfTexture, (i + vec2(1.5, 0.5)) / uSurfTextureSize).b;
    float c = texture2D(uSurfTexture, (i + vec2(0.5, 1.5)) / uSurfTextureSize).b;
    float d = texture2D(uSurfTexture, (i + 1.5) / uSurfTextureSize).b;
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
// Single waves (waterSurface::SURF_LACE_FROM_NODES, SURF_LACE_OPEN_FROM, SURF_LACE_GATE): reach of the surf in nodes,
// from which openness of the water the surf shows (ponds, small lakes: none), the share of the shore a wave breaks on
const float SURF_LACE_FROM = 1.25;
const float SURF_LACE_OPEN_FROM = 0.25;
const float SURF_LACE_GATE = 0.1;
const float SURF_LACE_WAVES = 16.0;
#endif
#if WATER_AT == WATER_AT_OPEN
    // (water_surf 4: small enclosed waters, ponds and lakes, get no surf)
    if(uSurfLace > 0.0)
        surfOpen = smoothstep(SURF_LACE_OPEN_FROM, 1.0, surfOpen);
    // (cold still water: a pond or small lake stays calm, also at rock, its waves fade in with the openness)
    if(uPondCalm > 0.0)
    {
        openWater = smoothstep(SURF_LACE_OPEN_FROM, 1.0, vSurf.y);
        surfOpen = min(surfOpen, openWater);
    }
#endif
#if WATER_AT == WATER_AT_FIELD
    float rockOpen = surfOpen;
    if(uSurfRock.x > 0.0 && uSurf.x > 0.0)
    {
        rock = surfRock(vSurf.zw);
        rockOpen = mix(surfOpen, max(surfOpen, ROCK_OPEN * openWater), min(2.0 * rock, 1.0));
        if(uRiver.x > 0.0)
            rockOpen *= 1.0 - riverCalm;
        if(rock > 0.004)
        {
            // (the phase of the swash: 0 when the crest of the surf reaches the water line)
            float tauR = fract(uFlowPhase + SURGE_SPREAD * (stillA + 0.5 * stillB) + (0.12 * stillA + 0.06 * stillB) / SURF_WAVE);
            rockHit = fract(tauR + ROCK_LEAD);
            float rise = smoothstep(0.0, ROCK_RISE, rockHit);
            float fall = 1.0 - smoothstep(ROCK_RISE, ROCK_FALL, rockHit);
            float top = uSurfRock.z * (0.35 + 0.65 * smoothstep(0.0, 0.3, rockHit)) * (0.75 + 0.5 * smoothstep(-0.5, 0.5, stillB));
            // (water at the fragment and water `top` below it on the screen: the column crosses the water line)
            float eps = max(0.03, 1.5 * surfDW);
            float here = smoothstep(-eps, eps, surfD);
            float below = smoothstep(-eps, eps, surfDistance(vSurf.zw + vec2(0.0, top)));
            float column = here * (1.0 - below) + below * (1.0 - here);
            float line = 1.0 - smoothstep(0.0, 0.15 + 0.3 * uSurfRock.z * rise, abs(surfD));
            // (dense when it hits, thinning out while it rises and falls)
            rockBurst = rock * rise * fall * max(column, line) * (1.0 - 0.65 * smoothstep(ROCK_RISE, ROCK_FALL, rockHit));
        }
    }
    // Obstacles in the water (water_surf_stone, graphicsMod/SurfaceObstacle.h; the stones in and at the water): the
    // swash, the breakers and the waves end at the footprint of an obstacle instead of running under it. On its side
    // of the sea a crest runs in, steepens and breaks at the foot (torn white water, spray thrown back to the sea),
    // in its lee the water is calmer and the waves bent around both sides meet again behind it. Grains and lace fixed
    // to the world (nothing flickers). No shore needed: where it gives no direction, the waves come against the swell
    if(uStone.x > 0.0 && uSurf.x > 0.0)
    {
        float disc = surfObstacle(vSurf.zw);
        if(disc > 0.0)
        {
            float outPx = (0.5 - disc) * 2.0 * OBSTACLE_RANGE_PX;
            obstacleCut = uStone.x * (1.0 - smoothstep(-3.0, 1.0, outPx));
            // (where the waves come from: the sea, up the slope of the surf distance on the ground plane; in the open
            // water against the swell)
            float seaLen = length(surfGrad);
            float known = smoothstep(0.05, 0.25, seaLen);
            vec2 towards = mix(uObstacleSea, surfGrad / max(seaLen, 1e-4), known);
            vec2 seaDir = towards / max(length(towards), 1e-4);
            known = max(known, step(1e-3, dot(uObstacleSea, uObstacleSea)));
            obstacleSeaDir = seaDir;
            // Lee: the obstacle lies between the fragment and the sea. Looked for in steps towards the sea, softly: the
            // waves bend around it, so the edge of the lee widens and it fades out with the distance behind it. The
            // step that finds it tells how far behind it the fragment lies and how near the line behind its middle
            float lee = 0.0;
            float behindPx = 0.0;
            float middle = 0.0;
            if(known > 0.0 && outPx > -2.0)
            {
                for(int k = 1; k <= OBSTACLE_LEE_STEPS; k++)
                {
                    float t = float(k) * OBSTACLE_LEE_STEP_PX;
                    float o = (0.5 - surfObstacle(vSurf.zw + seaDir * (t / NODE_PX))) * 2.0 * OBSTACLE_RANGE_PX;
                    float hit = 1.0 - smoothstep(-2.0, 2.0 + 0.35 * t, o);
                    float behind = t + max(outPx, 0.0);
                    float l = hit * (1.0 - smoothstep(0.3 * OBSTACLE_LEE_PX, OBSTACLE_LEE_PX, behind));
                    if(l > lee)
                    {
                        lee = l;
                        behindPx = behind;
                        middle = clamp(-o / (4.0 + 0.1 * t), 0.0, 1.0);
                    }
                }
            }
            // (the waves close again behind it: a seam where both sides meet, running out with the hit)
            float seamZone = smoothstep(OBSTACLE_SEAM_FROM, OBSTACLE_SEAM_FROM + 0.25, behindPx / OBSTACLE_LEE_PX)
                             * (1.0 - smoothstep(0.75, OBSTACLE_SEAM_TO, behindPx / OBSTACLE_LEE_PX))
                             * step(0.02, lee);
            obstacleLee = uStone.x * known * lee * (1.0 - obstacleCut) * (1.0 - OBSTACLE_SEAM_OPEN * seamZone);
            // Side of the sea: the obstacle lies just behind the fragment seen from the sea (all around if unknown)
            float oLand = (0.5 - surfObstacle(vSurf.zw - seaDir * ((max(outPx, 0.0) + 8.0) / NODE_PX))) * 2.0
                          * OBSTACLE_RANGE_PX;
            obstacleFace = mix(0.6, 1.0 - smoothstep(-4.0, 4.0, oLand), known);
            float near = uStone.x * (1.0 - smoothstep(0.0, OBSTACLE_NEAR_PX, outPx));
            obstacleCalm = max(max(obstacleCut, OBSTACLE_LEE_CALM * obstacleLee), OBSTACLE_NEAR_CALM * near);
            // (the phase of the flow alone, the spray after the sprites bursts at the same time,
            // stonespray/StoneSpray.h)
            float tauS = uFlowPhase;
            float hitS = fract(tauS + STONE_LEAD);
            obstacleHit = hitS;
            float pulse = smoothstep(0.0, STONE_RISE, hitS) * (1.0 - smoothstep(STONE_RISE, STONE_FALL, hitS));
            // (waves reach it: on the water side always, on the land only as far as the swash runs)
            float present = surfOpen * (1.0 - smoothstep(STONE_LAND_FROM, STONE_LAND_TO, -surfD));
            // Crest on the side of the sea: it runs in towards the foot before the hit, its face gets steeper and its
            // top breaks into foam just before it hits
            float before = fract(1.0 - hitS) / OBSTACLE_CREST_LEAD;
            float crestFoam = 0.0;
            if(before < 1.0 && outPx > -1.0)
            {
                float d = outPx - OBSTACLE_CREST_PX * before;
                float w = d < 0.0 ? OBSTACLE_CREST_FACE_PX * (0.6 + 0.4 * before) : OBSTACLE_CREST_BACK_PX;
                float h = exp(-d * d / (w * w));
                float grow = (1.0 - before) * smoothstep(1.0, 0.75, before) * present * obstacleFace * known;
                // (its slope away from the obstacle, about -1..1 at its steepest)
                obstacleCrest = uStone.x * grow * OBSTACLE_CREST_SLOPE * (-1.2 * d / w) * h;
                crestFoam = h * smoothstep(OBSTACLE_CREST_BREAK, 1.0, grow) * smoothstep(-0.5 * w, 0.3 * w, d);
            }
            // (the ground pass only draws the wet foam at the foot, a narrow rim; the veil and the spray are drawn
            // after the sprites, a wide glow here was cut hard at the edge of the water and of the stone)
            float throwPx = 0.3 * uStone.y * NODE_PX * (0.3 + 0.7 * smoothstep(0.0, 0.4 * STONE_FALL, hitS));
            float reachShare = clamp(outPx / max(throwPx, 1.0), 0.0, 1.0);
            // (round grains: a soft dot of a random size in each cell of the world grid, not the whole cell, so that no
            // blocks show where the spray is thin)
            vec2 cell = floor(vGround / STONE_GRAIN_PX);
            float drop = hashUnit(cell);
            vec2 within = fract(vGround / STONE_GRAIN_PX) - 0.5
                          - 0.3 * (vec2(hashUnit(cell + 17.0), hashUnit(cell + 43.0)) - 0.5);
            float dotMask = 1.0 - smoothstep(0.35, 1.0, length(within) / (0.3 + 0.2 * hashUnit(cell + 91.0)));
            // (a band of white water just outside the foot, where the waves end: its width wanders along the foot with
            // the still noise and grows when a wave hits; the lace of the foam pass tears it into threads and holes)
            float width = STONE_CHURN_PX * (0.55 + 0.9 * clamp(0.5 + stillB + 0.5 * stillA, 0.0, 1.0))
                          * (1.0 + 1.2 * pulse);
            width *= mix(1.0, 2.6, obstacleFace);
            float band = smoothstep(-2.0, 0.5, outPx) * (1.0 - smoothstep(0.25 * width, width + 0.1 * throwPx, outPx));
            // (the waves break on the side of the sea; the lee keeps a thin rim where the water laps)
            float contact = 0.85 * band * mix(OBSTACLE_BACK_RIM, 1.0, obstacleFace);
            float spray = step(0.0, outPx) * (1.0 - step(1.0, reachShare))
                          * step(drop, uStone.z * (1.0 - reachShare) * (1.0 - reachShare)) * dotMask * obstacleFace;
            // (the seam behind it foams a little when the bent waves meet, later the farther behind)
            float seamHit = fract(hitS - OBSTACLE_SEAM_DELAY * behindPx / OBSTACLE_LEE_PX);
            obstacleSeam = uStone.x * present * known * seamZone * smoothstep(0.3, 0.9, middle)
                           * (0.3 + 0.7 * smoothstep(0.0, 0.08, seamHit) * (1.0 - smoothstep(0.08, 0.45, seamHit)));
            // (the water churns white along the foot also between the waves, most when one hits; on the land only
            // while the wave runs up)
            obstacleBurst = uStone.x * present
                            * max(max(contact * mix(STONE_CHURN, 1.0, pulse), spray * pulse), crestFoam);
            obstacleBurst = max(obstacleBurst, OBSTACLE_SEAM_FOAM * obstacleSeam);
            obstacleBurstLand = uStone.x * present * pulse * max(contact, spray);
        }
    }
#endif
#if WATER_AT == WATER_AT_EDGE_LINE
        if(uSurf.x > 0.0)
            swashAmount =
              uSurf.x * surfOpen * mix(SURF_LAND, 1.0, clamp(vSurf.x, 0.0, 1.0)) * (1.0 - swamp) * (1.0 - edgeIce);
        if(rock > 0.0)
            swashAmount = uSurf.x * rockOpen * mix(mix(SURF_LAND, 1.0, clamp(vSurf.x, 0.0, 1.0)), uSurfRock.x, rock)
                          * (1.0 - swamp) * (1.0 - edgeIce);
        // Water line under the swash (water_swash_edge: "a visible edge under the water"): where the
        // layer keeps a lonely triangle or an edge in (keep, inner), its lines of equal value run along the triangle
        // edges, steep and bent there, and the meander hardly moves them: a straight, hard edge along the triangles (a
        // V at a spit of sand) shows through the thin sheet of the swash. Where the swash runs, the line follows the
        // smooth surf distance instead, like the swash itself (the same mean line as lineD below, the same meander)
        if(uSwashEdge > 0.0)
        {
            float smoothD = 0.5 + wiggle + SWASH_SHARE_PER_NODE * surfD - edgeLine;
            edgeD = mix(edgeD, smoothD, uSwashEdge * clamp(swashAmount, 0.0, 1.0));
            soft = max(coastA.w, 0.7 * fwidth(edgeD));
        }
#endif
#if WATER_AT == WATER_AT_EDGE_SWASH
        // Swash (water_surf): after a crest of the surf reached the water line a thin sheet of water runs up the sand
        // past the line, slows down and runs back, past the line into the sea (the water drains from the beach before
        // the next wave comes); its front in lobes fixed to the world. Behind it the sand stays dark and wet and dries
        // until the next one. Translucent: the mean water line stays where it was (the logical shore stays readable).
        // Heights in nodes from the smooth surf distance (no bends at the triangle edges); where the water is narrow
        // (a notch of the water at a corner of the shore) it lies close to the land on all sides, so the water drains
        // from there first and furthest.
        // (derivatives outside the branches below)
        float lineD = (coastA.x - 0.5 * coastA.y - 0.5 - wiggle) / SWASH_SHARE_PER_NODE;
        // (following the crest: the line of the meander without the scattered bays and spits close to the line, which
        // would let the height fall again a little up the beach, so the sheet would appear there first)
        if(uSwashFollow > 0.0)
            lineD = (coastA.x - 0.5 * coastA.y - 0.5 - coastA.z * meander) / SWASH_SHARE_PER_NODE;
        // Height above the mean line of the surge in nodes (negative: below it, in the water)
        float hs = lineD - surfD;
        float hsW = fwidth(hs);
        // (the offset of the phase of the swash below, its gradient and the size of a screen pixel on the ground)
        float swashX = SURGE_SPREAD * (stillA + 0.5 * stillB) + (0.12 * stillA + 0.06 * stillB) / SURF_WAVE;
        // (the noise that bends the lobes of the front)
        float lobeB = stillB;
        float lobeFine = fine;
        // Following the crest: phase and lobes come from the place on the mean line below the fragment (down the slope
        // of the surf distance), so they do not change up the beach: the front is the crest of that place running up
        // and back, no part of the sheet runs ahead or stays behind as a pool. The phase is 0 when the crest reaches
        // the mean line there, not the edge of the water triangles.
        if(uSwashFollow > 0.0)
        {
            vec2 groundDx = dFdx(vGround), groundDy = dFdy(vGround);
            float groundDet = groundDx.x * groundDy.y - groundDx.y * groundDy.x;
            vec2 seaward = abs(groundDet) > 1e-12 ? vec2(dFdx(surfD) * groundDy.y - groundDx.y * dFdy(surfD),
                                                         groundDx.x * dFdy(surfD) - dFdx(surfD) * groundDy.x)
                                                      / groundDet
                                                : vec2(0.0);
            // (nodes per ground pixel; on a flat ridge of the distance it stays close to the fragment)
            float slope = max(length(seaward), SWASH_LINE_SLOPE_MIN / NODE_PX);
            vec2 lineAt = vGround + seaward / slope * clamp(hs / slope, -SWASH_LINE_REACH_PX, SWASH_LINE_REACH_PX);
            float lineA = worldNoise(lineAt * uBase[0] / uPeriod, uBase[0], uRot[0].yx).x;
            lobeB = worldNoise(lineAt * uBase[1] / uPeriod + vec2(17.0, 5.0), uBase[1], uRot[1].yx).x;
            lobeFine = worldNoise(lineAt * uBase[2] / uPeriod + vec2(3.0, 11.0), uBase[2], uRot[2].yx).x;
            float lineMeander = 0.55 * lineA + 0.2 * lobeB + 0.25 * lobeFine;
            float lineHere = (coastA.x - 0.5 * coastA.y - 0.5 - coastA.z * lineMeander) / SWASH_SHARE_PER_NODE;
            swashX = SURGE_SPREAD * (lineA + 0.5 * lobeB) + (0.12 * lineA + 0.06 * lobeB + lineHere) / SURF_WAVE;
        }
        float swashXRate = length(vec2(dFdx(swashX), dFdy(swashX)))
                           / max(length(vec2(dFdx(vGround.x), dFdy(vGround.x))), 1e-4);
        // (fades out before the end of the water layer, by the smooth distance into the land: no cut along the
        // triangles where the layer ends; its share (without the meander, which reaches below 0 far inside the
        // layer) only guards its very end)
        float layerEnd = smoothstep(0.0, SWASH_LAYER_GUARD, share)
                         * (1.0 - smoothstep(SWASH_LAND - SWASH_LAND_FADE, SWASH_LAND, -surfD));
        if(swashAmount > 0.0)
        {
            // (following the crest: lobes only as large as the meander, so the reach changes slower across the beach
            // than the height: the finest ones let the sheet stay behind in pools while it runs back)
            float lobeNoise = uSwashFollow > 0.0 ? 0.7 * lobeB + 0.6 * lobeFine : 0.7 * stillB + 0.6 * f10 + 0.3 * fine;
            float lobes = 1.0 + (SWASH_LOBES - 1.0) * clamp(lobeNoise, -1.0, 1.0);
            float reach = SWASH_RUN * uSurf.x * mix(0.5, 1.0, SWASH_BEACH) * lobes;
            float down = SWASH_DOWN * uSurf.x * mix(0.5, 1.0, SWASH_BEACH);
            // (0 when the crest of the surf arrives at the water line: same phase and offsets as the surf below)
            // Bulges of its front, fixed to the world and the same in pixels on the ground on every beach (without
            // them a straight edge runs across a flat spit of sand: there the height hardly rises and the front
            // follows the line of equal phase, straight over a hundred pixels): the lines of equal phase move by up to
            // SWASH_FRONT_BULGE_PX across, by the rate of the phase per pixel (steady in time: the wet sand dries in
            // the same shape)
            // (following the crest the phase is the one of the crest at the line, no bulges)
            float shift = 0.0;
            if(uSwashFollow <= 0.0)
            {
                float bulge = 0.7 * worldNoise(vGround * uBase[2] / uPeriod + vec2(5.0, 23.0), uBase[2], uRot[2]).x
                              + 0.3 * worldNoise(vGround * uBase[3] / uPeriod + vec2(13.0, 3.0), uBase[3],
                                                 uRot[3].yx).x;
                shift = SWASH_FRONT_BULGE_PX * swashXRate * clamp(1.6 * bulge, -1.0, 1.0);
            }
            float tau = fract(uFlowPhase + swashX + shift);
            float up = clamp(tau / SWASH_UP, 0.0, 1.0);
            float back = clamp((tau - SWASH_UP) / (SWASH_BACK - SWASH_UP), 0.0, 1.0);
            // (up fast from below the line and slowing down, back slow at first and then faster down below the line,
            // where it stays until the next wave)
            float span = reach + down;
            float run = tau < SWASH_UP ? span * (1.0 - (1.0 - up) * (1.0 - up)) - down : reach - span * back * back;
            // (following the crest: up from the line, where the crest arrives; the backwash below the line meets the
            // next crest, which pushes it up to the line again)
            if(uSwashFollow > 0.0)
                run = tau < SWASH_UP ? reach * (1.0 - (1.0 - up) * (1.0 - up))
                                     : max(reach - span * back * back, (tau - 1.0) * SURF_WAVE);
            float inFront = run - hs;
            // (a soft front: its outline must not show the triangles of the water layer)
            float soft = max(0.025, 0.7 * hsW);
            // (none on rock: the rock of the land at the fragment, also where the surf at rocky shores is off)
            float landRock = uSurfRock.x > 0.0 ? rock : surfRock(vSurf.zw);
            float s = clamp(swashAmount, 0.0, 1.0) * layerEnd
                      * (1.0 - smoothstep(SWASH_ROCK_FROM, SWASH_ROCK_TO, landRock)) * (1.0 - obstacleCalm);
            // The sheet: thicker behind, thin at the front, thinning out while it runs back
            float depth = clamp(inFront / max(0.5 * reach, 1e-3), 0.0, 1.0);
            swashA = s * smoothstep(0.0, soft, inFront) * (0.08 + 0.2 * depth) * (1.0 - 0.6 * back);
            // (water_swash: a body of water, thick behind the front, thinning less while it runs back)
            if(uSwashLook.x > 0.0)
                swashA = s * smoothstep(0.0, soft, inFront)
                         * min((0.08 + 0.2 * depth) * (1.0 + uSwashLook.x * (0.5 + depth)), SWASH_MAX_COVER)
                         * (1.0 - 0.6 * (1.0 - 0.5 * uSwashLook.z) * back);
            // Drained: below the mean line, above the front of the backwash the water is a thin sheet only
            if(run < 0.0)
            {
                float drained = SWASH_DRAIN * s * smoothstep(-soft, soft, -inFront);
                if(uSwashLook.z > 0.0)
                    drained *= 1.0 - uSwashLook.z;
                alpha *= 1.0 - drained;
            }
            swashDepth = depth;
            // Foam at its front while it runs up and back, broken bubbles left while it runs back
            float w = max(0.04, 1.2 * hsW);
            float fr = inFront / w;
            swashFoam = s * smoothstep(-soft, soft, inFront)
                        * (exp(-fr * fr) * (1.0 - 0.5 * back) + 0.35 * (1.0 - back) * smoothstep(1.0, 3.0, fr) * (1.0 - depth));
            // The foam of the water line runs on with the sheet (instead of ending at the water line, a tile edge,
            // while the wave runs on): full at the mean line, thinning up the beach and while the sheet runs back
            swashCarpet = s * smoothstep(0.0, soft, inFront) * (1.0 - 0.6 * back)
                          * (1.0 - smoothstep(0.0, max(0.8 * reach, 1e-3), hs));
            // Wet sand: under water from tau_w to tau_l of the cycle (inverse of the run), then drying
            float hr = clamp((hs + down) / max(span, 1e-3), 0.0, 1.0);
            float r = sqrt(1.0 - hr);
            float tauW = SWASH_UP * (1.0 - r);
            float tauL = SWASH_UP + (SWASH_BACK - SWASH_UP) * r;
            float since = tau >= tauL ? tau - tauL : (tau < tauW ? tau + 1.0 - tauL : 0.0);
            // (following the crest: up from the line; below it wet again once the next crest passes,
            // tau - 1 = hs / wave)
            if(uSwashFollow > 0.0)
            {
                tauW = hs > 0.0 ? SWASH_UP * (1.0 - sqrt(max(1.0 - hs / max(reach, 1e-3), 0.0))) : hs / SURF_WAVE;
                tauL = SWASH_UP + (SWASH_BACK - SWASH_UP) * sqrt(clamp((reach - hs) / max(span, 1e-3), 0.0, 1.0));
                since = tau >= tauL ? (tau < 1.0 + tauW ? tau - tauL : 0.0) : (tau < tauW ? tau + 1.0 - tauL : 0.0);
                // The foam of the crest runs on with the sheet: the water that crossed the line since the crest got
                // there spreads up to the front, so the place of the trail of the crest (its phase q) goes from tau at
                // the line to 0 at the front, the same as on the water at the line
                if(hs > 0.0 && inFront > 0.0)
                {
                    swashCrestQ = min(tau * clamp(1.0 - hs / run, 0.0, 1.0), SWASH_CREST_Q_MAX);
                    swashCrestN = floor(uFlowPhase + swashX);
                }
            }
            swashWet = s * (1.0 - pow(clamp(since / SWASH_DRY, 0.0, 1.0), 0.7)) * (1.0 - smoothstep(0.85, 1.0, hr));
            // (water_surf_stone: white water at the foot of a stone, wet ground there until it dries)
            if(obstacleBurstLand > 0.0)
            {
                swashFoam = max(swashFoam, obstacleBurstLand * layerEnd);
                swashWet = max(swashWet, min(2.0 * obstacleBurstLand, 1.0) * layerEnd);
            }
            // (water_surf_rock: the burst at the foot of the rock, white, and the rock it hit stays wet until it dries)
            if(rockBurst > 0.0)
            {
                float b = rockBurst * rockOpen * (1.0 - swamp) * (1.0 - edgeIce) * layerEnd
                          * (1.0 - smoothstep(0.0, ROCK_FOOT, hs));
                swashFoam = max(swashFoam, uSurfRock.y * b);
                swashWet = max(swashWet, min(2.0 * b, 1.0) * (1.0 - smoothstep(ROCK_FALL, 1.0, rockHit)));
            }
        }
#endif
#if WATER_AT == WATER_AT_EDGE_FILM
            // (water_swash: the front of the beach stays denser where the swash runs)
            if(uSwashLook.z > 0.0)
                clearUp *= 1.0 - uSwashLook.z * clamp(swashAmount, 0.0, 1.0) * kind.x;
#endif
#if WATER_AT == WATER_AT_NORMAL
    // Surf (water_surf, greenland only): breaking waves in lines along the shore (lines of equal shore distance, bent by
    // the still noise), rolling in with the surge, SURF_PER_CYCLE crests per cycle so they reach the water line when it
    // runs up. Only where open water lies in front (vSurf.y, not where a river flows), weaker at grass shores. The swell shows in the shading
    // from SURF_FROM nodes on, the crests turn white where they break and run out as lacy foam towards the shore.
    float surfAmount = 0.0;
    float surfFoam = 0.0;
    float surfSpray = 0.0;
    float lace = 0.0;
    float grain = 0.0;
    float surfZone = 0.0;
    float surfLace = 0.5;
    // (water_surf 4: the cells of the lace of the foam, foamCells)
    float laceBig = 0.3;
    float laceFine = 0.3;
    if(uSurf.x > 0.0)
    {
        surfAmount = uSurf.x * surfOpen * mix(SURF_LAND, 1.0, clamp(vSurf.x, 0.0, 1.0)) * (1.0 - swamp) * (1.0 - ice);
        if(rock > 0.0)
            surfAmount = uSurf.x * rockOpen * mix(mix(SURF_LAND, 1.0, clamp(vSurf.x, 0.0, 1.0)), uSurfRock.x, rock)
                         * (1.0 - swamp) * (1.0 - ice);
        // (zoomed far out the lines would get thinner than a few screen pixels)
        surfAmount *= 1.0 - smoothstep(0.12, 0.3, footprint / (SURF_WAVE * NODE_PX));
        // (water_surf_stone: the breakers end at the footprint of an obstacle, they do not run under it, and are calm
        // in its lee)
        surfAmount *= 1.0 - obstacleCalm;
        // (the smooth surf distance: the crests do not bend or shift at the triangle edges)
        float sd = surfD + 0.12 * stillA + 0.06 * stillB;
        // (from SURF_FROM nodes on nothing of the surf shows: no noise for the open sea)
        float surfFrom = uSurfLace > 0.0 ? SURF_LACE_FROM : SURF_FROM;
        if(surfAmount > 0.0 && sd < surfFrom)
        {
            float u = sd / SURF_WAVE + SURF_PER_CYCLE * (uFlowPhase + SURGE_SPREAD * (stillA + 0.5 * stillB));
            float q = fract(u);
            // (on the beach under the sheet of the swash that follows the crest: the foam it carries, see above)
            if(swashCrestQ >= 0.0)
            {
                q = swashCrestQ;
                u = swashCrestN + q;
            }
            // (one crest per cycle: the phase wraps by a whole crest, so nothing jumps when it does)
            float strength = 1.0;
            float env = smoothstep(surfFrom, surfFrom - 0.8, sd);
            // (the wave grows towards the break and collapses into foam behind it)
            float grow = env * (0.45 + 0.55 * smoothstep(surfFrom - 0.3, SURF_BREAK + 0.05, sd))
                         * smoothstep(SURF_BREAK - 0.4, SURF_BREAK + 0.05, sd);
            float dq = 0.05;
            float slope = (surfHeight(min(q + dq, 1.0)) - surfHeight(max(q - dq, 0.0))) / (min(q + dq, 1.0) - max(q - dq, 0.0));
            vec2 seaward = surfGrad / max(length(surfGrad), 0.3);
            grad += SURF_HEIGHT_PX * surfAmount * strength * grow * slope * seaward / (SURF_WAVE * NODE_PX);
            // Lacy foam: a fine noise carried with the surge
            lace = 0.65 * worldNoise(p * uBase[4] / uPeriod + uShift[4] + vec2(3.0, 7.0), uBase[4], uRot[4]).x
                   + 0.35 * worldNoise(p * uBase[5] / uPeriod + uShift[5] + vec2(5.0, 1.0), uBase[5], uRot[5]).x;
            // (the crests break in pieces along the shore, not as one long line)
            float pieces = worldNoise(warped * uBase[2] / uPeriod + vec2(9.0, 4.0), uBase[2], uRot[2].yx).x;
            strength *= 0.45 + 0.55 * smoothstep(-0.45, 0.35, pieces + 0.4 * stillB);
            // (water_surf 4: single waves, each one breaks only on stretches of the shore, others on other stretches)
            if(uSurfLace > 0.0)
            {
                // (the index of the wave goes on with the whole cycles: no wave changes its stretch when the phase wraps)
                float k0 = mod(floor(u) + uSurfCycle, SURF_LACE_WAVES);
                float k1 = mod(k0 + 1.0, SURF_LACE_WAVES);
                vec2 gp = warped * uBase[1] / uPeriod;
                float g0 = worldNoise(gp + vec2(3.7 * k0, 1.9 * k0), uBase[1], uRot[1]).x;
                float g1 = worldNoise(gp + vec2(3.7 * k1, 1.9 * k1), uBase[1], uRot[1]).x;
                float gate = smoothstep(-2.5 * SURF_LACE_GATE, SURF_LACE_GATE, mix(g0, g1, smoothstep(0.6, 1.0, q)));
                strength *= gate;
            }
            // White crest where a wave breaks, whitewater with a trail of foam on its back (seaward, q small) running
            // in from the break line, a few white caps on the crests just before it
            float c = min(q, 1.0 - q) / 0.09;
            float crestLine = exp(-c * c);
            float breakZone = smoothstep(SURF_BREAK + 0.45, SURF_BREAK - 0.05, sd);
            float caps = 0.3 * crestLine * smoothstep(SURF_BREAK + 1.0, SURF_BREAK + 0.45, sd) * (1.0 - breakZone);
            // (close to the water line the foam of the last waves stays: a lacy band the swash runs over)
            float swashZone = 1.0 - smoothstep(0.05, 0.35, sd);
            // (the trail ends at the crest in front of it, over about a pixel: no stairs along the front)
            float trail = mix(exp(-q / 0.4), 1.0, smoothstep(1.0 - max(surfDW / SURF_WAVE, 1e-3), 1.0, q));
            float cover = surfAmount * strength * (breakZone * (crestLine + 0.9 * trail) + caps + 0.6 * swashZone);
            // (water_surf_rock: the water churns white along the rock, most when a breaker hits)
            if(rock > 0.0)
                cover += rock * uSurfRock.y * rockOpen * (0.35 + 0.65 * smoothstep(0.0, ROCK_RISE, rockHit)
                                                          * (1.0 - smoothstep(ROCK_RISE, ROCK_FALL, rockHit)))
                         * (1.0 - smoothstep(0.0, 0.45, sd));
            float lace01 = clamp(0.5 + 0.7 * lace + 0.2 * detail, 0.0, 1.0);
            // (for the foam carried on by the sheet of the swash: the same cover and lace as here at the water line)
            surfZone = cover;
            surfLace = lace01;
            // Grain of the foam (bubbles), fixed to the water carried by the surge; fades out where it gets finer than
            // a few screen pixels
            grain = foamGrain(p, SURF_GRAIN_PX) * (1.0 - smoothstep(0.35, 0.7, footprint / SURF_GRAIN_PX));
            // (water_surf 4: the cells of the lace, their borders bent by the noise)
            if(uSurfLace > 0.0)
            {
                vec2 lp = p + 3.0 * vec2(lace, detail)
                          + 2.5 * vec2(grain, foamGrain(p.yx + vec2(17.0, 5.0), SURF_LACE_FINE_PX));
                laceBig = foamCells(lp, SURF_LACE_CELL_PX, 7.0);
                laceFine = foamCells(lp + vec2(1.7, 0.6), SURF_LACE_FINE_PX, 13.0);
            }
            // (dense at the crest, a lace with holes in the trail; a hard, grainy edge: whitewater, not a soft haze)
            float edge = SURF_FOAM_EDGE + 0.1 * smoothstep(0.35, 1.5, footprint / SURF_GRAIN_PX);
            surfFoam = smoothstep(SURF_FOAM_FROM - edge, SURF_FOAM_FROM + edge,
                                  cover * (0.25 + 0.95 * lace01) + SURF_FOAM_GRAIN * grain);
            // (water_surf 4: threads around holes instead of patches; the noise only thins them)
            if(uSurfLace > 0.0)
                surfFoam = foamLace(cover * (0.55 + 0.6 * lace01) + 0.5 * SURF_FOAM_GRAIN * grain, laceBig, laceFine,
                                    footprint);
            // Spray: a soft white haze over the crest where it breaks
            surfSpray = uSurf.y * surfAmount * strength * breakZone * (1.0 - smoothstep(SURF_BREAK - 0.3, SURF_BREAK - 0.1, sd) * 0.7)
                        * crestLine * (0.6 + 0.4 * smoothstep(-0.4, 0.4, lace + stillB));
            if(rock > 0.0)
                surfSpray += uSurfRock.w * rockBurst * rockOpen * (0.6 + 0.4 * smoothstep(-0.4, 0.4, lace + stillB));
        }
    }
    // (water_surf_stone: no waves under an obstacle, calmer ones in its lee: the normal, the crests and their foam, and
    // the pieces of the foam lines at the coast)
    if(obstacleCalm > 0.0)
    {
        grad *= 1.0 - obstacleCalm;
        lift *= 1.0 - obstacleCalm;
        crest *= 1.0 - obstacleCalm;
        capDens *= 1.0 - obstacleCalm;
        swell *= 1.0 - obstacleCalm;
        detail *= 1.0 - obstacleCalm;
    }
    // (and the crest that steepens before it on its side of the sea: the slope away from it)
    if(obstacleCrest != 0.0)
        grad += obstacleCrest * obstacleSeaDir;
#endif
#if WATER_AT == WATER_AT_COLOR
    if(uSurf.w > 0.0)
    {
        float t = smoothstep(0.2, 7.0, nodes);
        vec3 sea = mix(uSeaColor[0], uSeaColor[1], t);
        float beach = clamp(vSurf.x, 0.0, 1.0) * (1.0 - swamp);
        float shallowT = beach * (1.0 - smoothstep(0.05, 0.8, max(surfD, 0.0) + 0.2 * stillA + 0.1 * detail));
        sea = mix(sea, uSeaColor[2], shallowT);
        body = mix(body, sea * (0.9 + 0.2 * smoothstep(-0.6, 0.6, still)), uSurf.w * (1.0 - swamp));
    }
#endif
#if WATER_AT == WATER_AT_LIGHT
    // Open water (water_surf): fine ripples catch the light of the sky stronger, small glints of the sun on them
    float rippleOpen = uSurf.z * openWater;
    if(rippleOpen > 0.0)
    {
        vec3 ripple = normalize(vec3(-grad * (1.0 + 0.7 * rippleOpen), 1.0));
        float fresnel2 = 0.04 + 0.96 * pow(1.0 - max(dot(ripple, view), 0.0), 5.0);
        float sheen = (min(fresnel2 * 2.0, 0.7) - min(fresnel * 2.0, 0.6)) * (1.0 - 0.5 * coast);
        color = mix(color, sky, clamp(sheen * rippleOpen * (1.0 - swamp), -0.15, 0.25));
        color *= 1.0 + 0.15 * rippleOpen * (dot(ripple, light) - dot(normal, light)) * (1.0 - swamp);
        // (soft glints: a narrow lobe would light single pixels that blink from frame to frame)
        float sparkle = pow(max(dot(ripple, normalize(light + view)), 0.0), 90.0) * swellGlint;
        color += vec3(1.0, 0.97, 0.9) * sparkle * 0.25 * rippleOpen * (1.0 - swamp) * (1.0 - coast);
    }
#endif
#if WATER_AT == WATER_AT_FOAM
    // Surf: whitewater and spray (water_surf)
    if(surfAmount > 0.0)
    {
        // (water_surf 4: lighter, more turquoise, aerated water under the lace)
        if(uSurfLace > 0.0)
            color = mix(color, min(color * 1.15 + vec3(0.02, 0.07, 0.06), 1.0), 0.5 * smoothstep(0.1, 0.7, surfZone));
        color = mix(color, vec3(0.86, 0.91, 0.9) * (0.92 + 0.08 * grain), surfFoam * 0.8);
        color = mix(color, vec3(0.93, 0.95, 0.95), min(surfSpray, 1.0) * 0.35);
        // (water_surf_rock: the burst over the water, grainy white water)
        if(rockBurst > 0.0)
            color = mix(color, vec3(0.88, 0.92, 0.91) * (0.92 + 0.08 * grain),
                        min(uSurfRock.y * rockBurst * rockOpen * (1.0 - swamp) * (1.0 - ice)
                            * smoothstep(0.3, 0.48, 0.55 + 0.5 * lace + 0.3 * detail + 0.25 * grain), 1.0) * 0.9);
    }
    // (water_surf_stone: white water and spray at the foot of a stone, over the water, as a torn lace)
    if(obstacleBurst > 0.0)
        color = mix(color, vec3(0.9, 0.94, 0.93) * (0.92 + 0.08 * grain),
                    min(surfObstacleFoam(obstacleBurst, obstacleHit, obstacleSeaDir, footprint) * (1.0 - swamp)
                            * (1.0 - ice), 1.0) * 0.92);
#endif
#if WATER_AT == WATER_AT_EDGE_FOAM
        // Surf: a lace of foam where the water runs up the beach (water_surf)
        if(surfAmount > 0.0)
        {
            float swash = surfAmount * alpha * (1.0 - smoothstep(0.0, 0.1, edgeD)) * (0.45 + 0.55 * surgeUp)
                          * smoothstep(0.27, 0.43, 0.55 + 0.5 * lace + 0.3 * detail + 0.25 * grain);
            if(uSurfLace > 0.0)
                swash = foamLace(surfAmount * alpha * (1.0 - smoothstep(0.0, 0.1, edgeD)) * (0.45 + 0.55 * surgeUp)
                                   * (0.6 + 0.6 * clamp(0.5 + 0.5 * lace + 0.3 * detail, 0.0, 1.0)),
                                 laceBig, laceFine, footprint);
            color = mix(color, vec3(0.88, 0.92, 0.91), min(swash, 1.0) * 0.8);
        }
#endif
#if WATER_AT == WATER_AT_EDGE_SWASH_PASS
        if(swashAmount > 0.0 && uEdge > 1.5)
        {
            float wetSandA = 0.38 * swashWet * (1.0 - alpha);
            p = vec3(0.02, 0.025, 0.03) * wetSandA + p * (1.0 - wetSandA);
            a = wetSandA + a * (1.0 - wetSandA);
            // (thin and clear: lighter than the water, with the sky in it; the wet sand below carries it)
            vec3 sheet = mix(min(color * 1.3 + vec3(0.06, 0.1, 0.09), 1.0), vec3(0.78, 0.86, 0.88), 0.35);
            // (water_swash: the blue of the sea, lighter at the thin front, a little of the water's own color)
            if(uSwashLook.y > 0.0)
            {
                vec3 blue = mix(SWASH_BLUE_THIN, SWASH_BLUE_THICK, smoothstep(0.0, 0.8, swashDepth));
                blue = mix(blue, min(color * 1.1, 1.0), 0.3) * (0.92 + 0.16 * smoothstep(-0.5, 0.5, detail));
                sheet = mix(sheet, blue, uSwashLook.y);
            }
            p = sheet * swashA + p * (1.0 - swashA);
            a = swashA + a * (1.0 - swashA);
            float frothA = min(swashFoam * smoothstep(0.32, 0.48, 0.55 + 0.5 * lace + 0.3 * detail + 0.25 * grain), 1.0) * 0.85;
            // (water_surf 4: the front a dense lace, threads at its sides and behind it)
            if(uSurfLace > 0.0)
                frothA = 0.85
                         * foamLace(swashFoam * (0.7 + 0.6 * clamp(0.5 + 0.5 * lace + 0.3 * detail, 0.0, 1.0)), laceBig,
                                    laceFine, footprint);
            // (the foam of the water line carried on by the sheet: as the foam of the surf, its cover thinning)
            if(swashCarpet > 0.0 && uSurfLace > 0.0)
                frothA = max(frothA, 0.8 * swashCarpet
                                       * foamLace(surfZone * swashCarpet * (0.55 + 0.6 * surfLace), laceBig, laceFine,
                                                  footprint));
            else if(swashCarpet > 0.0)
            {
                float edge = SURF_FOAM_EDGE + 0.1 * smoothstep(0.35, 1.5, footprint / SURF_GRAIN_PX);
                frothA = max(frothA, 0.8 * swashCarpet
                                       * smoothstep(SURF_FOAM_FROM - edge, SURF_FOAM_FROM + edge,
                                                    surfZone * swashCarpet * (0.25 + 0.95 * surfLace)
                                                      + SURF_FOAM_GRAIN * grain));
            }
            p = vec3(0.88, 0.92, 0.91) * frothA + p * (1.0 - frothA);
            a = frothA + a * (1.0 - frothA);
            // (under the water, which the layer drew before)
            p *= 1.0 - alpha;
            a *= 1.0 - alpha;
            if(a <= 0.002)
                discard;
            gl_FragColor = vec4(p * vShade * uShadeScale / a, a);
            return;
        }
#endif
#endif
