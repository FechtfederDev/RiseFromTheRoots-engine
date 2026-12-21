// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// Fine detail of the ground (terrainDetail): one tileable texture sampled in three layers fixed to the world
uniform sampler2D uDetailTex;
uniform float uDetailOn;
// Texture coordinates of the fine and the coarse layer as 2x2 matrices applied to the ground position
uniform vec4 uDetailUv0;
uniform vec4 uDetailUv2;
// Mean of the channels: subtracted, so the detail keeps the mean brightness on every scale
uniform vec4 uDetailMean;
// Calm zone: share of the detail taken away where the calm attribute of the vertices (vCalm, 1 on a node with a
// building, flag or road, less next to it, linear over the triangles) is 1
uniform float uDetailCalm;
varying float vCalm;
// Weights (kind of ground, level): patches; lichen, zoom gain (x: at the finest, y: zoomed out, z, w: footprint of
// both ends)
uniform float uDetailPatches;
uniform vec4 uDetailW2;
// Smooth magnification of the terrain texture (zoomed in its texels showed as blocks next to the HD graphics):
// strength, size of a texel of the texture, largest texture coordinate of the terrain (clamped there, no bleeding
// from outside the region of the terrain in its texture)
uniform float uDetailSmooth;
uniform vec2 uDetailTexel;
uniform vec2 uDetailTexMax;
// Painted ground (style Painted, terrainPaint): its texture (tone dabs, grass clumps, pebble heights, patches), on/off,
// texture coordinates of the fine and the coarse layer, one texel away from the light in the fine layer (xy), mean
// of the channels, weights: tone, bevel, grass, pebbles; pebble bevel, patches, tone coarse, softening of the dither
uniform sampler2D uPaintTex;
uniform float uPaintOn;
uniform vec4 uPaintUv0;
uniform vec4 uPaintUv1;
uniform vec4 uPaintRelief;
uniform vec4 uPaintMean;
uniform vec4 uPaintW0;
uniform vec4 uPaintW1;
// Softening of the dithering zoomed in, independent of the style (setting terrain_zoom_soft): strength, widening of
// the taps at the closest zoom
uniform vec2 uZoomSoft;
// Matte ground (style Matte, terrainMatte): its texture (micro gaps, dense clumps, sparse clumps, tone), on/off, texture
// coordinates of the layer of the clumps and of the fine layer, mean of the channels, weights: gaps, gaps fine, dense
// clumps, sparse clumps; tone, share taken away in the calm zone, unused, unused; change of the color towards dry
uniform sampler2D uMatteTex;
uniform float uMatteOn;
uniform vec4 uMatteUv0;
uniform vec4 uMatteUv1;
uniform vec4 uMatteMean;
uniform vec4 uMatteW0;
uniform vec4 uMatteW1;
uniform vec3 uMatteDry;
vec2 detailUv(vec4 m, vec2 g)
{
    return vec2(dot(m.xy, g), dot(m.zw, g));
}
// Terrain texture at uv interpolated between its texels where a texel covers more than a screen pixel (footprint:
// size of a screen pixel in world pixels, the texture has one texel per world pixel); nearest: what the game samples
vec3 terrainSmooth(sampler2D tex, vec2 uv, vec3 nearest, float footprint)
{
    float s = uDetailSmooth * (1.0 - smoothstep(0.45, 0.95, footprint));
    if(s <= 0.0 || uDetailTexMax.x <= 0.0)
        return nearest;
    vec2 p = uv / uDetailTexel - 0.5;
    vec2 i = floor(p);
    vec2 f = p - i;
    vec2 lo = 0.5 * uDetailTexel;
    vec2 hi = uDetailTexMax - 0.5 * uDetailTexel;
    vec3 t00 = texture2D(tex, clamp((i + vec2(0.5, 0.5)) * uDetailTexel, lo, hi)).rgb;
    vec3 t10 = texture2D(tex, clamp((i + vec2(1.5, 0.5)) * uDetailTexel, lo, hi)).rgb;
    vec3 t01 = texture2D(tex, clamp((i + vec2(0.5, 1.5)) * uDetailTexel, lo, hi)).rgb;
    vec3 t11 = texture2D(tex, clamp((i + vec2(1.5, 1.5)) * uDetailTexel, lo, hi)).rgb;
    return mix(nearest, mix(mix(t00, t10, f.x), mix(t01, t11, f.x), f.y), s);
}
// Painted: the texture of the terrain softened where the painted ground is on, the mean of 4 taps around uv (rotated,
// so the pixel dithering of the original averages out) mixed in up to a footprint of about 2 world pixels
vec3 terrainSoft(sampler2D tex, vec2 uv, vec3 color, float footprint)
{
    // Painted: up to a footprint of about 2; zoomed in softening (zoom soft): up to about 1 and wider taps the closer
    float sp = uPaintOn * uPaintW1.w * (1.0 - smoothstep(1.5, 2.5, footprint));
    float sz = uZoomSoft.x * (1.0 - smoothstep(0.55, 1.0, footprint));
    float s = max(sp, sz);
    if(s <= 0.0 || uDetailTexMax.x <= 0.0)
        return color;
    float wide = 1.0 + (uZoomSoft.y - 1.0) * (1.0 - smoothstep(0.3, 0.7, footprint)) * step(sp, sz);
    vec2 lo = 0.5 * uDetailTexel;
    vec2 hi = uDetailTexMax - 0.5 * uDetailTexel;
    vec2 a = vec2(0.75, 0.3) * uDetailTexel * wide;
    vec2 b = vec2(-0.3, 0.75) * uDetailTexel * wide;
    vec3 sum = texture2D(tex, clamp(uv + a, lo, hi)).rgb + texture2D(tex, clamp(uv - a, lo, hi)).rgb
               + texture2D(tex, clamp(uv + b, lo, hi)).rgb + texture2D(tex, clamp(uv - b, lo, hi)).rgb;
    return mix(color, (color + sum) * 0.2, s);
}
// Painted ground: soft dabs of paint with a lit edge, clumps of grass strokes, pebbles (fine layer), large patches and
// dabs (coarse layer)
float terrainPaint(vec2 g)
{
    vec2 u0 = detailUv(uPaintUv0, g);
    vec4 f = texture2D(uPaintTex, u0) - uPaintMean;
    vec4 l = texture2D(uPaintTex, u0 + uPaintRelief.xy) - uPaintMean;
    vec4 c = texture2D(uPaintTex, detailUv(uPaintUv1, g)) - uPaintMean;
    return dot(uPaintW0, vec4(f.r, l.r - f.r, f.g, f.b)) + dot(uPaintW1.xyz, vec3(l.b - f.b, c.a, c.r));
}
// Relative change of the brightness at ground position g; footprint: size of a screen pixel in world pixels
float terrainDetail(vec2 g, float footprint)
{
    if(uPaintOn > 0.5)
    {
        float p = terrainPaint(g) * (1.0 - uDetailCalm * clamp(vCalm, 0.0, 1.0));
        return clamp(p * mix(1.0, uDetailW2.y, smoothstep(uDetailW2.z, uDetailW2.w, footprint)), -0.4, 0.4);
    }
    vec4 f = texture2D(uDetailTex, detailUv(uDetailUv0, g)) - uDetailMean;
    vec4 c = texture2D(uDetailTex, detailUv(uDetailUv2, g)) - uDetailMean;
    // Patches of a few world pixels: the grain in the coarse layer
    float d = uDetailPatches * c.r;
    // Lichen: fine speckles stronger in the patches of the coarse layer (a product of independent parts: mean 0)
    d += uDetailW2.x * (c.r + 0.25) * f.r * 4.0;
    d *= 1.0 - uDetailCalm * clamp(vCalm, 0.0, 1.0);
    return clamp(d * mix(1.0, uDetailW2.y, smoothstep(uDetailW2.z, uDetailW2.w, footprint)), -0.4, 0.4);
}
// Matte ground: micro gaps (dark stronger than light) in two layers, clumps of grass with their light and shadow baked
// in for the direction of the sun, their tone at the same luminance; calmer around objects and zoomed out. The gaps
// change the luminance by the same amount in every channel (a share of it): the opponent colors stay, a multiplicative
// change made the small scale color spread larger than in the target picture
vec3 terrainMatte(vec3 color, vec2 g, float footprint)
{
    vec4 f = texture2D(uMatteTex, detailUv(uMatteUv0, g)) - uMatteMean;
    float m = texture2D(uMatteTex, detailUv(uMatteUv1, g)).r - uMatteMean.r;
    float k = (1.0 - uMatteW1.y * clamp(vCalm, 0.0, 1.0))
              * mix(1.0, uDetailW2.y, smoothstep(uDetailW2.z, uDetailW2.w, footprint));
    float gaps = clamp(dot(uMatteW0.xy, vec2(f.r, m)) * k, -0.5, 0.4);
    float clumps = clamp(dot(uMatteW0.zw, f.gb) * k, -0.4, 0.4);
    vec3 tint = clamp(uMatteW1.x * f.a * k, -0.2, 0.2) * uMatteDry;
    vec3 c = color * (1.0 + clumps) * (1.0 + tint);
    return clamp(c + gaps * dot(c, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);
}
