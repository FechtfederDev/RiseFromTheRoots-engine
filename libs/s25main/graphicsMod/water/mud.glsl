// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: the mud of the wasteland, its shore and the toxic and living mud
// (water_mud_shore, water_toxic; waterSurface::PART_MUD).
#if WATER_MUD
#if WATER_AT == WATER_AT_DECL
// Water profile of the landscape: 1 mud instead of water (wasteland), height of the wave layers, strength of the foam
uniform float uMud;
// Mud of the wasteland (waterSurface::setToxic): uToxic = (share of the cells hosting events, opacity, share of the
// events that are fountains, time in seconds modulo 4096), uMudSize = size of the events
uniform vec4 uToxic;
uniform float uMudSize;
// Shore of the mud at the sand (waterSurface::MUD_SHORE_STAGES): (1: no light rim, extra softness of the edge,
// transparency at the front)
uniform vec3 uMudShore;
// Living mud (waterSurface::MUD_LIFE_STAGES, water_toxic 4, 5): see mudLife, 0 = as before
uniform vec4 uMudLife;
// The noise of the layers 1 and 2 of the waves over one map period, baked once (worldNoise::bake, red: layer 1, alpha:
// layer 2 mirrored), read with the position over the period instead of hashing the lattice again for every tap of the
// streaks of the mud; uMudNoiseOn 0 = not there, the streaks hash as before
uniform sampler2D uMudNoise;
uniform float uMudNoiseOn;
// Mud: brightness of the whole mud (waterSurface::MUD_BRIGHTNESS)
const float MUD_BRIGHTNESS = 1.12;
// Toxic mud (waterSurface::TOXIC_STAGES): the ground is divided into cells fixed to the world (a whole number across
// the map); a share of them hosts one event per cycle of 9 to 17 seconds, its spot, kind and size drawn anew per
// cycle: a bubble that rises and bursts into a ring and a wisp of gas, or a small fountain of gas with a jet, droplets
// and puffs. Everything follows from the world position and the game time, nothing moves in a still image. Measures
// in world pixels on the screen (the ground is foreshortened: y on the ground is 1.73 times the screen height).
const float TOXIC_CELL = 160.0;
const float TOXIC_PERIOD_MIN = 9.0;
const float TOXIC_PERIOD_MAX = 17.0;
const float TOXIC_BUBBLE = 0.8;
const float TOXIC_JET = 1.1;
const float TOXIC_SHORE = 0.4;
const float TOXIC_SHORE_FADE = 0.6;
const vec3 TOXIC_LIGHT = vec3(0.62, 0.8, 0.22);
const vec3 TOXIC_GAS = vec3(0.64, 0.72, 0.38);
float ellipseRing(float len, float radius, float width, float aa)
{
    return 1.0 - smoothstep(width, width + aa, abs(len - radius));
}
vec3 toxicMud(vec3 color, float nodesOut, float footprint)
{
    vec2 cells = max(floor(uPeriod / TOXIC_CELL + 0.5), 1.0);
    vec2 q = vGround / uPeriod * cells;
    vec2 ci = floor(q);
    vec2 f = q - ci;
    vec2 c = mod(ci, cells);
    if(hashUnit(c + vec2(71.0, 5.0)) >= uToxic.x)
        return color;
    float shoreFade = smoothstep(TOXIC_SHORE, TOXIC_SHORE + TOXIC_SHORE_FADE, nodesOut);
    if(shoreFade <= 0.0)
        return color;
    float period = mix(TOXIC_PERIOD_MIN, TOXIC_PERIOD_MAX, hashUnit(c + vec2(3.0, 97.0)));
    float tt = uToxic.w / period + hashUnit(c + vec2(41.0, 13.0));
    float cyc = floor(tt);
    float life = (tt - cyc) * period;
    vec2 s = c + vec2(cyc * 7.31, cyc * 3.17);
    bool fountain = hashUnit(s + vec2(19.0, 23.0)) < uToxic.z;
    float dur = fountain ? TOXIC_JET : TOXIC_BUBBLE;
    if(life >= dur)
        return color;
    vec2 at = vec2(0.3 + 0.4 * hashUnit(s + vec2(5.0, 7.0)), 0.45 + 0.25 * hashUnit(s + vec2(11.0, 2.0)));
    vec2 pg = (f - at) * TOXIC_CELL;
    float size = uMudSize * (0.8 + 0.5 * hashUnit(s + vec2(2.0, 31.0)));
    if(abs(pg.x) > 40.0 * size || pg.y > 30.0 * size || pg.y < -90.0 * size)
        return color;
    vec2 ps = vec2(pg.x, pg.y / GROUND_Y_SCALE);
    float aa = footprint;
    float u = life / dur;
    float opacity = uToxic.y * shoreFade;
    vec3 result = color;
    if(!fountain)
    {
        float radius = 5.0 * size;
        if(u < 0.7)
        {
            // Dome: grows, lighter inside, dark outline, lit rim and highlight towards the sun on the screen (top left)
            float t = u / 0.7;
            float r = radius * (0.35 + 0.65 * (1.0 - (1.0 - t) * (1.0 - t)));
            float len = length(pg);
            float d = len / r;
            float w = aa / r;
            float inside = 1.0 - smoothstep(1.0 - w, 1.0 + w, d);
            vec3 body = mix(color * 1.3, TOXIC_LIGHT * 0.5, 0.35);
            result = mix(result, body, 0.6 * inside * opacity);
            float outline = smoothstep(0.78, 0.96, d) * inside;
            result = mix(result, color * 0.45, 0.7 * outline * opacity);
            vec2 toSun = normalize(SUN_ON_SCREEN * vec2(1.0, GROUND_Y_SCALE));
            float lit = smoothstep(0.1, 0.8, dot(pg / max(len, 1e-3), toSun));
            result = mix(result, TOXIC_LIGHT, 0.55 * outline * lit * opacity);
            float hd = length(pg - 0.53 * r * toSun) / (0.24 * r + aa);
            result = mix(result, vec3(0.9, 1.0, 0.7), 0.85 * (1.0 - smoothstep(0.6, 1.0, hd)) * inside * opacity);
        } else
        {
            // Burst: a ring runs out over the mud, a wisp of gas rises
            float t = (u - 0.7) / 0.3;
            float rr = radius * (1.0 + 1.3 * t);
            float ring = ellipseRing(length(pg), rr, 0.8 * size, aa) * (1.0 - t);
            result = mix(result, TOXIC_LIGHT * 0.7, 0.55 * ring * opacity);
            float rad = (3.0 + 4.0 * t) * size;
            float wisp = (1.0 - smoothstep(0.0, 1.0, length(ps - vec2(0.0, -3.0 * size - 6.0 * t)) / rad)) * (1.0 - t);
            result = mix(result, TOXIC_GAS, 0.3 * wisp * opacity);
        }
    } else
    {
        float peak = 13.0 * size;
        float height = peak * sin(min(u / 0.5, 1.0) * 1.5708) * (1.0 - smoothstep(0.55, 0.8, u));
        // Ring around the foot
        float foot = ellipseRing(length(pg), (2.0 + 12.0 * u) * size, 0.7 * size, aa) * (1.0 - u);
        result = mix(result, TOXIC_LIGHT * 0.7, 0.45 * foot * opacity);
        // Jet: narrow, tapering, pale
        float up = -ps.y;
        float along = clamp(up / max(height, 1e-3), 0.0, 1.0);
        float width = mix(1.1, 0.35, along) * size;
        float jet = (1.0 - smoothstep(0.55 * width, width + aa, abs(ps.x))) * smoothstep(-aa, aa, up)
                    * smoothstep(-aa, aa, height - up) * smoothstep(0.5, 2.0, height);
        result = mix(result, mix(TOXIC_GAS * 1.15, vec3(0.88, 0.96, 0.58), 0.5), mix(0.8, 0.3, along) * jet * opacity);
        // Droplets on parabolas
        for(int k = 0; k < 4; k++)
        {
            float fk = float(k);
            float vx = (hashUnit(s + vec2(50.0 + 3.1 * fk, 8.0)) - 0.5) * 16.0 * size;
            float vy = (34.0 + 22.0 * hashUnit(s + vec2(60.0 + 3.1 * fk, 9.0))) * size;
            float yu = vy * life - 45.0 * size * life * life;
            if(yu >= 0.0)
            {
                float dd = length(ps - vec2(vx * life, -yu));
                float rad = 0.7 * size;
                result = mix(result, vec3(0.8, 0.92, 0.5),
                             0.8 * (1.0 - smoothstep(0.5 * rad, rad + aa, dd)) * (1.0 - smoothstep(0.55, 0.95, u)) * opacity);
            }
        }
        // Puffs of gas: grow, rise, fade
        for(int k = 0; k < 2; k++)
        {
            float start = 0.25 + 0.15 * float(k);
            float tp = (life - start) / (TOXIC_JET - start);
            if(tp > 0.0)
            {
                float jitter = (hashUnit(s + vec2(70.0 + float(k), 4.0)) - 0.5) * 6.0 * size;
                float rad = (3.0 + 6.0 * tp) * size;
                vec2 pc = vec2(jitter, -(peak * 0.85 + 9.0 * tp * size));
                float puff = (1.0 - smoothstep(0.3, 1.0, length(ps - pc) / rad)) * (1.0 - tp) * smoothstep(0.0, 0.2, tp);
                result = mix(result, TOXIC_GAS, 0.4 * puff * opacity);
            }
        }
    }
    return result;
}
// Living mud (water_toxic 4, 5, waterSurface::MUD_LIFE_STAGES, prototype): uMudLife = (marbling and crust on the
// shore, drifting crusts, bubbles with rings, time in seconds modulo 4096). The mud flows in slow swirls: the velocity
// is the curl of a coarse noise (no sources, no sinks), turning slowly over minutes; two phases of a flow map shifted
// by half a cycle carry the pattern along it and blend where the other one restarts (the cycle divides 4096 s, the
// offsets per cycle repeat with it: no jump when the time wraps). Slower at the shore, the mud sticks to the bank.
const float MUD_FLOW_CYCLE = 32.0;
const float MUD_FLOW_PSI = 110.0;
const float MUD_NOISE_RANGE = 1.5;
const float MUD_CRUST_CYCLE = 128.0;
const float MUD_RING_CELL = 120.0;
vec2 mudFlow(float nodesOut)
{
    float a = 6.2831853 * uMudLife.w / 1024.0;
    vec2 perPx = uBase[0] / uPeriod;
    vec3 n = worldNoise(vGround * perPx + vec2(31.0, 17.0) + 0.6 * vec2(cos(a), sin(a)), uBase[0], uRot[0]);
    vec2 g = n.yz * perPx;
    return vec2(g.y, -g.x) * MUD_FLOW_PSI * smoothstep(0.0, 1.2, nodesOut);
}
// Streaks at a position carried back along the flow: noise on two scales averaged along the direction of the flow (a
// short line integral), so they are long and thin along the swirls, soft across; no patches of one size (they
// would look like camouflage)
float mudStreaks(vec2 p, float k, vec2 dir)
{
    vec2 o = k * vec2(1.37, 2.61);
    float a = 0.0;
    float b = 0.0;
    for(int i = 0; i < 4; i++)
    {
        float s = (float(i) - 1.5) / 1.5;
        if(uMudNoiseOn > 0.5)
        {
            a += (texture2D(uMudNoise, (p + dir * (130.0 * s)) / uPeriod + o / uBase[1]).r * 2.0 - 1.0) * MUD_NOISE_RANGE;
            b += (texture2D(uMudNoise, (p + dir * (75.0 * s)) / uPeriod + o.yx / uBase[2]).a * 2.0 - 1.0) * MUD_NOISE_RANGE;
        } else
        {
            a += worldNoise((p + dir * (130.0 * s)) * uBase[1] / uPeriod + o, uBase[1], uRot[1]).x;
            b += worldNoise((p + dir * (75.0 * s)) * uBase[2] / uPeriod + o.yx, uBase[2], uRot[2].yx).x;
        }
    }
    return 0.4 * a + 0.25 * b;
}
// Crusts and mats of algae at a position carried back along the flow, two scales of noise (only used near the shore)
float mudCrusts(vec2 p, float k)
{
    vec2 o = k * vec2(1.37, 2.61);
    return 0.5 * worldNoise(p * uBase[4] / uPeriod + vec2(7.0, 3.0) + o, uBase[4], uRot[4]).x
           + 0.5 * worldNoise(p * uBase[5] / uPeriod + vec2(2.0, 9.0) + o.yx, uBase[5], uRot[5].yx).x;
}
vec3 mudLife(vec3 mud, float luma, float nodesOut, float still)
{
    vec2 flow = mudFlow(nodesOut);
    // (the length of the streaks shrinks with the speed: a normalized direction flips at the centers of the swirls and
    // at the slow shore, the streaks met there in stars)
    vec2 dir = flow / (length(flow) + 1.2);
    vec2 v = flow * MUD_FLOW_CYCLE;
    float t = uMudLife.w / MUD_FLOW_CYCLE;
    float ph0 = fract(t);
    float ph1 = fract(t + 0.5);
    vec2 p0 = vGround - v * ph0;
    vec2 p1 = vGround - v * ph1;
    float k0 = mod(floor(t), 128.0);
    float k1 = mod(floor(t + 0.5), 128.0);
    float m0 = mudStreaks(p0, k0, dir);
    float m1 = mudStreaks(p1, k1, dir);
    float w0 = 1.0 - abs(2.0 * ph0 - 1.0);
    float w1 = 1.0 - w0;
    // (normalized: the blend of two noises would lose contrast in the middle, the pattern would pulse)
    float norm = 1.0 / sqrt(w0 * w0 + w1 * w1);
    float m = (m0 * w0 + m1 * w1) * norm;
    // Low contrast: lighter, yellower scum along the streaks, darker brown between them, the color of today dominates
    float s = clamp(m, -1.0, 1.0) * uMudLife.x;
    vec3 result = mud * (1.0 + 0.12 * s);
    result = mix(result, luma * vec3(0.9, 1.08, 0.36), 0.2 * max(s, 0.0));
    result = mix(result, mud * vec3(0.8, 0.68, 0.5), 0.25 * max(-s, 0.0));
    // Crusts and mats of algae: small, sparse, only gathered at the shore and in bays, soft, they break up and grow
    // together over minutes
    if(uMudLife.y > 0.0)
    {
        float gather = 1.0 - smoothstep(0.25, 1.3, nodesOut + 0.35 * still);
        if(gather > 0.0)
        {
            float grow = sin(6.2831853 * (uMudLife.w / MUD_CRUST_CYCLE + 0.6 * still));
            float th = mix(0.7, 0.2, gather) + 0.08 * grow;
            // (the crusts are only hashed here, where they show: the open mud does not pay for them)
            float c = (mudCrusts(p0, k0) * w0 + mudCrusts(p1, k1) * w1) * norm;
            float crust = smoothstep(th, th + 0.35, c + 0.4 * m) * gather;
            vec3 mat = mix(luma * vec3(0.98, 1.08, 0.45), vec3(0.5, 0.5, 0.38), 0.3);
            result = mix(result, mat, 0.45 * crust * uMudLife.y);
        }
    }
    return result;
}
// Groups of small bubbles in the mud: a share of the cells bursts a group of up to four now and then, staggered over a
// few seconds, then rests; each rises as a small dome and leaves a viscous ring that spreads a little and dies out fast
vec3 mudRings(vec3 color, float nodesOut, float footprint)
{
    vec2 cells = max(floor(uPeriod / MUD_RING_CELL + 0.5), 1.0);
    vec2 q = vGround / uPeriod * cells;
    vec2 ci = floor(q);
    vec2 f = q - ci;
    vec2 c = mod(ci, cells);
    if(hashUnit(c + vec2(13.0, 77.0)) >= 0.45)
        return color;
    float shoreFade = smoothstep(0.3, 0.9, nodesOut);
    if(shoreFade <= 0.0)
        return color;
    float period = mix(14.0, 30.0, hashUnit(c + vec2(5.0, 61.0)));
    float tt = uMudLife.w / period + hashUnit(c + vec2(29.0, 3.0));
    float cyc = floor(tt);
    float life = (tt - cyc) * period;
    if(life > 7.5)
        return color;
    vec2 s = c + vec2(cyc * 5.13, cyc * 2.71);
    vec2 center = vec2(0.35, 0.35) + 0.3 * vec2(hashUnit(s + vec2(1.0, 7.0)), hashUnit(s + vec2(8.0, 2.0)));
    vec3 result = color;
    float aa = footprint;
    for(int k = 0; k < 4; k++)
    {
        float fk = float(k);
        float age = life - 5.0 * hashUnit(s + vec2(3.1 * fk, 11.0));
        if(age < 0.0 || age > 2.5)
            continue;
        vec2 at = center + 0.3 * (vec2(hashUnit(s + vec2(4.0 + fk, 5.0)), hashUnit(s + vec2(6.0, 9.0 + fk))) - 0.5);
        float len = length((f - at) * MUD_RING_CELL);
        float size = 0.7 + 0.6 * hashUnit(s + vec2(fk, 23.0));
        if(len > 26.0 * size)
            continue;
        float o = shoreFade * uMudLife.z;
        if(age < 0.45)
        {
            // Dome: swells slowly, dull, dark outline
            float r = 3.2 * size * smoothstep(0.0, 0.45, age);
            float inside = 1.0 - smoothstep(r - aa, r + aa, len);
            result = mix(result, color * 1.25 + vec3(0.03, 0.04, 0.0), 0.6 * inside * o);
            result = mix(result, color * 0.5, 0.5 * inside * smoothstep(0.6 * r, r, len) * o);
        } else
        {
            // Ring: runs out quickly and stops (viscous), lit inner flank, dark trough outside, gone after two seconds
            float a = age - 0.45;
            float rr = size * (3.0 + 16.0 * (1.0 - exp(-a / 0.35)));
            float damp = exp(-a / 0.6);
            float w = 1.2 * size + aa;
            float crest = 1.0 - smoothstep(0.0, w, abs(len - rr));
            float trough = 1.0 - smoothstep(0.0, w, abs(len - rr - 1.6 * w));
            result = mix(result, color * 1.35 + vec3(0.03, 0.04, 0.01), 0.55 * crest * damp * o);
            result = mix(result, color * 0.6, 0.45 * trough * damp * o);
        }
    }
    return result;
}
#endif
#if WATER_AT == WATER_AT_EDGE_ALPHA
        // Mud at the sand (water_mud_shore 2, 3): the edge fades over more of the layer on the land side and the water
        // is translucent at the front, the wet band and the sand show through (stage 0 and 1: uMudShore.y = 0, alpha
        // stays as above)
        if(uMud > 0.5 && uMudShore.y > 0.0)
        {
            float soft2 = soft + uMudShore.y;
            alpha = smoothstep(-soft2, 0.35 * soft2, edgeD);
            alpha *= 1.0 - uMudShore.z * (1.0 - smoothstep(0.0, 3.0 * soft2, edgeD));
        }
