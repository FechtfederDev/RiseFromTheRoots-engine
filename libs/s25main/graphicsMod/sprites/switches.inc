// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Rows of the register of the graphics mod (graphicsMod/Register.h) for this family, one per switch, the texts
// in English (the translations are in graphicsMod/languages):
// GM_SWITCH(key, tab, onOff, saved, min, max, menuStages, default, onValue, art, status, date, group, subgroup,
//           menuItem, dependsOn, text)

GM_SWITCH(hd_world, Hd, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("HD in the world"), "hd",
          gettext_noop("HD in the world"))
GM_SWITCH(hd_ui, Hd, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("HD in windows and menus"), "hd",
          gettext_noop("HD in windows and menus"))
GM_SWITCH(hd_variants, Hd, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-11", gettext_noop("Sprites"),
          gettext_noop("HD"), gettext_noop("HD variants"), "hd",
          gettext_noop("HD variants by position (0 variant 0 everywhere)"))
GM_SWITCH(mill_sails_smooth, Hd, false, true, 0, 3, 0x0f, 3, 3, Stages, Accepted, "2026-12-11",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Smooth mill sails"), "hd_variants",
          gettext_noop("Mill sails with HD in-between images (0 original, 1 same speed, 2 slower, 3 half speed)"))
GM_SWITCH(flag_pace, Hd, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-11", gettext_noop("Sprites"),
          gettext_noop("HD"), gettext_noop("Faster flags"), "hd",
          gettext_noop("Road flags with HD images wave a little faster (0 pace of the original)"))
GM_SWITCH(tree_smooth, Hd, false, true, 0, 1, 0x03, 0, 1, Stages, Prototype, "2026-11-28", gettext_noop("Sprites"),
          gettext_noop("Trees"), gettext_noop("Smooth trees"), "hd",
          gettext_noop("Trees with HD images sway smoothly: the in-between images of the package, else the frames "
                       "blended (0 frames of the original)"))
GM_SWITCH(ground_patch_merge, Hd, false, true, 0, 1, 0x03, 1, 1, Stages, Prototype, "2026-12-13",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Merged ground patches"), "hd",
          gettext_noop("The sand of charcoal piles close to each other merges into one area with one rim (0 each "
                       "pile with its own rim)"))
GM_SWITCH(ground_patch_terrain, Hd, false, true, 0, 1, 0x03, 1, 1, Stages, Prototype, "2026-12-13",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Ground patches in the sand"), "ground_patch_merge",
          gettext_noop("Merged ground patches in the sand of the ground textures, fading softly into the ground "
                       "(0 in the pixels of the sprites)"))
GM_SWITCH(construction_aid_hd, Hd, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-19",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Upscaled building site symbols"), "hd",
          gettext_noop("The symbols of the building sites of the graphics set (0 those of the original)"))
GM_SWITCH(construction_aid_float, Hd, false, true, 0, 1, 0x03, 1, 1, Stages, Prototype, "2026-12-14",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Floating construction aid"), "hd",
          gettext_noop("The symbols of the building sites with an HD shadow float over their shadow and pulse gently "
                       "(0 they stand on the ground as in the original)"))
GM_VALUE_PAGE(construction_aid_float, 95, Listed, gettext_noop("Floating construction aid"))
GM_SLIDER(construction_aid_pulse_percent, construction_aid_float, gettext_noop("Size of the pulse"))
GM_SLIDER(construction_aid_period_ms, construction_aid_float, gettext_noop("Length of a pulse"))
GM_SLIDER(construction_aid_height_px, construction_aid_float, gettext_noop("Height over the shadow"))
GM_SLIDER(construction_aid_shadow_percent, construction_aid_float, gettext_noop("Shadow against the pulse"))
GM_SLIDER(construction_aid_phase_percent, construction_aid_float, gettext_noop("Spread of the pulses"))
GM_SLIDER(construction_aid_shadow_opacity_percent, construction_aid_float, gettext_noop("Opacity of the shadow"))
GM_SWITCH(construction_aid_pulse_percent, Hd, false, true, 0, 20, 0, 3, 3, Switch, Prototype, "2026-12-14",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Floating construction aid"),
          "construction_aid_float",
          gettext_noop("Floating construction aid: change of the size of the symbols in the pulse in percent"))
GM_SWITCH(construction_aid_period_ms, Hd, false, true, 500, 10000, 0, 2400, 2400, Switch, Prototype, "2026-12-14",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Floating construction aid"),
          "construction_aid_float",
          gettext_noop("Floating construction aid: length of one pulse in milliseconds"))
GM_SWITCH(construction_aid_height_px, Hd, false, true, 0, 16, 0, 4, 4, Switch, Prototype, "2026-12-14",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Floating construction aid"),
          "construction_aid_float",
          gettext_noop("Floating construction aid: height of the symbols over their shadow in pixels at zoom 1"))
