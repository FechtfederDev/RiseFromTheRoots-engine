// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/MapCoordinates.h"
#include <array>
#include <optional>
#include <vector>

class glArchivItem_Bitmap;

/// Floating construction aid: the symbols of the building qualities (GameWorldView::drawConstructionAid) float over
/// their shadow and pulse gently, the shadow stays on the ground. Only a symbol whose HD replacement has a ground part
/// (hdAssets::GroundPatch: its shadow as the patch, the symbol without it as the body) floats; every other bitmap, and
/// every symbol without HD graphics or with the switch construction_aid_float off, is drawn as in the original.
/// Display only: the pose comes from the clock of the display (frame::getWindSeconds) and the node, never from the
/// game.
namespace graphicsMod::floatingAid {

/// The values of the switches, in their units
struct Params
{
    /// Change of the size of a symbol in the pulse (0.05: 5 % larger and smaller)
    float pulse = 0.f;
    /// Length of one pulse in seconds
    float periodS = 1.f;
    /// Height of a symbol over its shadow in pixels at zoom 1
    float heightPx = 0.f;
    /// How much the shadow answers the pulse of its symbol: 1 as much smaller as the symbol grows, 0 not at all,
    /// negative values make it grow with it
    float shadowAnswer = 0.f;
    /// Share of a period over which the pulses of the nodes are spread (0: all in step)
    float phaseSpread = 0.f;
    /// Opacity of the shadow at rest: the package gives only its shape (an opaque mask), the mod its darkness
    float shadowOpacity = 1.f;
};
/// The values of the switches of the running game
Params getParams();

/// Phase of the pulse of the symbol at node pt in [0, phaseSpread): the share of a period it is ahead, the same in
/// every frame and in every session
float getPhase(MapPoint pt, float phaseSpread);

/// How a symbol and its shadow are drawn in a frame
struct Pose
{
    /// Size of the symbol relative to the original
    float symbolScale = 1.f;
    /// The symbol drawn this many pixels higher than its shadow
    float liftPx = 0.f;
    /// Size of the shadow relative to the original and its opacity (the mask of the package fully opaque: 1)
    float shadowScale = 1.f;
    float shadowAlpha = 1.f;
};
/// Pose of a symbol with phase at the time seconds of the clock of the display
Pose getPose(double seconds, float phase, const Params& params);

/// Number of the corners of a quad
constexpr unsigned QUAD_CORNERS = 4;
/// One layer of a symbol drawn as a quad, its corners in the order of glArchivItem_Bitmap::draw: top left, bottom
/// left, bottom right, top right
struct Layer
{
    unsigned texture = 0;
    std::array<PointF, QUAD_CORNERS> vertices;
    std::array<PointF, QUAD_CORNERS> texCoords;
    unsigned color = 0;
};

/// Where a bitmap and its texture are drawn
struct Placement
{
    /// Size and origin of the bitmap in pixels of the original
    Extent size;
    Position bitmapOrigin;
    /// The texture reaches this many pixels beyond the bitmap on each side, texture coordinate = (position + margin) /
    /// texSize
    int margin = 0;
    PointF texSize;
    /// Where the origin of the bitmap is drawn
    Position origin;
};
/// The layer of the whole bitmap at its placement as glArchivItem_Bitmap::draw draws it, but scaled by scale about
/// pivot and liftPx pixels higher
Layer makeLayer(unsigned texture, const Placement& placement, const PointF& pivot, float scale, float liftPx,
                unsigned color);

/// A floating symbol: its shadow on the ground, then the symbol over it, both with the texture size of the HD texture
struct Symbol
{
    Layer shadow;
    Layer body;
    /// Texture size and margin of the HD texture, see Placement
    PointF texSize;
    int margin = 0;
};
/// The floating symbol of bmp drawn with its origin at origin in color as the construction aid of node pt; nothing if
/// it does not float (switch off, no HD graphics, no ground part)
std::optional<Symbol> getSymbol(const glArchivItem_Bitmap& bmp, MapPoint pt, const Position& origin, unsigned color);
/// A symbol kept for the image of the world being drawn, with the foot of its bitmap
struct Deferred
{
    Symbol symbol;
    Position origin;
};
/// Keeps symbol until the look of the world is applied (objectHook::ConstructionAidScope): the symbols are signs of
/// the interface, not things of the world, so worldViewHook::DrawScope::endObjects draws them after the look (cloud
/// shadows, light, colour balance) over the objects
void defer(Symbol symbol, const Position& origin);
/// The symbols kept by defer since the last call, in their order; none are kept afterwards
std::vector<Deferred> takeDeferred();

} // namespace graphicsMod::floatingAid
