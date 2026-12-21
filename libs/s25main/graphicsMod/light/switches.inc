// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Rows of the register of the graphics mod (graphicsMod/Register.h) for this family, one per switch, the texts
// in English (the translations are in graphicsMod/languages):
// GM_SWITCH(key, tab, onOff, saved, min, max, menuStages, default, onValue, art, status, date, group, subgroup,
//           menuItem, dependsOn, text)

GM_SWITCH(cast_shadow, Light, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "",
          gettext_noop("Cast shadows (0 original)"))
GM_VALUE_PAGE(cast_shadow, 50, Listed, gettext_noop("Shadows of rocks, buildings and decoration"))
GM_SLIDER(cast_shadow_darkness_percent, cast_shadow, gettext_noop("Darkness of the cast shadows (percent)"))
GM_SLIDER(cast_shadow_rock_length, cast_shadow, gettext_noop("Length of the shadow of rocks (percent)"))
GM_SLIDER(cast_shadow_building_length, cast_shadow, gettext_noop("Length of the shadow of buildings (percent)"))
GM_SLIDER(cast_shadow_deco_length, cast_shadow, gettext_noop("Length of the shadow of low decoration (percent)"))
GM_SLIDER(cast_shadow_building_strength, cast_shadow, gettext_noop("Darkness of the shadow of buildings (percent)"))
GM_SLIDER(cast_shadow_building_soft, cast_shadow, gettext_noop("Blur of the shadow of buildings (world pixels)"))
GM_SLIDER(cast_shadow_building_foot_soft_percent, cast_shadow,
          gettext_noop("Softness of the shadow of buildings at their foot (percent)"))
GM_SLIDER(cast_shadow_object_soft, cast_shadow,
          gettext_noop("Blur of the shadow of trees, rocks and others (world pixels)"))
GM_SLIDER(cast_shadow_object_foot_soft_percent, cast_shadow,
          gettext_noop("Softness of the shadow of trees, rocks and others at their foot (percent)"))
GM_SWITCH(object_shadow, Light, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "",
          gettext_noop("Objects shade each other (0 off, G-buffer)"))
GM_SWITCH(cloud_shadow, Light, false, true, 0, 2, 0x07, 1, 1, Stages, Accepted, "2026-11-08",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Cloud shadows"), "",
          gettext_noop("Shadows of clouds drifting over the world (0 off, 1 subtle, 2 stronger)"))
GM_SWITCH(cloud_shadow_still, Light, false, false, 0, 1, 0, 0, 0, Internal, Accepted, "2026-11-08",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Cloud shadows: fine values"),
          "cloud_shadow", gettext_noop("Cloud shadows: clouds stand still (measurements)"))
