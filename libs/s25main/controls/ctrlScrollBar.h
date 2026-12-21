// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "graphicsMod/ui/UiTable.h"
struct MouseCoords;

class ctrlScrollBar final : public Window
{
public:
    ctrlScrollBar(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, unsigned short button_height,
                  TextureColor tc, unsigned short pagesize);
    void resize(const Extent& newSize) override;
    void setScrollPos(unsigned short scroll_pos);
    void setRange(unsigned short scroll_range);
    void setPageSize(unsigned short pagesize);

    unsigned short getPageSize() const { return pagesize; }
    unsigned short getScrollPos() const { return scroll_pos; }
    /// Scrolls by the given distance (less than 0 = up, else down)
    void scroll(int distance);

    /// The arrow buttons are drawn by the owner (the table in the new menus), which only has to make them work: a held
    /// arrow scrolls again and again, so that the owner calls Tick() once per frame
    void setModLook(bool isModLook);
    void Tick();
    unsigned short GetButtonHeight() const { return button_height; }
    /// The distance of the track from both ends: the arrow button and, in the new menus, a gap after it
    unsigned getTrackInset() const;
    /// The arrow held at the moment (-1 up, 1 down, 0 none)
    int getHeldArrow() const { return hold.getDirection(); }

    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    void msgButtonClick(unsigned ctrl_id) override;

protected:
    void drawImpl() override;

private:
    void updatePosFromSlider();
    void updateSliderFromPos();
    void recalculateSizes();

    unsigned short button_height;
    TextureColor tc;
    /// (max) Number of elements/lines visible
    unsigned short pagesize;
    /// Total number of elements
    unsigned short scroll_range;
    /// Current element at top
    unsigned short scroll_pos;
    /// Height of the actual area in which we can move the slider
    unsigned short scroll_height;
    /// Size of the slider
    unsigned short sliderHeight;
    /// Position of the slider in the scroll area (in [0, scroll_height - sliderHeight] )
    unsigned short sliderPos;

    bool isMouseScrolling;
    int last_y;
    bool isModLook = false;
    graphicsMod::uiTable::ScrollHold hold;
};
