// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: wake of the ships, foam along the hulls and the calm track (water_wake;
// waterSurface::PART_WAKE).
#if WATER_WAKE
#if WATER_AT == WATER_AT_DECL
// Wake of the ships (water_wake, prototype; graphicsMod::shipWake): (number of points, strength, age in game seconds at
// which it has run out, 0), 0 = as before. Points of the trails (shipWake::getPoints): ground position, distance behind
// the bow (0 starts a trail at a bow), age in game seconds
// (shipWake::MAX_POINTS)
const int WAKE_MAX_POINTS = 128;
uniform vec4 uWake;
uniform vec4 uWakePts[WAKE_MAX_POINTS];
// Wake of the ships (graphicsMod::shipWake): half width of the hull, growth of the half width of the V per ground pixel
// behind the bow (tan of the Kelvin angle of about 19.5 degrees), width of its arms, length of the ripples inside it,
// where the track behind the stern begins (ground pixels behind the bow)
const float WAKE_HULL_PX = 7.0;
const float WAKE_KELVIN = 0.354;
const float WAKE_ARM_PX = 2.2;
const float WAKE_RIPPLE_PX = 7.0;
const float WAKE_STERN_PX = 30.0;
// The track of the hull behind the stern: how much it calms the small waves, weakens the caustics of the natural sea
// and lightens the water, the density of the foam right at the stern and how fast it ends behind it (ground pixels),
// height and length of the transverse waves in it
const float WAKE_SLICK_CALM = 0.85;
const float WAKE_SLICK_LIGHT = 1.0;
const float WAKE_STERN_FOAM = 0.4;
const float WAKE_STERN_FOAM_PX = 10.0;
const float WAKE_TRANSVERSE = 0.05;
const float WAKE_TRANSVERSE_PX = 14.0;
// Length over which the V opens from a point at the bow to the width of the hull (ground pixels): it starts pointed in
// every direction of the ship, also sailing west or east, where nothing of the hull hides its tip
const float WAKE_BOW_RUN_PX = 8.0;
// Where the arms of the V have run out, and how far behind the stern the streak of the keel goes (ground pixels; a
// ship is about 40 long)
const float WAKE_ARM_END_PX = 140.0;
const float WAKE_KEEL_END_PX = 170.0;
// The foam along the waterline of the hull of a sailing ship (it hides the hard edge of the hull on the water): length of the hull from the bow (ground pixels), width of the band, density at the bow and aside
const float WAKE_HULL_LEN_PX = 40.0;
const float WAKE_HULL_HALF_PX = 3.0;
const float WAKE_HULL_FOAM_PX = 2.8;
const float WAKE_HULL_FOAM_BOW = 0.75;
const float WAKE_HULL_FOAM_SIDE = 0.5;
// Shortest difference across the wrapping map
vec2 wakeWrap(vec2 d)
{
    return d - uPeriod * floor(d / uPeriod + 0.5);
}
#endif
#if WATER_AT == WATER_AT_NORMAL
    // Wake of the ships (water_wake, prototype): along the trail of every sailing ship (uWakePts, from the bow back)
    // the Kelvin V from a point at the bow, wider the farther behind (in front of the stem a little foam), ripples
    // inside along its arms, and behind the stern the calm track of the hull: sailing ships have no propeller, so no
    // white streak of churned water there, but smoother water (the small waves damped, lighter, more
    // mirror-like) about as wide as the hull, wider and fading with the age, with a little foam right at the stern and
    // faint transverse waves. The foam is the lace of the surf (foamCells, foamLace) at the density of the wake: a
    // dense crest at the bow, threads behind that thin out with the age. The trail is read before the lighting (the
    // slick calms the normal), the foam is laid over the color further down
    float wake = 0.0;
    float rippleW = 0.0;
    float ripple = 0.0;
    if(uWake.x > 1.5)
    {
        vec2 transverse = vec2(0.0);
        for(int k = 0; k < WAKE_MAX_POINTS - 1; k++)
        {
            if(float(k) + 1.5 > uWake.x)
                break;
            vec4 b = uWakePts[k + 1];
            // (b starts the next trail)
            if(b.z <= 0.0)
                continue;
            vec4 a = uWakePts[k];
            vec2 rel = wakeWrap(vGround - a.xy);
            vec2 ab = wakeWrap(b.xy - a.xy);
            // (a segment without length has no direction: across and along it would be 0 everywhere, the wake on the
            // whole screen; shipWake::MIN_SEGMENT_PX skips such points already)
            if(dot(ab, ab) < 1e-4)
                continue;
            float len = max(length(ab), 1e-2);
            vec2 dir = ab / len;
            // (distance along the segment and across it, not to its end points: no rings around the points of the
            // trail; a little beyond the ends, so the arms go on across a bend; in front of the bow only its stem)
            float u = dot(rel, dir);
            float bow = a.z <= 0.0 ? 1.0 : 0.0;
            if(u < -mix(0.25 * len, 2.5 * WAKE_ARM_PX, bow) || u > 1.25 * len)
                continue;
            float t = clamp(u / len, 0.0, 1.0);
            float along = mix(a.z, b.z, t);
            float age = mix(a.w, b.w, t);
            float spread = WAKE_HULL_PX * (1.0 - exp(-along / WAKE_BOW_RUN_PX)) + WAKE_KELVIN * along;
            float armW = WAKE_ARM_PX + 0.02 * along;
            float lat = abs(rel.x * dir.y - rel.y * dir.x);
            // (ahead of the bow: the foam at the stem)
            if(u < 0.0)
                lat = length(rel);
            if(lat > spread + 2.5 * armW || age >= uWake.z || along > WAKE_ARM_END_PX + WAKE_KEEL_END_PX)
                continue;
            float life = 1.0 - smoothstep(0.3 * uWake.z, uWake.z, age);
            // (the arms: foam where the waves of the V break, dense at the bow, threads behind; run out after a few
            // lengths of the ship)
            float x = (lat - spread) / armW;
            float armEnd = 1.0 - smoothstep(0.4 * WAKE_ARM_END_PX, WAKE_ARM_END_PX, along);
            float arm = exp(-x * x) * (0.4 + 0.6 * exp(-along / 45.0)) * armEnd;
            // (the track of the hull behind the stern: calm water about as wide as the hull, wider and fainter behind;
            // a little foam only right at the stern)
            float behind = along - WAKE_STERN_PX;
            float track = smoothstep(0.6 * WAKE_STERN_PX, WAKE_STERN_PX, along)
                          * (1.0 - smoothstep(0.3 * WAKE_KEEL_END_PX, WAKE_KEEL_END_PX, behind));
            float trackW = WAKE_HULL_PX + 0.06 * max(behind, 0.0);
            float trackCalm = track * (1.0 - smoothstep(0.55 * trackW, 1.2 * trackW, lat))
                         * (1.0 - 0.6 * smoothstep(0.0, WAKE_KEEL_END_PX, behind));
            float keelW = 0.45 * WAKE_HULL_PX + 0.05 * along;
            float stern = exp(-(lat * lat) / (keelW * keelW)) * track * WAKE_STERN_FOAM
                          * exp(-max(behind, 0.0) / WAKE_STERN_FOAM_PX);
            // (the foam at the waterline of the hull: a band around its outline that is densest at the bow, thins out
            // aside and runs over into the foam at the stern; the sprite of the ship lies over the inner half of it)
            float hs = along / WAKE_HULL_LEN_PX;
            float hullHalf = WAKE_HULL_HALF_PX * sqrt(clamp(4.0 * hs, 0.0, 1.0)) * (1.0 - 0.45 * smoothstep(0.7, 1.0, hs));
            float hx = (lat - hullHalf + 0.5) / WAKE_HULL_FOAM_PX;
            float hull = exp(-hx * hx) * mix(WAKE_HULL_FOAM_SIDE, WAKE_HULL_FOAM_BOW, exp(-along / 12.0))
                         * (1.0 - smoothstep(0.9, 1.3, hs));
            wake = max(wake, life * max(max(arm, stern), hull));
            if(life * trackCalm > slick)
            {
                slick = life * trackCalm;
                // (faint transverse waves inside the track, their crests across the course)
                transverse = dir * WAKE_TRANSVERSE * cos(6.2831853 * along / WAKE_TRANSVERSE_PX)
                             * smoothstep(0.0, 2.0 * WAKE_TRANSVERSE_PX, behind);
            }
            // (ripples inside the V, their crests along its arms, a few wave lengths deep)
            float rw = life * armEnd * smoothstep(spread + armW, spread - armW, lat)
                       * (1.0 - smoothstep(spread - 4.0 * WAKE_RIPPLE_PX, spread - 2.0 * WAKE_RIPPLE_PX, lat))
                       * smoothstep(0.0, 8.0, along);
            if(rw > rippleW)
            {
                rippleW = rw;
                ripple = sin(6.2831853 * (spread - lat) / WAKE_RIPPLE_PX);
            }
        }
        float wakeOn = uWake.y * (1.0 - swamp) * (1.0 - ice);
        wake *= wakeOn;
        rippleW *= wakeOn * (1.0 - smoothstep(0.3, 0.6, footprint / WAKE_RIPPLE_PX));
        slick *= wakeOn;
        // (the calm track: the small waves damped, the faint transverse waves on it)
        grad = grad * (1.0 - WAKE_SLICK_CALM * slick)
               + slick * transverse * (1.0 - smoothstep(0.3, 0.6, footprint / WAKE_TRANSVERSE_PX));
    }
