// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Rows of the register of the graphics mod (graphicsMod/Register.h) for this family, one per switch, the texts
// in English (the translations are in graphicsMod/languages):
// GM_SWITCH(key, tab, onOff, saved, min, max, menuStages, default, onValue, art, status, date, group, subgroup,
//           menuItem, dependsOn, text)

GM_SWITCH(terrain, Terrain, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground shader"), "",
          gettext_noop("Terrain shader"))
GM_SWITCH(terrain_variation, Terrain, false, true, 0, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground shader"), "terrain",
          gettext_noop("Large scale variation"))
GM_SWITCH(terrain_blend, Terrain, false, true, 0, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground shader"), "terrain",
          gettext_noop("Transitions (2: with coast)"))
GM_SWITCH(terrain_desert_edge, Terrain, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground shader"), "terrain",
          gettext_noop("Soft desert border (1 narrow)"))
GM_SWITCH(terrain_ice_rim, Terrain, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Bank of the ice"), "terrain",
          gettext_noop("Bank between land and ice: a sharp border, the ice shaded along it where the land lies towards "
                       "the sun"))
GM_VALUE_PAGE(terrain_ice_rim, 60, Listed, gettext_noop("Bank of the ice"))
GM_SLIDER(terrain_ice_rim_px, terrain_ice_rim, gettext_noop("Width of the shade on the ice (world pixels)"))
GM_SLIDER(terrain_ice_rim_shade, terrain_ice_rim, gettext_noop("Darkness of the ice at the border (percent)"))
GM_SWITCH(terrain_ice_rim_px, Terrain, false, true, 1, 16, 0, 16, 16, Switch, Accepted, "2026-12-13",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Bank of the ice"), "terrain_ice_rim",
          gettext_noop("Bank between land and ice: width of the shade on the ice in world pixels"))
GM_SWITCH(terrain_ice_rim_shade, Terrain, false, true, 0, 100, 0, 30, 30, Switch, Accepted, "2026-12-13",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Bank of the ice"), "terrain_ice_rim",
          gettext_noop("Bank between land and ice: darkening of the ice at the border in percent"))
GM_SWITCH(terrain_detail, Terrain, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground detail"), "terrain",
          gettext_noop("Ground detail"))
GM_SWITCH(terrain_detail_style, Terrain, false, false, 0, 3, 0, 1, 1, Fixed, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground detail: style"), "terrain",
          gettext_noop("Style of the detail"))
GM_SWITCH(terrain_hd_materials, Terrain, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("HD ground textures"), "terrain",
          gettext_noop("HD ground: blend of materials (0 one texture per terrain)"))
GM_SWITCH(terrain_hd_mip_bias_percent, Terrain, false, true, -200, 100, 0, -50, -50, Switch, Prototype, "2026-12-13",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("HD ground: sharpness"), "terrain",
          gettext_noop("HD ground: shift of the mipmap level in hundredths of a level (negative sharper)"))
GM_SWITCH(terrain_zoom_soft, Terrain, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground shader"), "terrain",
          gettext_noop("Soft when zoomed in"))
GM_SWITCH(terrain_shadow, Terrain, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "terrain",
          gettext_noop("Shadow of the mountains on the ground (0 off)"))
