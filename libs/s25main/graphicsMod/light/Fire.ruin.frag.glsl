// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uMask;   // heat, flame, charred, opacity of the original frames (8 x 2 cells), ramp in the last rows
uniform sampler2D uRubble; // the rubble sprite under the flames (HD or original)
uniform vec4 uFrames;      // left edge of the cells of frame A and B, top edge of the row (texels), blend A -> B
uniform vec4 uRubbleMap;   // origin of the rubble in its texture (texels) x, y; 1 / size of its texture x, y
uniform vec4 uLook;        // opacity of the flames, hiding by the dark rubble, light on the heap, embers
uniform vec4 uMove;        // rise of the noise, seed x, seed y, flicker of the embers
uniform vec4 uGlow;        // light on the ground: centre x, centre h, radius along x (half of it along h), strength
uniform vec4 uShape;       // size of the flames (1 full, 0 out), rise in pixels per frame, 1 / size of the mask x, y
varying vec2 vLocal;

// Layout of uMask (the same constants in Fire.h): each frame lies in a cell of MASK_CELL texels with its origin at
// (MASK_ORIGIN_X, MASK_ORIGIN_Y), the colour ramp of MASK_RAMP texels fills the last rows of the MASK_HEIGHT
const float MASK_ORIGIN_X = 50.0;
const float MASK_ORIGIN_Y = 80.0;
const float MASK_CELL = 96.0;
const float MASK_HEIGHT = 198.0;
const float MASK_RAMP = 64.0;

#include "core/glsl/noise.glsl"

// Two octaves around 0.5, an octave fades out where its cells get smaller than about 1.5 pixels
float fbm(vec2 p, float fp)
{
    float s = 0.0;
    float a = 0.6;
    for(int i = 0; i < 2; i++)
    {
        float w = clamp((0.67 - fp) / 0.34, 0.0, 1.0);
        s += a * w * (valueNoise(p) - 0.5);
        p = p * 2.0 + vec2(5.0, 3.0);
        fp *= 2.0;
        a *= 0.5;
    }
    return 0.5 + s;
}

// Mask of a frame at the local point q (x right, h up from the origin of the sprite), cell column at cx; nothing
// outside the cell (the quad is wider for the light on the ground)
vec4 mask(float cx, vec2 q)
{
    vec2 c = clamp(vec2(MASK_ORIGIN_X + q.x, MASK_ORIGIN_Y - q.y), vec2(0.5), vec2(MASK_CELL - 0.5));
    return texture2D(uMask, (vec2(cx, uFrames.z) + c) * uShape.zw);
}

// A flame pixel licks upwards: the mask a bit below counts too
vec4 lick(float cx, vec2 q)
{
    return max(mask(cx, q), 0.8 * mask(cx, q - vec2(0.0, 1.5)));
}

// Colour of the original flames of heat t
vec3 ramp(float t)
{
    return texture2D(uMask, vec2(0.5 + (MASK_RAMP - 1.0) * clamp(t, 0.0, 1.0), MASK_HEIGHT - 1.5) * uShape.zw).rgb;
}

void main()
{
    vec2 p = vLocal;
    float fp = max(0.5 * (fwidth(p.x) + fwidth(p.y)), 0.001);
    vec3 col = vec3(0.0);
    float cover = 0.0;
    // The rubble under the flames
    vec4 rb = texture2D(uRubble, vec2(uRubbleMap.x + p.x, uRubbleMap.y - p.y) * uRubbleMap.zw);
    float lum = dot(rb.rgb, vec3(0.3, 0.59, 0.11));
    float dark = rb.a * (1.0 - smoothstep(0.1, 0.3, lum));
    // (the flames stand on the heap: only the posts and beams that rise above its middle hide them)
    float upright = smoothstep(uGlow.y - 2.0, uGlow.y + 8.0, p.y);

    // Flames: sideways licking, the mask of frame A rising away and B rising in, edges eaten by fine rising noise
    float wn = fbm(vec2(p.x * 0.3, p.y * 0.2 - uMove.x) + uMove.yz, fp * 0.3) - 0.5;
    vec2 q = vec2(p.x + wn * 1.8, p.y);
    float s = uShape.y;
    vec4 m = mix(lick(uFrames.x, q - vec2(0.0, s * uFrames.w)), lick(uFrames.y, q + vec2(0.0, s * (1.0 - uFrames.w))), uFrames.w);
    float en = fbm(vec2(q.x * 0.8, q.y * 0.5 - uMove.x * 2.0) + uMove.zy, fp * 0.8);
    float a = 0.0;
    if(uLook.x > 0.0 && uShape.x > 0.0)
    {
        float edge = m.g - (1.0 - 0.5 * uShape.x) + (en - 0.5) * 0.6;
        float w = 0.03 + 0.3 * fp;
        a = smoothstep(-w, w, edge) * uLook.x * (1.0 - uLook.y * dark * upright);
        // hot inside (most of the original flame is its darkest orange, yellow and white only in the hot spots),
        // cooler where the flame is thin
        float heat = smoothstep(0.12, 0.9, m.r / max(m.g, 0.02));
        vec3 fc = ramp(heat + (en - 0.5) * 0.25 + 0.1 * (m.g - 0.6) - 0.2 * (1.0 - smoothstep(0.2, 0.9, a)));
        col = fc * a;
        cover = a;
    }

    // Light of the flames on the heap around them, embers where they were (rubble phase)
    float g = 0.25 * (mask(uFrames.x, q + vec2(3.0, 1.0)).g + mask(uFrames.x, q + vec2(-3.0, 1.0)).g + mask(uFrames.x, q + vec2(0.0, 4.0)).g + mask(uFrames.x, q + vec2(0.0, -2.0)).g);
    float heap = rb.a * (1.0 - 0.6 * dark);
    float ember = smoothstep(0.45, 0.7, en) * (0.65 + 0.35 * sin(uMove.w + en * 23.0));
    float light = g * heap * (uLook.z * uShape.x + uLook.w * ember);
    col += vec3(1.0, 0.42, 0.08) * light * (1.0 - cover);
    cover += 0.25 * uLook.w * ember * g * heap * (1.0 - cover);

    // Warm light on the ground (only added)
    if(uGlow.w > 0.0)
    {
        vec2 d = vec2((p.x - uGlow.x) / uGlow.z, (p.y - uGlow.y) / (0.5 * uGlow.z));
        float gl = 1.0 - smoothstep(0.0, 1.0, length(d));
        float lg = gl * gl * uGlow.w * (1.0 - cover);
        // (a warm light on green grass must not turn it yellow green: it also takes a bit of the green away)
        col += vec3(1.0, 0.5, 0.18) * lg;
        cover += 0.35 * lg;
    }
    gl_FragColor = vec4(col, clamp(cover, 0.0, 1.0));
}
