// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "graphicsMod/course/CourseMap.h"
#include "graphicsMod/course/CourseStatistics.h"
#include "graphicsMod/course/GameCourse.h"
#include "ingameWindows/IngameWindow.h"
#include <array>
#include <optional>
#include <string>
#include <vector>

class GameWorldBase;

/// The window at the end of a game: on its first tab the realms grow on the map from the start to the end, over a
/// chart of the land of the players in which the time can be chosen, on its second tab the statistics of the players
namespace graphicsMod::gameCourse {

/// The size of the content of the window on a screen of this size
Extent getContentSize(const Extent& screenSize);

struct Layout
{
    std::array<Rect, 2> tabs;
    /// The names of the winners, right of the tabs
    Rect winners;
    /// The part that changes with the tab
    Rect body;
    /// The parts of the body with the map: the map, the chart under it and at their right the time and the players
    Rect map;
    Rect chart;
    Rect side;
    /// The row of the buttons under the body
    Rect foot;
};
/// The parts of the content of the window for a map of this aspect
Layout getLayout(const Rect& content, float mapAspect);

struct FittedText
{
    std::string text;
    float size;
};
/// Size of the portrait of a player in a room of this height, in the proportions of the portraits of the game
Extent getPortraitSize(int height);

/// The line of the winners for this room right of the tabs: smaller if it is too long, then shortened with an ellipsis
FittedText fitWinnerText(const std::string& text, float room);

class CourseWindow : public IngameWindow
{
public:
    CourseWindow(const GameWorldBase& world, Course course, const std::vector<unsigned>& winners);

    enum class Tab : unsigned
    {
        Map,
        Statistics
    };
    Tab getTab() const { return tab_; }
    void setTab(Tab tab);
    /// The time of the game shown on the map
    unsigned getShownGF() const { return playback_.getGF(); }
    bool isPlaying() const { return isPlaying_; }
    /// The parts of the window where it stands now
    Layout getCurrentLayout() const;

    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    /// Goes on with the time since the last image
    void msgPaintBefore() override;

protected:
    void msgButtonClick(unsigned ctrlId) override;
    void drawContent() override;

private:
    struct Player
    {
        unsigned id;
        std::string name;
        std::string nation;
        uiTokens::Rgba color;
        unsigned portraitIndex;
        bool isWinner;
    };

    /// Shows the map at this part (0..1) of the course
    void setPosition(double position);
    void setPlaying(bool playing);
    /// Chooses the time at this place of the chart
    void choosePosition(int x);
    void drawMapTab(const Layout& layout);
    void drawChart(const Rect& chart) const;
    void drawSide(const Rect& side) const;
    void drawStatisticsTab(const Rect& body) const;
    void drawTableHead(const Rect& head, int nameWidth, int columnWidth) const;

    const Course course_;
    std::vector<Player> players_;
    std::string winnerText_;
    Playback playback_;
    CourseMap map_;
    LandCurve curve_;
    std::vector<Row> rows_;
    Tab tab_ = Tab::Map;
    double position_ = 0.;
    bool isPlaying_ = true;
    /// The land fades while the course runs and after its end; a time chosen or held is shown as it is at once
    bool isFading_ = true;
    /// The part (0..1) of the fade of the land that passed since the last image
    float fadeStep_ = 1.f;
    bool isChoosing_ = false;
    std::optional<unsigned> lastTicks_;
};

} // namespace graphicsMod::gameCourse
