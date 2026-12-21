// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewStatistics.h"
#include "CollisionDetection.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "addons/const_addons.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/ui/UiCharts.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "world/GameWorld.h"
#include "gameData/GameConsts.h"
#include "gameData/GoodConsts.h"
#include "gameData/MaxPlayers.h"
#include "gameData/PortraitConsts.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <limits>
#include <string>

namespace graphicsMod::farView::statistics {

namespace {
    namespace tok = uiTokens;

    /// The picture of the statistics in the main menu of the game (iwMainMenu)
    constexpr unsigned BUTTON_PICTURE = 166;
    /// Free space between a heading and the button of the statistics at its right
    constexpr int BUTTON_GAP = 4;
    constexpr int PAD = 10;
    /// Space under the name of the window
    constexpr int HEADING_GAP = 6;
    /// The chart at the left and the list of the players at its right: the window still fits beside the widest window
    /// at the left (the military, 300) on a screen 800 wide
    constexpr int LIST_WIDTH = 130;
    constexpr int COLUMN_GAP = 10;
    constexpr int CHART_WIDTH = 276;
    constexpr int WIDTH = PAD + LIST_WIDTH + COLUMN_GAP + CHART_WIDTH + PAD;
    /// Where the screen has room for it, the list is wider by up to this much, so longer names stand
    /// whole; a window drawn larger gives it to the list first, the rest to the sheet
    constexpr int LIST_EXTRA_WIDTH = 30;
    /// A row of the list: the stroke in the colour of the curve, the name and the value now; the rows of the groups of
    /// the goods produced stand in under the own player with their picture
    constexpr int ROW_HEIGHT = 28;
    constexpr int ROW_INSET = 4;
    constexpr int GROUP_INDENT = 10;
    constexpr int STROKE_LENGTH = 14;
    constexpr int PICTURE_SIZE = 16;
    /// The portrait of a player (as in the lobby), framed in the colour of his curve
    constexpr int PORTRAIT_SIZE = 24;
    constexpr int PORTRAIT_FRAME = 2;
    /// The note under the name of a computer player (the level), smaller than the name
    using panels::NOTE_TEXT_SIZE;
    constexpr int NOTE_OFFSET = 7;
    constexpr int SPACE = 4;
    /// A player switched off keeps his row with a faint stroke
    constexpr float OFF_ALPHA = 0.35f;
    /// The buttons of the graphs over the sheet and those of the time under it
    constexpr int GRAPH_BUTTON_HEIGHT = 24;
    constexpr int GRAPH_BUTTON_GAP = 6;
    constexpr int TIME_BUTTON_HEIGHT = 22;
    constexpr int TIME_BUTTON_GAP = 4;
    constexpr int CHART_GAP = 8;
    /// The sheet of the chart: high enough for several curves, the window still fits beside the window of the goods
    /// on a screen 600 high
    constexpr int SHEET_HEIGHT = 160;
    constexpr int NOTE_HEIGHT = 16;
    /// The values of the top and of the bottom of the scale, small at the left of the sheet (the note under the sheet
    /// as small), the curves right of them and a little off the top and the bottom of the sheet
    constexpr float SCALE_TEXT_SIZE = 11.f;
    constexpr int SCALE_TEXT_INSET = 3;
    constexpr int SCALE_WIDTH = 44;
    constexpr int CURVE_INSET = 5;
    /// The row at the top of the sheet with what the axes measure, and the row at its bottom with the times
    constexpr int CAPTION_HEIGHT = 14;
    constexpr int TIME_ROW_HEIGHT = 14;
    /// The marks of the values at least this far apart, so the lines stay quiet on a large sheet, but at least so
    /// many steps on a small one; those of the time far enough for their texts ("10:30")
    constexpr int VALUE_MARK_DISTANCE = 32;
    constexpr int MIN_VALUE_STEPS = 4;
    constexpr int TIME_MARK_DISTANCE = 56;
    /// The box of the values under the mouse: its margin, the height of its rows and the space beside the mouse
    constexpr int READOUT_PAD = 6;
    constexpr int READOUT_ROW_HEIGHT = 16;
    constexpr int READOUT_MOUSE_GAP = 16;
    /// The game takes a step of the statistics every 30 seconds (Game::runGF); each longer time of the statistics
    /// every fourth step of the next shorter one (GamePlayer::statisticStep)
    constexpr unsigned FIRST_STEP_SECONDS = 30;
    constexpr unsigned STEPS_PER_LONGER_STEP = 4;
    /// The round steps of the marks of the time in seconds, from 30 seconds to 16 hours
    constexpr std::array<int, 13> TIME_MARK_STEPS = {30,   60,   120,   300,   600,   900,  1800,
                                                     3600, 7200, 14400, 28800, 43200, 57600};
    constexpr int SECONDS_PER_MINUTE = 60;
    constexpr int SECONDS_PER_HOUR = 3600;
    /// The curve: as wide as the curves of the statistics window in the theme, the area under a single curve filled
    /// faintly from the curve down to nothing at the bottom of the sheet
    constexpr float CURVE_WIDTH = tok::CHART_CURVE_WIDTH;
    constexpr float AREA_ALPHA = 0.3f;
    /// The dot on the newest value
    constexpr float DOT_RADIUS = 3.f;
    /// The window unfolds from its title bar as it opens, quick enough not to keep the player waiting
    constexpr std::chrono::milliseconds OPENING_DURATION(200);

    /// The curves of the groups of the goods produced: bronze for the first, then verdigris, copper, ivory, pale gold
    /// and pewter, the metals of the plan look, told apart on the dark sheet
    constexpr std::array<tok::Rgba, MAX_CURVES + 1> CURVE_COLORS = {
      tok::ORNAMENT,   tok::Rgba(0x4e, 0x9e, 0x86, 0xff), tok::Rgba(0xc8, 0x64, 0x2e, 0xff),
      tok::TEXT_TITLE, tok::Rgba(0xe2, 0xc8, 0x7a, 0xff), tok::Rgba(0x8f, 0xa3, 0xb0, 0xff)};

    StatisticTime time_ = StatisticTime::T15Minutes;
    bool isOpen_ = false;
    std::array<std::optional<Graph>, NUM_SHEETS> graph_{};
    std::array<bool, MAX_PLAYERS> isPlayerOff_{};
    /// The time of the interface when the window opened
    std::chrono::milliseconds openedAt_{};
    WindowPlace place_(WindowPlace::Sizing::Resizable);
    /// The button drawn in this frame, for its tooltip over the other windows: shown state of the interface
    std::optional<Rect> buttonDrawn_;

    /// The time of the interface: real time, with reproducible frames the time of the game frames drawn, so a capture
    /// shows the window unfold step by step
    std::chrono::milliseconds getInterfaceTime()
    {
        if(devConfig::isReproducible())
            return GAMECLIENT.getGFNumber() * GAMECLIENT.getGFLength() + GAMECLIENT.getFrameTime();
        return std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch());
    }

