// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Rows of the register of the graphics mod (graphicsMod/Register.h) for this family, one per switch, the texts
// in English (the translations are in graphicsMod/languages):
// GM_SWITCH(key, tab, onOff, saved, min, max, menuStages, default, onValue, art, status, date, group, subgroup,
//           menuItem, dependsOn, text)

GM_SWITCH(hd, Main, true, false, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Sprites"), gettext_noop("HD"), gettext_noop("HD graphics"), "",
          gettext_noop("HD graphics (F6)"))
GM_SWITCH(look, Main, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Shader look"), "",
          gettext_noop("Shaders (F7)"))
GM_SWITCH(new_look, Main, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Top level"), "", gettext_noop("New look"), "", gettext_noop("New look (F5)"))
GM_SWITCH(ui_theme, Main, true, true, 0, 1, 0x03, 0, 1, Stages, Accepted, "2026-11-07",
          gettext_noop("Top level"), "", gettext_noop("New interface"), "",
          gettext_noop("New interface (0 off, 1 Roman plan)"))
GM_SWITCH(shaders, Diagnosis, true, true, 0, 1, 0x03, 0, 0, Diagnosis, Diagnosis, "2026-10-24",
          gettext_noop("Developer/diagnosis"), gettext_noop("Common"), gettext_noop("Shaders without look package"), "",
          gettext_noop("Shaders without look package"))
GM_SWITCH(look_passes, Diagnosis, true, false, 0, 1, 0x03, 1, 1, Diagnosis, Diagnosis, "2026-10-24",
          gettext_noop("Developer/diagnosis"), gettext_noop("Light"), gettext_noop("Look passes"), "look",
          gettext_noop("Look passes (light and color)"))
GM_SWITCH(glsl_reload, Diagnosis, true, false, 0, 1, 0x03, 0, 1, Diagnosis, Diagnosis, "2026-10-25",
          gettext_noop("Developer/diagnosis"), gettext_noop("Common"), gettext_noop("GLSL from the source folder"), "",
          gettext_noop("GLSL from the source folder (reload)"))
GM_SWITCH(far_zoom_lod, Main, false, true, 0, 2, 0x07, 0, 1, Stages, Prototype, "2026-10-26",
          gettext_noop("Top level"), "", gettext_noop("Simplify far zoom"), "",
          gettext_noop("Simplify far zoom (0 off, 1 subtle, 2 strong)"))
