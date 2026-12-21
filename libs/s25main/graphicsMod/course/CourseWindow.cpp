// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/course/CourseWindow.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "WindowManager.h"
#include "controls/ctrlTextButton.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTable.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "helpers/strUtils.h"
#include "ingameWindows/iwEndgame.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "world/GameWorldBase.h"
#include "gameData/NationConsts.h"
#include "gameData/PortraitConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace graphicsMod::gameCourse {

namespace {
    namespace panels = farView::panels;
    namespace tok = uiTokens;

    enum
    {
        ID_PLAY,
        ID_CONTINUE,
        ID_END_GAME
    };

    /// Time from the start of the course to its end
    constexpr double PLAY_TIME_MS = 30000.;
    /// Time in which the land fades over to its new owner
    constexpr double FADE_TIME_MS = 500.;
    /// Land just taken lights up for this part of the course
    constexpr double FLASH_PART = 0.02;

    constexpr Extent MAX_CONTENT_SIZE(1060, 660);
    /// Free space round the window: its frame, and the bar of the game at the bottom
    constexpr Extent SCREEN_ROOM(60, 150);
    constexpr int PAD = 10;
    constexpr int TAB_WIDTH = 170;
    constexpr int SIDE_WIDTH = 230;
    constexpr int FOOT_HEIGHT = 24;
    constexpr int BUTTON_WIDTH = 150;
    constexpr int MIN_CHART_HEIGHT = 48;
    constexpr int MAX_CHART_HEIGHT = 150;
    /// Room for the times under the chart
    constexpr int CHART_LABEL_HEIGHT = 16;
    /// More points than that the curves of the chart cannot show
    constexpr unsigned MAX_CHART_POINTS = 400;
    constexpr float CHART_ALPHA = 0.7f;

    constexpr float TIME_TEXT_SIZE = 26.f;
    constexpr float WINNER_TEXT_SIZE = 18.f;
    /// The names of many winners get smaller down to the size of the players beside the map
    constexpr float MIN_WINNER_TEXT_SIZE = panels::ROW_TEXT_SIZE;
    constexpr int MAX_PLAYER_ROW_HEIGHT = 46;
    /// A lower row has no second line
    constexpr int MIN_TWO_LINE_HEIGHT = 34;
    /// Distance of the two lines of a player
    constexpr int LINE_HEIGHT = 16;
    constexpr int SHARE_WIDTH = 44;
    /// The portraits of the game are pictures of this size
    constexpr Extent PORTRAIT_SIZE(34, 47);
    constexpr int PORTRAIT_GAP = 6;
    /// The bar in the colour of a player beside the portrait
    constexpr int PLAYER_BAR_WIDTH = 6;
    /// Space between the rows of the players beside the map
    constexpr int PLAYER_ROW_GAP = 6;
    /// Players without land stand back
    constexpr float FALLEN_ALPHA = 0.44f;
    constexpr int MAX_TABLE_ROW_HEIGHT = 26;
    constexpr int NAME_COLUMN_WIDTH = 230;
    /// With many players the names of the rows leave them more room
    constexpr int NARROW_NAME_COLUMN_WIDTH = 190;
    constexpr int MIN_VALUE_COLUMN_WIDTH = 120;
    /// Two players fill the table
    constexpr int MAX_VALUE_COLUMN_WIDTH = 405;
    constexpr int COLUMN_GAP = 8;
    /// In a narrower column the portrait stands beside the name only, the nation has the whole width
    constexpr int MIN_LARGE_PORTRAIT_COLUMN_WIDTH = 110;
    constexpr int TABLE_HEAD_HEIGHT = 40;
    constexpr int NOTE_HEIGHT = 18;

    std::string getWinnerText(const std::vector<std::string>& names)
    {
        return std::string(names.size() > 1 ? _("The winners:") : _("The winner:")) + " "
               + helpers::join(names, ", ", _(" and "));
    }

    std::vector<tok::Rgba> getPlayerColors(const GameWorldBase& world)
    {
        std::vector<tok::Rgba> colors;
        for(unsigned i = 0; i < world.getNumPlayers(); ++i)
        {
            tok::Rgba color = tok::fromArgb(world.getPlayer(i).color);
            color.a = 0xff;
            colors.push_back(color);
        }
        return colors;
    }

    void drawLabel(const float size, const DrawPoint& pos, const std::string& text, const FontStyle style,
                   const tok::Rgba color)
    {
        panels::drawText(uiFont::Face::Text, size, pos, text, style, color);
    }

