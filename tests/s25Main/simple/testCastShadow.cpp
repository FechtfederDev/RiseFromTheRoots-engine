// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/CastShadow.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/SpriteHook.h"
#include "graphicsMod/core/Glsl.h"
#include "ogl/glSmartBitmap.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace cs = graphicsMod::castShadow;

namespace {
/// The cast shadows a test draws into (in the game the object hook owns them)
struct ShadowsFixture
{
    cs::Renderer shadows;
};
} // namespace

BOOST_AUTO_TEST_SUITE(CastShadowSuite)

BOOST_FIXTURE_TEST_CASE(LevelAndFineValuesAreClampedAndNotShownWithoutLook, ShadowsFixture)
{
    const unsigned level = cs::getLevel(), strength = cs::getStrength(), length = cs::getLength(),
                   soft = cs::getSoftness();
    cs::setLevel(9);
    BOOST_TEST(cs::getLevel() == cs::MAX_LEVEL);
    BOOST_TEST(!cs::isShown(graphicsMod::frame::current())); // no world look in the tests
    BOOST_TEST(!shadows.isActive());
    // Without the look nothing is collected and no shadow bitmap left out
    shadows.beginObjects(graphicsMod::frame::current());
    BOOST_TEST(!shadows.isActive());
    shadows.endObjects();
    cs::setStrength(99);
    cs::setLength(11);
    cs::setSoftness(cs::MAX_FINE);
    BOOST_TEST(cs::getStrength() == cs::MAX_FINE);
    BOOST_TEST(cs::getLength() == cs::MAX_FINE);
    BOOST_TEST(cs::getSoftness() == cs::MAX_FINE);
    cs::setLevel(0);
    BOOST_TEST(cs::getLevel() == 0u);
    BOOST_TEST(!cs::isShown(graphicsMod::frame::current()));
    cs::setLevel(level);
    cs::setStrength(strength);
    cs::setLength(length);
    cs::setSoftness(soft);
}

BOOST_AUTO_TEST_CASE(PresetsGrowWithTheLevel)
{
    const cs::Params off = cs::getParams(0, 2, 2, 2);
    BOOST_TEST(off.strength == 0.f); // level 0: the shadows of the original, fine values do not apply
    for(unsigned level = 2; level <= cs::MAX_LEVEL; level++)
    {
        const cs::Params a = cs::getParams(level - 1, 0, 0, 0), b = cs::getParams(level, 0, 0, 0);
        BOOST_TEST(b.strength > a.strength);
        BOOST_TEST(b.length >= a.length);
        BOOST_TEST(b.softness >= a.softness);
    }
    for(unsigned level = 1; level <= cs::MAX_LEVEL; level++)
    {
        const cs::Params p = cs::getParams(level, 0, 0, 0);
        BOOST_TEST(p.strength > 0.f);
        // Black at most right at the foot: above 1 only level 3 (1.04, the look as it was with the scale 2 of the
        // terrain left set in the silhouette pass), below 1 everywhere a tenth of the height above the foot
        BOOST_TEST(p.strength <= 1.04f);
        BOOST_TEST(p.strength * (1.f - p.fade * 0.1f) < 1.f);
        BOOST_TEST(p.fade >= 0.f);
        BOOST_TEST(p.fade < 1.f);
        BOOST_TEST(p.softness > 0.f);
        BOOST_TEST(p.softness <= 1.f);
    }
}

