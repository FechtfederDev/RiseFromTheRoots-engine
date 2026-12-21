// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/StatisticTypes.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

class GamePlayer;

/// The statistics of the own player as one window of the far view, opened by a small button in the first heading of
/// the window at the left of each view (goods, military, workshops; the building sites alone have none). Each view
/// shows its own charts out of the statistics the game keeps for the statistics window (iwStatistics) and the
/// merchandise statistics (iwMerchandiseStatistics): the military the size of the country, the military strength and
/// the enemies vanquished, the goods and roads the goods in stock, the gold and the goods produced of the goods chosen
/// in the window of the goods, the workshops the productivity, the buildings and the inhabitants. Only the figures of
/// the player of the view, read through the const getters of the player: the window changes nothing of the game.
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

/// Most curves in the chart of the goods produced (as many as the goods of a category of the window of the goods have
/// groups: the metals)
constexpr unsigned MAX_CURVES = 5;

/// A chart of the window: a category of the statistics of the player, or the goods produced of groups of goods with a
/// curve each
struct Chart
{
    std::optional<StatisticType> category;
    std::vector<MerchandiseGroup> produced;
    bool operator==(const Chart&) const = default;
};
/// The charts of a view, top down; for the goods and roads the goods produced of the groups of goods (at most
/// MAX_CURVES, none if no good counts); none for the building sites, which have no window at the left
std::vector<Chart> getCharts(View view, const std::vector<GoodType>& goods);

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
    bool operator==(const Scale&) const = default;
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

/// A chart in the window: its picture, its name and the value now over the sheet with the curves; the chart of the
/// goods produced shows the picture of each group with the colour of its curve instead of a value
struct ChartBox
{
    Chart chart;
    Rect picture;
    Rect heading;
    Rect value;
    std::vector<Rect> legend;
    Rect sheet;
};
/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    /// The cross in the top left corner that closes the window, as in the windows of the game
    Rect closeButton;
    Rect heading;
    std::array<Rect, TIMES.size()> timeButtons;
    std::vector<ChartBox> charts;
};
/// The window for the charts on a screen of this size, right of a window of the views whose right edge is at
/// leftWindowRight (none: at the left edge of the screen), in the middle of the height
Layout getLayout(const Extent& screenSize, const std::vector<Chart>& charts, std::optional<int> leftWindowRight);

/// The time the window shows: shown state of the interface for the session, nothing of the game; 15 minutes at first
StatisticTime getTime();
void setTime(StatisticTime time);
/// The window is open: shown state of the interface for the session; closed at first
bool isOpen();
/// Opens or closes the window; opening it closes the windows of the distribution and of the transport, which stand at
/// the same place
void setOpen(bool open);
/// True while the window is shown: while it is open, in each view with a window at the left (not with the building
/// sites alone)
bool isShown();
/// Draws the window with the figures of player, if it is shown
void draw(const GamePlayer& player);
/// Closes the window (its cross) or chooses the time of a button; true if the press is inside the window (it is used
/// up)
bool onLeftDown(const Position& pos);

/// The small button that opens and closes the window: at the right end of the first heading of the window at the left
/// of each view, as high as that heading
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
