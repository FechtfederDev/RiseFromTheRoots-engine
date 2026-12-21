// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/Register.h"
#include <string>

struct GraphicsModSettings;

/// Colour balance of the world (graphics mod): after the world look, the colours of three classes of what is drawn
/// (buildings, foliage, ground) can be adjusted by four values each, in real units: lift the shadows in percent (only
/// the pixels below the median tone of the class get lighter, the lights stay), contrast in percent around that median,
/// saturation in percent and hue in degrees. The class of a pixel comes from the layer of the mask of the look; pixels
/// of cast shadows (mask blue channel) belong to none, and the class borders are softened over a pixel.
///
/// The colour is changed in CIE Lab with the same formulas as the offline measurement, so a measurement of a
/// recording and the game agree. The median tone and the dark end of a class are fixed values per class.
///
/// Display only: nothing in game state, savegames, replays or network. With all values 0 (the default) the pass is
/// skipped and the picture is exactly as before; without the world look nothing happens.
namespace graphicsMod::colourBalance {

enum class Class
{
    Building,
    Foliage,
    Ground
};
enum class Param
{
    Shadow,
    Contrast,
    Saturation,
    Hue
};
constexpr unsigned NUM_CLASSES = 3;
constexpr unsigned NUM_PARAMS = 4;

/// Row of the register of a class and a parameter
reg::Key getKey(Class cls, Param param);
/// Value of a parameter in the running game (percent or degrees)
int getValue(Class cls, Param param);
/// Sets a parameter, clamped to its range, in the settings and in the running game
void setValue(GraphicsModSettings& settings, Class cls, Param param, int value);
/// Sets the four values of a class to the values measured for it (the start for fine tuning), all of them neutral for
/// the ground
void setSuggestion(GraphicsModSettings& settings, Class cls);
/// Sets all values of a class to 0
void reset(GraphicsModSettings& settings, Class cls);

/// Name of a class and a parameter for the menu, and a value with its unit
std::string getClassName(Class cls);
std::string getParamName(Param param);
std::string getValueText(Param param, int value);

/// True if the next frame wants the pass: a value is not 0 and the pass is available
bool isWanted();

/// worldLook::DrawScope::finish: changes the colours of the world just drawn into the bound framebuffer (viewport at 0,
/// 0, size width x height) by the mask of the look (maskTexture). Does nothing if no value is set or unavailable.
void apply(unsigned maskTexture, unsigned width, unsigned height);

} // namespace graphicsMod::colourBalance
