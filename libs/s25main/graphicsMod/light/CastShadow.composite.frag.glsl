// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uFrame;
// The frame before the objects; a: cover of the effects (smoke, fire) drawn over it later
uniform sampler2D uGround;
uniform sampler2D uSharp;
uniform sampler2D uSoft;
uniform float uSoftOn;
uniform vec2 uTexel;
uniform float uPadEdge;
// The shadows of the buildings in a buffer of their own (1), blurred with their own radius
uniform float uBuildingOn;
uniform sampler2D uBuildingSharp;
uniform sampler2D uBuildingSoft;
// The shadows of other objects on the objects (1, uReceived r: darkness, a: cover of the effects over them, which
// keep out of it; CastShadow.receive.frag.glsl)
uniform float uReceivedOn;
uniform sampler2D uReceived;
varying vec2 vUv;
// Blue channel of the silhouette of a rock from which the edge of an object takes the shadow of the rock (above the
// pads of ships, ROCK_EDGE_MARK in CastShadow.h)
const float ROCK_EDGE_FROM = 0.9;
// Distance of the colour of an edge pixel from the ground (largest channel difference) below which it takes the whole
// share of the shadow, and from which it is a pixel of the rock and takes none
const float EDGE_NEAR_GROUND = 0.06;
const float EDGE_FAR_GROUND = 0.18;
// Rounding of the frame and of the cover to 8 bits
const float EFFECT_TOLERANCE = 1.5 / 255.0;
float isGround(vec2 uv)
{
    vec3 d = abs(texture2D(uFrame, uv).rgb - texture2D(uGround, uv).rgb);
    return 1.0 - step(0.5 / 255.0, max(d.r, max(d.g, d.b)));
}
// Darkness of a shadow buffer: near the foot the sharp one, towards the far end the blurred one
float shadowOf(vec3 sharp, vec3 soft, float softOn)
{
    float far = soft.r > 0.5 / 255.0 ? clamp(soft.g / soft.r, 0.0, 1.0) : 1.0;
    return mix(sharp.r, soft.r, softOn * smoothstep(0.0, 0.7, far));
}
// Relative height from which the shadow of a building is fully blurred: its lower third stays sharp
const float BUILDING_BLURRED_FROM = 0.35;
// The buildings: the relative height from the sharp buffer where a silhouette is (the blurred one rounds the faint
// rest of a thin silhouette, a pole, to the height 0 and kept it sharp: black dashes)
float shadowOfBuildings(vec3 sharp, vec3 soft)
{
    float far = sharp.r > 0.5 / 255.0 ? clamp(sharp.g / sharp.r, 0.0, 1.0)
                                      : (soft.r > 0.5 / 255.0 ? clamp(soft.g / soft.r, 0.0, 1.0) : 1.0);
    return mix(sharp.r, soft.r, smoothstep(0.0, BUILDING_BLURRED_FROM, far));
}
// 1 if the frame is only effects with the given cover over the ground: then frame - (1 - cover) * ground is their
// colour times their alpha, between 0 and the cover
float isGroundUnderEffects(vec3 frame, vec3 groundColor, float cover)
{
    vec3 effects = frame - (1.0 - cover) * groundColor;
    return step(-EFFECT_TOLERANCE, min(effects.r, min(effects.g, effects.b)))
           * step(max(effects.r, max(effects.g, effects.b)), cover + EFFECT_TOLERANCE);
}
void main()
{
    vec4 frame = texture2D(uFrame, vUv);
    vec4 groundTexel = texture2D(uGround, vUv);
    vec3 d = abs(frame.rgb - groundTexel.rgb);
    float ground = 1.0 - step(0.5 / 255.0, max(d.r, max(d.g, d.b)));
    float cover = groundTexel.a;
    bool object = ground < 0.5;
    if(cover > 0.0 && object)
        ground = isGroundUnderEffects(frame.rgb, groundTexel.rgb, cover);
    vec3 sharp = texture2D(uSharp, vUv).rgb;
    vec3 soft = texture2D(uSoft, vUv).rgb;
    float shadow = shadowOf(sharp, soft, uSoftOn);
    if(uBuildingOn > 0.5)
        shadow = max(shadow, shadowOfBuildings(texture2D(uBuildingSharp, vUv).rgb, texture2D(uBuildingSoft, vUv).rgb));
    float edge = 0.0;
    if(ground < 0.5 && max(sharp.b, soft.b) > 0.5 / 255.0)
    {
        float n = isGround(vUv + vec2(uTexel.x, 0.0)) + isGround(vUv - vec2(uTexel.x, 0.0))
                  + isGround(vUv + vec2(0.0, uTexel.y)) + isGround(vUv - vec2(0.0, uTexel.y));
        float share = uPadEdge;
        if(sharp.b > ROCK_EDGE_FROM)
        {
            // The edge of a rock is up to two pixels wide, and only its pixels close to the ground take the shadow
            n += isGround(vUv + vec2(2.0 * uTexel.x, 0.0)) + isGround(vUv - vec2(2.0 * uTexel.x, 0.0))
                 + isGround(vUv + vec2(0.0, 2.0 * uTexel.y)) + isGround(vUv - vec2(0.0, 2.0 * uTexel.y));
            vec3 off = abs(frame.rgb - groundTexel.rgb);
            share *= 1.0 - smoothstep(EDGE_NEAR_GROUND, EDGE_FAR_GROUND, max(off.r, max(off.g, off.b)));
        }
        edge = n > 0.5 ? share : 0.0;
    }
    float dark = shadow * max(ground, edge);
    float received = 0.0;
    if(uReceivedOn > 0.5 && object)
    {
        vec4 receivedTexel = texture2D(uReceived, vUv);
        received = receivedTexel.r * (1.0 - receivedTexel.a);
    }
    // Under the effects and the soft edges of the leaning trees only the ground behind them takes the shadow, the
    // objects in the cover the shadow of the others on them
    if(cover > 0.0 && ground > 0.5)
    {
        vec3 behind = (1.0 - cover) * groundTexel.rgb;
        gl_FragColor = vec4(frame.rgb - dark * behind - received * (frame.rgb - behind), frame.a);
    } else
        gl_FragColor = vec4(frame.rgb * (1.0 - max(dark, received)), frame.a);
}
