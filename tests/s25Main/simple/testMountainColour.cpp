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
/// The rows per landscape (greenland, wasteland, winter world): hue, saturation, brightness
constexpr std::array<std::array<Key, 3>, 3> KEYS = {{
  {{Key::mountain_colour_hue_deg, Key::mountain_colour_saturation_percent, Key::mountain_colour_brightness_percent}},
  {{Key::mountain_colour_wasteland_hue_deg, Key::mountain_colour_wasteland_saturation_percent,
    Key::mountain_colour_wasteland_brightness_percent}},
  {{Key::mountain_colour_winter_hue_deg, Key::mountain_colour_winter_saturation_percent,
    Key::mountain_colour_winter_brightness_percent}},
}};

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

/// By default the colour is unchanged in every landscape, and the shader gets exactly the values it skips
BOOST_AUTO_TEST_CASE(UnchangedByDefault)
{
    for(unsigned landscape = 0; landscape < KEYS.size(); landscape++)
    {
        BOOST_TEST(mc::getChange(landscape).isNeutral());
        graphicsMod::landscapeChoice::enterGame(landscape);
        BOOST_TEST(mc::getChange().isNeutral());
    }
    const mc::Uniforms u = mc::getUniforms(mc::Change{});
    BOOST_TEST(u.hueCos == 1.f);
    BOOST_TEST(u.hueSin == 0.f);
    BOOST_TEST(u.chroma == 1.f);
    BOOST_TEST(u.lightness == 1.f);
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
    }
    for(unsigned landscape = 0; landscape < KEYS.size(); landscape++)
    {
        const int base = 10 * static_cast<int>(landscape + 1);
        graphicsMod::landscapeChoice::enterGame(landscape);
        const mc::Change change = mc::getChange();
        BOOST_TEST(change.hueDeg == base);
        BOOST_TEST(change.saturationPercent == -base);
        BOOST_TEST(change.brightnessPercent == base / 2);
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
    const mc::Uniforms quarter = mc::getUniforms({90, -100, 20});
    BOOST_TEST(quarter.hueCos == 0.f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(quarter.hueSin == 1.f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(quarter.chroma == 0.f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(quarter.lightness == 1.2f, boost::test_tools::tolerance(1e-6f));
    const mc::Uniforms back = mc::getUniforms({-30, 50, -30});
    BOOST_TEST(back.hueSin == -0.5f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(back.chroma == 1.5f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(back.lightness == 0.7f, boost::test_tools::tolerance(1e-6f));
}

/// The terrain surface takes the uniform of the colour and the functions of CIE Lab
BOOST_AUTO_TEST_CASE(ShaderOfTheTerrainSurface)
{
    const glslTest::Interface colour = glslTest::parse(mc::getGlsl());
    BOOST_TEST((colour.uniforms.at("uMountainColour") == glslTest::Variable{"vec4"}));
    BOOST_TEST(colour.functions.count("mountainColour") == 1u);
    BOOST_TEST(colour.functions.count("toLab") == 1u);
    BOOST_TEST(colour.functions.count("fromLab") == 1u);
    const glslTest::Interface fragment = glslTest::parse(graphicsMod::terrainSurface::getFragmentShader());
    BOOST_TEST((fragment.uniforms.at("uMountainColour") == glslTest::Variable{"vec4"}));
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
    BOOST_TEST(page->values.size() == 9u);
    for(const auto& keys : KEYS)
    {
        for(const Key key : keys)
        {
            BOOST_TEST_INFO(reg::entry(key).key);
            BOOST_TEST(std::count(page->values.begin(), page->values.end(), key) == 1);
            BOOST_TEST(!graphicsMod::menu::findItem(key));
            BOOST_TEST(reg::entry(key).defaultValue == 0);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
