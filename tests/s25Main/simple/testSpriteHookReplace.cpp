// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "graphicsMod/SpriteHook.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include <boost/test/unit_test.hpp>

namespace {
/// Replaces one bitmap and records what it was asked
class RecordingReplacement final : public graphicsMod::spriteHook::Replacement
{
public:
    explicit RecordingReplacement(const glArchivItem_Bitmap& replaced) : replaced_(replaced) {}

    bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned /*color*/) override
    {
        numAsked++;
        lastOrigin = origin;
        return &bmp == &replaced_;
    }

    unsigned numAsked = 0;
    Position lastOrigin;

private:
    const glArchivItem_Bitmap& replaced_;
};
} // namespace

BOOST_AUTO_TEST_SUITE(SpriteHookReplaceSuite)

BOOST_AUTO_TEST_CASE(OnlyAnOpenScopeReplacesItsBitmaps)
{
    namespace sh = graphicsMod::spriteHook;
    const glArchivItem_Bitmap_Raw smoke, other;
    const Position origin(12, -7);
    BOOST_TEST(!sh::replace(smoke, origin, COLOR_WHITE));

    RecordingReplacement replacement(smoke);
    {
        const sh::ReplaceScope scope(replacement);
        BOOST_TEST(sh::replace(smoke, origin, COLOR_WHITE));
        BOOST_TEST(!sh::replace(other, origin, COLOR_WHITE));
        BOOST_TEST(replacement.numAsked == 2u);
        BOOST_TEST(replacement.lastOrigin == origin);
    }
    BOOST_TEST(!sh::replace(smoke, origin, COLOR_WHITE));
    BOOST_TEST(replacement.numAsked == 2u);
}

BOOST_AUTO_TEST_CASE(InnerScopeHidesTheOuterOneUntilItEnds)
{
    namespace sh = graphicsMod::spriteHook;
    const glArchivItem_Bitmap_Raw outerBmp, innerBmp;
    const Position origin(0, 0);
    RecordingReplacement outer(outerBmp), inner(innerBmp);
    const sh::ReplaceScope outerScope(outer);
    {
        const sh::ReplaceScope innerScope(inner);
        BOOST_TEST(!sh::replace(outerBmp, origin, COLOR_WHITE));
        BOOST_TEST(sh::replace(innerBmp, origin, COLOR_WHITE));
        BOOST_TEST(outer.numAsked == 0u);
    }
    BOOST_TEST(sh::replace(outerBmp, origin, COLOR_WHITE));
    BOOST_TEST(outer.numAsked == 1u);
}

BOOST_AUTO_TEST_SUITE_END()