GM_SWITCH(construction_aid_shadow_percent, Hd, false, true, -100, 100, 0, 50, 50, Switch, Prototype, "2026-12-14",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Floating construction aid"),
          "construction_aid_float",
          gettext_noop("Floating construction aid: the shadow gets smaller and fainter while its symbol grows, in "
                       "percent of the pulse of the symbol (negative: it grows with it)"))
GM_SWITCH(construction_aid_phase_percent, Hd, false, true, 0, 100, 0, 0, 0, Switch, Prototype, "2026-12-14",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Floating construction aid"),
          "construction_aid_float",
          gettext_noop("Floating construction aid: spread of the pulses of the building sites over a period in "
                       "percent (0 all in step)"))
GM_SWITCH(construction_aid_shadow_opacity_percent, Hd, false, true, 0, 100, 0, 65, 65, Switch, Prototype,
          "2026-12-14", gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Floating construction aid"),
          "construction_aid_float",
          gettext_noop("Floating construction aid: opacity of the shadow on the ground in percent (the package gives "
                       "only its shape)"))
GM_SWITCH(hd_player_smooth, Hd, false, false, 0, 2, 0, 2, 2, Internal, Accepted, "2026-10-24",
          gettext_noop("Sprites"), gettext_noop("Figures"), gettext_noop("Soft player color"), "",
          gettext_noop("Soft player color"))
GM_SWITCH(overlay_font_shown, Font, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Sprites"), gettext_noop("Font"), gettext_noop("Overlay font"), "", gettext_noop("Overlay font"))
GM_VALUE_PAGE(overlay_font_shown, 180, Listed, gettext_noop("Overlay font"))
GM_SLIDER(overlay_font_min_zoom_percent, overlay_font_shown, gettext_noop("Smallest zoom of the font (percent)"))
GM_SWITCH(overlay_font_min_zoom_percent, Font, false, true, 0, 100, 0, 100, 100, Switch, Prototype, "2026-11-27",
          gettext_noop("Sprites"), gettext_noop("Font"), gettext_noop("Smallest zoom of the font"),
          "overlay_font_shown",
          gettext_noop("Overlay font: zoomed out below this zoom in percent the texts over the buildings keep the size "
                       "they have at it (0 they follow every zoom)"))
GM_SWITCH(wind_forest, Hd, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-11",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "hd",
          gettext_noop("Wind in the forests: gusts run over the trees, the crowns lean and swing back, the leaves "
                       "turn lighter"))
GM_VALUE_PAGE(wind_forest, 90, Listed, gettext_noop("Wind in the forests"))
GM_SLIDER(wind_forest_tilt_deg, wind_forest, gettext_noop("Lean"))
GM_SLIDER(wind_forest_trunk_percent, wind_forest, gettext_noop("Rigid trunk"))
GM_SLIDER(wind_forest_speed_nodes_s, wind_forest, gettext_noop("Speed of the gusts"))
GM_SLIDER(wind_forest_width_nodes, wind_forest, gettext_noop("Width of a gust"))
GM_SLIDER(wind_forest_recoil_percent, wind_forest, gettext_noop("Swing back"))
GM_SLIDER(wind_forest_brighten_percent, wind_forest, gettext_noop("Lighter leaves"))
GM_SLIDER(wind_forest_gust_gap_s, wind_forest, gettext_noop("Gust gap"))
GM_SWITCH(wind_forest_tilt_deg, Hd, false, true, 0, 15, 0, 2, 2, Switch, Accepted, "2026-12-11",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: largest lean of the crowns in degrees"))
GM_SWITCH(wind_forest_speed_nodes_s, Hd, false, true, 1, 12, 0, 7, 7, Switch, Accepted, "2026-12-11",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: speed of the gusts in nodes per second"))
GM_SWITCH(wind_forest_width_nodes, Hd, false, true, 4, 40, 0, 26, 26, Switch, Accepted, "2026-12-11",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: width of a gust in nodes"))
GM_SWITCH(wind_forest_recoil_percent, Hd, false, true, 0, 100, 0, 24, 24, Switch, Accepted, "2026-12-11",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: swing back after the gust in percent of the lean"))
GM_SWITCH(wind_forest_brighten_percent, Hd, false, true, 0, 100, 0, 2, 2, Switch, Accepted, "2026-12-11",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: brightening of the leaves in the gust in percent"))
GM_SWITCH(wind_forest_gust_gap_s, Hd, false, true, 0, 600, 0, 45, 45, Switch, Accepted, "2026-12-11",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: mean time between two fronts of gusts in seconds (0: all the time)"))
GM_SWITCH(wind_forest_trunk_percent, Hd, false, true, 0, 80, 0, 65, 65, Switch, Accepted, "2026-12-11",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: share of the height of a tree from its foot that stays rigid in "
                       "percent, the crown above it bends"))
