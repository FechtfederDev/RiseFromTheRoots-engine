// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "Rect.h"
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
/// the own player and nothing else. The line under the goods opens the list of the transport order beside the window
/// (FarViewTransportOrder).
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
/// Where the parts of the window stand on the screen, in pixels of the interface
/// A field of a control of the depth of the chain: the links before the producers (isUp) or after them
struct DepthBox
{
    Rect rect;
    bool isUp;
    unsigned links;
};
/// A field of the buildings of the chain: a type of building with its number in the own land
struct ChainCell
{
    Rect rect;
};
struct Layout
{
    Rect frame;
    std::vector<Heading> headings;
    std::vector<Cell> cells;
    /// The line under the goods that opens and closes the list of the transport order
    Rect orderLine;
    /// The two controls of the depth of the chain under it side by side (links before and after the producers), each
    /// with its name at the left and a field for each depth
    Rect upLine, downLine;
    std::vector<DepthBox> depthBoxes;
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
    bool isOrderLine = false;
    std::optional<DepthBox> depth;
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
/// Chooses what a click hits; true if it is inside the window or the list of the transport order (the click is used
/// up)
bool onClick(const Position& pos, const GamePlayer& player);
/// Hands the move to the list of the transport order; true while it drags an entry
bool onMouseMove(const Position& pos, const GamePlayer& player);
/// Hands the release to the list of the transport order; true if it dragged an entry
bool onLeftUp(const Position& pos, const GamePlayer& player);

/// The size of the text of the amounts in the windows of the views
constexpr float AMOUNT_TEXT_SIZE = 13.f;

/// Parts of the drawing the window shares with the list of the transport order
void drawText(uiFont::Face face, float size, const DrawPoint& pos, const std::string& text, FontStyle style,
              uiTokens::Rgba color);
/// The picture centred in the box, enlarged by a whole factor as far as it fits (the texture draws itself shifted by
/// its origin)
void drawPicture(ITexture& texture, const Rect& box);
/// The frame of a floating window with its shadow
void drawFrame(const Rect& frame);
/// A heading in capitals over a line, in the colour of the choice if chosen
void drawHeadingLine(const Rect& rect, const std::string& name, bool isChosen);

} // namespace graphicsMod::farView::goodsPanel