    void drawPortrait(const unsigned portraitIndex, const Rect& box)
    {
        RTTR_Assert(portraitIndex < Portraits.size());
        const PortraitInfo& portrait = Portraits[portraitIndex];
        if(ITexture* texture = LOADER.getTextureN(portrait.resourceId, portrait.resourceIndex))
            panels::drawFittedPicture(*texture, box);
    }
} // namespace

Extent getContentSize(const Extent& screenSize)
{
    return elMin(MAX_CONTENT_SIZE, screenSize - elMin(SCREEN_ROOM, screenSize));
}

Layout getLayout(const Rect& content, const float mapAspect)
{
    Layout layout;
    const int left = content.left + PAD, right = content.right - PAD;
    const int width = right - left;
    int y = content.top + PAD;
    const int tabWidth = std::min(TAB_WIDTH, width / 3);
    layout.tabs[0] = Rect(Position(left, y), Extent(tabWidth, panels::TAB_HEIGHT));
    layout.tabs[1] = Rect(Position(left + tabWidth, y), Extent(tabWidth, panels::TAB_HEIGHT));
    const int winnersLeft = left + 2 * tabWidth + PAD;
    layout.winners = Rect(Position(winnersLeft, y), Extent(right - winnersLeft, panels::TAB_HEIGHT));
    y += panels::TAB_HEIGHT + PAD;
    const int footTop = content.bottom - PAD - FOOT_HEIGHT;
    layout.foot = Rect(Position(left, footTop), Extent(width, FOOT_HEIGHT));
    const int bodyHeight = footTop - PAD - y;
    layout.body = Rect(Position(left, y), Extent(width, bodyHeight));

    layout.side = Rect(Position(right - SIDE_WIDTH, y), Extent(SIDE_WIDTH, bodyHeight));
    const int roomWidth = width - SIDE_WIDTH - PAD;
    const int roomHeight = bodyHeight - PAD - MIN_CHART_HEIGHT;
    const int mapWidth = std::min(roomWidth, static_cast<int>(static_cast<float>(roomHeight) * mapAspect));
    const int mapHeight = static_cast<int>(static_cast<float>(mapWidth) / mapAspect);
    layout.map = Rect(Position(left + (roomWidth - mapWidth) / 2, y), Extent(mapWidth, mapHeight));
    const int chartTop = layout.map.bottom + PAD;
    layout.chart =
      Rect(Position(left, chartTop), Extent(roomWidth, std::min(MAX_CHART_HEIGHT, layout.body.bottom - chartTop)));
    return layout;
}

Extent getPortraitSize(const int height)
{
    const unsigned portraitHeight = std::clamp(height, 1, static_cast<int>(PORTRAIT_SIZE.y));
    return Extent(std::max(1u, PORTRAIT_SIZE.x * portraitHeight / PORTRAIT_SIZE.y), portraitHeight);
}

FittedText fitWinnerText(const std::string& text, const float room)
{
    constexpr uiFont::Face face = uiFont::Face::Title;
    float size = WINNER_TEXT_SIZE;
    while(size > MIN_WINNER_TEXT_SIZE && uiTheme::getLabelWidth(face, size, text).value_or(0.f) > room)
        size = std::max(MIN_WINNER_TEXT_SIZE, size - 1.f);
    return {uiTable::fitLabel(size, text, room, face), size};
}

CourseWindow::CourseWindow(const GameWorldBase& world, Course course, const std::vector<unsigned>& winners)
    : IngameWindow(CGI_VICTORY, IngameWindow::posCenter, Extent(0, 0), _("End of game"), LOADER.getImageN("io", 5),
                   false, CloseBehavior::NoRightClick),
      course_(std::move(course)), playback_(course_), map_(world, getPlayerColors(world)),
      curve_(getLandCurve(course_, MAX_CHART_POINTS))
{
    const std::vector<unsigned> playerIds = getPlayers(world);
    const std::vector<tok::Rgba> colors = getPlayerColors(world);
    std::vector<std::string> winnerNames;
    for(const unsigned id : playerIds)
    {
        const GamePlayer& player = world.getPlayer(id);
        const bool isWinner = helpers::contains(winners, id);
        players_.push_back(
          {id, player.name, _(NationNames[player.nation]), colors[id], player.portraitIndex, isWinner});
        if(isWinner)
            winnerNames.push_back(player.name);
    }
    winnerText_ = getWinnerText(winnerNames);
    rows_ = getRows(world, course_, playerIds, winners);

    setIwSize(getContentSize(VIDEODRIVER.getRenderSize()));
    moveToCenter();
    const Layout layout = getLayout(Rect(DrawPoint(contentOffset), getIwSize()), map_.getAspect());
    const DrawPoint foot = layout.foot.getOrigin();
    const Extent buttonSize(BUTTON_WIDTH, FOOT_HEIGHT);
    addTextButton(ID_PLAY, foot, buttonSize, TextureColor::Grey, "", NormalFont);
    addTextButton(ID_CONTINUE, DrawPoint(layout.foot.right - 2 * BUTTON_WIDTH - PAD, foot.y), buttonSize,
                  TextureColor::Grey, _("Continue game"), NormalFont);
    addTextButton(ID_END_GAME, DrawPoint(layout.foot.right - BUTTON_WIDTH, foot.y), buttonSize, TextureColor::Red1,
                  _("End game"), NormalFont);
    setPlaying(true);
}

