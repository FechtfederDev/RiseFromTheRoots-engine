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
#include "graphicsMod/core/DevConfig.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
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
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <string>

namespace graphicsMod::farView::statistics {

namespace {
    namespace tok = uiTokens;

    constexpr int WIDTH = 300;
    /// The picture of the statistics in the main menu of the game (iwMainMenu)
    constexpr unsigned BUTTON_PICTURE = 166;
    /// Free space between a heading and the button of the statistics at its right
    constexpr int BUTTON_GAP = 4;
    constexpr int PAD = 10;
    /// Space under the name of the window and under the buttons of the time
    constexpr int HEADING_GAP = 6;
    constexpr int TIME_BUTTON_HEIGHT = 22;
    constexpr int TIME_BUTTON_GAP = 4;
    constexpr int TIME_GAP = 8;
    /// The button of all graphs and the buttons of the categories with the pictures of the statistics window
    constexpr int CATEGORY_BUTTON_HEIGHT = 26;
    constexpr int ALL_BUTTON_WIDTH = 48;
    constexpr int CATEGORY_BUTTON_WIDTH = 32;
    constexpr int CATEGORY_GAP = 8;
    /// The picture of a category inside its button, as the buttons of the statistics window leave a margin
    constexpr Extent PICTURE_INSET(4, 3);
    /// The sheet of the chart: high enough for several curves, the window still fits beside the window of the goods
    /// on a screen 600 high
    constexpr int SHEET_HEIGHT = 140;
    /// The legend under the sheet: a row per curve with a stroke in its colour, a picture, the name and the value
    constexpr int LEGEND_GAP = 6;
    constexpr int LEGEND_ROW_HEIGHT = 18;
    constexpr int LEGEND_STROKE_LENGTH = 14;
    constexpr int LEGEND_PICTURE_SIZE = 16;
    constexpr int LEGEND_SPACE = 4;
    /// Room for the value at the right of a row ("100%" and up to six digits)
    constexpr int VALUE_WIDTH = 64;
    constexpr int NOTE_HEIGHT = 16;
    /// The values of the top and of the bottom of the scale, small at the left of the sheet (the note under the legend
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

    /// The curves of the own player: bronze for the first, then verdigris, copper, ivory, pale gold and pewter, the
    /// metals of the plan look, told apart on the dark sheet. The other players have their colours, as in the
    /// statistics window and on the map table, the own player keeps the bronze.
    constexpr std::array<tok::Rgba, MAX_CURVES + 1> CURVE_COLORS = {
      tok::ORNAMENT,   tok::Rgba(0x4e, 0x9e, 0x86, 0xff), tok::Rgba(0xc8, 0x64, 0x2e, 0xff),
      tok::TEXT_TITLE, tok::Rgba(0xe2, 0xc8, 0x7a, 0xff), tok::Rgba(0x8f, 0xa3, 0xb0, 0xff)};
    /// Verdigris under a single curve
    constexpr tok::Rgba AREA_COLOR(0x4e, 0x9e, 0x86, 0xff);

    StatisticTime time_ = StatisticTime::T15Minutes;
    bool isOpen_ = false;
    std::array<std::optional<StatisticType>, NUM_VIEWS> focus_{};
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

    /// The picture and the name of a category as on the buttons of the statistics window
    ITexture* getCategoryPicture(const StatisticType category)
    {
        switch(category)
        {
            case StatisticType::Country: return LOADER.getTextureN("io", 167);
            case StatisticType::Buildings: return LOADER.getTextureN("io", 168);
            case StatisticType::Inhabitants: return LOADER.getTextureN("io", 169);
            case StatisticType::Merchandise: return LOADER.getTextureN("io", 170);
            case StatisticType::Military: return LOADER.getTextureN("io", 171);
            case StatisticType::Gold: return LOADER.getTextureN("io", 172);
            case StatisticType::Productivity: return LOADER.getTextureN("io", 173);
            case StatisticType::Vanquished: return LOADER.getTextureN("io", 217);
            case StatisticType::Tournament: return nullptr;
        }
        return nullptr;
    }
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

    /// The focus of the view if the view still has that category (the gold goes with the coins)
    std::optional<StatisticType> getFocusOf(const View view, const std::vector<StatisticType>& categories)
    {
        const std::optional<StatisticType> focus = getFocus(view);
        return focus && helpers::contains(categories, *focus) ? focus : std::nullopt;
    }