    /// The name of a category as on the buttons of the statistics window
    std::string getCategoryName(const StatisticType category)
    {
        switch(category)
        {
            case StatisticType::Country: return _("Size of country");
            case StatisticType::Buildings: return _("Buildings");
            case StatisticType::Inhabitants: return _("Inhabitants");
            case StatisticType::Merchandise: return _("Merchandise");
            case StatisticType::Military: return _("Military strength");
            case StatisticType::Gold: return _("Gold");
            case StatisticType::Productivity: return _("Productivity");
            case StatisticType::Vanquished: return _("Vanquished enemies");
            case StatisticType::Tournament: return {};
        }
        return {};
    }
    /// The picture of a group as on the buttons of the merchandise statistics
    ITexture* getGroupPicture(const MerchandiseGroup group)
    {
        switch(group)
        {
            case MerchandiseGroup::Wood: return LOADER.getWareTex(GoodType::Wood);
            case MerchandiseGroup::Boards: return LOADER.getWareTex(GoodType::Boards);
            case MerchandiseGroup::Stones: return LOADER.getWareTex(GoodType::Stones);
            case MerchandiseGroup::Food: return LOADER.getTextureN("io", 80);
            case MerchandiseGroup::Water: return LOADER.getWareTex(GoodType::Water);
            case MerchandiseGroup::Beer: return LOADER.getWareTex(GoodType::Beer);
            case MerchandiseGroup::Coal: return LOADER.getWareTex(GoodType::Coal);
            case MerchandiseGroup::IronOre: return LOADER.getWareTex(GoodType::IronOre);
            case MerchandiseGroup::Gold: return LOADER.getWareTex(GoodType::Gold);
            case MerchandiseGroup::Iron: return LOADER.getWareTex(GoodType::Iron);
            case MerchandiseGroup::Coins: return LOADER.getWareTex(GoodType::Coins);
            case MerchandiseGroup::Tools: return LOADER.getWareTex(GoodType::Hammer);
            case MerchandiseGroup::Weapons: return LOADER.getTextureN("io", 111);
            case MerchandiseGroup::Boats: return LOADER.getWareTex(GoodType::Boat);
        }
        return nullptr;
    }
    std::string getTimeName(const StatisticTime time)
    {
        switch(time)
        {
            case StatisticTime::T15Minutes: return _("15 m");
            case StatisticTime::T1Hour: return _("1 h");
            case StatisticTime::T4Hours: return _("4 h");
            case StatisticTime::T16Hours: return _("16 h");
        }
        return {};
    }

    std::string getGroupName(const MerchandiseGroup group)
    {
        switch(group)
        {
            case MerchandiseGroup::Wood: return _(WARE_NAMES[GoodType::Wood]);
            case MerchandiseGroup::Boards: return _(WARE_NAMES[GoodType::Boards]);
            case MerchandiseGroup::Stones: return _(WARE_NAMES[GoodType::Stones]);
            case MerchandiseGroup::Food: return _("Foodstuff");
            case MerchandiseGroup::Water: return _(WARE_NAMES[GoodType::Water]);
            case MerchandiseGroup::Beer: return _(WARE_NAMES[GoodType::Beer]);
            case MerchandiseGroup::Coal: return _(WARE_NAMES[GoodType::Coal]);
            case MerchandiseGroup::IronOre: return _(WARE_NAMES[GoodType::IronOre]);
            case MerchandiseGroup::Gold: return _(WARE_NAMES[GoodType::Gold]);
            case MerchandiseGroup::Iron: return _(WARE_NAMES[GoodType::Iron]);
            case MerchandiseGroup::Coins: return _(WARE_NAMES[GoodType::Coins]);
            case MerchandiseGroup::Tools: return _("Tools");
            case MerchandiseGroup::Weapons: return _("Weapons");
            case MerchandiseGroup::Boats: return _(WARE_NAMES[GoodType::Boat]);
        }
        return {};
    }

    std::vector<unsigned> getSeries(const GameWorldBase& world, const Curve& curve)
    {
        const GamePlayer& player = world.getPlayer(curve.player);
        return curve.category ? getValues(player, time_, *curve.category) : getProduced(player, time_, curve.group);
    }

    /// The name of a graph on its button, short so it fits; the caption of the sheet says what it measures
    std::string getGraphName(const Graph& graph)
    {
        if(!graph.category)
            return _("Produced");
        switch(*graph.category)
        {
            case StatisticType::Country: return _("Country");
            case StatisticType::Military: return _("Strength");
            case StatisticType::Vanquished: return _("Vanquished");
            case StatisticType::Merchandise: return _("In stock");
            case StatisticType::Buildings:
            case StatisticType::Inhabitants:
            case StatisticType::Gold:
            case StatisticType::Productivity:
            case StatisticType::Tournament: break;
        }
        return getCategoryName(*graph.category);
    }

    /// What the window shows now for the player of the view
    struct Content
    {
        std::vector<Graph> graphs;
        std::optional<Graph> graph;
        std::vector<GoodType> goods;
        std::vector<ListEntry> list;
        Chart chart;
    };
    Content getContent(const GamePlayer& player)
    {
        const std::optional<Sheet> sheet = getSheet(current(), chain::getTab());
        if(!sheet)
            return Content{};
        // (the goods of the chain: those chosen, or those the chosen types of workshops produce)
        const std::vector<GoodType> goods = blueprint::getChoice().goods;
        const bool hasCoins = helpers::contains(goods, GoodType::Coins);
        Content content{getGraphs(*sheet, hasCoins), getGraph(*sheet, hasCoins), goods, {}, {}};
        const std::vector<unsigned char> shown =
          getShownPlayers(player.getGameWorld(), player.getPlayerId(), GAMECLIENT.isReplayModeOn());
        std::vector<unsigned char> on;
        std::copy_if(shown.begin(), shown.end(), std::back_inserter(on), isPlayerOn);
        content.chart = getChart(*content.graph, content.goods, player.getPlayerId(), on);
        content.list = getList(content.chart, player.getPlayerId(), shown);
        return content;
    }

    Layout getLayoutFor(const Content& content)
    {
        const Extent screenSize = VIDEODRIVER.getRenderSize();
        return getLayout(screenSize, content.graphs, content.list, content.chart,
                         panels::getLeftWindowRight(screenSize), place_);
    }
    /// The size of the window where the player has not drawn it larger: the smallest it gets
    Extent getStandardSize(const Content& content)
    {
        const Extent screenSize = VIDEODRIVER.getRenderSize();
        return getLayout(screenSize, content.graphs, content.list, content.chart,
                         panels::getLeftWindowRight(screenSize))
          .frame.getSize();
    }
    Rect getTitleBarOf(const Layout& layout) { return getTitleBar(layout.frame, layout.heading); }

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    /// A button with its text, in the small text of the sheet where the text of the buttons is too wide for it
    void drawTextButton(const Rect& button, const std::string& text, const bool isChosen)
    {
        const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
        const uiPainter::RectF r = toRect(button);
        uiPainter::fillRoundRect(r, tok::RADIUS,
                                 isChosen ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isChosen || isHovered ? tok::ORNAMENT : tok::LINE);
        const DrawPoint centre(button.left + static_cast<int>(button.getSize().x) / 2, panels::getCentreY(button));
        const int room = static_cast<int>(button.getSize().x) - 2 * SPACE;
        const float size =
          panels::getTextWidth(text, panels::BUTTON_TEXT_SIZE) <= room ? panels::BUTTON_TEXT_SIZE : SCALE_TEXT_SIZE;
        panels::drawText(uiFont::Face::Text, size, centre, text, FontStyle::CENTER | FontStyle::VCENTER,
                         isChosen ? tok::TEXT_SELECTED : tok::TEXT);
    }

    /// The text cut at its end with dots where it is wider than width
    std::string fitText(const std::string& text, const float size, const int width)
    {
        if(panels::getTextWidth(text, size) <= width)
            return text;
        std::u32string letters = uiFont::decode(text);
        while(!letters.empty() && panels::getTextWidth(uiFont::encode(letters) + "...", size) > width)
            letters.pop_back();
        return uiFont::encode(letters) + "...";
    }

