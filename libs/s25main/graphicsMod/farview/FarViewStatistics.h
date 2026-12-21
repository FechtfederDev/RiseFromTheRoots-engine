// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewWindowPlace.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/StatisticTypes.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class GamePlayer;
class GameWorldBase;

/// The statistics as one window of the far view, opened by a small button in the first heading of the window at the
/// left of each view (goods, military, workshops; the building sites alone have none). Each view draws all its graphs
/// into one chart out of the statistics the game keeps for the statistics window (iwStatistics) and the merchandise
/// statistics (iwMerchandiseStatistics): the military the size of the country, the military strength and the enemies
/// vanquished, the goods and roads the goods produced of the goods chosen in the window of the goods, the workshops the
/// productivity, the buildings and the inhabitants. A button per category shows that category for each player the
/// statistics window shows too. Read through the const getters of the players: the window changes nothing of the game.
namespace graphicsMod::farView::statistics {

/// The groups of goods the merchandise statistics of the game counts, in its order
enum class MerchandiseGroup : uint8_t
{
    Wood,
    Boards,
    Stones,
    Food,
    Water,
    Beer,
    Coal,
    IronOre,
    Gold,
    Iron,
    Coins,
    Tools,
    Weapons,
    Boats
};
constexpr unsigned NUM_MERCHANDISE_GROUPS = 14;
static_assert(NUM_MERCHANDISE_GROUPS == NUM_STAT_MERCHANDISE_TYPES);

/// The group in which the merchandise statistics counts a good when it is produced (GamePlayer::
/// increaseMerchandiseStatistic), none for a good it does not count
std::optional<MerchandiseGroup> getMerchandiseGroup(GoodType good);
/// The groups of the goods, each once, in the order of the groups
std::vector<MerchandiseGroup> getMerchandiseGroups(const std::vector<GoodType>& goods);

/// Most curves of the goods produced in the chart (as many as the goods of a category of the window of the goods have
/// groups: the metals)
constexpr unsigned MAX_CURVES = 5;

/// A curve of the chart: a category of the statistics window (iwStatistics) for a player, or the goods of a group the
/// player produced (the merchandise statistics, iwMerchandiseStatistics, which the game shows only to the own player)
struct Curve
{
    std::optional<StatisticType> category;
    MerchandiseGroup group = MerchandiseGroup::Wood;
    unsigned char player = 0;
    bool operator==(const Curve& rhs) const
    {
        return category == rhs.category && group == rhs.group && player == rhs.player;
    }
    bool operator!=(const Curve& rhs) const { return !(*this == rhs); }
};
/// The one chart of a view with all its curves
struct Chart
{
    std::vector<Curve> curves;
    /// All curves count the same thing and share one scale; else each curve runs over its own range, so their forms
    /// can be compared, and the values stand in the legend
    bool isShared = true;
    /// Some goods chosen are counted by no statistics of the game (flour, grain, ham, ...)
    bool hasUncountedGoods = false;
    bool operator==(const Chart& rhs) const
    {
        return curves == rhs.curves && isShared == rhs.isShared && hasUncountedGoods == rhs.hasUncountedGoods;
    }
    bool operator!=(const Chart& rhs) const { return !(*this == rhs); }
};
/// The categories of the statistics window a view compares between the players, each with a button over the chart:
/// the military the size of the country, the military strength and the enemies vanquished, the workshops the
/// productivity, the buildings and the inhabitants, the goods and roads the goods in stock and, with the coins among
/// the goods chosen, the gold; none for the building sites, which have no window at the left
std::vector<StatisticType> getCategories(View view, const std::vector<GoodType>& goods);
/// The players whose statistics the statistics window shows to the player viewer, in their order: all players in a
/// replay, else as the addon of the visibility of the statistics says (all, the allies, the own player alone)
std::vector<unsigned char> getShownPlayers(const GameWorldBase& world, unsigned char viewer, bool isReplay);
/// The chart of a view. Without a focus all graphs of the view of the own player in one chart: the categories of the
/// view, for the goods and roads the goods produced of the groups of the goods chosen (at most MAX_CURVES; the goods in
/// stock if none of them counts) and the gold if the coins are chosen. With the focus on a category of the view its
/// curve for each of the players shown, the own player first, on one scale.
Chart getChart(View view, const std::vector<GoodType>& goods, std::optional<StatisticType> focus,
               unsigned char ownPlayer, const std::vector<unsigned char>& shownPlayers);

/// The places of the steps of a series of the statistics from the oldest to the newest, the newest at currentIndex as
/// the statistics window reads them
std::array<unsigned, NUM_STAT_STEPS> getStepIndices(unsigned currentIndex);
/// The values of a category of the statistics of the player over the time, from the oldest to the newest
std::vector<unsigned> getValues(const GamePlayer& player, StatisticTime time, StatisticType category);
/// The goods of a group the player produced in each step of the time, from the oldest to the newest
std::vector<unsigned> getProduced(const GamePlayer& player, StatisticTime time, MerchandiseGroup group);
/// The values at the bottom and at the top of a chart
struct Scale
{
    unsigned low, high;
    bool operator==(const Scale& rhs) const { return low == rhs.low && high == rhs.high; }
    bool operator!=(const Scale& rhs) const { return !(*this == rhs); }
};
/// The lowest and the highest of the values, so a small chart shows how they change (the statistics window does so
/// with its option to scale the statistics); apart by at least 1 as there, nothing at all gives 0 to 1
Scale getScale(const std::vector<std::vector<unsigned>>& series);
/// The points of a curve through the values in the area: the oldest at its left, the newest at its right, the low of
/// the scale at its bottom and the high at its top
std::vector<DrawPoint> getCurve(const std::vector<unsigned>& values, const Rect& area, const Scale& scale);

/// The time the window shows, with a button each as in the statistics window
constexpr std::array<StatisticTime, 4> TIMES = {StatisticTime::T15Minutes, StatisticTime::T1Hour,
                                                StatisticTime::T4Hours, StatisticTime::T16Hours};

/// A scale with round marks: from its low to its high in steps of 1, 2 or 5 times a power of ten
struct Axis
{
    Scale scale;
    unsigned step;
    bool operator==(const Axis& rhs) const { return scale == rhs.scale && step == rhs.step; }
    bool operator!=(const Axis& rhs) const { return !(*this == rhs); }
};
/// The scale widened to whole steps, the smallest round step that leaves at most maxSteps steps
Axis getAxis(const Scale& scale, unsigned maxSteps);

/// The game time of a step of each time of the statistics in seconds: the game takes a step every 30 seconds
/// (Game::runGF), each longer time every fourth step of the next shorter one
unsigned getStepSeconds(StatisticTime time);
/// The game time of the oldest and of the newest value of a series in seconds since the start of the game (the oldest
/// before the start in a young game)
struct TimeSpan
{
    int oldest, newest;
    bool operator==(const TimeSpan& rhs) const { return oldest == rhs.oldest && newest == rhs.newest; }
    bool operator!=(const TimeSpan& rhs) const { return !(*this == rhs); }
};
/// The time span of a series of the time at the game frame currentGF; counters are those of the statistics of each
/// time (the steps since its last value went to the next longer time)
TimeSpan getTimeSpan(StatisticTime time, unsigned currentGF, const std::array<unsigned, TIMES.size()>& counters);
/// The game times of the marks of the time axis in seconds: the whole multiples of the smallest round step (30 seconds
/// to 16 hours) that keeps them at least minDistance apart on an axis width long, none before the start of the game
std::vector<int> getTimeMarks(const TimeSpan& span, int width, int minDistance);
/// A game time as hours and minutes, with seconds if it has any: 1:05, 0:12:30
std::string getTimeText(int seconds);

/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    /// The cross in the top left corner that closes the window, as in the windows of the game
    Rect closeButton;
    /// The button at the right end of the heading that draws the window as large as it gets and back
    Rect maximizeButton;
    Rect heading;
    std::array<Rect, TIMES.size()> timeButtons;
    /// The button of all graphs of the view and one per category of the view, with the picture of the statistics
    /// window; a category shows its curve for each player shown
    Rect allButton;
    std::vector<StatisticType> categories;
    std::vector<Rect> categoryButtons;
    Chart chart;
    /// The sheet with the curves
    Rect sheet;
    /// A row under the sheet for each curve: the stroke in its colour, its picture or player, its name and its value
    std::vector<Rect> legend;
    /// The note under the legend that some goods chosen have no statistics
    std::optional<Rect> note;
};
/// The window for the chart and the categories on a screen of this size, right of a window of the views whose right
/// edge is at leftWindowRight (none: at the left edge of the screen), in the middle of the height, unless the player
/// moved it to place or drew it larger (the room goes to the sheet, at least the size of the content)
Layout getLayout(const Extent& screenSize, const std::vector<StatisticType>& categories, const Chart& chart,
                 std::optional<int> leftWindowRight, const WindowPlace& place = WindowPlace());