BOOST_AUTO_TEST_CASE(FineValuesReplaceThePreset)
{
    const cs::Params preset = cs::getParams(2, 0, 0, 0);
    const cs::Params p = cs::getParams(2, 2, 3, cs::MAX_FINE);
    BOOST_TEST(p.strength == 0.7f, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(p.length == 1.f, boost::test_tools::tolerance(1e-5f)); // 3: as long as the shadows of the original
    BOOST_TEST(p.softness == 1.f, boost::test_tools::tolerance(1e-5f));
    // Only the given values change
    const cs::Params onlyLength = cs::getParams(2, 0, 1, 0);
    BOOST_TEST(onlyLength.strength == preset.strength);
    BOOST_TEST(onlyLength.softness == preset.softness);
    BOOST_TEST(onlyLength.fade == preset.fade);
    BOOST_TEST(onlyLength.length < preset.length);
    // Monotonic in every fine value, clamped at MAX_FINE
    for(unsigned v = 2; v <= cs::MAX_FINE; v++)
    {
        BOOST_TEST(cs::getParams(1, v, 0, 0).strength > cs::getParams(1, v - 1, 0, 0).strength);
        BOOST_TEST(cs::getParams(1, 0, v, 0).length > cs::getParams(1, 0, v - 1, 0).length);
        BOOST_TEST(cs::getParams(1, 0, 0, v).softness > cs::getParams(1, 0, 0, v - 1).softness);
    }
    BOOST_TEST(cs::MAX_FINE == 4u); // the menu has room for 5 stages
    BOOST_TEST(cs::getParams(3, 50, 0, 0).strength == cs::getParams(3, cs::MAX_FINE, 0, 0).strength);
}

// The darkness of the player scales that of the stage; the bitmaps of the original (level 0) keep theirs
BOOST_AUTO_TEST_CASE(DarknessInPercentScalesTheStage)
{
    namespace reg = graphicsMod::reg;
    BOOST_TEST(reg::entry(reg::Key::cast_shadow_darkness_percent).defaultValue == 100);
    cs::setLevel(2);
    cs::setStrength(2);
    const float stage = cs::getParams(2, 2, 0, 0).strength;
    BOOST_TEST(cs::getParams().strength == stage, boost::test_tools::tolerance(1e-5f));
    reg::set(reg::Key::cast_shadow_darkness_percent, 50);
    BOOST_TEST(cs::getParams().strength == stage / 2.f, boost::test_tools::tolerance(1e-5f));
    cs::setLevel(0);
    BOOST_TEST(cs::getParams().strength == cs::getParams(0, 2, 0, 0).strength);
    reg::resetToDefaults();
}

BOOST_AUTO_TEST_CASE(SunFromTheFrontLeft)
{
    // Measured on the shadow bitmaps of the original trees: the shadow falls to the right and backwards (up)
    BOOST_TEST(graphicsMod::frame::SUN_X > 0.f);
    BOOST_TEST(graphicsMod::frame::SUN_Y > 0.f);
    BOOST_TEST(graphicsMod::frame::SUN_X > graphicsMod::frame::SUN_Y);
    // The baked shadow of a glSmartBitmap (alpha 0x40) fails the alpha test of a body
    BOOST_TEST(0x40 / 255.f < cs::BODY_MIN_ALPHA);
    BOOST_TEST(cs::BODY_MIN_ALPHA < 0.5f);
}

BOOST_AUTO_TEST_CASE(PadOfShipsAtTheWaterline)
{
    // Full at and below the foot, fading upwards, gone where the sails begin
    BOOST_TEST(cs::getHullPad(-5.f) == 1.f);
    BOOST_TEST(cs::getHullPad(0.f) == 1.f);
    BOOST_TEST(cs::getHullPad(cs::HULL_PAD_HEIGHT / 2.f) == 0.5f);
    BOOST_TEST(cs::getHullPad(cs::HULL_PAD_HEIGHT) == 0.f);
    BOOST_TEST(cs::getHullPad(cs::HULL_PAD_HEIGHT * 3.f) == 0.f);
    for(float h = 0.f; h < cs::HULL_PAD_HEIGHT; h += 1.f)
        BOOST_TEST(cs::getHullPad(h + 1.f) <= cs::getHullPad(h));
    // The shadow bitmaps (alpha up to 0x40) pass the alpha test of the pad, not that of a body
    BOOST_TEST(cs::HULL_PAD_MIN_ALPHA < 0x40 / 255.f);
    BOOST_TEST(cs::HULL_PAD_MIN_ALPHA > 0.f);
    BOOST_TEST(cs::HULL_PAD_DARKNESS > 0.f);
    BOOST_TEST(cs::HULL_PAD_DARKNESS <= 1.f);
}

BOOST_AUTO_TEST_CASE(ToByteRoundsAsLround)
{
    const auto reference = [](float v) { return static_cast<GLubyte>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f)); };
    const auto fromBits = [](uint32_t bits) {
        float f;
        std::memcpy(&f, &bits, sizeof(f));
        return f;
    };
    const auto toBits = [](float f) {
        uint32_t bits;
        std::memcpy(&bits, &f, sizeof(bits));
        return bits;
    };
    // Both are monotonic in the value (a product with a positive constant, a sum and the rounding are): equal at each
    // step of the reference (the first float giving the byte and the one before it) means equal on all of [0, 1].
    // Positive floats are ordered as their bits, the steps are found by bisection.
    const uint32_t one = toBits(1.f);
    for(unsigned byte = 1; byte <= 255; byte++)
    {
        uint32_t lo = 0, hi = one; // reference(lo) < byte <= reference(hi)
        while(hi - lo > 1)
        {
            const uint32_t mid = lo + (hi - lo) / 2;
            (reference(fromBits(mid)) >= byte ? hi : lo) = mid;
        }
        BOOST_TEST(reference(fromBits(hi)) == byte);
        BOOST_TEST(cs::toByte(fromBits(hi)) == byte);
        BOOST_TEST(cs::toByte(fromBits(lo)) == reference(fromBits(lo)));
    }
    // A sweep over [0, 1] and the values out of it
    unsigned differ = 0;
    for(uint32_t bits = 0; bits <= one; bits += 997)
        differ += cs::toByte(fromBits(bits)) != reference(fromBits(bits)) ? 1u : 0u;
    BOOST_TEST(differ == 0u);
    for(const float v : {0.f, -0.f, 1.f, -1.f, 2.f, 1e30f, -1e30f, std::numeric_limits<float>::infinity(),
                         -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::denorm_min(),
                         std::nextafter(1.f, 2.f), 0.5f / 255.f, std::nextafter(0.5f / 255.f, 0.f)})
        BOOST_TEST(cs::toByte(v) == reference(v));
    BOOST_TEST(cs::toByte(std::numeric_limits<float>::quiet_NaN()) == 0);
}

