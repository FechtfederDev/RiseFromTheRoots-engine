// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform float time;
uniform sampler2D image;  // copy of the water drawn so far
uniform vec2 imageOrigin; // viewport in the framebuffer
uniform vec2 imageSize;
varying vec2 local;
varying vec4 params;
varying vec2 world;
void main()
{
    vec2 p = local;
    float kind = floor(params.b / 0.3 + 0.01); // 0 fish, 1 whale, 2 sea monster
    float surf = clamp((params.b - kind * 0.3) * 5.0, 0.0, 1.0);
    // Refraction: the waves above shift the silhouette a little
    vec2 wave = vec2(0.05 * sin(world.y * 0.29 + time * 1.6),
                     0.09 * sin(world.x * 0.21 + world.y * 0.37 + time * 1.9)
                       + 0.05 * sin(world.y * 0.17 - world.x * 0.33 + time * 2.7));
    p += wave * (kind > 0.5 ? 0.5 : 1.0);
    float x = p.x;
    float hump = 1.0;
    float hw;
    float soft = params.g;
    if(kind > 1.5)
    {
        // Sea monster: a long, winding, narrow shadow, its humps come and go
        float ph = params.r * 6.2832;
        p.y -= 0.24 * sin(x * 3.2 + time * 0.4 + ph) * (0.4 + 0.6 * smoothstep(-1.0, -0.2, x));
        float along = smoothstep(-1.0, -0.55, x) * smoothstep(1.0, 0.8, x);
        hump = 0.45 + 0.55 * smoothstep(-0.6, 0.6, sin(x * 7.0 - time * 0.6 + ph));
        hw = (0.06 + 0.04 * smoothstep(0.55, 0.85, x)) * along * (0.75 + 0.5 * hump);
        soft *= 0.55;
    }
    else
    {
        // Beat of the tail: the body bends more towards the tail
        float tail = clamp((0.7 - x) / 1.7, 0.0, 1.0);
        p.y -= (kind > 0.5 ? 0.08 : 0.2) * tail * tail * sin(time * (kind > 0.5 ? 1.5 : 6.0) + params.r * 6.2832 - x * 2.5);
        // Half width: a spindle, widest a bit before the middle, then the fin of the tail (a whale: stout, wide flukes)
        float e = (x - 0.12) / 0.88;
        float body = (kind > 0.5 ? 0.3 : 0.38) * sqrt(max(0.0, 1.0 - e * e));
        float fin = x < -0.55 ? mix(0.08, kind > 0.5 ? 0.42 : 0.34, smoothstep(-0.6, -1.0, x)) : 0.0;
        hw = max(body, fin);
    }
    float d = max(abs(p.y) - hw, max(x - 1.0, -1.0 - x));
    float a = 1.0 - smoothstep(-soft, soft, d);
    // Darker along the back, light of the caustics over it
    float core = 1.0 - smoothstep(0.0, hw + 0.001, abs(p.y));
    a *= 0.84 + 0.16 * sin(world.x * 0.5 + time * 2.3) * sin(world.y * 0.7 - time * 1.7);
    a *= params.a * hump;
    // The water over the fish, a bit refracted: darker and greener, foam and glints on top stay as they are
    vec2 uv = (gl_FragCoord.xy - imageOrigin + 2.0 * wave * vec2(1.0, -1.0)) / imageSize;
    vec3 water = texture2D(image, (gl_FragCoord.xy - imageOrigin) / imageSize).rgb;
    vec3 over = texture2D(image, uv).rgb;
    float lum = dot(water, vec3(0.299, 0.587, 0.114));
    float clear = 1.0 - smoothstep(0.5, 0.8, lum);
    a *= clear;
    vec3 tint = mix(vec3(0.34, 0.46, 0.47), vec3(0.18, 0.27, 0.3), core);
    vec3 col = over * tint;
    float alpha = a;
    if(surf > 0.0 && kind < 1.5)
    {
        float light = 0.0;
        if(kind < 0.5)
        {
            // Bow ripple of a fish near the surface: a small arc ahead of the head and two faint,
            // opening lace trails behind it. Soft and short-lived, no hard line (in the fish's own, unrefracted frame).
            vec2 q = local;
            float ay = abs(q.y);
            float bowS = q.x - (1.32 - 2.2 * q.y * q.y);
            float bow = exp(-bowS * bowS / 0.0030) * (1.0 - smoothstep(0.2, 0.4, ay));
            float armY = 0.40 + 0.2 * (1.0 - q.x);
            float armD = ay - armY;
            float armW = 0.03 + 0.04 * max(0.0, 1.0 - q.x);
            float arm = exp(-armD * armD / (armW * armW)) * smoothstep(-0.6, 0.2, q.x) * (1.0 - smoothstep(0.75, 0.95, q.x));
            // Lace: the trail breaks into fine threads that drift slowly backwards
            float thread = 0.5 + 0.5 * sin(q.x * 34.0 + time * 1.8 + params.r * 6.2832 + q.y * 9.0);
            thread *= 0.55 + 0.45 * sin(q.x * 13.0 - time * 1.1 + q.y * 17.0);
            arm *= 0.25 + 0.75 * smoothstep(0.25, 0.8, thread);
            // A faint sheen between the arms, where the surface is disturbed
            float sheen = (1.0 - smoothstep(armY - 0.12, armY, ay)) * smoothstep(-0.5, 0.3, q.x) * (1.0 - smoothstep(0.7, 1.0, q.x));
            light = 0.26 * bow + 0.22 * arm + 0.05 * sheen;
        }
        else
        {
            // Back of the whale: wet and a little lighter, no outline
            float back = core * smoothstep(-0.1, 0.25, x) * smoothstep(0.75, 0.4, x) * smoothstep(0.0, 0.7, hw);
            light = back * 0.22;
            col = mix(col, vec3(0.3, 0.4, 0.42), back * surf * 0.45);
        }
        float rr = light * surf * params.a * clear;
        col = mix(col, vec3(0.74, 0.84, 0.84), rr / max(rr + alpha, 0.001));
        alpha = alpha + rr * (1.0 - alpha);
    }
    if(alpha <= 0.002)
        discard;
    gl_FragColor = vec4(col, alpha);
}
