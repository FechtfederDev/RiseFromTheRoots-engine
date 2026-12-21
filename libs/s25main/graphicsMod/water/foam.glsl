// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Foam of the family water, shared by its parts (surf, rivers, whitecaps, wake): grain, cells and lace.
#ifndef WATER_FOAM_GLSL
#define WATER_FOAM_GLSL
// Foam of the surf (waterSurface::SURF_GRAIN_PX, SURF_FOAM_EDGE, SURF_FOAM_FROM, SURF_FOAM_GRAIN): size of its grain
// in ground pixels, half width of its edge in units of the cover, cover where it turns white, strength of the grain
const float SURF_GRAIN_PX = 3.0;
const float SURF_FOAM_FROM = 0.44;
const float SURF_FOAM_GRAIN = 0.16;
const float SURF_FOAM_EDGE = 0.08;
// Grain of the foam: gradient noise (about -1..1) on cells of about sizePx ground pixels, a whole number across the map
float foamGrain(vec2 g, float sizePx)
{
    // (gradient noise on a rotated lattice, rot (1, 2): value noise on the axes showed as square steps in the hard edge
    // of the foam; the lattice repeats with the map: base units a multiple of 5 per period)
    vec2 base = 5.0 * max(floor(uPeriod * 2.2360680 / (5.0 * sizePx) + 0.5), 1.0);
    return clamp(worldNoise(g / uPeriod * base, base, vec2(1.0, 2.0)).x, -1.0, 1.0);
}
// Lace of the foam (water_surf 4, prototype; waterSurface::SURF_LACE_CELL_PX, SURF_LACE_FINE_PX): sizes of its cells in
// ground pixels
const float SURF_LACE_CELL_PX = 9.0;
const float SURF_LACE_FINE_PX = 4.0;
// Share of the density that makes the lace (waterSurface::SURF_LACE_DENS): a little less foam, the same web
const float SURF_LACE_DENS = 0.88;
// F2 - F1 of a jittered lattice of cells of about sizePx ground pixels (a whole number across the map, so they wrap
// with it), in units of the cell: 0 on the borders between the cells, about 0.3 to 0.6 in their middle
float foamCells(vec2 g, float sizePx, float seed)
{
    vec2 n = max(floor(uPeriod / sizePx + 0.5), 1.0);
    vec2 q = g / uPeriod * n;
    vec2 i = floor(q);
    vec2 f = q - i;
    float d1 = 9.0;
    float d2 = 9.0;
    for(int y = -1; y <= 1; y++)
    {
        for(int x = -1; x <= 1; x++)
        {
            vec2 o = vec2(float(x), float(y));
            vec2 c = mod(i + o, n);
            vec2 at = o + 0.1 + 0.8 * vec2(hashUnit(c + vec2(seed, 3.0)), hashUnit(c + vec2(11.0, seed)));
            float dd = length(at - f);
            if(dd < d1)
            {
                d2 = d1;
                d1 = dd;
            } else if(dd < d2)
                d2 = dd;
        }
    }
    return d2 - d1;
}
// Lace of the foam at the density dens (as the foam of the surf, white from about SURF_FOAM_FROM) on the cells big and
// fine (foamCells): threads around holes, wider the denser it is, closed where it is dense; the threads of the big
// cells broken by the fine ones, a few fine threads in the big holes. Antialiased over the footprint, its mean cover
// where the cells get finer than a few screen pixels
float foamLace(float dens, float big, float fine, float footprint)
{
    float w = smoothstep(SURF_FOAM_FROM - 0.36, SURF_FOAM_FROM + 0.22, SURF_LACE_DENS * dens);
    float wB = 0.06 + 0.54 * w * sqrt(w);
    float wF = 0.05 + 0.4 * w;
    float aaB = 0.7 * footprint / SURF_LACE_CELL_PX + 0.01;
    float aaF = 0.7 * footprint / SURF_LACE_FINE_PX + 0.01;
    float netB = 1.0 - smoothstep(wB - aaB, wB + aaB, big);
    float netF = 1.0 - smoothstep(wF - aaF, wF + aaF, fine);
    netB = mix(netB, clamp(2.5 * wB, 0.0, 1.0), smoothstep(0.25, 0.6, footprint / SURF_LACE_CELL_PX));
    netF = mix(netF, clamp(2.5 * wF, 0.0, 1.0), smoothstep(0.25, 0.6, footprint / SURF_LACE_FINE_PX));
    // (no threads without foam; closed where it is densest)
    return max(max(netB * mix(1.0, netF, 0.5), 0.8 * netF * smoothstep(0.3, 0.8, w)) * smoothstep(0.0, 0.1, w),
               smoothstep(0.85, 1.0, w));
}
#endif
