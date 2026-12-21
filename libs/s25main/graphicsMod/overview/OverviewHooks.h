// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <memory>

class GameWorldViewer;

/// What the original menus, maps and desktops need to hold the pictures drawn over the maps
namespace graphicsMod::overview {

/// dskMainMenu: starts reading what the pictures of the maps are made of while they are shown, so that they are there
/// soon once a menu with maps opens
void readAhead();

class FilePicture;
class OverviewMap;

/// dskGameInterface: starts painting the map of a new game if it is switched on, so it is ready when the window opens
void prepare(std::shared_ptr<OverviewMap>& map, const GameWorldViewer& viewer);

} // namespace graphicsMod::overview
