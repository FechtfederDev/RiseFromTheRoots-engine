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
varying vec2 vUv;
float isGround(vec2 uv)
{
    vec3 d = abs(texture2D(uFrame, uv).rgb - texture2D(uGround, uv).rgb);
    return 1.0 - step(0.5 / 255.0, max(d.r, max(d.g, d.b)));
}
void main()
{
    vec4 frame = texture2D(uFrame, vUv);
    vec3 d = abs(frame.rgb - texture2D(uGround, vUv).rgb);
    float ground = 1.0 - step(0.5 / 255.0, max(d.r, max(d.g, d.b)));
    vec3 sharp = texture2D(uSharp, vUv).rgb;
    vec3 soft = texture2D(uSoft, vUv).rgb;
    float far = soft.r > 0.5 / 255.0 ? clamp(soft.g / soft.r, 0.0, 1.0) : 1.0;
    float shadow = mix(sharp.r, soft.r, uSoftOn * smoothstep(0.0, 0.7, far));
    float edge = 0.0;
    if(ground < 0.5 && max(sharp.b, soft.b) > 0.5 / 255.0)
    {
        float n = isGround(vUv + vec2(uTexel.x, 0.0)) + isGround(vUv - vec2(uTexel.x, 0.0))
                  + isGround(vUv + vec2(0.0, uTexel.y)) + isGround(vUv - vec2(0.0, uTexel.y));
        edge = n > 0.5 ? uPadEdge : 0.0;
    }
    gl_FragColor = vec4(frame.rgb * (1.0 - shadow * max(ground, edge)), frame.a);
}
