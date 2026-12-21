// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "AddonHelperFunctions.h"
#include "BuildingRegister.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewChainFlow.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewStatistics.h"
#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "ingameWindows/iwBuildingProductivities.h"
#include "mygettext/mygettext.h"
#include "ogl/FontStyle.h"
#include "ogl/ITexture.h"
#include "world/GameWorld.h"
#include "gameTypes/BuildingCount.h"
#include "gameData/BuildingConsts.h"
#include <algorithm>
#include <string>

namespace graphicsMod::farView::economyPanel {

namespace {
    namespace tok = uiTokens;
    /// Two types side by side as in the window of the productivities
    constexpr int COLUMNS = 2;
    /// A field: the picture of the type beside its number over the bar of its productivity
    constexpr Extent CELL_SIZE(124, 32);
    /// The height of a field where the window would not keep the margins of the screen: its 30 types in 15 rows fit
    /// a screen of 600 pixels with the chain and the button of the statistics
    constexpr int LOW_CELL_HEIGHT = 30;
    constexpr int PICTURE_SIZE = 28;
    /// Where the number, the per cent and the bar begin right of the picture
    constexpr int FIGURES_LEFT = PICTURE_SIZE + 8;
    constexpr int FIGURES_RIGHT_PAD = 6;
    /// Middle of the line of the number and the per cent from the top of a field
    constexpr int TEXT_LINE_Y = 10;
    constexpr int BAR_TOP = 20;
    constexpr int BAR_HEIGHT = 6;
    constexpr int HEADING_HEIGHT = 22;
    /// Free space inside the frame
    constexpr int PAD = 10;
    constexpr float FIGURES_TEXT_SIZE = 13.f;
    constexpr unsigned MAX_PER_CENT = 100;
    /// Opacity of the empty part of the bar of the productivity
    constexpr float BAR_EMPTY_ALPHA = 0.7f;
    /// Free space between the types and the chain and between the parts of the chain
    constexpr int SECTION_GAP = 6;
    /// The line that tells how to choose the chain
    constexpr int HINT_HEIGHT = 16;
    constexpr float HINT_TEXT_SIZE = 12.f;
    /// The legend of the chain in the line of the hint: a dot in the colour of the lights before each name, the space
    /// between the dot and its name and between the two names
    constexpr float LEGEND_DOT = 8.f;
    constexpr int LEGEND_GAP = 5;
    constexpr int LEGEND_SPACE = 16;

    WindowPlace place_;
    /// Where the heading in the title bar was pressed, until the window moves or the button is let go
    std::optional<Position> headingPress_;

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    void drawCell(const Cell& cell, const Figures& figures, const GamePlayer& player)
    {
        const uiPainter::RectF r = toRect(cell.rect).grown(-1.f);
        if(isChosenWorkshop(cell.type))
        {
            uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
            uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
        }
        const int pictureTop = cell.rect.top + (static_cast<int>(cell.rect.getSize().y) - PICTURE_SIZE) / 2;
        const Rect pictureBox(Position(cell.rect.left + 2, pictureTop), Extent(PICTURE_SIZE, PICTURE_SIZE));
        if(ITexture* texture = uiTheme::getBuildingPicture(player.nation, cell.type))
            panels::drawPicture(*texture, pictureBox);

        const int left = cell.rect.left + FIGURES_LEFT;
        const int right = cell.rect.right - FIGURES_RIGHT_PAD;
        const int textY = cell.rect.top + TEXT_LINE_Y;
        const bool hasAny = figures.count > 0;
        panels::drawText(uiFont::Face::Text, FIGURES_TEXT_SIZE, DrawPoint(left, textY), std::to_string(figures.count),
                         FontStyle::LEFT | FontStyle::VCENTER, hasAny ? tok::TEXT : tok::TEXT_QUIET);
        if(!hasAny)
            return;
        const unsigned productivity = std::min(figures.productivity, MAX_PER_CENT);
        panels::drawText(uiFont::Face::Text, FIGURES_TEXT_SIZE, DrawPoint(right, textY),
                         std::to_string(productivity) + " %", FontStyle::RIGHT | FontStyle::VCENTER, tok::TEXT);
        const uiPainter::RectF bar(static_cast<float>(left), static_cast<float>(cell.rect.top + BAR_TOP),
                                   static_cast<float>(right), static_cast<float>(cell.rect.top + BAR_TOP + BAR_HEIGHT));
        uiPainter::fillRect(bar, tok::withAlpha(tok::INK, BAR_EMPTY_ALPHA));
        const float filled = bar.left + bar.getWidth() * static_cast<float>(productivity) / MAX_PER_CENT;
        if(filled > bar.left)
            uiPainter::fillRect(uiPainter::RectF(bar.left, bar.top, filled, bar.bottom),
                                tok::fromArgb(getProductivityColor(productivity, getEconomyLook())));
    }
    void drawLegend(const Rect& line)
    {
        int x = line.left;
        const int y = panels::getCentreY(line);
        for(const bool isSupply : {true, false})
        {
            const auto left = static_cast<float>(x);
            const auto middle = static_cast<float>(y);
            const uiPainter::RectF dot(left, middle - LEGEND_DOT / 2.f, left + LEGEND_DOT, middle + LEGEND_DOT / 2.f);
            uiPainter::fillRoundRect(dot, LEGEND_DOT / 2.f, chainFlow::getColor(isSupply));
            x += static_cast<int>(LEGEND_DOT) + LEGEND_GAP;
            const std::string name = isSupply ? _("Suppliers") : _("Consumers");
            panels::drawText(uiFont::Face::Text, HINT_TEXT_SIZE, DrawPoint(x, y), name,
                             FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT_QUIET);
            x += panels::getTextWidth(name, HINT_TEXT_SIZE) + LEGEND_SPACE;
        }
    }