BOOST_FIXTURE_TEST_CASE(CastersAndReceiversDrawAsAlwaysWithoutCastShadows, ShadowsFixture)
{
    // Without the world look (tests) the scopes of buildings and fields change nothing: every sprite, its shadow
    // bitmap included, is drawn as in the original
    shadows.beginObjects(graphicsMod::frame::current());
    graphicsMod::spriteHook::Texture baked;
    baked.bakedShadow = true;
    const graphicsMod::spriteHook::Texture plain;
    {
        const cs::Receiver field(shadows);
        BOOST_TEST((shadows.onSprite(baked, 4, false) == cs::SpriteUse::Draw));
        BOOST_TEST((shadows.onSprite(plain, 4, true) == cs::SpriteUse::Draw));
        const cs::Caster building(shadows, DrawPoint(10, 20));
        BOOST_TEST((shadows.onSprite(plain, 8, false) == cs::SpriteUse::Draw));
    }
    BOOST_TEST((shadows.onSprite(baked, 4, false) == cs::SpriteUse::Draw));
    shadows.endObjects();
    BOOST_TEST(!shadows.isActive());
}

BOOST_FIXTURE_TEST_CASE(ShadowOfRocksInPercentOfOthersNeverShorterAndDrawnAsAlwaysWithoutCastShadows, ShadowsFixture)
{
    namespace reg = graphicsMod::reg;
    BOOST_TEST(reg::entry(reg::Key::cast_shadow_rock_length).defaultValue == 153);
    const int before = reg::value(reg::Key::cast_shadow_rock_length);
    reg::set(reg::Key::cast_shadow_rock_length, 250);
    BOOST_TEST(cs::getRockLength() == 2.5f);
    // Without the world look (tests) a rock under its scope is drawn as in the original, its baked shadow included
    shadows.beginObjects(graphicsMod::frame::current());
    graphicsMod::spriteHook::Texture baked;
    baked.bakedShadow = true;
    {
        const cs::RockScope rock(shadows);
        BOOST_TEST((shadows.onSprite(baked, 4, false) == cs::SpriteUse::Draw));
    }
    shadows.endObjects();
    BOOST_TEST(!shadows.isActive());
    reg::set(reg::Key::cast_shadow_rock_length, 50);
    BOOST_TEST(cs::getRockLength() == 1.f);
    reg::set(reg::Key::cast_shadow_rock_length, before);
}

