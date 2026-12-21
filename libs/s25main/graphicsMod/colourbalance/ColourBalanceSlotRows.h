// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "graphicsMod/colourbalance/ColourBalanceSlots.h"

class Window;

/// Rows of the slots of the colour balance in the developer menu (iwGraphicsMod): per slot a button to store the
/// current values, one to load them and when it was stored; below a button that switches the running game between the
/// current values and those of the first slot, without saving anything. The file of the slots is read when the rows
/// are made and written when a slot is stored.
namespace graphicsMod::colourBalance {

class SlotRows
{
public:
    /// One row per slot and one for the comparison
    static constexpr unsigned NUM_ROWS = NUM_SLOTS + 1;
    /// Control ids used from the first id on
    static constexpr unsigned NUM_IDS = 4 * NUM_SLOTS + 3;
    /// Slot the comparison shows
    static constexpr unsigned COMPARED_SLOT = 0;

    /// Adds the controls to the window, with ids from firstId on
    SlotRows(Window& parent, unsigned firstId, boost::filesystem::path file);
    /// Ends a comparison in progress
    ~SlotRows();
    SlotRows(const SlotRows&) = delete;
    SlotRows& operator=(const SlotRows&) = delete;

    /// Places the rows below each other from pos on: the names at pos.x, the buttons from buttonsX on
    void setPos(const DrawPoint& pos, int buttonsX, unsigned rowHeight);
    bool isOwnId(unsigned ctrlId) const { return ctrlId >= firstId_ && ctrlId < firstId_ + NUM_IDS; }
    /// A control of the rows was clicked: stores, loads (into the settings and the running game) or compares
    void click(unsigned ctrlId, GraphicsModSettings& settings);
    /// The current values back in the running game if the comparison shows the slot. Call before any other change
    void endComparison();
    bool isComparing() const { return comparison_.isActive(); }

private:
    void update();

    Window& parent_;
    unsigned firstId_;
    Slots slots_;
    Comparison comparison_;
};

} // namespace graphicsMod::colourBalance