Layout CourseWindow::getCurrentLayout() const
{
    return getLayout(Rect(getDrawPos() + DrawPoint(contentOffset), getIwSize()), map_.getAspect());
}

void CourseWindow::setTab(const Tab tab)
{
    tab_ = tab;
    isChoosing_ = false;
    getCtrl<ctrlTextButton>(ID_PLAY)->setVisible(tab == Tab::Map);
}

void CourseWindow::setPlaying(const bool playing)
{
    isPlaying_ = playing;
    isFading_ = playing;
    std::string name = _("Pause");
    if(!playing)
        name = position_ >= 1. ? _("Play again") : _("Go on");
    getCtrl<ctrlTextButton>(ID_PLAY)->setText(name);
}

void CourseWindow::setPosition(const double position)
{
    position_ = std::clamp(position, 0., 1.);
    const unsigned start = course_.getStartGF();
    playback_.seek(start + static_cast<unsigned>(std::lround(position_ * (course_.endGF - start))));
}

void CourseWindow::msgPaintBefore()
{
    IngameWindow::msgPaintBefore();
    if(tab_ != Tab::Map)
    {
        lastTicks_.reset();
        fadeStep_ = 0.f;
        return;
    }
    const unsigned ticks = VIDEODRIVER.getTickCount();
    const double elapsed = lastTicks_ ? ticks - *lastTicks_ : 0u;
    lastTicks_ = ticks;
    if(isPlaying_)
    {
        setPosition(position_ + elapsed / PLAY_TIME_MS);
        if(position_ >= 1.)
        {
            setPlaying(false);
            // (the last changes of the land fade on)
            isFading_ = true;
        }
    }
    fadeStep_ = isFading_ ? static_cast<float>(std::min(1., elapsed / FADE_TIME_MS)) : 1.f;
}

void CourseWindow::choosePosition(const int x)
{
    const Rect chart = getCurrentLayout().chart;
    setPosition(static_cast<double>(x - chart.left) / std::max(1u, chart.getSize().x));
    setPlaying(false);
}

void CourseWindow::msgButtonClick(const unsigned ctrlId)
{
    switch(ctrlId)
    {
        case ID_PLAY:
            if(!isPlaying_ && position_ >= 1.)
                setPosition(0.);
            setPlaying(!isPlaying_);
            break;
        case ID_CONTINUE: close(); break;
        case ID_END_GAME:
            WINDOWMANAGER.replaceWindow(std::make_unique<iwEndgame>());
            close();
            break;
        default: break;
    }
}

bool CourseWindow::msgLeftDown(const MouseCoords& mc)
{
    if(!isMinimized())
    {
        const Layout layout = getCurrentLayout();
        for(const Tab tab : {Tab::Map, Tab::Statistics})
        {
            if(isPointInRect(mc.pos, layout.tabs[static_cast<unsigned>(tab)]))
            {
                setTab(tab);
                return true;
            }
        }
        if(tab_ == Tab::Map && isPointInRect(mc.pos, layout.chart))
        {
            isChoosing_ = true;
            choosePosition(mc.pos.x);
            return true;
        }
    }
    return IngameWindow::msgLeftDown(mc);
}

bool CourseWindow::msgLeftUp(const MouseCoords& mc)
{
    if(std::exchange(isChoosing_, false))
        return true;
    return IngameWindow::msgLeftUp(mc);
}