    std::string getChainHeading(const std::vector<BuildingType>& chosen)
    {
        if(chosen.empty())
            return _("Chain");
        if(chosen.size() == 1)
            return std::string(_("Chain")) + ": " + _(BUILDING_NAMES[chosen.front()]);
        return std::string(_("Chain")) + ": " + helpers::format(_("%1% types"), chosen.size());
    }
} // namespace

Layout getLayout(const Extent& screenSize, const std::vector<BuildingType>& types, const WindowPlace& place)
{
    Layout layout;
    const int width = 2 * PAD + COLUMNS * static_cast<int>(CELL_SIZE.x);
    const int innerWidth = width - 2 * PAD;
    const int rows = (static_cast<int>(types.size()) + COLUMNS - 1) / COLUMNS;
    const int chainHeight = HEADING_HEIGHT + chainDepth::HEIGHT + SECTION_GAP;
    const int bottomHeight = SECTION_GAP + static_cast<int>(panels::STATISTICS_BUTTON_SIZE.y);
    const int room = static_cast<int>(screenSize.y) - 2 * panels::SCREEN_MARGIN;
    // (full fields and the hint only where the window keeps the margins of the screen with them, a screen of 600
    // pixels has room for neither)
    const int fullHeight = 2 * PAD + chainHeight + HEADING_HEIGHT + rows * static_cast<int>(CELL_SIZE.y) + bottomHeight;
    const bool isLow = fullHeight > room;
    const int cellHeight = isLow ? LOW_CELL_HEIGHT : static_cast<int>(CELL_SIZE.y);
    const bool hasHint = fullHeight + HINT_HEIGHT + SECTION_GAP <= room;
    const int height =
      fullHeight - rows * (static_cast<int>(CELL_SIZE.y) - cellHeight) + (hasHint ? HINT_HEIGHT + SECTION_GAP : 0);
    layout.frame = place.getFrame(screenSize, panels::getFrame(screenSize, Extent(width, height)));
    const int left = layout.frame.left + PAD;
    int y = layout.frame.top + PAD;
    layout.chainHeading = Rect(Position(left, y), Extent(innerWidth, HEADING_HEIGHT));
    y += HEADING_HEIGHT;
    if(hasHint)
    {
        layout.chainHint = Rect(Position(left, y), Extent(innerWidth, HINT_HEIGHT));
        y += HINT_HEIGHT + SECTION_GAP;
    }
    layout.depth = chainDepth::getLayout(Rect(Position(left, y), Extent(innerWidth, chainDepth::HEIGHT)),
                                         chainDepth::Chain::Workshops);
    y += chainDepth::HEIGHT + SECTION_GAP;
    layout.heading = Rect(Position(left, y), Extent(innerWidth, HEADING_HEIGHT));
    y += HEADING_HEIGHT;
    for(unsigned i = 0; i < types.size(); ++i)
    {
        const int column = static_cast<int>(i) % COLUMNS;
        const int row = static_cast<int>(i) / COLUMNS;
        layout.cells.push_back(Cell{Rect(Position(left + column * static_cast<int>(CELL_SIZE.x), y + row * cellHeight),
                                         Extent(CELL_SIZE.x, cellHeight)),
                                    types[i]});
    }
    y += rows * cellHeight + SECTION_GAP;
    layout.statisticsButton = panels::getStatisticsButton(left, innerWidth, y);
    return layout;
}

Rect getFrame(const Extent& screenSize)
{
    return getLayout(screenSize, {}, place_).frame;
}

Hit getHit(const Layout& layout, const Position& pos)
{
    if(!isPointInRect(pos, layout.frame))
        return Hit{};
    if(isPointInRect(pos, layout.heading) || isPointInRect(pos, layout.chainHeading))
        return Hit{true, std::nullopt, true};
    if(isPointInRect(pos, layout.statisticsButton))
        return Hit{true, std::nullopt, false, true};
    if(const std::optional<chainDepth::Stop> stop = chainDepth::getStopAt(layout.depth, pos))
        return Hit{true, std::nullopt, false, false, stop};
    for(const Cell& cell : layout.cells)
    {
        if(isPointInRect(pos, cell.rect))
            return Hit{true, cell.type};
    }
    return Hit{true};
}

std::vector<BuildingType> getTypes(const GamePlayer& player)
{
    const auto& all = iwBuildingProductivities::allIcons;
    std::vector<BuildingType> types(all.begin(), all.end());
    helpers::eraseIf(types, makeIsUnusedBuilding(player.getGameWorld().getGGS()));
    return types;
}

Figures getFigures(const GamePlayer& player, const BuildingType type)
{
    const BuildingRegister& buildings = player.getBuildingRegister();
    return Figures{buildings.getBuildingNums().buildings[type], buildings.calcAverageProductivity(type)};
}

bool isShown()
{
    return isEnabled() && sitesShown() && showsEconomyPlan();
}

std::optional<BuildingType> getHovered(const GamePlayer& player)
{
    if(!isShown())
        return std::nullopt;
    return getHit(getLayout(VIDEODRIVER.getRenderSize(), getTypes(player), place_), VIDEODRIVER.getMousePos()).type;
}

void draw(const GamePlayer& player)
{
    if(!isShown())
        return;
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize(), getTypes(player), place_);
    panels::drawFrame(layout.frame);
    // (the pictures are small: the heading names the type under the mouse)
    const Hit hovered = getHit(layout, VIDEODRIVER.getMousePos());
    panels::drawHeadingLine(layout.heading, hovered.type ? _(BUILDING_NAMES[*hovered.type]) : _("Workshops"),
                            !hasChosenWorkshops());
    for(const Cell& cell : layout.cells)
        drawCell(cell, getFigures(player, cell.type), player);
    const std::vector<BuildingType>& chosen = getChosenWorkshops();
    const bool hasChain = !workshopChain::getChainTypes().empty();
    panels::drawHeadingLine(layout.chainHeading, getChainHeading(chosen), hasChain);
    if(layout.chainHint)
    {
        if(hasChain)
            drawLegend(*layout.chainHint);
        else
            panels::drawText(uiFont::Face::Text, HINT_TEXT_SIZE,
                             DrawPoint(layout.chainHint->left, panels::getCentreY(*layout.chainHint)),
                             _("A click on a type shows its chain"), FontStyle::LEFT | FontStyle::VCENTER,
                             tok::TEXT_QUIET);
    }
    // (without a chosen type the headquarters, where all chains meet, else the one chosen last)
    const BuildingType base = !chosen.empty() && chainDepth::hasPicture(player.nation, chosen.back()) ?
                                chosen.back() :
                                BuildingType::Headquarters;
    chainDepth::draw(layout.depth, player.nation, base);
    panels::drawStatisticsButton(layout.statisticsButton, statistics::isOpen());
    chainDepth::drawTooltip(layout.depth);
}

bool onLeftDown(const Position& pos, const GamePlayer& player)
{
    if(!isShown())
        return false;
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize(), getTypes(player), place_);
    const Hit hit = getHit(layout, pos);
    if(hit.isInside && place_.startDrag(layout.frame, getTitleBar(layout.frame, layout.chainHeading), pos))
    {
        if(hit.isHeading)
            headingPress_ = pos;
        return true;
    }
    if(hit.type)
        chooseWorkshop(*hit.type);
    else if(hit.isHeading)
        clearChosenWorkshops();
    else if(hit.isStatistics)
        statistics::setOpen(!statistics::isOpen());
    else if(hit.depth)
        chainDepth::choose(*hit.depth);
    return hit.isInside;
}

bool onMouseMove(const Position& pos)
{
    if(headingPress_ && pos != *headingPress_)
        headingPress_.reset();
    return followMouse(place_, pos, isShown());
}

bool onLeftUp()
{
    if(headingPress_ && place_.isDragging())
        clearChosenWorkshops();
    headingPress_.reset();
    return place_.stopDrag();
}

} // namespace graphicsMod::farView::economyPanel