BOOST_FIXTURE_TEST_CASE(EdgeScopeMarksTheSilhouetteIndependentOfTheLengthOfRocks, ShadowsFixture)
{
    // The edge of the nature of the map takes the shadow (EDGE_MARK) whether a rock casts longer or not
    BOOST_TEST(!shadows.isEdgeScopeActive());
    {
        const cs::RockScope rock(shadows);
        BOOST_TEST(!shadows.isEdgeScopeActive());
    }
    {
        const cs::EdgeScope edge(shadows);
        BOOST_TEST(shadows.isEdgeScopeActive());
        {
            const cs::EdgeScope nested(shadows);
            BOOST_TEST(shadows.isEdgeScopeActive());
        }
        BOOST_TEST(shadows.isEdgeScopeActive());
    }
    BOOST_TEST(!shadows.isEdgeScopeActive());
}

BOOST_AUTO_TEST_CASE(EachRendererKeepsItsOwnScopesAndReleasesWithoutAContext)
{
    cs::Renderer shadows, other;
    {
        const cs::EdgeScope edge(shadows);
        BOOST_TEST(shadows.isEdgeScopeActive());
        BOOST_TEST(!other.isEdgeScopeActive());
    }
    BOOST_TEST(!shadows.isEdgeScopeActive());
    // Without a GL context its objects are only forgotten; nothing collected, no shadow on the objects
    shadows.release();
    BOOST_TEST(!shadows.isActive());
    BOOST_TEST(shadows.getReceivedTexture() == 0u);
    BOOST_TEST(shadows.getEffectCover() == nullptr);
    BOOST_TEST(shadows.getStats().casters == 0u);
}

BOOST_AUTO_TEST_CASE(CompositeTellsTheEdgeOfNatureFromTheShadowOfShips)
{
    namespace glsl = graphicsMod::glsl;
    const glslTest::Interface composite = glslTest::parse(glsl::Source("light/CastShadow.composite.frag.glsl").text());
    const double mark = composite.constants.at("EDGE_MARK_FROM");
    // The mark is above every darkness of a pad (blue channel, at most HULL_PAD_DARKNESS) and below its own value in
    // the buffer
    BOOST_TEST(mark > cs::HULL_PAD_DARKNESS);
    BOOST_TEST(mark < cs::EDGE_MARK / 255.0);
    BOOST_TEST(composite.constants.at("EDGE_NEAR_GROUND") < composite.constants.at("EDGE_FAR_GROUND"));
    BOOST_TEST(composite.constants.at("EDGE_FAR_GROUND") < 1.0);
}

BOOST_AUTO_TEST_CASE(ShadowOfLowDecorationLongerBySwitchOnlyAndNotOfTallOnes)
{
    namespace reg = graphicsMod::reg;
    BOOST_TEST(reg::entry(reg::Key::cast_shadow_deco_length).defaultValue == 232);
    const int before = reg::value(reg::Key::cast_shadow_deco_length);
    // At 100 %: no change for any height
    reg::set(reg::Key::cast_shadow_deco_length, 100);
    BOOST_TEST(cs::getDecoLength() == 1.f);
    BOOST_TEST(cs::getDecoBoost(0.f) == 1.f);
    reg::set(reg::Key::cast_shadow_deco_length, 300);
    BOOST_TEST(cs::getDecoLength() == 3.f);
    // Full at height 0, half at half the limit, none from the limit on
    BOOST_TEST(cs::getDecoBoost(0.f) == 3.f);
    BOOST_TEST(cs::getDecoBoost(20.f) == 2.f);
    BOOST_TEST(cs::getDecoBoost(40.f) == 1.f);
    BOOST_TEST(cs::getDecoBoost(98.f) == 1.f);
    reg::set(reg::Key::cast_shadow_deco_length, before);
}

