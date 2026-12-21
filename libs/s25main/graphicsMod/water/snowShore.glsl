// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: snow shores of the winter (water_surf_winter, prototype;
// waterSurface::PART_SNOW, drawn only with the surf). Land shores that are not rock (tundra, taiga, snow) get the surf
// and the swash of a beach (SURF_LAND, SWASH_BEACH in water/surf.glsl) and the coast profile of a snow shore instead
// of that of the land: a wide, irregular band of wet snow tinted as slush, the surge running up a little, foam at the
// front, a faint rim of ice. Where the nearest shore is rock (the mountains) the land profile and the surf at rock stay.
#if WATER_SNOW
#if WATER_AT == WATER_AT_DECL
// (waterSurface::SNOW_SURF, SNOW_SLUSH, 0, 0)
uniform vec4 uSnowShore;
// Coast profile of the snow shore (waterSurface::COAST_SNOW) as the three vec4 of uCoast
uniform vec4 uCoastSnow[3];
// Grey blue of slush, the color the band of wet snow takes instead of only getting darker
const vec3 SNOW_SLUSH_COLOR = vec3(0.24, 0.34, 0.45);
// Share of the snow shore at the fragment of an edge (set where the kind of shore is known, read when the layer on the
// ground is put together)
float snowLand = 0.0;
#endif
#if WATER_AT == WATER_AT_EDGE_KIND
        // (the share of land that is not rock: rock of the nearest shore, also where the surf at rocky shores is off)
#if WATER_SURF
        snowLand = kind.y * (1.0 - clamp(uSurfRock.x > 0.0 ? rock : surfRock(vSurf.zw), 0.0, 1.0));
#else
        snowLand = kind.y;
#endif
        coastA += snowLand * (uCoastSnow[0] - uCoast[3]);
        coastB += snowLand * (uCoastSnow[1] - uCoast[4]);
        coastC += snowLand * (uCoastSnow[2] - uCoast[5]);
#endif
#if WATER_AT == WATER_AT_EDGE_SWASH_PASS
        // (the layer on the ground: the band of wet snow and its patches grey blue instead of black)
        if(uEdge < 1.5)
            p += SNOW_SLUSH_COLOR * uSnowShore.y * snowLand * (wetA + fleckA) * (1.0 - rimA);
#endif
#endif
