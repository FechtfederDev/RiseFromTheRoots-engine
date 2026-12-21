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
          gettext_noop("Shaders (F7 with the developer menu)"))
GM_SWITCH(new_look, Main, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-10-24",
          gettext_noop("Top level"), "", gettext_noop("New look"), "", gettext_noop("New look (F5)"))
GM_SWITCH(radius_preview, Main, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Reach of buildings"), "",
          gettext_noop("Reach of a building on the map: a bronze line with a dark halo instead of the red squares of "
                       "the original, also round an own building the mouse rests on, without the game addon \"Show "
                       "building radius\" too, in the military view only round buildings that hold land (0 original, 1 "
                       "line)"))
GM_SWITCH(ui_theme, Main, true, true, 0, 1, 0x03, 0, 1, Stages, Accepted, "2026-11-07",
          gettext_noop("Top level"), "", gettext_noop("New interface"), "",
          gettext_noop("New interface (0 off, 1 Roman plan)"))
GM_SWITCH(victory_review, Main, true, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-12-19",
          gettext_noop("Top level"), "", gettext_noop("Review of the game at its end"), "ui_theme",
          gettext_noop("End of the game: a window with the growth of the realms on the map and the statistics of all "
                       "players instead of the one with the winner only; its record is kept beside the savegame"))
GM_SWITCH(ui_menu_chronicle, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Settlement chronicle"), "ui_theme",
          gettext_noop("Main menu: recorded settlements grow one after the other (0 off, 1 on)"))
GM_SWITCH(ui_menu_chronicle_at, Main, false, false, 0, 100, 0, 0, 0, Internal, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Settlement chronicle still"), "ui_menu_chronicle",
          gettext_noop("Main menu chronicle: still at this part of its cycle (per cent, 0 runs)"))
GM_SWITCH(ui_menu_chronicle_full, Main, false, true, 0, 2, 0x07, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Settlement chronicle size"), "ui_menu_chronicle",
          gettext_noop("Main menu chronicle beside the buttons: 0 the whole settlement fits, 1 the HQ stays in "
                       "place, 2 the camera zooms out with the growing border"))
GM_SWITCH(ui_menu_chronicle_nr, Main, false, false, 0, 99, 0, 0, 0, Internal, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Settlement chronicle number"), "ui_menu_chronicle",
          gettext_noop("Main menu chronicle: number of the chronicle in still and reproducible frames"))
GM_SWITCH(ui_menu_chronicle_fx, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Settlement chronicle effects"), "ui_menu_chronicle",
          gettext_noop("Main menu chronicle: borders grow out of new military buildings, finished buildings light up, "
                       "threads sway between the flags (0 off, 1 on)"))
GM_VALUE_PAGE(ui_menu_chronicle_fx, 170, Listed, gettext_noop("Chronicle of the main menu"))
GM_SLIDER(ui_menu_chronicle_light_ms, ui_menu_chronicle_fx, gettext_noop("Light of a finished building (ms)"))
GM_SLIDER(ui_menu_chronicle_light_percent, ui_menu_chronicle_fx, gettext_noop("Strength of the light (percent)"))
GM_SWITCH(ui_menu_chronicle_light_ms, Main, false, true, 0, 3000, 0, 1500, 1500, Switch, Prototype, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Light of a finished building"), "ui_menu_chronicle_fx",
          gettext_noop("Main menu chronicle: milliseconds the light on a finished building lasts, its rings "
                       "and embers and the gilding of its outline (0 no light)"))
GM_SWITCH(ui_menu_chronicle_light_percent, Main, false, true, 0, 100, 0, 50, 50, Switch, Prototype, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Strength of the light"), "ui_menu_chronicle_fx",
          gettext_noop("Main menu chronicle: size and opacity of the light on a finished building in percent of the "
                       "full light (0 no light)"))
GM_SWITCH(ui_splash_tributes, Main, false, true, 0, 3, 0, 1, 1, Switch, Prototype, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Tributes on the splash screen"), "ui_theme",
          gettext_noop("Splash screen of the new interface: the logo of Return to the Roots and a paw print in memory "
                       "of Attila, 0 neither, 1 the logo above the line at the foot and the paw in the corner at the "
                       "right, 2 the logo below the subtitle, 3 the logo in the corner at the left"))
GM_SWITCH(ui_menu_tree, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Main menu as a tree"), "ui_theme",
          gettext_noop("Main menu as a tree: a bronze engraving of a tree beside the buttons, its roots along the "
                       "bottom (0 off, 1 on)"))
GM_SWITCH(ui_menu_tree_at, Main, false, false, 0, 960, 0, 0, 0, Internal, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Main menu tree still"), "ui_menu_tree",
          gettext_noop("Main menu as a tree: still at this time after it was first shown (frames of 1/30 s, 0 runs)"))
GM_SWITCH(ui_loading_screen, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Loading screen"), "ui_menu_tree",
          gettext_noop("Loading screen of a game in the style of the main menu as a tree: its picture in a frame and a "
                       "bar of the progress (0 the screen of RttR, 1 new)"))
GM_SWITCH(ui_map_gallery, Main, false, true, 0, 1, 0x03, 0, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Map gallery"), "ui_menu_tree",
          gettext_noop("Selection of maps: the maps as pictures instead of a table (0 table, 1 pictures)"))
GM_SWITCH(ui_post_cards, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-19",
          gettext_noop("Top level"), "", gettext_noop("Messages as cards"), "ui_theme",
          gettext_noop("New messages of the post office show as small cards at the edge of the screen; a click shows "
                       "the place"))