/// The category the chart of a view shows for each player, none for all graphs of the view: shown state of the
/// interface for the session, none at first
std::optional<StatisticType> getFocus(View view);
void setFocus(View view, std::optional<StatisticType> focus);

/// How far the window has unfolded from its title bar since it opened, from 0 to 1, slowing down to the end
float getOpening(std::chrono::milliseconds sinceOpened);
/// The frame of the window unfolding: from the top of frame down to the bottom of its title bar at the opening 0, the
/// whole frame at 1
Rect getUnfoldedFrame(const Rect& frame, int titleBarBottom, float opening);

/// The time the window shows: shown state of the interface for the session, nothing of the game; 15 minutes at first
StatisticTime getTime();
void setTime(StatisticTime time);
/// The window is open: shown state of the interface for the session; closed at first
bool isOpen();
/// Opens or closes the window; opening it closes the windows of the distribution and of the transport, which stand at
/// the same place, and lets it unfold in real time
void setOpen(bool open);
/// True while the window is shown: while it is open, in each view with a window at the left (not with the building
/// sites alone)
bool isShown();
/// True while the window is shown as large as it gets: it covers the windows at the left of the views, which are then
/// not shown
bool coversLeftWindows();
/// Draws the window with the figures of player, if it is shown
void draw(const GamePlayer& player);
/// Closes the window (its cross), maximizes it (its button) or switches back, begins to move it by its title bar or to
/// draw it larger at an edge or a corner, chooses the time or the category of a button or of a row of the legend; true
/// if the press is inside the window (it is used up)
bool onLeftDown(const Position& pos, const GamePlayer& player);
/// Moves the window or its edge with the mouse while it is dragged; true while it is
bool onMouseMove(const Position& pos);
/// Lets go of the window; the second click of a double click on the title bar maximizes it or switches back. True if
/// the window was dragged.
bool onLeftUp(const Position& pos, bool isDoubleClick, const GamePlayer& player);

/// The small button that opens and closes the window: at the right end of the first heading of the window of the
/// military view, as high as that heading (the windows of the goods and of the workshops have
/// panels::drawStatisticsButton at their bottom instead)
struct HeadingRow
{
    /// The heading, left of the button
    Rect heading;
    Rect button;
};
HeadingRow getHeadingRow(const Rect& row);
/// Draws the button: the picture of the statistics in the menu of the game, marked while the window is open; keeps it
/// for its tooltip in this frame
void drawButton(const Rect& button);
/// The tooltip of the button drawn in this frame while the mouse is over it; called after all windows of the views, so
/// it stays over those beside the window of the button
void drawButtonTooltip();

} // namespace graphicsMod::farView::statistics