GM_SWITCH(snow, Terrain, false, true, 0, 3, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Snow"), "", gettext_noop("Snow"))
GM_SWITCH(terrain_lava_ground, Terrain, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Cobble ground"), "terrain",
          gettext_noop("Cobble ground at the lava"))
GM_SWITCH(terrain_mountain_meadow, Terrain, false, false, 0, 3, 0, 0, 0, Fixed, Accepted, "2026-10-24",
          gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Mountain meadow"), "terrain",
          gettext_noop("Mountain meadow"))
GM_SWITCH(terrain_mountain_meadow_size, Terrain, false, false, 0, 3, 0, 2, 2, Internal, Accepted, "2026-10-24",
          gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Mountain meadow: patch size"),
          "terrain_mountain_meadow", gettext_noop("Mountain meadow: patch size (0 large)"))
GM_SWITCH(mountain_look, Terrain, false, true, 0, 6, 0x7F, 6, 6, Stages, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Mountain look"), "terrain",
          gettext_noop("Mountain look (0 off, 1 seam, 2-4 material medium to very strong, 5 slope light, 6 by "
                       "landscape)"))
GM_VALUE_PAGE(mountain_look, 40, Listed, gettext_noop("Colour of the mountains"))
GM_SLIDER(mountain_colour_hue_deg, mountain_look, gettext_noop("Greenland: hue"))
GM_SLIDER(mountain_colour_saturation_percent, mountain_look, gettext_noop("Greenland: saturation"))
GM_SLIDER(mountain_colour_brightness_percent, mountain_look, gettext_noop("Greenland: brightness"))
GM_SLIDER(mountain_colour_contrast_percent, mountain_look, gettext_noop("Greenland: contrast"))
GM_SLIDER(mountain_colour_wasteland_hue_deg, mountain_look, gettext_noop("Wasteland: hue"))
GM_SLIDER(mountain_colour_wasteland_saturation_percent, mountain_look, gettext_noop("Wasteland: saturation"))
GM_SLIDER(mountain_colour_wasteland_brightness_percent, mountain_look, gettext_noop("Wasteland: brightness"))
GM_SLIDER(mountain_colour_wasteland_contrast_percent, mountain_look, gettext_noop("Wasteland: contrast"))
GM_SLIDER(mountain_colour_winter_hue_deg, mountain_look, gettext_noop("Winter world: hue"))
GM_SLIDER(mountain_colour_winter_saturation_percent, mountain_look, gettext_noop("Winter world: saturation"))
GM_SLIDER(mountain_colour_winter_brightness_percent, mountain_look, gettext_noop("Winter world: brightness"))
GM_SLIDER(mountain_colour_winter_contrast_percent, mountain_look, gettext_noop("Winter world: contrast"))
GM_SWITCH(mountain_colour_hue_deg, Terrain, false, true, -30, 30, 0, -3, -3, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Greenland: hue"), "mountain_look",
          gettext_noop("Colour of the mountains in the greenland: hue turned in degrees"))
GM_SWITCH(mountain_colour_saturation_percent, Terrain, false, true, -100, 50, 0, 6, 6, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Greenland: saturation"),
          "mountain_look", gettext_noop("Colour of the mountains in the greenland: saturation change in percent"))
GM_SWITCH(mountain_colour_brightness_percent, Terrain, false, true, -30, 30, 0, 5, 5, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Greenland: brightness"),
          "mountain_look", gettext_noop("Colour of the mountains in the greenland: brightness change in percent"))
GM_SWITCH(mountain_colour_contrast_percent, Terrain, false, true, -50, 50, 0, -9, -9, Switch, Accepted,
          "2026-12-13", gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Greenland: contrast"),
          "mountain_look", gettext_noop("Colour of the mountains in the greenland: contrast change in percent"))
GM_SWITCH(mountain_colour_wasteland_hue_deg, Terrain, false, true, -30, 30, 0, 13, 13, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Wasteland: hue"), "mountain_look",
          gettext_noop("Colour of the mountains in the wasteland: hue turned in degrees"))
GM_SWITCH(mountain_colour_wasteland_saturation_percent, Terrain, false, true, -100, 50, 0, -11, -11, Switch, Accepted,
          "2026-12-13", gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Wasteland: saturation"),
          "mountain_look", gettext_noop("Colour of the mountains in the wasteland: saturation change in percent"))
GM_SWITCH(mountain_colour_wasteland_brightness_percent, Terrain, false, true, -30, 30, 0, 17, 17, Switch, Accepted,
          "2026-12-13", gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Wasteland: brightness"),
          "mountain_look", gettext_noop("Colour of the mountains in the wasteland: brightness change in percent"))
GM_SWITCH(mountain_colour_wasteland_contrast_percent, Terrain, false, true, -50, 50, 0, -1, -1, Switch, Accepted,
          "2026-12-13", gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Wasteland: contrast"),
          "mountain_look", gettext_noop("Colour of the mountains in the wasteland: contrast change in percent"))
GM_SWITCH(mountain_colour_winter_hue_deg, Terrain, false, true, -30, 30, 0, 0, 0, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Winter world: hue"), "mountain_look",
          gettext_noop("Colour of the mountains in the winter world: hue turned in degrees"))
GM_SWITCH(mountain_colour_winter_saturation_percent, Terrain, false, true, -100, 50, 0, 0, 0, Switch, Accepted,
          "2026-12-13", gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Winter world: saturation"),
          "mountain_look", gettext_noop("Colour of the mountains in the winter world: saturation change in percent"))
GM_SWITCH(mountain_colour_winter_brightness_percent, Terrain, false, true, -30, 30, 0, 17, 17, Switch, Accepted,
          "2026-12-13", gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Winter world: brightness"),
          "mountain_look", gettext_noop("Colour of the mountains in the winter world: brightness change in percent"))
GM_SWITCH(mountain_colour_winter_contrast_percent, Terrain, false, true, -50, 50, 0, 0, 0, Switch, Accepted,
          "2026-12-13", gettext_noop("Mountains"), gettext_noop("Common"), gettext_noop("Winter world: contrast"),
          "mountain_look", gettext_noop("Colour of the mountains in the winter world: contrast change in percent"))
GM_SWITCH(lava, Lava, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Lava"), "", gettext_noop("Lava shader"))
GM_SWITCH(lava_style, Lava, false, false, 0, 2, 0, 1, 1, Internal, Accepted, "2026-10-24",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Lava: style and brightness"), "lava",
          gettext_noop("Style (0 calm, 2 hot)"))
GM_SWITCH(lava_bright, Lava, false, false, 0, 2, 0, 1, 1, Internal, Accepted, "2026-10-24",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Lava: style and brightness"), "lava",
          gettext_noop("Brightness"))
GM_SWITCH(lava_rim, Lava, false, false, 0, 1, 0, 1, 1, Fixed, Accepted, "2026-10-24",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Lava rim"), "lava", gettext_noop("Rim"))
GM_SWITCH(lava_look, Lava, false, true, 0, 3, 0x0F, 3, 1, Stages, Accepted, "2026-12-13", gettext_noop("Mountains"),
          gettext_noop("Lava"), gettext_noop("Lava look"), "lava",
          gettext_noop("Lava look (0 smooth plates, 1 basalt crust, 2 stones in melt, 3 stones in the crust)"))
GM_SWITCH(lava_foot, Lava, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13", gettext_noop("Mountains"),
          gettext_noop("Lava"), gettext_noop("Rocks in the lava"), "lava",
          gettext_noop("Lava: rocks in it darker and glowing from below, ring of melt at the foot"))
GM_VALUE_PAGE(lava_foot, 70, Listed, gettext_noop("Rocks in the lava"))
GM_SLIDER(lava_foot_ring, lava_foot, gettext_noop("Ring of melt at the foot (percent)"))
GM_SWITCH(lava_foot_ring, Lava, false, true, 0, 100, 0, 80, 80, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Rocks in the lava"), "lava_foot",
          gettext_noop("Rocks in the lava: strength of the ring of melt at the foot in percent"))
GM_SWITCH(lava_glow, Lava, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Lava glow"), "lava",
          gettext_noop("Lava glow: ground, rocks, buildings and figures near the lava take on a warm, slowly "
                       "flickering light"))
GM_VALUE_PAGE(lava_glow, 80, Listed, gettext_noop("Lava glow"))
GM_SLIDER(lava_glow_reach_nodes, lava_glow, gettext_noop("Reach"))
GM_SLIDER(lava_glow_strength_percent, lava_glow, gettext_noop("Strength"))
GM_SLIDER(lava_glow_flicker_percent, lava_glow, gettext_noop("Flicker depth"))
GM_SLIDER(lava_glow_period_s, lava_glow, gettext_noop("Flicker period"))
GM_SWITCH(lava_glow_reach_nodes, Lava, false, true, 2, 16, 0, 6, 6, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Lava glow"), "lava_glow",
          gettext_noop("Lava glow: reach of the light from the lava in nodes"))
GM_SWITCH(lava_glow_strength_percent, Lava, false, true, 0, 100, 0, 53, 53, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Lava glow"), "lava_glow",
          gettext_noop("Lava glow: strength of the light at the lava in percent"))
GM_SWITCH(lava_glow_flicker_percent, Lava, false, true, 0, 100, 0, 83, 83, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Lava glow"), "lava_glow",
          gettext_noop("Lava glow: depth of the flicker in percent of the light"))
GM_SWITCH(lava_glow_period_s, Lava, false, true, 2, 20, 0, 6, 6, Switch, Accepted, "2026-12-13",
          gettext_noop("Mountains"), gettext_noop("Lava"), gettext_noop("Lava glow"), "lava_glow",
          gettext_noop("Lava glow: seconds of one swing of the flicker"))
GM_SWITCH(deco, Deco, true, false, 0, 1, 0, 1, 1, Fixed, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground details overall"), "",
          gettext_noop("Ground decoration"))
GM_SWITCH(deco_density, Deco, false, false, 0, 2, 0, 1, 1, Internal, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground details: fine values"), "deco",
          gettext_noop("Density"))
GM_SWITCH(deco_wind, Deco, true, false, 0, 1, 0, 1, 1, Internal, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground details: fine values"), "deco",
          gettext_noop("Blades in the wind"))
GM_SWITCH(deco_variation, Deco, false, false, 0, 3, 0, 3, 3, Internal, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground details: fine values"), "deco",
          gettext_noop("Variation"))
GM_SWITCH(deco_greenland, Deco, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground details"), "deco",
          gettext_noop("In the greenland"))
GM_SWITCH(deco_wasteland, Deco, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground details"), "deco",
          gettext_noop("In the wasteland"))
GM_SWITCH(deco_winter, Deco, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground details"), "deco",
          gettext_noop("In the winter world"))
GM_SWITCH(deco_wasteland_look, Deco, false, true, 0, 2, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground details"), "deco",
          gettext_noop("Wasteland look"))
GM_SWITCH(deco_swamp, Deco, false, true, 0, 2, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Greenland"), gettext_noop("Shore and swamp plants"), "deco",
          gettext_noop("Swamp plants"))
GM_SWITCH(deco_coast, Deco, false, true, 0, 4, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Greenland"), gettext_noop("Shore and swamp plants"), "deco",
          gettext_noop("Reeds at the coast"))
GM_SWITCH(deco_clusters, Deco, true, true, 0, 1, 0, 1, 1, Switch, Prototype, "2026-11-30",
          gettext_noop("Terrain"), gettext_noop("Greenland"), gettext_noop("Shore and swamp plants"), "deco",
          gettext_noop("Shore and swamp plants in a few small groups with free ground between them instead of evenly "
                       "spread"))
GM_VALUE_PAGE(deco_clusters, 100, Listed, gettext_noop("Plants in groups"))
GM_SLIDER(deco_clusters_amount_percent, deco_clusters, gettext_noop("Amount (percent)"))
GM_SLIDER(deco_clusters_single_percent, deco_clusters, gettext_noop("Standing alone (percent)"))
GM_SLIDER(deco_clusters_radius_nodes, deco_clusters, gettext_noop("Radius of a group (nodes)"))
GM_SLIDER(deco_clusters_spacing_nodes, deco_clusters, gettext_noop("Distance of the groups (nodes)"))
GM_SLIDER(deco_clusters_keep_off, deco_clusters, gettext_noop("Free next to map decoration (0 off, 1 on)"))
GM_SWITCH(deco_clusters_amount_percent, Deco, false, true, 5, 100, 0, 40, 40, Switch, Prototype, "2026-11-30",
          gettext_noop("Terrain"), gettext_noop("Greenland"), gettext_noop("Shore and swamp plants"), "deco_clusters",
          gettext_noop("Plants in groups: amount in percent of the plants spread evenly"))
GM_SWITCH(deco_clusters_single_percent, Deco, false, true, 0, 60, 0, 13, 13, Switch, Prototype, "2026-11-30",
          gettext_noop("Terrain"), gettext_noop("Greenland"), gettext_noop("Shore and swamp plants"), "deco_clusters",
          gettext_noop("Plants in groups: share of the amount standing alone between the groups, in percent"))
GM_SWITCH(deco_clusters_radius_nodes, Deco, false, true, 1, 6, 0, 2, 2, Switch, Prototype, "2026-11-30",
          gettext_noop("Terrain"), gettext_noop("Greenland"), gettext_noop("Shore and swamp plants"), "deco_clusters",
          gettext_noop("Plants in groups: radius of a group in nodes"))
GM_SWITCH(deco_clusters_spacing_nodes, Deco, false, true, 3, 30, 0, 5, 5, Switch, Prototype, "2026-11-30",
          gettext_noop("Terrain"), gettext_noop("Greenland"), gettext_noop("Shore and swamp plants"), "deco_clusters",
          gettext_noop("Plants in groups: distance between the groups in nodes"))
GM_SWITCH(deco_clusters_keep_off, Deco, true, true, 0, 1, 0, 1, 1, Switch, Prototype, "2026-11-30",
          gettext_noop("Terrain"), gettext_noop("Greenland"), gettext_noop("Shore and swamp plants"), "deco_clusters",
          gettext_noop("Plants in groups: none next to the bushes, reeds and stones placed on the map (0 off, 1 on)"))
GM_SWITCH(deco_grass, Deco, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-11-01",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Tall grass"), "", gettext_noop("Tall grass"))
GM_SWITCH(deco_grass_fill, Deco, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-11-01",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Tall grass"), "deco_grass",
          gettext_noop("Tall grass without large gaps"))
GM_SWITCH(deco_grass_free, Deco, false, true, 0, 3, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Tall grass"), "deco_grass",
          gettext_noop("Tall grass at borders"))
GM_SWITCH(deco_wasteland_grass, Deco, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Tall grass"), "",
          gettext_noop("Bunch grass in the wasteland"))
GM_SWITCH(ground_apron, Deco, false, true, 0, 3, 0x0f, 1, 1, Stages, Accepted, "2026-11-08",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground apron"), "",
          gettext_noop("Calm ground around the buildings, without grass (0 off, 1 narrow, 2 medium, 3 wide)"))
GM_SWITCH(ground_apron_nature, Deco, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Seam at rocks"), "ground_apron",
          gettext_noop("Narrow seam of calm ground at the foot of rocks and plants (with the ground apron)"))
GM_SWITCH(ground_apron_walls_only, Deco, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-12",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Seam only at walls"), "ground_apron",
          gettext_noop("Ground apron only at the walls of a building, not around the ground drawn with it"))
GM_SWITCH(roads, Roads, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Soft roads"), "", gettext_noop("Soft roads"))
GM_SWITCH(roads_round, Roads, false, true, 0, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Soft roads"), "roads",
          gettext_noop("Round the bends"))
GM_SWITCH(roads_detail, Roads, false, true, 0, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Soft roads"), "roads",
          gettext_noop("Road detail"))
GM_SWITCH(roads_wild, Roads, false, true, 0, 4, 0, 4, 4, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Soft roads"), "roads",
          gettext_noop("Overgrown"))
GM_SWITCH(roads_holes, Roads, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Soft roads"), "roads",
          gettext_noop("Holes in the middle"))
