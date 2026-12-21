// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiSplash.h"
#include <boost/test/unit_test.hpp>

namespace reg = graphicsMod::reg;
namespace splash = graphicsMod::uiSplash;
using graphicsMod::uiPainter::RectF;
using splash::Layout;

namespace {
/// A desktop of 800 x 600 units as the splash screen lays it out: subtitle down to 340, line of origin from 564 to 576
const splash::Room ROOM{RectF(0.f, 0.f, 800.f, 600.f), 340.f, 564.f, 576.f};
/// Aspects of the wordmark of RttR and of the paw print
constexpr float LOGO_ASPECT = 250.f / 96.f;
constexpr float PAW_ASPECT = 194.f / 256.f;

bool isInside(const RectF& r, const RectF& outer)
{
    return r.left >= outer.left && r.right <= outer.right && r.top >= outer.top && r.bottom <= outer.bottom;
}
bool overlap(const RectF& a, const RectF& b)
{
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

struct Defaults
{
    ~Defaults() { reg::set(reg::Key::ui_splash_tributes, reg::entry(reg::Key::ui_splash_tributes).defaultValue); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiSplash, Defaults)

BOOST_AUTO_TEST_CASE(NoneShowsNothing)
{
    const splash::Places places = splash::getPlaces(ROOM, Layout::None, LOGO_ASPECT, PAW_ASPECT);
    BOOST_TEST(!places.logo);
    BOOST_TEST(!places.paw);
    reg::set(reg::Key::ui_splash_tributes, 0);
    BOOST_TEST((splash::getLayout() == Layout::None));
}

BOOST_AUTO_TEST_CASE(EveryLayoutKeepsBothBelowTheSubtitleApartAndOnTheDesktop)
{
    for(const Layout layout : {Layout::Foot, Layout::BelowTitle, Layout::Corners})
    {
        const splash::Places places = splash::getPlaces(ROOM, layout, LOGO_ASPECT, PAW_ASPECT);
        BOOST_TEST_REQUIRE(places.logo.has_value());
        BOOST_TEST_REQUIRE(places.paw.has_value());
        BOOST_TEST(isInside(*places.logo, ROOM.desktop));
        BOOST_TEST(isInside(*places.paw, ROOM.desktop));
        BOOST_TEST(places.logo->top > ROOM.subtitleBottom);
        BOOST_TEST(places.paw->top > ROOM.subtitleBottom);
        BOOST_TEST(!overlap(*places.logo, *places.paw));
        // The pictures keep their aspect
        BOOST_TEST(places.logo->getWidth() / places.logo->getHeight() == LOGO_ASPECT,
                   boost::test_tools::tolerance(0.001f));
        BOOST_TEST(places.paw->getWidth() / places.paw->getHeight() == PAW_ASPECT,
                   boost::test_tools::tolerance(0.001f));
        // The name stands below the paw on the line of origin
        BOOST_TEST(places.name.y == ROOM.originBottom);
        BOOST_TEST(places.paw->bottom < ROOM.originTop);
        BOOST_TEST(places.name.x == (places.paw->left + places.paw->right) / 2.f);
    }
}

BOOST_AUTO_TEST_CASE(LayoutsPutTheLogoAtTheFootBelowTheTitleOrInTheCorner)
{
    const float centreX = ROOM.desktop.getWidth() / 2.f;
    const splash::Places foot = splash::getPlaces(ROOM, Layout::Foot, LOGO_ASPECT, PAW_ASPECT);
    BOOST_TEST((foot.logo->left + foot.logo->right) / 2.f == centreX);
    BOOST_TEST(foot.logo->bottom < ROOM.originTop);

    const splash::Places title = splash::getPlaces(ROOM, Layout::BelowTitle, LOGO_ASPECT, PAW_ASPECT);
    BOOST_TEST((title.logo->left + title.logo->right) / 2.f == centreX);
    BOOST_TEST(title.logo->bottom < foot.logo->top);

    const splash::Places corners = splash::getPlaces(ROOM, Layout::Corners, LOGO_ASPECT, PAW_ASPECT);
    BOOST_TEST(corners.logo->right < centreX);
    BOOST_TEST(corners.paw->left > centreX);
    BOOST_TEST(corners.logo->bottom == ROOM.originBottom);
}

BOOST_AUTO_TEST_CASE(RegisterChoosesTheLayout)
{
    BOOST_TEST((splash::getLayout() == Layout::Foot));
    reg::set(reg::Key::ui_splash_tributes, 2);
    BOOST_TEST((splash::getLayout() == Layout::BelowTitle));
    reg::set(reg::Key::ui_splash_tributes, 3);
    BOOST_TEST((splash::getLayout() == Layout::Corners));
}

BOOST_AUTO_TEST_SUITE_END()
