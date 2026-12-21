// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewGauge.h"
#include "graphicsMod/farview/FarViewWorkshopCauses.h"
#include <boost/test/unit_test.hpp>
#include <cmath>

namespace gauge = graphicsMod::farView::gauge;
namespace tok = graphicsMod::uiTokens;

namespace {
const PointF FOOT(100.f, 50.f);
constexpr float FAR_ZOOM = 1.f;
constexpr float NEAR_ZOOM = 3.f;
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewGaugeSuite)

BOOST_AUTO_TEST_CASE(TheGaugeStandsCentredOnItsFootAndIsFilledFromTheLeft)
{
    const gauge::Layout half = gauge::getLayout(50, FOOT, NEAR_ZOOM);
    BOOST_TEST((half.capsule.left + half.capsule.right) / 2.f == FOOT.x);
    BOOST_TEST(half.capsule.bottom == FOOT.y);
    BOOST_TEST(half.fill.left == half.capsule.left);
    BOOST_TEST(half.fill.getWidth() == half.capsule.getWidth() / 2.f);
    BOOST_TEST(gauge::getLayout(0, FOOT, NEAR_ZOOM).fill.getWidth() == 0.f);
    BOOST_TEST(gauge::getLayout(100, FOOT, NEAR_ZOOM).fill.right == half.capsule.right);
    BOOST_TEST(gauge::getLayout(140, FOOT, NEAR_ZOOM).fill.right == half.capsule.right);
}

BOOST_AUTO_TEST_CASE(ItsSizeBelongsToTheMapWhateverTheZoom)
{
    const gauge::Layout far = gauge::getLayout(50, FOOT, FAR_ZOOM), near = gauge::getLayout(50, FOOT, NEAR_ZOOM);
    BOOST_TEST(far.capsule.getWidth() == near.capsule.getWidth());
    BOOST_TEST(far.capsule.getHeight() == near.capsule.getHeight());
}

BOOST_AUTO_TEST_CASE(ThePerCentShowOnlyWhereTheyAreReadableAndFitInside)
{
    BOOST_TEST(gauge::getLayout(50, FOOT, FAR_ZOOM).textPx == 0u);
    for(const float zoom : {2.f, NEAR_ZOOM})
    {
        const gauge::Layout layout = gauge::getLayout(50, FOOT, zoom);
        BOOST_TEST(layout.textPx > 0u);
        BOOST_TEST(static_cast<float>(layout.textPx) < layout.capsule.getHeight() * zoom);
    }
}

BOOST_AUTO_TEST_CASE(TheFillTurnsFromRedOverOliveToGreen)
{
    BOOST_TEST(tok::toArgb(gauge::getFillColor(29)) == tok::toArgb(tok::GAUGE_LOW));
    BOOST_TEST(tok::toArgb(gauge::getFillColor(50)) == tok::toArgb(tok::GAUGE_HALF));
    BOOST_TEST(tok::toArgb(gauge::getFillColor(100)) == tok::toArgb(tok::GAUGE_FULL));
    BOOST_TEST(gauge::getFillColor(40).g > tok::GAUGE_LOW.g);
    BOOST_TEST(gauge::getFillColor(75).r < tok::GAUGE_HALF.r);
}

BOOST_AUTO_TEST_CASE(AWeakProductivityTurnsThePerCentRedWhereTheFillEndsBeforeThem)
{
    for(const unsigned weak : {0u, 10u, gauge::WEAK_BELOW_PER_CENT - 1u})
    {
        BOOST_TEST(gauge::isWeak(weak));
        BOOST_TEST(tok::toArgb(gauge::getTextColor(weak)) == tok::toArgb(tok::GAUGE_TEXT_WEAK));
        BOOST_TEST(tok::toArgb(gauge::getFillColor(weak)) == tok::toArgb(tok::GAUGE_LOW));
        // The widest figures (two digits, a space and the sign) are about two heights of their font wide
        const gauge::Layout layout = gauge::getLayout(weak, FOOT, NEAR_ZOOM);
        const float textWidth = 2.f * static_cast<float>(layout.textPx) / NEAR_ZOOM;
        BOOST_TEST(layout.fill.right < FOOT.x - (textWidth / 2.f));
    }
    BOOST_TEST(!gauge::isWeak(gauge::WEAK_BELOW_PER_CENT));
    BOOST_TEST(tok::toArgb(gauge::getTextColor(gauge::WEAK_BELOW_PER_CENT)) == tok::toArgb(tok::GAUGE_TEXT));
    // Both colours of the per cent are readable on the dark ground (WCAG: 4.5 for small text)
    const auto getLuminance = [](const tok::Rgba& c) {
        const auto toLinear = [](const unsigned channel) {
            const double share = channel / 255.;
            return share <= 0.04045 ? share / 12.92 : std::pow((share + 0.055) / 1.055, 2.4);
        };
        return (0.2126 * toLinear(c.r)) + (0.7152 * toLinear(c.g)) + (0.0722 * toLinear(c.b));
    };
    for(const tok::Rgba& color : {tok::GAUGE_TEXT, tok::GAUGE_TEXT_WEAK})
        BOOST_TEST((getLuminance(color) + 0.05) / (getLuminance(tok::GAUGE_GROUND) + 0.05) >= 4.5);
}

BOOST_AUTO_TEST_CASE(TheSymbolsOfTheCausesStaySmallerThanTheGaugeIsWide)
{
    graphicsMod::reg::resetToDefaults();
    // Near they have the size of the register, far off they shrink with the map
    const float small = graphicsMod::farView::workshopCauses::getSymbolWidth(0.1f);
    BOOST_TEST(small == 0.1f * graphicsMod::reg::value(graphicsMod::reg::Key::far_view_workshop_cause_px));
    BOOST_TEST(graphicsMod::farView::workshopCauses::getSymbolWidth(5.f) < gauge::WIDTH / 2.f);
}

BOOST_AUTO_TEST_SUITE_END()
