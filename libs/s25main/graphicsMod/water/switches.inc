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
GM_SWITCH(water_wet, Water, false, true, 0, 4, 0, 3, 3, Switch, Prototype, "2026-11-02",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Surf"), "water",
          gettext_noop("Wet band at the coast"))
GM_SWITCH(water_mud_shore, Water, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water"), "water",
          gettext_noop("Mud meets sand"))
GM_SWITCH(water_mud_bank, Water, false, true, 0, 1, 0x03, 0, 1, Stages, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water",
          gettext_noop("Mud bank: the mud of the wasteland lies below the land, a narrow bank with a light lip and "
                       "lines of former levels"))
GM_SWITCH(water_mud_bank_width_px, Water, false, true, 2, 10, 0, 4, 4, Switch, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: width of the bank facing the viewer in world pixels"))
GM_SWITCH(water_mud_bank_shade_percent, Water, false, true, 0, 90, 0, 45, 45, Switch, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: shading of the bank and of the mud at its foot in percent"))
GM_SWITCH(water_mud_bank_rings, Water, false, true, 0, 3, 0, 2, 2, Switch, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: number of lines of former levels on the bank"))
GM_SWITCH(water_mud_bank_ring_spacing_px, Water, false, true, 1, 5, 0, 1, 1, Switch, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: spacing of the lines of former levels in world pixels"))
GM_SWITCH(water_mud_bank_lip_percent, Water, false, true, 0, 60, 0, 12, 12, Switch, Prototype, "2026-11-22",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: share of the dry lip toned over the ground in percent, 0 = no lip"))
GM_SWITCH(water_mud_bank_soft_px, Water, false, true, 0, 6, 0, 2, 2, Switch, Prototype, "2026-11-22",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: softness of the transition from the bank to the ground in world pixels"))
GM_SWITCH(water_mud_bank_vary_percent, Water, false, true, 0, 100, 0, 40, 40, Switch, Prototype, "2026-11-22",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Mud bank"), "water_mud_bank",
          gettext_noop("Mud bank: variation of width, shading and lip along the shore in percent"))
GM_SWITCH(water_surf_stone, Water, false, true, 0, 1, 0x03, 0, 1, Stages, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Stones at the shore"), "water_surf",
          gettext_noop("Stones at the shore: the swash does not run under a stone, the waves break at its foot "
                       "and throw spray"))
GM_SWITCH(water_surf_stone_percent, Water, false, true, 0, 100, 0, 90, 90, Switch, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Stones at the shore"),
          "water_surf_stone", gettext_noop("Stones at the shore: strength of the breaking in percent"))
GM_SWITCH(water_surf_stone_reach_px, Water, false, true, 6, 40, 0, 20, 20, Switch, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Stones at the shore"),
          "water_surf_stone", gettext_noop("Stones at the shore: radius of the foot of a stone in world pixels"))
GM_SWITCH(water_surf_stone_spray_px, Water, false, true, 0, 40, 0, 32, 32, Switch, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Stones at the shore"),
          "water_surf_stone", gettext_noop("Stones at the shore: how far the spray is thrown in world pixels"))
GM_SWITCH(water_surf_stone_grain_percent, Water, false, true, 0, 100, 0, 95, 95, Switch, Prototype, "2026-11-21",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Stones at the shore"),
          "water_surf_stone", gettext_noop("Stones at the shore: share of the spray that shows in percent"))
GM_SWITCH(water_surf_stone_spray_percent, Water, false, true, 0, 300, 0, 170, 170, Switch, Prototype, "2026-11-23",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Stones at the shore"),
          "water_surf_stone", gettext_noop("Stones at the shore: opacity of the spray in percent"))
GM_SWITCH(water_surf_stone_border_percent, Water, false, true, 0, 100, 0, 35, 35, Switch, Prototype, "2026-11-23",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Stones at the shore"),
          "water_surf_stone", gettext_noop("Stones at the shore: strength at border stones in the water in percent"))
GM_SWITCH(water_surf, Water, false, true, 0, 4, 0, 4, 4, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Surf"), "water",
          gettext_noop("Surf and open sea"))
GM_SWITCH(water_surf_winter, Water, false, true, 0, 3, 0x0F, 0, 1, Stages, Prototype, "2026-11-14",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Surf in winter"), "water_surf",
          gettext_noop("Surf in winter (0 calm, 1 on the colors of the winter water, 2 colors of the open sea, 3 "
                       "also lively snow shores)"))
GM_SWITCH(water_floes, Water, false, true, 0, 1, 0x03, 0, 1, Stages, Prototype, "2026-11-14",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Ice floes"), "water",
          gettext_noop("Ice floes (0 from the texture, 1 a few floes of the ice, swaying in place)"))
GM_SWITCH(water_floes_pack, Water, false, true, 0, 1, 0x03, 0, 1, Stages, Prototype, "2026-11-15",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Drift ice"), "water_floes",
          gettext_noop("Drift ice: loose floes of many sizes with open water between them, larger ones deep in large "
                       "fields, and calm water"))
GM_SWITCH(water_floes_pack_from, Water, false, true, 0, 95, 0, 50, 50, Switch, Prototype, "2026-11-15",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Drift ice"), "water_floes_pack",
          gettext_noop("Drift ice: share of floes around in percent from which large floes form"))
GM_SWITCH(water_floes_pack_px, Water, false, true, 30, 240, 0, 140, 140, Switch, Prototype, "2026-11-15",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Drift ice"), "water_floes_pack",
          gettext_noop("Drift ice: size of the largest floes in world pixels"))
GM_SWITCH(water_floes_pack_cover, Water, false, true, 5, 80, 0, 40, 40, Switch, Prototype, "2026-11-15",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Drift ice"), "water_floes_pack",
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
