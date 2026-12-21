// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/GoodTypes.h"
#include <optional>
#include <string>
#include <vector>

class GameWorldBase;
class noBaseBuilding;
class nobUsual;
enum class BuildingType : unsigned char;
namespace graphicsMod::frame {
struct FrameContext;
}

/// Why a workshop of the workshops view as a plan works little, as a symbol over it, and only as far as the game knows
/// it: a good missing that it waits for, no worker for it, or a worker finding nothing to do on the land round it.
/// Where the game cannot tell (a hunter finding no game, a worker who walks far) no symbol guesses.
namespace graphicsMod::farView::workshopCauses {

enum class Cause
{
    /// The worker waits for a good the workshop has none of
    MissingGood,
    /// No worker is in the workshop nor on his way to it
    NoWorker,
    /// The worker finds no free place on the land round it (to plant, sow or build a pile)
    NoLand,
    /// The worker finds nothing on the land round it or under it (trees, granite, fish, ore, water)
    NoResources
};

struct Symbol
{
    Cause cause;
    /// The good missing, or the good of the resources found none of; none for the others
    std::optional<GoodType> good;
    bool operator==(const Symbol& other) const { return cause == other.cause && good == other.good; }
};

/// What a worker of a type of workshop takes from the land round it
enum class Need
{
    Nothing,
    Land,
    Resources
};
Need getNeed(BuildingType type);
/// The good that stands for the resources a workshop takes from the land, none if it takes none
std::optional<GoodType> getResourceGood(BuildingType type);

/// What is read of a workshop to know why it works little
struct Facts
{
    BuildingType type;
    unsigned productivity = 0;
    bool isProductionStopped = false;
    /// A worker is in the workshop or on his way to it
    bool hasWorker = false;
    bool isWorkerHome = false;
    /// The worker waits for goods (or found nothing under a mine or a well)
    bool isWaitingForGoods = false;
    /// The goods the workshop needs and has none of (of one taking any of its goods all of them if it has none)
    std::vector<GoodType> missingGoods;
    /// Whether the land round it gives the worker something to do, where the game tells; empty where it cannot
    std::optional<bool> hasWork;
};

/// The symbols for what is read of a workshop: none at a productivity of belowPercent or more, or with its production
/// stopped by the player; the causes the game knows in the order the worker meets them
std::vector<Symbol> getSymbols(const Facts& facts, unsigned belowPercent);

/// What is read of a workshop, only through the getters of the game: of the building, of its worker (what he waits
/// for, whether a point round it is good for his work, nofFarmhand::getPointQuality) and of the resources under the
/// nodes the game looks at for a mine or a well
Facts getFacts(const GameWorldBase& world, const nobUsual& building);

/// The productivity in percent below which a workshop shows its causes (register far_view_workshop_cause_below_percent,
/// 0 never)
unsigned getBelowPercent();

/// What a symbol over a workshop of the type tells in words, for its tooltip: the good missing, the worker missing, or
/// what the worker finds none of on the land round it
std::string getText(const Symbol& symbol, BuildingType type);
/// The symbol of a row whose disc, width across, holds pos: its index among the middles of the row
std::optional<size_t> getSymbolAt(const std::vector<PointF>& places, float width, const PointF& pos);
/// The frame starts: no symbols yet, none under the mouse
void beginFrame();
/// The middle of the top of the picture of a building drawn at pos, in the pixels of pos: its roof, whatever the
/// margins of the picture (pos itself without the pictures of the game)
PointF getRoof(const noBaseBuilding& building, const PointF& pos);
/// A highlighted workshop drawn now, its roof at top in pixels of the world: the gauge of its productivity
/// and its causes are shown only if the viewer owns it
void add(const GameWorldBase& world, unsigned viewerId, const nobUsual& building, const PointF& top);
/// The workshops with a gauge added this frame
unsigned getNumShown();
/// Width of a symbol in pixels of the world, where a pixel of the interface covers perPixel of them: that of the
/// register in pixels of the interface, but never so large that it dominates its workshop
float getSymbolWidth(float perPixel);
/// The gauges added this frame close over the roofs of their workshops (graphicsMod::farView::gauge), the symbols in a
/// row over the gauges, after the map look, in the coordinates of the world view. mouse is the mouse in those
/// coordinates: the symbol under it gives the tooltip of the frame.
void draw(const frame::FrameContext& context, const PointF& mouse);
/// The text of the symbol under the mouse beside it, as the tooltips of the windows of the views, unless the mouse is
/// on one of those windows or of the windows of the game
void drawTooltip();

/// The middles of count symbols each width wide and step apart in a row centred over top, in pixels of the world
std::vector<PointF> getPlaces(const PointF& top, unsigned count, float width, float step);
/// The part of a picture of the game that is not transparent, in its pixels from its top left corner
struct PictureBox
{
    PointF middle;
    PointF size;
};
/// A picture drawn scaled by scale with its top left corner at topLeft
struct PicturePlace
{
    float scale;
    PointF topLeft;
};
/// The place of a picture whose box fills size at its larger side, centred on centre: the pictures of the goods and
/// jobs have margins of their own, unlike each other
PicturePlace placePicture(const PictureBox& box, const PointF& centre, float size);

} // namespace graphicsMod::farView::workshopCauses
