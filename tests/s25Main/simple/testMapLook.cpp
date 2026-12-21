// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "GlslInterface.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/farview/FarViewGame.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewReachPulse.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include "graphicsMod/maplook/MapLook.h"
#include "gameTypes/GO_Type.h"
#include "gameData/GuiConsts.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace farView = graphicsMod::farView;
namespace frame = graphicsMod::frame;
namespace mapLook = graphicsMod::mapLook;
namespace reg = graphicsMod::reg;

namespace {
/// Screens the far view is compared on: the reference, full HD, the screen of a handheld and a very small one
constexpr std::array<float, 2> SCREEN_4K = {3840.f, 2160.f};
constexpr std::array<float, 2> SCREEN_FULL_HD = {1920.f, 1080.f};
constexpr std::array<float, 2> SCREEN_HANDHELD = {1280.f, 800.f};
constexpr std::array<float, 2> SCREEN_TINY = {800.f, 480.f};
constexpr std::array<std::array<float, 2>, 4> SCREENS = {SCREEN_4K, SCREEN_FULL_HD, SCREEN_HANDHELD, SCREEN_TINY};
/// Stage of the light of the roads by default
const unsigned ROADS = static_cast<unsigned>(reg::entry(reg::Key::map_look_roads).defaultValue);
/// Zoom of the wheel per step of a slow zoom and the largest change of a share per step without a visible jump
constexpr float ZOOM_STEP = 1.01f;
constexpr float MAX_SHARE_STEP = 0.05f;

float areaOf(const std::array<float, 2>& screen)
{
    return screen[0] * screen[1];
}

frame::FarViewRange defaultRangeOn(const std::array<float, 2>& screen)
{
    return frame::getFarViewRange(1.f, areaOf(screen),
                                  frame::getFarViewExponent(reg::entry(reg::Key::map_look_exponent).defaultValue),
                                  frame::getFarViewOnset(reg::entry(reg::Key::map_look_onset).defaultValue));
}

/// Largest change of the share between two zooms a step of ZOOM_STEP apart, from far in to below the smallest zoom
float getLargestShareStep(const frame::FarViewRange& range)
{
    float largest = 0.f;
    float before = frame::getFarViewShare(4.f, range);
    for(float zoom = 4.f / ZOOM_STEP; zoom >= 0.25f; zoom /= ZOOM_STEP)
    {
        const float share = frame::getFarViewShare(zoom, range);
        BOOST_TEST(share >= before);
        largest = std::max(largest, share - before);
        before = share;
    }
    return largest;
}

/// Every switch of the register on its default for each test; the views of the far view off: the map look follows the
/// zoom as it does in the interface of the original (the views take it over). The new interface the views need
/// is chosen.
struct SwitchDefaults
{
    SwitchDefaults()
    {
        reg::resetToDefaults();
        reg::set(reg::Key::ui_theme, 1);
        reg::set(reg::Key::far_view, 0);
    }
    ~SwitchDefaults() { reg::resetToDefaults(); }
};

/// Frame context of a view on a screen at zoom with the look shown
frame::FrameContext contextAt(float zoom, const std::array<float, 2>& screen = SCREEN_4K)
{
    frame::FrameContext context;
    context.lookOn = true;
    context.lookLoaded = true;
    context.world.zoom = zoom;
    context.world.screenArea = areaOf(screen);
    return context;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(MapLookSuite, SwitchDefaults)

BOOST_AUTO_TEST_CASE(StartFollowsTheAreaOfTheScreenByTheExponent)
{
    // The reference screen starts at FAR_VIEW_START_ZOOM, also without a view
    BOOST_TEST(defaultRangeOn(SCREEN_4K).start == frame::FAR_VIEW_START_ZOOM, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(frame::getFarViewRange(1.f, 0.f, 0.35f, 1.f).start == frame::FAR_VIEW_START_ZOOM);
    // A smaller screen shows less of the map at the same zoom: it starts further out, by default on a handheld at
    // about half the zoom of the reference
    const float handheld = defaultRangeOn(SCREEN_HANDHELD).start;
    BOOST_TEST(handheld > 0.68f);
    BOOST_TEST(handheld < 0.75f);
    BOOST_TEST(defaultRangeOn(SCREEN_FULL_HD).start < defaultRangeOn(SCREEN_4K).start);
    BOOST_TEST(defaultRangeOn(SCREEN_FULL_HD).start > handheld);
    // Exponent 0.5 starts where the same part of the map is shown (a quarter of the area at half the zoom), 0 at the
    // same zoom on every screen
    BOOST_TEST(frame::getFarViewRange(1.f, areaOf(SCREEN_FULL_HD), 0.5f, 1.f).start == frame::FAR_VIEW_START_ZOOM / 2.f,
               boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(frame::getFarViewRange(1.f, areaOf(SCREEN_HANDHELD), 0.f, 1.f).start == frame::FAR_VIEW_START_ZOOM);
    BOOST_TEST(frame::getFarViewExponent(10) == 0.5f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(frame::getFarViewExponent(0) == 0.f);
    // A high DPI screen draws more screen pixels per pixel of the view: it starts further out
    BOOST_TEST(frame::getFarViewRange(2.f, areaOf(SCREEN_4K), 0.35f, 1.f).start == frame::FAR_VIEW_START_ZOOM / 2.f,
               boost::test_tools::tolerance(1e-6f));
}

BOOST_AUTO_TEST_CASE(FullShortlyBeforeTheSmallestZoom)
{
    // On every screen where it starts far enough in, full a little before the smallest zoom of the game
    for(const auto& screen : {SCREEN_4K, SCREEN_FULL_HD, SCREEN_HANDHELD})
    {
        const frame::FarViewRange range = defaultRangeOn(screen);
        BOOST_TEST(range.full > ZOOM_FACTORS.front());
        BOOST_TEST(range.full < ZOOM_FACTORS[1]);
        BOOST_TEST(frame::getFarViewShare(ZOOM_FACTORS.front(), range) == 1.f);
    }
    // Where it would start near the smallest zoom, the range keeps its least width: full beyond the smallest zoom
    const frame::FarViewRange late = frame::getFarViewRange(1.f, areaOf(SCREEN_TINY), 0.5f, frame::getFarViewOnset(0));
    BOOST_TEST(late.start / late.full == frame::FAR_VIEW_MIN_RANGE, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(late.full < ZOOM_FACTORS.front());
}

BOOST_AUTO_TEST_CASE(OnsetMovesTheStart)
{
    BOOST_TEST(frame::getFarViewOnset(frame::FAR_VIEW_MIDDLE_ONSET_STAGE) == 1.f);
    const reg::Entry& onset = reg::entry(reg::Key::map_look_onset);
    for(int stage = onset.minValue + 1; stage <= onset.maxValue; stage++)
    {
        // Each higher stage starts earlier (further in), by the same factor
        BOOST_TEST(frame::getFarViewOnset(stage) > frame::getFarViewOnset(stage - 1));
        BOOST_TEST(frame::getFarViewOnset(stage) / frame::getFarViewOnset(stage - 1) == frame::FAR_VIEW_ONSET_STEP,
                   boost::test_tools::tolerance(1e-5f));
        BOOST_TEST(onset.isMenuStage(stage));
    }
    // The setting moves the start in the frame context, the full zoom stays
    reg::set(reg::Key::map_look, 2);
    const frame::FarViewRange normal = contextAt(1.f).farViewRange();
    reg::set(reg::Key::map_look_onset, frame::FAR_VIEW_MIDDLE_ONSET_STAGE + 1);
    BOOST_TEST(contextAt(1.f).farViewRange().start == normal.start * frame::FAR_VIEW_ONSET_STEP,
               boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(contextAt(1.f).farViewRange().full == normal.full);
    // And the exponent the start on a smaller screen
    const float handheld = contextAt(1.f, SCREEN_HANDHELD).farViewRange().start;
    reg::set(reg::Key::map_look_exponent, reg::entry(reg::Key::map_look_exponent).maxValue);
    BOOST_TEST(contextAt(1.f, SCREEN_HANDHELD).farViewRange().start < handheld);
}

BOOST_AUTO_TEST_CASE(ShareRisesSmoothlyFromStartToFull)
{
    frame::FarViewRange range;
    range.start = 1.f;
    range.full = 0.5f;
    BOOST_TEST(frame::getFarViewShare(1.5f, range) == 0.f);
    BOOST_TEST(frame::getFarViewShare(1.f, range) == 0.f);
    BOOST_TEST(frame::getFarViewShare(0.5f, range) == 1.f);
    BOOST_TEST(frame::getFarViewShare(0.4f, range) == 1.f);
    // Half in the middle of the logarithms of the zooms
    BOOST_TEST(frame::getFarViewShare(std::sqrt(0.5f), range) == 0.5f, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(getLargestShareStep(range) < MAX_SHARE_STEP);
}

BOOST_AUTO_TEST_CASE(NeverAJumpAtAnySettingOnAnyScreen)
{
    // Every onset and exponent of the menu on every screen: the colours and the glow rise smoothly, also where the
    // start would lie at or below the smallest zoom (a start at the full zoom switched at once before)
    const reg::Entry& onset = reg::entry(reg::Key::map_look_onset);
    const reg::Entry& exponent = reg::entry(reg::Key::map_look_exponent);
    for(const auto& screen : SCREENS)
    {
        for(int o = onset.minValue; o <= onset.maxValue; o++)
        {
            for(int e = exponent.minValue; e <= exponent.maxValue; e++)
            {
                const frame::FarViewRange range =
                  frame::getFarViewRange(1.f, areaOf(screen), frame::getFarViewExponent(e), frame::getFarViewOnset(o));
                BOOST_TEST(range.start >= range.full * frame::FAR_VIEW_MIN_RANGE * 0.999f);
                BOOST_TEST(getLargestShareStep(range) < MAX_SHARE_STEP);
                BOOST_TEST(getLargestShareStep(frame::getFarViewGlowRange(range)) < MAX_SHARE_STEP);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(OffByDefault)
{
    const frame::FrameContext context = contextAt(0.5f);
    BOOST_TEST(context.farViewStage() == 0u);
    BOOST_TEST(context.farViewShare() == 0.f);
    BOOST_TEST(context.farViewKeep() == 1.f);
    BOOST_TEST(!mapLook::isGlowing(context));
    BOOST_TEST(!mapLook::isColouring(context));
    // The far zoom simplification stays as without the map look: by default both of its levels are left out far out
    BOOST_TEST(context.farZoomKeep(1) == 0.f);
    BOOST_TEST(context.farZoomKeep(2) == 0.f);
}

BOOST_AUTO_TEST_CASE(FarZoomSimplificationIsStrongByDefault)
{
    BOOST_TEST(reg::entry(reg::Key::far_zoom_lod).defaultValue == reg::entry(reg::Key::far_zoom_lod).maxValue);
    BOOST_TEST((reg::entry(reg::Key::far_zoom_lod).status == reg::Status::Accepted));
    // Near nothing is simplified, far out the features of both levels are left out, smoothly in between
    for(const unsigned level : {1u, 2u})
    {
        BOOST_TEST(contextAt(frame::FAR_ZOOM_FADE).farZoomKeep(level) == 1.f);
        BOOST_TEST(contextAt(frame::FAR_ZOOM_GONE).farZoomKeep(level) == 0.f);
        const float between = contextAt((frame::FAR_ZOOM_FADE + frame::FAR_ZOOM_GONE) / 2.f).farZoomKeep(level);
        BOOST_TEST(between > 0.f);
        BOOST_TEST(between < 1.f);
    }
    // The subtle stage keeps the features of the second level, off keeps all of them
    reg::set(reg::Key::far_zoom_lod, 1);
    BOOST_TEST(contextAt(0.5f).farZoomKeep(1) == 0.f);
    BOOST_TEST(contextAt(0.5f).farZoomKeep(2) == 1.f);
    reg::set(reg::Key::far_zoom_lod, 0);
    BOOST_TEST(contextAt(0.5f).farZoomKeep(1) == 1.f);
    BOOST_TEST(contextAt(0.5f).farZoomKeep(2) == 1.f);
}

BOOST_AUTO_TEST_CASE(WithTheViewsTheZoomStartsNoLookButAViewTakesTheWholeMap)
{
    reg::set(reg::Key::far_view, 1);
    reg::set(reg::Key::map_look, 3);
    // No view chosen, far_zoom_shadows at its default: far out the cast shadows stay on the ground only
    BOOST_TEST((contextAt(0.5f).farZoomShadows() == frame::FarZoomShadows::GroundOnly));
    BOOST_TEST(contextAt(0.5f).farViewStage() == 1u);
    // far_zoom_shadows 0: the map is as it is with all effects at every zoom
    reg::set(reg::Key::far_zoom_shadows, 0);
    BOOST_TEST(contextAt(0.5f).farViewStage() == 0u);
    BOOST_TEST(contextAt(0.5f).farViewShare() == 0.f);
    BOOST_TEST((contextAt(0.5f).farZoomShadows() == frame::FarZoomShadows::All));
    // far_zoom_shadows above 0: far out the map keeps its colours and glows nowhere, only the effects are left out
    // over the zooms of the far zoom simplification (stage 1): nothing changes from FAR_ZOOM_FADE in
    reg::set(reg::Key::far_zoom_shadows, 2);
    BOOST_TEST((contextAt(0.5f).farZoomShadows() == frame::FarZoomShadows::CastShadows));
    reg::set(reg::Key::far_zoom_shadows, 3);
    BOOST_TEST((contextAt(0.5f).farZoomShadows() == frame::FarZoomShadows::GroundOnly));
    reg::set(reg::Key::far_zoom_shadows, 1);
    BOOST_TEST((contextAt(0.5f).farZoomShadows() == frame::FarZoomShadows::None));
    BOOST_TEST(contextAt(0.5f).farViewStage() == 1u);
    BOOST_TEST(contextAt(0.5f).farViewShare() == 1.f);
    BOOST_TEST(contextAt(0.5f).farViewGlowShare() == 0.f);
    BOOST_TEST(!mapLook::isGlowing(contextAt(0.5f)));
    BOOST_TEST(!mapLook::isColouring(contextAt(0.5f)));
    for(const float zoom : {frame::FAR_ZOOM_FADE, 1.f, 3.f})
        BOOST_TEST(contextAt(zoom).farViewShare() == 0.f);
    BOOST_TEST(contextAt(0.7f).farViewShare() > 0.f);
    BOOST_TEST(contextAt(0.7f).farViewShare() < 1.f);
    // The features follow far_zoom_lod as without the far view
    BOOST_TEST(contextAt(0.5f).farZoomKeep(2) == 0.f);
    reg::set(reg::Key::far_zoom_lod, 0);
    BOOST_TEST(contextAt(0.5f).farZoomKeep(1) == 1.f);
    reg::set(reg::Key::far_zoom_lod, 2);
    // The map look off: the effects stay at every zoom
    reg::set(reg::Key::map_look, 0);
    BOOST_TEST(contextAt(0.5f).farViewStage() == 0u);
    BOOST_TEST(contextAt(0.5f).farViewShare() == 0.f);
    BOOST_TEST((contextAt(0.5f).farZoomShadows() == frame::FarZoomShadows::All));
    reg::set(reg::Key::map_look, 3);
    // A view takes the whole map at every zoom
    reg::set(reg::Key::far_view_sites, 1);
    reg::set(reg::Key::far_view_mode, 2);
    BOOST_TEST((contextAt(0.5f).farZoomShadows() == frame::FarZoomShadows::All));
    for(const float zoom : {0.5f, 1.f, 3.f})
    {
        BOOST_TEST(contextAt(zoom).farViewShare() == 1.f);
        BOOST_TEST(contextAt(zoom).farViewGlowShare() == 1.f);
        BOOST_TEST(mapLook::isGlowing(contextAt(zoom)));
    }
}

BOOST_AUTO_TEST_CASE(StagesOfTheMapLook)
{
    reg::set(reg::Key::map_look, 1);
    BOOST_TEST(contextAt(2.f).farViewShare() == 0.f);
    BOOST_TEST(contextAt(0.5f).farViewShare() == 1.f);
    // Every level of the far zoom simplification follows the far view
    BOOST_TEST(contextAt(0.5f).farZoomKeep(1) == 0.f);
    BOOST_TEST(contextAt(0.5f).farZoomKeep(2) == 0.f);
    BOOST_TEST(contextAt(0.8f).farZoomKeep(2) == contextAt(0.8f).farViewKeep());
    // Stage 1 leaves out the features only, the map starts with stage 2
    BOOST_TEST(!mapLook::isColouring(contextAt(1.f)));
    BOOST_TEST(!mapLook::isGlowing(contextAt(1.f)));
    reg::set(reg::Key::map_look, 2);
    BOOST_TEST(mapLook::isColouring(contextAt(1.f)));
    BOOST_TEST(!mapLook::isColouring(contextAt(2.f)));
}

BOOST_AUTO_TEST_CASE(GlowSetsInFurtherIn)
{
    reg::set(reg::Key::map_look, 3);
    const frame::FarViewRange range = contextAt(1.f).farViewRange();
    const float glowOnly = range.start * std::sqrt(frame::FAR_VIEW_GLOW_LEAD);
    BOOST_TEST(contextAt(range.start * frame::FAR_VIEW_GLOW_LEAD).farViewGlowShare() == 0.f);
    BOOST_TEST(contextAt(glowOnly).farViewShare() == 0.f);
    BOOST_TEST(contextAt(glowOnly).farViewGlowShare() > 0.f);
    BOOST_TEST(mapLook::isGlowing(contextAt(glowOnly)));
    BOOST_TEST(!mapLook::isColouring(contextAt(glowOnly)));
    BOOST_TEST(contextAt(range.full * frame::FAR_VIEW_GLOW_LEAD).farViewGlowShare() == 1.f);
    BOOST_TEST(contextAt(range.full * frame::FAR_VIEW_GLOW_LEAD).farViewShare() < 1.f);
    // Never less glow than colour on every screen, the glow full at the smallest zoom where the map look starts far
    // enough in
    for(const auto& screen : SCREENS)
    {
        for(float zoom = 3.f; zoom >= 0.4f; zoom /= ZOOM_STEP)
            BOOST_TEST(contextAt(zoom, screen).farViewGlowShare() >= contextAt(zoom, screen).farViewShare());
    }
    for(const auto& screen : {SCREEN_4K, SCREEN_FULL_HD, SCREEN_HANDHELD})
        BOOST_TEST(contextAt(ZOOM_FACTORS.front(), screen).farViewGlowShare() == 1.f);
    // The glow alone changes no colour
    const mapLook::Params glowOnlyParams = mapLook::getParams(3, ROADS, 0.f, 1.f);
    BOOST_TEST(glowOnlyParams.colour == 1.f);
    BOOST_TEST(glowOnlyParams.contrast == 1.f);
    BOOST_TEST(glowOnlyParams.roadGlow == 0.f);
    BOOST_TEST(glowOnlyParams.glow == mapLook::getParams(3, ROADS).glow);
}

BOOST_AUTO_TEST_CASE(LightsOfStonesAndFlags)
{
    reg::set(reg::Key::map_look, 3);
    const frame::FrameContext context = contextAt(0.5f);
    mapLook::beginObjects(context, DrawPoint(0, 0));
    mapLook::addStone(context, 10.f, 20.f, 0.f, 0.f, 0xFF0079DB);
    mapLook::addStone(context, 38.f, 20.f, 14.f, -7.f, 0xFF0079DB);
    mapLook::addFlag(context, 30.f, 40.f, 0xFFD70000);
    BOOST_TEST_REQUIRE(mapLook::getLights().size() == 3u);
    BOOST_TEST(mapLook::getLights()[0].radius == mapLook::STONE_RADIUS);
    BOOST_TEST(mapLook::getLights()[0].color == 0xFF0079DBu);
    // A stone on a node is a point, one between two nodes a line from one to the other
    BOOST_TEST(mapLook::getLights()[0].dx == 0.f);
    BOOST_TEST(mapLook::getLights()[0].dy == 0.f);
    BOOST_TEST(mapLook::getLights()[1].dx == 14.f);
    BOOST_TEST(mapLook::getLights()[1].dy == -7.f);
    BOOST_TEST(mapLook::getLights()[1].strength == mapLook::getLights()[0].strength);
    // The stones make the bands of the borders, the flags do not
    BOOST_TEST(mapLook::getLights()[0].isBorder);
    BOOST_TEST(mapLook::getLights()[1].isBorder);
    BOOST_TEST(!mapLook::getLights()[2].isBorder);
    // The light of a flag sits on its banner, right of the pole and above its foot, and is weaker
    BOOST_TEST(mapLook::getLights()[2].x > 30.f);
    BOOST_TEST(mapLook::getLights()[2].y < 40.f - mapLook::FLAG_RADIUS);
    BOOST_TEST(mapLook::getLights()[2].dx == 0.f);
    BOOST_TEST(mapLook::getLights()[2].strength < mapLook::getLights()[0].strength);
    // The band of a border is narrow: less than a node wide
    BOOST_TEST(2.f * mapLook::STONE_RADIUS < 56.f);
    // The next frame starts without them; near nothing is collected
    const frame::FrameContext near = contextAt(2.f);
    mapLook::beginObjects(near, DrawPoint(0, 0));
    mapLook::addStone(near, 10.f, 20.f, 0.f, 0.f, 0xFF0079DB);
    BOOST_TEST(mapLook::getLights().empty());
}

BOOST_AUTO_TEST_CASE(BordersAreSmoothWithTheMapLook)
{
    BOOST_TEST(reg::entry(reg::Key::map_look_border_smooth).defaultValue == 1);
    BOOST_TEST(reg::entry(reg::Key::map_look_border_smooth).dependsOn == std::string("map_look"));
}

BOOST_AUTO_TEST_CASE(RoadsAreSmoothWithTheMapLook)
{
    BOOST_TEST(reg::entry(reg::Key::map_look_roads_smooth).defaultValue == 1);
    BOOST_TEST(reg::entry(reg::Key::map_look_roads_smooth).dependsOn == std::string("map_look"));
}

BOOST_AUTO_TEST_CASE(RoadsAreCollectedOnlyWithTheColours)
{
    reg::set(reg::Key::map_look, 3);
    const frame::FrameContext far = contextAt(0.5f);
    BOOST_TEST_REQUIRE(mapLook::beginRoads(far));
    mapLook::addRoad(0.f, 0.f, 56.f, 0.f, 1.f);
    mapLook::addRoad(56.f, 0.f, 84.f, 28.f, 0.35f);
    BOOST_TEST(mapLook::getNumRoads() == 2u);
    // The mask pass draws them again: the roads of the image stay
    frame::FrameContext mask = far;
    mask.lookDrawing = true;
    mask.maskActive = true;
    BOOST_TEST(!mapLook::beginRoads(mask));
    BOOST_TEST(mapLook::getNumRoads() == 2u);
    // Near (or with the glow only) none are collected
    BOOST_TEST(!mapLook::beginRoads(contextAt(frame::FAR_VIEW_START_ZOOM * 1.1f)));
    BOOST_TEST(mapLook::getNumRoads() == 0u);
    // The light of the roads keeps its width in world pixels near, far out at least its width on the screen
    BOOST_TEST(mapLook::getRoadLightRadius(2.f, ROADS) == mapLook::ROAD_LIGHT_RADIUS);
    BOOST_TEST(mapLook::getRoadLightRadius(0.25f, ROADS) * 0.25f == mapLook::getRoadLight(ROADS).screenRadius);
    BOOST_TEST(mapLook::getRoadLightRadius(0.25f, ROADS) > mapLook::getRoadLightRadius(0.5f, ROADS));
    // Sprites outside of a frame of the far view are not kept
    mapLook::beginObjects(contextAt(2.f), DrawPoint(0, 0));
    const std::array<float, 8> quad = {0.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f, 0.f};
    frame::SpriteArrays arrays;
    arrays.vertices = quad.data();
    arrays.texCoords = quad.data();
    mapLook::addSprite(1u, 4, 0.f, &arrays);
    BOOST_TEST(mapLook::getNumSprites() == 0u);
}

BOOST_AUTO_TEST_CASE(ObjectsAreKeptWithTheirLayersAtEveryStageOfTheFarView)
{
    const std::array<float, 8> quad = {0.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f, 0.f};
    frame::SpriteArrays arrays;
    arrays.vertices = quad.data();
    arrays.texCoords = quad.data();
    // Also where only the features fade out: the look keeps treating buildings, flags and figures as such
    reg::set(reg::Key::map_look, 1);
    mapLook::beginObjects(contextAt(0.5f), DrawPoint(0, 0));
    {
        const captureMask::ScopedLayer building(captureMask::Layer::Building);
        mapLook::addSprite(1u, 4, 0.f, &arrays);
    }
    {
        const captureMask::ScopedLayer figure(captureMask::Layer::Figure);
        mapLook::addSprite(2u, 4, 0.f, &arrays);
    }
    {
        // Trees and nature grow paler with the ground
        const captureMask::ScopedLayer tree(captureMask::Layer::Tree);
        mapLook::addSprite(3u, 4, 0.f, &arrays);
    }
    BOOST_TEST(mapLook::getNumSprites() == 2u);
    // Without the far view none are kept
    reg::set(reg::Key::map_look, 0);
    mapLook::beginObjects(contextAt(0.5f), DrawPoint(0, 0));
    {
        const captureMask::ScopedLayer building(captureMask::Layer::Building);
        mapLook::addSprite(1u, 4, 0.f, &arrays);
    }
    BOOST_TEST(mapLook::getNumSprites() == 0u);
}

BOOST_AUTO_TEST_CASE(TheCoversOfACrossfadeAddUpAndBringTheColoursInEvenly)
{
    constexpr unsigned STEPS = 1000;
    constexpr float TOLERANCE = 1e-4f;
    constexpr float STEEPEST = mapLook::KEPT_GAIN * mapLook::KEPT_FROM / 0.1f;
    const auto getKept = [](const float cover) {
        return std::clamp((cover - mapLook::KEPT_FROM) * mapLook::KEPT_GAIN, 0.f, 1.f);
    };
    float before = 0.f;
    for(unsigned i = 0; i <= STEPS; i++)
    {
        const float share = static_cast<float>(i) / static_cast<float>(STEPS);
        const float cover = mapLook::getFadeCover(share);
        // Where both frames have leaves they cover as one sprite
        BOOST_TEST_REQUIRE(std::abs(cover + mapLook::getFadeCover(1.f - share) - 1.f) < TOLERANCE, share);
        // Where only one has some, its colours follow its share
        BOOST_TEST_REQUIRE(std::abs(getKept(cover) - share) <= 0.1f + TOLERANCE, share);
        BOOST_TEST_REQUIRE(getKept(cover) >= before, share);
        // (no jump: not even where the cover runs through its steep first and last tenth)
        BOOST_TEST_REQUIRE(getKept(cover) - before < (STEEPEST / static_cast<float>(STEPS)) + TOLERANCE, share);
        before = getKept(cover);
    }
    BOOST_TEST(mapLook::getFadeCover(0.f) == 0.f);
    BOOST_TEST(mapLook::getFadeCover(1.f) == 1.f);
}

BOOST_AUTO_TEST_CASE(TheFadeShaderInterface)
{
    const glslTest::Interface fs = glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.fade.frag.glsl").text());
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    const std::set<std::string> uniforms{"uMinAlpha", "uTex"};
    BOOST_TEST(fs.getUniformNames() == uniforms, boost::test_tools::per_element());
    // The plan look takes the cover as the code and the shader of the fading frames do
    BOOST_TEST(static_cast<float>(fs.constants.at("KEPT_FROM")) == mapLook::KEPT_FROM);
    BOOST_TEST(static_cast<float>(fs.constants.at("KEPT_GAIN")) == mapLook::KEPT_GAIN);
    const glslTest::Interface colour =
      glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.colour.frag.glsl").text());
    BOOST_TEST(static_cast<float>(colour.constants.at("KEPT_FROM")) == mapLook::KEPT_FROM);
    BOOST_TEST(static_cast<float>(colour.constants.at("KEPT_GAIN")) == mapLook::KEPT_GAIN);
}

BOOST_AUTO_TEST_CASE(GroundKeepsTheLayersOfTheTerrainWhereTheWorldKeepsItsColours)
{
    // Without the far view the mask pass draws the world as it is: nothing to keep
    BOOST_TEST(!mapLook::keepsGroundLayers(contextAt(0.5f)));
    // Where only the features fade out, far out the water, lava and ways stay what they are for the look
    reg::set(reg::Key::map_look, 1);
    BOOST_TEST(mapLook::keepsGroundLayers(contextAt(0.5f)));
    BOOST_TEST(!mapLook::keepsGroundLayers(contextAt(2.f)));
    // A map colours the world itself
    reg::set(reg::Key::map_look, 2);
    BOOST_TEST(!mapLook::keepsGroundLayers(contextAt(0.5f)));
    // With the views on and none chosen far out only the effects are left out, in a view the world is a map
    reg::set(reg::Key::far_view, 1);
    reg::set(reg::Key::map_look, 3);
    BOOST_TEST(mapLook::keepsGroundLayers(contextAt(0.5f)));
    BOOST_TEST(mapLook::keepsGroundLayers(contextAt(0.7f)));
    BOOST_TEST(!mapLook::keepsGroundLayers(contextAt(frame::FAR_ZOOM_FADE)));
    reg::set(reg::Key::far_view_sites, 1);
    reg::set(reg::Key::far_view_mode, 2);
    BOOST_TEST(!mapLook::keepsGroundLayers(contextAt(0.5f)));
    // Without the look nothing of the far view is shown
    frame::FrameContext withoutLook = contextAt(0.5f);
    withoutLook.lookOn = false;
    reg::set(reg::Key::far_view_sites, 0);
    BOOST_TEST(!mapLook::keepsGroundLayers(withoutLook));
}

BOOST_AUTO_TEST_CASE(NoSpritesAreCollectedAfterTheObjectsOfTheWorld)
{
    const std::array<float, 8> quad = {0.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f, 0.f};
    frame::SpriteArrays arrays;
    arrays.vertices = quad.data();
    arrays.texCoords = quad.data();
    reg::set(reg::Key::map_look, 1);
    mapLook::beginObjects(contextAt(0.5f), DrawPoint(0, 0));
    const captureMask::ScopedLayer building(captureMask::Layer::Building);
    mapLook::addSprite(1u, 4, 0.f, &arrays);
    BOOST_TEST(mapLook::getNumSprites() == 1u);
    mapLook::endObjects();
    // The windows of the frame and the menus after the game draw many frames without a world: nothing piles up
    for(unsigned i = 0; i < 1000u; i++)
        mapLook::addSprite(1u, 4, 0.f, &arrays);
    BOOST_TEST(mapLook::getNumSprites() == 1u);
    // The next frame of the world collects again, from nothing
    mapLook::beginObjects(contextAt(0.5f), DrawPoint(0, 0));
    BOOST_TEST(mapLook::getNumSprites() == 0u);
    mapLook::addSprite(1u, 4, 0.f, &arrays);
    BOOST_TEST(mapLook::getNumSprites() == 1u);
    mapLook::endObjects();
    reg::set(reg::Key::map_look, 0);
}

BOOST_AUTO_TEST_CASE(StagesOfTheLightOfTheRoads)
{
    const mapLook::Colours players = {{0.f, 0.475f, 0.86f}};
    const std::array<float, 3> road = {0.55f, 0.45f, 0.3f};
    mapLook::Cover onRoad;
    onRoad.road = 1.f;
    onRoad.roadLight = 1.f;
    const auto brightness = [](const std::array<float, 3>& rgb) { return rgb[0] + rgb[1] + rgb[2]; };
    // Stage 0 adds no light, each stage above more and wider
    BOOST_TEST(mapLook::getParams(3, 0).roadGlow == 0.f);
    for(unsigned stage = 1; stage <= mapLook::MAX_ROAD_STAGE; stage++)
    {
        BOOST_TEST(mapLook::getRoadLight(stage).strength > mapLook::getRoadLight(stage - 1).strength);
        BOOST_TEST(mapLook::getRoadLight(stage).screenRadius >= mapLook::getRoadLight(stage - 1).screenRadius);
        BOOST_TEST(
          brightness(mapLook::applyColour(road, mapLook::getParams(3, stage, 1.f, 1.f), players, onRoad))
          > brightness(mapLook::applyColour(road, mapLook::getParams(3, stage - 1, 1.f, 1.f), players, onRoad)));
    }
    // The strongest stands out at first sight: the middle of a road far brighter than without light, its halo
    // reaches across more than a few pixels of the screen
    const std::array<float, 3> dark = mapLook::applyColour(road, mapLook::getParams(3, 0, 1.f, 1.f), players, onRoad);
    const std::array<float, 3> lit =
      mapLook::applyColour(road, mapLook::getParams(3, mapLook::MAX_ROAD_STAGE, 1.f, 1.f), players, onRoad);
    BOOST_TEST(brightness(lit) - brightness(dark) > 1.f);
    BOOST_TEST(mapLook::getRoadLight(mapLook::MAX_ROAD_STAGE).screenRadius
               >= 2.f * mapLook::getRoadLight(1).screenRadius);
    // The subtle map lights the roads less than the strong one, the light grows with the share of the far view
    BOOST_TEST(mapLook::getParams(2, ROADS).roadGlow < mapLook::getParams(3, ROADS).roadGlow);
    BOOST_TEST(mapLook::getParams(3, ROADS, 0.5f, 1.f).roadGlow < mapLook::getParams(3, ROADS).roadGlow);
}

BOOST_AUTO_TEST_CASE(ColoursGrowPalerPlayerColoursKeepMore)
{
    const mapLook::Colours players = {{0.f, 0.475f, 0.86f}, {0.255f, 0.765f, 0.443f}, {0.3f, 0.3f, 0.3f}};
    const std::array<float, 3> grass = {0.35f, 0.75f, 0.15f};
    const std::array<float, 3> blue = {0.f, 0.4f, 0.75f};
    // Share 0 changes nothing
    const std::array<float, 3> same = mapLook::applyColour(grass, mapLook::getParams(3, ROADS, 0.f, 0.f), players);
    for(unsigned i = 0; i < 3; i++)
        BOOST_TEST(same[i] == grass[i], boost::test_tools::tolerance(1e-6f));
    // The darker blue of a player is in its colour, the grass is not (also not in that of the green player)
    BOOST_TEST(mapLook::getPlayerShare(blue, players) == 1.f);
    BOOST_TEST(mapLook::getPlayerShare(grass, players) == 0.f);
    // Grey has no hue
    BOOST_TEST(mapLook::getPlayerShare({0.3f, 0.3f, 0.3f}, players) == 0.f);
    const mapLook::Params full = mapLook::getParams(3, ROADS, 1.f, 1.f);
    const std::array<float, 3> paleGrass = mapLook::applyColour(grass, full, players);
    const std::array<float, 3> paleBlue = mapLook::applyColour(blue, full, players);
    BOOST_TEST(mapLook::getSaturation(paleGrass) < mapLook::getSaturation(grass));
    BOOST_TEST(mapLook::getSaturation(paleBlue) / mapLook::getSaturation(blue)
               > mapLook::getSaturation(paleGrass) / mapLook::getSaturation(grass));
    // Without player colours nothing keeps more
    BOOST_TEST(mapLook::getPlayerShare(blue, {}) == 0.f);
    // The strong stage is paler than the subtle one, stage 1 changes no colour
    BOOST_TEST(mapLook::getParams(3, ROADS).colour < mapLook::getParams(2, ROADS).colour);
    BOOST_TEST(mapLook::getParams(1, ROADS).colour == 1.f);
    BOOST_TEST(mapLook::getParams(1, ROADS).glow == 0.f);
}

BOOST_AUTO_TEST_CASE(ObjectsKeepTheirColoursRoadsMostAndLightUp)
{
    const mapLook::Colours players = {{0.f, 0.475f, 0.86f}};
    const mapLook::Params full = mapLook::getParams(3, ROADS, 1.f, 1.f);
    const std::array<float, 3> roof = {0.62f, 0.3f, 0.18f};
    const std::array<float, 3> road = {0.55f, 0.45f, 0.3f};
    // A building, flag or figure keeps its colour as it is
    mapLook::Cover object;
    object.object = 1.f;
    const std::array<float, 3> keptRoof = mapLook::applyColour(roof, full, players, object);
    for(unsigned i = 0; i < 3; i++)
        BOOST_TEST(keptRoof[i] == roof[i], boost::test_tools::tolerance(1e-5f));
    // A road keeps more of its colour than the ground around it, its light makes it brighter and warmer
    mapLook::Cover onRoad;
    onRoad.road = 1.f;
    const std::array<float, 3> paleRoad = mapLook::applyColour(road, full, players);
    const std::array<float, 3> keptRoad = mapLook::applyColour(road, full, players, onRoad);
    BOOST_TEST(mapLook::getSaturation(keptRoad) > mapLook::getSaturation(paleRoad));
    BOOST_TEST(mapLook::getSaturation(keptRoad) >= full.roadKept * mapLook::getSaturation(road) - 0.02f);
    onRoad.roadLight = 1.f;
    const std::array<float, 3> litRoad = mapLook::applyColour(road, full, players, onRoad);
    BOOST_TEST(mapLook::getSaturation(litRoad) > mapLook::getSaturation(paleRoad));
    BOOST_TEST(litRoad[0] + litRoad[1] + litRoad[2] > keptRoad[0] + keptRoad[1] + keptRoad[2]);
    BOOST_TEST(litRoad[0] - litRoad[2] > paleRoad[0] - paleRoad[2]);
    // The glow adds its light
    mapLook::Cover glowing;
    glowing.glow = {0.f, 0.2f, 0.4f};
    const std::array<float, 3> lit = mapLook::applyColour(road, full, players, glowing);
    BOOST_TEST(lit[2] > paleRoad[2] + 0.3f);
    // Without the map look nothing changes, also under a road
    const std::array<float, 3> same =
      mapLook::applyColour(road, mapLook::getParams(3, ROADS, 0.f, 0.f), players, onRoad);
    for(unsigned i = 0; i < 3; i++)
        BOOST_TEST(same[i] == road[i], boost::test_tools::tolerance(1e-5f));
}

BOOST_AUTO_TEST_CASE(ColourShaderInterface)
{
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.colour.frag.glsl").text());
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    std::set<std::string> uniforms{"bpBorderGain", "bpChain",      "bpCopper",       "bpHighlightOutline",
                                   "bpLook",       "bpPulse",      "bpShimmer",      "bpTime",
                                   "colour",       "colourKept",   "contrast",       "cover",
                                   "fvA",          "fvB",          "fvCount",        "fvGrid",
                                   "fvGround",     "fvGroundArea", "fvRune",         "fvRuneNation",
                                   "fvRuneRise",   "fvTime",       "glow",           "hue",
                                   "image",        "invSize",      "numPlayerTints", "paper",
                                   "pivot",        "planOrigin",   "planScale",      "planShare",
                                   "planStrong",   "playerTints",  "roadKept",       "roadLight",
                                   "saturation",   "style"};
    // (the zones of the land on the map table, FarViewMilitaryZones.glsl)
    uniforms.insert({"fvLandColours", "fvZonePattern", "fvZones"});
    BOOST_TEST(fs.getUniformNames() == uniforms, boost::test_tools::per_element());
    for(const char* sampler : {"image", "cover", "glow"})
        BOOST_TEST(fs.uniforms.at(sampler).type == "sampler2D", sampler);
    BOOST_TEST(fs.uniforms.at("playerTints").count == mapLook::MAX_PLAYER_COLOURS);
    BOOST_TEST(fs.uniforms.at("style").type == "int");
    for(const char* place : {"planOrigin", "planScale"})
        BOOST_TEST(fs.uniforms.at(place).type == "vec2", place);
    BOOST_TEST(fs.functions.count("sepiaPlan") == 1u);
    // A tile of the screen uploads at most the spots the overlay holds, the shader skips a reach as far as the code
    // knows it (the tiles take the spots by that)
    for(const char* spots : {"fvA", "fvB"})
        BOOST_TEST(fs.uniforms.at(spots).count == farView::overlay::MAX_SPOTS, spots);
    const auto extent = farView::overlay::getExtent(farView::Spot{0.f, 0.f, 1.f, 1.f, 0u, farView::SpotKind::Band});
    BOOST_TEST(fs.constants.at("FV_EXTENT_X") == extent[0]);
    BOOST_TEST(fs.constants.at("FV_EXTENT_Y") == extent[1]);
    // The shader tells the spots apart by the kinds of the code
    using farView::SpotKind;
    const std::vector<std::pair<const char*, SpotKind>> kinds = {{"FV_KIND_ROUND", SpotKind::Round},
                                                                 {"FV_KIND_BAND", SpotKind::Band},
                                                                 {"FV_KIND_WATER_BAND", SpotKind::WaterBand},
                                                                 {"FV_KIND_RUNE_CIRCLE", SpotKind::RuneCircle},
                                                                 {"FV_KIND_BAND_RIM", SpotKind::BandRim},
                                                                 {"FV_KIND_ENEMY_MARK", SpotKind::EnemyMark},
                                                                 {"FV_KIND_PLINTH_GEARS", SpotKind::PlinthGears},
                                                                 {"FV_KIND_PLINTH_EARS", SpotKind::PlinthEars},
                                                                 {"FV_KIND_CIRCLE_FIRST", SpotKind::CircleMeander},
                                                                 {"FV_KIND_CIRCLE_LAST", SpotKind::CircleRosettes},
                                                                 {"FV_KIND_BAND_PULSE", SpotKind::BandPulse},
                                                                 {"FV_KIND_PULSE_FRONT", SpotKind::PulseFront}};
    for(const auto& [name, kind] : kinds)
        BOOST_TEST(fs.constants.at(name) == static_cast<double>(static_cast<unsigned>(kind)), name);
    BOOST_TEST(fs.constants.at("FV_KIND_RISES_IN_COLOUR") == farView::overlay::KIND_RISES_IN_COLOR);
    // The pulse of a catapult reads its strength in the steps the code packs it in
    BOOST_TEST(fs.constants.at("FV_PULSE_WHOLE") == farView::reachPulse::STRENGTH_STEPS);
    // The sparks of the circle of the map table rise within its extent
    const farView::Spot rune{0.f, 0.f, 100.f, 1.f, 0u, farView::SpotKind::RuneCircle};
    BOOST_TEST(farView::overlay::getExtent(rune)[1] - (rune.radius * 0.6f) >= fs.constants.at("FV_RUNE_RISE"));
    // The dark seam outside of a plate stays within its extent at the farthest zoom (two pixels of the map a pixel)
    constexpr float FARTHEST_MAP_PX_PER_SCREEN_PX = 2.f;
    const farView::Spot plinth{0.f, 0.f, 80.f, 1.f, 0u, farView::SpotKind::PlinthGears};
    const auto plinthExtent = farView::overlay::getExtent(plinth);
    BOOST_TEST(plinthExtent[0] - plinth.radius >= fs.constants.at("FV_PLINTH_SEAM_PX") * FARTHEST_MAP_PX_PER_SCREEN_PX);
    BOOST_TEST(plinthExtent[1] - (plinth.radius / 2.f)
               >= fs.constants.at("FV_PLINTH_SEAM_PX") * FARTHEST_MAP_PX_PER_SCREEN_PX);
}

BOOST_AUTO_TEST_CASE(SepiaPlanOnlyWithItsStyle)
{
    // By default only the glow is added onto the world
    BOOST_TEST((mapLook::getStyle() == mapLook::Style::GlowOnly));
    reg::set(reg::Key::map_look_style, 1);
    BOOST_TEST((mapLook::getStyle() == mapLook::Style::SepiaPlan));
    // The style changes only how the map looks, not where it is drawn: no map without a map stage
    BOOST_TEST(!mapLook::isColouring(contextAt(0.5f)));
    reg::set(reg::Key::map_look, 3);
    BOOST_TEST(mapLook::isColouring(contextAt(0.5f)));
}

BOOST_AUTO_TEST_CASE(EveryStageOfTheStyleIsSepiaOrGlowOnly)
{
    // The stage 0 of a settings file draws as the default, the paler world is no style of the setting
    for(int stage = reg::entry(reg::Key::map_look_style).minValue;
        stage <= reg::entry(reg::Key::map_look_style).maxValue; stage++)
    {
        reg::set(reg::Key::map_look_style, stage);
        BOOST_TEST((mapLook::getStyle() == (stage == 1 ? mapLook::Style::SepiaPlan : mapLook::Style::GlowOnly)), stage);
    }
    // The menu offers the two styles only
    BOOST_TEST(!reg::entry(reg::Key::map_look_style).isMenuStage(0));
    BOOST_TEST(reg::entry(reg::Key::map_look_style).isMenuStage(1));
    BOOST_TEST(reg::entry(reg::Key::map_look_style).isMenuStage(2));
}

BOOST_AUTO_TEST_CASE(GlowOnlyKeepsTheColoursAndAddsTheLight)
{
    const mapLook::Colours players = {{0.f, 0.475f, 0.86f}};
    const std::array<float, 3> grass = {0.35f, 0.55f, 0.15f};
    const mapLook::Params full = mapLook::getParams(3, ROADS, 1.f, 1.f);
    // The world grows paler in the other style but stays as it is in the style GlowOnly
    const auto paler = mapLook::applyColour(grass, full, players);
    const auto kept = mapLook::applyColour(grass, full, players, {}, mapLook::Style::GlowOnly);
    BOOST_TEST(paler[1] != grass[1]);
    for(unsigned i = 0; i < 3; i++)
        BOOST_TEST(kept[i] == grass[i], boost::test_tools::tolerance(1e-6f));
    // The glow and the light of the roads are added all the same
    mapLook::Cover lit;
    lit.glow = {0.1f, 0.f, 0.f};
    lit.roadLight = 1.f;
    const auto glowing = mapLook::applyColour(grass, full, players, lit, mapLook::Style::GlowOnly);
    BOOST_TEST(glowing[0] > grass[0] + 0.1f);
    BOOST_TEST(glowing[1] > grass[1]);
    // The style is chosen by its setting
    reg::set(reg::Key::map_look_style, 2);
    BOOST_TEST((mapLook::getStyle() == mapLook::Style::GlowOnly));
}

BOOST_AUTO_TEST_CASE(SepiaPlanEdgesOfItsStepsInOrder)
{
    // The values of the sepia plan are tuned by hand: smoothstep is undefined unless its first edge lies below the
    // second
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.colour.frag.glsl").text());
    for(const auto& [from, full] :
        std::array<std::pair<const char*, const char*>, 4>{{{"TONE_DARK", "TONE_LIGHT"},
                                                            {"STONE_SATURATION_FULL", "STONE_SATURATION"},
                                                            {"SLOPE_FROM", "SLOPE_FULL"},
                                                            {"WATER_BLUE_FROM", "WATER_BLUE_FULL"}}})
    {
        BOOST_TEST(fs.constants.at(from) < fs.constants.at(full), from);
    }
}

BOOST_AUTO_TEST_CASE(PalerWorldTurnsWarmNotCool)
{
    const mapLook::Params full = mapLook::getParams(3, ROADS, 1.f, 1.f);
    // Grey turns a warm grey: red over green over blue, about as bright as before
    const std::array<float, 3> grey = {0.45f, 0.45f, 0.45f};
    const std::array<float, 3> paleGrey = mapLook::applyColour(grey, full, {});
    BOOST_TEST(paleGrey[0] > paleGrey[1]);
    BOOST_TEST(paleGrey[1] > paleGrey[2]);
    BOOST_TEST(paleGrey[1] == grey[1], boost::test_tools::tolerance(0.05f));
    // Yellowish grass keeps more of its yellow than of its green: blue rises less than red falls behind green
    const std::array<float, 3> grass = {0.33f, 0.39f, 0.18f};
    const std::array<float, 3> paleGrass = mapLook::applyColour(grass, full, {});
    BOOST_TEST(paleGrass[0] - paleGrass[2] > (grass[0] - grass[2]) * full.colour);
}

BOOST_AUTO_TEST_CASE(TheEconomyViewAsAPlanLeavesOutTheSignsOfTheGeologists)
{
    using captureMask::Layer;
    const frame::FrameContext farAway = contextAt(0.5f);
    reg::set(reg::Key::far_view, 1);
    reg::set(reg::Key::map_look, 3);
    reg::set(reg::Key::far_view_sites, 1);
    reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Economy));
    BOOST_TEST_REQUIRE(farView::showsEconomyPlan());
    BOOST_TEST(farView::hidesObject(farAway, Layer::Other, GO_Type::Sign));
    // The rest of the layer stays, as do the signs without the views and without the plan
    BOOST_TEST(!farView::hidesObject(farAway, Layer::Other, GO_Type::Fire));
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(!farView::hidesObject(farAway, Layer::Other, GO_Type::Sign));
    reg::set(reg::Key::far_view, 1);
    reg::set(reg::Key::far_view_goods_plan, 0);
    BOOST_TEST(!farView::hidesObject(farAway, Layer::Other, GO_Type::Sign));
    reg::set(reg::Key::far_view_goods_plan, 1);
    BOOST_TEST_REQUIRE(farView::showsPlanLook());
    BOOST_TEST(farView::hidesObject(farAway, Layer::Nature, GO_Type::Granite));
}

BOOST_AUTO_TEST_CASE(TheMilitaryViewAsAPlanLeavesOutTheSignsOfTheGeologists)
{
    using captureMask::Layer;
    const frame::FrameContext farAway = contextAt(0.5f);
    reg::set(reg::Key::far_view, 1);
    reg::set(reg::Key::map_look, 3);
    reg::set(reg::Key::far_view_sites, 1);
    reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Military));
    reg::set(reg::Key::far_view_military_plan, 1);
    BOOST_TEST_REQUIRE(farView::showsMilitaryPlan());
    BOOST_TEST(farView::hidesObject(farAway, Layer::Other, GO_Type::Sign));
    BOOST_TEST(!farView::hidesObject(farAway, Layer::Other, GO_Type::Fire));
    // Without the plan the military view keeps them, as without the views
    reg::set(reg::Key::far_view_military_plan, 0);
    BOOST_TEST(!farView::hidesObject(farAway, Layer::Other, GO_Type::Sign));
    reg::set(reg::Key::far_view_military_plan, 1);
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(!farView::hidesObject(farAway, Layer::Other, GO_Type::Sign));
}

BOOST_AUTO_TEST_SUITE_END()
