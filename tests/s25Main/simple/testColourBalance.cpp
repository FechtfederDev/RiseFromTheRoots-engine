// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "GlslInterface.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/colourbalance/ColourBalance.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/water/SwampShare.h"
#include <boost/test/unit_test.hpp>
#include <array>

namespace cb = graphicsMod::colourBalance;
namespace reg = graphicsMod::reg;

namespace {
constexpr std::array<reg::Key, cb::NUM_LANDSCAPES> MIDTONE_KEYS = {reg::Key::colour_balance_midtones_lstar,
                                                                   reg::Key::colour_balance_midtones_lstar_wasteland,
                                                                   reg::Key::colour_balance_midtones_lstar_winter};

struct NeutralFixture
{
    GraphicsModSettings settings;
    NeutralFixture()
    {
        graphicsMod::landscapeChoice::leaveGame();
        for(unsigned l = 0; l < cb::NUM_LANDSCAPES; l++)
        {
            for(unsigned c = 0; c < cb::NUM_CLASSES; c++)
            {
                for(unsigned p = 0; p < cb::NUM_PARAMS; p++)
                {
                    const auto key =
                      cb::getKey(static_cast<cb::Landscape>(l), static_cast<cb::Class>(c), static_cast<cb::Param>(p));
                    settings.set(key, 0);
                    reg::set(key, 0);
                }
            }
        }
        for(const auto key : MIDTONE_KEYS)
        {
            settings.set(key, 0);
            reg::set(key, 0);
        }
    }
    ~NeutralFixture()
    {
        graphicsMod::landscapeChoice::leaveGame();
        reg::resetToDefaults();
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(ColourBalanceSuite, NeutralFixture)

// The greenland and the wasteland are balanced by default, the winter world keeps its colours and needs no pass. None
// of the values is an item of the menu, which would set it back at the start.
BOOST_AUTO_TEST_CASE(GreenlandAndWastelandAreBalancedByDefault)
{
    reg::resetToDefaults();
    for(unsigned l = 0; l < cb::NUM_LANDSCAPES; l++)
    {
        for(unsigned c = 0; c < cb::NUM_CLASSES; c++)
        {
            for(unsigned p = 0; p < cb::NUM_PARAMS; p++)
            {
                const reg::Key key =
                  cb::getKey(static_cast<cb::Landscape>(l), static_cast<cb::Class>(c), static_cast<cb::Param>(p));
                BOOST_TEST_INFO(reg::entry(key).key);
                BOOST_TEST(!graphicsMod::menu::findItem(key));
                if(static_cast<cb::Landscape>(l) == cb::Landscape::Winter)
                    BOOST_TEST(reg::entry(key).defaultValue == 0);
            }
        }
        graphicsMod::landscapeChoice::enterGame(l);
        BOOST_TEST(cb::isWanted() == (static_cast<cb::Landscape>(l) != cb::Landscape::Winter));
    }
    BOOST_TEST(reg::entry(reg::Key::colour_balance_building_shadow_percent).defaultValue == 9);
    BOOST_TEST(reg::entry(reg::Key::colour_balance_foliage_saturation_percent).defaultValue == 1);
    BOOST_TEST(reg::entry(reg::Key::colour_balance_ground_contrast_percent_wasteland).defaultValue == 9);
    // Only the greenland is brightened: it was measured darker than the original, the wasteland stays as it is
    BOOST_TEST(reg::entry(MIDTONE_KEYS[0]).defaultValue == 10);
    BOOST_TEST(reg::entry(MIDTONE_KEYS[1]).defaultValue == 0);
    BOOST_TEST(reg::entry(MIDTONE_KEYS[2]).defaultValue == 0);
    for(const auto key : MIDTONE_KEYS)
        BOOST_TEST(!graphicsMod::menu::findItem(key));
}

// The lift of the mid tones alone wants the pass, in its own landscape only
BOOST_AUTO_TEST_CASE(MidtonesWantThePassInTheirLandscape)
{
    reg::set(MIDTONE_KEYS[0], 12);
    BOOST_TEST(cb::isWanted());
    graphicsMod::landscapeChoice::enterGame(1);
    BOOST_TEST(!cb::isWanted());
    reg::set(MIDTONE_KEYS[1], 3);
    BOOST_TEST(cb::isWanted());
}

BOOST_AUTO_TEST_CASE(NeutralIsSkipped)
{
    BOOST_TEST(!cb::isWanted());
    cb::setValue(settings, cb::Class::Foliage, cb::Param::Hue, 5);
    BOOST_TEST(cb::isWanted());
}

BOOST_AUTO_TEST_CASE(ValuesAreInTheirUnitsAndClamped)
{
    cb::setValue(settings, cb::Class::Building, cb::Param::Shadow, 200);
    BOOST_TEST(cb::getValue(cb::Class::Building, cb::Param::Shadow) == 80);
    cb::setValue(settings, cb::Class::Building, cb::Param::Shadow, -5);
    BOOST_TEST(cb::getValue(cb::Class::Building, cb::Param::Shadow) == 0);
    cb::setValue(settings, cb::Class::Ground, cb::Param::Saturation, -90);
    BOOST_TEST(cb::getValue(cb::Class::Ground, cb::Param::Saturation) == -50);
    cb::setValue(settings, cb::Class::Ground, cb::Param::Hue, 45);
    BOOST_TEST(cb::getValue(cb::Class::Ground, cb::Param::Hue) == 30);
    cb::setValue(settings, cb::Class::Ground, cb::Param::Contrast, -31);
    BOOST_TEST(cb::getValue(cb::Class::Ground, cb::Param::Contrast) == -30);
    BOOST_TEST(cb::getValueText(cb::Param::Saturation, -36) == "-36 %");
    BOOST_TEST(cb::getValueText(cb::Param::Shadow, 52) == "+52 %");
    // No degree sign: the fonts of the game do not have it
    BOOST_TEST(cb::getValueText(cb::Param::Hue, -15) == "-15 deg");
}

BOOST_AUTO_TEST_CASE(SuggestionSetsTheMeasuredValuesOfItsClassOnly)
{
    cb::setValue(settings, cb::Class::Ground, cb::Param::Contrast, 10);
    cb::setSuggestion(settings, cb::Class::Building);
    cb::setSuggestion(settings, cb::Class::Foliage);
    BOOST_TEST(cb::getValue(cb::Class::Building, cb::Param::Shadow) == 52);
    BOOST_TEST(cb::getValue(cb::Class::Building, cb::Param::Saturation) == -36);
    BOOST_TEST(cb::getValue(cb::Class::Building, cb::Param::Hue) == 0);
    BOOST_TEST(cb::getValue(cb::Class::Foliage, cb::Param::Hue) == -15);
    BOOST_TEST(cb::getValue(cb::Class::Ground, cb::Param::Contrast) == 10);
    cb::setSuggestion(settings, cb::Class::Ground);
    BOOST_TEST(cb::getValue(cb::Class::Ground, cb::Param::Contrast) == 0);
}

BOOST_AUTO_TEST_CASE(EveryLandscapeHasItsOwnValues)
{
    namespace landscapeChoice = graphicsMod::landscapeChoice;
    // The hue of the foliage set in the greenland
    cb::setValue(settings, cb::Class::Foliage, cb::Param::Hue, -15);
    BOOST_TEST(settings.get(reg::Key::colour_balance_foliage_hue_degrees) == -15);
    BOOST_TEST(cb::isWanted());

    // In the wasteland the foliage stays unturned: the pass is not even wanted
    landscapeChoice::enterGame(1);
    BOOST_TEST((cb::getLandscape() == cb::Landscape::Wasteland));
    BOOST_TEST(cb::getValue(cb::Class::Foliage, cb::Param::Hue) == 0);
    BOOST_TEST(!cb::isWanted());
    cb::setValue(settings, cb::Class::Ground, cb::Param::Contrast, 5);
    BOOST_TEST(settings.get(reg::Key::colour_balance_ground_contrast_percent_wasteland) == 5);
    BOOST_TEST(settings.get(reg::Key::colour_balance_ground_contrast_percent) == 0);
    BOOST_TEST(cb::isWanted());
    // The measured start of the foliage is neutral there, that of the buildings the same as in the greenland
    cb::setSuggestion(settings, cb::Class::Foliage);
    BOOST_TEST(cb::getValue(cb::Class::Foliage, cb::Param::Hue) == 0);
    cb::setSuggestion(settings, cb::Class::Building);
    BOOST_TEST(cb::getValue(cb::Class::Building, cb::Param::Shadow) == 52);

    landscapeChoice::enterGame(2);
    BOOST_TEST((cb::getLandscape() == cb::Landscape::Winter));
    BOOST_TEST(!cb::isWanted());
    BOOST_TEST(reg::entry(cb::getKey(cb::Class::Foliage, cb::Param::Hue)).key
               == std::string("colour_balance_foliage_hue_degrees_winter"));

    // The greenland value still acts in the greenland, and in landscapes of add-ons without values of their own
    for(const unsigned landscape : {0u, 3u})
    {
        landscapeChoice::enterGame(landscape);
        BOOST_TEST((cb::getLandscape() == cb::Landscape::Greenland));
        BOOST_TEST(cb::getValue(cb::Class::Foliage, cb::Param::Hue) == -15);
        BOOST_TEST(cb::getValue(cb::Class::Building, cb::Param::Shadow) == 0);
    }
    landscapeChoice::leaveGame();
    BOOST_TEST((cb::getLandscape() == cb::Landscape::Greenland));
    BOOST_TEST(cb::getLandscapeName(cb::Landscape::Wasteland) == "Wasteland");
}

BOOST_AUTO_TEST_CASE(ShaderReadsWhatTheCodeSets)
{
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("colourbalance/ColourBalance.frag.glsl").text());
    const glslTest::Interface vs = glslTest::parse(graphicsMod::glsl::Source("light/ObjectShadow.vert.glsl").text());
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    const std::map<std::string, glslTest::Variable> expected = {
      {"image", {"sampler2D", 0}}, {"mask", {"sampler2D", 0}},  {"invSize", {"vec2", 0}},  {"shadow", {"vec3", 0}},
      {"contrast", {"vec3", 0}},   {"saturation", {"vec3", 0}}, {"hueCos", {"vec3", 0}},   {"hueSin", {"vec3", 0}},
      {"median", {"vec3", 0}},     {"darkEnd", {"vec3", 0}},    {"midtones", {"float", 0}}};
    BOOST_TEST((fs.uniforms == expected));
}

BOOST_AUTO_TEST_CASE(ShaderKnowsTheLayersOfTheMask)
{
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("colourbalance/ColourBalance.frag.glsl").text());
    BOOST_TEST(fs.constants.at("BUILDING") == static_cast<int>(captureMask::Layer::Building));
    BOOST_TEST(fs.constants.at("TREE") == static_cast<int>(captureMask::Layer::Tree));
    BOOST_TEST(fs.constants.at("TERRAIN") == static_cast<int>(captureMask::Layer::Terrain));
    BOOST_TEST(fs.constants.at("WATER") == static_cast<int>(captureMask::Layer::Water));
    BOOST_TEST(fs.constants.at("SHARE_NONE") == static_cast<int>(graphicsMod::swampShare::MASK_NONE));
}

BOOST_AUTO_TEST_SUITE_END()