BOOST_AUTO_TEST_CASE(RocksOfTheDecorationCastAsGranite)
{
    // The rocks of the map (file 0xFFFF): the group 511, 504 and 552-555; not other decoration, not the mis?bobs
    constexpr unsigned mapFile = 0xFFFF;
    for(const unsigned id : {504u, 511u, 552u, 553u, 554u, 555u})
        BOOST_TEST(cs::isDecoRock(mapFile, id));
    for(const unsigned id : {500u, 502u, 503u, 510u, 512u, 551u, 556u})
        BOOST_TEST(!cs::isDecoRock(mapFile, id));
    BOOST_TEST(!cs::isDecoRock(0, 511));
}

BOOST_FIXTURE_TEST_CASE(ShadowOfBuildingsInPercentOfOthersAndOwnBlurInWorldPixels, ShadowsFixture)
{
    namespace reg = graphicsMod::reg;
    constexpr std::array<reg::Key, 3> keys = {reg::Key::cast_shadow_building_length,
                                              reg::Key::cast_shadow_building_strength,
                                              reg::Key::cast_shadow_building_soft};
    std::array<int, keys.size()> before{};
    std::transform(keys.begin(), keys.end(), before.begin(), [](reg::Key key) { return reg::value(key); });
    // By default longer, a little darker and softer than other objects
    for(const reg::Key key : keys)
        reg::set(key, reg::entry(key).defaultValue);
    BOOST_TEST(cs::getBuildingLength() == 1.5f);
    BOOST_TEST(cs::getBuildingStrength() == 1.02f);
    BOOST_TEST(cs::getBuildingBlurRadius() == 6.f);
    // At 100 % and without a radius of their own as other objects
    reg::set(reg::Key::cast_shadow_building_length, 100);
    reg::set(reg::Key::cast_shadow_building_strength, 100);
    reg::set(reg::Key::cast_shadow_building_soft, 0);
    BOOST_TEST(cs::getBuildingLength() == 1.f);
    BOOST_TEST(cs::getBuildingStrength() == 1.f);
    BOOST_TEST(cs::getBuildingBlurRadius() == 0.f);
    reg::set(reg::Key::cast_shadow_building_length, 175);
    reg::set(reg::Key::cast_shadow_building_strength, 130);
    reg::set(reg::Key::cast_shadow_building_soft, 12);
    BOOST_TEST(cs::getBuildingLength() == 1.75f);
    BOOST_TEST(cs::getBuildingStrength() == 1.3f);
    BOOST_TEST(cs::getBuildingBlurRadius() == 12.f);
    // Clamped to the range of the register
    reg::set(reg::Key::cast_shadow_building_length, 1000);
    reg::set(reg::Key::cast_shadow_building_strength, 0);
    reg::set(reg::Key::cast_shadow_building_soft, 99);
    BOOST_TEST(cs::getBuildingLength() == 4.f);
    BOOST_TEST(cs::getBuildingStrength() == 0.25f);
    BOOST_TEST(cs::getBuildingBlurRadius() == 32.f);
    // The softness at the foot: mostly soft by default, in percent of the blurred shadow, clamped
    const int footBefore = reg::value(reg::Key::cast_shadow_building_foot_soft_percent);
    BOOST_TEST(reg::entry(reg::Key::cast_shadow_building_foot_soft_percent).defaultValue == 85);
    reg::set(reg::Key::cast_shadow_building_foot_soft_percent, 60);
    BOOST_TEST(cs::getBuildingFootSoftness() == 0.6f);
    reg::set(reg::Key::cast_shadow_building_foot_soft_percent, 150);
    BOOST_TEST(cs::getBuildingFootSoftness() == 1.f);
    reg::set(reg::Key::cast_shadow_building_foot_soft_percent, footBefore);
    // The other objects: at 0 the blur radius of the stage, in world pixels once set; by default 5 world pixels
    // and mostly soft at the foot
    BOOST_TEST(reg::entry(reg::Key::cast_shadow_object_soft).defaultValue == 5);
    BOOST_TEST(reg::entry(reg::Key::cast_shadow_object_foot_soft_percent).defaultValue == 85);
    const int objectBefore = reg::value(reg::Key::cast_shadow_object_soft);
    const int objectFootBefore = reg::value(reg::Key::cast_shadow_object_foot_soft_percent);
    reg::set(reg::Key::cast_shadow_object_soft, 0);
    const cs::Params stage = cs::getParams(3, 0, 0, 4);
    BOOST_TEST(cs::getObjectBlurRadius(stage) == cs::BLUR_RADIUS * stage.softness);
    reg::set(reg::Key::cast_shadow_object_soft, 12);
    BOOST_TEST(cs::getObjectBlurRadius(stage) == 12.f);
    reg::set(reg::Key::cast_shadow_object_foot_soft_percent, 40);
    BOOST_TEST(cs::getObjectFootSoftness() == 0.4f);
    reg::set(reg::Key::cast_shadow_object_soft, objectBefore);
    reg::set(reg::Key::cast_shadow_object_foot_soft_percent, objectFootBefore);
    // Without the world look (tests) a building is drawn as in the original, the ground shade of its HD graphic too
    shadows.beginObjects(graphicsMod::frame::current());
    graphicsMod::spriteHook::Texture hd;
    hd.hd = true;
    hd.bakedShadow = true;
    hd.ground = 1;
    hd.groundShade = 2;
    hd.groundBody = 3;
    {
        const cs::Caster building(shadows, DrawPoint(10, 20), cs::Foot::Body);
        BOOST_TEST((shadows.onSprite(hd, 4, false) == cs::SpriteUse::Draw));
    }
    shadows.endObjects();
    BOOST_TEST(!shadows.isActive());
    for(size_t i = 0; i < keys.size(); ++i)
        reg::set(keys[i], before[i]);
}