GM_VALUE_PAGE(ui_post_cards, 175, Listed, gettext_noop("Messages as cards"))
GM_SLIDER(ui_post_cards_s, ui_post_cards, gettext_noop("A card stays"))
GM_SLIDER(ui_post_cards_attack_s, ui_post_cards, gettext_noop("A card of an attack stays"))
GM_SWITCH(ui_minimap_picture, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-20",
          gettext_noop("Top level"), "", gettext_noop("Maps as pictures"), "",
          gettext_noop("Maps in the game and in the menus: the ground from above with its HD textures, relief, shores, "
                       "trees, borders and roads, unknown land stays black (0 the original maps, also without HD "
                       "ground, 1 the pictures)"))
GM_SWITCH(ui_minimap_resize, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-20",
          gettext_noop("Top level"), "", gettext_noop("Size of the outline map"), "",
          gettext_noop("The window of the outline map is drawn larger or smaller at its frame and keeps its size"))
GM_VALUE_PAGE(ui_minimap_resize, 176, Listed, gettext_noop("Size of the outline map"))
GM_SLIDER(ui_minimap_edge_px, ui_minimap_resize, gettext_noop("Edge of the map (px)"))
GM_SWITCH(ui_minimap_edge_px, Main, false, true, 0, 2160, 0, 0, 0, Switch, Accepted, "2026-12-20",
          gettext_noop("Top level"), "", gettext_noop("Edge of the outline map"), "ui_minimap_resize",
          gettext_noop("Window of the outline map: edge of the square the map is fitted into in pixels, as it was "
                       "drawn last (0 the two sizes of the original)"))
GM_SWITCH(ui_post_cards_s, Main, false, true, 2, 60, 0, 8, 8, Switch, Accepted, "2026-12-19",
          gettext_noop("Top level"), "", gettext_noop("A card stays"), "ui_post_cards",
          gettext_noop("Messages as cards: seconds a card stays"))
GM_SWITCH(ui_post_cards_attack_s, Main, false, true, 2, 60, 0, 20, 20, Switch, Accepted, "2026-12-19",
          gettext_noop("Top level"), "", gettext_noop("A card of an attack stays"), "ui_post_cards",
          gettext_noop("Messages as cards: seconds the card of an attack or of a building lost by one stays"))
GM_SWITCH(ui_post_window, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-20",
          gettext_noop("Top level"), "", gettext_noop("Window of the messages"), "ui_theme",
          gettext_noop("The post office as a list of all messages with the one chosen large on parchment"))
GM_SWITCH(smooth_zoom, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Smooth wheel zoom"), "",
          gettext_noop("Smooth wheel zoom (0 off, 1 on: quick ticks zoom faster, the view glides)"))
GM_SWITCH(smooth_zoom_step, Main, false, true, 0, 4, 0x1F, 2, 2, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Wheel zoom step"), "smooth_zoom",
          gettext_noop("Smooth wheel zoom: step of a single tick up to zoom 1 (0 to 4: 5, 6, 7, 8, 10 percent)"))
GM_SWITCH(smooth_zoom_speedup, Main, false, true, 0, 3, 0x0F, 2, 2, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Wheel zoom speed-up"), "smooth_zoom",
          gettext_noop("Smooth wheel zoom: largest step of quick ticks (0 none, 1 to 3: 15, 22, 30 percent)"))
GM_SWITCH(smooth_zoom_glide, Main, false, true, 0, 3, 0x0F, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Wheel zoom glide"), "smooth_zoom",
          gettext_noop("Smooth wheel zoom: glide of the view (0 short, 1 medium, 2 long, 3 very long)"))
GM_SWITCH(smooth_zoom_near, Main, false, true, 0, 3, 0x0F, 2, 2, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Wheel zoom near step"), "smooth_zoom",
          gettext_noop("Smooth wheel zoom: single tick at zoom 3 in percent of the step (0 to 3: 100, 80, 60, 45)"))
GM_SWITCH(smooth_zoom_ease, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Wheel zoom soft start"), "smooth_zoom",
          gettext_noop("Smooth wheel zoom: start of the glide (0 at once, 1 soft)"))
GM_SWITCH(hold_zoom, Main, false, true, 0, 1, 0x03, 0, 1, Stages, Accepted, "2026-11-09",
          gettext_noop("Top level"), "", gettext_noop("Zoom keys"), "",
          gettext_noop("Zoom with Page Up and Page Down (0 off, 1 on: a tap is a small step, holding zooms on)"))
GM_SWITCH(hold_zoom_speed, Main, false, true, 0, 3, 0x0F, 1, 1, Stages, Accepted, "2026-11-09",
          gettext_noop("Top level"), "", gettext_noop("Zoom keys speed"), "hold_zoom",
          gettext_noop("Zoom keys held: whole zoom range in 1.5, 1, 0.7 or 0.5 seconds (0 to 3)"))
GM_SWITCH(look_fade, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-11-11",
          gettext_noop("Top level"), "", gettext_noop("Fade of the all key"), "",
          gettext_noop("All key (F5): the looks fade into each other (0 at once, 1 blurred fade)"))
GM_SWITCH(look_fade_time, Main, false, true, 0, 2, 0x07, 1, 1, Stages, Accepted, "2026-11-11",
          gettext_noop("Top level"), "", gettext_noop("Fade time of the all key"), "look_fade",
          gettext_noop("Fade of the all key: length (0 to 2: 150, 250, 350 ms)"))