bool CourseWindow::msgMouseMove(const MouseCoords& mc)
{
    if(isChoosing_)
    {
        choosePosition(mc.pos.x);
        return true;
    }
    return IngameWindow::msgMouseMove(mc);
}

void CourseWindow::drawContent()
{
    const Layout layout = getCurrentLayout();
    panels::drawTab(layout.tabs[0], _("Course of the game"), tab_ == Tab::Map);
    panels::drawTab(layout.tabs[1], _("Statistics"), tab_ == Tab::Statistics);
    const FittedText winners = fitWinnerText(winnerText_, static_cast<float>(layout.winners.getSize().x));
    panels::drawText(uiFont::Face::Title, winners.size,
                     DrawPoint(layout.winners.right, panels::getCentreY(layout.winners)), winners.text,
                     FontStyle::RIGHT | FontStyle::VCENTER, tok::TEXT_SELECTED);
    if(tab_ == Tab::Map)
        drawMapTab(layout);
    else
        drawStatisticsTab(layout.body);
}

void CourseWindow::drawMapTab(const Layout& layout)
{
    const uiPainter::RectF map = uiPainter::snap(uiPainter::toRectF(layout.map), uiPainter::getScale());
    const auto flashLength = static_cast<unsigned>(FLASH_PART * (course_.endGF - course_.getStartGF()));
    map_.draw(map, playback_, flashLength, fadeStep_);
    uiPainter::strokeRoundRect(map, 0.f, tok::LINE_WIDTH, tok::ORNAMENT_FAINT);
    drawChart(layout.chart);
    drawSide(layout.side);
}

void CourseWindow::drawChart(const Rect& chart) const
{
    uiPainter::RectF sheet = uiPainter::toRectF(chart);
    sheet.bottom -= CHART_LABEL_HEIGHT;
    sheet = uiPainter::snap(sheet, uiPainter::getScale());
    uiPainter::fillRect(sheet, tok::CHART_SHEET);

    // The land of the players one over the other, as parts of the land all of them have at that time
    const size_t numPoints = curve_.points.size();
    const float pointWidth = sheet.getWidth() / static_cast<float>(std::max<size_t>(2, numPoints) - 1);
    const auto getX = [&](const size_t i) { return sheet.left + pointWidth * static_cast<float>(i); };
    std::vector<float> lowerEdge(numPoints, sheet.bottom);
    uiPainter::Batch batch;
    for(const Player& player : players_)
    {
        std::vector<float> upperEdge = lowerEdge;
        for(size_t i = 0; i < numPoints; ++i)
        {
            const std::vector<unsigned>& sizes = curve_.points[i].sizes;
            const unsigned sum = std::accumulate(sizes.begin(), sizes.end(), 0u);
            if(sum > 0)
                upperEdge[i] -= sheet.getHeight() * static_cast<float>(sizes[player.id]) / static_cast<float>(sum);
        }
        const tok::Rgba color = withAlpha(player.color, CHART_ALPHA);
        for(size_t i = 1; i < numPoints; ++i)
        {
            const PointF upperLeft(getX(i - 1), upperEdge[i - 1]), lowerLeft(getX(i - 1), lowerEdge[i - 1]);
            const PointF upperRight(getX(i), upperEdge[i]), lowerRight(getX(i), lowerEdge[i]);
            batch.addTriangle({upperLeft, lowerLeft, lowerRight}, {color, color, color});
            batch.addTriangle({upperLeft, lowerRight, upperRight}, {color, color, color});
        }
        lowerEdge = std::move(upperEdge);
    }
    batch.draw();
    uiPainter::strokeRoundRect(sheet, 0.f, tok::LINE_WIDTH, tok::ORNAMENT_FAINT);
    const float x = sheet.left + sheet.getWidth() * static_cast<float>(position_);
    uiPainter::line(x, sheet.top, x, sheet.bottom, 4.f, tok::CHART_HALO_DARK);
    uiPainter::line(x, sheet.top, x, sheet.bottom, 2.f, tok::TEXT);

    const DrawPoint middle((chart.left + chart.right) / 2, chart.bottom);
    drawLabel(panels::HINT_TEXT_SIZE, DrawPoint(chart.left, chart.bottom),
              GAMECLIENT.formatGFTime(course_.getStartGF()), FontStyle::LEFT | FontStyle::BOTTOM, tok::TEXT_QUIET);
    drawLabel(panels::HINT_TEXT_SIZE, middle,
              course_.isComplete() ? _("Share of the land") : _("Share of the land since the record began"),
              FontStyle::CENTER | FontStyle::BOTTOM, tok::TEXT_QUIET);
    drawLabel(panels::HINT_TEXT_SIZE, DrawPoint(chart.right, chart.bottom), GAMECLIENT.formatGFTime(course_.endGF),
              FontStyle::RIGHT | FontStyle::BOTTOM, tok::TEXT_QUIET);
}

