// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/overview/OverviewPainter.h"
#include "graphicsMod/overview/OverviewPicture.h"
#include "graphicsMod/overview/OverviewScene.h"
#include "graphicsMod/ui/UiPainter.h"
#include <memory>
#include <optional>
#include <vector>

namespace libsiedler2 {
class ArchivItem_Map;
}

/// The maps of files as pictures (setting ui_minimap_picture) in the menus: selection of maps, lobby, saved games
namespace graphicsMod::overview {

/// What the picture of a map file is painted from: all of it is visible and belongs to nobody
struct FileMap
{
    SceneSource source;
    std::vector<Node> nodes;
};
/// Nothing for a map without nodes or if the data of the game cannot be read
std::optional<FileMap> readFileMap(const libsiedler2::ArchivItem_Map& map);

/// Gives back the pictures kept for the menus (a game starts)
void releaseFilePictures();

/// The picture of one map file. It is painted once in the background in the size it is first drawn in. The last ones
/// painted are kept, so a map shown again has its picture at once. Until it is ready its place is a quiet area, or the
/// picture of the same map painted in another size.
class FilePicture
{
public:
    /// The map to show, nullptr for none. Reads nothing while the pictures are not shown
    void setMap(const libsiedler2::ArchivItem_Map* map);
    /// Starts painting the picture for a rectangle it will be drawn in (units of the screen)
    void prepare(const uiPainter::RectF& rect);
    /// Draws the picture over the rectangle (units of the screen), it fades in over the quiet area. mayStart: its
    /// painting can start now
    void draw(const uiPainter::RectF& rect, bool mayStart = true);
    /// The picture or its quiet area hides all below it, the original map need not be drawn. False without a picture of
    /// the map: while the pictures are not shown or if it cannot be made
    bool isCovering() const;
    bool isPainting() const { return picture_ && picture_->isPainting(); }
    /// Takes over a finished painting, also while it is not drawn
    void update(bool isWaiting);

private:
    float getOpacity() const;
    void useKept();

    /// Until its painting starts
    std::optional<FileMap> map_;
    /// What tells the map from others
    size_t mapId_ = 0;
    std::shared_ptr<Picture> picture_;
    /// Of the same map, shown until the picture is ready
    std::shared_ptr<Picture> standIn_;
    /// When the picture was ready
    std::optional<unsigned> readyTime_;
};

} // namespace graphicsMod::overview
