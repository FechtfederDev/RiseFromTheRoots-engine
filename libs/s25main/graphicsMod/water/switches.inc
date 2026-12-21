// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Rows of the register of the graphics mod (graphicsMod/Register.h) for this family, one per switch, the texts
// in English (the translations are in graphicsMod/languages):
// GM_SWITCH(key, tab, onOff, saved, min, max, menuStages, default, onValue, art, status, date, group, subgroup,
//           menuItem, dependsOn, text)

GM_SWITCH(water, Water, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water"), "",
          gettext_noop("Water shader"))
GM_SWITCH(water_style, Water, false, true, 0, 3, 0x0d, 3, 3, Stages, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water color"), "water",
          gettext_noop("Water color (0 bright)"))
GM_SWITCH(water_waves, Water, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water"), "water",
          gettext_noop("Wave trains"))
GM_SWITCH(water_depth, Water, false, true, 1, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water"), "water", gettext_noop("Depth"))
GM_SWITCH(water_swamp, Water, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water"), "water",
          gettext_noop("Swamp as water"))
GM_SWITCH(water_wet, Water, false, true, 0, 4, 0x1F, 4, 4, Stages, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Wet band at the coast"), "water",
          gettext_noop("Wet band at the coast"))
GM_SWITCH(water_mud_shore, Water, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water"), "water",
          gettext_noop("Mud meets sand"))
GM_SWITCH(water_mud_bank, Water, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water",
          gettext_noop("Mud bank: the mud of the wasteland lies below the land, a narrow bank with a light lip and "
                       "lines of former levels"))
GM_VALUE_PAGE(water_mud_bank, 20, Listed, gettext_noop("Mud bank"))
GM_SLIDER(water_mud_bank_width_px, water_mud_bank, gettext_noop("Bank width"))
GM_SLIDER(water_mud_bank_shade_percent, water_mud_bank, gettext_noop("Shading"))
GM_SLIDER(water_mud_bank_rings, water_mud_bank, gettext_noop("Former levels"))
GM_SLIDER(water_mud_bank_ring_spacing_px, water_mud_bank, gettext_noop("Level spacing"))
GM_SLIDER(water_mud_bank_lip_percent, water_mud_bank, gettext_noop("Lip"))
GM_SLIDER(water_mud_bank_soft_px, water_mud_bank, gettext_noop("Softness"))
GM_SLIDER(water_mud_bank_vary_percent, water_mud_bank, gettext_noop("Variation"))
GM_SWITCH(water_mud_bank_width_px, Water, false, true, 2, 10, 0, 9, 9, Switch, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: width of the bank facing the viewer in world pixels"))
GM_SWITCH(water_mud_bank_shade_percent, Water, false, true, 0, 90, 0, 51, 51, Switch, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: shading of the bank and of the mud at its foot in percent"))
GM_SWITCH(water_mud_bank_rings, Water, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: number of lines of former levels on the bank"))
GM_SWITCH(water_mud_bank_ring_spacing_px, Water, false, true, 1, 5, 0, 4, 4, Switch, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: spacing of the lines of former levels in world pixels"))
GM_SWITCH(water_mud_bank_lip_percent, Water, false, true, 0, 60, 0, 2, 2, Switch, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: share of the dry lip toned over the ground in percent, 0 = no lip"))
GM_SWITCH(water_mud_bank_soft_px, Water, false, true, 0, 6, 0, 1, 1, Switch, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: softness of the transition from the bank to the ground in world pixels"))
GM_SWITCH(water_mud_bank_vary_percent, Water, false, true, 0, 100, 0, 74, 74, Switch, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: variation of width, shading and lip along the shore in percent"))
GM_SWITCH(water_surf, Water, false, true, 0, 4, 0, 4, 4, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Surf"), "water",
          gettext_noop("Surf and open sea"))
GM_SWITCH(water_surf_winter, Water, false, true, 0, 3, 0x0F, 3, 3, Stages, Accepted, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Surf in winter"), "water_surf",
          gettext_noop("Surf in winter (0 calm, 1 on the colors of the winter water, 2 colors of the open sea, 3 "
                       "also lively snow shores)"))
GM_SWITCH(water_floes, Water, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Ice floes"), "water",
          gettext_noop("Ice floes (0 from the texture, 1 a few floes of the ice, swaying in place)"))
GM_SWITCH(water_floes_pack, Water, false, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-11-27",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Ice floes"), "water_floes",
          gettext_noop("Drift ice: loose floes of many sizes with open water between them, larger ones deep in large "
                       "fields, and calm water"))
GM_SWITCH(water_floes_pack_from, Water, false, true, 0, 95, 0, 50, 50, Switch, Prototype, "2026-11-15",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Ice floes"), "water_floes_pack",
          gettext_noop("Drift ice: share of floes around in percent from which large floes form"))
GM_SWITCH(water_floes_pack_px, Water, false, true, 30, 240, 0, 140, 140, Switch, Prototype, "2026-11-15",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Ice floes"), "water_floes_pack",
          gettext_noop("Drift ice: size of the largest floes in world pixels"))
GM_SWITCH(water_floes_pack_cover, Water, false, true, 5, 80, 0, 40, 40, Switch, Prototype, "2026-11-15",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Ice floes"), "water_floes_pack",
          gettext_noop("Drift ice: share of the water covered by floes in the middle of a field in percent"))
GM_SWITCH(water_swash, Water, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Surf"), "water",
          gettext_noop("Bolder waves on the beach"))
GM_SWITCH(water_surf_rock, Water, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Surf"), "water",
          gettext_noop("Surf at rocky shores"))
GM_SWITCH(water_swash_edge, Water, false, true, 0, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water"), "water",
          gettext_noop("Surf: water line without triangles"))
GM_SWITCH(water_swash_follow, Water, false, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-11-16",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Surf"), "water_surf",
          gettext_noop("Swash continues the crest of the surf onto the beach (0 off)"))
GM_SWITCH(water_river, Water, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water decoration"), "water",
          gettext_noop("Rivers: flow"))
GM_SWITCH(water_river_lake, Water, false, true, 0, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water decoration"), "water_river",
          gettext_noop("Rivers: tilted lakes calm"))
GM_SWITCH(water_river_view, Water, true, false, 0, 1, 0x03, 1, 1, Diagnosis, Diagnosis, "2026-10-24",
          gettext_noop("Developer/diagnosis"), gettext_noop("Water"), gettext_noop("River view"), "water_river",
          gettext_noop("Rivers: data view"))
GM_SWITCH(water_toxic, Water, false, true, 0, 5, 0, 5, 5, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water"), "water",
          gettext_noop("Toxic mud"))
GM_SWITCH(water_reflection, Water, false, true, 0, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Reflections"), "water",
          gettext_noop("Reflections in the water"))
GM_SWITCH(water_wake, Water, false, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water decoration"), "water",
          gettext_noop("Wake behind ships"))
GM_SWITCH(water_fish, Water, false, true, 0, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water decoration"), "water",
          gettext_noop("Fish in the water"))
GM_SWITCH(water_route_alpha, Water, false, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water"), "water",
          gettext_noop("Subtle waterway line"))
GM_SWITCH(water_natural, Water, false, true, 0, 1, 0x03, 0, 1, Stages, Prototype, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water",
          gettext_noop("Natural coast: the ground shows through the shallow water at every coast, a fine ripple with "
                       "glitter and streaks of foam on the open sea, torn foam along the shore"))
GM_SWITCH(water_natural_shallows, Water, false, true, 0, 1, 0, 1, 1, Switch, Prototype, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: the ground through the shallow water, by the kind of shore and the size of the "
                       "water"))
GM_SWITCH(water_natural_sea, Water, false, true, 0, 1, 0, 1, 1, Switch, Prototype, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: fine ripple with glitter and streaks of foam along the crests on the open sea"))
GM_SWITCH(water_natural_surf, Water, false, true, 0, 1, 0, 1, 1, Switch, Prototype, "2026-12-11",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: torn foam along the water line instead of even lines of foam"))
GM_SWITCH(water_natural_calm, Water, false, true, 0, 1, 0, 1, 1, Switch, Prototype, "2026-12-12",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: rivers and small lakes calmer than the open sea, by the fetch of the wind"))
GM_SWITCH(water_natural_stones, Water, false, true, 0, 1, 0, 1, 1, Switch, Prototype, "2026-12-12",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: the waves end at the foot of the stones at the water with a seam of white "
                       "water, run through the gaps and are calmer behind them"))
GM_SWITCH(water_natural_level, Water, false, true, 0, 1, 0, 1, 1, Switch, Prototype, "2026-12-13",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: the water lies level, the heights of the nodes under it shade it no longer"))
GM_VALUE_PAGE(water_natural, 25, Listed, gettext_noop("Natural coast"))
GM_SLIDER(water_natural_rim_percent, water_natural, gettext_noop("Waves at the rim of calm water"))
GM_SWITCH(water_natural_rim_percent, Water, false, true, 0, 100, 0, 70, 70, Switch, Prototype, "2026-12-13",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: what is left at least of the waves at the rim of ponds and calm water, in "
                       "percent of those of the open coast"))
GM_SLIDER(water_natural_rim_period_s, water_natural, gettext_noop("A wave at the rim of calm water every"))
GM_SWITCH(water_natural_rim_period_s, Water, false, true, 4, 16, 0, 6, 6, Switch, Prototype, "2026-12-14",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: seconds between two waves running up the shore of ponds and lakes below the "
                       "large ones (the sea: 4 s)"))
GM_SLIDER(water_natural_lake_percent, water_natural, gettext_noop("Waves on large lakes"))
GM_SWITCH(water_natural_lake_percent, Water, false, true, 0, 100, 0, 70, 70, Switch, Prototype, "2026-12-13",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: how open a large lake is for the wind, in percent of the open sea; the larger "
                       "the lake, the more of it, ponds keep calm"))
GM_SLIDER(water_natural_calm_fetch_nodes, water_natural, gettext_noop("Calm up to a fetch of"))
GM_SWITCH(water_natural_calm_fetch_nodes, Water, false, true, 0, 24, 0, 3, 3, Switch, Prototype, "2026-12-14",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: fetch of the wind in nodes (the radius of the largest disc of water around a "
                       "place) up to which the water is calm like a pond or river"))
GM_SLIDER(water_natural_open_fetch_nodes, water_natural, gettext_noop("Open from a fetch of"))
GM_SWITCH(water_natural_open_fetch_nodes, Water, false, true, 1, 24, 0, 8, 8, Switch, Prototype, "2026-12-14",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: fetch of the wind in nodes from which the water has the waves of the open sea"))
GM_SLIDER(water_natural_lake_from_nodes, water_natural, gettext_noop("Lakes from a size of"))
GM_SWITCH(water_natural_lake_from_nodes, Water, false, true, 10, 2000, 0, 100, 100, Switch, Prototype, "2026-12-14",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: size of a water in nodes from which it counts as a lake with waves"))
GM_SLIDER(water_natural_lake_full_nodes, water_natural, gettext_noop("Large lakes from a size of"))
GM_SWITCH(water_natural_lake_full_nodes, Water, false, true, 10, 5000, 0, 1000, 1000, Switch, Prototype, "2026-12-14",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: size of a water in nodes from which it has the waves of a large lake in full"))
GM_SLIDER(water_natural_lake_fade_nodes, water_natural, gettext_noop("Lake waves fade behind a strait over"))
GM_SWITCH(water_natural_lake_fade_nodes, Water, false, true, 0, 16, 0, 6, 6, Switch, Prototype, "2026-12-14",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Natural coast"), "water_natural",
          gettext_noop("Natural coast: nodes over which the waves of a lake fade out in a bay or pond behind a narrow "
                       "strait (0: they end at the strait)"))
