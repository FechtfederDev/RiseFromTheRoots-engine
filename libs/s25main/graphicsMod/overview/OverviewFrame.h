// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "Window.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>

class IngameWindow;
class ctrlMinimap;

/// The window of the outline map (iwMinimap) drawn larger or smaller at its frame: left, right, at the bottom and at
/// the lower corners (setting ui_minimap_resize). The size is kept; the button for the two sizes of the original goes
/// back to them. Display only.
namespace graphicsMod::overview {

/// The edges of the frame that are grabbed
struct Grip
{
    bool isLeft = false;
    bool isRight = false;
    bool isBottom = false;

    bool isAny() const { return isLeft || isRight || isBottom; }
};
/// The edges of a window under the mouse. frame: width of its left or right border and height of its bottom border.
/// Near a lower corner both edges are grabbed. The title bar is none of them.
Grip getGrip(const Rect& window, const Extent& frame, const Position& mousePos);

/// How the window follows from the edge of the square the map is fitted into (iwMinimap::resize)
struct Measures
{
    float aspect = 1.f;   ///< width of the map drawn by its height
    Extent border;        ///< what iwMinimap::resize takes from the square for the borders of the window
    unsigned belowPx = 0; ///< height of the row of the buttons below the map
};
/// The edge of the square for a window of the size wanted while grip is drawn, at least minEdge and so that the window
/// fits on the screen
unsigned getEdge(const Measures& measures, const Grip& grip, const Extent& wanted, const Extent& screen,
                 unsigned minEdge);
/// The edge as large as the screen allows, not below minEdge
unsigned limitEdge(const Measures& measures, unsigned edge, const Extent& screen, unsigned minEdge);

/// The frame of the window as a control that takes the mouse before the others
class Frame : public Window
{
public:
    /// minEdge: the smallest edge of the square, the one of the small size of the original
    Frame(IngameWindow& window, unsigned id, const ctrlMinimap& map, float aspect, unsigned minEdge);

    /// Gives the window the size kept, as far as the screen allows
    void applyKeptEdge();
    /// Lets go what is drawn
    void release();
    void msgPaintBefore() override;
    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;

protected:
    void drawImpl() override;

private:
    /// What is grabbed: the window and the mouse as it began
    struct Drag
    {
        Grip grip;
        Rect window;
        Position mousePos;
        /// The window stood on the lower edge of the screen: it grows upwards
        bool isAtBottom;
    };

    /// Width of the left border and height of the title bar, width of the right and height of the bottom border
    Extent getBorderStart() const;
    Extent getBorderEnd() const;
    Measures getMeasures() const;
    /// The edges the mouse would grab now
    Grip getGripAt(const Position& mousePos) const;
    void resizeWindow(unsigned edge);

    IngameWindow& window_;
    const ctrlMinimap& map_;
    const float aspect_;
    const unsigned minEdge_;
    /// Size of the window and of the screen when it was resized last
    Extent windowSize_, screenSize_;
    std::optional<Drag> drag_;
};

/// The window is drawn at its frame: switched on and a part of the new look is shown, else it is the original one
bool isFrameShown();
/// Adds the frame to the window of the outline map and gives it the size kept, or takes it away with that size.
/// id: free for a control, higher than all others of the window
void syncFrame(IngameWindow& window, unsigned id, const ctrlMinimap& map, const MapExtent& mapSize);

} // namespace graphicsMod::overview
