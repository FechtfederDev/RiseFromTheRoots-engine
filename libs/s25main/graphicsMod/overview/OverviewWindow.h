// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "graphicsMod/overview/OverviewHooks.h"
#include <memory>

class GameWorldView;
class IngameMinimap;
class IngameWindow;
class ctrlMinimap;

/// What the graphics mod adds to the window of the outline map (iwMinimap), as controls over those of the original.
/// Display only.
namespace graphicsMod::overview {

/// Ids of the controls added, higher than all of the original
enum class WindowCtrl : unsigned
{
    Picture = 5,
    Frame
};

/// The detailed picture over the original map, with the mark of the part of the map shown
class PictureLayer : public Window
{
public:
    /// map: kept by the desktop, longer than the window is open
    PictureLayer(Window& window, std::shared_ptr<OverviewMap>& map, const IngameMinimap& minimap,
                 const GameWorldView& view, const ctrlMinimap& original);

protected:
    void drawImpl() override;

private:
    void drawViewMark() const;

    std::shared_ptr<OverviewMap>& map_;
    const IngameMinimap& minimap_;
    const GameWorldView& view_;
    const ctrlMinimap& original_;
};

/// dskGameInterface, before the windows are drawn: the window of the outline map has its controls if it is open
void syncWindow(std::shared_ptr<OverviewMap>& map, const IngameMinimap& minimap, const GameWorldView& view);

} // namespace graphicsMod::overview
