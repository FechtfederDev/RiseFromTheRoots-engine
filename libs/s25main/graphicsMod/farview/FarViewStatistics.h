// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewStatisticsSheet.h"
#include "graphicsMod/farview/FarViewWindowPlace.h"
#include "graphicsMod/ui/UiTokens.h"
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

/// The statistics as one window of the far view, opened by a button in the window at the left of each view (goods,
/// military, workshops; the building sites alone have none). At its left a list of the players the statistics window
/// of the game (iwStatistics) shows, each switched on and off by a click; at its right a chart of one of the three
/// graphs of the view out of the statistics the game keeps for the statistics window and the merchandise statistics
/// (iwMerchandiseStatistics): the military the size of the country, the military strength and the enemies vanquished,
/// the workshops the productivity, the buildings and the inhabitants, the goods and roads the goods produced of the
/// goods chosen in the window of the goods, the goods in stock and the gold; under the chart the time it covers. Read
/// through the const getters of the players: the window changes nothing of the game.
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

/// A graph of a view to choose over its chart: a category of the statistics window (iwStatistics) for each player
/// switched on, or without a category the goods the own player produced of the groups of the goods chosen (the
/// merchandise statistics, iwMerchandiseStatistics, which the game shows only to the own player)
struct Graph
{
    std::optional<StatisticType> category;
    bool operator==(const Graph& rhs) const { return category == rhs.category; }
    bool operator!=(const Graph& rhs) const { return !(*this == rhs); }
};
/// The graphs of a sheet, in the order of their buttons: the military the size of the country, the military strength
/// and the enemies vanquished, the goods the goods produced and the goods in stock, and with the coins among the goods
/// chosen the gold, the workshops the productivity, the buildings and the inhabitants, then the goods they produce
std::vector<Graph> getGraphs(Sheet sheet, bool hasCoins);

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
/// The chart of a graph with all its curves on one scale
struct Chart
{
    std::vector<Curve> curves;
    /// Some goods chosen are counted by no statistics of the game (flour, grain, ham, ...)
    bool hasUncountedGoods = false;
    bool operator==(const Chart& rhs) const
    {
        return curves == rhs.curves && hasUncountedGoods == rhs.hasUncountedGoods;
    }
    bool operator!=(const Chart& rhs) const { return !(*this == rhs); }
};
/// The players whose statistics the statistics window shows to the player viewer, in their order: all players in a
/// replay, else as the addon of the visibility of the statistics says (all, the allies, the own player alone)
std::vector<unsigned char> getShownPlayers(const GameWorldBase& world, unsigned char viewer, bool isReplay);
/// The chart of a graph for the players switched on, in their order. A category: its curve for each of them, the own
/// player first. The goods produced: a curve for each group of the goods chosen (at most MAX_CURVES), if the own player
/// is switched on.
Chart getChart(const Graph& graph, const std::vector<GoodType>& goods, unsigned char ownPlayer,
               const std::vector<unsigned char>& players);

/// The colour of the curves of a player of this colour, the own player as the others, as in the statistics window of
/// the game: opaque
uiTokens::Rgba getPlayerCurveColor(unsigned playerColor);
/// The colour of the curve at index of the chart: a curve of a category in the colour of its player (playerColor), the
/// groups of the goods produced in the metals of the plan look one by one
uiTokens::Rgba getCurveColor(const Chart& chart, size_t index, unsigned playerColor);
/// A row of the list at the right of the window: a player shown, under the own player the groups of the goods it
/// produced while the chart shows them
struct ListEntry
{
    unsigned char player = 0;
    std::optional<MerchandiseGroup> group;
    bool operator==(const ListEntry& rhs) const { return player == rhs.player && group == rhs.group; }
    bool operator!=(const ListEntry& rhs) const { return !(*this == rhs); }
};
/// The list of the players shown, the own player first, and under it the groups of the curves of the goods produced
std::vector<ListEntry> getList(const Chart& chart, unsigned char ownPlayer,
                               const std::vector<unsigned char>& shownPlayers);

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
    /// The list at the right of the chart: a row per entry with the stroke in the colour of its curve, its name and its
    /// value now
    std::vector<ListEntry> list;
    std::vector<Rect> rows;
    /// A button per graph of the view over the chart
    std::vector<Graph> graphs;
    std::vector<Rect> graphButtons;
    Chart chart;
    /// The sheet with the curves, left of the list
    Rect sheet;
    /// The note under the sheet that some goods chosen have no statistics
    std::optional<Rect> note;
    /// The buttons of the time under the sheet
    std::array<Rect, TIMES.size()> timeButtons;
};
/// The window for the list, the graphs and the chart on a screen of this size, right of a window of the views whose
/// right edge is at leftWindowRight (none: at the left edge of the screen), in the middle of the height, unless the
/// player moved it to place or drew it larger (the room goes to the sheet, at least the size of the content)
Layout getLayout(const Extent& screenSize, const std::vector<Graph>& graphs, const std::vector<ListEntry>& list,
                 const Chart& chart, std::optional<int> leftWindowRight, const WindowPlace& place = WindowPlace());
/// The graph the chart of a sheet shows: shown state of the interface for the session, the first graph of the sheet
/// at first
Graph getGraph(Sheet sheet, bool hasCoins);
/// Chooses one of the graphs of the sheet
void setGraph(Sheet sheet, const Graph& graph);
/// The player has his curves in the chart: shown state of the interface for the session, all players at first; a click
/// on his row in the list switches them on and off
bool isPlayerOn(unsigned char player);
void setPlayerOn(unsigned char player, bool isOn);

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
/// draw it larger at an edge or a corner, chooses the graph or the time of a button, switches a player of the list on
/// or off; true if the press is inside the window (it is used up)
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
