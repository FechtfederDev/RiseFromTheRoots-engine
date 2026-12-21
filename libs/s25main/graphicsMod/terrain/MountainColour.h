// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// Colour of the rock of the mountains (graphics mod), per landscape of the game: hue turned in degrees, saturation,
/// brightness and contrast changed in percent, in CIE Lab like the colour balance (graphicsMod::colourBalance). It
/// changes the colour drawn for the rock terrains (texture and shading; terrainKinds::isRockTerrain) while the mountain
/// look is on, so the rock can be brought closer to the colours of the original. With all values of a landscape 0 the
/// shader leaves the colour as it is. Display only: what the game shows does not change.
namespace graphicsMod::mountainColour {

/// Values of a landscape: hue in degrees, saturation, brightness and contrast in percent (0 each: unchanged)
struct Change
{
    int hueDeg = 0;
    int saturationPercent = 0;
    int brightnessPercent = 0;
    int contrastPercent = 0;

    bool isNeutral() const
    {
        return hueDeg == 0 && saturationPercent == 0 && brightnessPercent == 0 && contrastPercent == 0;
    }
};

/// Values of a landscape of the game (0 greenland, 1 wasteland, 2 winter world; the landscapes of add-ons as the
/// greenland)
Change getChange(unsigned landscape);
/// L* around which the contrast of a landscape spreads: the mean L* of its rock as drawn, so the contrast keeps the
/// mean brightness of the mountains and the brightness stays a change of its own
float getContrastPivot(unsigned landscape);
/// Values that apply: those of the landscape of the game (the greenland outside of a game), none while the mountain
/// look is off
Change getChange();

/// Values of the shader: the hue turn as its cosine and sine, the factors on the chroma and on L*, the factor on the
/// distance of L* from the pivot of the contrast and that pivot (the contrast acts before the factor on L*)
struct Uniforms
{
    float hueCos;
    float hueSin;
    float chroma;
    float lightness;
    float contrast;
    float contrastPivot;
};
Uniforms getUniforms(const Change& change, float contrastPivot);

/// GLSL 1.20: the uniform and the function of the colour (mountainColour(color)), placed before main of the terrain
/// surface
const char* getGlsl();
/// Colour of the current landscape on for the terrain drawn next if it is rock, else unchanged
void apply(unsigned program, bool rock);

} // namespace graphicsMod::mountainColour
