// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/Fire.h"
#include "graphicsMod/Smoke.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>

namespace fi = graphicsMod::fire;

BOOST_AUTO_TEST_SUITE(FireSuite)

BOOST_AUTO_TEST_CASE(LevelIsClampedAndNotShownWithoutLook)
{
    const unsigned before = fi::getLevel();
    fi::setLevel(9);
    BOOST_TEST(fi::getLevel() == fi::MAX_LEVEL);
    BOOST_TEST(!fi::isShown(graphicsMod::frame::current())); // no world look in the tests
    fi::setLevel(0);
    BOOST_TEST(fi::getLevel() == 0u);
    BOOST_TEST(!fi::isShown(graphicsMod::frame::current()));
    fi::setLevel(before);
    BOOST_TEST(fi::DEFAULT_LEVEL == 0u); // Off by default
}

BOOST_AUTO_TEST_CASE(RendererDrawsNothingWithoutLookAndAfterRelease)
{
    const unsigned before = fi::getLevel();
    graphicsMod::smoke::Renderer smoke;
    fi::Renderer renderer;
    const graphicsMod::frame::FrameContext& context = graphicsMod::frame::current(); // no world look in the tests
    for(const unsigned level : {fi::MAX_LEVEL, 1u})
    {
        fi::setLevel(level);
        BOOST_TEST(!renderer.isActive(context));
        BOOST_TEST(!renderer.drawsSprites(context));
        BOOST_TEST(!renderer.draw(context, smoke, Position(40, 60), level > 1u, 0, 1000, 0.f, fi::getSeed(3, 4)));
        // (without a GL context there is nothing to delete)
        renderer.release();
    }
    const fi::Stats stats = renderer.takeStats();
    BOOST_TEST(stats.fires == 0u);
    BOOST_TEST(stats.plumes == 0u);
    BOOST_TEST(smoke.takeStats().plumes == 0u);
    fi::setLevel(before);
}

BOOST_AUTO_TEST_CASE(PhasesFollowTheTimerOfTheOriginal)
{
    for(const unsigned duration : {1000u, 750u, 500u, 250u, 100u, 1500u, 2000u})
    {
        const unsigned burnEnd = duration * 2 / 3;
        // Burning exactly while the original shows the burning sprites
        BOOST_TEST(fi::getPhase(0, duration).burning);
        BOOST_TEST(fi::getPhase(burnEnd - 1, duration).burning);
        BOOST_TEST(!fi::getPhase(burnEnd, duration).burning);
        BOOST_TEST(!fi::getPhase(duration, duration).burning);
        // Full fire at the start, smaller later, out in the rubble
        BOOST_TEST(fi::getPhase(0, duration).flames == 1.f);
        BOOST_TEST(fi::getPhase(burnEnd - 1, duration).flames < 0.3f);
        BOOST_TEST(fi::getPhase(burnEnd, duration).flames == 0.f);
        // The embers glow on into the rubble phase and go out, the smoke thins out
        BOOST_TEST(fi::getPhase(burnEnd, duration).embers > 0.9f);
        BOOST_TEST(fi::getPhase(duration, duration).embers == 0.f);
        BOOST_TEST(fi::getPhase(duration, duration).smoke == 0.f);
        // Nothing grows again while the fire burns down
        fi::Phase prev = fi::getPhase(0, duration);
        for(unsigned id = 1; id <= duration; id++)
        {
            const fi::Phase ph = fi::getPhase(id, duration);
            BOOST_TEST(ph.flames <= prev.flames);
            BOOST_TEST(ph.embers <= prev.embers);
            BOOST_TEST(ph.smoke <= prev.smoke + 1e-6f);
            BOOST_TEST(ph.flames >= 0.f);
            BOOST_TEST(ph.smoke >= 0.f);
            prev = ph;
        }
    }
    BOOST_TEST(fi::getPhase(5, 0).flames >= 0.f); // no division by zero
}

