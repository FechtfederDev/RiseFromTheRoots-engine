// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/Register.h"
#include <memory>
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
/// Each landscape of the map has its own twelve values (greenland, wasteland, winter world): the colours of the
/// foliage and the ground differ between them. The keys without a suffix are those of the greenland (and of the
/// landscapes of add-ons, which have no values of their own), the others end in _wasteland or _winter.
///
/// The defaults fit the colours of the recommended graphics set into each other. Display only: nothing in game state,
/// savegames, replays or network. With all values of the landscape 0 the pass is skipped and the picture is exactly as
/// before; without the world look nothing happens.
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
/// Landscapes with values of their own, in the order of the landscapes of the game
enum class Landscape
{
    Greenland,
    Wasteland,
    Winter
};
constexpr unsigned NUM_CLASSES = 3;
constexpr unsigned NUM_PARAMS = 4;
constexpr unsigned NUM_LANDSCAPES = 3;

/// Landscape whose values apply: that of the game, the greenland outside of a game and for the landscapes of add-ons
Landscape getLandscape();
/// Name of a landscape in the language of the game
std::string getLandscapeName(Landscape landscape);
/// Row of the register of a class and a parameter in a landscape
reg::Key getKey(Landscape landscape, Class cls, Param param);
/// Row of the register of a class and a parameter in the landscape whose values apply
reg::Key getKey(Class cls, Param param);
/// Value of a parameter in the running game (percent or degrees), in the landscape whose values apply
int getValue(Class cls, Param param);
/// Sets a parameter of the landscape whose values apply, clamped to its range, in the settings and in the running game
void setValue(GraphicsModSettings& settings, Class cls, Param param, int value);
/// Sets the four values of a class to the values measured for it in the landscape whose values apply (the start for
/// fine tuning): the buildings in every landscape, the hue of the foliage only in the greenland, the ground neutral
void setSuggestion(GraphicsModSettings& settings, Class cls);
/// Sets all values of a class to 0
void reset(GraphicsModSettings& settings, Class cls);

/// Name of a class and a parameter for the menu, and a value with its unit ("%" or a word for degrees: the fonts of
/// the game have no degree sign)
std::string getClassName(Class cls);
std::string getParamName(Param param);
std::string getValueText(Param param, int value);

/// True if the next frame wants the pass: a value is not 0 and the pass is available
bool isWanted();

/// The pass with its GL objects (program, copy of the image), created on first use. The world look owns it and
/// releases it with its GL context.
class Pass
{
public:
    Pass();
    ~Pass();
    Pass(const Pass&) = delete;
    Pass& operator=(const Pass&) = delete;

    /// worldLook::DrawScope::finish: changes the colours of the world just drawn into the bound framebuffer (viewport
    /// at 0, 0, size width x height) by the mask of the look (maskTexture). Does nothing if no value is set or
    /// unavailable.
    void apply(unsigned maskTexture, unsigned width, unsigned height);
    /// Deletes the GL objects (only forgets them if their context is gone). The next apply creates them again, a
    /// program that failed is tried again.
    void release() noexcept;

    /// GL objects of the pass (defined in the source)
    struct Gl;

private:
    std::unique_ptr<Gl> gl_;
};

} // namespace graphicsMod::colourBalance