    /// The area of the curves in the sheet: right of the values of the scale, under the row of what the axes measure,
    /// over the row of the times, a little off them
    Rect getCurveArea(const Rect& sheet)
    {
        const int height = static_cast<int>(sheet.getSize().y) - CAPTION_HEIGHT - TIME_ROW_HEIGHT - 2 * CURVE_INSET;
        return Rect(Position(sheet.left + SCALE_WIDTH, sheet.top + CAPTION_HEIGHT + CURVE_INSET),
                    Extent(sheet.getSize().x - SCALE_WIDTH - CURVE_INSET, std::max(1, height)));
    }

    /// What the values of a category count
    std::string getCategoryCaption(const StatisticType category)
    {
        switch(category)
        {
            case StatisticType::Country: return _("Size of country (fields)");
            case StatisticType::Buildings: return _("Buildings (number)");
            case StatisticType::Inhabitants: return _("Inhabitants (settlers)");
            case StatisticType::Merchandise: return _("Merchandise (goods in stock)");
            case StatisticType::Military: return _("Military strength (points by rank)");
            case StatisticType::Gold: return _("Gold (coins)");
            case StatisticType::Productivity: return _("Productivity (%)");
            case StatisticType::Vanquished: return _("Vanquished enemies (soldiers)");
            case StatisticType::Tournament: return {};
        }
        return {};
    }
    /// A duration of whole minutes or seconds, as the buttons of the time write it
    std::string getDurationText(const unsigned seconds)
    {
        if(seconds % SECONDS_PER_MINUTE != 0)
            return std::to_string(seconds) + " s";
        return std::to_string(seconds / SECONDS_PER_MINUTE) + " min";
    }
    /// What the vertical axis of the chart measures: the category, or the goods produced in each step
    std::string getAxisCaption(const Graph& graph)
    {
        if(graph.category)
            return getCategoryCaption(*graph.category);
        return helpers::format(_("Goods produced per %1%"), getDurationText(getStepSeconds(time_)));
    }

    /// The x of a game time on the time axis of the area
    float getTimeX(const Rect& area, const TimeSpan& span, const int seconds)
    {
        const auto width = static_cast<float>(area.getSize().x);
        return static_cast<float>(area.left)
               + width * static_cast<float>(seconds - span.oldest) / static_cast<float>(span.newest - span.oldest);
    }