GM_SWITCH(look_fade_at, Main, false, false, 0, 100, 0, 0, 0, Internal, Accepted, "2026-11-11",
          gettext_noop("Top level"), "", gettext_noop("Fade of the all key still"), "look_fade",
          gettext_noop("Fade of the all key: still at this part of its time (per cent, 0 runs)"))
GM_SWITCH(power_saving, Main, true, true, 0, 1, 0, 1, 1, Switch, Prototype, "2026-12-11",
          gettext_noop("Top level"), "", gettext_noop("Power saving"), "",
          gettext_noop("Power saving: no more frames than the display shows, fewer while another window is used or "
                       "the paused game stands still"))
GM_VALUE_PAGE(power_saving, 10, Listed, gettext_noop("Power saving"))
GM_SLIDER(power_saving_max_fps, power_saving, gettext_noop("Highest frame rate (fps)"))
GM_SLIDER(power_saving_idle_fps, power_saving, gettext_noop("Without input (fps)"))
GM_SLIDER(power_saving_idle_s, power_saving, gettext_noop("Without input after (s)"))
GM_SLIDER(power_saving_background_fps, power_saving, gettext_noop("In the background (fps)"))
GM_SWITCH(power_saving_max_fps, Main, false, true, 0, 240, 0, 60, 60, Switch, Prototype, "2026-12-11",
          gettext_noop("Top level"), "", gettext_noop("Highest frame rate"), "power_saving",
          gettext_noop("Power saving: highest frame rate with vertical sync in frames per second (0: the display)"))
GM_SWITCH(power_saving_idle_fps, Main, false, true, 0, 120, 0, 0, 0, Switch, Prototype, "2026-12-11",
          gettext_noop("Top level"), "", gettext_noop("Frame rate without input"), "power_saving",
          gettext_noop("Power saving: frame rate while the player only watches in frames per second (0: as always)"))
GM_SWITCH(power_saving_idle_s, Main, false, true, 1, 60, 0, 3, 3, Switch, Prototype, "2026-12-11",
          gettext_noop("Top level"), "", gettext_noop("Time without input"), "power_saving",
          gettext_noop("Power saving: seconds without input of the player until he only watches"))
GM_SWITCH(power_saving_background_fps, Main, false, true, 0, 120, 0, 30, 30, Switch, Prototype, "2026-12-11",
          gettext_noop("Top level"), "", gettext_noop("Frame rate in the background"), "power_saving",
          gettext_noop("Power saving: frame rate while another window is used in frames per second (0: as always)"))
GM_SWITCH(shaders, Diagnosis, true, true, 0, 1, 0x03, 0, 0, Diagnosis, Diagnosis, "2026-10-24",
          gettext_noop("Developer/diagnosis"), gettext_noop("Common"), gettext_noop("Shaders without look package"), "",
          gettext_noop("Shaders without look package"))
GM_SWITCH(look_passes, Diagnosis, true, false, 0, 1, 0x03, 1, 1, Diagnosis, Diagnosis, "2026-10-24",
          gettext_noop("Developer/diagnosis"), gettext_noop("Light"), gettext_noop("Look passes"), "look",
          gettext_noop("Look passes (light and color)"))
GM_SWITCH(glsl_reload, Diagnosis, true, true, 0, 1, 0x03, 0, 1, Diagnosis, Diagnosis, "2026-10-25",
          gettext_noop("Developer/diagnosis"), gettext_noop("Common"), gettext_noop("GLSL from the source folder"), "",
          gettext_noop("GLSL from the source folder (reload)"))
GM_SWITCH(far_zoom_lod, Main, false, true, 0, 2, 0x07, 2, 2, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Simplify far zoom"), "",
          gettext_noop("Simplify far zoom (0 off, 1 subtle, 2 strong)"))
GM_SWITCH(far_zoom_shadows, Main, false, true, 0, 3, 0x0F, 3, 3, Stages, Accepted, "2026-11-26",
          gettext_noop("Top level"), "", gettext_noop("Far zoom shadows"), "far_view",
          gettext_noop("Far zoom shadows with the views on and none chosen and the map look on: 0 all effects as near, "
                       "1 effects left out, 2 cast shadows without the mask pass, 3 cast shadows on the ground only"))
GM_VALUE_PAGE(far_zoom_shadows, 110, Listed, gettext_noop("Far zoom shadows"))
GM_SLIDER(far_zoom_cast_shadow, far_zoom_shadows, gettext_noop("Darkness far out"))
GM_SLIDER(cast_shadow_receive_batch, far_zoom_shadows, gettext_noop("Sorted at every zoom (0 off, 1 on)"))
GM_SWITCH(map_look, Main, false, true, 0, 3, 0x0F, 0, 2, Stages, Accepted, "2026-11-08",
          gettext_noop("Top level"), "", gettext_noop("Map look far out"), "",
          gettext_noop("Map look far out (0 off, 1 effects left out, 2 subtle map, 3 strong map)"))
GM_SWITCH(map_look_onset, Main, false, true, 0, 4, 0x1F, 2, 2, Stages, Accepted, "2026-11-08",
          gettext_noop("Top level"), "", gettext_noop("Map look starts"), "map_look",
          gettext_noop("Map look starts (0 much later, 2 normal, 4 much earlier)"))
GM_SWITCH(map_look_exponent, Main, false, true, 0, 9, 0x3FF, 7, 7, Stages, Accepted, "2026-11-08",
          gettext_noop("Top level"), "", gettext_noop("Map look by screen size"), "map_look",
          gettext_noop("Map look by screen size (exponent of the area: 0 same zoom, 9 almost the same map part)"))
