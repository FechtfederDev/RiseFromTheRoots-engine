// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Rows of the register of the graphics mod (graphicsMod/Register.h) for this family, one per switch, the texts
// in English (the translations are in graphicsMod/languages):
// GM_SWITCH(key, tab, onOff, saved, min, max, menuStages, default, onValue, art, status, date, group, subgroup,
//           menuItem, dependsOn, text)

GM_SWITCH(water_river, Water, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water decoration"), "water",
          gettext_noop("Rivers: flow"))
GM_SWITCH(water_river_lake, Water, false, true, 0, 2, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water decoration"), "water_river",
          gettext_noop("Rivers: tilted lakes calm"))
GM_SWITCH(water_river_view, Water, true, false, 0, 1, 0x03, 1, 1, Diagnosis, Diagnosis, "2026-10-24",
          gettext_noop("Developer/diagnosis"), gettext_noop("Water"), gettext_noop("River view"), "water_river",
          gettext_noop("Rivers: data view"))
GM_SWITCH(water_wake, Water, false, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Water & coast"), gettext_noop("Common"), gettext_noop("Water decoration"), "water",
          gettext_noop("Wake behind ships"))