    /// The sheet: at its top what the axes measure, a line at each round mark of the scale with its value at the left,
    /// a line at each round mark of the game time with the time under the curves
    void drawSheet(const Rect& sheet, const std::string& caption, const Axis& axis, const TimeSpan& span)
    {
        const uiPainter::RectF r = toRect(sheet);
        const Rect areaRect = getCurveArea(sheet);
        const uiPainter::RectF area = toRect(areaRect);
        const float pixel = uiPainter::getScale();
        uiPainter::fillRoundRect(r, tok::RADIUS_SMALL, tok::CHART_SHEET);
        const float hairline = 1.f / pixel;
        const int textRight = sheet.left + SCALE_WIDTH - SCALE_TEXT_INSET - 1;
        const int captionY = sheet.top + CAPTION_HEIGHT / 2 + SCALE_TEXT_INSET / 2;
        panels::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE, DrawPoint(sheet.left + SCALE_TEXT_INSET, captionY),
                         caption, FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT_QUIET);
        // What the horizontal axis measures where the caption leaves room for it
        const std::string timeCaption = _("Game time (h:mm)");
        const int captionRoom = static_cast<int>(sheet.getSize().x) - 3 * SCALE_TEXT_INSET;
        if(panels::getTextWidth(caption, SCALE_TEXT_SIZE) + panels::getTextWidth(timeCaption, SCALE_TEXT_SIZE)
             + SCALE_WIDTH
           <= captionRoom)
        {
            panels::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE, DrawPoint(sheet.right - SCALE_TEXT_INSET, captionY),
                             timeCaption, FontStyle::RIGHT | FontStyle::VCENTER, tok::TEXT_QUIET);
        }
        const uint64_t range = axis.scale.high - axis.scale.low;
        for(uint64_t value = axis.scale.low; value <= axis.scale.high; value += axis.step)
        {
            const float y = uiPainter::snap(
              area.bottom - (area.bottom - area.top) * static_cast<float>(value - axis.scale.low) / range, pixel);
            uiPainter::line(area.left, y, area.right, y, hairline, tok::CHART_GRID);
            panels::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE,
                             DrawPoint(textRight, static_cast<int>(std::lround(y))), std::to_string(value),
                             FontStyle::RIGHT | FontStyle::VCENTER, tok::TEXT_QUIET);
        }
        const int timeY = areaRect.bottom + CURVE_INSET + TIME_ROW_HEIGHT / 2;
        for(const int seconds : getTimeMarks(span, static_cast<int>(areaRect.getSize().x), TIME_MARK_DISTANCE))
        {
            const float x = uiPainter::snap(getTimeX(areaRect, span, seconds), pixel);
            uiPainter::line(x, area.top, x, area.bottom, hairline, tok::CHART_GRID);
            panels::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE, DrawPoint(static_cast<int>(std::lround(x)), timeY),
                             getTimeText(seconds), FontStyle::CENTER | FontStyle::VCENTER, tok::TEXT_QUIET);
        }
        uiPainter::line(area.left, area.bottom, area.right, area.bottom, tok::LINE_WIDTH, tok::CHART_AXIS);
    }

    /// The step of the series under the mouse, if it is over the area of the curves
    std::optional<size_t> getStepAtMouse(const Rect& area, const size_t numSteps)
    {
        const Position mouse = VIDEODRIVER.getMousePos();
        if(numSteps < 2u || !isPointInRect(mouse, area))
            return std::nullopt;
        const auto width = static_cast<int>(area.getSize().x);
        const auto lastStep = static_cast<int>(numSteps - 1u);
        return static_cast<size_t>(std::clamp((mouse.x - area.left) * lastStep * 2 / width + 1, 0, 2 * lastStep) / 2);
    }

    /// A row of the box of the values under the mouse: the stroke in the colour of the curve and the text
    struct ReadoutRow
    {
        std::optional<tok::Rgba> color;
        std::string text;
    };
    /// The box with the game time and the values of the curves at the step under the mouse, beside the mouse inside
    /// the sheet
    void drawReadout(const Rect& sheet, const std::vector<ReadoutRow>& rows)
    {
        int width = 0;
        for(const ReadoutRow& row : rows)
        {
            width = std::max(width,
                             panels::getTextWidth(row.text, SCALE_TEXT_SIZE) + (row.color ? STROKE_LENGTH + SPACE : 0));
        }
        const Extent size(static_cast<unsigned>(width + 2 * READOUT_PAD),
                          static_cast<unsigned>(static_cast<int>(rows.size()) * READOUT_ROW_HEIGHT + 2 * READOUT_PAD));
        const Position mouse = VIDEODRIVER.getMousePos();
        Position pos(mouse.x + READOUT_MOUSE_GAP, mouse.y - static_cast<int>(size.y) / 2);
        // (at the left of the mouse where it would leave the sheet at the right)
        if(pos.x + static_cast<int>(size.x) > sheet.right)
            pos.x = mouse.x - READOUT_MOUSE_GAP - static_cast<int>(size.x);
        pos.y = std::clamp(pos.y, sheet.top, std::max(sheet.top, sheet.bottom - static_cast<int>(size.y)));
        const Rect box(pos, size);
        panels::drawFrame(box);
        int y = box.top + READOUT_PAD + READOUT_ROW_HEIGHT / 2;
        for(const ReadoutRow& row : rows)
        {
            int textLeft = box.left + READOUT_PAD;
            if(row.color)
            {
                const auto left = static_cast<float>(textLeft);
                uiPainter::line(left, static_cast<float>(y), left + STROKE_LENGTH, static_cast<float>(y), CURVE_WIDTH,
                                *row.color);
                textLeft += STROKE_LENGTH + SPACE;
            }
            panels::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE, DrawPoint(textLeft, y), row.text,
                             FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
            y += READOUT_ROW_HEIGHT;
        }
    }

    /// The area under the curve from its colour at the curve to nothing at the bottom of the sheet
    void drawArea(const std::vector<DrawPoint>& curve, const Rect& sheet, const tok::Rgba color)
    {
        const auto bottom = static_cast<float>(sheet.bottom);
        const tok::Rgba top = tok::withAlpha(color, AREA_ALPHA);
        const tok::Rgba none = tok::withAlpha(color, 0.f);
        for(size_t i = 1; i < curve.size(); ++i)
        {
            const PointF a(curve[i - 1]);
            const PointF b(curve[i]);
            uiPainter::fillGradientQuad({a, b, PointF(b.x, bottom), PointF(a.x, bottom)}, {top, top, none, none});
        }
    }

    std::string getValueText(const std::optional<StatisticType> category, const unsigned value)
    {
        return category == StatisticType::Productivity ? std::to_string(value) + "%" : std::to_string(value);
    }

    tok::Rgba getPlayerColor(const GameWorldBase& world, const unsigned char player)
    {
        return getPlayerCurveColor(world.getPlayer(player).color);
    }
    tok::Rgba getColor(const GameWorldBase& world, const Chart& chart, const size_t index)
    {
        return getCurveColor(chart, index, world.getPlayer(chart.curves[index].player).color);
    }

    /// A curve on a halo, dark round a light colour and light round a dark one, so the colours of all players stand
    /// out on the dark sheet, as in the statistics window of the game in the theme
    void drawCurve(const std::vector<DrawPoint>& curve, const tok::Rgba color, const float pixel)
    {
        const tok::Rgba halo = uiCharts::isLight(tok::toArgb(color)) ? tok::CHART_HALO_DARK : tok::CHART_HALO_LIGHT;
        uiPainter::polyline(curve, CURVE_WIDTH + 2.f * tok::CHART_HALO_WIDTH, halo, pixel);
        uiPainter::polyline(curve, CURVE_WIDTH, color, pixel);
    }

    /// The time span of the series of the time the window shows
    TimeSpan getTimeSpanOf(const GamePlayer& player)
    {
        std::array<unsigned, TIMES.size()> counters{};
        for(size_t i = 0; i < TIMES.size(); ++i)
            counters[i] = player.getStatistic(TIMES[i]).counter;
        return getTimeSpan(time_, player.getGameWorld().getEvMgr().getCurrentGF(), counters);
    }

    /// A player name split into the name and what the setup adds to a computer player ("Computer 2 (AI) (hard)": the
    /// name "Computer 2", the note "AI hard"), so the list can show the note small under the name
    struct SplitName
    {
        std::string name, note;
    };

    SplitName splitName(std::string name)
    {
        SplitName result;
        for(;;)
        {
            const size_t close = name.find_last_not_of(' ');
            if(close == std::string::npos || name[close] != ')')
                break;
            const size_t open = name.rfind('(', close);
            if(open == std::string::npos || open == 0)
                break;
            const size_t end = name.find_last_not_of(' ', open - 1);
            if(end == std::string::npos)
                break;
            const std::string part = name.substr(open + 1, close - open - 1);
            result.note = result.note.empty() ? part : part + " " + result.note;
            name.erase(end + 1);
        }
        result.name = std::move(name);
        return result;
    }

    std::string getCurveName(const GameWorldBase& world, const Curve& curve)
    {
        return curve.category ? world.getPlayer(curve.player).name : getGroupName(curve.group);
    }

    /// The curve of an entry of the list, none for a player switched off and for the own player over his groups
    std::optional<size_t> getCurveOf(const Chart& chart, const ListEntry& entry)
    {
        for(size_t i = 0; i < chart.curves.size(); ++i)
        {
            const Curve& curve = chart.curves[i];
            if(curve.player == entry.player
               && (entry.group ? curve.group == *entry.group && !curve.category : curve.category.has_value()))
                return i;
        }
        return std::nullopt;
    }

    /// The other players have no row of their own in the goods produced, which the game counts only for the own player
    bool isActive(const Graph& graph, const ListEntry& entry, const unsigned char ownPlayer)
    {
        return graph.category || entry.player == ownPlayer;
    }

    /// The value now of an entry: the own one as the game counts it now, those of the other players the newest of their
    /// series, as the statistics window draws it; the goods produced in the last step
    unsigned getValueNow(const GamePlayer& viewer, const Graph& graph, const ListEntry& entry)
    {
        const GamePlayer& player = viewer.getGameWorld().getPlayer(entry.player);
        if(entry.group)
            return getProduced(player, time_, *entry.group).back();
        RTTR_Assert(graph.category);
        if(entry.player == viewer.getPlayerId())
            return player.getStatisticCurrentValue(*graph.category);
        return getValues(player, time_, *graph.category).back();
    }

    /// The list at the right of the chart: per row the stroke in the colour of the curve (faint while the player is
    /// switched off), the picture of a group, the name and the value now; lighter under the mouse where a click
    /// switches the player
    void drawList(const Layout& layout, const Graph& graph, const GamePlayer& viewer)
    {
        const GameWorldBase& world = viewer.getGameWorld();
        const unsigned char own = viewer.getPlayerId();
        const Position mouse = VIDEODRIVER.getMousePos();
        for(size_t i = 0; i < layout.list.size(); ++i)
        {
            const ListEntry& entry = layout.list[i];
            const Rect& row = layout.rows[i];
            const bool isActiveRow = isActive(graph, entry, own);
            const bool isHeading = !graph.category && !entry.group;
            const bool isHovered = isActiveRow && !entry.group && isPointInRect(mouse, row);
            if(isHovered)
                uiPainter::fillRoundRect(toRect(row), tok::RADIUS_SMALL, tok::SURFACE_HOVER);
            const int y = panels::getCentreY(row);
            int left = row.left + ROW_INSET + (entry.group ? GROUP_INDENT : 0);
            const std::optional<size_t> curve = getCurveOf(layout.chart, entry);
            if(isActiveRow && !isHeading)
            {
                const tok::Rgba color = curve ? getColor(world, layout.chart, *curve) :
                                                tok::withAlpha(getPlayerColor(world, entry.player), OFF_ALPHA);
                if(entry.group)
                {
                    const auto x = static_cast<float>(left);
                    uiPainter::line(x, static_cast<float>(y), x + STROKE_LENGTH, static_cast<float>(y), CURVE_WIDTH,
                                    color);
                    left += STROKE_LENGTH + SPACE;
                } else
                {
                    // the portrait of the player in a frame in the colour of his curve
                    constexpr int FRAMED = PORTRAIT_SIZE + 2 * PORTRAIT_FRAME;
                    uiPainter::fillRoundRect(toRect(Rect(Position(left, y - FRAMED / 2), Extent(FRAMED, FRAMED))),
                                             tok::RADIUS_SMALL, color);
                    const GamePlayer& listed = world.getPlayer(entry.player);
                    const auto& portrait = Portraits[listed.portraitIndex % Portraits.size()];
                    if(ITexture* texture = LOADER.getTextureN(portrait.resourceId, portrait.resourceIndex))
                        panels::drawFittedPicture(*texture, Rect(Position(left + PORTRAIT_FRAME, y - PORTRAIT_SIZE / 2),
                                                                 Extent(PORTRAIT_SIZE, PORTRAIT_SIZE)));
                    left += FRAMED + SPACE;
                }
            }
            if(entry.group)
            {
                const Rect picture(Position(left, y - PICTURE_SIZE / 2), Extent(PICTURE_SIZE, PICTURE_SIZE));
                if(ITexture* texture = getGroupPicture(*entry.group))
                    panels::drawFittedPicture(*texture, picture);
                left = picture.right + SPACE;
            }
            int right = row.right - ROW_INSET;
            // (the groups have rows only while the own player is switched on)
            const bool isOn = isActiveRow && isPlayerOn(entry.player);
            if(isActiveRow && !isHeading)
            {
                const std::string value = getValueText(graph.category, getValueNow(viewer, graph, entry));
                panels::drawText(uiFont::Face::Text, panels::ROW_TEXT_SIZE, DrawPoint(right, y), value,
                                 FontStyle::RIGHT | FontStyle::VCENTER, isOn ? tok::TEXT : tok::TEXT_QUIET);
                right -= panels::getTextWidth(value, panels::ROW_TEXT_SIZE) + SPACE;
            }
            SplitName name{entry.group ? getGroupName(*entry.group) : "", ""};
            if(!entry.group)
                name = splitName(world.getPlayer(entry.player).name);
            tok::Rgba color = isOn ? tok::TEXT : tok::TEXT_QUIET;
            if(isHovered)
                color = tok::TEXT_SELECTED;
            // (a computer player shows his level small under the name, a long text is cut with dots)
            const int nameY = name.note.empty() ? y : y - NOTE_OFFSET + 1;
            panels::drawText(uiFont::Face::Text, panels::ROW_TEXT_SIZE, DrawPoint(left, nameY),
                             fitText(name.name, panels::ROW_TEXT_SIZE, right - left),
                             FontStyle::LEFT | FontStyle::VCENTER, color);
            if(!name.note.empty())
                panels::drawText(uiFont::Face::Text, NOTE_TEXT_SIZE, DrawPoint(left, y + NOTE_OFFSET),
                                 fitText(name.note, NOTE_TEXT_SIZE, right - left), FontStyle::LEFT | FontStyle::VCENTER,
                                 tok::TEXT_QUIET);
        }
    }

    /// Why the chart has no curves
    std::string getEmptyText(const Graph& graph, const std::vector<GoodType>& goods, const bool isOwnOn)
    {
        if(graph.category)
            return _("No player is switched on");
        if(!isOwnOn)
            return _("The game counts the goods produced only for the own player");
        if(goods.empty())
            return _("Choose goods in the window of the goods");
        return _("No good chosen is counted by the statistics");
    }

    void drawChart(const Layout& layout, const Content& content, const GamePlayer& player)
    {
        const Chart& chart = layout.chart;
        const Graph& graph = *content.graph;
        const GameWorldBase& world = player.getGameWorld();
        const unsigned char own = player.getPlayerId();
        std::vector<std::vector<unsigned>> series;
        for(const Curve& curve : chart.curves)
            series.push_back(getSeries(world, curve));
        const Rect area = getCurveArea(layout.sheet);
        const int maxSteps = std::max(MIN_VALUE_STEPS, static_cast<int>(area.getSize().y) / VALUE_MARK_DISTANCE);
        const Axis axis = getAxis(getScale(series), static_cast<unsigned>(maxSteps));
        const TimeSpan span = getTimeSpanOf(player);
        drawSheet(layout.sheet, getAxisCaption(graph), axis, span);
        if(layout.note)
        {
            panels::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE,
                             DrawPoint(layout.note->left, panels::getCentreY(*layout.note)),
                             _("Some goods chosen are counted by no statistics"), FontStyle::LEFT | FontStyle::VCENTER,
                             tok::TEXT_QUIET);
        }
        if(series.empty())
        {
            panels::drawText(uiFont::Face::Text, panels::ROW_TEXT_SIZE, panels::getCentre(area),
                             getEmptyText(graph, content.goods, isPlayerOn(own)),
                             FontStyle::CENTER | FontStyle::VCENTER, tok::TEXT_QUIET);
            return;
        }
        const float pixel = uiPainter::getScale();
        std::vector<std::vector<DrawPoint>> curves(series.size());
        // The own curve last, so it lies over those of the other players
        for(size_t n = series.size(); n-- > 0;)
        {
            const size_t i = graph.category ? (n + 1) % series.size() : n;
            curves[i] = getCurve(series[i], area, axis.scale);
            const tok::Rgba color = getColor(world, chart, i);
            if(series.size() == 1u)
                drawArea(curves[i], area, color);
            drawCurve(curves[i], color, pixel);
            if(!curves[i].empty())
                uiPainter::glow(PointF(curves[i].back()), DOT_RADIUS, color);
        }
        // The values under the mouse: a line at its step, a dot on each curve and a box with the time and the values
        const std::optional<size_t> step = getStepAtMouse(area, series.front().size());
        if(!step)
            return;
        const auto x = static_cast<float>(curves.front()[*step].x);
        uiPainter::line(x, static_cast<float>(area.top), x, static_cast<float>(area.bottom), tok::LINE_WIDTH,
                        tok::CHART_AXIS);
        const int seconds = span.oldest + static_cast<int>(*step * getStepSeconds(time_));
        std::vector<ReadoutRow> rows{{std::nullopt, seconds < 0 ? std::string("-") : getTimeText(seconds)}};
        for(size_t i = 0; i < series.size(); ++i)
        {
            const tok::Rgba color = getColor(world, chart, i);
            uiPainter::glow(PointF(curves[i][*step]), DOT_RADIUS, color);
            rows.push_back({color, getCurveName(world, chart.curves[i]) + ": "
                                     + getValueText(chart.curves[i].category, series[i][*step])});
        }
        drawReadout(layout.sheet, rows);
    }
} // namespace

