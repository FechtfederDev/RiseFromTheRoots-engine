// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// Material of the rock of the mountains (mountainLook) from the field of the heights per vertex (vMount: height in
// world pixels, exposure 0 low .. 1 high, strength of the material, steepness 0 flat .. 1 at 45 degrees): lighter,
// cooler bare rock on tops and ridges, layers of rock along the contour lines on slopes, darker scree in hollows and
// at the foot (the field damps exposure and steepness at the border of the rock). It changes brightness and tone of
// the ground color only, so the pattern of the texture stays. The amounts are in stops (factor 2 per stop), times the
// gain of the strength. vMount.z is the strength of the material here (mountainLook::getMaterialStrength), not the
// shade of the snow.
#include "core/glsl/noise.glsl"
#include "core/glsl/sun.glsl"
// Strength of the material: 0 off, 1 medium, 2 strong, 3 very strong
uniform float uMountainLookOn;
// Slope light on the rock: contrast on the shading of the original (1 as it is) and share of the warm light and the
// cool shade (0 none)
uniform vec2 uMountainLight;
const vec3 MOUNTAIN_LUMA = vec3(0.299, 0.587, 0.114);
// Gain of the amounts at the strengths medium, strong and very strong
const vec3 MOUNTAIN_GAIN = vec3(1.0, 1.6, 2.3);
// Height: lighter with the exposure over the whole rock (low to high), stops from the middle to the ends
const float MOUNTAIN_RAMP = 0.4;
// Tops and ridges: exposure where they start and where they are full, lighter by, share towards a cool grey
const vec2 MOUNTAIN_TOP = vec2(0.5, 0.78);
const float MOUNTAIN_TOP_LIGHT = 0.4;
const float MOUNTAIN_TOP_BARE = 0.3;
const vec3 MOUNTAIN_TOP_GREY = vec3(0.94, 0.98, 1.05);
// Scree: exposure where it is full and where it ends, darker by, its grit, its tone
const vec2 MOUNTAIN_SCREE = vec2(0.12, 0.45);
const float MOUNTAIN_SCREE_DARK = 0.7;
const float MOUNTAIN_SCREE_GRIT = 0.3;
const vec3 MOUNTAIN_SCREE_TONE = vec3(1.05, 0.98, 0.88);
// Grit of the scree: size of its grains in world pixels
const float MOUNTAIN_GRIT_PX = 2.6;
// Layers: height of one layer in world pixels, steepness where they start and where they are full, spread of the
// tone of the layers, darker by at the lower edge of each layer (the joint), lighter towards its upper edge
const float MOUNTAIN_LAYER_PX = 10.0;
const vec2 MOUNTAIN_LAYER_STEEP = vec2(0.03, 0.18);
const float MOUNTAIN_LAYER_TONE = 0.25;
const float MOUNTAIN_LAYER_JOINT = 0.7;
// Steepness where the joints start and where they are full
const vec2 MOUNTAIN_JOINT_STEEP = vec2(0.08, 0.25);
const float MOUNTAIN_LAYER_RISE = 0.2;
// Width of the shade of a joint (share of the layer below its ledge)
const float MOUNTAIN_JOINT_WIDTH = 0.45;
// How far the layers wave along the slope, in world pixels of height
const float MOUNTAIN_LAYER_WAVE = 5.0;
// Slope light: tone of the light and of the shade at full deviation
const vec3 MOUNTAIN_LIGHT_WARM = vec3(1.08, 1.0, 0.86);
const vec3 MOUNTAIN_LIGHT_COOL = vec3(0.86, 0.95, 1.12);

float mountainLookGain()
{
    return uMountainLookOn < 1.5 ? MOUNTAIN_GAIN.x : (uMountainLookOn < 2.5 ? MOUNTAIN_GAIN.y : MOUNTAIN_GAIN.z);
}

// Brightness by stops: darker as a factor, lighter towards white (no clipping of the texture)
vec3 mountainLookStops(vec3 c, float stops)
{
    return stops < 0.0 ? c * exp2(stops) : 1.0 - (1.0 - min(c, 1.0)) * exp2(-stops);
}