GM_SWITCH(map_look_roads, Main, false, true, 0, 4, 0x1F, 3, 3, Stages, Accepted, "2026-11-08",
          gettext_noop("Top level"), "", gettext_noop("Map look roads"), "map_look",
          gettext_noop("Light of the roads in the map look (0 none, 1 faint, 2 clear, 3 strong, 4 very strong)"))
GM_SWITCH(map_look_traffic, Main, false, true, 0, 3, 0x0F, 2, 2, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Map look traffic"), "map_look",
          gettext_noop("Light of the roads by their traffic (0 all alike, 1 slight, 2 clear, 3 strong difference)"))
GM_SWITCH(map_look_style, Main, false, true, 0, 2, 0x06, 2, 2, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Map look style"), "map_look",
          gettext_noop("Style of the map look (1 sepia plan drawn in ink, 2 only the glow; 0 as 2)"))
GM_SWITCH(map_look_border_smooth, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-11-27",
          gettext_noop("Top level"), "", gettext_noop("Map look smooth borders"), "map_look",
          gettext_noop("Band of the borders in the map look (0 with corners, 1 smooth corners)"))
GM_SWITCH(map_look_roads_smooth, Main, false, true, 0, 2, 0x07, 1, 1, Stages, Accepted, "2026-11-09",
          gettext_noop("Top level"), "", gettext_noop("Map look smooth roads"), "map_look",
          gettext_noop("Light of the roads in the map look (0 with corners, 1 bends as the soft roads, 2 round)"))
GM_SWITCH(far_view, Main, true, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Views of the far map"), "",
          gettext_noop("Views of the far map with the switch at the top (0 off: the far map as without views, 1 on)"))
GM_VALUE_PAGE(far_view, 140, Listed, gettext_noop("Far view blueprint"))
GM_SLIDER(far_view_blueprint_opacity_percent, far_view, gettext_noop("Opacity of objects"))
GM_SLIDER(far_view_blueprint_outline_percent, far_view, gettext_noop("Outline strength"))
GM_SLIDER(far_view_blueprint_outline_px, far_view, gettext_noop("Outline width"))
GM_SLIDER(far_view_blueprint_glow_percent, far_view, gettext_noop("Gold"))
GM_SLIDER(far_view_blueprint_highlight_outline, far_view, gettext_noop("Outline of the highlighted (0 off, 1 on)"))
GM_SWITCH(far_view_sites, Main, false, false, 0, 1, 0, 0, 0, Internal, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Building sites shown"), "far_view",
          gettext_noop("The building sites are shown (the building site button or the space key): the switcher of the "
                       "views stands at the top, the views work from there (0 no view, nothing of the far view)"))
GM_SWITCH(far_view_mode, Main, false, true, 0, 3, 0x07, 0, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Far view"), "map_look",
          gettext_noop("View of the map (0 building sites, 1 economy, 2 military; 3 as 1)"))
GM_SWITCH(far_view_spot_radius, Main, false, true, 1, 8, 0, 2, 2, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Far view workshops radius"), "far_view_mode",
          gettext_noop("Workshops view: radius of the spot under a building in nodes (1 to 8)"))
GM_SWITCH(far_view_opacity, Main, false, true, 1, 10, 0, 7, 7, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Far view opacity"), "far_view_mode",
          gettext_noop("Workshops view: opacity of the spots in tens of per cent (1 to 10)"))
GM_SWITCH(far_view_military_plan, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Military as a plan"), "far_view_mode",
          gettext_noop("Military view on the slate blue plan: the own military buildings highlighted, glowing by "
                       "their troops, the reach of the catapults and the troops over the buildings (0 the aura only)"))
GM_VALUE_PAGE(far_view_military_plan, 120, Listed, gettext_noop("Far view military plan"))
GM_SLIDER(far_view_military_glow_percent, far_view_military_plan, gettext_noop("Glow at full troops"))
GM_SLIDER(far_view_military_band_percent, far_view_military_plan, gettext_noop("Band of the catapults"))
GM_SLIDER(far_view_military_troops_percent, far_view_military_plan, gettext_noop("Size of the symbols"))
GM_SLIDER(far_view_military_band_rim, far_view_military_plan, gettext_noop("Catapults as a rim (0 band, 1 rim)"))
GM_SWITCH(far_view_military_glow_percent, Main, false, true, 0, 200, 0, 100, 100, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Glow of the troops"), "far_view_military_plan",
          gettext_noop("Military view as a plan: strength of the white light under a military building at its full "
                       "troops in percent (fewer and lower soldiers glow less)"))
GM_SWITCH(far_view_military_band_percent, Main, false, true, 0, 60, 0, 18, 18, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Reach of the catapults"), "far_view_military_plan",
          gettext_noop("Military view as a plan: opacity of the band of the reach of a catapult inside of its edge in "
                       "percent (0 the edge only)"))
GM_SWITCH(far_view_military_band_rim, Main, false, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Reach of the catapults as a rim"), "far_view_military_plan",
          gettext_noop("Military view as a plan: the reach of a catapult as a strong edge with a glow inwards instead "
                       "of an even band (0 band, 1 rim)"))
GM_SWITCH(far_view_military_pulse_percent, Main, false, true, 0, 200, 0, 15, 15, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Pulse of the catapults (percent)"), "far_view_military_table",
          gettext_noop("Military view as a plan: brightness in percent of a pulse of light running out from a "
                       "catapult and flaring at the rim of its reach, the rim between two pulses a faint line (0 the "
                       "rim without a pulse)"))