BOOST_AUTO_TEST_CASE(CompositeReadsTheBufferOfTheBuildings)
{
    namespace glsl = graphicsMod::glsl;
    const glslTest::Interface composite = glslTest::parse(glsl::Source("light/CastShadow.composite.frag.glsl").text());
    BOOST_TEST(composite.getUniformNames()
                 == (std::set<std::string>{"uBuildingFootSoft", "uBuildingOn", "uBuildingSharp", "uBuildingSoft",
                                           "uFrame", "uGround", "uObjectFootSoft", "uPadEdge", "uReceived",
                                           "uReceivedOn", "uSharp", "uSoft", "uSoftOn", "uTexel"}),
               boost::test_tools::per_element());
    BOOST_TEST(composite.uniforms.at("uBuildingSoft").type == "sampler2D");
    BOOST_TEST(composite.uniforms.at("uReceived").type == "sampler2D");
}

BOOST_FIXTURE_TEST_CASE(ObjectsTakeOnTheShadowOfOthersOnlyBySwitch, ShadowsFixture)
{
    namespace reg = graphicsMod::reg;
    const int before = reg::value(reg::Key::cast_shadow_receive);
    BOOST_TEST(reg::entry(reg::Key::cast_shadow_receive).defaultValue == 0);
    reg::set(reg::Key::cast_shadow_receive, 0);
    BOOST_TEST(cs::getReceiveRamp() == 0.f);
    reg::set(reg::Key::cast_shadow_receive, 16);
    BOOST_TEST(cs::getReceiveRamp() == 16.f);
    reg::set(reg::Key::cast_shadow_receive, 99);
    BOOST_TEST(cs::getReceiveRamp() == 64.f);
    // Without the world look (tests) nothing is collected and there is no shadow on the objects
    shadows.beginObjects(graphicsMod::frame::current());
    BOOST_TEST(!shadows.isActive());
    // and the effects draw into nothing else
    BOOST_TEST(shadows.getEffectCover() == nullptr);
    shadows.endObjects();
    BOOST_TEST(shadows.getReceivedTexture() == 0u);
    reg::set(reg::Key::cast_shadow_receive, before);
}

