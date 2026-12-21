// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/FloatingAid.h"
#include "graphicsMod/Register.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "s25util/colors.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <set>
#include <vector>

namespace fa = graphicsMod::floatingAid;
namespace reg = graphicsMod::reg;

namespace {
struct SwitchFixture
{
    SwitchFixture() { reg::resetToDefaults(); }
    ~SwitchFixture() { reg::resetToDefaults(); }
};

/// Steps over one period at which the pose is sampled
constexpr unsigned NUM_SAMPLES = 64;
constexpr float TOLERANCE = 1e-4f;
} // namespace

BOOST_FIXTURE_TEST_SUITE(FloatingAidSuite, SwitchFixture)

BOOST_AUTO_TEST_CASE(PrototypeOnWithItsValues)
{
    BOOST_TEST((reg::entry(reg::Key::construction_aid_float).status == reg::Status::Prototype));
    BOOST_TEST(reg::value(reg::Key::construction_aid_float) == 1);
    const fa::Params params = fa::getParams();
    BOOST_TEST(params.pulse == 0.03f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(params.periodS == 2.4f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(params.heightPx == 4.f);
    BOOST_TEST(params.shadowAnswer == 0.5f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(params.phaseSpread == 0.f);
    BOOST_TEST(params.shadowOpacity == 0.62f, boost::test_tools::tolerance(TOLERANCE));
}

BOOST_AUTO_TEST_CASE(SymbolPulsesWithinItsSizeAndRepeatsAfterAPeriod)
{
    const fa::Params params = fa::getParams();
    float smallest = 2.f, largest = 0.f;
    for(unsigned i = 0; i < NUM_SAMPLES; i++)
    {
        const double seconds = params.periodS * static_cast<double>(i) / NUM_SAMPLES;
        const fa::Pose pose = fa::getPose(seconds, 0.3f, params);
        smallest = std::min(smallest, pose.symbolScale);
        largest = std::max(largest, pose.symbolScale);
        BOOST_TEST(fa::getPose(seconds + 7. * params.periodS, 0.3f, params).symbolScale == pose.symbolScale,
                   boost::test_tools::tolerance(TOLERANCE));
        BOOST_TEST(pose.liftPx == params.heightPx);
    }
    BOOST_TEST(largest == 1.f + params.pulse, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(smallest == 1.f - params.pulse, boost::test_tools::tolerance(1e-3f));
}

BOOST_AUTO_TEST_CASE(ShadowAnswersThePulse)
{
    fa::Params params = fa::getParams();
    // A quarter period: the symbol at its largest
    const double largestAt = 0.25 * params.periodS;
    const fa::Pose against = fa::getPose(largestAt, 0.f, params);
    BOOST_TEST(against.symbolScale > 1.f);
    BOOST_TEST(against.shadowScale < 1.f);
    BOOST_TEST(against.shadowAlpha < against.shadowScale);
    params.shadowAnswer = 0.f;
    const fa::Pose still = fa::getPose(largestAt, 0.f, params);
    BOOST_TEST(still.shadowScale == 1.f);
    BOOST_TEST(still.shadowAlpha == params.shadowOpacity);
    params.shadowAnswer = -1.f;
    const fa::Pose with = fa::getPose(largestAt, 0.f, params);
    BOOST_TEST(with.shadowScale == with.symbolScale, boost::test_tools::tolerance(TOLERANCE));
    // (it gets no more opaque than at rest)
    BOOST_TEST(with.shadowAlpha == params.shadowOpacity);
    // The mask of the package gets its darkness from the mod
    params.shadowOpacity = 0.f;
    BOOST_TEST(fa::getPose(largestAt, 0.f, params).shadowAlpha == 0.f);
}

BOOST_AUTO_TEST_CASE(PhaseFixedPerNodeAndSpread)
{
    std::set<float> phases;
    for(MapCoord y = 0; y < 8; y++)
    {
        for(MapCoord x = 0; x < 8; x++)
        {
            const MapPoint pt(x, y);
            const float phase = fa::getPhase(pt, 1.f);
            BOOST_TEST(phase >= 0.f);
            BOOST_TEST(phase < 1.f);
            BOOST_TEST(fa::getPhase(pt, 1.f) == phase);
            BOOST_TEST(fa::getPhase(pt, 0.5f) == 0.5f * phase, boost::test_tools::tolerance(TOLERANCE));
            BOOST_TEST(fa::getPhase(pt, 0.f) == 0.f);
            phases.insert(phase);
        }
    }
    // Neighbours do not pulse in step
    BOOST_TEST(phases.size() > 60u);
}

BOOST_AUTO_TEST_CASE(LayerScaledAboutItsPivotAndLifted)
{
    fa::Placement placement;
    placement.size = Extent(31, 31);
    placement.bitmapOrigin = Position(14, 29);
    placement.margin = 0;
    placement.texSize = PointF(32.f, 32.f);
    placement.origin = Position(100, 200);
    // Unscaled: the rectangle of the bitmap with its origin at origin, the texture up to the size of the bitmap
    const fa::Layer plain = fa::makeLayer(7, placement, PointF(100.f, 200.f), 1.f, 0.f, COLOR_WHITE);
    BOOST_TEST(plain.texture == 7u);
    BOOST_TEST(plain.vertices[0].x == 86.f);
    BOOST_TEST(plain.vertices[0].y == 171.f);
    BOOST_TEST(plain.vertices[2].x == 117.f);
    BOOST_TEST(plain.vertices[2].y == 202.f);
    BOOST_TEST(plain.texCoords[2].x == 31.f / 32.f);
    BOOST_TEST(plain.texCoords[2].y == 31.f / 32.f);
    // Scaled about a pivot: the pivot stays, the corners move away from it; lifted: all corners go up
    const PointF pivot(100.f, 185.f);
    const fa::Layer grown = fa::makeLayer(7, placement, pivot, 1.1f, 4.f, COLOR_WHITE);
    for(unsigned i = 0; i < fa::QUAD_CORNERS; i++)
    {
        const PointF expected = pivot + (plain.vertices[i] - pivot) * 1.1f - PointF(0.f, 4.f);
        BOOST_TEST(grown.vertices[i].x == expected.x, boost::test_tools::tolerance(TOLERANCE));
        BOOST_TEST(grown.vertices[i].y == expected.y, boost::test_tools::tolerance(TOLERANCE));
        BOOST_TEST((grown.texCoords[i] == plain.texCoords[i]));
    }
    // A margin of the texture widens the quad and its texture coordinates start at the corner of the texture
    placement.margin = 2;
    placement.texSize = PointF(35.f, 35.f);
    const fa::Layer wide = fa::makeLayer(7, placement, pivot, 1.f, 0.f, COLOR_WHITE);
    BOOST_TEST(wide.vertices[0].x == 84.f);
    BOOST_TEST(wide.vertices[2].y == 204.f);
    BOOST_TEST((wide.texCoords[0] == PointF(0.f, 0.f)));
    BOOST_TEST(wide.texCoords[2].x == 35.f / 35.f);
}

BOOST_AUTO_TEST_CASE(OnlyHdSymbolsWithAShadowFloat)
{
    // Without HD graphics every symbol is drawn as in the original, with the switch on or off
    const glArchivItem_Bitmap_Raw bmp;
    BOOST_TEST(!fa::getSymbol(bmp, MapPoint(3, 4), Position(10, 10), COLOR_WHITE));
    reg::set(reg::Key::construction_aid_float, 0);
    BOOST_TEST(!fa::getSymbol(bmp, MapPoint(3, 4), Position(10, 10), COLOR_WHITE));
}

BOOST_AUTO_TEST_CASE(DeferredSymbolsAreTakenOnceInTheirOrder)
{
    // The symbols wait for the look of the image (drawn after it, without cloud shadows), each only once
    BOOST_TEST(fa::takeDeferred().empty());
    fa::Symbol first;
    first.body.texture = 1;
    fa::Symbol second;
    second.body.texture = 2;
    fa::defer(first, Position(5, 6));
    fa::defer(second, Position(7, 8));
    const std::vector<fa::Deferred> taken = fa::takeDeferred();
    BOOST_TEST_REQUIRE(taken.size() == 2u);
    BOOST_TEST(taken[0].symbol.body.texture == 1u);
    BOOST_TEST((taken[0].origin == Position(5, 6)));
    BOOST_TEST(taken[1].symbol.body.texture == 2u);
    BOOST_TEST(fa::takeDeferred().empty());
}

BOOST_AUTO_TEST_SUITE_END()