GM_SWITCH(far_view_military_troops_percent, Main, false, true, 0, 300, 0, 100, 100, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Symbols of the troops"), "far_view_military_plan",
          gettext_noop("Military view as a plan: size of the symbols of the soldiers over a military building in "
                       "percent of their size in the window of the building (0 none)"))
GM_SWITCH(far_view_military_table, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Military as a map table"), "far_view_military_plan",
          gettext_noop("Military view as a plan like a map table: a circle pulsing under the military buildings by "
                       "the power of their troops (0 off)"))
GM_VALUE_PAGE(far_view_military_table, 130, WithDependents, gettext_noop("Far view map table"))
GM_SLIDER(far_view_military_rune_percent, far_view_military_table, gettext_noop("Circle"))
GM_SLIDER(far_view_military_rune_slow_ms, far_view_military_table, gettext_noop("Loop of a single private"))
GM_SLIDER(far_view_military_rune_fast_ms, far_view_military_table, gettext_noop("Loop at full troops"))
GM_SLIDER(far_view_military_grid_percent, far_view_military_table, gettext_noop("Grid"))
GM_SLIDER(far_view_military_grid_nodes, far_view_military_table, gettext_noop("Nodes across a cell"))
GM_SLIDER(far_view_military_grid_width_percent, far_view_military_table, gettext_noop("Width of the lines"))
GM_SLIDER(far_view_military_borders, far_view_military_table, gettext_noop("Own border strong, others dashed"))
GM_SLIDER(far_view_military_enemy_percent, far_view_military_table, gettext_noop("Highlight of enemies seen"))
GM_SLIDER(far_view_military_enemy_mark, far_view_military_table, gettext_noop("Mark of enemies (0 off, 1 on)"))
GM_SLIDER(far_view_military_rune_nation, far_view_military_table, gettext_noop("Ornament of the nations (0 off, 1 on)"))
GM_SLIDER(far_view_military_rune_rise_px, far_view_military_table, gettext_noop("Rise of the strong (px)"))
GM_SLIDER(far_view_military_rune_motes, far_view_military_table, gettext_noop("Motes of the strong"))
GM_SLIDER(far_view_military_enemy_soldier_percent, far_view_military_table,
          gettext_noop("Light of enemy soldiers seen"))
GM_SWITCH(far_view_military_rune_percent, Main, false, true, 0, 200, 0, 51, 51, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Circle of the troops"), "far_view_military_table",
          gettext_noop("Military view as a map table: brightness of the pulsing circle under a military building in "
                       "percent (0 the plain light of the plan)"))
GM_SWITCH(far_view_military_rune_slow_ms, Main, false, true, 500, 20000, 0, 5902, 5902, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Loop of the weakest"), "far_view_military_table",
          gettext_noop("Military view as a map table: milliseconds of a loop of the circle under a building with a "
                       "single private"))
GM_SWITCH(far_view_military_rune_fast_ms, Main, false, true, 500, 20000, 0, 4716, 4716, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Loop of the strongest"), "far_view_military_table",
          gettext_noop("Military view as a map table: milliseconds of a loop of the circle under a building at its "
                       "full troops (the stronger the faster)"))
GM_SWITCH(far_view_military_grid_percent, Main, false, true, 0, 100, 0, 9, 9, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Grid of the map table"), "far_view_military_table",
          gettext_noop("Military view as a map table: opacity of the lines of the grid of hexagons, a cell round a "
                       "node as the triangles of the terrain meet at it, in percent (0 none)"))
GM_SWITCH(far_view_military_grid_nodes, Main, false, true, 1, 6, 0, 2, 2, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Cell of the grid"), "far_view_military_table",
          gettext_noop("Military view as a map table: nodes across a cell of the grid"))
GM_SWITCH(far_view_military_grid_width_percent, Main, false, true, 20, 300, 0, 70, 70, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Width of the lines of the grid"),
          "far_view_military_table",
          gettext_noop("Military view as a map table: width of a line of the grid in percent of a pixel of the "
                       "interface, the same at every zoom (cells smaller than at zoom 1 fade by their size)"))
GM_SWITCH(far_view_military_borders, Main, false, true, 0, 1, 0, 0, 0, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Borders of the map table"), "far_view_military_table",
          gettext_noop("Military view as a map table: the own border strong, those of others dashed where they are "
                       "seen (0 off, 1 on)"))
GM_SWITCH(far_view_military_enemy_percent, Main, false, true, 0, 100, 0, 90, 90, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Highlight of enemies"), "far_view_military_table",
          gettext_noop("Military view as a map table: the military buildings and catapults of enemies where they are "
                       "seen now keep their colours, nothing of their troops, in percent of the highlight of the own "
                       "(0 none)"))
GM_SWITCH(far_view_military_enemy_mark, Main, false, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Mark of enemies"), "far_view_military_table",
          gettext_noop("Military view as a map table: the military buildings and catapults of enemies where they are "
                       "seen now bear a plain mark on the ground in the colour of their owner besides their "
                       "highlight, its opacity that of the highlight (0 off, 1 on)"))
GM_SWITCH(far_view_military_enemy_soldier_percent, Main, false, true, 0, 100, 0, 80, 80, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Light of enemy soldiers"),
          "far_view_military_table",
          gettext_noop("Military view as a map table: the soldiers of enemies where they are seen now keep their "
                       "colours and glow in the colour of their owner, walking and fighting, in percent of the light "
                       "of the own (0 none)"))