std::optional<MerchandiseGroup> getMerchandiseGroup(const GoodType good)
{
    switch(good)
    {
        case GoodType::Wood: return MerchandiseGroup::Wood;
        case GoodType::Boards: return MerchandiseGroup::Boards;
        case GoodType::Stones: return MerchandiseGroup::Stones;
        case GoodType::Fish:
        case GoodType::Bread:
        case GoodType::Meat: return MerchandiseGroup::Food;
        case GoodType::Water: return MerchandiseGroup::Water;
        case GoodType::Beer: return MerchandiseGroup::Beer;
        case GoodType::Coal: return MerchandiseGroup::Coal;
        case GoodType::IronOre: return MerchandiseGroup::IronOre;
        case GoodType::Gold: return MerchandiseGroup::Gold;
        case GoodType::Iron: return MerchandiseGroup::Iron;
        case GoodType::Coins: return MerchandiseGroup::Coins;
        case GoodType::Tongs:
        case GoodType::Axe:
        case GoodType::Saw:
        case GoodType::PickAxe:
        case GoodType::Hammer:
        case GoodType::Shovel:
        case GoodType::Crucible:
        case GoodType::RodAndLine:
        case GoodType::Scythe:
        case GoodType::Cleaver:
        case GoodType::Rollingpin:
        case GoodType::Bow: return MerchandiseGroup::Tools;
        case GoodType::ShieldVikings:
        case GoodType::ShieldAfricans:
        case GoodType::ShieldRomans:
        case GoodType::ShieldJapanese:
        case GoodType::Sword: return MerchandiseGroup::Weapons;
        case GoodType::Boat: return MerchandiseGroup::Boats;
        default: return std::nullopt;
    }
}

