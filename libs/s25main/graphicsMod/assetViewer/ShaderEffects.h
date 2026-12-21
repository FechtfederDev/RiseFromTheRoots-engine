// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/assetViewer/AssetIndex.h"

namespace graphicsMod::assetViewer {

/// True if the game draws the image of the original with a shader of the mod instead of a graphic while its switch is
/// on: the smoke of the working buildings (graphicsMod::smoke, every smoke type) and the burning heap of a burnt
/// building with its dark smoke (graphicsMod::fire, not at the level that draws the sprites). The images are those of
/// the map archives of the landscapes (map_x_z). Other effects, like the fire of the mines, stay graphics.
bool isDrawnByShader(const ImageId& id);

} // namespace graphicsMod::assetViewer