#endif
#if WATER_AT == WATER_AT_FOAM
    // Wake of the ships (see above): the foam of the arms and at the stern, the calm track lighter
    if(wake > 0.0 || rippleW > 0.0 || slick > 0.0)
    {
        float wakeGrain = foamGrain(vGround, SURF_GRAIN_PX) * (1.0 - smoothstep(0.35, 0.7, footprint / SURF_GRAIN_PX));
        vec2 lp = warped + 2.5 * vec2(wakeGrain, foamGrain(vGround.yx + vec2(17.0, 5.0), SURF_LACE_FINE_PX));
        float wakeFoam = foamLace(wake + 0.5 * SURF_FOAM_GRAIN * wakeGrain, foamCells(lp, SURF_LACE_CELL_PX, 23.0),
                                  foamCells(lp + vec2(1.7, 0.6), SURF_LACE_FINE_PX, 29.0), footprint);
        // (the smooth water of the track mirrors the sky: a little lighter)
        color = mix(color, min(color * 1.08 + vec3(0.01, 0.025, 0.03), 1.0), WAKE_SLICK_LIGHT * slick);
        // (lighter, aerated water under the foam, the ripples in the shading)
        color = mix(color, min(color * 1.15 + vec3(0.02, 0.07, 0.06), 1.0), 0.5 * smoothstep(0.1, 0.7, wake));
        color *= 1.0 + 0.08 * rippleW * ripple;
        color = mix(color, vec3(0.86, 0.91, 0.9) * (0.92 + 0.08 * wakeGrain), wakeFoam * 0.85);
    }
#endif
#endif
