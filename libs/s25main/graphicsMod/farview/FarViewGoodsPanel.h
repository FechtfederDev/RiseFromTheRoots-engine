// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewChainDepth.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiTokens.h"
#include "ogl/FontStyle.h"
#include "gameTypes/GoodTypes.h"
#include <optional>
#include <string>
#include <vector>

class GamePlayer;
class ITexture;

/// The window of the goods at the left of the goods and roads view as a plan: all goods of goods::GOODS by their
/// categories with the amounts in the stock of the player, as the window of the stock shows them. A click on a good or
/// on the name of a category chooses it (goods::toggleGood, goods::toggleCategory). Display only: it reads the stock of
/// the own player and nothing else.
namespace graphicsMod::farView::goodsPanel {

/// The heading of a category
struct Heading
{
    Rect rect;
    goods::Category category;
};
/// The field of a good with its picture and its amount
struct Cell
{
    Rect rect;
    GoodType good;
};
/// A field of the buildings of the chain: a type of building with its number in the own land
struct ChainCell
{
    Rect rect;
};
/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    /// At the top the settings of the map: their heading over the control of the depth of the chain
    Rect settingsHeading;
    /// The button of the statistics at the right of that heading (FarViewStatistics)
    Rect statisticsButton;
    chainDepth::Layout depth;
    /// Under them the distribution of the goods: its heading over the buttons that open and close the window of the
    /// distribution (FarViewDistribution) and that of the transport order (FarViewSidePanel) beside this window
    Rect distributionHeading;
    Rect distributionButton;
    Rect transportButton;
    std::vector<Heading> headings;
    std::vector<Cell> cells;
    /// The buildings of the chain of the goods shown under them: the heading and the fields, two in each row (none
    /// where the screen is too low)
    Rect chainHeading;
    std::vector<ChainCell> chainCells;
};
/// The window for a screen of this size, floating a little off its left edge and centred in its height
Layout getLayout(const Extent& screenSize);

/// What a click hits: a good, a category, the window elsewhere or nothing of it
struct Hit
{
    bool isInside = false;
    std::optional<GoodType> good;
    std::optional<goods::Category> category;
    std::optional<chainDepth::Stop> depth;
    bool isDistributionButton = false;
    bool isTransportButton = false;
    bool isStatisticsButton = false;
};
Hit getHit(const Layout& layout, const Position& pos);

/// True while the window is shown: with the goods and roads view as a plan
bool isShown();
/// The amount of a good of goods::GOODS in the stock of player, a shield for those of all nations
unsigned getAmount(const GamePlayer& player, GoodType good);
/// The number of buildings of a type of the chain in the own land: of the military buildings those that take coins
unsigned getChainCount(const GamePlayer& player, BuildingType type);
/// Draws the window with the stock of player, if it is shown
void draw(const GamePlayer& player);
/// Chooses what a click hits or opens and closes the window beside it; true if it is inside the window (the click is
/// used up)
bool onClick(const Position& pos);

/// The size of the text of the amounts in the windows of the views
constexpr float AMOUNT_TEXT_SIZE = 13.f;
/// The size of the text of the rows in the lists of the window at the right
constexpr float ROW_TEXT_SIZE = 13.f;
/// The size of the text of the buttons of the windows of the views
constexpr float BUTTON_TEXT_SIZE = 13.f;

/// Parts of the drawing the window shares with the window at the right (FarViewSidePanel)
void drawText(uiFont::Face face, float size, const DrawPoint& pos, const std::string& text, FontStyle style,
              uiTokens::Rgba color);
/// The picture centred in the box, enlarged by a whole factor as far as it fits (the texture draws itself shifted by
/// its origin)
void drawPicture(ITexture& texture, const Rect& box);
/// The frame of a floating window with its shadow
void drawFrame(const Rect& frame);
/// A heading in capitals over a line, in the colour of the choice if chosen
void drawHeadingLine(const Rect& rect, const std::string& name, bool isChosen);
/// The middle of rect from top to bottom, where a row centres its picture and its text
int getCentreY(const Rect& rect);

} // namespace graphicsMod::farView::goodsPanel