std::vector<MerchandiseGroup> getMerchandiseGroups(const std::vector<GoodType>& goods)
{
    std::array<bool, NUM_MERCHANDISE_GROUPS> isCounted{};
    for(const GoodType good : goods)
    {
        if(const std::optional<MerchandiseGroup> group = getMerchandiseGroup(good))
            isCounted[static_cast<unsigned>(*group)] = true;
    }
    std::vector<MerchandiseGroup> groups;
    for(unsigned i = 0; i < NUM_MERCHANDISE_GROUPS; ++i)
    {
        if(isCounted[i])
            groups.push_back(static_cast<MerchandiseGroup>(i));
    }
    return groups;
}

std::vector<Graph> getGraphs(const Sheet sheet, const bool hasCoins)
{
    switch(sheet)
    {
        case Sheet::Military:
            return {Graph{StatisticType::Country}, Graph{StatisticType::Military}, Graph{StatisticType::Vanquished}};
        case Sheet::Goods:
            // (the gold only with the coins chosen, so it does not stay with every good)
            if(hasCoins)
                return {Graph{}, Graph{StatisticType::Merchandise}, Graph{StatisticType::Gold}};
            return {Graph{}, Graph{StatisticType::Merchandise}};
        case Sheet::Workshops:
            return {Graph{StatisticType::Productivity}, Graph{StatisticType::Buildings},
                    Graph{StatisticType::Inhabitants}, Graph{}};
    }
    return {};
}

std::vector<unsigned char> getShownPlayers(const GameWorldBase& world, const unsigned char viewer, const bool isReplay)
{
    // (as the statistics window chooses the players it shows)
    const unsigned visibility = isReplay ? 0u : world.getGGS().getSelection(AddonId::STATISTICS_VISIBILITY);
    std::vector<unsigned char> players;
    for(unsigned i = 0; i < world.getNumPlayers(); ++i)
    {
        if(!world.getPlayer(i).isUsed())
            continue;
        const auto id = static_cast<unsigned char>(i);
        bool isShown = false;
        switch(visibility)
        {
            case 0: isShown = true; break;
            case 1: isShown = world.getPlayer(viewer).isAlly(id); break;
            case 2: isShown = id == viewer; break;
            default: break;
        }
        if(isShown)
            players.push_back(id);
    }
    return players;
}

Chart getChart(const Graph& graph, const std::vector<GoodType>& goods, const unsigned char ownPlayer,
               const std::vector<unsigned char>& players)
{
    Chart chart;
    const bool isOwnOn = helpers::contains(players, ownPlayer);
    if(graph.category)
    {
        if(isOwnOn)
            chart.curves.push_back(Curve{graph.category, {}, ownPlayer});
        for(const unsigned char player : players)
        {
            if(player != ownPlayer)
                chart.curves.push_back(Curve{graph.category, {}, player});
        }
        return chart;
    }
    chart.hasUncountedGoods =
      helpers::containsIf(goods, [](const GoodType good) { return !getMerchandiseGroup(good); });
    if(!isOwnOn)
        return chart;
    // The goods produced count the same for each group: one scale
    std::vector<MerchandiseGroup> groups = getMerchandiseGroups(goods);
    if(groups.size() > MAX_CURVES)
        groups.resize(MAX_CURVES);
    for(const MerchandiseGroup group : groups)
        chart.curves.push_back(Curve{std::nullopt, group, ownPlayer});
    return chart;
}

uiTokens::Rgba getPlayerCurveColor(const unsigned playerColor)
{
    const tok::Rgba color = tok::fromArgb(playerColor);
    return tok::Rgba(color.r, color.g, color.b, 0xff);
}

uiTokens::Rgba getCurveColor(const Chart& chart, const size_t index, const unsigned playerColor)
{
    RTTR_Assert(index < chart.curves.size());
    if(chart.curves[index].category)
        return getPlayerCurveColor(playerColor);
    return CURVE_COLORS[index % CURVE_COLORS.size()];
}

std::vector<ListEntry> getList(const Chart& chart, const unsigned char ownPlayer,
                               const std::vector<unsigned char>& shownPlayers)
{
    std::vector<ListEntry> list;
    if(helpers::contains(shownPlayers, ownPlayer))
    {
        list.push_back(ListEntry{ownPlayer, std::nullopt});
        for(const Curve& curve : chart.curves)
        {
            if(!curve.category)
                list.push_back(ListEntry{ownPlayer, curve.group});
        }
    }
    for(const unsigned char player : shownPlayers)
    {
        if(player != ownPlayer)
            list.push_back(ListEntry{player, std::nullopt});
    }
    return list;
}

std::array<unsigned, NUM_STAT_STEPS> getStepIndices(const unsigned currentIndex)
{
    RTTR_Assert(currentIndex < NUM_STAT_STEPS);
    std::array<unsigned, NUM_STAT_STEPS> indices{};
    for(unsigned i = 0; i < NUM_STAT_STEPS; ++i)
        indices[i] = (currentIndex + 1 + i) % NUM_STAT_STEPS;
    return indices;
}

std::vector<unsigned> getValues(const GamePlayer& player, const StatisticTime time, const StatisticType category)
{
    const GamePlayer::Statistic& statistic = player.getStatistic(time);
    std::vector<unsigned> values;
    for(const unsigned index : getStepIndices(statistic.currentIndex))
        values.push_back(statistic.data[category][index]);
    return values;
}

std::vector<unsigned> getProduced(const GamePlayer& player, const StatisticTime time, const MerchandiseGroup group)
{
    const GamePlayer::Statistic& statistic = player.getStatistic(time);
    std::vector<unsigned> values;
    for(const unsigned index : getStepIndices(statistic.currentIndex))
        values.push_back(statistic.merchandiseData[static_cast<unsigned>(group)][index]);
    return values;
}

Scale getScale(const std::vector<std::vector<unsigned>>& series)
{
    std::optional<Scale> scale;
    for(const std::vector<unsigned>& values : series)
    {
        for(const unsigned value : values)
        {
            if(!scale)
                scale = Scale{value, value};
            scale->low = std::min(scale->low, value);
            scale->high = std::max(scale->high, value);
        }
    }
    if(!scale)
        return Scale{0, 1};
    if(scale->low == scale->high)
    {
        if(scale->low > 0)
            --scale->low;
        ++scale->high;
    }
    return *scale;
}

std::vector<DrawPoint> getCurve(const std::vector<unsigned>& values, const Rect& area, const Scale& scale)
{
    RTTR_Assert(scale.high > scale.low);
    std::vector<DrawPoint> curve;
    if(values.empty())
        return curve;
    const auto width = static_cast<int>(area.getSize().x);
    const auto height = static_cast<uint64_t>(area.getSize().y);
    const uint64_t range = scale.high - scale.low;
    const auto lastStep = static_cast<int>(std::max<size_t>(values.size() - 1u, 1u));
    for(size_t i = 0; i < values.size(); ++i)
    {
        const unsigned value = std::clamp(values[i], scale.low, scale.high) - scale.low;
        const int x = area.left + static_cast<int>(i) * width / lastStep;
        const int y = area.bottom - static_cast<int>(value * height / range);
        curve.emplace_back(x, y);
    }
    return curve;
}

