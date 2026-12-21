// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "AddonHelperFunctions.h"
#include "BuildingRegister.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/containerUtils.h"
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
    constexpr int PICTURE_SIZE = 28;
    /// Where the number, the per cent and the bar begin right of the picture
    constexpr int FIGURES_LEFT = PICTURE_SIZE + 8;
    constexpr int FIGURES_RIGHT_PAD = 6;
    /// Middle of the line of the number and the per cent from the top of a field
    constexpr int TEXT_LINE_Y = 10;
    constexpr int BAR_TOP = 20;
    constexpr int BAR_HEIGHT = 6;
    constexpr int HEADING_HEIGHT = 22;
    constexpr float FIGURES_TEXT_SIZE = 13.f;
    constexpr unsigned MAX_PER_CENT = 100;
    /// Opacity of the empty part of the bar of the productivity
    constexpr float BAR_EMPTY_ALPHA = 0.7f;
    /// The stripe in the colour of the role of a building of the chain at the left edge of its field
    constexpr float ROLE_STRIPE_WIDTH = 3.f;
    /// Free space between the types and the button under them
    constexpr int SECTION_GAP = 4;
    /// The line that tells how to choose the chain
    constexpr int HINT_HEIGHT = 16;
    /// The legend of the chain in the line of the hint: a dot in the colour of a role before its name, the space
    /// between the dot and its name and between two names
    constexpr float LEGEND_DOT = 8.f;
    constexpr int LEGEND_GAP = 5;
    constexpr int LEGEND_SPACE = 14;

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    tok::Rgba getRoleRgba(const ChainRole role)
    {
        const unsigned color = goods::getRoleColor(role);
        return tok::Rgba((color >> 16u) & 0xFFu, (color >> 8u) & 0xFFu, color & 0xFFu, 0xFF);
    }

    void drawLegend(const Rect& line)
    {
        int x = line.left;
        const int y = panels::getCentreY(line);
        for(const ChainRole role : {ChainRole::Supplier, ChainRole::Producer, ChainRole::Consumer})
        {
            const auto left = static_cast<float>(x);
            const auto middle = static_cast<float>(y);
            const uiPainter::RectF dot(left, middle - LEGEND_DOT / 2.f, left + LEGEND_DOT, middle + LEGEND_DOT / 2.f);
            uiPainter::fillRoundRect(dot, LEGEND_DOT / 2.f, getRoleRgba(role));
            x += static_cast<int>(LEGEND_DOT) + LEGEND_GAP;
            const std::string name =
              role == ChainRole::Supplier ? _("Suppliers") : role == ChainRole::Producer ? _("Chosen") : _("Consumers");
            panels::drawText(uiFont::Face::Text, panels::HINT_TEXT_SIZE, DrawPoint(x, y), name,
                             FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT_QUIET);
            x += panels::getTextWidth(name, panels::HINT_TEXT_SIZE) + LEGEND_SPACE;
        }
    }
} // namespace

Layout getLayout(const Position& origin, const int width, const int maxHeight, const std::vector<BuildingType>& types)
{
    Layout layout;
    const int rows = (static_cast<int>(types.size()) + COLUMNS - 1) / COLUMNS;
    const int fullCells = rows * static_cast<int>(CELL_SIZE.y);
    const int buttonHeight = SECTION_GAP + ALL_BUTTON_HEIGHT;
    // (what the room leaves: the hint, then the button, then the full height of the fields)
    const bool hasHint = HEADING_HEIGHT + HINT_HEIGHT + fullCells + buttonHeight <= maxHeight;
    const bool hasButton = HEADING_HEIGHT + fullCells + buttonHeight <= maxHeight;
    const int roomCells = maxHeight - HEADING_HEIGHT - (hasButton ? buttonHeight : 0) - (hasHint ? HINT_HEIGHT : 0);
    const int cellHeight = rows == 0 ? 0 : std::clamp(roomCells / rows, LOW_CELL_HEIGHT, static_cast<int>(CELL_SIZE.y));
    const int cellWidth = width / COLUMNS;
    int y = origin.y;
    layout.heading = Rect(Position(origin.x, y), Extent(width, HEADING_HEIGHT));
    y += HEADING_HEIGHT;
    if(hasHint)
    {
        layout.hint = Rect(Position(origin.x, y), Extent(width, HINT_HEIGHT));
        y += HINT_HEIGHT;
    }
    for(unsigned i = 0; i < types.size(); ++i)
    {
        const int column = static_cast<int>(i) % COLUMNS;
        const int row = static_cast<int>(i) / COLUMNS;
        layout.cells.push_back(
          Cell{Rect(Position(origin.x + column * cellWidth, y + row * cellHeight), Extent(cellWidth, cellHeight)),
               types[i]});
    }
    y += rows * cellHeight;
    if(hasButton)
    {
        layout.allButton = Rect(Position(origin.x, y + SECTION_GAP), Extent(width, ALL_BUTTON_HEIGHT));
        y += buttonHeight;
    }
    layout.height = y - origin.y;
    return layout;
}

