// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlGroup.h"
#include "graphicsMod/PlayerOptions.h"
#include <array>
#include <string>

class glFont;

/// The options of the graphics mod for the players (graphicsMod::playerOptions) as controls of a window of RttR
namespace graphicsMod::uiPlayerOptions {

/// Font of the name of an option in a check box of this width: a name too long for it gets the small one
const glFont* getNameFont(const std::string& name, unsigned boxWidth);

/// A check box for each option, one below the other, for the settings window of a game (iwSettings). They act at once,
/// without Apply, and are read only without anything they act on.
class CheckBoxes : public ctrlGroup
{
public:
    /// pos and boxSize: those of the first box in the window
    CheckBoxes(Window* parent, unsigned id, DrawPoint pos, const Extent& boxSize);

    /// Height of the boxes with the space below them
    static constexpr unsigned getHeight(unsigned boxHeight)
    {
        return playerOptions::NUM_OPTIONS * (boxHeight + SPACING) + SPACE_BELOW;
    }

    void msgCheckboxChange(unsigned ctrl_id, bool checked) override;
    void msgPaintBefore() override;

private:
    static constexpr unsigned SPACING = 3;
    static constexpr unsigned SPACE_BELOW = 7;

    void addBox(unsigned index, const DrawPoint& pos, const Extent& size);
    void update();

    /// Font of the name of each box
    std::array<const glFont*, playerOptions::NUM_OPTIONS> fonts_{};
};

} // namespace graphicsMod::uiPlayerOptions
