// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Rows of the register of the graphics mod (graphicsMod/Register.h) for this family, one per switch, the texts
// in English (the translations are in graphicsMod/languages):
// GM_SWITCH(key, tab, onOff, saved, min, max, menuStages, default, onValue, art, status, date, group, subgroup,
//           menuItem, dependsOn, text)
GM_SWITCH(wall_light, Light, false, true, 0, 7, 0, 5, 5, Switch, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Wall light"), "",
          gettext_noop("Wall light (0 off, 4 flatter, 5 level 2.5)"))
GM_SWITCH(wall_light_slope, Light, false, false, 0, 3, 0, 2, 2, Internal, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Wall light: fine values"), "wall_light",
          gettext_noop("Wall light: buildings on a shaded slope (0 off)"))
GM_SWITCH(wall_light_slope_objects, Light, false, false, 0, 1, 0, 1, 1, Internal, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Wall light: fine values"), "wall_light",
          gettext_noop("Wall light: stones and decoration on a shaded slope (0 off)"))
GM_SWITCH(wall_light_sun_height, Light, false, false, 0, 3, 0, 1, 1, Internal, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Wall light: fine values"), "wall_light",
          gettext_noop("Wall light: objects in the mountain shadow by height (0 off, 1 soft, 2/3 steps)"))
GM_SWITCH(gbuffer, Diagnosis, false, false, 0, 1, 0, 1, 1, Fixed, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("G-buffer"), "",
          gettext_noop("G-buffer in the mask pass"))
