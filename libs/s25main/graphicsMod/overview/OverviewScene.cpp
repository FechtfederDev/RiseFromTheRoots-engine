// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/overview/OverviewScene.h"
#include "GamePlayer.h"
#include "RTTR_Assert.h"
#include "RttrForeachPt.h"
#include "graphicsMod/terrain/HdGround.h"
#include "hd/HdPng.h"
#include "world/GameWorldBase.h"
#include "gameData/LandscapeDesc.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "s25util/colors.h"
#include <boost/filesystem/path.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <thread>

namespace graphicsMod::overview {

namespace {
    /// Edge of the textures: at 12 pixels per node a texture covers 264 pixels of the picture
    constexpr unsigned TEXTURE_SIZE = 256;
    /// LandscapeDesc::s2Id of the wasteland
    constexpr unsigned WASTELAND_ID = 1;

    constexpr Rgb LAVA_COLOR = {{186.f, 62.f, 22.f}};
    /// Terrains without a texture of their own in the package take that of a material
    struct Substitute
    {
        const char* terrain;
        const char* material;
    };
    constexpr std::array<Substitute, 5> SUBSTITUTES = {{{"gl_snow", "schnee"},
                                                        {"gl_swamp", "moos"},
                                                        {"ww_snow", "schnee"},
                                                        {"wl_lavaFewStone", "lapilli"},
                                                        {"wl_lavaManyStone", "lapilli"}}};
    constexpr const char* ICE_FLOE = "ww_iceFloe";
    constexpr const char* ICE = "ww_ice1";

    bool isIce(const std::string& terrain) { return terrain.rfind("ww_ice", 0) == 0; }
    /// The bright blue of the ice drowns the colours of the players
    void calmIce(GroundTexture& texture)
    {
        constexpr Rgb CALM = {{66.f, 80.f, 88.f}};
        for(size_t i = 0; i + 2u < texture.rgb.size(); i += 3u)
        {
            const float grey = static_cast<float>(texture.rgb[i] + texture.rgb[i + 1] + texture.rgb[i + 2]) / 3.f;
            for(unsigned c = 0; c < 3u; ++c)
            {
                const float value = static_cast<float>(texture.rgb[i + c]) * 0.35f + grey * 0.3f + CALM[c];
                texture.rgb[i + c] = static_cast<uint8_t>(std::clamp(value + 0.5f, 0.f, 255.f));
            }
        }
    }

    Rgb toRgb(const unsigned color)
    {
        return {
          {static_cast<float>(getRed(color)), static_cast<float>(getGreen(color)), static_cast<float>(getBlue(color))}};
    }
    Surface getSurface(const TerrainKind kind)
    {
        switch(kind)
        {
            case TerrainKind::Water: return Surface::Water;
            case TerrainKind::Lava: return Surface::Lava;
            case TerrainKind::Snow: return Surface::Snow;
            case TerrainKind::Land:
            case TerrainKind::Mountain: break;
        }
        return Surface::Land;
    }
    Climate getClimate(const LandscapeDesc& landscape)
    {
        if(landscape.isWinter)
            return Climate::Winter;
        return landscape.s2Id == WASTELAND_ID ? Climate::Wasteland : Climate::Green;
    }
} // namespace

SceneSource makeSceneSource(const WorldDescription& description, const LandscapeDesc& landscape,
                            const MapExtent& mapSize, const std::vector<bool>& isOnMap)
{
    RTTR_Assert(isOnMap.size() == description.terrain.size());
    SceneSource result;
    result.scene.width = mapSize.x;
    result.scene.height = mapSize.y;
    result.scene.climate = getClimate(landscape);
    for(const TerrainDesc& desc : description.terrain)
    {
        Terrain terrain;
        terrain.surface = getSurface(desc.kind);
        terrain.color = terrain.surface == Surface::Lava ? LAVA_COLOR : toRgb(desc.minimapColor);
        result.terrainNames.push_back(isOnMap[result.scene.terrains.size()] ? desc.name : std::string());
        result.scene.terrains.push_back(std::move(terrain));
    }
    return result;
}

SceneSource makeSceneSource(const GameWorldBase& world)
{
    const WorldDescription& description = world.getDescription();
    std::vector<bool> isOnMap(description.terrain.size(), false);
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        const MapNode& node = world.getNode(pt);
        isOnMap[node.t1.value] = true;
        isOnMap[node.t2.value] = true;
    }
    SceneSource result =
      makeSceneSource(description, description.get(world.getLandscapeType()), world.getSize(), isOnMap);
    for(unsigned i = 0; i < world.getNumPlayers(); ++i)
        result.scene.playerColors.push_back(toRgb(world.getPlayer(i).color));
    return result;
}

GroundTexture shrinkTexture(const std::vector<uint8_t>& bgra, const unsigned edge, const unsigned wantedSize)
{
    RTTR_Assert(bgra.size() == static_cast<size_t>(edge) * edge * 4u);
    RTTR_Assert(edge > 0u && wantedSize > 0u);
    GroundTexture result;
    result.size = std::min(edge, wantedSize);
    const unsigned block = std::max(edge / result.size, 1u);
    const uint32_t numPixels = block * block;
    result.rgb.reserve(static_cast<size_t>(result.size) * result.size * 3u);
    for(unsigned y = 0; y < result.size; ++y)
    {
        for(unsigned x = 0; x < result.size; ++x)
        {
            uint32_t red = 0, green = 0, blue = 0;
            for(unsigned row = y * block; row < (y + 1u) * block; ++row)
            {
                const uint8_t* pixel = &bgra[(static_cast<size_t>(row) * edge + x * block) * 4u];
                for(unsigned i = 0; i < block; ++i, pixel += 4)
                {
                    red += pixel[2];
                    green += pixel[1];
                    blue += pixel[0];
                }
            }
            for(const uint32_t value : {red, green, blue})
                result.rgb.push_back(static_cast<uint8_t>((value + numPixels / 2u) / numPixels));
        }
    }
    return result;
}

