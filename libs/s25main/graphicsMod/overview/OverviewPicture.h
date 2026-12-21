// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/overview/OverviewPainter.h"
#include "graphicsMod/ui/UiPainter.h"
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace graphicsMod::overview {

struct SceneSource;

/// Folder of the HD ground chosen, empty without
std::string getGroundDir();
/// The maps are shown as pictures (setting ui_minimap_picture) and the HD ground they are made of is there. Without it
/// the original maps stay
bool isShown();
/// The quiet area in the place of a picture that is not ready yet
void drawPlaceOfPicture(const uiPainter::RectF& rect);

/// The picture of a map as a texture, painted in the background (OverviewPainter). What it shows is up to
/// its user: the nodes a player knows (Snapshot) or the uncovered map (getUncoveredNodes), with any land of the players
/// as the owners of the nodes. It can be dropped at any time without waiting for its painting. Display only.
class Picture
{
public:
    /// Every OpenGL the game runs on has textures of this size
    static constexpr unsigned MAX_WIDTH = 2048;

    /// maxWidth: largest width of the picture in pixels, for a small view of a map a small one is enough
    explicit Picture(SceneSource source, unsigned maxWidth = MAX_WIDTH);
    ~Picture();
    Picture(const Picture&) = delete;
    Picture& operator=(const Picture&) = delete;

    /// Starts painting these nodes with the land of the players in their colours at this strength (0 to 1). Only
    /// while nothing is painted
    void startPainting(std::vector<Node> nodes, float landStrength);
    bool isPainting() const { return painting_.valid(); }
    /// Takes over a finished painting into the texture, or waits for it
    void update(bool isWaiting);
    /// What was painted last or is painted now
    const std::vector<Node>& getNodes() const;
    float getLandStrength() const;
    /// Gives back what a next painting would need, the texture stays. Only while nothing is painted
    void finish();

    unsigned getMaxWidth() const;
    /// 0 until the first painting is there. It covers the rectangle of the map, the first node is half a node from
    /// the left and half a row from the top
    unsigned getTexture() const { return texture_.get(); }
    /// Painting failed (logged), there will be no picture
    bool hasFailed() const { return hasFailed_; }
    /// Folder of the HD ground the picture is made of
    const std::string& getGroundDir() const { return groundDir_; }

private:
    struct Painting
    {
        std::vector<PixelRect> parts;
        std::vector<std::string> messages;
    };
    /// What a painting works with, shared with its thread
    struct Work;

    static Painting paint(Work& work);
    /// The threads of dropped pictures, they end soon
    static std::vector<std::future<Painting>>& getDropped();
    void upload(const std::vector<PixelRect>& parts);

    const std::string groundDir_;
    std::shared_ptr<Work> work_;
    bool hasFailed_ = false;
    gl::Texture texture_;
    std::future<Painting> painting_;
};

} // namespace graphicsMod::overview