void CourseWindow::drawSide(const Rect& side) const
{
    int y = side.top;
    drawLabel(panels::HINT_TEXT_SIZE, DrawPoint(side.left, y), _("Game time"), FontStyle::LEFT | FontStyle::TOP,
              tok::TEXT_QUIET);
    y += LINE_HEIGHT;
    panels::drawText(uiFont::Face::Title, TIME_TEXT_SIZE, DrawPoint(side.left, y),
                     GAMECLIENT.formatGFTime(playback_.getGF()), FontStyle::LEFT | FontStyle::TOP, tok::TEXT_TITLE);
    y += MAX_PLAYER_ROW_HEIGHT;
    const std::vector<unsigned>& sizes = playback_.getLandSizes();
    const unsigned sum = std::max(1u, std::accumulate(sizes.begin(), sizes.end(), 0u));
    const int rowHeight =
      std::min(MAX_PLAYER_ROW_HEIGHT, (side.bottom - y) / std::max(1, static_cast<int>(players_.size())));
    for(const Player& player : players_)
    {
        const unsigned land = sizes[player.id];
        const float alpha = land > 0 ? 1.f : FALLEN_ALPHA;
        // The portrait beside a bar in the colour of the player
        const Extent portraitSize = getPortraitSize(rowHeight - PLAYER_ROW_GAP);
        const Rect bar(Position(side.left, y), Extent(PLAYER_BAR_WIDTH, portraitSize.y));
        uiPainter::fillRect(uiPainter::toRectF(bar), withAlpha(player.color, alpha));
        const Rect portrait(Position(bar.right + 2, y), portraitSize);
        drawPortrait(player.portraitIndex, portrait);
        if(land == 0)
            uiPainter::fillRect(uiPainter::toRectF(portrait), withAlpha(tok::SURFACE, 1.f - FALLEN_ALPHA));
        const int textLeft = portrait.right + PORTRAIT_GAP;
        const std::string name = uiTable::fitLabel(panels::ROW_TEXT_SIZE, player.name,
                                                   static_cast<float>(side.right - textLeft - SHARE_WIDTH));
        drawLabel(panels::ROW_TEXT_SIZE, DrawPoint(textLeft, y), name, FontStyle::LEFT | FontStyle::TOP,
                  withAlpha(player.isWinner ? tok::TEXT_SELECTED : tok::TEXT, alpha));
        drawLabel(panels::ROW_TEXT_SIZE, DrawPoint(side.right, y),
                  std::to_string(std::lround(100. * land / sum)) + " %", FontStyle::RIGHT | FontStyle::TOP,
                  withAlpha(tok::TEXT, alpha));
        if(rowHeight >= MIN_TWO_LINE_HEIGHT)
        {
            drawLabel(panels::HINT_TEXT_SIZE, DrawPoint(textLeft, y + LINE_HEIGHT),
                      helpers::format(_("%1%, buildings: %2%"), player.nation, playback_.getNumBuildings()[player.id]),
                      FontStyle::LEFT | FontStyle::TOP, withAlpha(tok::TEXT_QUIET, alpha));
        }
        y += rowHeight;
    }
}