BOOST_AUTO_TEST_CASE(StylesAndSizesOfTheLevels)
{
    // Level 1: the licks of flame, 2 and 3 flames in the ruin, 4 the sprites
    BOOST_TEST((fi::getStyle(1) == fi::Style::Licks));
    BOOST_TEST((fi::getStyle(2) == fi::Style::Ruin));
    BOOST_TEST((fi::getStyle(3) == fi::Style::Ruin));
    BOOST_TEST((fi::getStyle(4) == fi::Style::Sprites));
    BOOST_TEST(fi::MAX_LEVEL == 4u); // the menu has room for 5 stages
    for(const bool big : {false, true})
    {
        const fi::Params p = fi::getParams(1, big);
        BOOST_TEST(p.glow == 0.f); // no light on the ground at level 1
        BOOST_TEST(p.flameAlpha > 0.f);
        BOOST_TEST(p.flameAlpha <= 1.f);
        BOOST_TEST(p.heapRx > p.heapRh);
    }
    for(unsigned level = 1; level <= fi::MAX_LEVEL; level++)
    {
        BOOST_TEST(fi::getParams(level, true).heapRx > fi::getParams(level, false).heapRx);
        BOOST_TEST(fi::getParams(level, true).smokeHeight > fi::getParams(level, false).smokeHeight);
    }
    // At level 1 the flames are about as high as those of the original (33 and 39 pixels above the origin)
    BOOST_TEST(fi::getParams(1, false).flameHeight <= 33.f);
    BOOST_TEST(fi::getParams(1, true).flameHeight <= 39.f);
    // Out of range levels are clamped
    BOOST_TEST(fi::getParams(0, false).flameHeight == fi::getParams(1, false).flameHeight);
    BOOST_TEST(fi::getParams(7, true).smokeAlpha == fi::getParams(fi::MAX_LEVEL, true).smokeAlpha);
    // The ruin: flames only from the shader at levels 2 and 3, a stronger light at 3, the sprites have their own flames
    BOOST_TEST(fi::getRuinLook(2).flameAlpha > 0.f);
    BOOST_TEST(fi::getRuinLook(3).heapLight > fi::getRuinLook(2).heapLight);
    BOOST_TEST(fi::getRuinLook(3).glow > fi::getRuinLook(2).glow);
    BOOST_TEST(fi::getRuinLook(4).flameAlpha == 0.f);
    BOOST_TEST(fi::getRuinLook(4).glow > 0.f);
    for(unsigned level = 2; level <= fi::MAX_LEVEL; level++)
    {
        BOOST_TEST(fi::getRuinLook(level).hide >= 0.f);
        BOOST_TEST(fi::getRuinLook(level).hide <= 1.f);
    }
}

BOOST_AUTO_TEST_CASE(PixelsOfTheBurningSprites)
{
    // The colours of the flames of the original, from the darkest orange to white: all flames, hotter and hotter
    const std::array<std::array<uint8_t, 3>, 7> flames = {
      {{187, 99, 19}, {219, 127, 43}, {251, 159, 75}, {255, 191, 51}, {255, 219, 23}, {255, 255, 0}, {255, 255, 255}}};
    int prevHeat = -1;
    for(const auto& c : flames)
    {
        const fi::MaskTexel t = fi::classifyPixel(c[0], c[1], c[2], 255);
        BOOST_TEST(t.flame == 255u);
        BOOST_TEST(t.charred == 0u);
        BOOST_TEST(static_cast<int>(t.heat) > prevHeat);
        prevHeat = t.heat;
    }
    BOOST_TEST(fi::classifyPixel(187, 99, 19, 255).heat < 20u);
    BOOST_TEST(fi::classifyPixel(255, 255, 255, 255).heat == 255u);
    // Charred beams are black, ash and wood are neither
    BOOST_TEST(fi::classifyPixel(0, 0, 0, 255).charred == 255u);
    for(const auto& c :
        std::array<std::array<uint8_t, 3>, 4>{{{79, 87, 79}, {87, 51, 39}, {163, 135, 115}, {131, 127, 111}}})
    {
        const fi::MaskTexel t = fi::classifyPixel(c[0], c[1], c[2], 255);
        BOOST_TEST(t.flame == 0u);
        BOOST_TEST(t.charred == 0u);
        BOOST_TEST(t.alpha == 255u);
    }
    // Transparent pixels are nothing
    const fi::MaskTexel none = fi::classifyPixel(255, 255, 0, 0);
    BOOST_TEST(none.flame == 0u);
    BOOST_TEST(none.alpha == 0u);
}

