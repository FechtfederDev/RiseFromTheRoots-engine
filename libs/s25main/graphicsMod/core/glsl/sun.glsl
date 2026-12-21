// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GRAPHICS_MOD_SUN_GLSL
#define GRAPHICS_MOD_SUN_GLSL
// Shear of the cast shadows, the sun of graphicsMod::frame::getSun (FrameContext.h): a point h pixels above the ground
// casts its shadow to (x * h, -y * h) on the screen. Written here is the measured sun (frame::SUN_X, SUN_Y), the
// program sets that of the settings sun_azimuth and sun_elevation (frame::detail::followSun, glsl::setDefine).
#define GRAPHICS_MOD_SUN_X 0.55
#define GRAPHICS_MOD_SUN_Y 0.45
// Sun of the graphics mod (core/glsl/sun.glsl): light for shading by a normal (x right, y towards the front as on the
// screen, z up), (-x, y) of the shear and a height of 0.70, from the front left for the measured sun; not normalized.
// A test (GlslSuite/SunOfTheFrame) keeps it equal to frame::getSun and GROUND_Y_SCALE equal to frame::GROUND_Y_SCALE.
const vec3 SUN_LIGHT = vec3(-GRAPHICS_MOD_SUN_X, GRAPHICS_MOD_SUN_Y, 0.70);
// Offset of the shadow on the screen (x right, y down) per pixel of height above the ground: (x, -y) of the shear
const vec2 SUN_SHADOW = -SUN_LIGHT.xy;
// The sun as seen on the screen (x right, y down) per pixel of height: the way back from a cast shadow to the point
// casting it, (-x, -(1 - y)) of the shear. The lit side of a dome on the ground lies this way on the screen.
const vec2 SUN_ON_SCREEN = vec2(SUN_LIGHT.x, SUN_LIGHT.y - 1.0);
// Ground plane: screen y of the map times this (graphicsMod::frame::GROUND_Y_SCALE)
const float GROUND_Y_SCALE = 1.7320508;
#endif
