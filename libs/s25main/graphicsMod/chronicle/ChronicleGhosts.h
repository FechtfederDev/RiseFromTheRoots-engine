// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Chronicle.h"
#include "ChronicleEffects.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace libsiedler2 {
class ArchivItem_BitmapBase;
}

/// Buildings of the chronicle of the title pages as faint shapes of their pictures under the outlines
namespace graphicsMod::chronicleGhosts {

/// A picture of a building as a shape: per pixel its opacity, brighter parts more opaque
struct Picture
{
    unsigned width = 0, height = 0;
    /// The pixel on the node of the building
    PointF origin{0.f, 0.f};
    std::vector<uint8_t> alpha;
};

/// The switch of the shapes is on
bool isOn();

/// The shape of a picture of the original graphics
Picture makePicture(const libsiedler2::ArchivItem_BitmapBase& bitmap);
/// The texture of a shape, white with its opacity, made on first use and kept while the picture lives
unsigned getTexture(const Picture& picture);

/// Draw the shapes of the buildings standing at the game frame; pictureOf gives the picture of a building type, null
/// for none
void draw(const chronicle::Chronicle& chronicle, float gf, const std::function<const Picture*(BuildingType)>& pictureOf,
          const chronicleEffects::Transform& toDesktop, float alpha);

} // namespace graphicsMod::chronicleGhosts