Hit getHit(const Layout& layout, const Position& pos)
{
    if(isPointInRect(pos, layout.heading))
        return Hit{std::nullopt, true};
    if(layout.allButton && isPointInRect(pos, *layout.allButton))
        return Hit{std::nullopt, false, true};
    for(const Cell& cell : layout.cells)
    {
        if(isPointInRect(pos, cell.rect))
            return Hit{cell.type};
    }
    return Hit{};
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

void drawAllButton(const Rect& rect, const bool hasChoice)
{
    const bool isOn = showsAllProductivity();
    panels::drawToggleButton(
      rect, isOn ? _("Productivity overview on map: On") : _("Productivity overview on map: Off"), isOn, !hasChoice);
}

void drawCell(const Rect& rect, const BuildingType type, const CellLook& look, const GamePlayer& player)
{
    const uiPainter::RectF r = toRect(rect).grown(-1.f);
    if(look.isChosen)
    {
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
    }
    if(look.role != ChainRole::None)
        uiPainter::fillRect(uiPainter::RectF(r.left, r.top + 2.f, r.left + ROLE_STRIPE_WIDTH, r.bottom - 2.f),
                            getRoleRgba(look.role));
    const int pictureTop = rect.top + (static_cast<int>(rect.getSize().y) - PICTURE_SIZE) / 2;
    const Rect pictureBox(Position(rect.left + 4, pictureTop), Extent(PICTURE_SIZE, PICTURE_SIZE));
    // (the headquarters has no icon in the game: the building itself, made smaller)
    if(!LOADER.getNationIcon(player.nation, type))
    {
        if(ITexture* building = LOADER.getBuildingTex(player.nation, type))
            panels::drawFittedPicture(*building, pictureBox);
    } else if(ITexture* texture = uiTheme::getBuildingPicture(player.nation, type))
        panels::drawPicture(*texture, pictureBox);

    const int left = rect.left + FIGURES_LEFT;
    const int right = rect.right - FIGURES_RIGHT_PAD;
    const int textY = rect.top + TEXT_LINE_Y;
    const bool hasAny = look.count > 0;
    panels::drawText(uiFont::Face::Text, FIGURES_TEXT_SIZE, DrawPoint(left, textY), std::to_string(look.count),
                     FontStyle::LEFT | FontStyle::VCENTER, hasAny ? tok::TEXT : tok::TEXT_QUIET);
    if(!hasAny || !look.productivity)
        return;
    const unsigned productivity = std::min(*look.productivity, MAX_PER_CENT);
    panels::drawText(uiFont::Face::Text, FIGURES_TEXT_SIZE, DrawPoint(right, textY),
                     std::to_string(productivity) + " %", FontStyle::RIGHT | FontStyle::VCENTER, tok::TEXT);
    const uiPainter::RectF bar(static_cast<float>(left), static_cast<float>(rect.top + BAR_TOP),
                               static_cast<float>(right), static_cast<float>(rect.top + BAR_TOP + BAR_HEIGHT));
    uiPainter::fillRect(bar, tok::withAlpha(tok::INK, BAR_EMPTY_ALPHA));
    const float filled = bar.left + bar.getWidth() * static_cast<float>(productivity) / MAX_PER_CENT;
    if(filled > bar.left)
        uiPainter::fillRect(uiPainter::RectF(bar.left, bar.top, filled, bar.bottom),
                            tok::fromArgb(getProductivityColor(productivity, EconomyLook::Plinth)));
}

void draw(const Layout& layout, const GamePlayer& player)
{
    // (the pictures are small: the heading names the type under the mouse)
    const Hit hovered = getHit(layout, VIDEODRIVER.getMousePos());
    panels::drawHeadingLine(layout.heading, hovered.type ? _(BUILDING_NAMES[*hovered.type]) : _("Workshops"),
                            !hasChosenWorkshops());
    const bool hasChain = hasChosenWorkshops();
    for(const Cell& cell : layout.cells)
    {
        const Figures figures = getFigures(player, cell.type);
        const ChainRole role = hasChain ? blueprint::getChainPlace(cell.type).role : ChainRole::None;
        drawCell(cell.rect, cell.type, CellLook{figures.count, figures.productivity, isChosenWorkshop(cell.type), role},
                 player);
    }
    if(layout.hint)
    {
        if(hasChain)
            drawLegend(*layout.hint);
        else
            panels::drawText(uiFont::Face::Text, panels::HINT_TEXT_SIZE,
                             DrawPoint(layout.hint->left, panels::getCentreY(*layout.hint)),
                             _("A click on a workshop shows its chain"), FontStyle::LEFT | FontStyle::VCENTER,
                             tok::TEXT_QUIET);
    }
    if(layout.allButton)
        drawAllButton(*layout.allButton, hasChain);
}

} // namespace graphicsMod::farView::economyPanel
