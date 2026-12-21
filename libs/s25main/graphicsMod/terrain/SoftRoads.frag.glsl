// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform vec2 uPeriod;
uniform float uGroundY;
uniform vec2 uBase[7];
uniform vec2 uRot[7];
uniform float uPxPerWorld;
uniform float uShadeScale;
uniform float uHalfWidth;
uniform float uDetail;
uniform float uStyle;
uniform float uDry;
uniform vec3 uDark;
uniform vec3 uMid;
uniform vec3 uLight;
uniform vec4 uFringe;
uniform float uEarthGain;
uniform float uWild;
uniform float uHoles;
varying vec2 vWorld;
varying float vShade;
varying vec4 vNodes;
varying vec4 vEnd0;
varying vec4 vEnd1;
varying vec4 vSplit;

// The sun like the water and the ground decoration
#include "core/glsl/sun.glsl"

vec3 noiseAt(int k, vec2 g)
{
    return worldNoise(g / uPeriod * uBase[k], uBase[k], uRot[k]);
}

// Nearest of the jittered points in cells of about sizePx ground pixels (a whole number across the map): offset from
// the point to g in ground pixels (xy) and two random values of its cell (zw); f2: distance to the second nearest
vec4 nearestPoint(vec2 g, float sizePx, float salt, out float f2)
{
    vec2 cells = max(floor(uPeriod / sizePx + 0.5), 1.0);
    vec2 cellPx = uPeriod / cells;
    vec2 q = g / cellPx;
    vec2 i = floor(q);
    vec2 f = q - i;
    float d1 = 1.0e8;
    f2 = 1.0e8;
    vec4 res = vec4(0.0);
    for(int y = -1; y <= 1; y++)
    {
        for(int x = -1; x <= 1; x++)
        {
            vec2 o = vec2(float(x), float(y));
            vec2 c = i + o;
            c -= cells * floor((c + 0.5) / cells);
            float h1 = hashUnit(c + vec2(salt, 0.0));
            float h2 = hashUnit(c.yx + vec2(0.0, salt + 13.0));
            vec2 delta = (f - o - (0.15 + 0.7 * vec2(h1, h2))) * cellPx;
            float d = dot(delta, delta);
            if(d < d1)
            {
                f2 = d1;
                d1 = d;
                res = vec4(delta, fract(h1 * 37.13 + h2), fract(h2 * 53.71 + h1));
            } else if(d < f2)
                f2 = d;
        }
    }
    f2 = sqrt(f2);
    return res;
}

// A small rounded stone at offset delta from its middle: coverage and brightness (lit from the front left)
vec2 pebble(vec2 delta, float radius, float fp)
{
    float r = length(delta);
    float cover = 1.0 - smoothstep(radius - 0.5 * fp, radius + 0.5 * fp, r);
    vec3 n = normalize(vec3(delta / max(radius, 0.05), 1.1));
    return vec2(cover, 0.72 + 0.5 * max(dot(n, SUN_LIGHT), 0.0));
}

// Signed distance of p from the route along the local normal m (straight part: across the piece, arcs of rounded
// bends: towards their center) and how far p lies beyond the end of the route (round caps and joins). Flipping the
// piece flips the sign and m together, so anything measured as across - dot(field, m) is the same for both pieces.
float routeAcross(vec2 p, vec2 a, vec2 u, float len, out vec2 m, out float over)
{
    vec2 n = vec2(-u.y, u.x);
    float t = dot(p - a, u);
    // Straight part up to the arcs of rounded bends (their tangent points), round caps and joins elsewhere
    float s0 = vEnd0.w > 1.5 ? dot(vEnd0.xy - a, u) : 0.0;
    float s1 = vEnd1.w > 1.5 ? dot(vEnd1.xy - a, u) : len;
    float across = dot(p - a, n);
    over = max(max(s0 - t, t - s1), 0.0);
    m = n;
    float best = length(vec2(across, over));
    for(int e = 0; e < 2; e++)
    {
        vec4 end = e == 0 ? vEnd0 : vEnd1;
        vec2 node = e == 0 ? a : vNodes.zw;
        if(end.w > 1.5 && (e == 0 ? t < s0 : t > s1) && dot(p - end.xy, node - end.xy) > 0.0)
        {
            vec2 cp = end.xy - p;
            float r = max(length(cp), 1.0e-4);
            float sc = dot(end.xy - a, n) >= 0.0 ? 1.0 : -1.0;
            if(abs(end.z - r) < best)
            {
                best = abs(end.z - r);
                across = sc * (end.z - r);
                m = sc * cp / r;
                over = 0.0;
            }
        }
    }
    return across;
}

