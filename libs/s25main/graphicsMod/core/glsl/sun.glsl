// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GRAPHICS_MOD_SUN_GLSL
#define GRAPHICS_MOD_SUN_GLSL
// Sun of the graphics mod (core/glsl/sun.glsl): light from the front left for shading by a normal (x right, y towards
// the front as on the screen, z up), (-SUN_X, SUN_Y) of graphicsMod::frame (FrameContext.h, the direction of the cast
// shadows) and a height of 0.70; not normalized. A test (GlslSuite/SunOfTheFrame) keeps it equal to frame::SUN_X and
// SUN_Y and GROUND_Y_SCALE equal to frame::GROUND_Y_SCALE.
const vec3 SUN_LIGHT = vec3(-0.55, 0.45, 0.70);
// Offset of the shadow on the screen (x right, y down) per pixel of height above the ground: (SUN_X, -SUN_Y)
const vec2 SUN_SHADOW = -SUN_LIGHT.xy;
// The sun as seen on the screen (x right, y down) per pixel of height: the way back from a cast shadow to the point
// casting it, (-SUN_X, -(1 - SUN_Y)). The lit side of a dome on the ground lies this way on the screen.
const vec2 SUN_ON_SCREEN = vec2(SUN_LIGHT.x, SUN_LIGHT.y - 1.0);
// Ground plane: screen y of the map times this (graphicsMod::frame::GROUND_Y_SCALE)
const float GROUND_Y_SCALE = 1.7320508;
#endif