BOOST_AUTO_TEST_CASE(RampOfTheFlameColours)
{
    // Empty: black
    BOOST_TEST(fi::makeRamp({}).size() == fi::MASK_RAMP);
    BOOST_TEST(fi::makeRamp({})[10][0] == 0u);
    // Two heats: the mean colour at their heat, interpolated between, held at the ends
    std::vector<std::pair<uint8_t, std::array<uint8_t, 3>>> px = {
      {0, {{180, 100, 20}}}, {0, {{190, 100, 20}}}, {255, {{255, 255, 0}}}};
    const auto ramp = fi::makeRamp(px);
    BOOST_TEST(ramp.front()[0] == 185u);
    BOOST_TEST(ramp.back()[1] == 255u);
    BOOST_TEST(ramp[fi::MASK_RAMP / 2][1] > 150u);
    BOOST_TEST(ramp[fi::MASK_RAMP / 2][1] < 200u);
    px = {{128, {{200, 150, 50}}}};
    for(const auto& c : fi::makeRamp(px))
        BOOST_TEST(c[1] == 150u);
}

BOOST_AUTO_TEST_CASE(FramesOfTheOriginalBlend)
{
    // The original shows frame id % 8, the ruin blends into the next one with the fraction
    const fi::FrameBlend a = fi::getFrameBlend(13.25f);
    BOOST_TEST(a.a == 5u);
    BOOST_TEST(a.b == 6u);
    BOOST_TEST(a.t == 0.25f);
    const fi::FrameBlend b = fi::getFrameBlend(7.5f);
    BOOST_TEST(b.a == 7u);
    BOOST_TEST(b.b == 0u);
    BOOST_TEST(fi::getFrameBlend(-1.f).a == 0u);
    // Every frame fits its cell of the mask texture with the largest sprite (94 x 84, origin 49 / 74)
    BOOST_TEST(fi::MASK_ORIGIN_X >= 49u);
    BOOST_TEST(fi::MASK_CELL - fi::MASK_ORIGIN_X >= 94u - 49u);
    BOOST_TEST(fi::MASK_ORIGIN_Y >= 74u);
    BOOST_TEST(fi::MASK_CELL - fi::MASK_ORIGIN_Y >= 84u - 74u);
    BOOST_TEST(fi::MASK_HEIGHT > 2u * fi::MASK_CELL);
}

BOOST_AUTO_TEST_CASE(SeedIsAHashOfThePosition)
{
    std::set<unsigned> seeds;
    for(unsigned x = 0; x < 40; x++)
        for(unsigned y = 0; y < 40; y++)
            seeds.insert(fi::getSeed(x, y));
    BOOST_TEST(seeds.size() == 1600u);
    BOOST_TEST(fi::getSeed(3, 4) == fi::getSeed(3, 4));
    BOOST_TEST(fi::getSeed(3, 4) != fi::getSeed(4, 3));
}

BOOST_AUTO_TEST_CASE(MotionIsDeterministicAndWraps)
{
    const unsigned seed = fi::getSeed(12, 34);
    const fi::Motion a = fi::getMotion(123.456, seed), b = fi::getMotion(123.456, seed);
    BOOST_TEST(a.rise == b.rise);
    BOOST_TEST(a.flicker == b.flicker);
    BOOST_TEST(a.light == b.light);
    for(const double t : {0., 0.37, 1.575, 59.9, 3600.1, 36000.7, 1e6})
    {
        const fi::Motion m = fi::getMotion(t, seed);
        BOOST_TEST(m.rise >= 0.f);
        BOOST_TEST(m.rise < fi::NOISE_WRAP);
        BOOST_TEST(m.flicker >= 0.f);
        BOOST_TEST(m.flicker < fi::NOISE_WRAP);
        BOOST_TEST(m.sparkRise >= 0.f);
        BOOST_TEST(m.sparkRise < 10. * fi::NOISE_WRAP);
        BOOST_TEST(m.pulse >= 0.f);
        BOOST_TEST(m.pulse < 6.2832f);
        BOOST_TEST(m.light >= 0.75f);
        BOOST_TEST(m.light <= 1.f);
        BOOST_TEST(m.seedX < 65.f);
        BOOST_TEST(m.seedY < 65.f);
    }
    // The flames rise: the noise moves with the rising speed (until it wraps)
    const fi::Motion m0 = fi::getMotion(1.0, seed), m1 = fi::getMotion(2.0, seed);
    BOOST_TEST(m1.rise - m0.rise == fi::FLAME_RISE_PX_S * 0.06, boost::test_tools::tolerance(1e-3));
    BOOST_TEST(m1.sparkRise - m0.sparkRise == fi::SPARK_RISE_PX_S, boost::test_tools::tolerance(1e-3));
    // Fires at other places have another noise
    BOOST_TEST(fi::getMotion(5.0, fi::getSeed(13, 34)).seedX != fi::getMotion(5.0, seed).seedX);
}

