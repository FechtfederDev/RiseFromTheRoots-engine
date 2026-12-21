// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "GlslInterface.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/TallGrass.h"
#include "graphicsMod/apron/GroundApron.h"
#include "graphicsMod/core/Glsl.h"
#include "gameTypes/GO_Type.h"
#include <boost/test/unit_test.hpp>
#include <string>

namespace ga = graphicsMod::groundApron;
namespace reg = graphicsMod::reg;

namespace {
struct SwitchFixture
{
    SwitchFixture() { reset(); }
    ~SwitchFixture() { reset(); }
    static void reset()
    {
        for(const reg::Key key : {reg::Key::ground_apron, reg::Key::ground_apron_walls_only})
            reg::set(key, reg::entry(key).defaultValue);
    }
};

glslTest::Interface parseFragmentShader()
{
    return glslTest::parse(graphicsMod::glsl::Source("apron/GroundApron.frag.glsl").text());
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(GroundApronSuite, SwitchFixture)

BOOST_AUTO_TEST_CASE(NarrowByDefaultAndOffAtZero)
{
    BOOST_TEST(reg::entry(reg::Key::ground_apron).defaultValue == 1);
    reg::set(reg::Key::ground_apron, 0);
    BOOST_TEST(!ga::isWanted());
}

BOOST_AUTO_TEST_CASE(WidthsGrowWithTheLevel)
{
    BOOST_TEST(ga::getWidth(0) == 0.f);
    for(unsigned level = 1; level <= ga::MAX_LEVEL; level++)
        BOOST_TEST(ga::getWidth(level) > ga::getWidth(level - 1));
    BOOST_TEST(ga::getWidth(ga::MAX_LEVEL + 5) == ga::getWidth(ga::MAX_LEVEL));
}

BOOST_AUTO_TEST_CASE(NatureGetsANarrowerSeamOnlyWithTheApron)
{
    // On by default, it acts only with the apron (and the apron only with the new look)
    BOOST_TEST(reg::entry(reg::Key::ground_apron_nature).defaultValue == 1);
    BOOST_TEST(std::string(reg::entry(reg::Key::ground_apron_nature).dependsOn) == "ground_apron");
    BOOST_TEST(ga::getNatureWidth(0) == 0.f);
    for(unsigned level = 1; level <= ga::MAX_LEVEL; level++)
    {
        BOOST_TEST(ga::getNatureWidth(level) > 0.f);
        BOOST_TEST(ga::getNatureWidth(level) < ga::getWidth(level));
        BOOST_TEST(ga::getNatureWidth(level) > ga::getNatureWidth(level - 1));
    }
}

BOOST_AUTO_TEST_CASE(OnlyAtTheWallsIsOnByDefault)
{
    // Accepted: on, the ground drawn with the sprite keeps its look; it acts only with the
    // apron, 0 gives the apron round the ground drawn with the sprite as before
    const reg::Entry& entry = reg::entry(reg::Key::ground_apron_walls_only);
    BOOST_TEST(entry.defaultValue == 1);
    BOOST_TEST((entry.status == reg::Status::Accepted));
    BOOST_TEST(std::string(entry.dependsOn) == "ground_apron");
    BOOST_TEST(ga::isWallsOnly());
    reg::set(reg::Key::ground_apron_walls_only, 0);
    BOOST_TEST(!ga::isWallsOnly());
    reg::set(reg::Key::ground_apron_walls_only, entry.defaultValue);
}

BOOST_AUTO_TEST_CASE(CalmColorComesFromCoarserLevelsZoomedIn)
{
    // Zoomed far out a screen pixel holds the mean already: the full image
    BOOST_TEST(ga::getCalmLod(0.25f) == 0.f);
    BOOST_TEST(ga::getCalmLod(0.5f) == 0.f);
    BOOST_TEST(ga::getCalmLod(2.f) == 2.f);
    BOOST_TEST(ga::getCalmLod(3.f) > ga::getCalmLod(2.f));
}

BOOST_AUTO_TEST_CASE(ShaderReadsWhatTheCodeSets)
{
    const glslTest::Interface fs = parseFragmentShader();
    const glslTest::Interface vs = glslTest::parse(graphicsMod::glsl::Source("light/ObjectShadow.vert.glsl").text());
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    const std::map<std::string, glslTest::Variable> expected = {
      {"gbuffer", {"sampler2D", 0}},    {"mask", {"sampler2D", 0}},    {"image", {"sampler2D", 0}},
      {"gbufferInvSize", {"vec2", 0}},  {"imageInvSize", {"vec2", 0}}, {"margin", {"float", 0}},
      {"screenPerWorld", {"float", 0}}, {"width", {"float", 0}},       {"natureWidth", {"float", 0}},
      {"calmLod", {"float", 0}},        {"keep", {"float", 0}},        {"wallsOnly", {"float", 0}}};
    BOOST_TEST((fs.uniforms == expected));
}

BOOST_AUTO_TEST_CASE(ShaderKnowsTheLayersAndIdsOfTheMasks)
{
    const glslTest::Interface fs = parseFragmentShader();
    BOOST_TEST(fs.constants.at("BUILDING") == static_cast<int>(captureMask::Layer::Building));
    BOOST_TEST(fs.constants.at("TERRAIN") == static_cast<int>(captureMask::Layer::Terrain));
    BOOST_TEST(fs.constants.at("NATURE") == static_cast<int>(captureMask::Layer::Nature));
    BOOST_TEST((captureMask::layerOf(GO_Type::Granite) == captureMask::Layer::Nature));
    BOOST_TEST(fs.constants.at("FIGURE_ID") == graphicsMod::gbuffer::FIGURE_ID);
}

BOOST_AUTO_TEST_CASE(NoTallGrassOnTheYardAndTheStrip)
{
    namespace tg = graphicsMod::tallGrass;
    const tg::Clump clump{0, 0.3f, 0.3f, 0, 1.f, 0.f, 1.f, 0.f, 1.f, 0};
    const tg::Footprint f = tg::getFootprint(tg::Obstacle::Building);
    // On the node, on the yard behind it and beside the walls: none
    BOOST_TEST(tg::getScaleAtObstacle(clump, tg::Obstacle::Building, 0.f, 0.f) == 0.f);
    BOOST_TEST(tg::getScaleAtObstacle(clump, tg::Obstacle::Building, 0.f, -tg::BUILDING_BACK) == 0.f);
    BOOST_TEST(tg::getScaleAtObstacle(clump, tg::Obstacle::Building, f.rx - 1.f, -tg::BUILDING_BACK) == 0.f);
    // Beyond the strip in front, beside and behind: as it is (not shorter, the building does not stand on it)
    const float front = f.ry - tg::BUILDING_BACK;
    BOOST_TEST(tg::getScaleAtObstacle(clump, tg::Obstacle::Building, 0.f, front + 0.5f) == clump.scale);
    BOOST_TEST(tg::getScaleAtObstacle(clump, tg::Obstacle::Building, f.rx + 0.5f, -tg::BUILDING_BACK) == clump.scale);
    BOOST_TEST(tg::getScaleAtObstacle(clump, tg::Obstacle::Building, 0.f, -tg::BUILDING_BACK - f.ry - 0.5f)
               == clump.scale);
    // The strip reaches further behind the node than in front of it
    BOOST_TEST(front > 0.f);
    BOOST_TEST(f.ry + tg::BUILDING_BACK > front);
}

BOOST_AUTO_TEST_SUITE_END()
