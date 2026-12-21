// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewStatistics.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewDistribution.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSidePanel.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "mygettext/mygettext.h"
#include "ogl/FontStyle.h"
#include <algorithm>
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
    constexpr int TIME_GAP = 10;
    /// The picture, the name and the value over a chart: the picture as large as in the window of the goods
    constexpr int CHART_HEADING_HEIGHT = 26;
    constexpr int PICTURE_SIZE = 22;
    constexpr int HEADING_INDENT = 28;
    /// Room for the value now at the right of the heading ("100%" and up to six digits)
    constexpr int VALUE_WIDTH = 64;
    /// The pictures of the groups under the heading of the goods produced, each with a stroke in the colour of its
    /// curve at its right
    constexpr int LEGEND_HEIGHT = 22;
    constexpr int LEGEND_PICTURE_SIZE = 20;
    constexpr int LEGEND_STROKE_LENGTH = 14;
    constexpr int LEGEND_GAP = 8;
    /// The sheet of a chart: low, so three charts fit with the window of the goods on a screen 600 high
    constexpr int SHEET_HEIGHT = 60;
    constexpr int SHEET_TOP_GAP = 4;
    constexpr int CHART_GAP = 10;
    /// The values of the top and of the bottom of the scale, small at the left of the sheet, the curves right of them
    /// and a little off the top and the bottom of the sheet
    constexpr float SCALE_TEXT_SIZE = 11.f;
    constexpr int SCALE_TEXT_INSET = 3;
    constexpr int SCALE_WIDTH = 44;
    constexpr int CURVE_INSET = 5;
    /// The curve: as wide as the curves of the statistics window in the theme, the area under a single curve filled
    /// faintly from the curve down to nothing at the bottom of the sheet
    constexpr float CURVE_WIDTH = tok::CHART_CURVE_WIDTH;
    constexpr float AREA_ALPHA = 0.3f;
    /// The dot on the newest value
    constexpr float DOT_RADIUS = 3.f;

    /// Bronze for a single curve and the first of several, then verdigris, copper, ivory and pale gold: the metals of
    /// the plan look, told apart on the dark sheet
    constexpr std::array<tok::Rgba, MAX_CURVES> CURVE_COLORS = {tok::ORNAMENT, tok::Rgba(0x4e, 0x9e, 0x86, 0xff),
                                                                tok::Rgba(0xc8, 0x64, 0x2e, 0xff), tok::TEXT_TITLE,
                                                                tok::Rgba(0xe2, 0xc8, 0x7a, 0xff)};
    /// Verdigris under a single curve
    constexpr tok::Rgba AREA_COLOR(0x4e, 0x9e, 0x86, 0xff);

    StatisticTime time_ = StatisticTime::T15Minutes;
    bool isOpen_ = false;
    /// The button drawn in this frame, for its tooltip over the other windows: shown state of the interface
    std::optional<Rect> buttonDrawn_;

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

    std::vector<std::vector<unsigned>> getSeries(const GamePlayer& player, const Chart& chart)
    {
        if(chart.category)
            return {getValues(player, time_, *chart.category)};
        std::vector<std::vector<unsigned>> series;
        for(const MerchandiseGroup group : chart.produced)
            series.push_back(getProduced(player, time_, group));
        return series;
    }

    std::vector<Chart> getChartsFor() { return getCharts(current(), goods::getGoods()); }

    Layout getLayoutFor(const std::vector<Chart>& charts)
    {
        const Extent screenSize = VIDEODRIVER.getRenderSize();
        return getLayout(screenSize, charts, panels::getLeftWindowRight(screenSize));
    }

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    void drawTimeButton(const Rect& button, const StatisticTime time)
    {
        const bool isChosen = time == time_;
        const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
        const uiPainter::RectF r = toRect(button);
        uiPainter::fillRoundRect(r, tok::RADIUS,
                                 isChosen ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isChosen || isHovered ? tok::ORNAMENT : tok::LINE);
        const DrawPoint centre(button.left + static_cast<int>(button.getSize().x) / 2, goodsPanel::getCentreY(button));
        goodsPanel::drawText(uiFont::Face::Text, goodsPanel::BUTTON_TEXT_SIZE, centre, getTimeName(time),
                             FontStyle::CENTER | FontStyle::VCENTER, isChosen ? tok::TEXT_SELECTED : tok::TEXT);
    }

    /// The area of the curves in the sheet: right of the values of the scale, a little off the top and the bottom
    Rect getCurveArea(const Rect& sheet)
    {
        return Rect(Position(sheet.left + SCALE_WIDTH, sheet.top + CURVE_INSET),
                    Extent(sheet.getSize().x - SCALE_WIDTH - CURVE_INSET, sheet.getSize().y - 2 * CURVE_INSET));
    }

    /// The sheet with its grid at the top, the middle and the bottom of the scale and the marks of the time a quarter
    /// apart, as the statistics window marks its time axis, and the values of the scale at its left
    void drawSheet(const Rect& sheet, const Scale& scale)
    {
        const uiPainter::RectF r = toRect(sheet);
        const uiPainter::RectF area = toRect(getCurveArea(sheet));
        const float pixel = uiPainter::getScale();
        uiPainter::fillRoundRect(r, tok::RADIUS_SMALL, tok::CHART_SHEET);
        const float hairline = 1.f / pixel;
        for(const float y : {area.top, (area.top + area.bottom) / 2.f, area.bottom})
        {
            const float snapped = uiPainter::snap(y, pixel);
            uiPainter::line(area.left, snapped, area.right, snapped, hairline, tok::CHART_GRID);
        }
        for(int quarter = 0; quarter <= 4; ++quarter)
        {
            const float x =
              uiPainter::snap(area.left + (area.right - area.left) * static_cast<float>(quarter) / 4.f, pixel);
            uiPainter::line(x, r.top, x, r.bottom, hairline, tok::CHART_GRID);
        }
        uiPainter::line(r.left, r.bottom, r.right, r.bottom, tok::LINE_WIDTH, tok::CHART_AXIS);
        const int textRight = sheet.left + SCALE_WIDTH - SCALE_TEXT_INSET - 1;
        goodsPanel::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE, DrawPoint(textRight, sheet.top + SCALE_TEXT_INSET),
                             std::to_string(scale.high), FontStyle::RIGHT | FontStyle::TOP, tok::TEXT_QUIET);
        goodsPanel::drawText(uiFont::Face::Text, SCALE_TEXT_SIZE, DrawPoint(textRight, sheet.bottom - SCALE_TEXT_INSET),
                             std::to_string(scale.low), FontStyle::RIGHT | FontStyle::BOTTOM, tok::TEXT_QUIET);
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

    std::string getValueText(const StatisticType category, const unsigned value)
    {
        return category == StatisticType::Productivity ? std::to_string(value) + "%" : std::to_string(value);
    }

    void drawChart(const ChartBox& box, const GamePlayer& player)
    {
        const std::vector<std::vector<unsigned>> series = getSeries(player, box.chart);
        const Scale scale = getScale(series);
        if(box.chart.category)
        {
            const StatisticType category = *box.chart.category;
            if(ITexture* picture = getCategoryPicture(category))
                goodsPanel::drawPicture(*picture, box.picture);
            goodsPanel::drawHeadingLine(box.heading, getCategoryName(category), false);
            goodsPanel::drawText(uiFont::Face::Text, goodsPanel::ROW_TEXT_SIZE,
                                 DrawPoint(box.value.right, goodsPanel::getCentreY(box.value)),
                                 getValueText(category, player.getStatisticCurrentValue(category)),
                                 FontStyle::RIGHT | FontStyle::VCENTER, tok::TEXT);
        } else
        {
            goodsPanel::drawHeadingLine(box.heading, _("Goods produced"), false);
            for(size_t i = 0; i < box.legend.size(); ++i)
            {
                const Rect& entry = box.legend[i];
                const Rect picture(entry.getOrigin(), Extent(LEGEND_PICTURE_SIZE, LEGEND_PICTURE_SIZE));
                if(ITexture* texture = getGroupPicture(box.chart.produced[i]))
                    goodsPanel::drawPicture(*texture, picture);
                const auto y = static_cast<float>(goodsPanel::getCentreY(entry));
                const auto left = static_cast<float>(picture.right + 2);
                uiPainter::line(left, y, left + LEGEND_STROKE_LENGTH, y, CURVE_WIDTH, CURVE_COLORS[i]);
            }
        }
        drawSheet(box.sheet, scale);
        const Rect area = getCurveArea(box.sheet);
        const float pixel = uiPainter::getScale();
        for(size_t i = 0; i < series.size(); ++i)
        {
            const std::vector<DrawPoint> curve = getCurve(series[i], area, scale);
            if(series.size() == 1u)
                drawArea(curve, area);
            uiPainter::polyline(curve, CURVE_WIDTH, CURVE_COLORS[i], pixel);
            if(!curve.empty())
                uiPainter::glow(PointF(curve.back()), DOT_RADIUS, CURVE_COLORS[i]);
        }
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

std::vector<Chart> getCharts(const View view, const std::vector<GoodType>& goods)
{
    const auto category = [](const StatisticType type) { return Chart{type, {}}; };
    switch(view)
    {
        // (the building sites have no window at the left, so no button of the statistics)
        case View::Off: return {};
        case View::Military:
            return {category(StatisticType::Country), category(StatisticType::Military),
                    category(StatisticType::Vanquished)};
        case View::Transport:
        {
            std::vector<Chart> charts{category(StatisticType::Merchandise), category(StatisticType::Gold)};
            std::vector<MerchandiseGroup> groups = getMerchandiseGroups(goods);
            if(groups.size() > MAX_CURVES)
                groups.resize(MAX_CURVES);
            if(!groups.empty())
                charts.push_back(Chart{std::nullopt, std::move(groups)});
            return charts;
        }
        case View::Economy:
            return {category(StatisticType::Productivity), category(StatisticType::Buildings),
                    category(StatisticType::Inhabitants)};
    }
    return {};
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

Layout getLayout(const Extent& screenSize, const std::vector<Chart>& charts, const std::optional<int> leftWindowRight)
{
    const int innerWidth = WIDTH - 2 * PAD;
    int height = PAD + panels::CLOSE_SIZE + HEADING_GAP + TIME_BUTTON_HEIGHT + TIME_GAP;
    for(const Chart& chart : charts)
    {
        height += CHART_HEADING_HEIGHT + (chart.category ? 0 : LEGEND_HEIGHT) + SHEET_TOP_GAP + SHEET_HEIGHT;
        height += CHART_GAP;
    }
    height += PAD - CHART_GAP;
    const Extent size(WIDTH, height);
    Layout layout;
    layout.frame = panels::getFrame(screenSize, size);
    if(leftWindowRight)
    {
        // (a frame of no size at the right edge of the window at the left, in the height of this one)
        layout.frame =
          panels::getFrameBeside(screenSize, Rect(Position(*leftWindowRight, layout.frame.top), Extent(0, 0)), size);
    }
    const int left = layout.frame.left + PAD;
    int y = layout.frame.top + PAD;
    layout.closeButton = Rect(Position(left, y), Extent(panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    layout.heading =
      Rect(Position(layout.closeButton.right, y), Extent(innerWidth - panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    y += panels::CLOSE_SIZE + HEADING_GAP;
    const int buttonWidth =
      (innerWidth - static_cast<int>(TIMES.size() - 1) * TIME_BUTTON_GAP) / static_cast<int>(TIMES.size());
    for(size_t i = 0; i < TIMES.size(); ++i)
    {
        layout.timeButtons[i] = Rect(Position(left + static_cast<int>(i) * (buttonWidth + TIME_BUTTON_GAP), y),
                                     Extent(buttonWidth, TIME_BUTTON_HEIGHT));
    }
    y += TIME_BUTTON_HEIGHT + TIME_GAP;
    for(const Chart& chart : charts)
    {
        ChartBox& box = layout.charts.emplace_back();
        box.chart = chart;
        const int headingCentre = y + CHART_HEADING_HEIGHT / 2;
        box.picture = Rect(Position(left, headingCentre - PICTURE_SIZE / 2), Extent(PICTURE_SIZE, PICTURE_SIZE));
        const int headingLeft = chart.category ? left + HEADING_INDENT : left;
        box.heading = Rect(Position(headingLeft, y), Extent(left + innerWidth - headingLeft, CHART_HEADING_HEIGHT));
        box.value = Rect(Position(left + innerWidth - VALUE_WIDTH, y), Extent(VALUE_WIDTH, CHART_HEADING_HEIGHT));
        y += CHART_HEADING_HEIGHT;
        if(!chart.category)
        {
            const int entryWidth = LEGEND_PICTURE_SIZE + 2 + LEGEND_STROKE_LENGTH + LEGEND_GAP;
            for(size_t i = 0; i < chart.produced.size(); ++i)
            {
                box.legend.push_back(Rect(Position(left + static_cast<int>(i) * entryWidth, y + 1),
                                          Extent(entryWidth - LEGEND_GAP, LEGEND_PICTURE_SIZE)));
            }
            y += LEGEND_HEIGHT;
        }
        y += SHEET_TOP_GAP;
        box.sheet = Rect(Position(left, y), Extent(innerWidth, SHEET_HEIGHT));
        y += SHEET_HEIGHT + CHART_GAP;
    }
    return layout;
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
    isOpen_ = open;
    if(open)
    {
        distribution::setOpen(false);
        sidePanel::setOpen(false);
    }
}

bool isShown()
{
    return isOpen_ && switcher::isShown() && current() != View::Off;
}

void draw(const GamePlayer& player)
{
    if(!isShown())
        return;
    const Layout layout = getLayoutFor(getChartsFor());
    goodsPanel::drawFrame(layout.frame);
    goodsPanel::drawHeadingLine(layout.heading, _("Statistics"), true);
    panels::drawCloseButton(layout.closeButton);
    for(size_t i = 0; i < TIMES.size(); ++i)
        drawTimeButton(layout.timeButtons[i], TIMES[i]);
    for(const ChartBox& box : layout.charts)
        drawChart(box, player);
}

bool onLeftDown(const Position& pos)
{
    if(!isShown())
        return false;
    const Layout layout = getLayoutFor(getChartsFor());
    if(!isPointInRect(pos, layout.frame))
        return false;
    if(isPointInRect(pos, layout.closeButton))
    {
        setOpen(false);
        return true;
    }
    for(size_t i = 0; i < TIMES.size(); ++i)
    {
        if(isPointInRect(pos, layout.timeButtons[i]))
            setTime(TIMES[i]);
    }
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