BOOST_AUTO_TEST_CASE(ShadowOfOthersOnAPointByTheHeightOfTheCaster)
{
    constexpr float lengthPerHeight = 1.5f, margin = 4.f, ramp = 16.f;
    constexpr float height = 20.f;
    const float own = height * lengthPerHeight;
    // Its own silhouette lands where its sun ray meets the ground with its own length: no shadow, also a little higher
    BOOST_TEST(cs::getReceivedShare(own, height, lengthPerHeight, margin, ramp) == 0.f);
    BOOST_TEST(cs::getReceivedShare(own + margin, height, lengthPerHeight, margin, ramp) == 0.f);
    // A caster rising the ramp above it: full shadow, in between a share growing with its height
    BOOST_TEST(cs::getReceivedShare(own + margin + ramp * lengthPerHeight, height, lengthPerHeight, margin, ramp)
               == 1.f);
    BOOST_TEST(cs::getReceivedShare(own + 1000.f, height, lengthPerHeight, margin, ramp) == 1.f);
    float last = 0.f;
    for(int step = 1; step <= 4; ++step)
    {
        const float share =
          cs::getReceivedShare(own + margin + static_cast<float>(step) * 5.f, height, lengthPerHeight, margin, ramp);
        BOOST_TEST(share > last);
        last = share;
    }
    // The higher the point, the higher the caster has to rise
    BOOST_TEST(cs::getReceivedShare(own + 20.f, 2.f * height, lengthPerHeight, margin, ramp) == 0.f);
    // No caster at the place (length 0): no shadow
    BOOST_TEST(cs::getReceivedShare(0.f, 0.f, lengthPerHeight, margin, ramp) == 0.f);
}

BOOST_FIXTURE_TEST_CASE(SpritesOnTheFacadeTakeOnTheShadowAsItsWall, ShadowsFixture)
{
    // A building with the foot line of its body at row 100 casting 1.5 times as long as the others, a sprite on its
    // facade (a donkey in its stall) drawn at row 60 with its own foot at row 90, behind that line
    constexpr float sunY = 0.45f, lengthPerHeight = 1.f, buildingLength = 1.5f, margin = 4.f, ramp = 16.f;
    constexpr float line = 100.f, ownFoot = 90.f, row = 60.f;
    // Length of the shadow of the point of the building whose sun ray meets the ground at this row
    const auto buildingEndingAt = [&](float landsY) { return line - landsY; };
    const auto share = [&](float foot, float length) {
        const float height = foot - row;
        const float lands = foot - sunY * length * height;
        return cs::getReceivedShare(buildingEndingAt(lands) / sunY, height, length, margin, ramp);
    };
    // On its own foot it lies in the shadow its own building casts behind its walls
    BOOST_TEST(share(ownFoot, lengthPerHeight) > 0.5f);
    // On the foot line of the building, with its length, it takes on what the wall there takes on: nothing of its own
    BOOST_TEST(cs::getFacadeFoot(ownFoot, line) == line);
    BOOST_TEST(share(cs::getFacadeFoot(ownFoot, line), buildingLength) == 0.f);
    // A sprite in front of the line (a pig in the yard) keeps its foot
    BOOST_TEST(cs::getFacadeFoot(line + 10.f, line) == line + 10.f);
    // Without cast shadows the scope changes nothing
    shadows.beginObjects(graphicsMod::frame::current());
    glSmartBitmap image;
    {
        const cs::FacadeScope facade(shadows, image, DrawPoint(10, 20));
        const graphicsMod::spriteHook::Texture plain;
        BOOST_TEST((shadows.onSprite(plain, 4, false) == cs::SpriteUse::Draw));
    }
    shadows.endObjects();
}

BOOST_AUTO_TEST_CASE(ShadersOfTheShadowOnTheObjects)
{
    namespace glsl = graphicsMod::glsl;
    // The silhouettes into the height buffer: the uniforms drawHeights sets
    const glslTest::Interface heightVertex = glslTest::parse(glsl::Source("light/CastShadow.height.vert.glsl").text());
    const glslTest::Interface height = glslTest::parse(glsl::Source("light/CastShadow.height.frag.glsl").text());
    BOOST_TEST(glslTest::getLinkErrors(heightVertex, height).empty(), boost::test_tools::per_element());
    // The ground mask of an HD graphic: its ground parts cast nothing
    BOOST_TEST(height.getUniformNames() == (std::set<std::string>{"uAlphaMin", "uGround", "uGroundOn", "uTex"}),
               boost::test_tools::per_element());
    // The visible sprites: the uniforms drawReceived sets, the casters read from the height buffer only
    const glslTest::Interface vertex = glslTest::parse(glsl::Source("light/CastShadow.receive.vert.glsl").text());
    const glslTest::Interface receive = glslTest::parse(glsl::Source("light/CastShadow.receive.frag.glsl").text());
    BOOST_TEST(glslTest::getLinkErrors(vertex, receive).empty(), boost::test_tools::per_element());
    BOOST_TEST(receive.getUniformNames()
                 == (std::set<std::string>{"uAlphaMin", "uDarknessScale", "uHeight", "uHeightScale", "uMargin", "uRamp",
                                           "uTex"}),
               boost::test_tools::per_element());
}