unsigned getMaxThreads()
{
    constexpr unsigned MAX_THREADS = 4;
    return std::clamp(std::thread::hardware_concurrency() / 2u, 1u, MAX_THREADS);
}

std::shared_ptr<GroundTextures> GroundTextures::getShared(const std::string& packageDir)
{
    static std::shared_ptr<GroundTextures> shared;
    if(!shared || shared->getPackageDir() != packageDir)
        shared = std::make_shared<GroundTextures>(packageDir);
    return shared;
}

std::vector<std::string> GroundTextures::takeMessages()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(messages_, {});
}

GroundTextures::~GroundTextures()
{
    isClosing_ = true;
}

void GroundTextures::readAhead()
{
    if(!readers_.empty())
        return;
    const auto readAll = [this]() {
        try
        {
            for(const auto& [terrain, file] : getFiles())
            {
                if(isClosing_)
                    return;
                readIfNew(terrain, file);
            }
        } catch(const std::runtime_error&)
        {
            // The first picture reports it
            return;
        }
    };
    for(unsigned i = 0; i < getMaxThreads(); ++i)
        readers_.push_back(std::async(std::launch::async, readAll));
}

const std::map<std::string, std::string>& GroundTextures::getFiles()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    if(!isDescriptionRead_)
    {
        isDescriptionRead_ = true;
        try
        {
            readDescription();
        } catch(const std::exception& e)
        {
            descriptionError_ = e.what();
        }
    }
    if(!descriptionError_.empty())
        throw std::runtime_error(descriptionError_);
    return files_;
}

void GroundTextures::readDescription()
{
    boost::property_tree::ptree tree;
    boost::property_tree::read_json((boost::filesystem::path(packageDir_) / "hd.json").string(), tree);
    for(const hdGround::Spec& spec : hdGround::parseSpecs(tree))
        files_[spec.terrain] = spec.file;
    std::map<std::string, std::string> materials;
    for(const hdGround::MaterialSpec& spec : hdGround::parseMaterialSpecs(tree))
        materials[spec.name] = spec.file;
    for(const Substitute& substitute : SUBSTITUTES)
    {
        const auto it = materials.find(substitute.material);
        if(it != materials.end())
            files_.emplace(substitute.terrain, it->second);
    }
    const auto ice = files_.find(ICE);
    if(ice != files_.end())
        files_.emplace(ICE_FLOE, ice->second);
}

void GroundTextures::readIfNew(const std::string& terrain, const std::string& file)
{
    std::promise<TexturePtr> texture;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if(textures_.count(terrain) > 0u)
            return;
        textures_.emplace(terrain, texture.get_future().share());
    }
    texture.set_value(read(terrain, file));
}

GroundTextures::TexturePtr GroundTextures::read(const std::string& terrain, const std::string& file)
{
    try
    {
        const libsiedler2::PixelBufferBGRA image =
          hdAssets::loadPng((boost::filesystem::path(packageDir_) / file).string());
        if(!hdGround::isValidSize(image.getWidth(), image.getHeight()))
            throw std::runtime_error("not a square with an edge of a power of two");
        const uint8_t* const pixels = image.getPixelPtr();
        const size_t numBytes = static_cast<size_t>(image.getWidth()) * image.getHeight() * 4u;
        GroundTexture texture =
          shrinkTexture(std::vector<uint8_t>(pixels, pixels + numBytes), image.getWidth(), TEXTURE_SIZE);
        if(isIce(terrain))
            calmIce(texture);
        return std::make_shared<const GroundTexture>(std::move(texture));
    } catch(const std::exception& e)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        messages_.push_back(file + ": " + e.what());
        return nullptr;
    }
}

void GroundTextures::addTo(SceneSource& source, const std::atomic<bool>& isCancelled)
{
    const std::map<std::string, std::string>& files = getFiles();
    std::vector<std::pair<Terrain*, std::map<std::string, std::string>::const_iterator>> wanted;
    for(size_t i = 0; i < source.terrainNames.size(); ++i)
    {
        const std::string& name = source.terrainNames[i];
        Terrain& terrain = source.scene.terrains[i];
        const auto file = files.find(name);
        if(!name.empty() && terrain.surface != Surface::Water && file != files.end())
            wanted.emplace_back(&terrain, file);
    }
    // First all that nobody reads yet, then wait for those of the other threads
    for(const auto& [terrain, file] : wanted)
    {
        if(isCancelled)
            return;
        readIfNew(file->first, file->second);
    }
    for(const auto& [terrain, file] : wanted)
    {
        std::shared_future<TexturePtr> texture;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            texture = textures_.at(file->first);
        }
        terrain->texture = texture.get();
    }
}

} // namespace graphicsMod::overview
