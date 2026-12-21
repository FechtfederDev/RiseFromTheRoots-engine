// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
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
#include "gameTypes/StatisticTypes.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <chrono>
#include <optional>
#include <vector>

namespace farView = graphicsMod::farView;
namespace statistics = graphicsMod::farView::statistics;
namespace reg = graphicsMod::reg;
using statistics::Chart;
using statistics::MerchandiseGroup;

BOOST_AUTO_TEST_SUITE(FarViewStatisticsSuite)

namespace {
using statistics::Curve;
Curve own(const StatisticType type)
{
    return Curve{type, {}, 0};
}
Curve produced(const MerchandiseGroup group)
{
    return Curve{std::nullopt, group, 0};
}
using Categories = std::vector<StatisticType>;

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

BOOST_AUTO_TEST_CASE(EachViewDrawsAllItsGraphsIntoOneChart)
{
    const std::vector<GoodType> noGoods;
    const std::vector<unsigned char> players{0, 1, 2};
    // The building sites have no window at the left with the button of the statistics
    BOOST_TEST(statistics::getCategories(farView::View::Off, noGoods).empty());
    BOOST_TEST(statistics::getChart(farView::View::Off, noGoods, std::nullopt, 0, players).curves.empty());
    // All graphs of the own player in one chart, each over its own range as they count different things
    const Chart military = statistics::getChart(farView::View::Military, noGoods, std::nullopt, 0, players);
    BOOST_TEST((military.curves
                == std::vector<Curve>{own(StatisticType::Country), own(StatisticType::Military),
                                      own(StatisticType::Vanquished)}));
    BOOST_TEST(!military.isShared);
    BOOST_TEST((statistics::getChart(farView::View::Economy, noGoods, std::nullopt, 0, players).curves
                == std::vector<Curve>{own(StatisticType::Productivity), own(StatisticType::Buildings),
                                      own(StatisticType::Inhabitants)}));
    // The categories each view compares between the players
    BOOST_TEST((statistics::getCategories(farView::View::Military, noGoods)
                == Categories{StatisticType::Country, StatisticType::Military, StatisticType::Vanquished}));
    BOOST_TEST((statistics::getCategories(farView::View::Economy, noGoods)
                == Categories{StatisticType::Productivity, StatisticType::Buildings, StatisticType::Inhabitants}));
    // A focus the view does not have shows all graphs
    BOOST_TEST((statistics::getChart(farView::View::Economy, noGoods, StatisticType::Country, 0, players)
                == statistics::getChart(farView::View::Economy, noGoods, std::nullopt, 0, players)));
}

BOOST_AUTO_TEST_CASE(TheChartOfTheGoodsFollowsTheGoodsChosenAndTheGoldOnlyTheCoins)
{
    const std::vector<unsigned char> players{0, 1};
    const auto chartOf = [&](const std::vector<GoodType>& goods) {
        return statistics::getChart(farView::View::Transport, goods, std::nullopt, 0, players);
    };
    // Bread and fish are counted as food, once; the goods produced share one scale
    const Chart food = chartOf({GoodType::Bread, GoodType::Fish});
    BOOST_TEST((food.curves == std::vector<Curve>{produced(MerchandiseGroup::Food)}));
    BOOST_TEST(food.isShared);
    BOOST_TEST(!food.hasUncountedGoods);
    // Another good chosen: another curve, nothing else stays
    BOOST_TEST((chartOf({GoodType::Boards}).curves == std::vector<Curve>{produced(MerchandiseGroup::Boards)}));
    // A good no statistics counts: the goods in stock, with a note
    const Chart flour = chartOf({GoodType::Flour});
    BOOST_TEST((flour.curves == std::vector<Curve>{own(StatisticType::Merchandise)}));
    BOOST_TEST(flour.hasUncountedGoods);
    BOOST_TEST(chartOf({GoodType::Grain, GoodType::Bread}).hasUncountedGoods);
    // All the metals have a curve each, in the order of the merchandise statistics
    const std::vector<GoodType> metals = farView::goods::getGoodsOf(farView::goods::Category::Metal);
    BOOST_TEST((chartOf(metals).curves
                == std::vector<Curve>{produced(MerchandiseGroup::Coal), produced(MerchandiseGroup::IronOre),
                                      produced(MerchandiseGroup::Gold), produced(MerchandiseGroup::Iron),
                                      produced(MerchandiseGroup::Coins)}));
    // More groups than curves: the first ones
    std::vector<GoodType> many = metals;
    many.push_back(GoodType::Wood);
    const Chart charts = chartOf(many);
    BOOST_TEST(charts.curves.size() == statistics::MAX_CURVES);
    BOOST_TEST((charts.curves.front() == produced(MerchandiseGroup::Wood)));
    // The gold of the statistics window only with the coins chosen
    BOOST_TEST((statistics::getCategories(farView::View::Transport, {GoodType::Boards})
                == Categories{StatisticType::Merchandise}));
    BOOST_TEST((statistics::getCategories(farView::View::Transport, {GoodType::Coins})
                == Categories{StatisticType::Merchandise, StatisticType::Gold}));
    BOOST_TEST((
      statistics::getChart(farView::View::Transport, {GoodType::Boards}, StatisticType::Gold, 0, players).curves.front()
      == produced(MerchandiseGroup::Boards)));
    // The goods in stock of all players shown, the own player first
    const Chart stock =
      statistics::getChart(farView::View::Transport, {GoodType::Boards}, StatisticType::Merchandise, 1, players);
    BOOST_TEST(
      (stock.curves == std::vector<Curve>{Curve{StatisticType::Merchandise, {}, 1}, own(StatisticType::Merchandise)}));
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

BOOST_AUTO_TEST_CASE(TheScaleHasRoundMarksOfOneTwoOrFiveTimesAPowerOfTenAsManyAsTheSheetHasRoomFor)
{
    using statistics::Axis;
    using statistics::Scale;
    // The goods in stock of a large economy: 7148 to 7390 in steps of 50 with room for 5 marks
    BOOST_TEST((statistics::getAxis(Scale{7148, 7390}, 5) == Axis{Scale{7100, 7400}, 100}));
    BOOST_TEST((statistics::getAxis(Scale{7148, 7390}, 8) == Axis{Scale{7100, 7400}, 50}));
    BOOST_TEST((statistics::getAxis(Scale{7148, 7390}, 20) == Axis{Scale{7140, 7400}, 20}));
    // Small counts in steps of 1 and 2, nothing to one
    BOOST_TEST((statistics::getAxis(Scale{0, 1}, 4) == Axis{Scale{0, 1}, 1}));
    BOOST_TEST((statistics::getAxis(Scale{3, 9}, 4) == Axis{Scale{2, 10}, 2}));
    BOOST_TEST((statistics::getAxis(Scale{0, 100}, 4) == Axis{Scale{0, 100}, 50}));
    BOOST_TEST((statistics::getAxis(Scale{0, 100}, 5) == Axis{Scale{0, 100}, 20}));
    // The widened scale holds the values, the step is round and the marks are at most as many as asked for
    for(const Scale scale : {Scale{1, 2}, Scale{17, 1234}, Scale{999, 1001}, Scale{0, 4000000}})
    {
        for(unsigned maxSteps = 1; maxSteps <= 12; ++maxSteps)
        {
            const Axis axis = statistics::getAxis(scale, maxSteps);
            BOOST_TEST(axis.scale.low <= scale.low);
            BOOST_TEST(axis.scale.high >= scale.high);
            BOOST_TEST(axis.scale.low % axis.step == 0u);
            BOOST_TEST(axis.scale.high % axis.step == 0u);
            BOOST_TEST((axis.scale.high - axis.scale.low) / axis.step <= maxSteps);
            unsigned mantissa = axis.step;
            while(mantissa % 10u == 0u)
                mantissa /= 10u;
            BOOST_TEST((mantissa == 1u || mantissa == 2u || mantissa == 5u));
        }
    }
}

BOOST_AUTO_TEST_CASE(TheTimeAxisMarksRoundGameTimesOfTheSpanTheSeriesCovers)
{
    using statistics::TimeSpan;
    BOOST_TEST(statistics::getStepSeconds(StatisticTime::T15Minutes) == 30u);
    BOOST_TEST(statistics::getStepSeconds(StatisticTime::T1Hour) == 120u);
    BOOST_TEST(statistics::getStepSeconds(StatisticTime::T4Hours) == 480u);
    BOOST_TEST(statistics::getStepSeconds(StatisticTime::T16Hours) == 1920u);
    // One hour and 10 seconds into the game (the game frames of 50 ms at the reference speed): the newest step was at
    // one hour; one step of the 15 minutes later the hour took its newest value, two steps of it later the 4 hours
    const unsigned gf = (3600u + 10u) * 20u;
    const std::array<unsigned, 4> counters = {1, 2, 3, 0};
    BOOST_TEST((statistics::getTimeSpan(StatisticTime::T15Minutes, gf, counters) == TimeSpan{3600 - 29 * 30, 3600}));
    BOOST_TEST((statistics::getTimeSpan(StatisticTime::T1Hour, gf, counters) == TimeSpan{3570 - 29 * 120, 3570}));
    BOOST_TEST((statistics::getTimeSpan(StatisticTime::T4Hours, gf, counters) == TimeSpan{3330 - 29 * 480, 3330}));
    BOOST_TEST((statistics::getTimeSpan(StatisticTime::T16Hours, gf, counters) == TimeSpan{1890 - 29 * 1920, 1890}));

    // The marks: whole multiples of a round step, apart by at least the distance asked for, none before the start
    const TimeSpan quarter{3600 - 29 * 30, 3600};
    BOOST_TEST(statistics::getTimeMarks(quarter, 240, 56) == (std::vector<int>{3000, 3300, 3600}));
    BOOST_TEST(statistics::getTimeMarks(quarter, 500, 56)
               == (std::vector<int>{2760, 2880, 3000, 3120, 3240, 3360, 3480, 3600}));
    BOOST_TEST(statistics::getTimeMarks(TimeSpan{-600, 330}, 240, 56) == (std::vector<int>{0, 300}));
    for(const StatisticTime time : statistics::TIMES)
    {
        const TimeSpan span = statistics::getTimeSpan(time, 20u * 3600u * 20u, {0, 0, 0, 0});
        for(const int width : {200, 600, 1700})
        {
            const std::vector<int> marks = statistics::getTimeMarks(span, width, 56);
            BOOST_TEST_REQUIRE(marks.size() >= 2u);
            for(size_t i = 0; i < marks.size(); ++i)
            {
                BOOST_TEST(marks[i] >= span.oldest);
                BOOST_TEST(marks[i] <= span.newest);
                if(i > 0)
                    BOOST_TEST((marks[i] - marks[i - 1]) * width >= 56 * (span.newest - span.oldest));
            }
        }
    }
    BOOST_TEST(statistics::getTimeText(0) == "0:00");
    BOOST_TEST(statistics::getTimeText(3480) == "0:58");
    BOOST_TEST(statistics::getTimeText(3600 + 5 * 60 + 30) == "1:05:30");
    BOOST_TEST(statistics::getTimeText(16 * 3600) == "16:00");
}

BOOST_AUTO_TEST_CASE(TheWindowFitsBesideTheWindowOfEachViewOnEveryScreen)
{
    const std::vector<GoodType> metals = farView::goods::getGoodsOf(farView::goods::Category::Metal);
    // The most players of a game, each with a row in the legend
    std::vector<unsigned char> players;
    for(unsigned char i = 0; i < 8; ++i)
        players.push_back(i);
    for(const Extent& screen : SCREENS)
    {
        for(const farView::View view : farView::ALL_VIEWS)
        {
            const Categories categories = statistics::getCategories(view, metals);
            std::vector<std::optional<StatisticType>> focuses{std::nullopt};
            focuses.insert(focuses.end(), categories.begin(), categories.end());
            for(const std::optional<StatisticType>& focus : focuses)
            {
                Chart chart = statistics::getChart(view, metals, focus, 0, players);
                chart.hasUncountedGoods = true;
                // The window of the goods is the widest and highest at the left
                const std::optional<int> leftRight =
                  view == farView::View::Off ? std::nullopt :
                                               std::optional<int>(farView::goodsPanel::getLayout(screen).frame.right);
                const statistics::Layout layout = statistics::getLayout(screen, categories, chart, leftRight);
                BOOST_TEST_CONTEXT("screen " << screen.x << "x" << screen.y << " view " << static_cast<unsigned>(view)
                                             << " curves " << chart.curves.size())
                {
                    BOOST_TEST(isInside(layout.frame, Rect(Position(0, 0), screen)));
                    BOOST_TEST(layout.frame.right <= static_cast<int>(screen.x) - farView::panels::SCREEN_MARGIN);
                    if(leftRight)
                        BOOST_TEST(layout.frame.left >= *leftRight);
                    else
                        BOOST_TEST(layout.frame.left == farView::panels::SCREEN_MARGIN);
                    BOOST_TEST(isInside(layout.closeButton, layout.frame));
                    for(size_t i = 0; i < layout.timeButtons.size(); ++i)
                    {
                        BOOST_TEST(isInside(layout.timeButtons[i], layout.frame));
                        BOOST_TEST(isApart(layout.timeButtons[i], layout.closeButton));
                        if(i > 0)
                            BOOST_TEST(isApart(layout.timeButtons[i], layout.timeButtons[i - 1]));
                    }
                    BOOST_TEST(layout.categoryButtons.size() == categories.size());
                    for(const Rect& button : layout.categoryButtons)
                    {
                        BOOST_TEST(isInside(button, layout.frame));
                        BOOST_TEST(isApart(button, layout.allButton));
                        BOOST_TEST(button.top >= layout.timeButtons.front().bottom);
                        BOOST_TEST(button.bottom <= layout.sheet.top);
                    }
                    BOOST_TEST(isInside(layout.sheet, layout.frame));
                    BOOST_TEST(layout.sheet.top >= layout.timeButtons.front().bottom);
                    BOOST_TEST(layout.legend.size() == chart.curves.size());
                    for(size_t i = 0; i < layout.legend.size(); ++i)
                    {
                        BOOST_TEST(isInside(layout.legend[i], layout.frame));
                        BOOST_TEST(isApart(layout.legend[i], layout.sheet));
                        if(i > 0)
                            BOOST_TEST(isApart(layout.legend[i], layout.legend[i - 1]));
                    }
                    BOOST_TEST_REQUIRE(layout.note.has_value());
                    BOOST_TEST(isInside(*layout.note, layout.frame));
                }
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(TheWindowDrawnLargerGivesTheRoomToTheSheetAndMaximizesToTheScreenLessTheMargin)
{
    using farView::WindowPlace;
    const std::vector<GoodType> metals = farView::goods::getGoodsOf(farView::goods::Category::Metal);
    for(const Extent& screen : SCREENS)
    {
        for(const farView::View view : farView::ALL_VIEWS)
        {
            if(view == farView::View::Off)
                continue;
            const Categories categories = statistics::getCategories(view, metals);
            const Chart chart = statistics::getChart(view, metals, std::nullopt, 0, {0});
            const std::optional<int> leftRight = farView::goodsPanel::getLayout(screen).frame.right;
            const statistics::Layout standard = statistics::getLayout(screen, categories, chart, leftRight);
            WindowPlace place(WindowPlace::Sizing::Resizable);
            place.setMaximized(true);
            const statistics::Layout large = statistics::getLayout(screen, categories, chart, leftRight, place);
            BOOST_TEST_CONTEXT("screen " << screen.x << "x" << screen.y << " view " << static_cast<unsigned>(view))
            {
                for(const statistics::Layout& layout : {standard, large})
                {
                    // The button that maximizes at the right end of the heading, the cross at its left
                    BOOST_TEST(isInside(layout.maximizeButton, layout.frame));
                    BOOST_TEST(isApart(layout.maximizeButton, layout.heading));
                    BOOST_TEST(isApart(layout.maximizeButton, layout.closeButton));
                    BOOST_TEST(layout.maximizeButton.top == layout.heading.top);
                    BOOST_TEST(layout.maximizeButton.left >= layout.heading.right);
                    for(const Rect& row : layout.legend)
                    {
                        BOOST_TEST(isInside(row, layout.frame));
                        BOOST_TEST(row.top >= layout.sheet.bottom);
                    }
                }
                // Maximized: the screen less the margin all round, in its middle
                BOOST_TEST((large.frame == farView::getMaximizedFrame(screen, standard.frame.getSize())));
                BOOST_TEST(large.frame.left == static_cast<int>(screen.x) - large.frame.right);
                // All the room won goes to the sheet, the buttons keep their size and place in the window
                BOOST_TEST(large.sheet.getSize() - standard.sheet.getSize()
                           == large.frame.getSize() - standard.frame.getSize());
                for(size_t i = 0; i < large.timeButtons.size(); ++i)
                {
                    BOOST_TEST(large.timeButtons[i].getSize() == standard.timeButtons[i].getSize());
                    BOOST_TEST(large.timeButtons[i].getOrigin() - large.frame.getOrigin()
                               == standard.timeButtons[i].getOrigin() - standard.frame.getOrigin());
                }
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(TheWindowUnfoldsFromItsTitleBarInAFifthOfASecond)
{
    using std::chrono::milliseconds;
    // Real time, quick at first and slowing down to the end
    BOOST_TEST(statistics::getOpening(milliseconds(0)) == 0.f);
    const float half = statistics::getOpening(milliseconds(100));
    BOOST_TEST(half > 0.75f);
    BOOST_TEST(half < 1.f);
    BOOST_TEST(statistics::getOpening(milliseconds(200)) == 1.f);
    BOOST_TEST(statistics::getOpening(milliseconds(5000)) == 1.f);
    // The frame grows from the bottom of the title bar down to its whole height, its top and width stay
    const Rect frame(Position(300, 100), Extent(436, 270));
    BOOST_TEST((statistics::getUnfoldedFrame(frame, 132, 0.f) == Rect(Position(300, 100), Extent(436, 32))));
    BOOST_TEST((statistics::getUnfoldedFrame(frame, 132, 0.5f) == Rect(Position(300, 100), Extent(436, 151))));
    BOOST_TEST((statistics::getUnfoldedFrame(frame, 132, 1.f) == frame));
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

BOOST_AUTO_TEST_CASE(TheButtonOfTheStatisticsStandsWideAtTheBottomOrUnderTheMilitarySettings)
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
            // The goods and the workshops: wide at the bottom of the window, under all else
            const Rect& goodsButton = goods.statisticsButton;
            BOOST_TEST(isInside(goodsButton, goods.frame));
            BOOST_TEST(goodsButton.top >= goods.transportButton.bottom);
            BOOST_TEST((goodsButton.getSize() == farView::panels::STATISTICS_BUTTON_SIZE));
            const farView::goodsPanel::Hit goodsHit =
              farView::goodsPanel::getHit(goods, goodsButton.getOrigin() + Position(goodsButton.getSize() / 2u));
            BOOST_TEST(goodsHit.isStatisticsButton);
            BOOST_TEST(!goodsHit.depth);
            BOOST_TEST(!goodsHit.isTransportButton);

            // The military: under its settings
            const farView::militaryPanel::Layout military = farView::militaryPanel::getLayout(screen, allSettings);
            const Rect& militaryButton = military.statisticsButton;
            BOOST_TEST(isInside(militaryButton, military.frame));
            BOOST_TEST(militaryButton.top > military.buildingsHeading.bottom);
            const farView::militaryPanel::Hit militaryHit = farView::militaryPanel::getHit(
              military, militaryButton.getOrigin() + Position(militaryButton.getSize() / 2u));
            BOOST_TEST(militaryHit.isStatistics);
            BOOST_TEST(!militaryHit.type);

            const farView::economyPanel::Layout economy = farView::economyPanel::getLayout(screen, workshops);
            const Rect& economyButton = economy.statisticsButton;
            BOOST_TEST(isInside(economyButton, economy.frame));
            BOOST_TEST(economyButton.top >= economy.cells.back().rect.bottom);
            BOOST_TEST((economyButton.getSize() == farView::panels::STATISTICS_BUTTON_SIZE));
            const farView::economyPanel::Hit economyHit = farView::economyPanel::getHit(
              economy, economyButton.getOrigin() + Position(economyButton.getSize() / 2u));
            BOOST_TEST(economyHit.isStatistics);
            BOOST_TEST(!economyHit.isHeading);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