void main()
{
    vec2 p = vWorld;
    vec2 a = vNodes.xy;
    vec2 b = vNodes.zw;
    // Where the road goes on at a node, each pixel belongs to one of the two pieces (split along the bisector)
    if(vEnd0.w > 0.5 && dot(p - a, vSplit.xy) < -0.02)
        discard;
    if(vEnd1.w > 0.5 && dot(p - b, vSplit.zw) < -0.02)
        discard;
    float len = length(b - a);
    vec2 u = (b - a) / len;
    vec2 m;
    float over;
    float across = routeAcross(p, a, u, len, m, over);

    float w = uWild;
    float fp = 1.0 / uPxPerWorld;
    float soft = max(0.75, 0.9 * fp);
    float maxEdge = uHalfWidth * (1.12 + 0.2 * w) + 0.6;
    float maxShift = 1.3 * w;
    if(length(vec2(max(abs(across) - maxShift, 0.0), over)) > maxEdge + soft)
        discard;

    vec2 g = vec2(p.x, p.y * uGroundY);
    vec3 nFine = noiseAt(0, g);
    vec3 nWide = noiseAt(1, g);
    vec3 nPatch = noiseAt(2, g);
    float nGrain = noiseAt(3, g).x;
    // Trodden path: the visible band wanders to both sides independently of its width (a world field projected on
    // the local normal: the left and the right edge move independently), the carriers stay on it
    float shift = 0.0;
    if(w > 0.0)
        shift = dot(vec2(noiseAt(4, g).x, noiseAt(5, g).x), m) * maxShift;
    float sd = across - shift;
    float d = length(vec2(sd, over));
    // Soft, irregular edge: the width wanders slowly, the border frays, here and there a narrow place
    float edge = uHalfWidth * (1.0 + (0.09 + 0.12 * w) * nWide.x) + (0.45 + 0.35 * w) * nFine.x
                 + (0.3 + 0.4 * w) * nGrain;
    // Deeper, still soft indentations (wider trigger range, stronger dip) instead of only a mild narrowing
    edge *= 1.0 - 0.5 * w * smoothstep(0.32, 0.8, -nWide.x);
    edge = clamp(edge, uHalfWidth * 0.6, maxEdge);
    float cover = 1.0 - smoothstep(edge - soft, edge + soft, d);
    if(cover <= 0.0)
        discard;
    // Grass of the ground grows into the road: patches at the edge, now and then a tuft in the middle of a path
    float nGrass = w > 0.0 ? noiseAt(6, g).x : -1.0;
    float grassEdge = smoothstep(-0.1, 0.5, nGrass) * smoothstep(0.35, 0.95, d / edge);
    float grassMid = step(uStyle, 0.5) * smoothstep(0.45, 0.8, nGrass) * (1.0 - smoothstep(0.0, 0.9, d));
    cover *= 1.0 - clamp(w * (0.9 * grassEdge + 0.6 * grassMid), 0.0, 0.95);

    // Details smaller than a screen pixel fade out when zoomed out (quiet, no shimmer)
    float zoomFine = 1.0 - smoothstep(0.7, 1.6, fp);
    float zoomMid = 1.0 - smoothstep(1.3, 2.6, fp);
    float k = uDetail;
    // Patches of lighter and darker ground from the colors of the original texture
    vec3 col = mix(uMid, nPatch.x > 0.0 ? uLight : uDark, min(abs(nPatch.x) * 0.9, 0.6) * 0.7 * k);
    // Fine grain of the ground and mottling (no change of the mean)
    col *= 1.0 + k * (0.09 * nGrain * zoomFine + 0.06 * nFine.x * zoomMid);
    float f2;
    if(uStyle < 0.5)
    {
        // Packed earth: two wheel ruts along the road, the crown between them lighter (trodden), a few pebbles
        float rut = exp(-pow((d - 1.5) / 0.55, 2.0)) * clamp(0.7 + 0.6 * nWide.x, 0.0, 1.0);
        col *= 1.0 - 0.22 * k * rut * zoomMid;
        col *= 1.0 + (0.05 + 0.04 * w) * k * (1.0 - smoothstep(0.0, 1.1, d)) * zoomMid;
        // (the ruts and the worn edge darken the road on average: back to the mean of the original texture)
        col *= 1.0 + uEarthGain * k * zoomMid;
        vec4 pb = nearestPoint(g, 2.9, 11.0, f2);
        if(pb.z < 0.16 + 0.1 * k)
        {
            vec2 s = pebble(pb.xy, 0.4 + 0.35 * pb.w, fp);
            vec3 stone = mix(uLight, vec3(dot(uLight, vec3(0.3333))), 0.4) * (0.86 + 0.22 * pb.w) * s.y;
            col = mix(col, stone, s.x * 0.85 * zoomFine);
        }
        // Dry ground (wasteland): fine cracks in the earth
        if(uDry > 0.5)
        {
            vec4 cr = nearestPoint(g, 8.0, 51.0, f2);
            float gap = f2 - length(cr.xy);
            col *= 1.0 - 0.14 * k * (1.0 - smoothstep(0.1, 0.4, gap)) * zoomFine * step(0.35, cr.z);
        }
    } else
    {
        // Gravel (small rounded stones) or flagstones (irregular plates) of the colors of the texture, dark joints.
        // Worn: stones at the edge stay or are gone as a whole (the edge follows the stones), single stones missing
        // or shifted, weeds and moss in the joints.
        bool plates = uStyle > 1.5;
        vec4 st = nearestPoint(g, plates ? 5.2 : 1.9, plates ? 37.0 : 23.0, f2);
        float gap = f2 - length(st.xy);
        float sdStone = sd - dot(vec2(st.x, st.y / uGroundY), m);
        float keep = step(abs(sdStone), edge - 0.2 + 0.9 * w * (st.w - 0.5));
        float missing = step(fract(st.z * 7.31 + st.w * 3.7), 0.12 * w);
        float gone = max(1.0 - keep, missing) * step(0.001, w);
        float tone = 0.2 + 0.7 * st.z + 0.15 * w * (fract(st.w * 11.3) - 0.5);
        vec3 stone = mix(uDark, uLight, plates ? 0.05 + 0.85 * tone : tone);
        float fade = plates ? zoomMid : zoomFine;
        if(plates)
        {
            stone = mix(stone, vec3(dot(stone, vec3(0.3333))), 0.25);
            col = mix(col, stone, 0.65 * min(k, 1.2) * fade * (1.0 - gone));
            col *= 1.0 + 0.08 * k * fade * dot(normalize(vec3(st.xy, 3.0)), SUN_LIGHT) * (1.0 - gone);
        } else
        {
            vec2 s = pebble(st.xy, 0.9, fp);
            col = mix(col, stone * mix(1.0, s.y, 0.6), 0.6 * min(k, 1.2) * fade * (1.0 - gone));
        }
        float jointWidth = (plates ? 0.12 : 0.05) * (1.0 + 1.2 * w * (st.w - 0.3));
        float joint = (1.0 - smoothstep(jointWidth, jointWidth + (plates ? 0.48 : 0.4), gap)) * (1.0 - gone);
        col *= 1.0 - (plates ? 0.4 : 0.25) * k * fade * joint;
        // Moss and weeds in the joints, loose earth and grass where a stone is gone
        float moss = w * fade * joint * smoothstep(-0.2, 0.5, nGrass);
        col = mix(col, uFringe.rgb * 0.75, clamp(moss, 0.0, 0.8));
        col = mix(col, mix(uDark, uMid, 0.4), gone * 0.8);
        cover *= 1.0 - gone * clamp(0.35 + 0.6 * nGrass, 0.0, 0.9);
    }
    // Dust (wasteland): fine light specks
    if(uDry > 0.5)
    {
        vec4 du = nearestPoint(g, 1.6, 61.0, f2);
        float speck = step(du.z, 0.12) * (1.0 - smoothstep(0.2, 0.6, length(du.xy)));
        col = mix(col, uLight * 1.1, 0.35 * k * zoomFine * speck);
    }
    // Edge: worn a bit deeper into the ground, and the landscape grows into it (grass on the greenland, dust on dry
    // land), more so on an overgrown path
    float rim = smoothstep(0.55 - 0.15 * w, 1.0, d / edge);
    col *= 1.0 - 0.08 * rim;
    float fringe = rim * clamp(0.55 + 0.9 * nFine.x, 0.0, 1.0) * uFringe.w * (1.0 + 0.8 * w) * min(k, 1.2);
    col = mix(col, uFringe.rgb * (0.85 + 0.25 * nPatch.x), clamp(fringe, 0.0, 0.85));
    // Structural holes: sparse, world-fixed spots in the middle of the road where the ground shows through, on any
    // material, independent of the wild stage's other effects (own switch uHoles). Never close to a fixed node (the
    // road stays readable as one continuous connection), a soft round shape from a cellular field (world-fixed, no
    // pixel noise), so it reads as a small gap, not a break of the path. Own cell only, no 3x3 neighbor search like
    // nearestPoint(): holes are isolated round shapes well inside their cell and never need to match a neighbor's
    // jittered point across the border, so the costly search (measured: +0.2 ms at zoom 0.5 in a dense town
    // network) is skipped; about 12 % of cells still show a hole.
    if(uHoles > 0.5 && w > 0.0 && abs(sd) < edge * 0.6)
    {
        float distNode = min(length(p - a), length(p - b));
        if(distNode > uHalfWidth * 2.2 + 1.0)
        {
            vec2 hCells = max(floor(uPeriod / 12.0 + 0.5), 1.0);
            vec2 hCellPx = uPeriod / hCells;
            vec2 hq = g / hCellPx;
            vec2 hi = floor(hq);
            hi -= hCells * floor((hi + 0.5) / hCells);
            float hh1 = hashUnit(hi + vec2(71.0, 0.0));
            float hh2 = hashUnit(hi.yx + vec2(0.0, 71.0 + 13.0));
            if(fract(hh1 * 37.13 + hh2) > 0.88)
            {
                vec2 hf = hq - floor(hq);
                vec2 hdelta = (hf - (0.15 + 0.7 * vec2(hh1, hh2))) * hCellPx;
                float hw = fract(hh2 * 53.71 + hh1);
                float r = length(hdelta);
                float rad = (0.45 + 0.5 * hw) * min(edge * 0.55, uHalfWidth * 0.85);
                float hole = 1.0 - smoothstep(rad - soft, rad + soft, r);
                cover *= 1.0 - 0.9 * hole;
                col = mix(col, uFringe.rgb * 0.7, 0.55 * hole);
            }
        }
    }
    gl_FragColor = vec4(col * vShade * uShadeScale, cover);
}