Axis getAxis(const Scale& scale, const unsigned maxSteps)
{
    RTTR_Assert(scale.high > scale.low);
    RTTR_Assert(maxSteps > 0u);
    for(uint64_t power = 1;; power *= 10)
    {
        for(const uint64_t factor : {1u, 2u, 5u})
        {
            const uint64_t step = factor * power;
            const uint64_t low = scale.low / step * step;
            const uint64_t high = (scale.high + step - 1) / step * step;
            if((high - low) / step <= maxSteps)
            {
                return Axis{Scale{static_cast<unsigned>(low), static_cast<unsigned>(std::min<uint64_t>(
                                                                high, std::numeric_limits<unsigned>::max()))},
                            static_cast<unsigned>(step)};
            }
        }
    }
}

unsigned getStepSeconds(const StatisticTime time)
{
    unsigned seconds = FIRST_STEP_SECONDS;
    for(auto t = static_cast<unsigned>(time); t > 0; --t)
        seconds *= STEPS_PER_LONGER_STEP;
    return seconds;
}

TimeSpan getTimeSpan(const StatisticTime time, const unsigned currentGF,
                     const std::array<unsigned, TIMES.size()>& counters)
{
    constexpr auto gfsPerStep = static_cast<unsigned>(durationToGfs(std::chrono::seconds(FIRST_STEP_SECONDS)));
    // The newest value of a longer time is as many steps of the next shorter time older as that has taken since
    auto newest = static_cast<int>(currentGF / gfsPerStep * FIRST_STEP_SECONDS);
    for(size_t i = 0; i < TIMES.size() && TIMES[i] != time; ++i)
        newest -= static_cast<int>(counters[i] * getStepSeconds(TIMES[i]));
    const auto oldest = newest - static_cast<int>((NUM_STAT_STEPS - 1u) * getStepSeconds(time));
    return TimeSpan{oldest, newest};
}

std::vector<int> getTimeMarks(const TimeSpan& span, const int width, const int minDistance)
{
    RTTR_Assert(span.newest > span.oldest);
    const int range = span.newest - span.oldest;
    int step = TIME_MARK_STEPS.back();
    for(const int candidate : TIME_MARK_STEPS)
    {
        if(static_cast<int64_t>(candidate) * width >= static_cast<int64_t>(minDistance) * range)
        {
            step = candidate;
            break;
        }
    }
    std::vector<int> marks;
    const int first = (std::max(0, span.oldest) + step - 1) / step * step;
    for(int seconds = first; seconds <= span.newest; seconds += step)
        marks.push_back(seconds);
    return marks;
}

std::string getTimeText(const int seconds)
{
    RTTR_Assert(seconds >= 0);
    const int hours = seconds / SECONDS_PER_HOUR;
    const int minutes = seconds % SECONDS_PER_HOUR / SECONDS_PER_MINUTE;
    const int rest = seconds % SECONDS_PER_MINUTE;
    std::string text = std::to_string(hours) + (minutes < 10 ? ":0" : ":") + std::to_string(minutes);
    if(rest != 0)
        text += (rest < 10 ? ":0" : ":") + std::to_string(rest);
    return text;
}

