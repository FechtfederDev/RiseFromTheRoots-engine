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
GM_SWITCH(terrain_detail, Terrain, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground detail"), "terrain",
          gettext_noop("Ground detail"))
GM_SWITCH(terrain_detail_style, Terrain, false, false, 0, 3, 0, 1, 1, Fixed, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground detail: style"), "terrain",
          gettext_noop("Style of the detail"))
GM_SWITCH(terrain_zoom_soft, Terrain, false, true, 0, 3, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Terrain"), gettext_noop("Common"), gettext_noop("Ground shader"), "terrain",
          gettext_noop("Soft when zoomed in"))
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
