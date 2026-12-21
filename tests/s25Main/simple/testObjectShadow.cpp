// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GBuffer.h"
#include "graphicsMod/ObjectShadow.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <cmath>

namespace os = graphicsMod::objectShadow;

BOOST_AUTO_TEST_SUITE(ObjectShadowSuite)

BOOST_AUTO_TEST_CASE(LevelsAndStrengths)
{
    os::setLevel(0);
    BOOST_TEST(os::getLevel() == 0u);
    BOOST_TEST(!os::isWanted());
    BOOST_TEST(os::getStrength(0) == 0.f);
    BOOST_TEST(os::getStrength(1) == 0.25f);
    BOOST_TEST(os::getStrength(2) == 0.4f);
    BOOST_TEST(os::getStrength(3) == 0.55f);
    BOOST_TEST(os::getStrength(9) == 0.55f);
    os::setLevel(9);
    BOOST_TEST(os::getLevel() == os::MAX_LEVEL);
    os::setLevel(0);
    // Off: no pass and no statistics, also after the pass released its GL objects
    os::Pass pass;
    pass.apply(1, 64, 64, 1.f);
    BOOST_TEST(!pass.getStats().shown);
    pass.release();
    pass.apply(1, 64, 64, 1.f);
    BOOST_TEST(!pass.getStats().shown);
}

BOOST_AUTO_TEST_CASE(RayGoesLeftAndUp)
{
    namespace reg = graphicsMod::reg;
    // The margin of the G-buffer holds the longest step with the sun of the settings
    reg::resetToDefaults();
    BOOST_TEST(-os::stepOffset(os::STEPS, 1.f).x <= static_cast<int>(graphicsMod::gbuffer::MARGIN_WORLD));
    BOOST_TEST(-os::stepOffset(os::STEPS, 1.f).y <= static_cast<int>(graphicsMod::gbuffer::MARGIN_WORLD));
    reg::set(reg::Key::sun_azimuth, graphicsMod::frame::SUN_AZIMUTH_DEG);
    reg::set(reg::Key::sun_elevation, graphicsMod::frame::SUN_ELEVATION_DEG);
    // Per world pixel of height (-0.55, -0.55) * zoom on the screen (x, 1 - y of the sun of the original)
    for(const float zoom : {0.5f, 1.f, 2.f, 3.f})
    {
        for(unsigned k = 1; k <= os::STEPS; k++)
        {
            const float t = os::T_MAX * static_cast<float>(k) / static_cast<float>(os::STEPS);
            const auto off = os::stepOffset(k, zoom);
            BOOST_TEST(off.x <= 0);
            BOOST_TEST(off.y <= 0);
            BOOST_TEST(std::abs(off.x + 0.55f * zoom * t) <= 0.5f + 1e-3f);
            BOOST_TEST(std::abs(off.y + 0.55f * zoom * t) <= 0.5f + 1e-3f);
        }
    }
    // Longest step: 72 * 0.55 = 39.6 world pixels
    BOOST_TEST(os::stepOffset(os::STEPS, 1.f).x == -40);
    reg::resetToDefaults();
}

BOOST_AUTO_TEST_CASE(OcclusionNeedsAHigherThinCaster)
{
    const float t = 30.f;
    // Caster far above the ray: no light, unless it is only a thin top far above (beyond the thickness)
    BOOST_TEST(os::occlusion(100.f, 90.f, t) == 1.f);
    BOOST_TEST(os::occlusion(200.f, 90.f, t) == 0.f);
    // Caster below the ray: light passes
    BOOST_TEST(os::occlusion(80.f, 90.f, t) == 0.f);
    // Soft edge around the height of the ray (width SOFT + SOFT_T * t)
    const float half = os::occlusion(90.f, 90.f, t);
    BOOST_TEST(half == 0.5f);
    BOOST_TEST(os::occlusion(91.f, 90.f, t) > half);
    BOOST_TEST(os::occlusion(89.f, 90.f, t) < half);
}

BOOST_AUTO_TEST_SUITE_END()
