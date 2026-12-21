// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PreviewMinimap.h"
#include "ctrlMinimap.h"
#include "graphicsMod/overview/OverviewHooks.h"
#include "gameTypes/MapCoordinates.h"
#include "gameData/MaxPlayers.h"
#include <array>
#include <optional>
class Window;

/// Übersichtskarte (MapPreview)
class ctrlPreviewMinimap : public ctrlMinimap
{
    /// Minimap
    PreviewMinimap minimap;
    /// Drawn over the minimap once it is painted
    std::shared_ptr<graphicsMod::overview::FilePicture> detailedMap;
    /// Startpositionen der Spieler
    struct Player
    {
        Player();
        /// Map-Koordinaten der Startposition
        MapPoint pos;
        /// Farbe
        unsigned color;
    };
    std::array<Player, MAX_PLAYERS> players;
    bool areStartPositionsShown = true;

public:
    ctrlPreviewMinimap(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size,
                       libsiedler2::ArchivItem_Map* s2map);

    /// Zeichnet die MapPreview
    void drawImpl() override;
    Rect getBoundaryRect() const override;

    /// Setzt die (Start-)Farbe eines Spielers bzw. löscht diesen (color = 0)
    void setPlayerColor(unsigned id, unsigned color) { players[id].color = color; }
    /// Middle of the start position of the player on the screen, nothing if the map has none for him
    std::optional<DrawPoint> getStartPosition(unsigned id) const;
    unsigned getPlayerColor(unsigned id) const { return players[id].color; }
    /// Draw the start positions as coloured squares (default) or leave them to others drawing above the map
    void setStartPositionsShown(bool shown) { areStartPositionsShown = shown; }
    bool hasStartPositionsShown() const { return areStartPositionsShown; }

    void setMap(const libsiedler2::ArchivItem_Map* s2map);
};
