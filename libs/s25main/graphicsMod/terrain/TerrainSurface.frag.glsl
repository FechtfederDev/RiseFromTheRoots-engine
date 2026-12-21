// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// Terrain surface: texture times shading as in the fixed function path, then lighter, darker and dry (yellowish)
// patches from the fields of the vertex shader plus a finer layer. Overlays of a soft transition get the coverage of
// the terrain on top from its weight at the corners and a noise mask.
#include "core/glsl/sun.glsl"
uniform sampler2D uTexture;
uniform float uShadeScale;
// Brightness change at the extremes and weight of the dry tint (material and variation level)
uniform float uBright;
uniform float uDry;
// 1: overlay of a soft transition
uniform float uOverlay;
// Ice: strength of the sheen and the cracks (0: no ice), size of a texel of the texture; 1: the surface of the ice
// (lighter, glints), 0: its edge textures
uniform float uIce;
uniform float uIceSurface;
uniform vec2 uTexel;
// Bank between land and ice: width of the shade on the ice in world pixels (0: off) and the darkening at the border
uniform vec2 uIceRim;
// Amplitude of the noise mask and half width of the soft border (in units of the transition value)
uniform float uMaskAmp;
uniform float uSoft;
// Factor of both for the narrower border of the ground only walked on (terrain_desert_edge; 1: as the other ground)
uniform float uNarrow;
varying vec4 vPos;
varying vec4 vColorKeep;
varying vec4 vFieldBary;
varying vec4 vLayer;
varying vec4 vBump0;
varying vec4 vBump1;
varying vec4 vBump2;
varying vec2 vBorder;

const vec3 LUMA = vec3(0.299, 0.587, 0.114);
// Ice: how far it goes towards a pale, cold blue; glints: cell size in world pixels, share of cells with one, strength
const float ICE_PALE = 0.4;
const float GLINT_CELL = 7.0;
const float GLINT_SHARE = 0.004;
const float GLINT_STRENGTH = 0.4;
// Beach (sand next to the land close to water, coast): the border this much wider, tufts of the land on the sand and
// flecks of sand in the land (shift of the transition value), cells of the tufts (terrain noise layers)
const float BEACH_WIDEN = 2.0;
const float BEACH_TUFTS = 0.26;
// Border of the rock: this much wider, patches of the land on the rock, flecks of rock on the land, share of the
// overlay where the patches start to fade and where they are gone
const float ROCK_WIDEN = 1.0;
const float ROCK_PATCHES = 0.9;
const float ROCK_FLECKS = 0.15;
const vec2 ROCK_OPEN = vec2(0.6, 0.95);
// Bank of the ice: the shade on the ice starts where the direction to the land is this cosine away from the sun and
// is full from the second (the bank throws no shade where the land lies away from the sun)
const vec2 ICE_RIM_SUN = vec2(-0.2, 0.7);
// Width of its border in world pixels (at least one screen pixel), smallest change of the transition value per world
// pixel taken for the distance to the border (flat at the middle of a border that comes and goes), share of the ice
// in the transition from which its shade fades out (the overlay ends where the share reaches 1)
const float ICE_RIM_EDGE_PX = 1.5;
const float ICE_RIM_MIN_SLOPE = 0.012;
const float ICE_RIM_END = 0.85;
// Shading of the terrain renderer (TerrainRenderer::updateVertexColor): 0 at a node the player never saw, at least
// 0.38 at every other node and half of it in the fog of war; a little less for the rounding of the interpolation
const float EXPLORED_SHADE = 0.18;

