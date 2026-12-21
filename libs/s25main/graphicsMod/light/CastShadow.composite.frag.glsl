// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uFrame;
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
void main()
{
    vec4 frame = texture2D(uFrame, vUv);
    vec3 d = abs(frame.rgb - texture2D(uGround, vUv).rgb);
    float ground = 1.0 - step(0.5 / 255.0, max(d.r, max(d.g, d.b)));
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
        edge = n > 0.5 ? uPadEdge : 0.0;
    }
    float dark = shadow * max(ground, edge);
    if(uReceivedOn > 0.5 && ground < 0.5)
    {
        vec4 received = texture2D(uReceived, vUv);
        dark = max(dark, received.r * (1.0 - received.a));
    }
    gl_FragColor = vec4(frame.rgb * (1.0 - dark), frame.a);
}
