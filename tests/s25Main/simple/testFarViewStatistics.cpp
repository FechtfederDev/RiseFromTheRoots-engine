// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewDistribution.h"
#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewMilitaryPanel.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSidePanel.h"
#include "graphicsMod/farview/FarViewStatistics.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/SettingsTypes.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <optional>
#include <vector>

namespace farView = graphicsMod::farView;
namespace statistics = graphicsMod::farView::statistics;
namespace reg = graphicsMod::reg;
using statistics::Chart;
using statistics::MerchandiseGroup;

BOOST_AUTO_TEST_SUITE(FarViewStatisticsSuite)

namespace {
Chart category(const StatisticType type)
{
    return Chart{type, {}};
}

/// The screens the windows of the views must fit on: the smallest of the game, the Steam Deck and 4K with the
/// interface at 210 %, in pixels of the interface
const std::vector<Extent> SCREENS = {Extent(800, 600), Extent(1280, 800), Extent(1828, 1028)};

bool isInside(const Rect& inner, const Rect& outer)
{
    return inner.left >= outer.left && inner.top >= outer.top && inner.right <= outer.right
           && inner.bottom <= outer.bottom;
}
bool isApart(const Rect& a, const Rect& b)
{
    return a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top;
}

void resetViews()
{
    for(const reg::Key key : {reg::Key::far_view, reg::Key::far_view_sites, reg::Key::far_view_mode})
        reg::set(key, reg::entry(key).defaultValue);
}
} // namespace

BOOST_AUTO_TEST_CASE(EachViewShowsItsOwnCharts)
{
    const std::vector<GoodType> noGoods;
    // The building sites have no window at the left with the button of the statistics
    BOOST_TEST(statistics::getCharts(farView::View::Off, noGoods).empty());
    BOOST_TEST((statistics::getCharts(farView::View::Military, noGoods)
                == std::vector<Chart>{category(StatisticType::Country), category(StatisticType::Military),
                                      category(StatisticType::Vanquished)}));
    BOOST_TEST((statistics::getCharts(farView::View::Economy, noGoods)
                == std::vector<Chart>{category(StatisticType::Productivity), category(StatisticType::Buildings),
                                      category(StatisticType::Inhabitants)}));
    // Without a good the merchandise statistics counts, the goods and roads show the goods in stock and the gold
    BOOST_TEST((statistics::getCharts(farView::View::Transport, {GoodType::Flour})
                == std::vector<Chart>{category(StatisticType::Merchandise), category(StatisticType::Gold)}));
}

BOOST_AUTO_TEST_CASE(TheGoodsProducedFollowTheGoodsChosenInTheWindowOfTheGoods)
{
    // Bread and fish are counted as food, once
    const std::vector<Chart> food =
      statistics::getCharts(farView::View::Transport, {GoodType::Grain, GoodType::Bread, GoodType::Fish});
    BOOST_TEST_REQUIRE(food.size() == 3u);
    BOOST_TEST(!food[2].category);
    BOOST_TEST((food[2].produced == std::vector<MerchandiseGroup>{MerchandiseGroup::Food}));
    // All the metals have a curve each, in the order of the merchandise statistics
    const std::vector<GoodType> metals = farView::goods::getGoodsOf(farView::goods::Category::Metal);
    BOOST_TEST(
      (statistics::getCharts(farView::View::Transport, metals)[2].produced
       == std::vector<MerchandiseGroup>{MerchandiseGroup::Coal, MerchandiseGroup::IronOre, MerchandiseGroup::Gold,
                                        MerchandiseGroup::Iron, MerchandiseGroup::Coins}));
    // More groups than curves: the first ones
    std::vector<GoodType> many = metals;
    many.push_back(GoodType::Wood);
    const std::vector<Chart> charts = statistics::getCharts(farView::View::Transport, many);
    BOOST_TEST(charts[2].produced.size() == statistics::MAX_CURVES);
    BOOST_TEST((charts[2].produced.front() == MerchandiseGroup::Wood));
    // The tools and the weapons of all nations count as one group each
    BOOST_TEST((statistics::getMerchandiseGroups({GoodType::Axe, GoodType::Saw, GoodType::Bow})
                == std::vector<MerchandiseGroup>{MerchandiseGroup::Tools}));
    BOOST_TEST((statistics::getMerchandiseGroups({GoodType::ShieldJapanese, GoodType::Sword})
                == std::vector<MerchandiseGroup>{MerchandiseGroup::Weapons}));
}

