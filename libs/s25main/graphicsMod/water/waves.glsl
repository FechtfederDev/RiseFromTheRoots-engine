// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: wave trains and the swell of the open sea with its whitecaps
// (water_waves; waterSurface::PART_WAVES).
#if WATER_WAVES
#if WATER_AT == WATER_AT_DECL
// Wave trains: two slowly drifting noise layers choose where they run, crests of one wave with the wave vector uTrainK
// (a whole number of waves across the map) and the phase uTrainPhase
uniform vec2 uTrainBase[2];
uniform vec2 uTrainRot[2];
uniform vec2 uTrainShift[2];
uniform vec2 uTrainK;
uniform float uTrainPhase;
// Wave trains: 0 none, 0.5 rare, 1 more and stronger with foam on the crests
uniform float uWaves;
// Swell of the open sea (water_waves 3, prototype; waterSurface::getSwellK, getSwellPhases, getSwellDrift): (strength,
// -, -, -), 0 = as before; wave vectors and phases of its waves, offset of its whitecaps in ground pixels, offset of
// their stretched streaks (waterSurface::getSwellCapShift, steady where the drift wraps around the map)
uniform vec4 uSwell;
uniform vec2 uSwellK[4];
uniform float uSwellPhase[4];
uniform vec2 uSwellDrift;
uniform vec2 uSwellCapShift;
// Swell of the open sea (water_waves 3, prototype): steepest slope of each wave (the longest first), share of the
// strength left at zoom 0.5, crest (0..1, the waves piled up) from which whitecaps form, share of the glints of the
// small waves left in the troughs of the swell, share of the small waves left in its troughs
const vec4 SWELL_SLOPE = vec4(0.6, 0.45, 0.32, 0.2);
const float SWELL_FAR = 0.65;
const float SWELL_CAP_FROM = 0.42;
const float SWELL_GLINT = 0.25;
const float SWELL_CHOP = 0.55;
// (the density of the whitecaps at the back of a crest this much and at its front this much of the mean)
const vec2 SWELL_CAP_BACK_FRONT = vec2(0.3, 1.7);
// Foam of the whitecaps (swellCapFoam; the cells of the lace of the surf would read as a regular grid on a broad
// crest): sizes of the coarse, middle and fine streaks in ground pixels, how much shorter
// they are across the crest than along it, how far and on which cells the streaks are bent (ground pixels), the
// density from which the foam is closed and how much the streaks shift it
const vec3 SWELL_CAP_STREAK_PX = vec3(20.0, 9.0, 4.0);
const float SWELL_CAP_STRETCH = 2.6; // waterSurface::SWELL_CAP_STRETCH
const float SWELL_CAP_WARP_PX = 6.0;
const float SWELL_CAP_WARP_CELL_PX = 32.0;
const float SWELL_CAP_COVER = 0.28;
const float SWELL_CAP_NOISE = 0.55;
const float SWELL_CAP_PORE_PX = 6.0;
// One octave of the streaks of the whitecaps: foamGrain, faded out where it gets finer than a few screen pixels
float swellCapOctave(vec2 q, float sizePx, float footprint)
{
    return foamGrain(q, sizePx) * (1.0 - smoothstep(0.3, 0.7, footprint / sizePx));
}
// Foam of the whitecaps (water_waves 3) at the density dens on the ground position cp, dir the direction the swell
// runs (the same everywhere): closed where it is dense, with streaks along the crest, frayed and torn into streaks
// where it thins out; bent by a coarse warp, so no streak runs parallel to the next and there are no cells. Cover
// (0..1) and brightness of the foam
vec2 swellCapFoam(float dens, vec2 cp, vec2 dir, float footprint)
{
    vec2 p = cp
             + SWELL_CAP_WARP_PX
                 * vec2(foamGrain(cp, SWELL_CAP_WARP_CELL_PX), foamGrain(cp + vec2(31.0, 17.0), SWELL_CAP_WARP_CELL_PX));
    // (squeezed across the crest: streaks along it; the stretch does not wrap with the map, uSwellCapShift moves it
    // back where the drift in cp wraps)
    vec2 q = p + dir * dot(p, dir) * (SWELL_CAP_STRETCH - 1.0) + uSwellCapShift;
    // (the streaks are SWELL_CAP_STRETCH times finer across the crest: faded out by that)
    float across = footprint * SWELL_CAP_STRETCH;
    float coarse = swellCapOctave(q, SWELL_CAP_STREAK_PX.x, across);
    float middle = swellCapOctave(q + vec2(5.3, 2.1), SWELL_CAP_STREAK_PX.y, across);
    float fine = swellCapOctave(q + vec2(2.9, 7.7), SWELL_CAP_STREAK_PX.z, across);
    // (wisps at the edge, finer than the streaks)
    float wisp = swellCapOctave(q + vec2(8.3, 3.7), SWELL_CAP_STREAK_PX.z * 0.55, across);
    // (soft edge, frayed by the fine streaks; softer zoomed out, where they are gone)
    float soft = 0.025 + 0.08 * smoothstep(0.5, 2.0, footprint);
    float d = dens + SWELL_CAP_NOISE * (0.4 * coarse + 0.3 * middle + 0.3 * fine) + 0.1 * wisp;
    float cover = smoothstep(SWELL_CAP_COVER - soft, SWELL_CAP_COVER + soft, d);
    // (where it thins: torn by irregular pores of two sizes, no cells; thin foam lets the water through)
    float thick = smoothstep(0.0, 0.3, d - SWELL_CAP_COVER);
    float pore = swellCapOctave(p + vec2(6.1, 9.4), SWELL_CAP_PORE_PX, footprint)
                 + 0.5 * swellCapOctave(p + vec2(1.9, 4.6), 0.5 * SWELL_CAP_PORE_PX, footprint);
    cover *= 1.0 - 0.8 * smoothstep(0.2, 0.5, pore) * (1.0 - smoothstep(0.1, 0.35, d - SWELL_CAP_COVER));
    cover *= mix(0.6, 1.0, thick);
    // Brightness: streaks along the crest and a fine grain of bubbles, darker where the foam thins
    float grain = swellCapOctave(p + vec2(4.1, 1.3), SURF_GRAIN_PX * 0.7, footprint);
    float shade = 0.83 + 0.05 * middle + 0.05 * fine + 0.08 * grain + 0.08 * thick;
    return vec2(cover, shade);
}
#endif
#if WATER_AT == WATER_AT_NORMAL
    // Wave trains: crests of one long wave where the slowly drifting noise of the trains is high, not at the shore
    if(uWaves > 0.0)
    {
        float m = 0.65 * worldNoise(vGround * uTrainBase[0] / uPeriod + uTrainShift[0], uTrainBase[0], uTrainRot[0]).x
                  + 0.35 * worldNoise(vGround * uTrainBase[1] / uPeriod + uTrainShift[1], uTrainBase[1], uTrainRot[1]).x;
        // Share of the water with trains (train > 0.5): about 30 % (uWaves 0.5), 50 % (uWaves 1)
        float from = 0.246 - 0.364 * uWaves;
        float wavePx = 6.2831853 / length(uTrainK);
        float train = smoothstep(from, from + 0.22, m) * smoothstep(0.08, 0.3, vShore)
                      * (1.0 - smoothstep(0.15, 0.45, footprint / wavePx)) * (1.0 - coast) * (1.0 - swamp) * openWater;
        float theta = dot(uTrainK, vGround) - uTrainPhase + 1.4 * still;
        float s = 0.5 + 0.5 * sin(theta);
        // Height (1.2 + 1.8 uWaves) * s^3: sharp crests, flat troughs
        grad += (1.2 + 1.8 * uWaves) * train * 1.5 * s * s * cos(theta) * uTrainK;
        // Crests a little lighter than the troughs
        lift = train * (s * s * s - 0.3) * (0.14 + 0.06 * uWaves);
        // Foam on the strongest parts of the crests, in long soft patches along them
        crest = smoothstep(0.4, 1.0, train) * smoothstep(0.72, 1.0, s) * smoothstep(0.0, 0.8, 0.6 * swell + 0.5 * still);
    }
    // Swell of the open sea (water_waves 3, prototype; a structure of waves on the high sea instead of the
    // trains): a sum of a few long waves from slightly different directions, so the crests are short and
    // irregular, with sharp crests (only in the shading), each in patches of the slowly drifting group noise of the
    // trains (wave 0 and 2, 1 and 3 where the other is weak), so the sea never shows one even pattern. Whitecaps only
    // where the crests pile up.
    if(uSwell.x > 0.0)
    {
        float gA = worldNoise(vGround * uTrainBase[0] / uPeriod + uTrainShift[0], uTrainBase[0], uTrainRot[0]).x;
        float gB = worldNoise(vGround * uTrainBase[1] / uPeriod + uTrainShift[1], uTrainBase[1], uTrainRot[1]).x;
        float openSea = smoothstep(0.08, 0.4, vShore) * (1.0 - coast) * (1.0 - swamp) * openWater;
        // (calmer zoomed out: zoom 0.5 has a footprint of 2 ground pixels)
        float amp = uSwell.x * openSea * mix(1.0, SWELL_FAR, smoothstep(1.0, 2.0, footprint));
        float pile = 0.0;
        float front = 0.0;
        vec2 swellGrad = vec2(0.0);
        for(int i = 0; i < 4; i++)
        {
            float k = length(uSwellK[i]);
            float g = (i == 0) ? gA : (i == 1) ? gB : (i == 2) ? -gA : -gB;
            float env = clamp(0.6 + 0.9 * g, 0.15, 1.2);
            float theta = dot(uSwellK[i], vGround) - uSwellPhase[i] + (1.1 + 0.3 * float(i)) * still
                          + 0.8 * ((i == 1 || i == 3) ? stillA : stillB);
            float s = 0.5 + 0.5 * sin(theta);
            // Height s^3: sharp crests, flat troughs; scaled so SWELL_SLOPE is the steepest slope
            swellGrad += amp * env * SWELL_SLOPE[i] * 2.05 * s * s * cos(theta) * uSwellK[i] / k;
            pile += env * SWELL_SLOPE[i] * s * s * s;
            // (front of the crest in the direction the swell runs (cos < 0), weighted by how much the wave piles up)
            float wCap = env * SWELL_SLOPE[i] * s * s * s;
            front -= wCap * cos(theta);
        }
        front /= max(pile, 0.001);
        pile /= SWELL_SLOPE.x + SWELL_SLOPE.y + SWELL_SLOPE.z + SWELL_SLOPE.w;
        // (the small waves calmer in the troughs, choppy on the crests: not one even pattern)
        float chop = SWELL_CHOP + (1.15 - SWELL_CHOP) * smoothstep(0.15, 0.55, pile);
        grad = grad * mix(1.0, chop, min(amp, 1.0)) + swellGrad;
        // Crests a little lighter than the troughs
        lift += amp * (pile - 0.3) * 0.35;
        // (the sun glitters on the crests, not evenly everywhere: fewer single bright flecks)
        swellGlint = mix(1.0, SWELL_GLINT + (1.0 - SWELL_GLINT) * smoothstep(0.3, 0.7, pile), min(amp, 1.0));
        // (lace, not a closed white band: at most a mean density; broken along the crest by the small waves; fewer
        // zoomed out)
        capDens = amp * 0.56 * smoothstep(SWELL_CAP_FROM, SWELL_CAP_FROM + 0.18, pile + 0.08 * detail)
                  * smoothstep(-0.5, 0.3, swell + 0.7 * detail) * (1.0 - 0.6 * smoothstep(1.0, 2.0, footprint));
        // (dense and closed at the front, thinning to threads behind it: the age of the foam)
        capDens *= mix(SWELL_CAP_BACK_FRONT.x, SWELL_CAP_BACK_FRONT.y, smoothstep(-0.8, 0.4, front));
    }
#endif
#if WATER_AT == WATER_AT_CRESTS
    color = mix(color, foamColor, crest * smoothstep(-0.5, 0.5, detail) * 0.4 * uWaves * uWaves);
    // Whitecaps of the swell (water_waves 3): the lace of the surf foam (foamCells, foamLace) at the density of the
    // piled up crests, carried with the swell
    if(capDens > 0.0)
    {
        vec2 cp = warped - uSwellDrift + 3.0 * vec2(stillB, detail);
        // (streaks along the crest: across the mean direction of the swell, the same everywhere)
        vec2 capDir = normalize(uSwellK[0] + uSwellK[1] + uSwellK[2] + uSwellK[3]);
        vec2 cap = swellCapFoam(capDens, cp, capDir, footprint);
        // (aerated, lighter water under it)
        color = mix(color, min(color * 1.2 + vec3(0.03, 0.07, 0.07), 1.0), 0.55 * smoothstep(0.0, 0.6, capDens));
        color = mix(color, vec3(0.86, 0.91, 0.9) * cap.y, cap.x * 0.95);
    }
#endif
#endif
