// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/MapCoordinates.h"
#include "gameTypes/MapTypes.h"

class GameWorldViewer;

/// What the viewer sees of the nodes while a frame of the world is drawn (adapter): GameWorldViewer::getVisibility,
/// asked at most once per node and frame. The terrain (roads, ground of the graphics mod) and the objects of the same
/// frame ask for the same nodes; the game does not change while a frame is drawn, so the answer stays the same.
///
/// Valid from TerrainRenderer::Draw (beginFrame) to the end of the GameWorldView::Draw it belongs to. Another viewer
/// than that of the frame is asked directly. Only drawing asks here, never the game logic.
namespace graphicsMod::viewVisibility {

/// A frame of the world drawn for gwv begins: what was asked before is forgotten
void beginFrame(const GameWorldViewer& gwv);
/// gwv.getVisibility(pt, checkAllVisible), from the frame's cache
Visibility get(const GameWorldViewer& gwv, MapPoint pt, bool checkAllVisible = true);

} // namespace graphicsMod::viewVisibility