void main()
{
    vec2 vGround = vPos.xy;
    vec2 vTex = vPos.zw;
    vec3 vColor = vColorKeep.rgb;
    vec4 tex = texture2D(uTexture, vTex);
    // HD ground texture of the terrain (hdGround): the looks below that paint on the original texture are off then
    if(uHdOn > 0.5)
        tex.rgb = terrainHdGround(vGround);
    float shade = 1.0;
    // Snow (terrainSnow): the color without the dithering of the texture, grain and drifts, the slope light in a share
    if(uSnowOn > 0.5)
    {
        shade = mix(1.0, vMount.z, uSnowEdge.z);
        tex.rgb = terrainSnow(tex.rgb, vGround, vColor.g * uShadeScale * shade);
    }
    // (fine detail: the texture magnified smoothly zoomed in, its dithering softened when painted, terrainDetail)
    if(uDetailOn > 0.5)
    {
        float footprint = max(fwidth(vGround.x), 1e-3);
        tex.rgb = terrainSoft(uTexture, vTex, terrainSmooth(uTexture, vTex, tex.rgb, footprint), footprint);
    }
    // Mountain meadow of the greenland (terrainMountainMeadow): rock plates, grass and moss in the colors of the texture
    if(uMeadowOn > 0.5)
        tex.rgb = terrainMountainMeadow(tex.rgb, vGround);
    // Cobble ground at the lava (terrainLavaGround): tone, local contrast, relief and scorch towards the lava
    if(uLavaGround > 0.5)
        tex.rgb = terrainLavaGround(uTexture, tex.rgb, vTex, vGround, max(fwidth(vGround.x), 1e-3));
    // Rock of the mountains by height and slope (mountainLook); the color without it stays for the soft border below
    vec3 plain = tex.rgb;
    if(uMountainLookOn > 0.5)
    {
        tex.rgb = mountainLookMaterial(tex.rgb, vGround);
        if(uMountainLight != vec2(1.0, 0.0))
            tex.rgb *= mountainLookLight(vColor.g * uShadeScale, uMountainLight.x, uMountainLight.y);
    }
    vec3 color = min(tex.rgb * vColor * uShadeScale * shade, 1.0);
    float alpha = tex.a;
    float iceRim = 0.0;
    if(uOverlay > 0.5)
    {
        // Noise mask (transitionNoise): the border meanders around the triangle edges
        float n = transitionNoise(vGround);
        // (more contrast: the sum of the layers stays close to 0, then a border between strips one triangle wide
        // hardly left the node row and showed as a straight cut; the extremes stay)
        // (the same without the contrast for the slope of the bank of the ice: the contrast is infinitely steep at 0)
        float nLinear = clamp(1.25 * n, -1.0, 1.0);
        n = sign(n) * pow(min(abs(n) * 1.25, 1.0), 0.6);
        vec3 b = vec3(vFieldBary.zw, max(1.0 - vFieldBary.z - vFieldBary.w, 0.0));
        // Lonely triangles keep their own family in the middle (0 at the edges, so still continuous)
        float middle = 27.0 * b.x * b.y * b.z;
        // Quadratic interpolation: corner values (linear) plus the parts of the edges (4 b_j b_k for the edge
        // opposite corner i, 0 on the other edges)
        vec3 q = 4.0 * vec3(b.y * b.z, b.x * b.z, b.x * b.y);
        // (P2 overshoots a little below 0: clamped so that weight <= sum in the family <= family <= total)
        float w = max(vLayer.x + dot(q, vBump0.xyz), 0.0);
        float s = max(vLayer.y + dot(q, vec3(vBump0.w, vBump1.xy)), w);
        float fam = max(vLayer.z + dot(q, vec3(vBump1.zw, vBump2.x)), s);
        float tot = max(vLayer.w + dot(q, vBump2.yzw), fam);
        // Coverage of the family over the families below (1 where none of them is present), then the share of the
        // terrain within its family (terrainSurface::getLayerAlpha)
        float share = tot > 1e-4 ? fam / tot : 1.0;
        float amp = uMaskAmp;
        float x = share + 0.65 * vColorKeep.a * middle + amp * n;
        float soft = uSoft;
        // Ground only walked on (desert): a narrower border, beaches keep theirs
        if(uNarrow < 1.0)
        {
            float k = mix(uNarrow, 1.0, clamp(vBorder.x, 0.0, 1.0));
            amp = k * uMaskAmp;
            x = share + 0.65 * vColorKeep.a * middle + amp * n;
            soft *= k;
        }
        // Snow on top: a wider border that drifts (the same in every triangle, so no seam)
        if(uSnowOn > 0.5)
        {
            soft *= uSnowEdge.x;
            x += uSnowEdge.y * fineNoise(vGround + vec2(11.0, 23.0));
        }
        // Beach: a wider, softer border, broken up by single tufts of grass on the sand and flecks of sand in the
        // grass (both ways alike, so the middle of the border stays where it was: buildable ground stays readable)
        if(vBorder.x > 0.0)
        {
            soft *= 1.0 + BEACH_WIDEN * vBorder.x;
            float t = beachNoise(vGround);
            x += vBorder.x * BEACH_TUFTS * (smoothstep(0.2, 0.5, t) - smoothstep(0.2, 0.5, -t));
        }
        // Rock (mountainLook seam): wider, broken up by patches of the land on the rock and a few flecks of rock on
        // the land. The patches fade where the overlay covers (almost) all: a patch could only show the ground below
        // up to the edges of its triangle there
        if(vBorder.y > 0.0)
        {
            soft *= 1.0 + ROCK_WIDEN * vBorder.y;
            float t = rockNoise(vGround);
            float open = 1.0 - smoothstep(ROCK_OPEN.x, ROCK_OPEN.y, share);
            x += vBorder.y * (ROCK_FLECKS * smoothstep(0.1, 0.4, t) - ROCK_PATCHES * open * smoothstep(0.1, 0.4, -t));
        }
        float c = smoothstep(0.5 - soft, 0.5 + soft, x);
        // The material fades out where the rock is only partly there: a rim of scree in the soft border would show as
        // a dark halo against the land
        if(uMountainLookOn > 0.5)
            color = mix(min(plain * vColor * uShadeScale * shade, 1.0), color, mountainLookFade(c));
        // Bank of the ice: a narrow soft border, the ice along it shaded where the land lies towards the sun. Distance
        // and direction to the land from the gradient of the transition value (its noise without the contrast), in
        // the ground by the inverse of the derivatives of the ground position (independent of the orientation of the
        // screen)
        if(uIceRim.x > 0.0)
        {
            float xSmooth = x + amp * (nLinear - n);
            vec2 dx = dFdx(vGround), dy = dFdy(vGround);
            vec2 onScreen = vec2(dFdx(xSmooth), dFdy(xSmooth));
            float det = dx.x * dy.y - dx.y * dy.x;
            vec2 inGround = abs(det) > 1e-8 ? vec2(dy.y * onScreen.x - dx.y * onScreen.y,
                                                   dx.x * onScreen.y - dy.x * onScreen.x) / det : vec2(0.0);
            // (per world pixel on the screen: x right, y down)
            vec2 perPx = vec2(inGround.x, inGround.y * GROUND_Y_SCALE);
            float slope = max(length(perPx), ICE_RIM_MIN_SLOPE);
            float halfWidth = max(0.5 * ICE_RIM_EDGE_PX * slope, length(vec2(dFdx(x), dFdy(x))));
            c = smoothstep(0.5 - halfWidth, 0.5 + halfWidth, x);
            float worldPx = (x - 0.5) / slope;
            float sun = dot(-perPx / max(length(perPx), 1e-5), normalize(SUN_ON_SCREEN));
            iceRim = uIceRim.y * smoothstep(ICE_RIM_SUN.x, ICE_RIM_SUN.y, sun)
                     * (1.0 - smoothstep(0.0, uIceRim.x, worldPx)) * (1.0 - smoothstep(ICE_RIM_END, 1.0, share));
        }
        float den = fam * (1.0 - c) + s * c;
        alpha *= den > 1e-5 ? min(w * c / den, 1.0) : (tot > 1e-4 ? 0.0 : 1.0);
        if(alpha <= 0.0)
            discard;
    }
    if(uBright > 0.0 || uDry > 0.0)
    {
        float bright = vFieldBary.x + 0.3 * fineNoise(vGround);
        color *= 1.0 + uBright * clamp(bright, -1.0, 1.0);
        // Dry patches: yellowish at the same luminance
        float dry = uDry * smoothstep(-0.05, 0.6, vFieldBary.y);
        vec3 tinted = color * vec3(1.07, 1.02, 0.8);
        tinted *= dot(color, LUMA) / max(dot(tinted, LUMA), 1e-4);
        color = mix(color, min(tinted, 1.0), dry);
    }
    // Fine detail of the ground in screen resolution (terrainDetail): brightness only, mean 0 on every scale
    if(uDetailOn > 0.5)
        color = min(color * (1.0 + terrainDetail(vGround, max(fwidth(vGround.x), 1e-3))), 1.0);
    // Matte ground (style Matte): micro shadows and clumps of grass against the plastic sheen
    if(uMatteOn > 0.5)
        color = terrainMatte(color, vGround, max(fwidth(vGround.x), 1e-3));
    if(uIce > 0.0)
    {
        // Ice as a material (model-making look, not cel shading): the structure of the original
        // texture stays (only its dithering a little softened), fine noise on several scales, a slight grain of frost
        // and snow, a matte sheen without bands, a little colder; no flat steps, bright bands or outlines
        vec3 blur = 0.5 * (texture2D(uTexture, vTex + uTexel * vec2(0.7, 0.6)).rgb
                           + texture2D(uTexture, vTex - uTexel * vec2(0.7, 0.6)).rgb);
        color = mix(color, min(0.5 * (blur * vColor * uShadeScale + color), 1.0), 0.35 * uIce);
        float footprint = max(length(fwidth(vGround)), 1e-3);
        float n7 = lnoise(vGround, 7);
        float n8 = lnoise(vGround + vec2(13.0, 5.0), 8);
        float n9 = lnoise(vGround + vec2(7.0, 29.0), 9);
        // (matte sheen: broad and weak, where the surface faces the light)
        float s = 0.6 * lnoise(vGround, 6) + 0.4 * n7;
        color *= 1.0 + uIce * (0.05 * s + 0.035 * n8 + 0.025 * n9 * (1.0 - smoothstep(1.5, 3.0, footprint)));
        // Grain of frost: per world pixel, faded out where a screen pixel covers several (no shimmer zoomed out)
        vec2 grainCell = floor(vec2(vGround.x, vGround.y / GROUND_Y_SCALE));
        float grain = hashUnit(grainCell + vec2(19.0, 3.0)) - 0.5;
        color *= 1.0 + 0.07 * uIce * uIceSurface * grain * (1.0 - smoothstep(1.0, 2.5, footprint));
        // A little whiter and bluer, keeping the brightness of the texture
        float l = dot(color, LUMA);
        vec3 cold = mix(vec3(l), color, 0.6) * vec3(0.95, 1.02, 1.1) + 0.07;
        color = mix(color, min(cold, 1.0), ICE_PALE * uIce * uIceSurface);
        // Very rare, small glints fixed to the world: at most one per cell of 7 x 7 world pixels (the map wraps with
        // it), at a random place in the cell, one screen pixel wide with its brightness spread (no flicker when
        // scrolling), only in the sheen
        vec2 world = vec2(vGround.x, vGround.y / GROUND_Y_SCALE) / GLINT_CELL;
        vec2 cell = floor(world);
        if(uIceSurface > 0.5 && hashUnit(cell + vec2(71.0, 13.0)) > 1.0 - GLINT_SHARE)
        {
            vec2 at = cell + 0.2 + 0.6 * vec2(hashUnit(cell + vec2(3.0, 41.0)), hashUnit(cell + vec2(17.0, 5.0)));
            float r = max(0.8, 0.9 * footprint);
            float d = length((world - at) * GLINT_CELL * vec2(1.0, GROUND_Y_SCALE));
            float glint = (1.0 - smoothstep(0.3 * r, r, d)) * min(1.0, (0.8 / r) * (0.8 / r)) * smoothstep(0.1, 0.6, s);
            color = mix(color, vec3(0.95, 0.98, 1.0), GLINT_STRENGTH * uIce * glint);
        }
    }
    // Colour of the rock of the mountains per landscape (mountainColour), over all of the above
    if(hasMountainColour())
        color = mountainColour(color);
    color *= 1.0 - iceRim;
    // Ground the player never explored stays black: the looks above add light of their own (the contrast of the rock
    // lifts its darkest tones), which would show the shapes of the land there
    color *= min(vColor.g * uShadeScale / EXPLORED_SHADE, 1.0);
    gl_FragColor = vec4(color, alpha);
}