#endif
#if WATER_AT == WATER_AT_MUD
    // Mud (the "water" of the wasteland): dark, dirty green from the original color, slow thick bulges instead of waves
    // (the caller lets the layers drift much slower), no coast flow, wave trains or foam, hardly a reflection of the
    // sky; a still film of lighter scum and darker wet holes
    if(uMud > 0.5)
    {
        waveLayers(warped, 1.0, footprint, 0.5, uWaveHeight, 0.0, grad, swell, detail);
        vec3 mudNormal = normalize(vec3(-grad, 1.0));
        // The scum drifts with the bulges (nothing dark stands still), only its outline is bent by the still noise
        float scum = smoothstep(-0.05, 0.3, swell + 0.35 * detail + 0.08 * stillA);
        // Brightness of the original, its hue turned towards a dirty dark green; the scum yellower
        float mudLuma = dot(uColor, vec3(0.3, 0.55, 0.15));
        vec3 base = mix(uColor, mudLuma * vec3(0.64, 1.0, 0.36), 0.85) * 0.85;
        vec3 film = mix(uColor, mudLuma * vec3(0.84, 1.05, 0.32), 0.85) * 1.0;
        vec3 mud = mix(base, film, 0.6 * scum);
        // (water_toxic 4, 5: the mud flows, marbled, with drifting crusts)
        if(uMudLife.x > 0.0)
            mud = mudLife(mud, mudLuma, vShore * UNIT_NODES, still);
        // Wet rim at the shore in the olive brown of the original
        mud = mix(mud, mix(uColor, mudLuma * vec3(0.8, 0.9, 0.5), 0.5),
                  0.4 * (1.0 - uMudShore.x) * (1.0 - smoothstep(0.0, 0.06, vShore)));
        vec3 mudLight = normalize(SUN_LIGHT);
        // (soft: the bulges show in the sheen, their shaded sides do not get dark)
        mud *= 0.92 + 0.2 * dot(mudNormal, mudLight);
        // Dull wet sheen on the bulges
        float sheen = pow(max(dot(mudNormal, normalize(mudLight + normalize(VIEW))), 0.0), 30.0);
        // (water_toxic 4, 5: viscous, matte broad highlights instead of glints)
        if(uMudLife.x > 0.0)
            sheen = 0.35 * pow(max(dot(mudNormal, normalize(mudLight + normalize(VIEW))), 0.0), 10.0);
        mud += vec3(0.55, 0.58, 0.42) * sheen * 0.18;
        // The height shading of the terrain softened: on the flat, smooth mud it would stand still as dark blobs
        // (fog of war stays darker than the visible land, a little less than on land)
        vec3 mudLit = MUD_BRIGHTNESS * mud;
        if(uToxic.x > 0.0)
            mudLit = toxicMud(mudLit, vShore * UNIT_NODES, footprint);
        if(uMudLife.z > 0.0)
            mudLit = mudRings(mudLit, vShore * UNIT_NODES, footprint);
        float mudShade = pow(max(vShade * uShadeScale, 0.0), 0.45);
        gl_FragColor = vec4(mudLit * mudShade, alpha);
        return;
    }
#endif
#endif