BOOST_AUTO_TEST_CASE(TheStepsRunFromTheOldestToTheNewestAsTheStatisticsWindowReadsThem)
{
    const auto fromStart = statistics::getStepIndices(NUM_STAT_STEPS - 1);
    for(unsigned i = 0; i < NUM_STAT_STEPS; ++i)
        BOOST_TEST(fromStart[i] == i);
    const auto turned = statistics::getStepIndices(4);
    BOOST_TEST(turned.front() == 5u);
    BOOST_TEST(turned[NUM_STAT_STEPS - 5] == 0u);
    BOOST_TEST(turned.back() == 4u);
}

BOOST_AUTO_TEST_CASE(ACurveRunsFromTheOldestValueAtTheLeftToTheNewestAtTheRight)
{
    const Rect area(Position(100, 50), Extent(290, 60));
    std::vector<unsigned> values(NUM_STAT_STEPS, 100);
    values.back() = 140;
    values[NUM_STAT_STEPS / 2] = 120;
    // The chart reaches from the lowest to the highest value, so it shows how they change
    const statistics::Scale scale = statistics::getScale({values});
    BOOST_TEST((scale == statistics::Scale{100, 140}));
    const std::vector<DrawPoint> curve = statistics::getCurve(values, area, scale);
    BOOST_TEST_REQUIRE(curve.size() == NUM_STAT_STEPS);
    BOOST_TEST((curve.front() == DrawPoint(area.left, area.bottom)));
    BOOST_TEST((curve.back() == DrawPoint(area.right, area.top)));
    BOOST_TEST(curve[NUM_STAT_STEPS / 2].y == area.bottom - 30);
    for(size_t i = 1; i < curve.size(); ++i)
        BOOST_TEST(curve[i].x > curve[i - 1].x);
    // Nothing at all: 0 to 1; the same value everywhere: one apart on each side as in the statistics window
    BOOST_TEST((statistics::getScale({}) == statistics::Scale{0, 1}));
    BOOST_TEST((statistics::getScale({std::vector<unsigned>(NUM_STAT_STEPS, 0)}) == statistics::Scale{0, 1}));
    BOOST_TEST((statistics::getScale({std::vector<unsigned>(NUM_STAT_STEPS, 7)}) == statistics::Scale{6, 8}));
    // Several curves share one scale
    BOOST_TEST((statistics::getScale({{3, 7}, {9, 1}}) == statistics::Scale{1, 9}));
    // A flat curve lies in the middle
    const std::vector<DrawPoint> flat =
      statistics::getCurve(std::vector<unsigned>(NUM_STAT_STEPS, 7), area, statistics::Scale{6, 8});
    BOOST_TEST(flat.front().y == area.bottom - 30);
}

