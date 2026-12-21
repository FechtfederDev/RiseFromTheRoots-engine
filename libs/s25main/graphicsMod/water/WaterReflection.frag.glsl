// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D image;   // copy of the world just drawn (linear)
uniform sampler2D gbuffer; // red = absolute height * 64 / 65535
uniform sampler2D mask;    // red = layer
uniform vec2 gbufferInvSize;
uniform vec2 imageSize;
uniform float margin;
uniform float screenPerWorld;
uniform vec2 worldCenter;  // world pixels at the centre of the view
uniform float time;
uniform float strength;    // including the fade by the zoom
uniform float mapHeight;   // rows of the map
uniform float figures;     // level 2: figures and flags are reflected, low banks too, far objects fade
uniform float terrainMin;  // terrain is reflected from this height above the water on
uniform float terrainFull; // ... and fully from this one
const int STEPS = 28;
const float U_MAX = 84.0;
const float THICKNESS = 20.0;
// Level 2: figures and flags are thin (bodies drawn upright at the foot): just over a step of the march, so the ray
// does not take the next opaque pixel above a transparent one (the sprite rectangle would fill up); their
// reflection fades with the height above the water (a ship mirrors its hull, the sails fade out)
const float FIGURE_THICKNESS = 4.0;
const float FIGURE_FADE_START = 16.0;
const float FIGURE_FADE_END = 56.0;
// ... and the sides of their reflection are soft over this many world pixels
const float FIGURE_SOFT = 1.5;
const float FIGURE_ID = 32768.0;
// Trees are drawn upright without depth, and between their leaves (the fronds of a palm) the ray passes through: as thin
// as figures, else it takes the next leaf above a gap and fills the water under the crown with stripes
const float TREE_THICKNESS = 4.0;
// Level 2: objects whose foot stands more rows behind the water pixel fade (tall buildings far behind the shore)
const float FAR_START = 3.0;
const float FAR_END = 8.0;
const float TR_H = 28.0;
const float HEIGHT = 65535.0 / 64.0;
float layerAt(vec2 px)
{
    return floor(texture2D(mask, px / imageSize).r * 255.0 + 0.5);
}
// Rows the foot of the object (id of the G-buffer, not 0) stands behind the water row (north of it, wrapped)
float behindOf(float id, float waterRow)
{
    if(id > FIGURE_ID)
    {
        // Figures: rows repeat every 128 rows
        float b = mod(waterRow, 128.0) - floor((id - FIGURE_ID - 1.0) / 128.0);
        return b - 128.0 * floor(b / 128.0 + 0.5);
    }
    float behind = waterRow - floor((id - 1.0) / 128.0);
    return behind - mapHeight * floor(behind / mapHeight + 0.5);
}
// World pixels on level ground the foot node of the object (id, not a figure) stands behind the ground point of the
// water pixel (flatW: its y on level ground, wrapped like the rows), wrapped; not rounded to rows, so the water right in
// front of an object standing in it receives its reflection too
float behindFlatOf(float id, float flatW)
{
    float behind = flatW - floor((id - 1.0) / 128.0) * TR_H;
    return behind - mapHeight * TR_H * floor(behind / (mapHeight * TR_H) + 0.5);
}
// World pixels the foot of a boundary stone (figure id: node row, repeating every 128 rows) stands behind the ground
// point of the water pixel (flatW: its y on level ground), wrapped. Not rounded to rows: the row of the water pixel
// depends on the water height, which made stones in the water reflect only now and then.
float behindFlatFigureOf(float id, float flatW)
{
    float behind = mod(flatW, 128.0 * TR_H) - floor((id - FIGURE_ID - 1.0) / 128.0) * TR_H;
    return behind - 128.0 * TR_H * floor(behind / (128.0 * TR_H) + 0.5);
}
// Terrain and roads (only clearly above the water), buildings, trees, objects of nature; level 2 also flags and
// figures (settlers, animals, ships) and the boundary stones (drawn like flags)
bool reflected(float l)
{
    return l == 1.0 || l == 4.0 || l == 5.0 || l == 8.0 || l == 9.0
           || (figures > 0.5 && (l == 6.0 || l == 7.0 || l == 10.0));
}
// Terrain and roads, and the ground drawn with a building or an object of nature (the mound of a fortress, the yard of
// a farm: the G-buffer gives it the id of the terrain, c its texel)
bool isTerrain(float l, vec4 c)
{
    return l == 1.0 || l == 4.0 || ((l == 5.0 || l == 8.0 || l == 9.0) && floor(c.g * 65535.0 + 0.5) == 0.0);
}
// Water as receiver: the water layer, level 2 also the swamp drawn as water (terrain marked in the G-buffer)
bool isWater(float l, vec4 c)
{
    return l == 2.0 || (figures > 0.5 && l == 1.0 && c.g >= 0.99999);
}
// Pixel the reflected ray at height u above the water pixel px shows
vec2 sampleAt(vec2 px, float u)
{
    return vec2(px.x, floor(px.y + 2.0 * u * screenPerWorld) + 0.5);
}
// True if the reflected ray at height u above the water hits a surface that is reflected (hitSample: layer l of the
// sample, a reflected one, and its G-buffer texel c). An object is reflected only if its foot stands behind the water
// pixel (north of it, waterRow is the row of the water's ground point, flatW its y on level ground): one in front would
// hide its own reflection. hObj: level of the mirror for objects (the water at the contact with them, at least hw): the
// water drawn on sloped ground lies lower away from the shore, measured from there the reflection would begin below
// the foot.
bool hitSample(float l, vec4 c, float u, float hw, float hObj, float flatW, float waterRow)
{
    bool terrain = isTerrain(l, c);
    bool figure = figures > 0.5 && (l == 6.0 || l == 7.0);
    float hc = c.r * HEIGHT - hw;
    if(terrain)
    {
        if(hc < terrainMin)
            return false;
    } else
    {
        float id = floor(c.g * 65535.0 + 0.5);
        if(id == 0.0)
            return false;
        // A figure or flag on the same row may stand right at the water: its own body covers the water above its foot
        if(l == 10.0)
        {
            // Boundary stone: its own body does not cover the water in front of it, half stones stand half a row off
            if(behindFlatFigureOf(id, flatW) < -0.5 * TR_H)
                return false;
            hc = c.r * HEIGHT - hObj;
        } else if(figure || id > FIGURE_ID)
        {
            float behind = behindOf(id, waterRow);
            if(figure ? behind < 0.0 : behind <= 0.0)
                return false;
        } else
        {
            if(behindFlatOf(id, flatW) <= 0.0)
                return false;
            hc = c.r * HEIGHT - hObj;
        }
    }
    float thickness = figure ? FIGURE_THICKNESS : (l == 8.0 ? TREE_THICKNESS : THICKNESS);
    return hc >= u && hc - u < thickness;
}
bool hitAt(vec2 px, float u, float hw, float hObj, float flatW, float waterRow)
{
    vec2 sp = sampleAt(px, u);
    if(sp.y >= imageSize.y)
        return false;
    float l = layerAt(sp);
    if(!reflected(l))
        return false;
    return hitSample(l, texture2D(gbuffer, (sp + vec2(margin, 0.0)) * gbufferInvSize), u, hw, hObj, flatW, waterRow);
}
// Slope of small ripples (sum of sines in world pixels, drifting with the game time), about -1..1
vec2 ripple(vec2 w)
{
    vec2 d1 = vec2(0.36, 0.93), d2 = vec2(-0.82, 0.57), d3 = vec2(0.96, -0.28);
    vec2 g = d1 * cos(dot(d1, w) * 0.37 - 1.7 * time);
    g += 0.7 * d2 * cos(dot(d2, w) * 0.57 - 2.3 * time + 1.3);
    g += 0.45 * d3 * cos(dot(d3, w) * 0.9 - 3.1 * time + 4.1);
    return g / 2.15;
}
void main()
{
    vec2 px = floor(gl_FragCoord.xy) + 0.5;
    vec4 gw = texture2D(gbuffer, (px + vec2(margin, 0.0)) * gbufferInvSize);
    // Receivers: water, level 2 also the swamp drawn as water (terrain marked in the G-buffer), standing and calm
    float lw = layerAt(px);
    if(!isWater(lw, gw))
        discard;
    float calm = lw == 2.0 ? 1.0 : 0.3;
    float hw = gw.r * HEIGHT;
    // World position of the pixel (screen y is down, GL y up) and the row of its ground point
    vec2 world = worldCenter + vec2(px.x - 0.5 * imageSize.x, 0.5 * imageSize.y - px.y) / screenPerWorld;
    float waterRow = mod(floor((world.y + hw) / TR_H + 0.5), mapHeight);
    waterRow = waterRow - 256.0 * floor(waterRow / 256.0);
    float flatW = mod(world.y + hw, mapHeight * TR_H);
    flatW = flatW - 256.0 * TR_H * floor(flatW / (256.0 * TR_H));
    // March upwards on the screen: first step where the ray is behind a reflected surface. Objects mirror at the level
    // of the last water passed (hObj, at least hw): the contact of the water with an object standing in it or at its edge,
    // so its reflection begins at its foot also on sloped water.
    float u0 = 0.0, u1 = -1.0, hObj = hw;
    for(int k = 1; k <= STEPS; k++)
    {
        float u = U_MAX * float(k) / float(STEPS);
        if(px.y + 2.0 * u * screenPerWorld >= imageSize.y)
            break;
        vec2 sp = sampleAt(px, u);
        float l = layerAt(sp);
        if(l == 2.0 || reflected(l))
        {
            vec4 c = texture2D(gbuffer, (sp + vec2(margin, 0.0)) * gbufferInvSize);
            if(isWater(l, c))
                hObj = max(hw, c.r * HEIGHT);
            if(reflected(l) && hitSample(l, c, u, hw, hObj, flatW, waterRow))
            {
                u1 = u;
                break;
            }
        }
        u0 = u;
    }
    if(u1 < 0.0)
        discard;
    for(int i = 0; i < 4; i++)
    {
        float m = 0.5 * (u0 + u1);
        if(hitAt(px, m, hw, hObj, flatW, waterRow))
            u1 = m;
        else
            u0 = m;
    }
    vec3 water = texture2D(image, px / imageSize).rgb;
    // Terrain fades in with its height above the water (low banks not, mountains fully)
    vec2 hp = vec2(px.x, floor(px.y + 2.0 * u1 * screenPerWorld) + 0.5);
    float layer = layerAt(hp);
    float weight = 1.0;
    vec4 hg = texture2D(gbuffer, (hp + vec2(margin, 0.0)) * gbufferInvSize);
    if(isTerrain(layer, hg))
        weight = smoothstep(terrainMin, terrainFull, hg.r * HEIGHT - hw);
    else if(figures > 0.5)
    {
        float id = floor(hg.g * 65535.0 + 0.5);
        if(id > 0.0)
            weight = 1.0 - smoothstep(FAR_START, FAR_END, behindOf(id, waterRow));
        if(layer == 6.0 || layer == 7.0)
        {
            weight *= 1.0 - smoothstep(FIGURE_FADE_START, FIGURE_FADE_END, u1);
            // Soft sides of wide bodies (hull, sails): the neighbours on the row hit the body as well (same height, a
            // thin body is upright) on one side, not all on the other; from 1 inside down to a quarter at the edge
            // over FIGURE_SOFT world pixels. Thin lines (masts, flag poles, ropes) keep their reflection.
            float left = 0.0, right = 0.0;
            for(int j = 1; j <= 3; j++)
            {
                float dx = floor(FIGURE_SOFT * float(j) / 3.0 * screenPerWorld + 0.5);
                if(hitAt(px - vec2(dx, 0.0), u1, hw, hw, flatW, waterRow))
                    left += 1.0;
                if(hitAt(px + vec2(dx, 0.0), u1, hw, hw, flatW, waterRow))
                    right += 1.0;
            }
            if(max(left, right) > 2.5)
                weight *= 0.25 + 0.75 * smoothstep(0.0, 3.0, min(left, right));
        }
    }
    vec2 n = ripple(world);
    // Sideways shift grows with the distance to the mirror axis, the vertical one smears the reflection a bit
    float amp = (0.8 + 0.06 * u1) * screenPerWorld * calm;
    vec2 at = px + vec2(n.x * amp, 2.0 * u1 * screenPerWorld - n.y * 0.5 * amp);
    float spread = 0.35 * amp + 0.5;
    vec3 refl = texture2D(image, at / imageSize).rgb * 0.5;
    refl += texture2D(image, (at + vec2(0.0, spread)) / imageSize).rgb * 0.25;
    refl += texture2D(image, (at - vec2(0.0, spread)) / imageSize).rgb * 0.25;
    // Reflections are a bit darker and take on the colour of the water
    refl = mix(refl * 0.8, water, 0.15);
    // Bright water (foam, glints) keeps its colour; the tops of tall objects fade out before the end of the march
    float lum = dot(water, vec3(0.299, 0.587, 0.114));
    float k = strength * weight * (1.0 - smoothstep(0.55, 0.85, lum)) * (1.0 - smoothstep(0.5, 1.0, u1 / U_MAX));
    // Soft end where the reflected part leaves the top of the image (no colour there)
    k *= smoothstep(0.0, 40.0, imageSize.y - (px.y + 2.0 * u1 * screenPerWorld));
    if(k <= 0.0)
        discard;
    gl_FragColor = vec4(mix(water, refl, k), 1.0);
}
