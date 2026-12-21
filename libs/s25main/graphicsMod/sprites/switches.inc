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
GM_SWITCH(hd_variants, Hd, false, true, 0, 1, 0x03, 1, 1, Stages, Prototype, "2026-10-31", gettext_noop("Sprites"),
          gettext_noop("HD"), gettext_noop("HD variants"), "hd",
          gettext_noop("HD variants by position (0 variant 0 everywhere)"))
GM_SWITCH(mill_sails_smooth, Hd, false, true, 0, 3, 0x0f, 0, 3, Stages, Prototype, "2026-11-09",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("Smooth mill sails"), "hd_variants",
          gettext_noop("Mill sails with HD in-between images (0 original, 1 same speed, 2 slower, 3 half speed)"))
GM_SWITCH(flag_pace, Hd, false, true, 0, 1, 0x03, 0, 1, Stages, Prototype, "2026-11-14", gettext_noop("Sprites"),
          gettext_noop("HD"), gettext_noop("Faster flags"), "hd",
          gettext_noop("Road flags with HD images wave a little faster (0 pace of the original)"))
GM_SWITCH(tree_smooth, Hd, false, true, 0, 1, 0x03, 0, 1, Stages, Prototype, "2026-11-28", gettext_noop("Sprites"),
          gettext_noop("Trees"), gettext_noop("Smooth trees"), "hd",
          gettext_noop("Trees with HD images sway smoothly: the in-between images of the package, else the frames "
                       "blended (0 frames of the original)"))
GM_SWITCH(hd_player_smooth, Hd, false, false, 0, 2, 0, 2, 2, Internal, Accepted, "2026-10-24",
          gettext_noop("Sprites"), gettext_noop("Figures"), gettext_noop("Soft player color"), "",
          gettext_noop("Soft player color"))
GM_SWITCH(overlay_font_shown, Font, true, false, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Sprites"), gettext_noop("Font"), gettext_noop("Overlay font"), "", gettext_noop("Overlay font"))
GM_SWITCH(overlay_font_min_zoom_percent, Font, false, true, 0, 100, 0, 100, 100, Switch, Prototype, "2026-11-27",
          gettext_noop("Sprites"), gettext_noop("Font"), gettext_noop("Smallest zoom of the font"),
          "overlay_font_shown",
          gettext_noop("Overlay font: zoomed out below this zoom in percent the texts over the buildings keep the size "
                       "they have at it (0 they follow every zoom)"))
GM_SWITCH(wind_forest, Hd, false, true, 0, 1, 0x03, 0, 1, Stages, Prototype, "2026-11-22",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "",
          gettext_noop("Wind in the forests: gusts run over the trees, the crowns lean and swing back, the leaves "
                       "turn lighter"))
GM_SWITCH(wind_forest_tilt_deg, Hd, false, true, 0, 15, 0, 9, 9, Switch, Prototype, "2026-11-22",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: largest lean of the crowns in degrees"))
GM_SWITCH(wind_forest_speed_nodes_s, Hd, false, true, 1, 12, 0, 4, 4, Switch, Prototype, "2026-11-22",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: speed of the gusts in nodes per second"))
GM_SWITCH(wind_forest_width_nodes, Hd, false, true, 4, 40, 0, 9, 9, Switch, Prototype, "2026-11-22",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: width of a gust in nodes"))
GM_SWITCH(wind_forest_recoil_percent, Hd, false, true, 0, 100, 0, 30, 30, Switch, Prototype, "2026-11-22",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: swing back after the gust in percent of the lean"))
GM_SWITCH(wind_forest_brighten_percent, Hd, false, true, 0, 100, 0, 50, 50, Switch, Prototype, "2026-11-22",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: brightening of the leaves in the gust in percent"))
GM_SWITCH(wind_forest_gust_gap_s, Hd, false, true, 0, 600, 0, 120, 120, Switch, Prototype, "2026-11-23",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: mean time between two fronts of gusts in seconds (0: all the time)"))
GM_SWITCH(wind_forest_trunk_percent, Hd, false, true, 0, 80, 0, 25, 25, Switch, Prototype, "2026-11-30",
          gettext_noop("Sprites"), gettext_noop("Trees"), gettext_noop("Wind in the forests"), "wind_forest",
          gettext_noop("Wind in the forests: share of the height of a tree from its foot that stays rigid in "
                       "percent, the crown above it bends"))