BOOST_FIXTURE_TEST_CASE(FramesOfABlendCastWithoutAJump, ShadowsFixture)
{
    // The frame below casts the whole, the one coming in nothing at first
    BOOST_TEST(cs::getBlendCast(1.f) == 1.f);
    BOOST_TEST(cs::getBlendCast(0.f) == 0.f);
    // Where the frames swap, both cast the whole: the shadow is the same before and after the swap
    BOOST_TEST(cs::getBlendCast(0.5f) == 1.f);
    BOOST_TEST(cs::getBlendCast(0.25f) == 0.5f);
    // Without cast shadows a frame of a blend puts no cover into them
    shadows.beginObjects(graphicsMod::frame::current());
    {
        const cs::BlendScope blend(shadows, 0.25f);
        BOOST_TEST(!shadows.isBlending());
    }
    shadows.endObjects();
}

BOOST_AUTO_TEST_CASE(FramesOfABlendRiseOverTheObjectsWithoutAJump)
{
    // A leaf of a tree casting 60 world pixels long onto a wall whose own sun ray lands there with 30
    constexpr float lengthPerHeight = 1.5f, margin = 4.f, ramp = 16.f, height = 20.f, leaf = 60.f;
    const auto onTheWall = [&](float share) {
        return cs::getReceivedShare(cs::getBlendLength(leaf, share), height, lengthPerHeight, margin, ramp);
    };
    // The frame below casts its whole length, the wall lies in its shadow
    BOOST_TEST(cs::getBlendLength(leaf, 1.f) == leaf);
    BOOST_TEST(onTheWall(1.f) == 1.f);
    // Where the frames change, the frame leaving and the one coming in rise over nothing: no jump on the wall
    BOOST_TEST(cs::getBlendLength(leaf, 0.f) == 0.f);
    BOOST_TEST(onTheWall(0.f) == 0.f);
    BOOST_TEST(onTheWall(0.01f) == 0.f);
    // Where the frames swap, both cast their whole length: the same before and after the swap
    BOOST_TEST(onTheWall(0.5f) == 1.f);
    float last = 0.f;
    for(const float share : {0.2f, 0.3f, 0.4f, 0.5f})
    {
        const float now = onTheWall(share);
        BOOST_TEST(now >= last);
        last = now;
    }
}

BOOST_AUTO_TEST_CASE(LowerEdgesOfABodyWithoutItsGround)
{
    // A wall (columns 0-1, rows 0-5) behind a yard (columns 0-3, rows 6-7), the origin in row 8 below the yard
    constexpr unsigned width = 5, height = 8;
    constexpr int originY = 8;
    const auto isWall = [](unsigned x, unsigned y) { return x < 2 && y < 6; };
    const auto isYard = [](unsigned x, unsigned y) { return x < 4 && y >= 6; };
    const std::vector<int> all =
      cs::getLowerEdges(width, height, originY, [&](unsigned x, unsigned y) { return isWall(x, y) || isYard(x, y); });
    BOOST_TEST(all == (std::vector<int>{0, 0, 0, 0, cs::NO_EDGE}), boost::test_tools::per_element());
    // Without the yard the wall stands on its own lower edge, the columns of the yard alone have none
    const std::vector<int> walls = cs::getLowerEdges(width, height, originY, isWall);
    BOOST_TEST(walls == (std::vector<int>{2, 2, cs::NO_EDGE, cs::NO_EDGE, cs::NO_EDGE}),
               boost::test_tools::per_element());
}

BOOST_AUTO_TEST_SUITE_END()