BOOST_AUTO_TEST_CASE(TheWindowFitsBesideTheWindowOfEachViewOnEveryScreen)
{
    const std::vector<GoodType> metals = farView::goods::getGoodsOf(farView::goods::Category::Metal);
    for(const Extent& screen : SCREENS)
    {
        for(const farView::View view : farView::ALL_VIEWS)
        {
            const std::vector<Chart> charts = statistics::getCharts(view, metals);
            // The window of the goods is the widest and highest at the left
            const std::optional<int> leftRight =
              view == farView::View::Off ? std::nullopt :
                                           std::optional<int>(farView::goodsPanel::getLayout(screen).frame.right);
            const statistics::Layout layout = statistics::getLayout(screen, charts, leftRight);
            BOOST_TEST_CONTEXT("screen " << screen.x << "x" << screen.y << " view " << static_cast<unsigned>(view))
            {
                BOOST_TEST(isInside(layout.frame, Rect(Position(0, 0), screen)));
                BOOST_TEST(layout.frame.right <= static_cast<int>(screen.x) - farView::panels::SCREEN_MARGIN);
                BOOST_TEST(layout.frame.bottom <= static_cast<int>(screen.y));
                if(leftRight)
                    BOOST_TEST(layout.frame.left >= *leftRight);
                else
                    BOOST_TEST(layout.frame.left == farView::panels::SCREEN_MARGIN);
                BOOST_TEST(layout.charts.size() == charts.size());
                BOOST_TEST(isInside(layout.closeButton, layout.frame));
                for(size_t i = 0; i < layout.timeButtons.size(); ++i)
                {
                    BOOST_TEST(isInside(layout.timeButtons[i], layout.frame));
                    BOOST_TEST(isApart(layout.timeButtons[i], layout.closeButton));
                    if(i > 0)
                        BOOST_TEST(isApart(layout.timeButtons[i], layout.timeButtons[i - 1]));
                }
                for(size_t c = 0; c < layout.charts.size(); ++c)
                {
                    const statistics::ChartBox& box = layout.charts[c];
                    BOOST_TEST(isInside(box.sheet, layout.frame));
                    BOOST_TEST(isApart(box.sheet, box.heading));
                    BOOST_TEST(box.legend.size() == box.chart.produced.size());
                    for(const Rect& entry : box.legend)
                    {
                        BOOST_TEST(isInside(entry, layout.frame));
                        BOOST_TEST(isApart(entry, box.sheet));
                        BOOST_TEST(isApart(entry, box.heading));
                    }
                    if(c > 0)
                        BOOST_TEST(box.heading.top >= layout.charts[c - 1].sheet.bottom);
                    BOOST_TEST(box.heading.top >= layout.timeButtons.front().bottom);
                }
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(TheWindowsOfTheStatisticsTheDistributionAndTheTransportCloseEachOther)
{
    BOOST_TEST(!statistics::isOpen());
    farView::distribution::setOpen(true);
    statistics::setOpen(true);
    BOOST_TEST(!farView::distribution::isOpen());
    farView::sidePanel::setOpen(true);
    BOOST_TEST(!statistics::isOpen());
    statistics::setOpen(true);
    BOOST_TEST(!farView::sidePanel::isOpen());
    farView::distribution::setOpen(true);
    BOOST_TEST(!statistics::isOpen());
    farView::distribution::setOpen(false);

    // Shown with the switch of the views in every view with a window at the left, not with the building sites alone
    statistics::setOpen(true);
    reg::set(reg::Key::far_view, 1);
    reg::set(reg::Key::far_view_sites, 1);
    for(const farView::View view : farView::ALL_VIEWS)
    {
        reg::set(reg::Key::far_view_mode, static_cast<int>(view));
        BOOST_TEST(statistics::isShown() == (view != farView::View::Off));
    }
    reg::set(reg::Key::far_view_sites, 0);
    BOOST_TEST(!statistics::isShown());
    statistics::setOpen(false);
    resetViews();
}

BOOST_AUTO_TEST_CASE(TheButtonOfTheStatisticsStandsAtTheRightOfTheFirstHeadingOfEachWindowAtTheLeft)
{
    const Rect row(Position(40, 50), Extent(228, 22));
    const statistics::HeadingRow split = statistics::getHeadingRow(row);
    BOOST_TEST(isInside(split.button, row));
    BOOST_TEST(isInside(split.heading, row));
    BOOST_TEST(split.button.right == row.right);
    BOOST_TEST((split.button.getSize() == Extent(row.getSize().y, row.getSize().y)));
    BOOST_TEST(split.heading.left == row.left);
    BOOST_TEST(split.heading.right < split.button.left);

    std::array<bool, farView::militaryPanel::NUM_SETTINGS> allSettings{};
    allSettings.fill(true);
    const std::vector<BuildingType> workshops = {BuildingType::Woodcutter, BuildingType::Sawmill};
    for(const Extent& screen : SCREENS)
    {
        BOOST_TEST_CONTEXT("screen " << screen.x << "x" << screen.y)
        {
            const farView::goodsPanel::Layout goods = farView::goodsPanel::getLayout(screen);
            const Rect& goodsButton = goods.statisticsButton;
            BOOST_TEST(isInside(goodsButton, goods.frame));
            BOOST_TEST(goodsButton.top == goods.settingsHeading.top);
            BOOST_TEST(goodsButton.left > goods.settingsHeading.right);
            const farView::goodsPanel::Hit goodsHit =
              farView::goodsPanel::getHit(goods, goodsButton.getOrigin() + Position(goodsButton.getSize() / 2u));
            BOOST_TEST(goodsHit.isStatisticsButton);
            BOOST_TEST(!goodsHit.depth);
            BOOST_TEST(!goodsHit.isSidePanelButton);

            const farView::militaryPanel::Layout military = farView::militaryPanel::getLayout(screen, allSettings);
            const Rect& militaryButton = military.statisticsButton;
            BOOST_TEST(isInside(militaryButton, military.frame));
            BOOST_TEST(militaryButton.top == military.buildingsHeading.top);
            BOOST_TEST(militaryButton.left > military.buildingsHeading.right);
            const MilitarySettings settings{};
            const farView::militaryPanel::Hit militaryHit = farView::militaryPanel::getHit(
              military, militaryButton.getOrigin() + Position(militaryButton.getSize() / 2u), settings);
            BOOST_TEST(militaryHit.isStatistics);
            BOOST_TEST(!militaryHit.type);

            const farView::economyPanel::Layout economy = farView::economyPanel::getLayout(screen, workshops);
            const Rect& economyButton = economy.statisticsButton;
            BOOST_TEST(isInside(economyButton, economy.frame));
            BOOST_TEST(economyButton.top == economy.heading.top);
            BOOST_TEST(economyButton.left > economy.heading.right);
            const farView::economyPanel::Hit economyHit = farView::economyPanel::getHit(
              economy, economyButton.getOrigin() + Position(economyButton.getSize() / 2u));
            BOOST_TEST(economyHit.isStatistics);
            BOOST_TEST(!economyHit.isHeading);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
