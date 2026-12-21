// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "GlslInterface.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/colourbalance/ColourBalance.h"
#include "graphicsMod/core/Glsl.h"
#include <boost/test/unit_test.hpp>

namespace cb = graphicsMod::colourBalance;
namespace reg = graphicsMod::reg;

namespace {
struct NeutralFixture
{
    GraphicsModSettings settings;
    NeutralFixture() { resetAll(); }
    ~NeutralFixture() { resetAll(); }
    void resetAll()
    {
        for(unsigned c = 0; c < cb::NUM_CLASSES; c++)
            cb::reset(settings, static_cast<cb::Class>(c));
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(ColourBalanceSuite, NeutralFixture)

BOOST_AUTO_TEST_CASE(NeutralByDefaultAndSkipped)
{
    for(unsigned c = 0; c < cb::NUM_CLASSES; c++)
    {
        for(unsigned p = 0; p < cb::NUM_PARAMS; p++)
            BOOST_TEST(reg::entry(cb::getKey(static_cast<cb::Class>(c), static_cast<cb::Param>(p))).defaultValue == 0);
    }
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
    BOOST_TEST(cb::getValueText(cb::Param::Hue, -15) == "-15\xC2\xB0");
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

BOOST_AUTO_TEST_CASE(ShaderReadsWhatTheCodeSets)
{
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("colourbalance/ColourBalance.frag.glsl").text());
    const glslTest::Interface vs = glslTest::parse(graphicsMod::glsl::Source("light/ObjectShadow.vert.glsl").text());
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    const std::map<std::string, glslTest::Variable> expected = {
      {"image", {"sampler2D", 0}}, {"mask", {"sampler2D", 0}},  {"invSize", {"vec2", 0}}, {"shadow", {"vec3", 0}},
      {"contrast", {"vec3", 0}},   {"saturation", {"vec3", 0}}, {"hueCos", {"vec3", 0}},  {"hueSin", {"vec3", 0}},
      {"median", {"vec3", 0}},     {"darkEnd", {"vec3", 0}}};
    BOOST_TEST((fs.uniforms == expected));
}

BOOST_AUTO_TEST_CASE(ShaderKnowsTheLayersOfTheMask)
{
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("colourbalance/ColourBalance.frag.glsl").text());
    BOOST_TEST(fs.constants.at("BUILDING") == static_cast<int>(captureMask::Layer::Building));
    BOOST_TEST(fs.constants.at("TREE") == static_cast<int>(captureMask::Layer::Tree));
    BOOST_TEST(fs.constants.at("TERRAIN") == static_cast<int>(captureMask::Layer::Terrain));
}

BOOST_AUTO_TEST_SUITE_END()