GM_SWITCH(far_view_military_zones_percent, Main, false, true, 0, 100, 0, 25, 25, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Zones of the own land (percent)"),
          "far_view_military_table",
          gettext_noop("Military view as a map table: opacity in percent of the hatching of the own land by the "
                       "distance of the military buildings holding it to the enemy, as their flags show it: crossed "
                       "at the border, single in the middle, none inland (0 none)"))
GM_SWITCH(far_view_military_enemy_land_percent, Main, false, true, 0, 100, 0, 30, 30, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Land of enemies seen (percent)"),
          "far_view_military_table",
          gettext_noop("Military view as a map table: opacity in percent of the dots in the colour of their owner on "
                       "the land of enemies where it is seen now or remembered under the fog of war (0 none)"))
GM_SWITCH(far_view_military_zones_line_percent, Main, false, true, 25, 400, 0, 34, 34, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Lines of the zones (percent of a pixel)"),
          "far_view_military_table",
          gettext_noop("Military view as a map table: width of a line of the hatching of the own land in percent of a "
                       "pixel of the interface, the same at every zoom"))
GM_SWITCH(far_view_military_zones_spacing_px, Main, false, true, 6, 80, 0, 10, 10, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Spacing of the zones (pixels of the map)"),
          "far_view_military_table",
          gettext_noop("Military view as a map table: pixels of the map at zoom 1 from a line of the hatching of the "
                       "own land to the next; the pattern lies on the map and grows with the zoom"))
GM_SWITCH(far_view_military_enemy_land_dot_percent, Main, false, true, 50, 600, 0, 91, 91, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Dots of the land of enemies (percent of a pixel)"),
          "far_view_military_table",
          gettext_noop("Military view as a map table: width of a dot on the land of enemies in percent of a pixel of "
                       "the interface, the same at every zoom"))
GM_SWITCH(far_view_military_enemy_land_spacing_px, Main, false, true, 6, 80, 0, 10, 10, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Spacing of the dots (pixels of the map)"),
          "far_view_military_table",
          gettext_noop("Military view as a map table: pixels of the map at zoom 1 from a dot on the land of enemies "
                       "to the next in its row; the rows lie as far apart, every other half a step aside"))
GM_SWITCH(far_view_military_rune_nation, Main, false, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Ornament of the nations"), "far_view_military_table",
          gettext_noop("Military view as a map table: the circle under a military building bears an ornament of the "
                       "nation of the building instead of the ticks, far away only plain rings (0 ticks, 1 ornament)"))
GM_SWITCH(far_view_military_rune_rise_px, Main, false, true, 0, 30, 0, 10, 10, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Rise of the strong circles"), "far_view_military_table",
          gettext_noop("Military view as a map table: pixels of the world the ornament of the circle under a strong "
                       "military building rises into the air (0 none)"))
GM_SWITCH(far_view_military_rune_motes, Main, false, true, 0, 16, 0, 8, 8, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Motes of the strong circles"), "far_view_military_table",
          gettext_noop("Military view as a map table: motes of light rising from the ornament of the circle under a "
                       "strong military building (0 none)"))
GM_SWITCH(far_view_blueprint_opacity_percent, Main, false, true, 10, 100, 0, 30, 30, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Blueprint opacity"), "far_view_mode",
          gettext_noop("Plan look: opacity of the toned objects over the ground in percent"))
GM_SWITCH(far_view_blueprint_outline_percent, Main, false, true, 0, 100, 0, 47, 47, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Blueprint outline"), "far_view_mode",
          gettext_noop("Plan look: strength of the thin outline round the objects in percent"))
GM_SWITCH(far_view_blueprint_outline_px, Main, false, true, 1, 4, 0, 1, 1, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Blueprint outline width"), "far_view_mode",
          gettext_noop("Plan look: width of the outline in pixels of the screen"))
GM_SWITCH(far_view_blueprint_glow_percent, Main, false, true, 0, 100, 0, 30, 30, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Blueprint gold"), "far_view_mode",
          gettext_noop("Plan look: strength of the golden shimmer round the highlighted buildings and of the gold "
                       "roads in percent"))
GM_SWITCH(far_view_blueprint_highlight_outline, Main, false, true, 0, 1, 0, 0, 0, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Blueprint outline of the highlighted"), "far_view_mode",
          gettext_noop("Plan look: the highlighted buildings have a golden outline and the outline of the toned "
                       "objects (0 off, 1 on)"))
GM_SWITCH(far_view_goods_plan, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Goods and roads as a plan"), "far_view_mode",
          gettext_noop("Goods and roads view on the slate blue plan: the chain of a chosen good in the own land, the "
                       "roads between its buildings in gold with threads (0 the light of the roads only)"))
GM_VALUE_PAGE(far_view_goods_plan, 150, Listed, gettext_noop("Far view goods and roads"))
GM_SLIDER(far_view_goods, far_view_goods_plan, gettext_noop("Good (key W)"))
GM_SLIDER(far_view_goods_category, far_view_goods_plan, gettext_noop("Category (window of the goods)"))
GM_SLIDER(far_view_goods_up, far_view_goods_plan, gettext_noop("Suppliers of the chain (links)"))
GM_SLIDER(far_view_goods_down, far_view_goods_plan, gettext_noop("Consumers of the chain (links)"))
GM_SLIDER(far_view_goods_threads_percent, far_view_goods_plan, gettext_noop("Threads (percent)"))
GM_SLIDER(far_view_goods_tint_percent, far_view_goods_plan, gettext_noop("Tint of the roles (percent)"))
GM_SLIDER(far_view_goods_quiet_light_percent, far_view_goods_plan, gettext_noop("Light of the quiet roads (percent)"))
GM_SLIDER(far_view_goods_quiet_width_percent, far_view_goods_plan, gettext_noop("Width of the quiet roads (percent)"))
GM_SLIDER(far_view_goods_busy_width_percent, far_view_goods_plan, gettext_noop("Width of the busy roads (percent)"))
GM_SWITCH(far_view_goods, Main, false, true, 0, 16, 0, 16, 16, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Chosen good"), "far_view_goods_plan",
          gettext_noop("Goods and roads view: the good whose chain is shown, in the order of the chooser under the "
                       "name of the view (key W, Shift+W back; 16 none: the whole road network)"))
