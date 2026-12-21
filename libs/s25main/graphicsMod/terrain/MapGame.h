// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/TallGrass.h"
#include "graphicsMod/terrain/MapView.h"
#include <array>
#include <cstdint>
#include <vector>

namespace graphicsMod {

/// What the game shows on the map, for the layers of the terrain: implemented by the terrain hook (the adapter) from
/// the renderer, the viewer of the frame and the game client. Read only, display only.
class MapGame
{
public:
    virtual ~MapGame() = default;

    /// The texture (GL name) of an animation frame of a terrain (TerrainRenderer: getTextureNoCreate), 0: none
    virtual unsigned getTexture(MapIdx<MapTerrain> t, unsigned frame = 0) const = 0;
    /// The colors of a road texture (MapView::roads, the part drawn: its size), row by row as RGBA
    virtual std::vector<std::array<uint8_t, 4>> getRoadPixels(unsigned road) const = 0;
    /// The viewer of this frame draws this map: what the game shows on the ground is known (else nothing is left out)
    virtual bool hasViewer() const = 0;
    /// (with a viewer) The player sees all of the map
    virtual bool isAllVisible() const = 0;
    /// (with a viewer) A flag on the node, visible or as last seen in the fog of war (allVisible: isAllVisible)
    virtual bool isFlagShown(MapPt pt, bool allVisible) const = 0;
    /// Which of the nodes are occupied (a building, construction site, field, flag, boundary stone or road; invisible
    /// nodes count as occupied), asked again as GroundOccupancy says (each node every few frames, new nodes at once; in
    /// capture mode every node in every frame, so images only depend on the game state), the same for all layers.
    /// onlyStone (if given): per node occupied by a boundary stone and nothing else; obstacles (if given): per node the
    /// object as the tall grass grows around it. Without a viewer nothing changes.
    virtual void refreshBlocked(const std::vector<unsigned>& nodes, std::vector<bool>& blocked,
                                std::vector<bool>& known, std::vector<bool>* onlyStone = nullptr,
                                std::vector<tallGrass::Obstacle>* obstacles = nullptr) const = 0;
    /// The global animation of the game (GameClient::getGlobalAnimation), e.g. the phases of the wind
    virtual unsigned getGlobalAnimation(unsigned short max, unsigned char factorNumerator,
                                        unsigned char factorDenumerator, unsigned offset) const = 0;
};

} // namespace graphicsMod