void CourseWindow::drawTableHead(const Rect& head, const int nameWidth, const int columnWidth) const
{
    drawLabel(panels::HINT_TEXT_SIZE, head.getOrigin(), _("Game time"), FontStyle::LEFT | FontStyle::TOP,
              tok::TEXT_QUIET);
    drawLabel(panels::ROW_TEXT_SIZE, head.getOrigin() + DrawPoint(0, LINE_HEIGHT),
              GAMECLIENT.formatGFTime(course_.endGF), FontStyle::LEFT | FontStyle::TOP, tok::TEXT_TITLE);
    int x = head.left + nameWidth;
    const Extent portraitSize =
      getPortraitSize(columnWidth < MIN_LARGE_PORTRAIT_COLUMN_WIDTH ? LINE_HEIGHT : 2 * LINE_HEIGHT);
    for(const Player& player : players_)
    {
        const Rect cell(Position(x + COLUMN_GAP, head.top), Extent(columnWidth - COLUMN_GAP, head.getSize().y));
        const std::string name =
          uiTable::fitLabel(panels::ROW_TEXT_SIZE, player.name,
                            static_cast<float>(cell.getSize().x) - static_cast<float>(portraitSize.x + PORTRAIT_GAP));
        // (right of the longer one of the lines beside it)
        int textWidth = panels::getTextWidth(name, panels::ROW_TEXT_SIZE);
        if(portraitSize.y > LINE_HEIGHT)
            textWidth = std::max(textWidth, panels::getTextWidth(player.nation, panels::HINT_TEXT_SIZE));
        const int portraitRight = cell.right - textWidth - PORTRAIT_GAP;
        drawPortrait(player.portraitIndex,
                     Rect(Position(portraitRight - static_cast<int>(portraitSize.x), cell.top), portraitSize));
        drawLabel(panels::ROW_TEXT_SIZE, DrawPoint(cell.right, cell.top), name, FontStyle::RIGHT | FontStyle::TOP,
                  player.isWinner ? tok::TEXT_SELECTED : tok::TEXT);
        drawLabel(panels::HINT_TEXT_SIZE, DrawPoint(cell.right, cell.top + LINE_HEIGHT), player.nation,
                  FontStyle::RIGHT | FontStyle::TOP, tok::TEXT_QUIET);
        uiPainter::fillRect(uiPainter::toRectF(Rect(Position(cell.left, cell.bottom - 5), Extent(cell.getSize().x, 3))),
                            player.color);
        x += columnWidth;
    }
}

void CourseWindow::drawStatisticsTab(const Rect& body) const
{
    const int width = static_cast<int>(body.getSize().x);
    const int numPlayers = std::max(1, static_cast<int>(players_.size()));
    const bool isNarrow = (width - NAME_COLUMN_WIDTH) / numPlayers < MIN_VALUE_COLUMN_WIDTH;
    const int nameWidth = std::min(isNarrow ? NARROW_NAME_COLUMN_WIDTH : NAME_COLUMN_WIDTH, width / 3);
    const int columnWidth = std::min(MAX_VALUE_COLUMN_WIDTH, (width - nameWidth) / numPlayers);
    const int tableWidth = nameWidth + numPlayers * columnWidth;
    drawTableHead(Rect(body.getOrigin(), Extent(tableWidth, TABLE_HEAD_HEIGHT)), nameWidth, columnWidth);

    int y = body.top + TABLE_HEAD_HEIGHT;
    const int rowHeight =
      std::min(MAX_TABLE_ROW_HEIGHT, (body.bottom - NOTE_HEIGHT - y) / static_cast<int>(rows_.size()));
    for(const Row& row : rows_)
    {
        const int centre = y + rowHeight / 2;
        if(row.isHeading())
        {
            panels::drawHeading(Rect(Position(body.left, y + 2), Extent(nameWidth, rowHeight)), row.name,
                                tok::TEXT_TITLE);
        } else
        {
            const std::string mark = row.isRecorded && !course_.isComplete() ? " *" : "";
            drawLabel(panels::ROW_TEXT_SIZE, DrawPoint(body.left, centre), row.name + mark,
                      FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT_QUIET);
            for(size_t i = 0; i < row.values.size(); ++i)
            {
                const int right = body.left + nameWidth + (static_cast<int>(i) + 1) * columnWidth;
                drawLabel(panels::ROW_TEXT_SIZE, DrawPoint(right, centre), row.values[i],
                          FontStyle::RIGHT | FontStyle::VCENTER, row.isBest[i] ? tok::TEXT_SELECTED : tok::TEXT);
            }
        }
        y += rowHeight;
        const auto lineY = static_cast<float>(y);
        uiPainter::line(static_cast<float>(body.left), lineY, static_cast<float>(body.left + tableWidth), lineY,
                        1.f / uiPainter::getScale(), tok::CHART_GRID);
    }
    if(!course_.isComplete())
    {
        const std::string note =
          _("* counted since %1%, when the record began; goods before that from the statistics of the game, rounded");
        drawLabel(panels::HINT_TEXT_SIZE, DrawPoint(body.left, body.bottom),
                  helpers::format(note, GAMECLIENT.formatGFTime(course_.getStartGF())),
                  FontStyle::LEFT | FontStyle::BOTTOM, tok::TEXT_QUIET);
    }
}

} // namespace graphicsMod::gameCourse