GM_SWITCH(far_view_goods_category, Main, false, true, 0, 6, 0, 0, 0, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Chosen category"), "far_view_goods_plan",
          gettext_noop("Goods and roads view: the category whose goods are all shown at once, chosen in the window of "
                       "the goods (0 none, 1 building materials, 2 food, 3 metal, 4 tools, 5 weapons, 6 other)"))
GM_SWITCH(far_view_goods_up, Main, false, true, 0, 2, 0, 0, 0, Switch, Accepted, "2026-12-19",
          gettext_noop("Top level"), "", gettext_noop("Links before"), "far_view_goods_plan",
          gettext_noop("Goods and roads view: how many links of suppliers before the producers are shown, set in the "
                       "window of the goods (0 none)"))
GM_SWITCH(far_view_goods_down, Main, false, true, 0, 2, 0, 0, 0, Switch, Accepted, "2026-12-19",
          gettext_noop("Top level"), "", gettext_noop("Links after"), "far_view_goods_plan",
          gettext_noop("Goods and roads view: how many links of consumers after the producers are shown, set in the "
                       "window of the goods (0 none, 2 also those that need what the consumers make)"))
GM_SWITCH(far_view_goods_threads_percent, Main, false, true, 0, 100, 0, 13, 13, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Threads"), "far_view_goods_plan",
          gettext_noop("Goods and roads view: opacity of the threads between the flags of the chain in percent"))
GM_SWITCH(far_view_goods_tint_percent, Main, false, true, 0, 200, 0, 22, 22, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Tint of the roles"), "far_view_goods_plan",
          gettext_noop("Goods and roads view: strength of the light on the ground that tells suppliers, producers, "
                       "consumers and stores apart in percent"))
GM_SWITCH(far_view_goods_quiet_light_percent, Main, false, true, 10, 100, 0, 46, 46, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Light of the quiet roads"), "far_view_goods_plan",
          gettext_noop("Goods and roads view with the whole network: gold and light of the quietest roads in percent "
                       "of those of the busiest (100 all roads alike)"))
GM_SWITCH(far_view_goods_quiet_width_percent, Main, false, true, 20, 100, 0, 52, 52, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Width of the quiet roads"), "far_view_goods_plan",
          gettext_noop("Goods and roads view with the whole network: width of the light of the quietest roads in "
                       "percent of the width of the light of the roads"))
GM_SWITCH(far_view_goods_busy_width_percent, Main, false, true, 50, 200, 0, 92, 92, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Width of the busy roads"), "far_view_goods_plan",
          gettext_noop("Goods and roads view with the whole network: width of the light of the busiest roads in "
                       "percent of the width of the light of the roads"))
GM_SWITCH(far_view_economy_plan, Main, false, true, 0, 1, 0x03, 1, 1, Stages, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Workshops as a plan"), "far_view_mode",
          gettext_noop("Workshops view on the slate blue plan: the own workshops highlighted, a window at the right "
                       "lists their types with number and productivity (0 the spots on the map only)"))
GM_VALUE_PAGE(far_view_economy_plan, 160, WithDependents, gettext_noop("Far view workshops"))
GM_SLIDER(far_view_spot_radius, far_view_economy_plan, gettext_noop("Radius of the spots (nodes)"))
GM_SLIDER(far_view_opacity, far_view_economy_plan, gettext_noop("Opacity of the spots (tenths)"))
GM_SLIDER(far_view_workshop_pulse_percent, far_view_economy_plan, gettext_noop("Pulse (percent)"))
GM_SLIDER(far_view_workshop_pulse_period_s, far_view_economy_plan, gettext_noop("Period of the pulse (s)"))
GM_SLIDER(far_view_workshop_area_percent, far_view_economy_plan, gettext_noop("Work areas (percent)"))
GM_SLIDER(far_view_workshop_look, far_view_economy_plan, gettext_noop("Look of the productivity (0 to 3)"))
GM_SLIDER(far_view_workshop_plinth_ornament, far_view_economy_plan,
          gettext_noop("Ornament of the plate (0 gears, 1 ears)"))
GM_SLIDER(far_view_workshop_plinth_px, far_view_economy_plan, gettext_noop("Width of the plate (px)"))
GM_SLIDER(far_view_workshop_cause_below_percent, far_view_economy_plan, gettext_noop("Causes below (percent)"))
GM_SLIDER(far_view_workshop_cause_px, far_view_economy_plan, gettext_noop("Size of the causes (px)"))
GM_SLIDER(far_view_workshop_chain_percent, far_view_economy_plan, gettext_noop("Chain (percent)"))
GM_SLIDER(far_view_workshop_chain_pulse_percent, far_view_economy_plan, gettext_noop("Pulse of the chain (percent)"))
GM_SLIDER(far_view_workshop_chain_period_s, far_view_economy_plan, gettext_noop("Period of the chain (s)"))
GM_SLIDER(far_view_workshop_chain_supply_links, far_view_economy_plan, gettext_noop("Suppliers of the chain (links)"))
GM_SLIDER(far_view_workshop_chain_consumer_links, far_view_economy_plan, gettext_noop("Consumers of the chain (links)"))
GM_SWITCH(far_view_workshop_pulse_percent, Main, false, true, 0, 100, 0, 31, 31, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Pulse of the workshops"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: a highlighted workshop at full productivity pulses brighter by up "
                       "to this share in percent, one working less by less (0 no pulse)"))
