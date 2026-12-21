// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/flagpace/FlagPace.h"
#include "ogl/glSmartBitmap.h"
#include "s25util/colors.h"
#include <boost/test/unit_test.hpp>

namespace fp = graphicsMod::flagPace;

namespace reg = graphicsMod::reg;

namespace {
struct SwitchFixture
{
    SwitchFixture() { reg::resetToDefaults(); }
    ~SwitchFixture() { reg::resetToDefaults(); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(FlagPaceSuite, SwitchFixture)

BOOST_AUTO_TEST_CASE(FasterByDefault)
{
    const reg::Entry& entry = reg::entry(reg::Key::flag_pace);
    BOOST_TEST((entry.status == reg::Status::Accepted));
    BOOST_TEST(entry.defaultValue == 1);
}

BOOST_AUTO_TEST_CASE(FlagsKeepTheirOffsetToEachOtherAtTheFasterPace)
{
    for(unsigned originalBase = 0; originalBase < fp::NUM_STEPS; ++originalBase)
    {
        for(unsigned fasterBase = 0; fasterBase < fp::NUM_STEPS; ++fasterBase)
        {
            // A flag without offset shows the frame of the faster pace
            BOOST_TEST(fp::getStep(originalBase, originalBase, fasterBase) == fasterBase);
            for(unsigned offset = 0; offset < fp::NUM_STEPS; ++offset)
            {
                const unsigned originalStep = (originalBase + offset) % fp::NUM_STEPS;
                BOOST_TEST(fp::getStep(originalStep, originalBase, fasterBase)
                           == (fasterBase + offset) % fp::NUM_STEPS);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(OnlyRoadFlagsWithHdPicturesChangeTheirFrame)
{
    // Without HD pictures every sprite is drawn as it is, a road flag as well as any other
    glSmartBitmap other;
    BOOST_TEST(&fp::getFrame(other, COLOR_WHITE) == &other);
    glSmartBitmap& flag = LOADER.flag_cache[Nation::Romans][FlagType::Normal][3];
    BOOST_TEST(&fp::getFrame(flag, COLOR_WHITE) == &flag);
}

BOOST_AUTO_TEST_SUITE_END()
