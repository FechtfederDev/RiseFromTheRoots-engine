// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>

class glSmartBitmap;

/// Smooth swaying of the grown trees with HD images (graphics mod). The original shows one of eight frames per sway of
/// a tree (noTree::Draw), each for 95 to 184 ms. With the setting "tree_smooth" a tree drawn with HD images shows the
/// in-between images an HD package gives for its frames (hdAssets::InBetweenScope), and without them two neighbouring
/// frames blended by how far the sway is from one to the next. The frame of the original is the one the sway is in,
/// so the tree sways as fast and with the same offset to its neighbours as in the original.
/// Display only: the position in the sway comes from the time of the global animations of the display, nothing goes
/// into the game state, savegames, replays or the network. Without the setting, without HD or for any other sprite
/// everything is drawn as in the original.
namespace graphicsMod::treePace {

/// Frames of the sway of a grown tree (noTree::Draw)
constexpr unsigned NUM_FRAMES = 8;
/// Steps of the sway from one frame to the next: a multiple of every number of in-between images (2 to 8), so each of
/// them gets the same share of the way
constexpr unsigned STEPS_PER_FRAME = 840;
/// Steps of a whole sway
constexpr unsigned NUM_STEPS = NUM_FRAMES * STEPS_PER_FRAME;

/// True if the setting is on and HD graphics are shown
bool isOn();

/// Step of the sway (0 .. NUM_STEPS - 1) of a tree of type at node (nodeX, nodeY) at the time of the global animations:
/// step / STEPS_PER_FRAME is the frame the original shows
unsigned getStep(unsigned nodeX, unsigned nodeY, unsigned type);

/// In-between image (0 .. numInBetween - 1) of the frame step / STEPS_PER_FRAME for step of the sway, if the frame has
/// numInBetween (>= 1) of them, image 0 being the frame itself
unsigned getInBetween(unsigned step, unsigned numInBetween);

/// Two neighbouring frames blended at a step of the sway: the frame below is drawn as it is, the one above over it with
/// a share of 0 .. 1/2. Until halfway the frame of the step is below and the next one comes in, from halfway on the
/// next one is below and the frame of the step goes out, so the blend has no jump.
struct Blend
{
    unsigned below;
    unsigned above;
    float aboveShare;
};
Blend getBlend(unsigned step);
/// Share of a frame (0 .. NUM_FRAMES - 1) in an even crossfade of the two of a blend, 0 for any other frame: the shares
/// of both add up to 1 and neither jumps where the frames of the blend change places
float getFadeShare(const Blend& blend, unsigned frame);

/// While an instance exists (a tree at node pt is drawn, set by the object hook), its frames of the sway are drawn
/// smoothly (draw)
class TreeScope
{
public:
    explicit TreeScope(MapPoint pt);
    ~TreeScope();
    TreeScope(const TreeScope&) = delete;
    TreeScope& operator=(const TreeScope&) = delete;

private:
    std::optional<MapPoint> prevNode_;
};

/// glSmartBitmap::draw: true if bmp drawn with color at drawPt is a frame of the sway of the tree of the TreeScope and
/// was drawn smoothly instead (the setting is on, the frame and its next one have HD images, color is white). false:
/// draw bmp as it is.
bool draw(glSmartBitmap& bmp, const DrawPoint& drawPt, unsigned color, unsigned playerColor);

/// While draw draws the two frames of a blend: the share of the frame drawn now (1 the frame below, up to 1/2 the one
/// above, its alpha), else empty
std::optional<float> getDrawnShare();
/// While draw draws the two frames of a blend: the share of the frame drawn now in their crossfade (getFadeShare), else
/// empty
std::optional<float> getDrawnFadeShare();

/// True if a frame of a blend drawn with share (getDrawnShare) shows the shadow of the original in its texture where
/// the objects cast no shadows of their own: only the frame below. With the frame above as well, the shadows of both
/// darkened each other where they overlap, the more the further the blend, a pulse with each frame of the sway.
bool showsOriginalShadow(float share);

} // namespace graphicsMod::treePace