BOOST_AUTO_TEST_CASE(CrowdSharesPlumes)
{
    // Single fires and pairs keep their plume, the more neighbours burn, the fewer plumes (never none)
    BOOST_TEST(fi::getPlumeSixths(0) == 6u);
    BOOST_TEST(fi::getPlumeSixths(1) == 6u);
    for(unsigned n = 0; n < 20; n++)
    {
        BOOST_TEST(fi::getPlumeSixths(n + 1) <= fi::getPlumeSixths(n));
        BOOST_TEST(fi::getPlumeSixths(n) >= 1u);
    }
    // Every fire alone has a plume; in a crowd about the share of them, chosen by place, the same every time
    unsigned withPlume = 0, total = 0;
    for(unsigned y = 0; y < 40; y++)
    {
        for(unsigned x = 0; x < 40; x++)
        {
            const unsigned seed = fi::getSeed(x, y);
            BOOST_TEST(fi::hasPlume(seed, 0));
            BOOST_TEST(fi::hasPlume(seed, 5) == fi::hasPlume(seed, 5));
            total++;
            if(fi::hasPlume(seed, 5))
                withPlume++;
        }
    }
    const double share = static_cast<double>(withPlume) / total;
    BOOST_TEST(share > fi::getPlumeSixths(5) / 6. - 0.06);
    BOOST_TEST(share < fi::getPlumeSixths(5) / 6. + 0.06);
}

BOOST_AUTO_TEST_CASE(ShaderSources)
{
    const glslTest::Interface vs = glslTest::parse(fi::getVertexShader());
    const glslTest::Interface flame = glslTest::parse(fi::getFlameShader());
    const glslTest::Interface ruin = glslTest::parse(fi::getRuinShader());
    for(const glslTest::Interface* stage : {&vs, &flame, &ruin})
        BOOST_TEST(stage->version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, flame).empty(), boost::test_tools::per_element());
    BOOST_TEST(glslTest::getLinkErrors(vs, ruin).empty(), boost::test_tools::per_element());
    // Only the position of the fire, its state and the time reach the shaders (no random numbers of the game, no
    // clock): these uniforms are all they read. The light on the ground is part of the flame pass (one draw per fire).
    BOOST_TEST(flame.getUniformNames()
                 == (std::set<std::string>{"uClip", "uFlame", "uGlow", "uHeap", "uMove", "uSeed"}),
               boost::test_tools::per_element());
    BOOST_TEST(
      ruin.getUniformNames()
        == (std::set<std::string>{"uFrames", "uGlow", "uLook", "uMask", "uMove", "uRubble", "uRubbleMap", "uShape"}),
      boost::test_tools::per_element());
    // (both filter their noise by the footprint of the pixel)
    BOOST_TEST(flame.uses("fwidth"));
    BOOST_TEST(ruin.uses("fwidth"));
    // The layout of the mask texture: the shader keeps the constants of the code
    const std::map<std::string, unsigned> layout = {{"MASK_ORIGIN_X", fi::MASK_ORIGIN_X},
                                                    {"MASK_ORIGIN_Y", fi::MASK_ORIGIN_Y},
                                                    {"MASK_CELL", fi::MASK_CELL},
                                                    {"MASK_HEIGHT", fi::MASK_HEIGHT},
                                                    {"MASK_RAMP", fi::MASK_RAMP}};
    for(const auto& constant : layout)
    {
        BOOST_TEST_CONTEXT(constant.first)
        {
            BOOST_TEST_REQUIRE(ruin.constants.count(constant.first) == 1u);
            BOOST_TEST(ruin.constants.at(constant.first) == static_cast<double>(constant.second));
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
