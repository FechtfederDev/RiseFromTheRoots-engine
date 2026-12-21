// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainSurface.h"
#include "graphicsMod/terrain/MountainColour.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>

namespace mc = graphicsMod::mountainColour;
namespace reg = graphicsMod::reg;
using reg::Key;

namespace {
/// The rows per landscape (greenland, wasteland, winter world): hue, saturation, brightness, contrast
constexpr std::array<std::array<Key, 4>, 3> KEYS = {{
  {{Key::mountain_colour_hue_deg, Key::mountain_colour_saturation_percent, Key::mountain_colour_brightness_percent,
    Key::mountain_colour_contrast_percent}},
  {{Key::mountain_colour_wasteland_hue_deg, Key::mountain_colour_wasteland_saturation_percent,
    Key::mountain_colour_wasteland_brightness_percent, Key::mountain_colour_wasteland_contrast_percent}},
  {{Key::mountain_colour_winter_hue_deg, Key::mountain_colour_winter_saturation_percent,
    Key::mountain_colour_winter_brightness_percent, Key::mountain_colour_winter_contrast_percent}},
}};
constexpr unsigned NUM_VALUES = KEYS.size() * KEYS[0].size();
/// The defaults per landscape, the values the player chose in the game: hue, saturation, brightness, contrast
constexpr std::array<mc::Change, 3> DEFAULTS = {{{-3, 6, 5, -9}, {13, -10, 17, -1}, {0, 0, 17, 0}}};
/// Bounds of L* in CIE Lab
constexpr float MIN_LIGHTNESS = 0.f;
constexpr float MAX_LIGHTNESS = 100.f;

void checkChange(const mc::Change& change, const mc::Change& expected)
{
    BOOST_TEST(change.hueDeg == expected.hueDeg);
    BOOST_TEST(change.saturationPercent == expected.saturationPercent);
    BOOST_TEST(change.brightnessPercent == expected.brightnessPercent);
    BOOST_TEST(change.contrastPercent == expected.contrastPercent);
}

struct DefaultsFixture
{
    DefaultsFixture()
    {
        graphicsMod::landscapeChoice::leaveGame();
        reg::resetToDefaults();
    }
    ~DefaultsFixture()
    {
        graphicsMod::landscapeChoice::leaveGame();
        reg::resetToDefaults();
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(MountainColourSuite, DefaultsFixture)

/// By default each landscape has the accepted values of the player, the game those of its landscape; all values 0
/// give the shader exactly the values it skips
BOOST_AUTO_TEST_CASE(ValuesOfThePlayerByDefault)
{
    for(unsigned landscape = 0; landscape < KEYS.size(); landscape++)
    {
        BOOST_TEST_CONTEXT("landscape " << landscape)
        {
            checkChange(mc::getChange(landscape), DEFAULTS[landscape]);
            graphicsMod::landscapeChoice::enterGame(landscape);
            checkChange(mc::getChange(), DEFAULTS[landscape]);
        }
        for(const Key key : KEYS[landscape])
            BOOST_TEST((reg::entry(key).status == reg::Status::Accepted));
    }
    const mc::Uniforms u = mc::getUniforms(mc::Change{}, mc::getContrastPivot(0));
    BOOST_TEST(u.hueCos == 1.f);
    BOOST_TEST(u.hueSin == 0.f);
    BOOST_TEST(u.chroma == 1.f);
    BOOST_TEST(u.lightness == 1.f);
    BOOST_TEST(u.contrast == 1.f);
}

/// Each landscape has its own values; the game takes those of its landscape, the add-ons those of the greenland
BOOST_AUTO_TEST_CASE(ValuesOfTheLandscapeOfTheGame)
{
    for(unsigned landscape = 0; landscape < KEYS.size(); landscape++)
    {
        const int base = 10 * static_cast<int>(landscape + 1);
        reg::set(KEYS[landscape][0], base);
        reg::set(KEYS[landscape][1], -base);
        reg::set(KEYS[landscape][2], base / 2);
        reg::set(KEYS[landscape][3], -base / 2);
    }
    for(unsigned landscape = 0; landscape < KEYS.size(); landscape++)
    {
        const int base = 10 * static_cast<int>(landscape + 1);
        graphicsMod::landscapeChoice::enterGame(landscape);
        const mc::Change change = mc::getChange();
        BOOST_TEST(change.hueDeg == base);
        BOOST_TEST(change.saturationPercent == -base);
        BOOST_TEST(change.brightnessPercent == base / 2);
        BOOST_TEST(change.contrastPercent == -base / 2);
    }
    BOOST_TEST(mc::getChange(KEYS.size()).hueDeg == 10);
    graphicsMod::landscapeChoice::leaveGame();
    BOOST_TEST(mc::getChange().hueDeg == 10);
}

/// The colour belongs to the mountain look: with it off the rock keeps its colour
BOOST_AUTO_TEST_CASE(OffWithTheMountainLook)
{
    reg::set(Key::mountain_colour_saturation_percent, -40);
    BOOST_TEST(!mc::getChange().isNeutral());
    reg::set(Key::mountain_look, 0);
    BOOST_TEST(mc::getChange().isNeutral());
}

/// Degrees turn the hue, percent scale the chroma and L*
BOOST_AUTO_TEST_CASE(UniformsInUnits)
{
    const mc::Uniforms quarter = mc::getUniforms({90, -100, 20, 50}, 40.f);
    BOOST_TEST(quarter.hueCos == 0.f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(quarter.hueSin == 1.f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(quarter.chroma == 0.f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(quarter.lightness == 1.2f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(quarter.contrast == 1.5f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(quarter.contrastPivot == 40.f);
    const mc::Uniforms back = mc::getUniforms({-30, 50, -30, -50}, 40.f);
    BOOST_TEST(back.hueSin == -0.5f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(back.chroma == 1.5f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(back.lightness == 0.7f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(back.contrast == 0.5f, boost::test_tools::tolerance(1e-6f));
}

/// The contrast spreads around a pivot of its own per landscape inside the range of L*, the add-ons take that of the
/// greenland
BOOST_AUTO_TEST_CASE(ContrastPivotPerLandscape)
{
    for(unsigned landscape = 0; landscape < KEYS.size(); landscape++)
    {
        BOOST_TEST(mc::getContrastPivot(landscape) > MIN_LIGHTNESS);
        BOOST_TEST(mc::getContrastPivot(landscape) < MAX_LIGHTNESS);
    }
    BOOST_TEST(mc::getContrastPivot(KEYS.size()) == mc::getContrastPivot(0));
    // Only the contrast changes the colour: the change is not neutral then
    reg::set(Key::mountain_colour_winter_contrast_percent, 20);
    graphicsMod::landscapeChoice::enterGame(2);
    BOOST_TEST(!mc::getChange().isNeutral());
    BOOST_TEST(mc::getChange().contrastPercent == 20);
}

/// The terrain surface takes the uniform of the colour and the functions of CIE Lab
BOOST_AUTO_TEST_CASE(ShaderOfTheTerrainSurface)
{
    const glslTest::Interface colour = glslTest::parse(mc::getGlsl());
    BOOST_TEST((colour.uniforms.at("uMountainColour") == glslTest::Variable{"vec4"}));
    BOOST_TEST((colour.uniforms.at("uMountainContrast") == glslTest::Variable{"vec2"}));
    BOOST_TEST(colour.functions.count("mountainColour") == 1u);
    BOOST_TEST(colour.functions.count("toLab") == 1u);
    BOOST_TEST(colour.functions.count("fromLab") == 1u);
    const glslTest::Interface fragment = glslTest::parse(graphicsMod::terrainSurface::getFragmentShader());
    BOOST_TEST((fragment.uniforms.at("uMountainColour") == glslTest::Variable{"vec4"}));
    BOOST_TEST((fragment.uniforms.at("uMountainContrast") == glslTest::Variable{"vec2"}));
    BOOST_TEST(fragment.uses("mountainColour"));
}

/// The values stand on a page of values of the developer menu, under the switch of the mountain look, not as items
BOOST_AUTO_TEST_CASE(PageOfValues)
{
    const auto& pages = graphicsMod::menu::getValuePages();
    const auto page = std::find_if(pages.begin(), pages.end(), [](const graphicsMod::menu::ValuePage& p) {
        return p.toggle == Key::mountain_look && !p.values.empty() && p.values[0] == Key::mountain_colour_hue_deg;
    });
    BOOST_TEST_REQUIRE((page != pages.end()));
    BOOST_TEST(page->values.size() == NUM_VALUES);
    for(unsigned landscape = 0; landscape < KEYS.size(); landscape++)
    {
        const mc::Change& expected = DEFAULTS[landscape];
        const std::array<int, 4> defaults = {expected.hueDeg, expected.saturationPercent, expected.brightnessPercent,
                                             expected.contrastPercent};
        for(unsigned i = 0; i < KEYS[landscape].size(); i++)
        {
            const Key key = KEYS[landscape][i];
            BOOST_TEST_INFO(reg::entry(key).key);
            BOOST_TEST(std::count(page->values.begin(), page->values.end(), key) == 1);
            BOOST_TEST(!graphicsMod::menu::findItem(key));
            BOOST_TEST(reg::entry(key).defaultValue == defaults[i]);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
