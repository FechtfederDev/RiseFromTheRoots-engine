// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "GlslInterface.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/TerrainShadow.h"
#include "graphicsMod/WallLight.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "hd/HdAssets.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>

namespace wl = graphicsMod::wallLight;

BOOST_AUTO_TEST_SUITE(WallLightSuite)

BOOST_AUTO_TEST_CASE(LevelAndKAreClamped)
{
    const unsigned level = wl::getLevel();
    const int k = wl::getK();
    wl::setLevel(9);
    BOOST_TEST(wl::getLevel() == wl::MAX_LEVEL);
    wl::setK(250);
    BOOST_TEST(wl::getK() == wl::MAX_K);
    wl::setK(-250);
    BOOST_TEST(wl::getK() == -wl::MAX_K);
    wl::setLevel(level);
    wl::setK(k);
}

BOOST_AUTO_TEST_CASE(PercentScalesTheEffectiveCurve)
{
    GraphicsModSettings settings;
    const unsigned percent = wl::getPercent();
    const unsigned level = wl::getLevel();
    wl::setLevel(5);
    wl::setPercent(settings, 100);
    const wl::Curve full = wl::getEffectiveCurve();
    wl::setPercent(settings, 40);
    const wl::Curve part = wl::getEffectiveCurve();
    BOOST_TEST(part.dark == full.dark * 0.4f, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(part.bright == full.bright * 0.4f, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(part.shoulder == full.shoulder);
    wl::setPercent(settings, 0);
    BOOST_TEST(wl::getEffectiveCurve().dark == 0.f);
    wl::setPercent(settings, 250);
    BOOST_TEST(wl::getPercent() == 100u);
    BOOST_TEST(settings.get(graphicsMod::reg::Key::wall_light_percent) == 100);
    wl::setLevel(level);
    wl::setPercent(settings, percent);
}

BOOST_AUTO_TEST_CASE(KOfTheLevels)
{
    // Level 0 is off whatever k says
    BOOST_TEST(wl::getK(0, 0) == 0.f);
    BOOST_TEST(wl::getK(0, 80) == 0.f);
    BOOST_TEST(wl::getK(1, 0) == 0.35f);
    BOOST_TEST(wl::getK(2, 0) == 0.7f);
    BOOST_TEST(wl::getK(3, 0) == 1.f);
    // Level 4 makes the sides flatter
    BOOST_TEST(wl::getK(4, 0) < 0.f);
    // Stronger with the level
    BOOST_TEST(wl::getK(1, 0) < wl::getK(2, 0));
    BOOST_TEST(wl::getK(2, 0) < wl::getK(3, 0));
    // An own k replaces that of the level
    BOOST_TEST(wl::getK(1, -25) == -0.25f);
    BOOST_TEST(wl::getK(3, 50) == 0.5f);
    BOOST_TEST(wl::getK(2, 400) == 1.f);
}

BOOST_AUTO_TEST_CASE(CurvesOfTheLevels)
{
    // Levels 1..4 are symmetric without a shoulder
    for(unsigned level = 1; level <= 4; level++)
    {
        const wl::Curve curve = wl::getCurve(level, 0);
        BOOST_TEST(curve.dark == curve.bright);
        BOOST_TEST(curve.shoulder == 0.f);
    }
    // Level 2.5 and its variants: shadow side stronger than the sunny side, soft shoulder, between levels 2 and 3
    for(unsigned level = 5; level <= wl::MAX_LEVEL; level++)
    {
        const wl::Curve curve = wl::getCurve(level, 0);
        BOOST_TEST(curve.dark > curve.bright);
        BOOST_TEST(curve.bright > 0.f);
        BOOST_TEST(curve.shoulder > 0.f);
        BOOST_TEST(curve.shoulder <= 1.f);
    }
    BOOST_TEST(wl::getK(5, 0) > wl::getK(2, 0));
    BOOST_TEST(wl::getCurve(5, 0).bright < wl::getK(3, 0));
    // 6 weaker, 7 stronger than 5
    BOOST_TEST(wl::getCurve(6, 0).dark < wl::getCurve(5, 0).dark);
    BOOST_TEST(wl::getCurve(6, 0).bright < wl::getCurve(5, 0).bright);
    BOOST_TEST(wl::getCurve(7, 0).dark > wl::getCurve(5, 0).dark);
    BOOST_TEST(wl::getCurve(7, 0).bright > wl::getCurve(5, 0).bright);
    // An own k sets both sides and keeps the shoulder of the level
    const wl::Curve own = wl::getCurve(5, 40);
    BOOST_TEST(own.dark == 0.4f);
    BOOST_TEST(own.bright == 0.4f);
    BOOST_TEST(own.shoulder == wl::getCurve(5, 0).shoulder);
    // Level 0 is off
    BOOST_TEST(wl::getCurve(0, 40).dark == 0.f);
    BOOST_TEST(wl::getCurve(0, 40).bright == 0.f);
}

BOOST_AUTO_TEST_CASE(SlopeIsClamped)
{
    const unsigned slope = wl::getSlope();
    wl::setSlope(9);
    BOOST_TEST(wl::getSlope() == wl::MAX_SLOPE);
    wl::setSlope(slope);
}

BOOST_AUTO_TEST_CASE(SlopeOfObjectsWithoutMap)
{
    const unsigned objects = wl::getSlopeObjects();
    wl::setSlopeObjects(9);
    BOOST_TEST(wl::getSlopeObjects() == wl::MAX_SLOPE_OBJECTS);
    // On: all objects, but no figures and flags
    BOOST_TEST(wl::takesSlopeWithoutMap(static_cast<uint8_t>(captureMask::Layer::Nature)));
    BOOST_TEST(wl::takesSlopeWithoutMap(static_cast<uint8_t>(captureMask::Layer::Other)));
    BOOST_TEST(wl::takesSlopeWithoutMap(static_cast<uint8_t>(captureMask::Layer::Field)));
    BOOST_TEST(wl::takesSlopeWithoutMap(static_cast<uint8_t>(captureMask::Layer::Building)));
    BOOST_TEST(!wl::takesSlopeWithoutMap(static_cast<uint8_t>(captureMask::Layer::Figure)));
    BOOST_TEST(!wl::takesSlopeWithoutMap(static_cast<uint8_t>(captureMask::Layer::Flag)));
    // Off: none
    wl::setSlopeObjects(0);
    BOOST_TEST(!wl::takesSlopeWithoutMap(static_cast<uint8_t>(captureMask::Layer::Nature)));
    wl::setSlopeObjects(objects);
}

BOOST_AUTO_TEST_CASE(GroundOfTheSlope)
{
    // Flat ground (shadow 64) is the reference, the shaded side of a slope is darker, the sunny side brighter
    BOOST_TEST(wl::groundShade(64) == 1.f);
    BOOST_TEST(wl::groundShade(30) < 1.f);
    BOOST_TEST(wl::groundShade(0) < wl::groundShade(30));
    BOOST_TEST(wl::groundShade(100) > 1.f);
    // Beyond 128 the terrain clamps
    BOOST_TEST(wl::groundShade(200) == wl::groundShade(128));
    // Only the shade counts, in stops of linear light
    BOOST_TEST(wl::groundStops(1.f) == 0.f);
    BOOST_TEST(wl::groundStops(1.2f) == 0.f);
    BOOST_TEST(wl::groundStops(0.5f) == -2.2f, boost::test_tools::tolerance(0.001f));
    BOOST_TEST(std::isfinite(wl::groundStops(0.f)));
}

BOOST_AUTO_TEST_CASE(EffectOfTheSlope)
{
    // Off, flat ground and sunny slopes change nothing
    for(unsigned level = 0; level <= wl::MAX_SLOPE; level++)
    {
        const wl::SlopeEffect flat = wl::getSlopeEffect(0.f, level);
        BOOST_TEST(flat.sunScale == 1.f);
        BOOST_TEST(flat.offset == 0.f);
        const wl::SlopeEffect sunny = wl::getSlopeEffect(0.5f, level);
        BOOST_TEST(sunny.sunScale == 1.f);
        BOOST_TEST(sunny.offset == 0.f);
    }
    const wl::SlopeEffect off = wl::getSlopeEffect(-1.f, 0);
    BOOST_TEST(off.sunScale == 1.f);
    BOOST_TEST(off.offset == 0.f);
    // On a shaded slope the building gets darker and its sunny side weaker, more with the level
    float lastOffset = 0.f, lastScale = 1.f;
    for(unsigned level = 1; level <= wl::MAX_SLOPE; level++)
    {
        const wl::SlopeEffect e = wl::getSlopeEffect(-1.f, level);
        BOOST_TEST(e.offset < lastOffset);
        BOOST_TEST(e.sunScale < lastScale);
        BOOST_TEST(e.sunScale >= 0.f);
        BOOST_TEST(e.offset == -wl::SLOPE_STRENGTH[level]);
        lastOffset = e.offset;
        lastScale = e.sunScale;
    }
    // A very dark slope takes away all sun, never less
    BOOST_TEST(wl::getSlopeEffect(-5.f, wl::MAX_SLOPE).sunScale == 0.f);
}

BOOST_AUTO_TEST_CASE(SunHeightIsClampedAndWantsTheField)
{
    namespace ts = graphicsMod::terrainShadow;
    const unsigned sun = wl::getSunHeight();
    const unsigned shadow = ts::getLevel();
    ts::setLevel(0);
    wl::setSunHeight(9);
    BOOST_TEST(wl::getSunHeight() == wl::MAX_SUN_HEIGHT);
    // The objects need the shadow heights also without the shadow on the ground
    BOOST_TEST(ts::isFieldWanted(graphicsMod::frame::current()));
    wl::setSunHeight(0);
    BOOST_TEST(!ts::isFieldWanted(graphicsMod::frame::current()));
    wl::setSunHeight(sun);
    ts::setLevel(shadow);
}

BOOST_AUTO_TEST_CASE(ObjectLitByHeightAboveTheFoot)
{
    namespace ts = graphicsMod::terrainShadow;
    // The terrain hides the sun up to 20 px above the foot, soft edge 6 px: the ground there is fully lit from 23 px
    ts::NodeShadow shadow;
    shadow.height = 20.f;
    shadow.soft = 6.f;
    const float top = shadow.height + shadow.soft / 2.f;
    // Level 0: the old behaviour, all in the sun (the slope decides)
    for(const float h : {-10.f, 0.f, 20.f, 100.f})
        BOOST_TEST(wl::getObjectLit(h, shadow, 0) == 1.f);
    for(unsigned level = 1; level <= wl::MAX_SUN_HEIGHT; level++)
    {
        const float ramp = wl::getSunRamp(shadow, level);
        BOOST_TEST(ramp == wl::SUN_RAMP[level]);
        // The ramp ends where the ground is fully lit and reaches down from there by its width
        const float center = wl::getSunCenter(shadow, level);
        BOOST_TEST(center == top - ramp / 2.f);
        BOOST_TEST(wl::getObjectLit(top - ramp, shadow, level) == 0.f);
        BOOST_TEST(wl::getObjectLit(top, shadow, level) == 1.f);
        BOOST_TEST(wl::getObjectLit(0.f, shadow, level) == 0.f);
        // Below the foot as at the foot
        BOOST_TEST(wl::getObjectLit(-10.f, shadow, level) == wl::getObjectLit(0.f, shadow, level));
        // Monotone: higher pixels never darker
        float last = 0.f;
        for(float h = -20.f; h <= 80.f; h += 0.25f)
        {
            const float lit = wl::getObjectLit(h, shadow, level);
            BOOST_TEST(lit >= last);
            BOOST_TEST(lit >= 0.f);
            BOOST_TEST(lit <= 1.f);
            last = lit;
        }
    }
    // Level 1 soft: linear over the ramp
    BOOST_TEST(wl::getObjectLit(top - 8.f, shadow, 1) == 0.5f);
    BOOST_TEST(wl::getObjectLit(top - 4.f, shadow, 1) == 0.75f);
    // Levels 2 and 3: only 4 and 3 values of brightness
    for(unsigned level = 2; level <= 3; level++)
    {
        const float n = static_cast<float>(wl::SUN_STEPS[level] - 1);
        for(float h = -20.f; h <= 80.f; h += 0.25f)
        {
            const float lit = wl::getObjectLit(h, shadow, level);
            BOOST_TEST(std::abs(lit * n - std::round(lit * n)) < 1e-5f);
        }
    }
    BOOST_TEST(wl::getObjectLit(top - 24.f + 0.6f * 24.f, shadow, 2) == 2.f / 3.f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(wl::getObjectLit(top - 24.f + 0.6f * 24.f, shadow, 3) == 0.5f);
    // A wide soft edge of the node widens the ramp
    shadow.soft = 40.f;
    BOOST_TEST(wl::getSunRamp(shadow, 1) == 40.f);
    BOOST_TEST(wl::getSunCenter(shadow, 1) == shadow.height);
    // No terrain blocks the sun (default): all lit
    BOOST_TEST(wl::getObjectLit(0.f, ts::NodeShadow(), 2) == 1.f);
}

BOOST_AUTO_TEST_CASE(ObjectInTheSunOnOpenGround)
{
    namespace ts = graphicsMod::terrainShadow;
    // Flat ground and a sunny slope: the ground is fully lit, so is every pixel of an object standing there, also the
    // ones below its foot (the front of the sprite). Before, the wider ramp of the objects was centered on the shadow
    // height a few pixels below the ground, and every building had a dark base in the full sun.
    constexpr unsigned W = 16, H = 16;
    std::vector<float> flat(W * H, 50.f);
    std::vector<float> sunny(W * H);
    for(unsigned y = 0; y < H; y++)
        for(unsigned x = 0; x < W; x++)
            sunny[y * W + x] = 5.f * static_cast<float>(x); // rises away from the sun (it stands left)
    for(const auto* heights : {&flat, &sunny})
    {
        for(const float length : {1.5f, 2.5f, 4.f})
        {
            ts::Field field;
            field.build(W, H, *heights, length);
            const ts::NodeShadow& node = field.get(8 * W + 8);
            BOOST_TEST(ts::getLit(node, 0.f) == 1.f);
            for(unsigned level = 1; level <= wl::MAX_SUN_HEIGHT; level++)
            {
                for(const float h : {-20.f, -5.f, 0.f, 5.f, 40.f})
                    BOOST_TEST(wl::getObjectLit(h, node, level) == 1.f);
                // Then the mask pass leaves objects without a map in the fixed function (getMaskBody)
                BOOST_TEST(!(wl::getSunCenter(node, level) > -wl::getSunRamp(node, level) / 2.f));
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(FootOnAShadedSlope)
{
    // Height of its setting in world pixels; off for a height of 0, flat ground and sunny slopes stay as they are
    namespace reg = graphicsMod::reg;
    BOOST_TEST(reg::entry(reg::Key::wall_light_slope_foot).defaultValue == 10);
    const int height = reg::value(reg::Key::wall_light_slope_foot);
    for(const int px : {0, 24})
    {
        reg::set(reg::Key::wall_light_slope_foot, px);
        BOOST_TEST(wl::getSlopeFootHeight() == static_cast<float>(px));
    }
    reg::set(reg::Key::wall_light_slope_foot, height);
    const float shaded = wl::groundStops(wl::groundShade(0));
    BOOST_TEST(wl::getSlopeFoot(shaded, 2, 0.f).effect.offset == 0.f);
    BOOST_TEST(wl::getSlopeFoot(0.f, 2, 24.f).effect.offset == 0.f);
    // On a shaded slope the foot takes the effect of the slope, fading out up to the height
    const wl::SlopeFoot foot = wl::getSlopeFoot(shaded, 2, 24.f);
    const wl::SlopeEffect slope = wl::getSlopeEffect(shaded, 2);
    BOOST_TEST(foot.effect.offset == slope.offset);
    BOOST_TEST(foot.effect.sunScale == slope.sunScale);
    BOOST_TEST(foot.effect.offset < 0.f);
    // Share of the sun as the mask shader takes it (mode Sun, no steps)
    const auto lit = [&](float h) { return std::clamp((std::max(h, 0.f) - foot.center) / foot.ramp + 0.5f, 0.f, 1.f); };
    BOOST_TEST(lit(-5.f) == 0.f);
    BOOST_TEST(lit(0.f) == 0.f);
    BOOST_TEST(lit(12.f) == 0.5f);
    BOOST_TEST(lit(24.f) == 1.f);
    BOOST_TEST(lit(40.f) == 1.f);
}

BOOST_AUTO_TEST_CASE(SunMaskValue)
{
    const wl::SlopeEffect full = wl::getFullShadowEffect(2);
    // The darkest slope at strength 0.6: about -1.9 stops, no sun left
    BOOST_TEST(full.offset == wl::SLOPE_STRENGTH[2] * wl::groundStops(wl::groundShade(0)));
    BOOST_TEST(full.offset < -1.8f);
    BOOST_TEST(full.sunScale == 0.f);
    const float fullSteps = -40.f;
    for(float d = -63.f; d <= 63.f; d += 1.f)
    {
        // In the sun the map stays as it is
        BOOST_TEST(wl::getSunMaskValue(d, 1.f, full.sunScale, fullSteps) == d);
        // In full shadow: the slope with the full effect (mask shader: floor(... + 0.5), clamped)
        const float slope = std::clamp(std::floor((d > 0.f ? d * full.sunScale : d) + fullSteps + 0.5f), -63.f, 63.f);
        BOOST_TEST(wl::getSunMaskValue(d, 0.f, full.sunScale, fullSteps) == slope);
        // Between: never brighter with less sun
        BOOST_TEST(wl::getSunMaskValue(d, 0.5f, full.sunScale, fullSteps)
                   <= wl::getSunMaskValue(d, 1.f, full.sunScale, fullSteps));
        BOOST_TEST(wl::getSunMaskValue(d, 0.5f, full.sunScale, fullSteps)
                   >= wl::getSunMaskValue(d, 0.f, full.sunScale, fullSteps));
    }
}

BOOST_AUTO_TEST_CASE(DecodeTheMap)
{
    // 128 neutral, 1 and 255 the ends of the range, beyond clamped
    BOOST_TEST(wl::decode(128, 1.5f) == 0.f);
    BOOST_TEST(wl::decode(255, 1.5f) == 1.5f);
    BOOST_TEST(wl::decode(1, 1.5f) == -1.5f);
    BOOST_TEST(wl::decode(0, 1.5f) == -1.5f);
    BOOST_TEST(wl::decode(255, 1.f) == 1.f);
    BOOST_TEST(wl::decode(191, 1.f) == 63.f / 127.f, boost::test_tools::tolerance(1e-6f));
    // Stored in the mask as v - 1, 255 means no light
    BOOST_TEST(wl::maskAlpha(128) == wl::ALPHA_NEUTRAL);
    BOOST_TEST(wl::maskAlpha(1) == 0u);
    BOOST_TEST(wl::maskAlpha(255) == 126u);
    BOOST_TEST(wl::maskAlpha(0) == 0u);
    BOOST_TEST(wl::maskAlpha(129) == 64u);
    BOOST_TEST(wl::decodeMaskAlpha(wl::ALPHA_NONE, 1.5f) == 0.f);
    // Fixed function bodies write the alpha of their texture (above 0.5): no light
    BOOST_TEST(wl::decodeMaskAlpha(wl::ALPHA_FIRST_NONE, 1.5f) == 0.f);
    BOOST_TEST(wl::decodeMaskAlpha(128, 1.5f) == 0.f);
    BOOST_TEST(wl::decodeMaskAlpha(wl::ALPHA_NEUTRAL, 1.5f) == 0.f);
    // 7 bits in the mask: at most one step of the map off (half a step of the 8 bit map on either side)
    for(unsigned v = 1; v <= 255; v++)
    {
        BOOST_TEST(wl::maskAlpha(v) < wl::ALPHA_FIRST_NONE);
        BOOST_TEST(std::abs(wl::decodeMaskAlpha(wl::maskAlpha(v), 1.5f) - wl::decode(v, 1.5f)) <= 1.5f / 127.f + 1e-6f);
    }
}

BOOST_AUTO_TEST_CASE(NothingHappensWithoutLightMaps)
{
    const unsigned level = wl::getLevel();
    wl::setLevel(3);
    // No HD package with light maps in the tests: no mask is wanted, nothing is recorded or filtered
    BOOST_TEST(hdAssets::getNumLightMaps() == 0u);
    BOOST_TEST(!wl::isWanted());
    BOOST_TEST(!wl::beginMask());
    BOOST_TEST(!wl::isRecording());
    graphicsMod::maskProgram::Values values;
    GLuint light = 0;
    BOOST_TEST(!wl::getMaskBody(5, 0.5f, values, light));
    wl::endMask();
    wl::filterImage(1, 2, 0, 16, 16);
    BOOST_TEST(!wl::getStats().shown);
    BOOST_TEST(wl::getStats().sprites == 0u);
    wl::setView(true);
    BOOST_TEST(!wl::isWanted());
    wl::setView(false);
    wl::setLevel(level);
}

BOOST_AUTO_TEST_CASE(SpriteScopeRestores)
{
    // Nested sprites (an overlay drawn while another is set up) restore the outer map
    const wl::SpriteScope outer(7, PointF(1.f, 1.f));
    {
        const wl::SpriteScope inner(0, PointF(0.5f, 0.5f));
    }
    // Not recording: the scope has no effect on drawing
    BOOST_TEST(!wl::isRecording());
}

BOOST_AUTO_TEST_CASE(FilterTakesTheSunnySideBackInTheShadowOfOthers)
{
    // The shadow of other objects on the objects (castShadow::Renderer::getReceivedTexture) as the unit filterImage
    // binds
    const glslTest::Interface filter =
      glslTest::parse(graphicsMod::glsl::Source("light/WallLight.filter.frag.glsl").text());
    BOOST_TEST_REQUIRE(filter.uniforms.count("received") == 1u);
    BOOST_TEST(filter.uniforms.at("received").type == "sampler2D");
    BOOST_TEST_REQUIRE(filter.uniforms.count("receivedOn") == 1u);
    BOOST_TEST(filter.uniforms.at("receivedOn").type == "float");
}

BOOST_AUTO_TEST_SUITE_END()
