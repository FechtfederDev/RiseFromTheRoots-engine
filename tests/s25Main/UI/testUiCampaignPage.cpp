// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WindowManager.h"
#include "controls/ctrlTable.h"
#include "desktops/dskCampaignSelection.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiCampaignPage.h"
#include "graphicsMod/ui/UiFooter.h"
#include "graphicsMod/ui/UiSettingsPage.h"
#include "graphicsMod/ui/UiTheme.h"
#include "network/CreateServerInfo.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include <boost/test/unit_test.hpp>
#include <map>
#include <memory>
#include <vector>

namespace reg = graphicsMod::reg;
namespace campaignPage = graphicsMod::uiCampaignPage;
using graphicsMod::uiPainter::RectF;
using Button = campaignPage::Button;

namespace {
constexpr float LINE_HEIGHT = 14.f;

/// The theme shown and chosen, the new menus off; all back on their defaults after the test
struct CampaignPageFixture : uiHelper::Fixture
{
    rttr::test::LogAccessor logAcc;

    CampaignPageFixture()
    {
        graphicsMod::uiTheme::setShown(true);
        set("ui_theme", 1);
        set("ui_menu_tree", 0);
    }
    ~CampaignPageFixture()
    {
        set("ui_menu_tree", -1);
        set("ui_theme", -1);
        WINDOWMANAGER.cleanUp();
    }
    static void set(const char* name, int value)
    {
        const reg::Entry* entry = reg::find(name);
        BOOST_TEST_REQUIRE(entry);
        reg::set(reg::keyOf(*entry), value < 0 ? entry->defaultValue : value);
    }
};

struct Place
{
    DrawPoint pos;
    Extent size;
    bool operator==(const Place& other) const { return pos == other.pos && size == other.size; }
};

std::map<const Window*, Place> getPlaces(const Window& wnd)
{
    std::map<const Window*, Place> places;
    for(const Window* ctrl : wnd.getCtrls<Window>())
        places[ctrl] = Place{ctrl->getDrawPos(), ctrl->getSize()};
    return places;
}

bool isApart(const RectF& a, const RectF& b)
{
    return a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiCampaignPage, CampaignPageFixture)

BOOST_AUTO_TEST_CASE(RomanNumeralsFollowTheRules)
{
    BOOST_TEST(campaignPage::toRoman(1) == "I");
    BOOST_TEST(campaignPage::toRoman(4) == "IV");
    BOOST_TEST(campaignPage::toRoman(8) == "VIII");
    BOOST_TEST(campaignPage::toRoman(9) == "IX");
    BOOST_TEST(campaignPage::toRoman(10) == "X");
    BOOST_TEST(campaignPage::toRoman(14) == "XIV");
    BOOST_TEST(campaignPage::toRoman(1994) == "MCMXCIV");
    // No numeral for nothing and for what is too large
    BOOST_TEST(campaignPage::toRoman(0) == "0");
    BOOST_TEST(campaignPage::toRoman(4000) == "4000");
}

BOOST_AUTO_TEST_CASE(EveryPartFitsAboveTheFooterOnEveryScreen)
{
    const std::vector<RectF> screens{RectF(0, 0, 1280, 720), RectF(0, 0, 1536, 864), RectF(0, 0, 1280, 800),
                                     RectF(0, 0, 853, 533), RectF(0, 0, 1920, 1080)};
    for(const RectF& screen : screens)
    {
        const campaignPage::Geometry geometry(screen, LINE_HEIGHT);
        BOOST_TEST_CONTEXT("screen " << screen.getWidth() << "x" << screen.getHeight())
        {
            const Extent size(static_cast<unsigned>(screen.getWidth()), static_cast<unsigned>(screen.getHeight()));
            const float footerTop =
              screen.top
              + static_cast<float>(
                graphicsMod::uiFooter::getTreeFooterPlacement(size, static_cast<int>(LINE_HEIGHT)).bottom[0]
                - static_cast<int>(LINE_HEIGHT));
            BOOST_TEST(geometry.getBottom() <= footerTop);
            BOOST_TEST(geometry.getContentLeft() >= screen.left);
            BOOST_TEST(geometry.getContentRight() <= screen.right);
            // The list at the left, the chosen campaign at the right of it
            BOOST_TEST(geometry.getListRight() < geometry.getRightLeft());
            BOOST_TEST(geometry.getVisibleEntries() >= 1u);
            BOOST_TEST(geometry.getEntry(0).getHeight() >= 3.5f * LINE_HEIGHT);
            // The picture and the diary side by side above the missions, the missions above the buttons
            const RectF picture = geometry.getPicture();
            BOOST_TEST(isApart(picture, geometry.getDiary()));
            BOOST_TEST(picture.bottom <= geometry.getMissionsTop());
            for(const unsigned count : {1u, 5u, 10u, 14u})
            {
                RectF previous = geometry.getMission(0, count);
                BOOST_TEST(previous.top >= geometry.getMissionsTop());
                for(unsigned i = 1; i < count; ++i)
                {
                    const RectF mission = geometry.getMission(i, count);
                    BOOST_TEST(isApart(previous, mission));
                    BOOST_TEST(mission.getHeight() >= LINE_HEIGHT);
                    BOOST_TEST(mission.right <= geometry.getContentRight());
                    previous = mission;
                }
            }
            // Ten missions fit above the buttons where the design has room, in two columns of five
            if(screen.getHeight() >= 720.f)
                BOOST_TEST(geometry.getMission(9, 10).bottom <= geometry.getButton(Button::Back).top);
            BOOST_TEST(geometry.getMission(5, 10).left > geometry.getMission(4, 10).left);
            BOOST_TEST(geometry.getMission(4, 10).top > geometry.getMission(0, 10).top);
        }
    }
}

BOOST_AUTO_TEST_CASE(WithoutTheNewMenusTheSelectionKeepsTheLayoutOfRttR)
{
    auto desktop = std::make_unique<dskCampaignSelection>(CreateServerInfo(ServerType::Local, 0, "", "", false));
    desktop->setActive(true);
    static_cast<Window&>(*desktop).msgPaintBefore();
    const auto before = getPlaces(*desktop);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST((getPlaces(*desktop) == before));
    auto* page = desktop->getCtrls<campaignPage::Page>().front();
    BOOST_TEST_REQUIRE(page);
    BOOST_TEST(!page->isPlaced());

    // With the new menus the buttons move, without them they are back where RttR put them
    set("ui_menu_tree", 1);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(page->isPlaced());
    BOOST_TEST(!(getPlaces(*desktop) == before));
    set("ui_menu_tree", 0);
    static_cast<Window&>(*desktop).msgPaintBefore();
    BOOST_TEST(!page->isPlaced());
    BOOST_TEST((getPlaces(*desktop) == before));
}

BOOST_AUTO_TEST_SUITE_END()
