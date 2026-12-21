// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D gbuffer; // RG16: red = absolute height * 64 / 65535, green = object id / 65535 (0 none)
uniform sampler2D mask;    // RGBA8: red = layer, green = player
uniform sampler2D image;   // the world drawn so far, with mipmaps
uniform vec2 gbufferInvSize;
uniform vec2 imageInvSize;
uniform float margin;
uniform float screenPerWorld;
// Width of the apron from the foot of a building (world pixels)
uniform float width;
// Narrower width from the foot of granite, static and environment objects (world pixels, at most width)
uniform float natureWidth;
// Mipmap level of the image that holds the calm color of the ground
uniform float calmLod;
// Share of the strength kept far out
uniform float keep;
// 1: the ground drawn with the sprite of a building (ground mask, object id 0) is no foot, the apron starts at walls
uniform float wallsOnly;
const float HEIGHT = 65535.0 / 64.0;
// Ground distances: a screen row is two world pixels deep (the isometric ground)
const float DEPTH = 2.0;
// Share of the width the apron keeps its full strength, the rest fades out
const float INNER = 0.5;
// Rings and directions of the pattern that looks for the foot (rings evenly up to the width)
const int RINGS = 6;
const int DIRECTIONS = 12;
// Points around the pixel the calm color is averaged over (world pixels)
const float CALM_RADIUS = 5.0;
const int CALM_POINTS = 12;
// The calm ground: share of the color of the grass taken away, then a little towards the color of earth, a little
// darker (trodden)
const float DESATURATE = 0.15;
const float EARTH = 0.2;
const vec3 EARTH_TONE = vec3(1.12, 0.97, 0.78);
const float TRODDEN = 0.93;
// Share of the ground replaced by the calm color at full strength (a trace of the texture stays)
const float REPLACE = 0.95;
// Bright ground without colour (snow) has no pattern of grass to calm: the apron fades out between these values of
// its brightness times (1 - saturation)
const vec2 SNOW = vec2(0.3, 0.42);
const vec3 LUMA = vec3(0.299, 0.587, 0.114);
// Object ids above this one are figures (graphicsMod::gbuffer::FIGURE_ID): they walk, they have no foot of a building
const float FIGURE_ID = 32768.0;
// Layers of the mask (captureMask::Layer)
const float BUILDING = 5.0;
const float NATURE = 9.0;
const float TERRAIN = 1.0;
float idOf(vec4 g)
{
    return floor(g.g * 65535.0 + 0.5);
}
float layerAt(vec2 frag)
{
    return floor(texture2D(mask, frag * imageInvSize).r * 255.0 + 0.5);
}
vec4 gbufferAt(vec2 base)
{
    return texture2D(gbuffer, base * gbufferInvSize);
}
// Distance on the ground (world pixels) from the pixel to the foot of the building pixel at the screen offset at (y up)
// or a large value if there is none. The distance to the foot of a natural object is scaled up by the ratio of the
// widths, so its narrower apron fades out over the same distances of the strength as the one of a building.
float footDistance(vec2 frag, vec2 base, vec2 at, float h)
{
    float layer = layerAt(frag + at);
    float scale = layer == BUILDING ? 1.0 : (layer == NATURE && natureWidth > 0.0 ? width / natureWidth : 0.0);
    if(scale == 0.0)
        return 1e4;
    vec4 c = gbufferAt(base + at);
    float id = idOf(c);
    if(id > FIGURE_ID || (wallsOnly > 0.5 && id == 0.0))
        return 1e4;
    // The ground drawn with the sprite (its yard) is the foot itself, a pixel of its body stands its height lower
    float above = id == 0.0 ? 0.0 : max(c.r * HEIGHT - h, 0.0);
    vec2 foot = vec2(at.x / screenPerWorld, (-at.y / screenPerWorld + above) * DEPTH);
    return length(foot) * scale;
}
// Nearest foot of a building or a natural object around the pixel (world pixels on the ground, see footDistance)
float nearestFoot(vec2 frag, vec2 base, float h)
{
    // Quick test on the outer rings: no building and no natural object around, no apron
    bool near = false;
    for(int k = 0; k < 8; k++)
    {
        vec2 direction = vec2(cos(radians(45.0 * float(k))), sin(radians(45.0 * float(k))));
        near = near || layerAt(frag + floor(width * screenPerWorld * direction + 0.5)) == BUILDING
               || (natureWidth > 0.0 && layerAt(frag + floor(natureWidth * screenPerWorld * direction + 0.5)) == NATURE);
    }
    if(!near)
        return 1e4;
    float best = 1e4;
    for(int ring = 1; ring <= RINGS; ring++)
    {
        float radius = width * float(ring) / float(RINGS);
        float turn = mod(float(ring), 2.0) * 0.5;
        for(int k = 0; k < DIRECTIONS; k++)
        {
            float angle = radians(360.0 * (float(k) + turn) / float(DIRECTIONS));
            vec2 at = floor(radius * screenPerWorld * vec2(cos(angle), sin(angle)) + 0.5);
            best = min(best, footDistance(frag, base, at, h));
        }
    }
    return best;
}
// Mean color of the ground around the pixel from a coarse level of the image, objects left out
vec3 groundColor(vec2 frag)
{
    vec3 sum = texture2D(image, frag * imageInvSize, calmLod).rgb;
    float n = 1.0;
    for(int k = 0; k < CALM_POINTS; k++)
    {
        float angle = radians(360.0 * float(k) / float(CALM_POINTS));
        float radius = CALM_RADIUS * (mod(float(k), 2.0) == 0.0 ? 1.0 : 0.55);
        vec2 at = floor(radius * screenPerWorld * vec2(cos(angle), sin(angle)) + 0.5);
        if(layerAt(frag + at) != TERRAIN)
            continue;
        sum += texture2D(image, (frag + at) * imageInvSize, calmLod).rgb;
        n += 1.0;
    }
    return sum / n;
}
// The calm ground of the apron from the mean color of the ground
vec3 calmColor(vec3 c)
{
    float luma = dot(c, LUMA);
    c = mix(c, vec3(luma), DESATURATE);
    return TRODDEN * mix(c, luma * EARTH_TONE / dot(EARTH_TONE, LUMA), EARTH);
}
void main()
{
    float layer = layerAt(gl_FragCoord.xy);
    // The visible pixel in the G-buffer (margin left and above)
    vec2 base = floor(gl_FragCoord.xy) + vec2(margin, 0.0) + 0.5;
    vec4 g = gbufferAt(base);
    if(idOf(g) != 0.0)
        discard;
    if(layer == TERRAIN)
    {
        float strength = 1.0 - smoothstep(INNER * width, width, nearestFoot(gl_FragCoord.xy, base, g.r * HEIGHT));
        if(strength <= 0.0)
            discard;
        vec3 ground = groundColor(gl_FragCoord.xy);
        float brightest = max(ground.r, max(ground.g, ground.b));
        float saturation = (brightest - min(ground.r, min(ground.g, ground.b))) / max(brightest, 1e-3);
        strength *= 1.0 - smoothstep(SNOW.x, SNOW.y, dot(ground, LUMA) * (1.0 - saturation));
        if(strength <= 0.0)
            discard;
        gl_FragColor = vec4(calmColor(ground), REPLACE * strength * keep);
    } else
        discard;
}