GM_SWITCH(far_view_workshop_pulse_period_s, Main, false, true, 1, 20, 0, 4, 4, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Period of the pulse"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: seconds of a pulse of a workshop at full productivity, one at half "
                       "productivity pulses half as fast"))
GM_SWITCH(far_view_workshop_look, Main, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Look of the productivity"), "far_view_mode",
          gettext_noop("Workshops view: 0 spots from red to green, 1 spots in the colours of copper from oxidised red "
                       "to verdigris, 2 a glow of copper brighter the better a building works and red below a third, "
                       "3 a plate engraved in bronze under the building with a gauge of the productivity round it"))
GM_SWITCH(far_view_workshop_plinth_ornament, Main, false, true, 0, 1, 0, 1, 1, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Ornament of the plate"), "far_view_mode",
          gettext_noop("Workshops view with the plate: 0 a ring of gears engraved on the plate, 1 a ring of ears of "
                       "corn"))
GM_SWITCH(far_view_workshop_plinth_px, Main, false, true, 48, 160, 0, 64, 64, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Width of the plate"), "far_view_mode",
          gettext_noop("Workshops view with the plate: half the width of the plate under a workshop in pixels of the "
                       "map (a node is 56 across)"))
GM_SWITCH(far_view_workshop_area_percent, Main, false, true, 0, 100, 0, 7, 7, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Work areas"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: opacity of the work areas of the chosen types in percent, with the "
                       "resources in them lit that the workers use (0 neither)"))
GM_SWITCH(far_view_workshop_cause_below_percent, Main, false, true, 0, 100, 0, 50, 50, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Causes of a low productivity"),
          "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: below this productivity in percent a workshop shows over it why it "
                       "works little, as far as the game knows: a good missing, no worker, no land or no resources "
                       "round it (0 never)"))
GM_SWITCH(far_view_workshop_cause_px, Main, false, true, 12, 48, 0, 19, 19, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Size of the symbols of the causes"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: width of a symbol of a cause of a low productivity in pixels of the "
                       "interface"))
GM_SWITCH(far_view_workshop_reach_rest_ms, Main, false, true, 0, 2000, 0, 500, 500, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Rest before the reach (ms)"), "far_view_economy_plan",
          gettext_noop("Milliseconds the mouse rests on an own building while the map stands still before the line of "
                       "its reach shows, round a workshop in the economy view as a plan with a pulse of light running "
                       "out to it as from the catapults"))
GM_SWITCH(far_view_workshop_reach_percent, Main, false, true, 0, 200, 0, 100, 100, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Pulse of the reach (percent)"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: brightness in percent of the pulse of light running out to the rim "
                       "of the reach of an own workshop the mouse rests on (0 none)"))
GM_SWITCH(far_view_workshop_chain_percent, Main, false, true, 0, 100, 0, 94, 94, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Chain of the chosen type"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: the roads to the nearest suppliers and consumers of all own "
                       "workshops of the types chosen in the window lit as a chain, its buildings in their colours and "
                       "all others toned down, with the brightness in percent of the lights gliding along (0 no "
                       "chain)"))
GM_SWITCH(far_view_workshop_chain_pulse_percent, Main, false, true, 0, 100, 0, 98, 98, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Pulse of the chain"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: brightness in percent of the lights gliding along the roads of "
                       "the chain the way the goods go (0 none)"))
GM_SWITCH(far_view_workshop_chain_period_s, Main, false, true, 1, 10, 0, 3, 3, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Period of the pulse"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: seconds from one light gliding along a road of the chain to the "
                       "next"))
GM_SWITCH(far_view_workshop_chain_supply_links, Main, false, true, 0, 2, 0, 1, 1, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Suppliers of the chain"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: links the chain reaches back from the workshops of the chosen type, "
                       "the first their suppliers, the second those supplying them (0 none)"))
GM_SWITCH(far_view_workshop_chain_consumer_links, Main, false, true, 0, 2, 0, 1, 1, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Consumers of the chain"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: links the chain reaches on from the workshops of the chosen type, "
                       "the first those taking their goods, the second those taking what these make (0 none)"))
GM_SWITCH(far_view_workshop_chain_speed_px, Main, false, true, 5, 200, 0, 20, 20, Switch, Accepted, "2026-12-13",
          gettext_noop("Top level"), "", gettext_noop("Speed of the chain (px/s)"), "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: speed in pixels of the interface per second at which the lights "
                       "glide along the roads of the chain"))
GM_SWITCH(far_view_workshop_chain_outline_percent, Main, false, true, 0, 100, 0, 4, 4, Switch, Accepted,
          "2026-12-13", gettext_noop("Top level"), "", gettext_noop("Outline of the chain (percent)"),
          "far_view_economy_plan",
          gettext_noop("Workshops view as a plan: opacity in percent of a fine copper outline round the buildings of "
                       "the chain (0 none)"))