vec3 mountainLookMaterial(vec3 base, vec2 g)
{
    float gain = mountainLookGain();
    vec3 color = min(base, 1.0);
    float footprint = max(fwidth(g.x), 1e-3);
    // (the fields vary a little along the ground: tops and scree do not follow the triangles)
    float exposure = vMount.y + 0.06 * lnoise(g, 7) + 0.04 * lnoise(g, 8);
    // Layers along the contour lines: the height, wavy, in layers; each layer its own tone, a dark joint at its lower
    // edge and a little lighter towards its upper edge, faded out where a layer is narrower than a few pixels
    float t = (vMount.x + MOUNTAIN_LAYER_WAVE * (0.7 * lnoise(g, 8) + 0.3 * lnoise(g, 9))) / MOUNTAIN_LAYER_PX;
    float layer = floor(t);
    float f = t - layer;
    float ft = max(fwidth(t), 1e-4);
    float layers = smoothstep(MOUNTAIN_LAYER_STEEP.x, MOUNTAIN_LAYER_STEEP.y, vMount.w)
                   * (1.0 - smoothstep(0.15, 0.35, ft));
    // (the tone changes softly from one layer to the next; the joint only on the steeper slopes)
    float next = smoothstep(0.75, 1.0, f);
    float tone = MOUNTAIN_LAYER_TONE
                 * (2.0 * mix(hashUnit(vec2(layer, 17.0)), hashUnit(vec2(layer + 1.0, 17.0)), next) - 1.0);
    float joint = MOUNTAIN_LAYER_JOINT * smoothstep(MOUNTAIN_JOINT_STEEP.x, MOUNTAIN_JOINT_STEEP.y, vMount.w)
                  * (1.0 - smoothstep(0.0, max(MOUNTAIN_JOINT_WIDTH, 2.0 * ft), f)) * smoothstep(0.0, 0.08, f);
    float rise = MOUNTAIN_LAYER_RISE * (f - 0.5) * (1.0 - next);
    float stops = layers * (tone - joint + rise);
    // Height: lower darker, higher lighter, over the whole rock
    stops += 2.0 * MOUNTAIN_RAMP * (clamp(exposure, 0.1, 0.9) - 0.5);
    // Scree in hollows and at the foot: darker, browner, with grit of single grains (faded out where a grain is
    // smaller than a pixel)
    float scree = 1.0 - smoothstep(MOUNTAIN_SCREE.x, MOUNTAIN_SCREE.y, exposure);
    vec2 world = vec2(g.x, g.y / GROUND_Y_SCALE) / MOUNTAIN_GRIT_PX;
    float grit = valueNoise(world) - 0.5;
    float gritFade = 1.0 - smoothstep(0.6, 1.4, footprint * 2.0 / MOUNTAIN_GRIT_PX);
    stops -= scree * (MOUNTAIN_SCREE_DARK - 2.0 * MOUNTAIN_SCREE_GRIT * grit * gritFade);
    color = mountainLookStops(color, gain * stops);
    color = mix(color, color * MOUNTAIN_SCREE_TONE, min(gain * scree, 1.0));
    // Tops and ridges: lighter, towards a cool grey (bare, weathered)
    float top = smoothstep(MOUNTAIN_TOP.x, MOUNTAIN_TOP.y, exposure);
    float luma = dot(color, MOUNTAIN_LUMA);
    color = mix(color, luma * MOUNTAIN_TOP_GREY, min(gain * MOUNTAIN_TOP_BARE * top, 1.0));
    color = mountainLookStops(color, gain * MOUNTAIN_TOP_LIGHT * top);
    // (faded out towards water, lava, ice and the swamp: the edges of the original there have no material)
    return mix(base, color, clamp(vMount.z, 0.0, 1.0));
}

// Slope light on the rock: the shading of the original (1 flat, shade per vertex) with another contrast (below 1
// calmer, above 1 stronger), warm in the light and cool in the shade by the share tint. Returns the factor on the
// color of the texture (the shading itself stays applied).
vec3 mountainLookLight(float shade, float contrast, float tint)
{
    float s = max(shade, 0.05);
    float dev = clamp(s - 1.0, -0.6, 0.6);
    float target = max(1.0 + contrast * dev, 0.15);
    vec3 tone = dev > 0.0 ? mix(vec3(1.0), MOUNTAIN_LIGHT_WARM, min(2.0 * tint * dev, 1.0))
                          : mix(vec3(1.0), MOUNTAIN_LIGHT_COOL, min(-2.0 * tint * dev, 1.0));
    return mix(vec3(1.0), tone * target / s, clamp(vMount.z, 0.0, 1.0));
}
