// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/overview/OverviewPainter.h"
#include "gameTypes/MapCoordinates.h"
#include <atomic>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

class GameWorldBase;
struct LandscapeDesc;
struct WorldDescription;

/// What the picture of a map (OverviewPainter) is painted with: the terrains of a map with their colours, and the
/// ground textures of a package made small enough for a map
namespace graphicsMod::overview {

/// A scene without textures and the names of the terrains of the map in its order (empty: not on the map)
struct SceneSource
{
    Scene scene;
    std::vector<std::string> terrainNames;
};
/// For any map, also one of a file without a game. The nodes of the picture take the index of their terrain in the
/// description. isOnMap: by this index, the terrains the map has
SceneSource makeSceneSource(const WorldDescription& description, const LandscapeDesc& landscape,
                            const MapExtent& mapSize, const std::vector<bool>& isOnMap);
/// For the map of a game with the colours of its players
SceneSource makeSceneSource(const GameWorldBase& world);

/// Threads the pictures of the maps take at once, some of the processor is left to the game
unsigned getMaxThreads();

/// The ground textures of one package, each read on its first use. For any thread: those that paint at the same time
/// share the reading
class GroundTextures
{
public:
    explicit GroundTextures(std::string packageDir) : packageDir_(std::move(packageDir)) {}
    ~GroundTextures();
    GroundTextures(const GroundTextures&) = delete;
    GroundTextures& operator=(const GroundTextures&) = delete;
    /// Those of the package all pictures share, kept until another package is asked for. Main thread only
    static std::shared_ptr<GroundTextures> getShared(const std::string& packageDir);

    const std::string& getPackageDir() const { return packageDir_; }
    /// Starts reading all textures in the background, so that the first picture needs not wait for them. Once, main
    /// thread only
    void readAhead();
    /// Gives the terrains of the scene their textures, the others keep their colour. Stops early once isCancelled.
    /// Throws std::runtime_error if the description of the package cannot be read
    void addTo(SceneSource& source, const std::atomic<bool>& isCancelled);
    /// What could not be read since the last call
    std::vector<std::string> takeMessages();

private:
    using TexturePtr = std::shared_ptr<const GroundTexture>;

    /// The file in the package by the name of the terrain, unchanged once they are read
    const std::map<std::string, std::string>& getFiles();
    void readDescription();
    /// Reads the texture unless another thread has begun with it
    void readIfNew(const std::string& terrain, const std::string& file);
    TexturePtr read(const std::string& terrain, const std::string& file);

    const std::string packageDir_;
    /// Guards all below but isClosing_ and readers_
    std::mutex mutex_;
    bool isDescriptionRead_ = false;
    /// Why the description could not be read
    std::string descriptionError_;
    std::map<std::string, std::string> files_;
    /// By the name of the terrain, nullptr for one that cannot be read. The thread that added one reads it
    std::map<std::string, std::shared_future<TexturePtr>> textures_;
    std::vector<std::string> messages_;

    std::atomic<bool> isClosing_{false};
    /// The threads of readAhead
    std::vector<std::future<void>> readers_;
};

/// The mean of blocks of a square picture (BGRA, edge and wanted size powers of two) as a texture
GroundTexture shrinkTexture(const std::vector<uint8_t>& bgra, unsigned edge, unsigned size);

} // namespace graphicsMod::overview
