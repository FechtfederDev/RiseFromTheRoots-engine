// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/Smoke.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <set>
#include <string>

namespace sm = graphicsMod::smoke;

BOOST_AUTO_TEST_SUITE(SmokeSuite)

BOOST_AUTO_TEST_CASE(LevelIsClampedAndNotShownWithoutLook)
{
    const unsigned before = sm::getLevel();
    sm::setLevel(9);
    BOOST_TEST(sm::getLevel() == sm::MAX_LEVEL);
    BOOST_TEST(!sm::isShown(graphicsMod::frame::current())); // no world look in the tests
    sm::setLevel(0);
    BOOST_TEST(sm::getLevel() == 0u);
    BOOST_TEST(!sm::isShown(graphicsMod::frame::current()));
    sm::setLevel(before);
    BOOST_TEST(sm::DEFAULT_LEVEL == 0u); // Off by default
}

BOOST_AUTO_TEST_CASE(RendererDrawsNothingWithoutLookAndAfterRelease)
{
    const unsigned before = sm::getLevel();
    sm::setLevel(sm::MAX_LEVEL);
    sm::Renderer renderer;
    const graphicsMod::frame::FrameContext& context = graphicsMod::frame::current(); // no world look in the tests
    for(unsigned type = 1; type <= sm::NUM_SMOKE_TYPES; type++)
    {
        BOOST_TEST(!renderer.draw(context, Position(40, 60), type, sm::getSeed(3, 4, type)));
        // (without a GL context there is nothing to delete)
        renderer.release();
    }
    BOOST_TEST(renderer.getDrawCount() == 0u);
    const sm::Stats stats = renderer.takeStats();
    BOOST_TEST(stats.plumes == 0u);
    BOOST_TEST(stats.cpuMs == 0.);
    sm::setLevel(before);
}

BOOST_AUTO_TEST_CASE(LevelsGrowAndTypesAreOrdered)
{
    for(unsigned type = 1; type <= 4; type++)
    {
        for(unsigned level = 2; level <= sm::MAX_LEVEL; level++)
        {
            const sm::Params a = sm::getParams(level - 1, type), b = sm::getParams(level, type);
            BOOST_TEST(b.height > a.height);
            BOOST_TEST(b.radius0 > a.radius0);
            BOOST_TEST(b.alpha > a.alpha);
        }
    }
    for(unsigned level = 1; level <= sm::MAX_LEVEL; level++)
    {
        for(unsigned type = 2; type <= 4; type++)
            BOOST_TEST(sm::getParams(level, type).height > sm::getParams(level, type - 1).height);
        const sm::Params p = sm::getParams(level, 1);
        BOOST_TEST(p.radius1 > p.radius0); // the plume widens
        BOOST_TEST(p.alpha > 0.f);
        BOOST_TEST(p.alpha <= 1.f);
        // One puff rises per animation period of the original
        BOOST_TEST(p.speed * sm::PERIOD_S == p.pitch, boost::test_tools::tolerance(1e-4));
    }
    // Out of range types and levels are clamped
    BOOST_TEST(sm::getParams(0, 0).height == sm::getParams(1, 1).height);
    BOOST_TEST(sm::getParams(7, 9).height == sm::getParams(3, 4).height);
}

BOOST_AUTO_TEST_CASE(SeedIsAHashOfThePosition)
{
    std::set<unsigned> seeds;
    for(unsigned x = 0; x < 40; x++)
        for(unsigned y = 0; y < 40; y++)
            seeds.insert(sm::getSeed(x, y));
    BOOST_TEST(seeds.size() == 1600u); // no collisions in a patch of the map
    BOOST_TEST(sm::getSeed(3, 4) == sm::getSeed(3, 4));
    BOOST_TEST(sm::getSeed(3, 4, 0) != sm::getSeed(3, 4, 1));
    BOOST_TEST(sm::getSeed(3, 4) != sm::getSeed(4, 3));
}

BOOST_AUTO_TEST_CASE(MotionIsDeterministicAndWraps)
{
    const sm::Params p = sm::getParams(2, 2);
    const unsigned seed = sm::getSeed(12, 34);
    const sm::Motion a = sm::getMotion(123.456, seed, p), b = sm::getMotion(123.456, seed, p);
    BOOST_TEST(a.scroll == b.scroll);
    BOOST_TEST(a.pulse == b.pulse);
    BOOST_TEST(a.seedX == b.seedX);
    for(const double t : {0., 0.37, 1.575, 59.9, 3600.1, 36000.7, 1e6})
    {
        const sm::Motion m = sm::getMotion(t, seed, p);
        BOOST_TEST(m.scroll >= 0.f);
        BOOST_TEST(m.scroll < sm::SCROLL_WRAP_PX);
        BOOST_TEST(m.warpScroll >= 0.f);
        BOOST_TEST(m.warpScroll < sm::WARP_WRAP_PX);
        BOOST_TEST(m.pulse >= 0.f);
        BOOST_TEST(m.pulse < 1.f);
        BOOST_TEST(m.seedX >= 0.f);
        BOOST_TEST(m.seedX < 65.f);
        BOOST_TEST(m.seedY < 65.f);
    }
    // The plume rises: the scroll grows with the speed of the plume (until it wraps)
    const sm::Motion m0 = sm::getMotion(1.0, seed, p), m1 = sm::getMotion(2.0, seed, p);
    BOOST_TEST(m1.scroll - m0.scroll == p.speed, boost::test_tools::tolerance(1e-3));
    // A puff passes every period
    const sm::Motion q0 = sm::getMotion(5.0, seed, p), q1 = sm::getMotion(5.0 + sm::PERIOD_S, seed, p);
    BOOST_TEST(std::abs(q0.pulse - q1.pulse) < 1e-3f);
    // Sources at other places have another phase and another noise
    const sm::Motion other = sm::getMotion(5.0, sm::getSeed(13, 34), p);
    BOOST_TEST((other.pulse != q0.pulse || other.seedX != q0.seedX));
}

BOOST_AUTO_TEST_CASE(ShaderSources)
{
    const glslTest::Interface vs = glslTest::parse(sm::getVertexShader()),
                              fs = glslTest::parse(sm::getFragmentShader());
    BOOST_TEST(vs.version == glslTest::MOD_VERSION);
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    // Only the position of the source, its look and the time reach the shader (no random numbers of the game, no
    // clock): these uniforms are all it reads
    BOOST_TEST(fs.getUniformNames() == (std::set<std::string>{"uDark", "uLook", "uMove", "uSeed", "uShape"}),
               boost::test_tools::per_element());
    // (the noise is filtered by the footprint of the pixel; the light is the sun of the library)
    BOOST_TEST(fs.uses("fwidth"));
    BOOST_TEST(fs.uses("SUN_LIGHT"));
}

BOOST_AUTO_TEST_SUITE_END()