    /// What the window shows now for the player of the view
    struct Content
    {
        std::vector<StatisticType> categories;
        Chart chart;
    };
    Content getContent(const GamePlayer& player)
    {
        const View view = current();
        const std::vector<GoodType> goods = goods::getGoods();
        Content content{getCategories(view, goods), {}};
        const std::vector<unsigned char> shown =
          getShownPlayers(player.getGameWorld(), player.getPlayerId(), GAMECLIENT.isReplayModeOn());
        content.chart = getChart(view, goods, getFocusOf(view, content.categories), player.getPlayerId(), shown);
        return content;
    }

    Layout getLayoutFor(const Content& content)
    {
        const Extent screenSize = VIDEODRIVER.getRenderSize();
        return getLayout(screenSize, content.categories, content.chart, panels::getLeftWindowRight(screenSize), place_);
    }
    /// The size of the window where the player has not drawn it larger: the smallest it gets
    Extent getStandardSize(const Content& content)
    {
        const Extent screenSize = VIDEODRIVER.getRenderSize();
        return getLayout(screenSize, content.categories, content.chart, panels::getLeftWindowRight(screenSize))
          .frame.getSize();
    }
    Rect getTitleBarOf(const Layout& layout) { return getTitleBar(layout.frame, layout.heading); }

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    void drawTextButton(const Rect& button, const std::string& text, const bool isChosen)
    {
        const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
        const uiPainter::RectF r = toRect(button);
        uiPainter::fillRoundRect(r, tok::RADIUS,
                                 isChosen ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isChosen || isHovered ? tok::ORNAMENT : tok::LINE);
        const DrawPoint centre(button.left + static_cast<int>(button.getSize().x) / 2, panels::getCentreY(button));
        panels::drawText(uiFont::Face::Text, panels::BUTTON_TEXT_SIZE, centre, text,
                         FontStyle::CENTER | FontStyle::VCENTER, isChosen ? tok::TEXT_SELECTED : tok::TEXT);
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
    /// What the vertical axis of the chart measures: the category of a scale shared, the goods produced in each step,
    /// or that each curve has its own range
    std::string getAxisCaption(const Chart& chart)
    {
        if(!chart.isShared || chart.curves.empty())
            return _("Each curve over its own range, values in the legend");
        if(const std::optional<StatisticType> category = chart.curves.front().category)
            return getCategoryCaption(*category);
        return helpers::format(_("Goods produced per %1%"), getDurationText(getStepSeconds(time_)));
    }

    /// The x of a game time on the time axis of the area
    float getTimeX(const Rect& area, const TimeSpan& span, const int seconds)
    {
        const auto width = static_cast<float>(area.getSize().x);
        return static_cast<float>(area.left)
               + width * static_cast<float>(seconds - span.oldest) / static_cast<float>(span.newest - span.oldest);
    }

    /// The sheet: at its top what the axes measure, a line at each round mark of a shared scale with its value at the
    /// left (else at the top, the middle and the bottom), a line at each round mark of the game time with the time
    /// under the curves
    void drawSheet(const Rect& sheet, const std::string& caption, const std::optional<Axis>& axis, const TimeSpan& span)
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
        if(axis)
        {
            const uint64_t range = axis->scale.high - axis->scale.low;
            for(uint64_t value = axis->scale.low; value <= axis->scale.high; value += axis->step)
            {
                const float y = uiPainter::snap(
                  area.bottom - (area.bottom - area.top) * static_cast<float>(value - axis->scale.low) / range, pixel);
                uiPainter::line(area.left, y, area.right, y, hairline, tok::CHART_GRID);
                panels::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE,
                                 DrawPoint(textRight, static_cast<int>(std::lround(y))), std::to_string(value),
                                 FontStyle::RIGHT | FontStyle::VCENTER, tok::TEXT_QUIET);
            }
        } else
        {
            for(const float y : {area.top, (area.top + area.bottom) / 2.f, area.bottom})
            {
                const float snapped = uiPainter::snap(y, pixel);
                uiPainter::line(area.left, snapped, area.right, snapped, hairline, tok::CHART_GRID);
            }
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
            width = std::max(width, panels::getTextWidth(row.text, SCALE_TEXT_SIZE)
                                      + (row.color ? LEGEND_STROKE_LENGTH + LEGEND_SPACE : 0));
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
                uiPainter::line(left, static_cast<float>(y), left + LEGEND_STROKE_LENGTH, static_cast<float>(y),
                                CURVE_WIDTH, *row.color);
                textLeft += LEGEND_STROKE_LENGTH + LEGEND_SPACE;
            }
            panels::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE, DrawPoint(textLeft, y), row.text,
                             FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
            y += READOUT_ROW_HEIGHT;
        }
    }

    /// The area under the curve from its colour at the curve to nothing at the bottom of the sheet
    void drawArea(const std::vector<DrawPoint>& curve, const Rect& sheet)
    {
        const auto bottom = static_cast<float>(sheet.bottom);
        const tok::Rgba top = tok::withAlpha(AREA_COLOR, AREA_ALPHA);
        const tok::Rgba none = tok::withAlpha(AREA_COLOR, 0.f);
        for(size_t i = 1; i < curve.size(); ++i)
        {
            const PointF a(curve[i - 1]);
            const PointF b(curve[i]);
            uiPainter::fillGradientQuad({a, b, PointF(b.x, bottom), PointF(a.x, bottom)}, {top, top, none, none});
        }
    }

    std::string getValueText(const Curve& curve, const unsigned value)
    {
        return curve.category == StatisticType::Productivity ? std::to_string(value) + "%" : std::to_string(value);
    }

    /// The curves of other players than the own one compare a category between the players
    bool comparesPlayers(const Chart& chart, const unsigned char ownPlayer)
    {
        return helpers::containsIf(chart.curves,
                                    [ownPlayer](const Curve& curve) { return curve.player != ownPlayer; });
    }

    tok::Rgba getColor(const GameWorldBase& world, const Chart& chart, const size_t index,
                       const unsigned char ownPlayer)
    {
        const Curve& curve = chart.curves[index];
        if(comparesPlayers(chart, ownPlayer))
        {
            if(curve.player == ownPlayer)
                return CURVE_COLORS[0];
            const tok::Rgba color = tok::fromArgb(world.getPlayer(curve.player).color);
            return tok::Rgba(color.r, color.g, color.b, 0xff);
        }
        return CURVE_COLORS[index % CURVE_COLORS.size()];
    }

    /// A row of the legend: the stroke in the colour of the curve, the picture of the category or the group (the name
    /// of the player when the players are compared) and the value now: the own one as the game counts it now, those
    /// of the other players the newest of their curve, as the statistics window draws it
    void drawLegendRow(const Rect& row, const Curve& curve, const tok::Rgba& color, const std::string& name,
                       const unsigned value, const bool withPicture)
    {
        const auto y = static_cast<float>(panels::getCentreY(row));
        const auto left = static_cast<float>(row.left);
        uiPainter::line(left, y, left + LEGEND_STROKE_LENGTH, y, CURVE_WIDTH, color);
        int textLeft = row.left + LEGEND_STROKE_LENGTH + LEGEND_SPACE;
        if(withPicture)
        {
            const Rect picture(Position(textLeft, panels::getCentreY(row) - LEGEND_PICTURE_SIZE / 2),
                               Extent(LEGEND_PICTURE_SIZE, LEGEND_PICTURE_SIZE));
            if(ITexture* texture = curve.category ? getCategoryPicture(*curve.category) : getGroupPicture(curve.group))
                panels::drawFittedPicture(*texture, picture);
            textLeft = picture.right + LEGEND_SPACE;
        }
        const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), row) && withPicture && curve.category;
        panels::drawText(uiFont::Face::Text, panels::ROW_TEXT_SIZE, DrawPoint(textLeft, panels::getCentreY(row)), name,
                         FontStyle::LEFT | FontStyle::VCENTER, isHovered ? tok::TEXT_SELECTED : tok::TEXT);
        panels::drawText(uiFont::Face::Text, panels::ROW_TEXT_SIZE, DrawPoint(row.right, panels::getCentreY(row)),
                         getValueText(curve, value), FontStyle::RIGHT | FontStyle::VCENTER, tok::TEXT);
    }

    /// The time span of the series of the time the window shows
    TimeSpan getTimeSpanOf(const GamePlayer& player)
    {
        std::array<unsigned, TIMES.size()> counters{};
        for(size_t i = 0; i < TIMES.size(); ++i)
            counters[i] = player.getStatistic(TIMES[i]).counter;
        return getTimeSpan(time_, player.getGameWorld().getEvMgr().getCurrentGF(), counters);
    }

    std::string getCurveName(const GameWorldBase& world, const Curve& curve, const bool isComparison)
    {
        if(isComparison)
            return world.getPlayer(curve.player).name;
        return curve.category ? getCategoryName(*curve.category) : getGroupName(curve.group);
    }

    void drawChart(const Layout& layout, const GamePlayer& player)
    {
        const Chart& chart = layout.chart;
        const GameWorldBase& world = player.getGameWorld();
        const unsigned char own = player.getPlayerId();
        std::vector<std::vector<unsigned>> series;
        for(const Curve& curve : chart.curves)
            series.push_back(getSeries(world, curve));
        const Rect area = getCurveArea(layout.sheet);
        std::optional<Axis> axis;
        if(chart.isShared)
        {
            const int maxSteps = std::max(MIN_VALUE_STEPS, static_cast<int>(area.getSize().y) / VALUE_MARK_DISTANCE);
            axis = getAxis(getScale(series), static_cast<unsigned>(maxSteps));
        }
        const TimeSpan span = getTimeSpanOf(player);
        drawSheet(layout.sheet, getAxisCaption(chart), axis, span);
        const float pixel = uiPainter::getScale();
        const bool isComparison = comparesPlayers(chart, own);
        std::vector<std::vector<DrawPoint>> curves(series.size());
        // The own curve last, so it lies over those of the other players
        for(size_t n = series.size(); n-- > 0;)
        {
            const size_t i = isComparison ? (n + 1) % series.size() : n;
            curves[i] = getCurve(series[i], area, axis ? axis->scale : getScale({series[i]}));
            if(series.size() == 1u)
                drawArea(curves[i], area);
            const tok::Rgba color = getColor(world, chart, i, own);
            uiPainter::polyline(curves[i], CURVE_WIDTH, color, pixel);
            if(!curves[i].empty())
                uiPainter::glow(PointF(curves[i].back()), DOT_RADIUS, color);
        }
        for(size_t i = 0; i < layout.legend.size() && i < chart.curves.size(); ++i)
        {
            const Curve& curve = chart.curves[i];
            const bool isOwnNow = curve.player == own && curve.category;
            const unsigned value =
              isOwnNow ? player.getStatisticCurrentValue(*curve.category) : (series[i].empty() ? 0u : series[i].back());
            drawLegendRow(layout.legend[i], curve, getColor(world, chart, i, own),
                          getCurveName(world, curve, isComparison), value, !isComparison);
        }
        if(layout.note)
        {
            panels::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE,
                             DrawPoint(layout.note->left, panels::getCentreY(*layout.note)),
                             _("Some goods chosen are counted by no statistics"), FontStyle::LEFT | FontStyle::VCENTER,
                             tok::TEXT_QUIET);
        }
        // The values under the mouse: a line at its step, a dot on each curve and a box with the time and the values
        const std::optional<size_t> step = getStepAtMouse(area, series.empty() ? 0u : series.front().size());
        if(!step)
            return;
        const auto x = static_cast<float>(curves.front()[*step].x);
        uiPainter::line(x, static_cast<float>(area.top), x, static_cast<float>(area.bottom), tok::LINE_WIDTH,
                        tok::CHART_AXIS);
        const int seconds = span.oldest + static_cast<int>(*step * getStepSeconds(time_));
        std::vector<ReadoutRow> rows{{std::nullopt, seconds < 0 ? std::string("-") : getTimeText(seconds)}};
        for(size_t i = 0; i < series.size(); ++i)
        {
            const tok::Rgba color = getColor(world, chart, i, own);
            uiPainter::glow(PointF(curves[i][*step]), DOT_RADIUS, color);
            rows.push_back({color, getCurveName(world, chart.curves[i], isComparison) + ": "
                                     + getValueText(chart.curves[i], series[i][*step])});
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

std::vector<StatisticType> getCategories(const View view, const std::vector<GoodType>& goods)
{
    switch(view)
    {
        // (the building sites have no window at the left, so no button of the statistics)
        case View::Off: return {};
        case View::Military: return {StatisticType::Country, StatisticType::Military, StatisticType::Vanquished};
        case View::Transport:
            // The gold only with the coins chosen, so it does not stay with every good
            if(helpers::contains(goods, GoodType::Coins))
                return {StatisticType::Merchandise, StatisticType::Gold};
            return {StatisticType::Merchandise};
        case View::Economy: return {StatisticType::Productivity, StatisticType::Buildings, StatisticType::Inhabitants};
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

Chart getChart(const View view, const std::vector<GoodType>& goods, const std::optional<StatisticType> focus,
               const unsigned char ownPlayer, const std::vector<unsigned char>& shownPlayers)
{
    Chart chart;
    const std::vector<StatisticType> categories = getCategories(view, goods);
    if(focus && helpers::contains(categories, *focus))
    {
        chart.curves.push_back(Curve{focus, {}, ownPlayer});
        for(const unsigned char player : shownPlayers)
        {
            if(player != ownPlayer)
                chart.curves.push_back(Curve{focus, {}, player});
        }
        return chart;
    }
    if(view == View::Transport)
    {
        // The goods produced count the same for each group: one scale
        std::vector<MerchandiseGroup> groups = getMerchandiseGroups(goods);
        if(groups.size() > MAX_CURVES)
            groups.resize(MAX_CURVES);
        for(const MerchandiseGroup group : groups)
            chart.curves.push_back(Curve{std::nullopt, group, ownPlayer});
        chart.hasUncountedGoods =
          helpers::containsIf(goods, [](const GoodType good) { return !getMerchandiseGroup(good); });
        if(chart.curves.empty())
            chart.curves.push_back(Curve{StatisticType::Merchandise, {}, ownPlayer});
        return chart;
    }
    for(const StatisticType category : categories)
        chart.curves.push_back(Curve{category, {}, ownPlayer});
    chart.isShared = chart.curves.size() <= 1u;
    return chart;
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

Layout getLayout(const Extent& screenSize, const std::vector<StatisticType>& categories, const Chart& chart,
                 const std::optional<int> leftWindowRight, const WindowPlace& place)
{
    const auto numCurves = static_cast<int>(chart.curves.size());
    int height = PAD + panels::CLOSE_SIZE + HEADING_GAP + TIME_BUTTON_HEIGHT + TIME_GAP;
    if(!categories.empty())
        height += CATEGORY_BUTTON_HEIGHT + TIME_GAP;
    height += SHEET_HEIGHT + LEGEND_GAP + numCurves * LEGEND_ROW_HEIGHT + (chart.hasUncountedGoods ? NOTE_HEIGHT : 0);
    height += PAD;
    const Extent size(WIDTH, height);
    Layout layout;
    layout.frame = panels::getFrame(screenSize, size);
    if(leftWindowRight)
    {
        // (a frame of no size at the right edge of the window at the left, in the height of this one)
        layout.frame =
          panels::getFrameBeside(screenSize, Rect(Position(*leftWindowRight, layout.frame.top), Extent(0, 0)), size);
    }
    layout.frame = place.getFrame(screenSize, layout.frame);
    // A window drawn larger gives the room to the sheet, the buttons keep their size
    const int innerWidth = static_cast<int>(layout.frame.getSize().x) - 2 * PAD;
    const int sheetHeight = SHEET_HEIGHT + static_cast<int>(layout.frame.getSize().y) - height;
    const int left = layout.frame.left + PAD;
    int y = layout.frame.top + PAD;
    layout.closeButton = Rect(Position(left, y), Extent(panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    layout.maximizeButton =
      Rect(Position(left + innerWidth - panels::CLOSE_SIZE, y), Extent(panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    layout.heading =
      Rect(Position(layout.closeButton.right, y), Extent(innerWidth - 2 * panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    y += panels::CLOSE_SIZE + HEADING_GAP;
    const int buttonWidth =
      (WIDTH - 2 * PAD - static_cast<int>(TIMES.size() - 1) * TIME_BUTTON_GAP) / static_cast<int>(TIMES.size());
    for(size_t i = 0; i < TIMES.size(); ++i)
    {
        layout.timeButtons[i] = Rect(Position(left + static_cast<int>(i) * (buttonWidth + TIME_BUTTON_GAP), y),
                                     Extent(buttonWidth, TIME_BUTTON_HEIGHT));
    }
    y += TIME_BUTTON_HEIGHT + TIME_GAP;
    layout.categories = categories;
    if(!categories.empty())
    {
        layout.allButton = Rect(Position(left, y), Extent(ALL_BUTTON_WIDTH, CATEGORY_BUTTON_HEIGHT));
        int x = layout.allButton.right + CATEGORY_GAP;
        for(size_t i = 0; i < categories.size(); ++i)
        {
            layout.categoryButtons.push_back(
              Rect(Position(x, y), Extent(CATEGORY_BUTTON_WIDTH, CATEGORY_BUTTON_HEIGHT)));
            x += CATEGORY_BUTTON_WIDTH + TIME_BUTTON_GAP;
        }
        y += CATEGORY_BUTTON_HEIGHT + TIME_GAP;
    }
    layout.chart = chart;
    layout.sheet = Rect(Position(left, y), Extent(innerWidth, sheetHeight));
    y += sheetHeight + LEGEND_GAP;
    for(int i = 0; i < numCurves; ++i)
    {
        layout.legend.push_back(Rect(Position(left, y), Extent(innerWidth, LEGEND_ROW_HEIGHT)));
        y += LEGEND_ROW_HEIGHT;
    }
    if(chart.hasUncountedGoods)
        layout.note = Rect(Position(left, y), Extent(innerWidth, NOTE_HEIGHT));
    return layout;
}

std::optional<StatisticType> getFocus(const View view)
{
    return focus_[static_cast<size_t>(view)];
}

void setFocus(const View view, const std::optional<StatisticType> focus)
{
    focus_[static_cast<size_t>(view)] = focus;
}

float getOpening(const std::chrono::milliseconds sinceOpened)
{
    const float passed = std::clamp(static_cast<float>(sinceOpened.count())
                                      / static_cast<float>(OPENING_DURATION.count()),
                                    0.f, 1.f);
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
    const Layout layout = getLayoutFor(getContent(player));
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
        for(size_t i = 0; i < TIMES.size(); ++i)
            drawTextButton(layout.timeButtons[i], getTimeName(TIMES[i]), TIMES[i] == time_);
        const std::optional<StatisticType> focus = getFocusOf(current(), layout.categories);
        if(!layout.categories.empty())
        {
            drawTextButton(layout.allButton, _("All"), !focus);
            if(isPointInRect(VIDEODRIVER.getMousePos(), layout.allButton))
                tooltip = _("All graphs of the own player");
        }
        for(size_t i = 0; i < layout.categories.size(); ++i)
        {
            const StatisticType category = layout.categories[i];
            const Rect& button = layout.categoryButtons[i];
            const bool isChosen = focus == category;
            const uiPainter::RectF r = toRect(button);
            const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
            uiPainter::fillRoundRect(r, tok::RADIUS,
                                     isChosen ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
            uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isChosen || isHovered ? tok::ORNAMENT : tok::LINE);
            if(ITexture* picture = getCategoryPicture(category))
            {
                const Rect inner(button.getOrigin() + Position(PICTURE_INSET), button.getSize() - PICTURE_INSET * 2u);
                panels::drawFittedPicture(*picture, inner);
            }
            if(isHovered)
                tooltip = getCategoryName(category) + ": " + _("all players");
        }
        drawChart(layout, player);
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
    const View view = current();
    if(!layout.categories.empty() && isPointInRect(pos, layout.allButton))
        setFocus(view, std::nullopt);
    for(size_t i = 0; i < layout.categories.size(); ++i)
    {
        if(isPointInRect(pos, layout.categoryButtons[i]))
            setFocus(view, layout.categories[i]);
    }
    // A row of a category in the legend of all graphs shows that category for all players
    if(!comparesPlayers(layout.chart, player.getPlayerId()))
    {
        for(size_t i = 0; i < layout.legend.size(); ++i)
        {
            const std::optional<StatisticType> category = layout.chart.curves[i].category;
            if(category && isPointInRect(pos, layout.legend[i]) && helpers::contains(layout.categories, *category))
                setFocus(view, category);
        }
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
