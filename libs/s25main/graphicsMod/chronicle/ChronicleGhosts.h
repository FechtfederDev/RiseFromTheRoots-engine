// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <cstdint>
#include <vector>

namespace libsiedler2 {
class ArchivItem_BitmapBase;
}

/// Pictures of buildings as faint shapes, drawn as white textures with their opacity
namespace graphicsMod::chronicleGhosts {

/// A picture of a building as a shape: per pixel its opacity, brighter parts more opaque
struct Picture
{
    unsigned width = 0, height = 0;
    /// The pixel on the node of the building
    PointF origin{0.f, 0.f};
    std::vector<uint8_t> alpha;
};

/// The shape of a picture of the original graphics
Picture makePicture(const libsiedler2::ArchivItem_BitmapBase& bitmap);
/// The texture of a shape, white with its opacity, made on first use and kept while the picture lives
unsigned getTexture(const Picture& picture);

} // namespace graphicsMod::chronicleGhosts