GM_SWITCH(cast_shadow_strength, Light, false, true, 0, 4, 0x1c, 3, 3, Stages, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: darkness (0 preset)"))
GM_SWITCH(cast_shadow_darkness_percent, Light, false, true, 25, 200, 0, 100, 100, Switch, Accepted, "2026-12-16",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: darkness in percent of that of the stage"))
GM_SWITCH(cast_shadow_length, Light, false, false, 0, 4, 0, 2, 2, Fixed, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadow length"), "cast_shadow",
          gettext_noop("Cast shadows: length (0 preset, 3 original)"))
GM_SWITCH(cast_shadow_rock_length, Light, false, true, 100, 400, 0, 200, 200, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: length of the shadow of rocks, in percent of that of other objects"))
GM_SWITCH(cast_shadow_building_length, Light, false, true, 25, 400, 0, 150, 150, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: length of the shadow of buildings, in percent of that of other objects"))
GM_SWITCH(cast_shadow_building_strength, Light, false, true, 25, 200, 0, 110, 110, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: darkness of the shadow of buildings, in percent of that of other objects"))
GM_SWITCH(cast_shadow_building_soft, Light, false, true, 0, 32, 0, 16, 16, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: blur of the shadow of buildings in world pixels (0 as other objects)"))
GM_SWITCH(cast_shadow_building_foot_soft_percent, Light, false, true, 0, 100, 0, 0, 0, Switch, Accepted, "2026-12-16",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: softness of the shadow of buildings at their foot, in percent of that at the far "
                       "end (0 sharp)"))
GM_SWITCH(cast_shadow_object_soft, Light, false, true, 0, 32, 0, 0, 0, Switch, Accepted, "2026-12-16",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: blur of the shadow of trees, rocks, decoration, flags and figures in world "
                       "pixels (0 as the stage of the softness)"))
GM_SWITCH(cast_shadow_object_foot_soft_percent, Light, false, true, 0, 100, 0, 0, 0, Switch, Accepted, "2026-12-16",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: softness of the shadow of the other objects at their foot, in percent of that at "
                       "the far end (0 sharp)"))
GM_SWITCH(cast_shadow_receive, Light, false, true, 0, 64, 0, 0, 0, Switch, Prototype, "2026-11-15",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: objects in the shadow of others, soft upper edge in world pixels (0 off)"))
GM_SWITCH(cast_shadow_receive_batch, Light, false, true, 0, 1, 0, 0, 0, Switch, Prototype, "2026-11-25",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow_receive",
          gettext_noop("Cast shadows: objects in the shadow of others drawn sorted by texture, in front by depth"))
GM_SWITCH(far_zoom_cast_shadow, Light, false, true, 0, 100, 0, 100, 100, Switch, Prototype, "2026-11-25",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "far_zoom_shadows",
          gettext_noop("Cast shadows far out with the far zoom shadows 2 or 3, darkness in percent (0 none)"))
GM_SWITCH(cast_shadow_deco_length, Light, false, true, 100, 400, 0, 100, 100, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Shadows"), "cast_shadow",
          gettext_noop("Cast shadows: length of the shadow of low decoration, in percent of that of other objects"))
GM_SWITCH(cast_shadow_soft, Light, false, true, 0, 4, 0x1f, 0, 0, Diagnosis, Diagnosis, "2026-10-24",
          gettext_noop("Developer/diagnosis"), gettext_noop("Light"), gettext_noop("Shadow softness"), "cast_shadow",
          gettext_noop("Cast shadows: softness (0 preset)"))
GM_SWITCH(sun_azimuth, Light, false, true, 0, 359, 0, 220, 220, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Sun"), "",
          gettext_noop("Sun: where the light comes from in degrees (90 right, 180 front, 270 left, 215 original)"))
GM_SWITCH(sun_elevation, Light, false, true, 15, 80, 0, 47, 47, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("Sun"), "",
          gettext_noop("Sun: height above the horizon in degrees (lower: longer shadows, 52 original)"))
GM_SWITCH(wall_light, Light, false, true, 0, 7, 0, 5, 5, Switch, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Wall light"), "",
          gettext_noop("Wall light (0 off, 4 flatter, 5 level 2.5)"))
GM_VALUE_PAGE(wall_light, 30, Listed, gettext_noop("Sun, wall light and grass"))
GM_SLIDER(sun_azimuth, wall_light, gettext_noop("Direction of the sun (degrees)"))
GM_SLIDER(sun_elevation, wall_light, gettext_noop("Height of the sun (degrees)"))
GM_SLIDER(wall_light_percent, wall_light, gettext_noop("Wall light strength"))
GM_SLIDER(wall_light_slope_foot, wall_light, gettext_noop("Foot on a shaded slope"))
GM_SLIDER(look_grass_match, wall_light, gettext_noop("Grass colour of the colour world"))
GM_SLIDER(colour_balance_midtones_lstar, wall_light, gettext_noop("Brighter greenland: ground and foliage (L*)"))
GM_SLIDER(terrain_hd_mip_bias_percent, wall_light, gettext_noop("HD ground: sharpness"))
GM_SWITCH(wall_light_slope, Light, false, false, 0, 3, 0, 2, 2, Internal, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Wall light: fine values"), "wall_light",
          gettext_noop("Wall light: buildings on a shaded slope (0 off)"))
GM_SWITCH(wall_light_slope_objects, Light, false, false, 0, 1, 0, 1, 1, Internal, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Wall light: fine values"), "wall_light",
          gettext_noop("Wall light: stones and decoration on a shaded slope (0 off)"))
GM_SWITCH(wall_light_sun_height, Light, false, false, 0, 3, 0, 1, 1, Internal, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Wall light: fine values"), "wall_light",
          gettext_noop("Wall light: objects in the mountain shadow by height (0 off, 1 soft, 2/3 steps)"))
GM_SWITCH(wall_light_slope_foot, Light, false, true, 0, 64, 0, 24, 24, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Foot on a shaded slope"), "wall_light",
          gettext_noop("Wall light: foot on a shaded slope in its shade up to this height (world pixels, 0 off)"))
GM_SWITCH(wall_light_percent, Light, false, true, 0, 100, 0, 35, 35, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Wall light strength"), "wall_light",
          gettext_noop("Wall light: strength in percent (100 as the level of wall_light, 0 none; the graphics set "
                       "sets its own default)"))
GM_SWITCH(look_mood, Light, false, true, 0, 4, 0x1f, 1, 1, Stages, Accepted, "2026-10-24",
          gettext_noop("Top level"), "", gettext_noop("Colour world"), "",
          gettext_noop("Colour world (0 Europ., 1 autumnal, 2 orig., 3 autumn 1, 4 orig., green land closer to S2)"))
GM_SWITCH(look_grass_match, Light, false, true, 0, 100, 0, 66, 66, Switch, Accepted, "2026-12-11",
          gettext_noop("Top level"), "", gettext_noop("Grass colour of the colour world"), "look_mood",
          gettext_noop("Colour world 4: grass of the green land to S2 (0 as orig., 100 colours of S2, in percent)"))
GM_SWITCH(smoke_render, Smoke, false, true, 0, 3, 0, 3, 3, Switch, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Fire & smoke"), gettext_noop("Fire and smoke"), "",
          gettext_noop("Rendered smoke"))
GM_SWITCH(fire_render, Smoke, false, true, 0, 4, 0, 2, 2, Switch, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Fire & smoke"), gettext_noop("Fire and smoke"), "",
          gettext_noop("Rendered fire"))
GM_SWITCH(gbuffer, Diagnosis, false, false, 0, 1, 0, 1, 1, Fixed, Accepted, "2026-10-24",
          gettext_noop("Light & shadow"), gettext_noop("Shadows"), gettext_noop("G-buffer"), "",
          gettext_noop("G-buffer in the mask pass"))
GM_SWITCH(colour_balance_building_shadow_percent, Light, false, true, 0, 80, 0, 9, 9, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings: lift the shadows"), "",
          gettext_noop("Colour balance: lift the dark tones of the class in percent "
                       "(only below its median, the lights stay)"))
GM_SWITCH(colour_balance_building_contrast_percent, Light, false, true, -30, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Colour balance buildings: contrast"), "",
          gettext_noop("Colour balance: contrast of the class around its median in percent"))
GM_SWITCH(colour_balance_building_saturation_percent, Light, false, true, -50, 30, 0, -2, -2, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings: saturation"), "",
          gettext_noop("Colour balance: colour strength of the class in percent"))
GM_SWITCH(colour_balance_building_hue_degrees, Light, false, true, -30, 30, 0, -3, -3, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Colour balance buildings: hue"), "",
          gettext_noop("Colour balance: hue of the class turned in degrees"))
GM_SWITCH(colour_balance_foliage_shadow_percent, Light, false, true, 0, 80, 0, 34, 34, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance foliage: lift the shadows"), "",
          gettext_noop("Colour balance: lift the dark tones of the class in percent "
                       "(only below its median, the lights stay)"))
GM_SWITCH(colour_balance_foliage_contrast_percent, Light, false, true, -30, 30, 0, 2, 2, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Colour balance foliage: contrast"), "",
          gettext_noop("Colour balance: contrast of the class around its median in percent"))
GM_SWITCH(colour_balance_foliage_saturation_percent, Light, false, true, -50, 30, 0, -5, -5, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Colour balance foliage: saturation"), "",
          gettext_noop("Colour balance: colour strength of the class in percent"))
GM_SWITCH(colour_balance_foliage_hue_degrees, Light, false, true, -30, 30, 0, -4, -4, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Colour balance foliage: hue"), "",
          gettext_noop("Colour balance: hue of the class turned in degrees"))
GM_SWITCH(colour_balance_ground_shadow_percent, Light, false, true, 0, 80, 0, 10, 10, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance ground: lift the shadows"), "",
          gettext_noop("Colour balance: lift the dark tones of the class in percent "
                       "(only below its median, the lights stay)"))
GM_SWITCH(colour_balance_ground_contrast_percent, Light, false, true, -30, 30, 0, 2, 2, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Colour balance ground: contrast"), "",
          gettext_noop("Colour balance: contrast of the class around its median in percent"))
GM_SWITCH(colour_balance_ground_saturation_percent, Light, false, true, -50, 30, 0, -2, -2, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Colour balance ground: saturation"), "",
          gettext_noop("Colour balance: colour strength of the class in percent"))
GM_SWITCH(colour_balance_ground_hue_degrees, Light, false, true, -30, 30, 0, -2, -2, Switch, Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"), gettext_noop("Colour balance ground: hue"), "",
          gettext_noop("Colour balance: hue of the class turned in degrees"))
GM_SWITCH(colour_balance_building_shadow_percent_wasteland, Light, false, true, 0, 80, 0, 8, 8, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings in the wasteland: lift the shadows"), "",
          gettext_noop("Colour balance: lift the dark tones of the class in percent "
                       "(only below its median, the lights stay)"))
GM_SWITCH(colour_balance_building_contrast_percent_wasteland, Light, false, true, -30, 30, 0, -3, -3, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings in the wasteland: contrast"), "",
          gettext_noop("Colour balance: contrast of the class around its median in percent"))
GM_SWITCH(colour_balance_building_saturation_percent_wasteland, Light, false, true, -50, 30, 0, -9, -9, Switch,
          Accepted, "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings in the wasteland: saturation"), "",
          gettext_noop("Colour balance: colour strength of the class in percent"))
GM_SWITCH(colour_balance_building_hue_degrees_wasteland, Light, false, true, -30, 30, 0, -3, -3, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings in the wasteland: hue"), "",
          gettext_noop("Colour balance: hue of the class turned in degrees"))
GM_SWITCH(colour_balance_foliage_shadow_percent_wasteland, Light, false, true, 0, 80, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance foliage in the wasteland: lift the shadows"), "",
          gettext_noop("Colour balance: lift the dark tones of the class in percent "
                       "(only below its median, the lights stay)"))
GM_SWITCH(colour_balance_foliage_contrast_percent_wasteland, Light, false, true, -30, 30, 0, 15, 15, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance foliage in the wasteland: contrast"), "",
          gettext_noop("Colour balance: contrast of the class around its median in percent"))
GM_SWITCH(colour_balance_foliage_saturation_percent_wasteland, Light, false, true, -50, 30, 0, -7, -7, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance foliage in the wasteland: saturation"), "",
          gettext_noop("Colour balance: colour strength of the class in percent"))
GM_SWITCH(colour_balance_foliage_hue_degrees_wasteland, Light, false, true, -30, 30, 0, -1, -1, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance foliage in the wasteland: hue"), "",
          gettext_noop("Colour balance: hue of the class turned in degrees"))
GM_SWITCH(colour_balance_ground_shadow_percent_wasteland, Light, false, true, 0, 80, 0, 2, 2, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance ground in the wasteland: lift the shadows"), "",
          gettext_noop("Colour balance: lift the dark tones of the class in percent "
                       "(only below its median, the lights stay)"))
GM_SWITCH(colour_balance_ground_contrast_percent_wasteland, Light, false, true, -30, 30, 0, 9, 9, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance ground in the wasteland: contrast"), "",
          gettext_noop("Colour balance: contrast of the class around its median in percent"))
GM_SWITCH(colour_balance_ground_saturation_percent_wasteland, Light, false, true, -50, 30, 0, 6, 6, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance ground in the wasteland: saturation"), "",
          gettext_noop("Colour balance: colour strength of the class in percent"))
GM_SWITCH(colour_balance_ground_hue_degrees_wasteland, Light, false, true, -30, 30, 0, -3, -3, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance ground in the wasteland: hue"), "",
          gettext_noop("Colour balance: hue of the class turned in degrees"))
GM_SWITCH(colour_balance_building_shadow_percent_winter, Light, false, true, 0, 80, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings in the winter: lift the shadows"), "",
          gettext_noop("Colour balance: lift the dark tones of the class in percent "
                       "(only below its median, the lights stay)"))
GM_SWITCH(colour_balance_building_contrast_percent_winter, Light, false, true, -30, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings in the winter: contrast"), "",
          gettext_noop("Colour balance: contrast of the class around its median in percent"))
GM_SWITCH(colour_balance_building_saturation_percent_winter, Light, false, true, -50, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings in the winter: saturation"), "",
          gettext_noop("Colour balance: colour strength of the class in percent"))
GM_SWITCH(colour_balance_building_hue_degrees_winter, Light, false, true, -30, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance buildings in the winter: hue"), "",
          gettext_noop("Colour balance: hue of the class turned in degrees"))
GM_SWITCH(colour_balance_foliage_shadow_percent_winter, Light, false, true, 0, 80, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance foliage in the winter: lift the shadows"), "",
          gettext_noop("Colour balance: lift the dark tones of the class in percent "
                       "(only below its median, the lights stay)"))
GM_SWITCH(colour_balance_foliage_contrast_percent_winter, Light, false, true, -30, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance foliage in the winter: contrast"), "",
          gettext_noop("Colour balance: contrast of the class around its median in percent"))
GM_SWITCH(colour_balance_foliage_saturation_percent_winter, Light, false, true, -50, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance foliage in the winter: saturation"), "",
          gettext_noop("Colour balance: colour strength of the class in percent"))
GM_SWITCH(colour_balance_foliage_hue_degrees_winter, Light, false, true, -30, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance foliage in the winter: hue"), "",
          gettext_noop("Colour balance: hue of the class turned in degrees"))
GM_SWITCH(colour_balance_ground_shadow_percent_winter, Light, false, true, 0, 80, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance ground in the winter: lift the shadows"), "",
          gettext_noop("Colour balance: lift the dark tones of the class in percent "
                       "(only below its median, the lights stay)"))
GM_SWITCH(colour_balance_ground_contrast_percent_winter, Light, false, true, -30, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance ground in the winter: contrast"), "",
          gettext_noop("Colour balance: contrast of the class around its median in percent"))
GM_SWITCH(colour_balance_ground_saturation_percent_winter, Light, false, true, -50, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance ground in the winter: saturation"), "",
          gettext_noop("Colour balance: colour strength of the class in percent"))
GM_SWITCH(colour_balance_ground_hue_degrees_winter, Light, false, true, -30, 30, 0, 0, 0, Switch, Accepted,
          "2026-12-11",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance ground in the winter: hue"), "",
          gettext_noop("Colour balance: hue of the class turned in degrees"))
GM_SWITCH(colour_balance_midtones_lstar, Light, false, true, 0, 25, 0, 12, 12, Switch, Accepted, "2026-12-16",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance: brighten the mid tones"), "",
          gettext_noop("Colour balance: L* points added to the ground and the foliage at L* 50, "
                       "less towards black and white"))
GM_SWITCH(colour_balance_midtones_lstar_wasteland, Light, false, true, 0, 25, 0, 0, 0, Switch, Accepted, "2026-12-16",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance in the wasteland: brighten the mid tones"), "",
          gettext_noop("Colour balance: L* points added to the ground and the foliage at L* 50, "
                       "less towards black and white"))
GM_SWITCH(colour_balance_midtones_lstar_winter, Light, false, true, 0, 25, 0, 0, 0, Switch, Accepted, "2026-12-16",
          gettext_noop("Light & shadow"), gettext_noop("Light"),
          gettext_noop("Colour balance in the winter: brighten the mid tones"), "",
          gettext_noop("Colour balance: L* points added to the ground and the foliage at L* 50, "
                       "less towards black and white"))