Layout getLayout(const Extent& screenSize, const std::vector<Graph>& graphs, const std::vector<ListEntry>& list,
                 const Chart& chart, const std::optional<int> leftWindowRight, const WindowPlace& place)
{
    const int listHeight = static_cast<int>(list.size()) * ROW_HEIGHT;
    const int noteHeight = chart.hasUncountedGoods ? NOTE_HEIGHT : 0;
    const int chartHeight =
      GRAPH_BUTTON_HEIGHT + CHART_GAP + SHEET_HEIGHT + noteHeight + CHART_GAP + TIME_BUTTON_HEIGHT;
    const int contentHeight = std::max(listHeight, chartHeight);
    const int height = PAD + panels::CLOSE_SIZE + HEADING_GAP + contentHeight + PAD;
    const int left0 = leftWindowRight ? *leftWindowRight + panels::GAP : panels::SCREEN_MARGIN;
    const int room = static_cast<int>(screenSize.x) - panels::SCREEN_MARGIN - left0 - WIDTH;
    const Extent size(WIDTH + std::clamp(room, 0, LIST_EXTRA_WIDTH), height);
    Layout layout;
    layout.frame = panels::getFrame(screenSize, size);
    if(leftWindowRight)
    {
        // (a frame of no size at the right edge of the window at the left, in the height of this one)
        layout.frame =
          panels::getFrameBeside(screenSize, Rect(Position(*leftWindowRight, layout.frame.top), Extent(0, 0)), size);
    }
    layout.frame = place.getFrame(screenSize, layout.frame);
    // A window wider than the smallest gives the room to the list up to its extra width and the rest to the sheet; a
    // higher one to the sheet; the buttons keep their size
    const int innerWidth = static_cast<int>(layout.frame.getSize().x) - 2 * PAD;
    const int extraWidth = static_cast<int>(layout.frame.getSize().x) - WIDTH;
    const int listWidth = LIST_WIDTH + std::clamp(extraWidth, 0, LIST_EXTRA_WIDTH);
    const int sheetWidth = CHART_WIDTH + extraWidth - (listWidth - LIST_WIDTH);
    const int sheetHeight =
      SHEET_HEIGHT + contentHeight - chartHeight + static_cast<int>(layout.frame.getSize().y) - height;
    const int left = layout.frame.left + PAD;
    int y = layout.frame.top + PAD;
    layout.closeButton = Rect(Position(left, y), Extent(panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    layout.maximizeButton =
      Rect(Position(left + innerWidth - panels::CLOSE_SIZE, y), Extent(panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    layout.heading =
      Rect(Position(layout.closeButton.right, y), Extent(innerWidth - 2 * panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    y += panels::CLOSE_SIZE + HEADING_GAP;
    const int chartLeft = left;
    const int listLeft = left + sheetWidth + COLUMN_GAP;
    layout.list = list;
    for(size_t i = 0; i < list.size(); ++i)
        layout.rows.push_back(
          Rect(Position(listLeft, y + static_cast<int>(i) * ROW_HEIGHT), Extent(listWidth, ROW_HEIGHT)));
    layout.graphs = graphs;
    if(!graphs.empty())
    {
        const auto numGraphs = static_cast<int>(graphs.size());
        const int buttonWidth = (CHART_WIDTH - (numGraphs - 1) * GRAPH_BUTTON_GAP) / numGraphs;
        for(int i = 0; i < numGraphs; ++i)
        {
            layout.graphButtons.push_back(Rect(Position(chartLeft + i * (buttonWidth + GRAPH_BUTTON_GAP), y),
                                               Extent(buttonWidth, GRAPH_BUTTON_HEIGHT)));
        }
    }
    y += GRAPH_BUTTON_HEIGHT + CHART_GAP;
    layout.chart = chart;
    layout.sheet = Rect(Position(chartLeft, y), Extent(sheetWidth, sheetHeight));
    y += sheetHeight;
    if(chart.hasUncountedGoods)
    {
        layout.note = Rect(Position(chartLeft, y), Extent(sheetWidth, NOTE_HEIGHT));
        y += NOTE_HEIGHT;
    }
    y += CHART_GAP;
    const int timeWidth =
      (CHART_WIDTH - static_cast<int>(TIMES.size() - 1) * TIME_BUTTON_GAP) / static_cast<int>(TIMES.size());
    for(size_t i = 0; i < TIMES.size(); ++i)
    {
        layout.timeButtons[i] = Rect(Position(chartLeft + static_cast<int>(i) * (timeWidth + TIME_BUTTON_GAP), y),
                                     Extent(timeWidth, TIME_BUTTON_HEIGHT));
    }
    return layout;
}

Graph getGraph(const Sheet sheet, const bool hasCoins)
{
    const std::vector<Graph> graphs = getGraphs(sheet, hasCoins);
    const std::optional<Graph>& chosen = graph_[static_cast<size_t>(sheet)];
    return chosen && helpers::contains(graphs, *chosen) ? *chosen : graphs.front();
}

void setGraph(const Sheet sheet, const Graph& graph)
{
    RTTR_Assert(helpers::contains(getGraphs(sheet, true), graph));
    graph_[static_cast<size_t>(sheet)] = graph;
}

bool isPlayerOn(const unsigned char player)
{
    RTTR_Assert(player < MAX_PLAYERS);
    return !isPlayerOff_[player];
}

void setPlayerOn(const unsigned char player, const bool isOn)
{
    RTTR_Assert(player < MAX_PLAYERS);
    isPlayerOff_[player] = !isOn;
}

float getOpening(const std::chrono::milliseconds sinceOpened)
{
    const float passed =
      std::clamp(static_cast<float>(sinceOpened.count()) / static_cast<float>(OPENING_DURATION.count()), 0.f, 1.f);
    const float rest = 1.f - passed;
    return 1.f - rest * rest * rest;
}

Rect getUnfoldedFrame(const Rect& frame, const int titleBarBottom, const float opening)
{
    RTTR_Assert(titleBarBottom >= frame.top && titleBarBottom <= frame.bottom);
    const int folded = frame.bottom - titleBarBottom;
    const int shown = static_cast<int>(std::lround(std::clamp(opening, 0.f, 1.f) * static_cast<float>(folded)));
    return Rect(frame.getOrigin(), Extent(frame.getSize().x, titleBarBottom - frame.top + shown));
}

StatisticTime getTime()
{
    return time_;
}

void setTime(const StatisticTime time)
{
    time_ = time;
}

bool isOpen()
{
    return isOpen_;
}

void setOpen(const bool open)
{
    if(open && !isOpen_)
        openedAt_ = getInterfaceTime();
    isOpen_ = open;
    place_.stopDrag();
    if(open)
        panels::closeOthers(switcher::SideWindow::Statistics);
}

bool isShown()
{
    return isOpen_ && switcher::isShown() && current() != View::Off;
}

bool coversLeftWindows()
{
    return isShown() && place_.isMaximized();
}

void draw(const GamePlayer& player)
{
    if(!isShown())
        return;
    const Content content = getContent(player);
    const Layout layout = getLayoutFor(content);
    // (a time before the opening, as in a capture of another game, shows it open)
    const std::chrono::milliseconds sinceOpened = getInterfaceTime() - openedAt_;
    const float opening = sinceOpened.count() < 0 ? 1.f : getOpening(sinceOpened);
    const Rect frame = getUnfoldedFrame(layout.frame, getTitleBarOf(layout).bottom, opening);
    panels::drawFrame(frame);
    std::optional<std::string> tooltip;
    {
        // While the window unfolds, what lies below its frame is not drawn yet
        std::optional<uiPainter::ScissorScope> unfolding;
        if(frame != layout.frame)
            unfolding.emplace(toRect(frame));
        panels::drawHeadingLine(layout.heading, _("Statistics"), true);
        panels::drawCloseButton(layout.closeButton);
        drawMaximizeButton(layout.maximizeButton, place_.isMaximized());
        const Grip grip = place_.isDragging() ?
                            place_.getDragged() :
                            place_.getGrip(layout.frame, getTitleBarOf(layout), VIDEODRIVER.getMousePos());
        drawResizeGrip(layout.frame, grip != Grip::None && grip != Grip::Move);
        for(size_t i = 0; i < layout.graphs.size(); ++i)
            drawTextButton(layout.graphButtons[i], getGraphName(layout.graphs[i]), layout.graphs[i] == content.graph);
        for(size_t i = 0; i < TIMES.size(); ++i)
            drawTextButton(layout.timeButtons[i], getTimeName(TIMES[i]), TIMES[i] == time_);
        if(content.graph)
        {
            drawList(layout, *content.graph, player);
            drawChart(layout, content, player);
            for(size_t i = 0; i < layout.list.size(); ++i)
            {
                if(!isActive(*content.graph, layout.list[i], player.getPlayerId())
                   && isPointInRect(VIDEODRIVER.getMousePos(), layout.rows[i]))
                    tooltip = _("The game counts the goods produced only for the own player");
            }
        }
    }
    if(tooltip)
        panels::drawTooltip(*tooltip);
}

bool onLeftDown(const Position& pos, const GamePlayer& player)
{
    if(!isShown())
        return false;
    const Content content = getContent(player);
    const Layout layout = getLayoutFor(content);
    if(!isPointInRect(pos, layout.frame))
        return false;
    if(isPointInRect(pos, layout.closeButton))
    {
        setOpen(false);
        return true;
    }
    if(isPointInRect(pos, layout.maximizeButton))
    {
        place_.setMaximized(!place_.isMaximized());
        return true;
    }
    if(place_.startDrag(layout.frame, getTitleBarOf(layout), pos, getStandardSize(content)))
        return true;
    for(size_t i = 0; i < TIMES.size(); ++i)
    {
        if(isPointInRect(pos, layout.timeButtons[i]))
            setTime(TIMES[i]);
    }
    const std::optional<Sheet> sheet = getSheet(current(), chain::getTab());
    for(size_t i = 0; i < layout.graphs.size() && sheet; ++i)
    {
        if(isPointInRect(pos, layout.graphButtons[i]))
            setGraph(*sheet, layout.graphs[i]);
    }
    // A row of a player switches his curves on or off
    for(size_t i = 0; i < layout.list.size() && content.graph; ++i)
    {
        const ListEntry& entry = layout.list[i];
        if(!entry.group && isActive(*content.graph, entry, player.getPlayerId()) && isPointInRect(pos, layout.rows[i]))
            setPlayerOn(entry.player, !isPlayerOn(entry.player));
    }
    return true;
}

bool onMouseMove(const Position& pos)
{
    return followMouse(place_, pos, isShown());
}

bool onLeftUp(const Position& pos, const bool isDoubleClick, const GamePlayer& player)
{
    const bool wasMoved = place_.getDragged() == Grip::Move;
    const bool wasDragged = place_.stopDrag();
    // A double click on the title bar draws the window as large as it gets and back, as the windows of many systems
    if(!wasMoved || !isDoubleClick || !isShown())
        return wasDragged;
    const Layout layout = getLayoutFor(getContent(player));
    if(isPointInRect(pos, getTitleBarOf(layout)) && !isPointInRect(pos, layout.closeButton)
       && !isPointInRect(pos, layout.maximizeButton))
        place_.setMaximized(!place_.isMaximized());
    return true;
}

HeadingRow getHeadingRow(const Rect& row)
{
    const auto size = static_cast<int>(row.getSize().y);
    HeadingRow result;
    result.button = Rect(Position(row.right - size, row.top), Extent(size, size));
    result.heading = Rect(row.getOrigin(),
                          Extent(std::max(0, static_cast<int>(row.getSize().x) - size - BUTTON_GAP), row.getSize().y));
    return result;
}

void drawButton(const Rect& button)
{
    panels::drawPictureButton(button, isOpen_, BUTTON_PICTURE);
    buttonDrawn_ = button;
}

void drawButtonTooltip()
{
    if(buttonDrawn_ && isPointInRect(VIDEODRIVER.getMousePos(), *buttonDrawn_))
        panels::drawTooltip(_("Statistics"));
    buttonDrawn_.reset();
}

} // namespace graphicsMod::farView::statistics
