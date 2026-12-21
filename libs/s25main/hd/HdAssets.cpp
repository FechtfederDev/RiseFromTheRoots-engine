// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "HdAssets.h"
#include "HdPng.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/JsonNumber.h"
#include "graphicsMod/core/LoadProgress.h"
#include "graphicsMod/core/MathHelpers.h"
#include "helpers/containerUtils.h"
#include "ogl/glBitmapItem.h"
#include "ogl/glSmartBitmap.h"
#include "resources/ResourceId.h"
#include "gameTypes/BuildingType.h"
#include "gameData/NationConsts.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Bitmap.h"
#include "libsiedler2/ArchivItem_Bitmap_Player.h"
#include "libsiedler2/ArchivItem_Bob.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "s25util/Log.h"
#include "s25util/md5.hpp"
#include "s25util/strAlgos.h"
#include <glad/glad.h>
#include <boost/filesystem/path.hpp>
#include <boost/functional/hash.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <locale>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace hdAssets {
namespace {
    using libsiedler2::ColorBGRA;
    using libsiedler2::PixelBufferBGRA;

    /// Gap between image and player color part of a texture, so linear filtering and mipmaps do not mix them
    constexpr unsigned PLAYER_GAP = 32;
    /// Transparent pixels get the color of their neighbours up to this distance (no dark fringes when filtering)
    constexpr unsigned BLEED_STEPS = 4;
    /// Alpha of every pixel of a shadow bitmap of the original in the sprite caches (glSmartBitmap::drawTo)
    constexpr uint8_t ORIGINAL_SHADOW_ALPHA = 0x40;
    /// Landscapes of the game data (LandscapeDesc::name) and their names in the package (field "landschaft")
    constexpr std::array<std::pair<std::string_view, std::string_view>, 3> LANDSCAPE_NAMES = {
      {{"greenland", "gruen"}, {"wasteland", "oed"}, {"winterworld", "winter"}}};
    constexpr const char* DESCRIPTION_FILE = "hd.json";
    /// Graphics of the buildings in the archive of a nation (Loader::fillCaches): building type t has its image, its
    /// shadow, the construction site, its shadow and the door at BUILDING_GRAPHICS_START + GRAPHICS_PER_BUILDING * t
    constexpr unsigned BUILDING_GRAPHICS_START = 250;
    constexpr unsigned GRAPHICS_PER_BUILDING = 5;
    constexpr unsigned BUILDING_GRAPHICS_END =
      BUILDING_GRAPHICS_START + (GRAPHICS_PER_BUILDING * helpers::NumEnumValues_v<BuildingType>);
    /// The archive of a nation is named after the first letters of the nation (getNationResourcesSource in
    /// Loader.cpp), the one for winter maps with a prefix
    constexpr size_t NATION_ARCHIVE_NAME_LENGTH = 3;
    constexpr std::string_view NATION_ARCHIVE_SUFFIX = "_z";
    constexpr std::string_view WINTER_ARCHIVE_PREFIX = "w";
    /// Largest margin of an HD image or ground patch beyond the original (fields "rand" and "bodenfleck_rand"), in
    /// pixels of the original: a frame of soft shadow edges or of sand around a building, not a second sprite
    constexpr unsigned MAX_BORDER = 64;

    /// One HD layer: replaces the original bitmap archive[index]
    struct LayerSpec
    {
        std::string archive;
        unsigned index = 0;
        unsigned factor = 1;
        int nx = 0, ny = 0;
        unsigned width = 0, height = 0;
        /// The image covers the original extended by this many pixels on each side (soft shadow edges)
        unsigned border = 0;
        std::string image;
        std::string player; // optional
        /// Optional light map of the wall light (layer "licht", graphicsMod::wallLight): half the size of the image
        std::string light;
        /// Optional G-buffer maps (fields "hoehe", "normale", "bodenmaske"): half the size of the image like the light
        /// map
        std::string heightMap, normalMap, groundMap;
        /// Optional ground color (field "bodenfarbe", getGroundColorTexel): half the size of the image
        std::string groundColorMap;
        /// Optional ground patch and the image without it (fields "bodenfleck" and "koerper", GroundPatch): the size
        /// of the image
        std::string patch, patchBody;
        /// The ground patch covers the original extended by this many pixels on each side (field "bodenfleck_rand",
        /// default: border). A building draws a wider patch than its image: the texture of its sprite reaches as far.
        unsigned patchBorder = 0;
        /// Field "aufsatz_versatz" (Texture::attachmentOffset)
        std::optional<PointF> attachmentOffset;
        /// Field "aufsatz_versatz_je_koerper" (DirectTexture::bodyOffsets)
        std::optional<std::map<std::string, PointF>> bodyOffsets;
        /// Field "schatten_flach": the object lies on the ground, its shadow is flat (DirectTexture::flatShadow)
        bool flatShadow = false;
        bool isShadow = false;
        /// Shadow only: index in State::specs of the building layer of the same entry (-1: none). The shadow is bound
        /// only while that layer is bound, so several variants of the same graphic (an addon replaces the archive with
        /// another building bitmap but the shadow stays pixel-identical) get the shadow of the matching variant only
        int owner = -1;
        Area area = Area::World;
        /// Landscape of the entry in the names of the package, empty: every landscape
        std::string landscape;
        /// Variant of the graphic (field "variante"), 0: the graphic without variants
        unsigned variant = 0;
        /// In-between image of the frame (field "zwischen"), 0: the frame itself
        unsigned inBetween = 0;
        /// MD5 of the pixels of the original (field "inhalt_md5", getContentMd5), empty: any pixels. Tells apart
        /// graphics of the same size and origin at the same index (an addon replaces the archive)
        std::string contentMd5;
        /// Resource id of the archive, nullopt if the name is invalid
        std::optional<ResourceId> resId;
        /// Loaded original bitmap this layer matches (nullptr: not loaded or not matching). It replaces it if it is for
        /// the landscape of the map (State::byBitmap).
        const libsiedler2::ArchivItem_BitmapBase* bitmap = nullptr;
        mutable bool warned = false;

        std::string name() const
        {
            return archive + "[" + std::to_string(index) + "] " + std::to_string(width) + "x" + std::to_string(height)
                   + (isShadow ? " shadow" : "");
        }
        void warn(const std::string& msg) const
        {
            if(!warned)
                LOG.write("HD assets: %1% uses the original: %2%\n") % name() % msg;
            warned = true;
        }
    };

    template<typename T>
    using PerArea = std::array<T, NUM_AREAS>;
    using SpecMap = std::unordered_map<const libsiedler2::ArchivItem_BitmapBase*, const LayerSpec*>;
    /// A graphic in one of its variants from 1 on or in one of the in-between images of a variant (variantSlot)
    template<typename T>
    using VariantKey = std::pair<const T*, unsigned>;
    /// Key of a variant and one of its in-between images among the variants of a graphic, 0 for the graphic itself
    constexpr unsigned variantSlot(const unsigned variant, const unsigned inBetween)
    {
        return variant + ((MAX_VARIANT + 1) * inBetween);
    }
    template<typename T, typename Value>
    using VariantMap = std::unordered_map<VariantKey<T>, Value, boost::hash<VariantKey<T>>>;

    /// Set when the state is destroyed at exit. Constant initialized and trivially destructible, so it can still be
    /// read after that by glSmartBitmaps destroyed later (the order of destruction across files is unspecified)
    bool isStateDestroyed = false;

    struct State
    {
        State() = default;
        State(const State&) = delete;
        State& operator=(const State&) = delete;
        ~State() { isStateDestroyed = true; }

        bool loaded = false;
        bool shown = false;
        bool heldBack = false;
        /// Folders of the loaded packages in the order of load (empty without one)
        std::vector<std::string> dirs;
        PerArea<bool> areaEnabled = {true, true};
        /// Area drawn right now (WorldScope)
        Area currentArea = Area::Ui;
        unsigned numEntries = 0;
        /// Landscape of the map in the names of the package (field "landschaft"), empty if it has none there
        std::string landscape;
        /// Not resized after loading, the maps below point to its elements
        std::vector<LayerSpec> specs;
        PerArea<SpecMap> byBitmap;
        PerArea<std::unordered_map<const glSmartBitmap*, std::optional<Texture>>> textures;
        PerArea<std::unordered_map<const libsiedler2::ArchivItem_BitmapBase*, std::optional<DirectTexture>>>
          directTextures;
        /// Layers of the variants from 1 on and of their in-between images (variantSlot; variant 0: byBitmap), the
        /// highest variant bound to a bitmap (only bitmaps with variants) and the textures made of them
        PerArea<VariantMap<libsiedler2::ArchivItem_BitmapBase, const LayerSpec*>> byVariant;
        PerArea<std::unordered_map<const libsiedler2::ArchivItem_BitmapBase*, unsigned>> maxVariant;
        /// The highest in-between image bound to a bitmap in any variant (only bitmaps with in-between images)
        PerArea<std::unordered_map<const libsiedler2::ArchivItem_BitmapBase*, unsigned>> maxInBetween;
        PerArea<VariantMap<glSmartBitmap, std::optional<Texture>>> variantTextures;
        PerArea<VariantMap<libsiedler2::ArchivItem_BitmapBase, std::optional<DirectTexture>>> directVariantTextures;
        /// Variant drawn right now (VariantScope)
        unsigned currentVariant = 0;
        /// Node whose variant each graphic takes among its own (NodeVariantScope) while currentVariant is 0
        std::optional<MapPoint> variantNode;
        /// In-between image drawn right now (InBetweenScope)
        unsigned currentInBetween = 0;
        /// Switch of the variants (setVariantsShown)
        bool variantsShown = true;
        /// Bytes uploaded to HD textures (without mipmaps), for the log
        size_t uploadedBytes = 0;
        /// Softening of the player color mask (setPlayerSmooth): 0 the blocks of the original, 1 and 2 softer
        unsigned playerSmooth = 0;
        /// Range of the light maps in stops (head "licht_bereich") and number of entries with a light map
        float lightRange = DEFAULT_LIGHT_RANGE;
        unsigned numLightMaps = 0;
        /// Number of entries with a height map, a normal map and a ground mask, bytes of their textures uploaded
        /// (without mipmaps)
        unsigned numHeightMaps = 0, numNormalMaps = 0, numGroundMasks = 0;
        unsigned numGroundColors = 0;
        unsigned numGroundPatches = 0;
        size_t geometryBytes = 0;
        /// Sprites of the last preload in its order, and those of them not reset or destroyed since
        std::vector<const glSmartBitmap*> preloadOrder;
        std::unordered_set<const glSmartBitmap*> preloaded;
        /// Content MD5 of the originals of the bodies of attachments (getAttachmentOffset), dropped with any archive
        /// loaded because the bitmaps of the archive it replaces are gone
        std::unordered_map<const libsiedler2::ArchivItem_BitmapBase*, std::string> bodyMd5s;
    };

    unsigned idx(Area area) { return static_cast<unsigned>(area); }

    /// The HD textures belong to a GL context: a new one creates them again on first use
    void releaseGl(bool contextCurrent);
    /// Constructed before main, so it outlives the glSmartBitmaps of the loader, which call forget() when they are
    /// destroyed during exit. Sprite caches in the namespaces of other files may be destroyed after it (forget()
    /// checks isStateDestroyed).
    State hdState;
    State& state()
    {
        static const bool registered =
          (graphicsMod::glContext::addReleaser(releaseGl, graphicsMod::glContext::Objects::FromData), true);
        (void)registered;
        return hdState;
    }

    /// GL textures of an HD texture besides the texture itself (0: none)
    std::vector<unsigned> getMaps(const Texture& texture)
    {
        return {texture.lightTexture,      texture.heightTexture,      texture.normalTexture, texture.groundTexture,
                texture.groundBodyTexture, texture.groundShadeTexture, texture.patch.texture, texture.patch.core,
                texture.patch.cover,       texture.patch.body};
    }
    std::vector<unsigned> getMaps(const DirectTexture& texture)
    {
        return {texture.lightTexture,  texture.heightTexture, texture.normalTexture, texture.groundTexture,
                texture.patch.texture, texture.patch.core,    texture.patch.cover,   texture.patch.body};
    }

    template<typename T>
    void deleteGl(const T& entry)
    {
        VIDEODRIVER.deleteTexture(entry.texture);
        for(const unsigned map : getMaps(entry))
        {
            if(map)
                VIDEODRIVER.deleteTexture(map);
        }
    }

    /// Delete the GL textures of the HD textures in the maps and empty them
    template<typename Map>
    void deleteTextures(PerArea<Map>& perArea)
    {
        for(Map& textures : perArea)
        {
            for(const auto& it : textures)
            {
                if(it.second)
                    deleteGl(*it.second);
            }
            textures.clear();
        }
    }

    void deleteTextures()
    {
        State& s = state();
        deleteTextures(s.textures);
        deleteTextures(s.directTextures);
        deleteTextures(s.variantTextures);
        deleteTextures(s.directVariantTextures);
    }

    void releaseGl(bool contextCurrent)
    {
        if(contextCurrent)
            deleteTextures();
        for(auto& textures : state().textures)
            textures.clear();
        for(auto& textures : state().directTextures)
            textures.clear();
        for(auto& textures : state().variantTextures)
            textures.clear();
        for(auto& textures : state().directVariantTextures)
            textures.clear();
    }

    /// Upload with mipmaps and linear filtering
    unsigned uploadTexture(const PixelBufferBGRA& buffer)
    {
        const unsigned texture = VIDEODRIVER.generateTexture();
        if(!texture)
            return 0;
        VIDEODRIVER.bindTexture(texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, buffer.getWidth(), buffer.getHeight(), 0, GL_BGRA, GL_UNSIGNED_BYTE,
                     buffer.getPixelPtr());
        state().uploadedBytes += size_t(buffer.getWidth()) * buffer.getHeight() * 4u;
        return texture;
    }

    /// Map at half the resolution of a texture, one or two bytes per texel: light map of the wall light (128 =
    /// neutral), height (0 = ground) and normal ((128, 128) = facing the viewer) of the G-buffer
    struct HalfMap
    {
        unsigned width = 0, height = 0, channels = 1;
        std::vector<uint8_t> values;
        bool used = false;

        /// Half the size of a texture of the given size (rounded up), filled with the neutral value. With 2 channels
        /// they are the red and the alpha channel of the maps put in.
        HalfMap(const Extent& textureSize, unsigned numChannels, uint8_t neutral)
            : width((textureSize.x + 1) / 2), height((textureSize.y + 1) / 2), channels(numChannels),
              values(static_cast<size_t>(width) * height * numChannels, neutral)
        {}

        /// Put a map whose texel (0, 0) covers the texture pixels (pos.x, pos.y) and (pos.x + 1, pos.y + 1). An odd
        /// position is rounded down (at most one HD pixel off).
        void put(const PixelBufferBGRA& map, const Position& pos)
        {
            const int x0 = pos.x >= 0 ? pos.x / 2 : -((1 - pos.x) / 2);
            const int y0 = pos.y >= 0 ? pos.y / 2 : -((1 - pos.y) / 2);
            for(unsigned y = 0; y < map.getHeight(); y++)
            {
                const int ty = y0 + static_cast<int>(y);
                if(ty < 0 || ty >= static_cast<int>(height))
                    continue;
                for(unsigned x = 0; x < map.getWidth(); x++)
                {
                    const int tx = x0 + static_cast<int>(x);
                    if(tx < 0 || tx >= static_cast<int>(width))
                        continue;
                    const size_t i = (static_cast<size_t>(ty) * width + tx) * channels;
                    const ColorBGRA texel = map.get(x, y);
                    values[i] = texel.getRed();
                    if(channels == 2)
                        values[i + 1] = texel.getAlpha();
                }
            }
            used = true;
        }

        /// Upload as luminance (1 channel) or luminance alpha (2 channels), both available everywhere. Linear with
        /// mipmaps, or nearest neighbour without (no heights in between at silhouettes). The scale maps texture
        /// coordinates of the texture of textureSize to this one.
        unsigned upload(const Extent& textureSize, PointF& scale, bool nearest = false) const
        {
            const unsigned texture = VIDEODRIVER.generateTexture();
            if(!texture)
                return 0;
            VIDEODRIVER.bindTexture(texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, nearest ? GL_NEAREST : GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            if(!nearest)
                glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
            // Rows padded to the default unpack alignment of 4 (no pixel store state to change and restore)
            const unsigned rowBytes = width * channels;
            const unsigned stride = (rowBytes + 3u) / 4u * 4u;
            std::vector<uint8_t> rows(static_cast<size_t>(stride) * height, 128);
            for(unsigned y = 0; y < height; y++)
                std::copy_n(values.begin() + static_cast<std::ptrdiff_t>(y) * rowBytes, rowBytes,
                            rows.begin() + static_cast<std::ptrdiff_t>(y) * stride);
            if(channels == 2)
                glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8_ALPHA8, width, height, 0, GL_LUMINANCE_ALPHA,
                             GL_UNSIGNED_BYTE, rows.data());
            else
                glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, width, height, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE,
                             rows.data());
            state().uploadedBytes += values.size();
            scale = PointF(textureSize.x / (2.f * width), textureSize.y / (2.f * height));
            return texture;
        }
    };

    /// The light map of a texture
    HalfMap makeLightMap(const Extent& textureSize) { return HalfMap(textureSize, 1, LIGHT_NEUTRAL); }

    /// The ground color of a texture: gray and share, no share
    HalfMap makeGroundColorMap(const Extent& textureSize)
    {
        HalfMap map(textureSize, 2, 0);
        for(size_t i = 0; i < map.values.size(); i += 2)
            map.values[i] = GROUND_SHADING_NEUTRAL;
        return map;
    }

    /// Gray and share of the ground color map at the pixel (x, y) of its texture, bilinear between the texel centers
    std::array<float, 2> sampleGroundColor(const HalfMap& map, unsigned x, unsigned y)
    {
        const float u = std::clamp(((static_cast<float>(x) + 0.5f) / 2.f) - 0.5f, 0.f, map.width - 1.f);
        const float v = std::clamp(((static_cast<float>(y) + 0.5f) / 2.f) - 0.5f, 0.f, map.height - 1.f);
        const auto x0 = static_cast<unsigned>(u), y0 = static_cast<unsigned>(v);
        const unsigned x1 = std::min(x0 + 1u, map.width - 1u), y1 = std::min(y0 + 1u, map.height - 1u);
        const float tx = u - x0, ty = v - y0;
        std::array<float, 2> result{};
        for(unsigned c = 0; c < 2; c++)
        {
            const auto at = [&map, c](unsigned px, unsigned py) {
                return static_cast<float>(map.values[(((static_cast<size_t>(py) * map.width) + px) * 2) + c]);
            };
            const float top = at(x0, y0) + ((at(x1, y0) - at(x0, y0)) * tx);
            const float bottom = at(x0, y1) + ((at(x1, y1) - at(x0, y1)) * tx);
            result[c] = top + ((bottom - top) * ty);
        }
        return result;
    }

    /// The textures of the ground color of a sprite texture (see getGroundColorTexel): the body without the ground
    /// parts, and the shade (gray, alpha 0 where nothing is shaded, so the alpha test leaves those texels out)
    void uploadGroundColor(const PixelBufferBGRA& buffer, const HalfMap& map, Texture& result)
    {
        PixelBufferBGRA body = buffer;
        PixelBufferBGRA shade(buffer.getWidth(), buffer.getHeight(),
                              ColorBGRA(GROUND_SHADING_NEUTRAL, GROUND_SHADING_NEUTRAL, GROUND_SHADING_NEUTRAL, 0));
        for(unsigned y = 0; y < buffer.getHeight(); y++)
        {
            for(unsigned x = 0; x < buffer.getWidth(); x++)
            {
                const ColorBGRA texel = buffer.get(x, y);
                const auto [shading, share] = sampleGroundColor(map, x, y);
                const auto shareValue = static_cast<uint8_t>(std::lround(share));
                if(!texel.getAlpha() || !shareValue)
                    continue;
                const GroundColorTexel colored =
                  getGroundColorTexel(texel.getAlpha(), shareValue, static_cast<uint8_t>(std::lround(shading)));
                ColorBGRA bodyTexel = texel;
                bodyTexel.setAlpha(colored.bodyAlpha);
                body.set(x, y, bodyTexel);
                shade.set(x, y, ColorBGRA(colored.shade, colored.shade, colored.shade, 255));
            }
        }
        result.groundBodyTexture = uploadTexture(body);
        result.groundShadeTexture = result.groundBodyTexture ? uploadTexture(shade) : 0;
    }

    /// Load a map at half the resolution of the HD image of a layer (light, height, normal): nullopt (with warning)
    /// if it is missing, broken or not half the size of the image (rounded up). The layer goes without it then.
    std::optional<PixelBufferBGRA> loadHalfMap(const LayerSpec& spec, const std::string& path, const char* what,
                                               const Extent& imageSize)
    {
        if(path.empty())
            return std::nullopt;
        PixelBufferBGRA map;
        try
        {
            map = loadPng(path);
        } catch(const std::exception& e)
        {
            LOG.write("HD assets: %1% without %2%: %3%\n") % spec.name() % what % e.what();
            return std::nullopt;
        }
        if(map.getWidth() != (imageSize.x + 1) / 2 || map.getHeight() != (imageSize.y + 1) / 2)
        {
            LOG.write("HD assets: %1% without %2%: %3% must be half the size of the image\n") % spec.name() % what
              % path;
            return std::nullopt;
        }
        return map;
    }
    std::optional<PixelBufferBGRA> loadLight(const LayerSpec& spec, const Extent& imageSize)
    {
        return loadHalfMap(spec, spec.light, "wall light", imageSize);
    }

    /// Height and normal maps and the ground mask of the G-buffer of a sprite in the layout of its texture (HalfMap)
    struct GeometryMaps
    {
        HalfMap height, normal, ground;
        /// Every image layer so far had a map (fallback per sprite)
        bool allHeight = true, allNormal = true;

        explicit GeometryMaps(const Extent& textureSize)
            : height(textureSize, 1, 0), normal(textureSize, 2, GBUFFER_NORMAL_NEUTRAL), ground(textureSize, 1, 0)
        {}

        void put(const std::optional<PixelBufferBGRA>& heightMap, const std::optional<PixelBufferBGRA>& normalMap,
                 const std::optional<PixelBufferBGRA>& groundMask, const Position& pos)
        {
            if(heightMap)
                height.put(*heightMap, pos);
            else
                allHeight = false;
            if(normalMap)
                normal.put(*normalMap, pos);
            else
                allNormal = false;
            // A layer without a mask is no ground
            if(groundMask)
                ground.put(*groundMask, pos);
        }

        /// Upload the maps every image layer had (the ground mask: any layer) into the texture fields
        template<class T>
        void upload(const Extent& textureSize, T& result)
        {
            const size_t before = state().uploadedBytes;
            if(allHeight && height.used)
                result.heightTexture = height.upload(textureSize, result.geometryScale, true);
            if(allNormal && normal.used)
                result.normalTexture = normal.upload(textureSize, result.geometryScale);
            if(ground.used)
                result.groundTexture = ground.upload(textureSize, result.geometryScale, true);
            state().geometryBytes += state().uploadedBytes - before;
        }
    };

    /// Largest move of an attachment in pixels of the original (field "aufsatz_versatz"): the platform of an HD body
    /// lies a few pixels off that of the original, a larger value is a broken entry
    constexpr float MAX_ATTACHMENT_OFFSET = 16.f;

    /// Field "aufsatz_versatz" (or a value of "aufsatz_versatz_je_koerper"): [dx, dy] in pixels of the original
    PointF readAttachmentOffset(const boost::property_tree::ptree& node, const std::string& field)
    {
        std::vector<float> values;
        for(const auto& child : node)
            values.push_back(graphicsMod::jsonNumber::get<float>(child.second));
        if(values.size() != 2 || std::any_of(values.begin(), values.end(), [](const float value) {
               return !(std::abs(value) <= MAX_ATTACHMENT_OFFSET);
           }))
        {
            const std::string limit = std::to_string(static_cast<int>(MAX_ATTACHMENT_OFFSET));
            throw std::runtime_error("'" + field + "' must be [dx, dy] with values in [-" + limit + ", " + limit + "]");
        }
        return PointF(values[0], values[1]);
    }

    /// The text names a content MD5 (getContentMd5): 32 lower case hexadecimal digits
    bool isContentMd5(const std::string& text)
    {
        return text.size() == 32 && std::all_of(text.begin(), text.end(), [](const char c) {
                   return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
               });
    }

    /// Field "aufsatz_versatz_je_koerper": {"<content MD5 of the original of a body>": [dx, dy], ...}
    std::map<std::string, PointF> readBodyOffsets(const boost::property_tree::ptree& node)
    {
        const std::string field = "aufsatz_versatz_je_koerper";
        // A scalar has data but no children, an array has children without keys
        if(!node.data().empty())
            throw std::runtime_error("'" + field + "' must be an object");
        std::map<std::string, PointF> offsets;
        for(const auto& [bodyMd5, offset] : node)
        {
            if(!isContentMd5(bodyMd5))
                throw std::runtime_error("'" + field + "' must have content MD5s as keys");
            offsets[bodyMd5] = readAttachmentOffset(offset, field);
        }
        return offsets;
    }

    LayerSpec readLayer(const boost::property_tree::ptree& node, const boost::filesystem::path& dir,
                        const std::string& imageKey)
    {
        LayerSpec spec;
        spec.archive = node.get<std::string>("archiv");
        spec.index = node.get<unsigned>("index");
        spec.nx = node.get<int>("nx");
        spec.ny = node.get<int>("ny");
        std::vector<unsigned> size;
        for(const auto& child : node.get_child("groesse"))
            size.push_back(child.second.get_value<unsigned>());
        if(size.size() != 2)
            throw std::runtime_error("'groesse' must be [width, height]");
        spec.width = size[0];
        spec.height = size[1];
        spec.border = node.get<unsigned>("rand", 0);
        if(spec.border > MAX_BORDER)
            throw std::runtime_error("'rand' must be at most " + std::to_string(MAX_BORDER));
        spec.image = (dir / node.get<std::string>(imageKey)).string();
        return spec;
    }

    /// Scale up without filtering
    PixelBufferBGRA upscale(const PixelBufferBGRA& src, unsigned factor)
    {
        PixelBufferBGRA result(src.getWidth() * factor, src.getHeight() * factor);
        for(unsigned y = 0; y < result.getHeight(); y++)
        {
            for(unsigned x = 0; x < result.getWidth(); x++)
                result.set(x, y, src.get(x / factor, y / factor));
        }
        return result;
    }

    PixelBufferBGRA crop(const PixelBufferBGRA& src, const Position& pos, const Extent& size)
    {
        PixelBufferBGRA result(size.x, size.y);
        for(unsigned y = 0; y < size.y; y++)
        {
            for(unsigned x = 0; x < size.x; x++)
                result.set(x, y, src.get(pos.x + x, pos.y + y));
        }
        return result;
    }

    /// Alpha blend src over dst (straight alpha)
    ColorBGRA blendOver(ColorBGRA src, ColorBGRA dst)
    {
        const unsigned sa = src.getAlpha();
        if(sa == 0xFF || dst.getAlpha() == 0)
            return src;
        if(sa == 0)
            return dst;
        const unsigned da = dst.getAlpha() * (255 - sa) / 255;
        const unsigned outA = sa + da;
        const auto mix = [&](uint8_t s, uint8_t d) { return static_cast<uint8_t>((s * sa + d * da) / outA); };
        return ColorBGRA(mix(src.getBlue(), dst.getBlue()), mix(src.getGreen(), dst.getGreen()),
                         mix(src.getRed(), dst.getRed()), static_cast<uint8_t>(outA));
    }

    /// HD version of the layers of one bitmap item: image, player color (player bitmaps only), both in the size of
    /// the visible area of the item times factor
    struct ItemLayers
    {
        PixelBufferBGRA image, player;
        /// Image extends this many HD pixels beyond the visible area of the item on each side
        int border = 0;
        /// Light map of the whole HD image (wall light), its texel (0, 0) at lightPos of image
        std::optional<PixelBufferBGRA> light;
        Position lightPos;
        /// G-buffer maps of the whole HD image, at lightPos like the light map
        std::optional<PixelBufferBGRA> height, normal, ground;
        /// Ground color of the whole HD image, at lightPos like the light map
        std::optional<PixelBufferBGRA> groundColor;
    };

    /// Load an HD image that covers the original extended by border pixels on each side and check its size. Returns
    /// false (with warning) if it cannot be used.
    bool loadChecked(const LayerSpec& spec, const std::string& path, unsigned factor, unsigned border,
                     PixelBufferBGRA& out)
    {
        try
        {
            out = loadPng(path);
        } catch(const std::exception& e)
        {
            spec.warn(e.what());
            return false;
        }
        if(out.getWidth() != (spec.width + 2 * border) * factor
           || out.getHeight() != (spec.height + 2 * border) * factor)
        {
            spec.warn(path + " must have the size of the original (plus 2 * its margin) times "
                      + std::to_string(factor));
            return false;
        }
        return true;
    }
    /// Load an HD image of the size of the image of the layer (with its border)
    bool loadChecked(const LayerSpec& spec, const std::string& path, unsigned factor, PixelBufferBGRA& out)
    {
        return loadChecked(spec, path, factor, spec.border, out);
    }

    /// Blur of one channel (separable Gaussian, edge pixels repeated)
    void blurChannel(std::vector<float>& data, unsigned w, unsigned h, float sigma)
    {
        const int radius = std::max(1, static_cast<int>(std::ceil(2.f * sigma)));
        std::vector<float> kernel(2 * radius + 1);
        float sum = 0.f;
        for(int i = -radius; i <= radius; i++)
        {
            kernel[i + radius] = std::exp(-0.5f * float(i * i) / (sigma * sigma));
            sum += kernel[i + radius];
        }
        for(float& k : kernel)
            k /= sum;
        std::vector<float> tmp(data.size());
        for(unsigned y = 0; y < h; y++)
        {
            for(unsigned x = 0; x < w; x++)
            {
                float acc = 0.f;
                for(int i = -radius; i <= radius; i++)
                    acc += kernel[i + radius]
                           * data[y * w + std::clamp(static_cast<int>(x) + i, 0, static_cast<int>(w) - 1)];
                tmp[y * w + x] = acc;
            }
        }
        for(unsigned y = 0; y < h; y++)
        {
            for(unsigned x = 0; x < w; x++)
            {
                float acc = 0.f;
                for(int i = -radius; i <= radius; i++)
                    acc +=
                      kernel[i + radius] * tmp[std::clamp(static_cast<int>(y) + i, 0, static_cast<int>(h) - 1) * w + x];
                data[y * w + x] = acc;
            }
        }
    }

    /// The mask of the player color is the one of the original, enlarged without filtering (blocks of factor x factor
    /// pixels: stepped edges, stepped shades, e.g. the cloth of a flag). Softened: shades and coverage are blurred by
    /// about half a block, the shades by the covered part only, so no dark edge appears. Level 0 keeps the mask.
    PixelBufferBGRA smoothPlayerMask(const PixelBufferBGRA& mask, unsigned factor, unsigned level)
    {
        if(level == 0 || factor < 2)
            return mask;
        const unsigned w = mask.getWidth(), h = mask.getHeight();
        std::vector<float> value(size_t(w) * h, 0.f), cover(size_t(w) * h, 0.f);
        for(unsigned i = 0; i < w * h; i++)
        {
            const ColorBGRA px = mask.get(i);
            if(px.getRed() && px.getAlpha())
            {
                value[i] = float(px.getRed());
                cover[i] = 1.f;
            }
        }
        const float sigma = float(factor) * (level == 1 ? 0.35f : 0.6f);
        blurChannel(value, w, h, sigma);
        blurChannel(cover, w, h, sigma);
        PixelBufferBGRA result(w, h);
        for(unsigned i = 0; i < w * h; i++)
        {
            if(cover[i] < 0.02f)
                continue;
            const float t = std::clamp((cover[i] - 0.15f) / 0.7f, 0.f, 1.f);
            const auto v = static_cast<uint8_t>(std::clamp(value[i] / cover[i] + 0.5f, 1.f, 255.f));
            // Round half up of a non-negative value, lround would change exact halves
            // NOLINTNEXTLINE(bugprone-incorrect-roundings)
            result.set(i, ColorBGRA(v, v, v, static_cast<uint8_t>(t * t * (3.f - 2.f * t) * 255.f + 0.5f)));
        }
        return result;
    }

    /// Player color mask (gray value 64/128/192/255 = player color shade 0-3) to the colors of the original
    PixelBufferBGRA playerMaskToColors(const PixelBufferBGRA& rawMask, unsigned factor)
    {
        const PixelBufferBGRA mask = smoothPlayerMask(rawMask, factor, state().playerSmooth);
        const libsiedler2::ArchivItem_Palette* palette = LOADER.getPaletteN("colors");
        PixelBufferBGRA result(mask.getWidth(), mask.getHeight());
        for(unsigned i = 0; i < unsigned(mask.getWidth()) * mask.getHeight(); i++)
        {
            const ColorBGRA px = mask.get(i);
            const unsigned value = px.getRed();
            if(value == 0 || px.getAlpha() == 0)
                continue;
            const float shade = std::clamp(value / 64.f - 1.f, 0.f, 3.f);
            const auto lower = static_cast<unsigned>(shade);
            const unsigned upper = std::min(lower + 1u, 3u);
            const float t = shade - lower;
            const libsiedler2::ColorRGB c0 = palette->get(128 + lower), c1 = palette->get(128 + upper);
            // Round half up of a non-negative value (see above)
            // NOLINTNEXTLINE(bugprone-incorrect-roundings)
            const auto lerp = [t](uint8_t a, uint8_t b) { return static_cast<uint8_t>(a + (b - a) * t + 0.5f); };
            const unsigned alpha = std::min(255u, value * 4) * px.getAlpha() / 255;
            result.set(i, ColorBGRA(lerp(c0.b, c1.b), lerp(c0.g, c1.g), lerp(c0.r, c1.r), alpha));
        }
        return result;
    }

    ItemLayers getItemLayers(const glBitmapItem& item, const LayerSpec* spec, unsigned factor)
    {
        const Extent hdSize(item.size.x * factor, item.size.y * factor);
        const Position hdPos(item.pos.x * static_cast<int>(factor), item.pos.y * static_cast<int>(factor));
        ItemLayers layers;
        PixelBufferBGRA hdImage;
        if(spec && loadChecked(*spec, spec->image, factor, hdImage))
        {
            // The HD image starts spec->border pixels before the original bitmap
            layers.border = static_cast<int>(spec->border * factor);
            layers.image = crop(hdImage, hdPos, Extent(hdSize.x + 2 * layers.border, hdSize.y + 2 * layers.border));
            const Extent imageSize(hdImage.getWidth(), hdImage.getHeight());
            layers.light = loadLight(*spec, imageSize);
            layers.height = loadHalfMap(*spec, spec->heightMap, "height", imageSize);
            layers.normal = loadHalfMap(*spec, spec->normalMap, "normal", imageSize);
            layers.ground = loadHalfMap(*spec, spec->groundMap, "ground mask", imageSize);
            layers.groundColor = loadHalfMap(*spec, spec->groundColorMap, "ground color", imageSize);
            layers.lightPos = Position(-hdPos.x, -hdPos.y);
        } else
            spec = nullptr;

        const libsiedler2::ArchivItem_Palette* pal5 = LOADER.getPaletteN("pal5");
        const libsiedler2::ArchivItem_Palette* colors = LOADER.getPaletteN("colors");
        if(!spec)
        {
            PixelBufferBGRA orig(item.size.x, item.size.y);
            if(item.type == glBitmapItemType::PlayerBitmap)
            {
                dynamic_cast<libsiedler2::ArchivItem_Bitmap_Player*>(item.bmp)->print(
                  orig, colors, 128, 0, 0, item.pos.x, item.pos.y, item.size.x, item.size.y, false);
            } else
            {
                dynamic_cast<libsiedler2::baseArchivItem_Bitmap*>(item.bmp)->print(
                  orig, pal5, 0, 0, item.pos.x, item.pos.y, item.size.x, item.size.y);
            }
            if(item.type == glBitmapItemType::ShadowBitmap)
            {
                // Same as glSmartBitmap::drawTo: every shadow pixel is black with alpha ORIGINAL_SHADOW_ALPHA
                for(unsigned i = 0; i < unsigned(orig.getWidth()) * orig.getHeight(); i++)
                {
                    if(orig.get(i).getAlpha())
                        orig.set(i, ColorBGRA(0, 0, 0, ORIGINAL_SHADOW_ALPHA));
                }
            }
            layers.image = upscale(orig, factor);
        }

        if(item.type == glBitmapItemType::PlayerBitmap)
        {
            PixelBufferBGRA hdPlayer;
            if(spec && !spec->player.empty() && loadChecked(*spec, spec->player, factor, hdPlayer))
                layers.player = playerMaskToColors(crop(hdPlayer, hdPos, hdSize), factor);
            else
            {
                PixelBufferBGRA orig(item.size.x, item.size.y);
                dynamic_cast<libsiedler2::ArchivItem_Bitmap_Player*>(item.bmp)->print(
                  orig, colors, 128, 0, 0, item.pos.x, item.pos.y, item.size.x, item.size.y, true);
                layers.player = upscale(orig, factor);
            }
        }
        return layers;
    }

    /// Give transparent pixels the color of an opaque neighbour, so filtering does not darken the edges
    void bleedColors(PixelBufferBGRA& buffer)
    {
        const int w = buffer.getWidth(), h = buffer.getHeight();
        for(unsigned step = 0; step < BLEED_STEPS; step++)
        {
            PixelBufferBGRA src = buffer;
            for(int y = 0; y < h; y++)
            {
                for(int x = 0; x < w; x++)
                {
                    if(src.get(x, y).getAlpha() || buffer.get(x, y).asValue())
                        continue;
                    for(const Position d : {Position(-1, 0), Position(1, 0), Position(0, -1), Position(0, 1)})
                    {
                        const Position p(x + d.x, y + d.y);
                        if(p.x < 0 || p.y < 0 || p.x >= w || p.y >= h)
                            continue;
                        ColorBGRA clr = src.get(p.x, p.y);
                        if(!clr.asValue())
                            continue;
                        clr.setAlpha(0);
                        buffer.set(x, y, clr);
                        break;
                    }
                }
            }
        }
    }

    /// Layer bound to the bitmap in the area for the variant (nullptr: none, the original)
    const LayerSpec* findLayer(const libsiedler2::ArchivItem_BitmapBase* bmp, Area area, unsigned variant)
    {
        const State& s = state();
        if(variant)
        {
            const auto& byVariant = s.byVariant[idx(area)];
            const auto it = byVariant.find({bmp, variant});
            return it != byVariant.end() ? it->second : nullptr;
        }
        const SpecMap& byBitmap = s.byBitmap[idx(area)];
        const auto it = byBitmap.find(bmp);
        return it != byBitmap.end() ? it->second : nullptr;
    }

    unsigned numVariants(const glSmartBitmap& bmp, Area area)
    {
        const auto& maxVariant = state().maxVariant[idx(area)];
        unsigned result = 1;
        if(maxVariant.empty())
            return result;
        for(const glBitmapItem& item : bmp.getItems())
        {
            const auto it = maxVariant.find(item.bmp);
            if(it != maxVariant.end())
                result = std::max(result, it->second + 1);
        }
        return result;
    }

    unsigned numVariants(const libsiedler2::ArchivItem_BitmapBase& bmp, Area area)
    {
        const auto& maxVariant = state().maxVariant[idx(area)];
        const auto it = maxVariant.find(&bmp);
        return it != maxVariant.end() ? it->second + 1 : 1;
    }

    /// Variant to draw a graphic in now (VariantScope, NodeVariantScope, switch), 0 also if it has no other
    template<typename T>
    unsigned drawnVariant(const T& bmp, Area area)
    {
        const State& s = state();
        if(!s.variantsShown)
            return 0;
        if(s.currentVariant || !s.variantNode || s.maxVariant[idx(area)].empty())
            return s.currentVariant;
        return chooseVariant(*s.variantNode, numVariants(bmp, area));
    }

    /// True if a layer of the sprite has an entry of the variant in the area
    bool hasVariant(const glSmartBitmap& bmp, Area area, unsigned variant)
    {
        return std::any_of(bmp.getItems().begin(), bmp.getItems().end(), [area, variant](const glBitmapItem& item) {
            return findLayer(item.bmp, area, variant) != nullptr;
        });
    }
    bool hasVariant(const libsiedler2::ArchivItem_BitmapBase& bmp, Area area, unsigned variant)
    {
        return findLayer(&bmp, area, variant) != nullptr;
    }

    unsigned numInBetween(const glSmartBitmap& bmp, Area area)
    {
        const auto& maxInBetween = state().maxInBetween[idx(area)];
        unsigned result = 1;
        if(maxInBetween.empty())
            return result;
        for(const glBitmapItem& item : bmp.getItems())
        {
            const auto it = maxInBetween.find(item.bmp);
            if(it != maxInBetween.end())
                result = std::max(result, it->second + 1);
        }
        return result;
    }

    /// Variant slot to draw a graphic in now: the in-between image of the InBetweenScope of the variant drawn
    /// (drawnVariant) if the graphic has it, else that variant
    template<typename T>
    unsigned drawnSlot(const T& bmp, Area area)
    {
        const unsigned variant = drawnVariant(bmp, area);
        const State& s = state();
        if(!s.currentInBetween || s.maxInBetween[idx(area)].empty())
            return variant;
        const unsigned slot = variantSlot(variant, s.currentInBetween);
        return hasVariant(bmp, area, slot) ? slot : variant;
    }

    /// Ground patch of a sprite in HD (the layer of an image with the field "bodenfleck"): the patch, the image of that
    /// layer without it (empty: nothing), and the place of the bitmap of the layer in the sprite
    struct SpritePatch
    {
        const glBitmapItem* item = nullptr;
        PixelBufferBGRA patch, body;
        /// Pixel (0, 0) of the bitmap of the layer in the sprite (in pixels of the original)
        Position bitmapPos;
        unsigned border = 0;
    };

    /// The ground patch of a sprite without player color: the first image layer with a patch whose images can be used
    std::optional<SpritePatch> loadSpritePatch(const glSmartBitmap& bmp, Area area, unsigned variant, unsigned factor)
    {
        if(bmp.isPlayer())
            return std::nullopt;
        for(const glBitmapItem& item : bmp.getItems())
        {
            const LayerSpec* spec = findLayer(item.bmp, area, variant);
            if(item.type == glBitmapItemType::ShadowBitmap || !spec || spec->patch.empty() || spec->factor != factor)
                continue;
            SpritePatch result;
            if(!loadChecked(*spec, spec->patch, factor, spec->patchBorder, result.patch)
               || (!spec->patchBody.empty() && !loadChecked(*spec, spec->patchBody, factor, result.body)))
                return std::nullopt;
            result.item = &item;
            result.bitmapPos = bmp.getOrigin() - item.origin - item.pos;
            result.border = spec->patchBorder;
            return result;
        }
        return std::nullopt;
    }

    /// Margin a sprite of size needs so that the ground patch (around a bitmap of the size of the original) lies within
    /// its texture
    unsigned getPatchMargin(const SpritePatch& patch, const Extent& size)
    {
        const auto border = static_cast<int>(patch.border);
        const Position& pos = patch.bitmapPos;
        const Position end = pos + Position(patch.item->bmp->getWidth(), patch.item->bmp->getHeight());
        return static_cast<unsigned>(
          std::max({border - pos.x, border - pos.y, end.x + border - static_cast<int>(size.x),
                    end.y + border - static_cast<int>(size.y), 0}));
    }

    /// Draws an image layer into the buffer of a sprite as glSmartBitmap::drawTo does: a shadow only where nothing is
    /// drawn yet in covered, with the alpha of the original shadows
    void putLayer(PixelBufferBGRA& buffer, const PixelBufferBGRA& image, const Position& offset, const bool isShadow,
                  const PixelBufferBGRA& covered)
    {
        for(unsigned y = 0; y < image.getHeight(); y++)
        {
            for(unsigned x = 0; x < image.getWidth(); x++)
            {
                const ColorBGRA src = image.get(x, y);
                if(!src.getAlpha())
                    continue;
                const unsigned bx = offset.x + x, by = offset.y + y;
                if(isShadow)
                {
                    if(!covered.get(bx, by).getAlpha())
                        buffer.set(bx, by, ColorBGRA(0, 0, 0, getShadowAlpha(src.getAlpha())));
                } else
                    buffer.set(bx, by, blendOver(src, buffer.get(bx, by)));
            }
        }
    }

    std::optional<Texture> createTexture(const glSmartBitmap& bmp, Area area, unsigned variant)
    {
        unsigned factor = 0, margin = 0;
        for(const glBitmapItem& item : bmp.getItems())
        {
            if(const LayerSpec* spec = findLayer(item.bmp, area, variant))
            {
                factor = std::max(factor, spec->factor);
                margin = std::max(margin, spec->border);
            }
        }
        if(!factor)
            return std::nullopt;
        std::optional<SpritePatch> patch = loadSpritePatch(bmp, area, variant, factor);
        if(patch)
            margin = std::max(margin, getPatchMargin(*patch, bmp.getSize()));

        // HD area of the original sprite, and of the whole texture region including the margin for soft edges
        const Extent size(bmp.getSize().x * factor, bmp.getSize().y * factor);
        const unsigned hdMargin = margin * factor;
        const Extent regionSize(size.x + 2 * hdMargin, size.y + 2 * hdMargin);
        const Position origin = bmp.getOrigin();
        const bool hasPlayer = bmp.isPlayer();
        const unsigned playerX = regionSize.x + PLAYER_GAP;
        const Extent reqSize(hasPlayer ? playerX + regionSize.x : regionSize.x, regionSize.y);
        const Extent bufSize = VIDEODRIVER.calcPreferredTextureSize(reqSize);
        PixelBufferBGRA buffer(bufSize.x, bufSize.y);
        HalfMap light = makeLightMap(bufSize);
        GeometryMaps geometry(bufSize);
        HalfMap groundColor = makeGroundColorMap(bufSize);
        std::optional<PointF> attachmentOffset;
        // The same composition with the body of the layer with the ground patch in place of its image
        std::optional<PixelBufferBGRA> patchBody;
        if(patch)
            patchBody.emplace(bufSize.x, bufSize.y);

        // Same composition as glSmartBitmap::drawTo, in HD
        for(const glBitmapItem& item : bmp.getItems())
        {
            if(item.size.x == 0 || item.size.y == 0)
                continue;
            const LayerSpec* spec = findLayer(item.bmp, area, variant);
            if(spec && spec->factor != factor)
            {
                spec->warn("factor differs from the other layers of the sprite");
                spec = nullptr;
            }
            const ItemLayers layers = getItemLayers(item, spec, factor);
            const Position offset(
              (origin.x - item.origin.x) * static_cast<int>(factor) + static_cast<int>(hdMargin) - layers.border,
              (origin.y - item.origin.y) * static_cast<int>(factor) + static_cast<int>(hdMargin) - layers.border);
            if(layers.light)
                light.put(*layers.light, offset + layers.lightPos);
            if(item.type != glBitmapItemType::ShadowBitmap)
            {
                if(spec && spec->attachmentOffset)
                    attachmentOffset = spec->attachmentOffset;
                geometry.put(layers.height, layers.normal, layers.ground, offset + layers.lightPos);
                if(layers.groundColor)
                    groundColor.put(*layers.groundColor, offset + layers.lightPos);
            }
            const bool isShadow = item.type == glBitmapItemType::ShadowBitmap;
            // A shadow falls on the body only where it falls on the whole sprite, not where the ground patch was cut
            // out
            if(patchBody)
            {
                if(&item != patch->item)
                    putLayer(*patchBody, layers.image, offset, isShadow, buffer);
                else if(patch->body.getWidth())
                    putLayer(*patchBody,
                             crop(patch->body, item.pos * static_cast<int>(factor),
                                  Extent(layers.image.getWidth(), layers.image.getHeight())),
                             offset, isShadow, buffer);
            }
            putLayer(buffer, layers.image, offset, isShadow, buffer);
            // A later image covers the player color of the earlier ones
            if(hasPlayer && !isShadow)
            {
                for(unsigned y = 0; y < layers.image.getHeight(); y++)
                {
                    for(unsigned x = 0; x < layers.image.getWidth(); x++)
                    {
                        if(layers.image.get(x, y).getAlpha())
                            buffer.set(offset.x + x + playerX, offset.y + y, ColorBGRA());
                    }
                }
            }
            if(item.type == glBitmapItemType::PlayerBitmap)
            {
                for(unsigned y = 0; y < layers.player.getHeight(); y++)
                {
                    for(unsigned x = 0; x < layers.player.getWidth(); x++)
                    {
                        const ColorBGRA src = layers.player.get(x, y);
                        if(!src.getAlpha())
                            continue;
                        const unsigned bx = offset.x + layers.border + x + playerX, by = offset.y + layers.border + y;
                        buffer.set(bx, by, blendOver(src, buffer.get(bx, by)));
                    }
                }
            }
        }
        bleedColors(buffer);

        Texture result;
        result.texture = uploadTexture(buffer);
        if(!result.texture)
            return std::nullopt;
        if(light.used)
            result.lightTexture = light.upload(bufSize, result.lightScale);
        geometry.upload(bufSize, result);
        if(groundColor.used)
            uploadGroundColor(buffer, groundColor, result);
        result.attachmentOffset = attachmentOffset;
        if(patch)
        {
            // The patch around the bitmap of its layer, in the layout of the texture
            PixelBufferBGRA patchBuffer(bufSize.x, bufSize.y);
            const Position patchPos =
              (patch->bitmapPos - Position::all(static_cast<int>(patch->border))) * static_cast<int>(factor)
              + Position::all(static_cast<int>(hdMargin));
            for(unsigned y = 0; y < patch->patch.getHeight(); y++)
            {
                for(unsigned x = 0; x < patch->patch.getWidth(); x++)
                    patchBuffer.set(patchPos.x + x, patchPos.y + y, patch->patch.get(x, y));
            }
            bleedColors(patchBuffer);
            bleedColors(*patchBody);
            result.patch.texture = uploadTexture(patchBuffer);
            result.patch.core = uploadTexture(makeGroundPatchCore(patchBuffer, factor));
            result.patch.cover = uploadTexture(makeGroundPatchCover(patchBuffer, factor));
            result.patch.body = uploadTexture(*patchBody);
        }

        // Layout as in glSmartBitmap::generateTexture:
        //  0--3  4--7
        //  |  |  |  |
        //  1--2  5--6
        // 0-3 cover the original sprite (without margin), 4-7 the whole player color region (drawRect extends the
        // vertices by the margin, see extendToMargin)
        auto& tc = result.texCoords;
        const PointF texSize(bufSize);
        tc[0] = PointF::all(static_cast<float>(hdMargin)) / texSize;
        tc[2] = (PointF(size) + PointF::all(static_cast<float>(hdMargin))) / texSize;
        tc[1] = PointF(tc[0].x, tc[2].y);
        tc[3] = PointF(tc[2].x, tc[0].y);
        result.margin = static_cast<int>(margin);
        if(hasPlayer)
        {
            tc[4] = PointF(playerX / texSize.x, 0);
            tc[6] = PointF((playerX + regionSize.x) / texSize.x, regionSize.y / texSize.y);
            tc[5] = PointF(tc[4].x, tc[6].y);
            tc[7] = PointF(tc[6].x, tc[4].y);
        }
        return result;
    }
    /// Shadow drawn on its own (glArchivItem_Bitmap with BobType::BitmapShadow): the original texture is opaque and
    /// gets its strength from the color of the draw call (COLOR_SHADOW, alpha 0x40). The HD shadow has alpha 0x40 at
    /// full strength (as in glSmartBitmap), so its alpha is scaled by 4 here. The soft edges beyond the original
    /// (rand) stay in the texture, see DirectTexture::margin.
    std::optional<DirectTexture> createDirectShadow(const LayerSpec& spec, const PixelBufferBGRA& hdImage)
    {
        const unsigned factor = spec.factor;
        const Extent size(hdImage.getWidth(), hdImage.getHeight());
        const Extent texSize = VIDEODRIVER.calcPreferredTextureSize(size);
        PixelBufferBGRA buffer(texSize.x, texSize.y);
        for(unsigned y = 0; y < size.y; y++)
        {
            for(unsigned x = 0; x < size.x; x++)
            {
                const unsigned alpha = std::min(255u, hdImage.get(x, y).getAlpha() * 4u);
                if(alpha)
                    buffer.set(x, y, ColorBGRA(0, 0, 0, static_cast<uint8_t>(alpha)));
            }
        }
        DirectTexture result;
        result.texture = uploadTexture(buffer);
        if(!result.texture)
            return std::nullopt;
        result.texSize = PointF(buffer.getWidth(), buffer.getHeight()) / static_cast<float>(factor);
        result.margin = static_cast<int>(spec.border);
        result.flatShadow = spec.flatShadow;
        return result;
    }

    /// The ground patch of a direct texture whose buffer holds the image (size: its size in HD pixels) in the layout
    /// of that buffer. Without one if an image of it cannot be used.
    GroundPatch createDirectPatch(const LayerSpec& spec, const PixelBufferBGRA& buffer, const Extent& size)
    {
        GroundPatch result;
        if(spec.patch.empty())
            return result;
        // A patch wider than the image is drawn by the sprite of a building only (the building drawn as a single
        // bitmap, as in a window, has none)
        if(spec.patchBorder != spec.border)
            return result;
        const unsigned factor = spec.factor;
        PixelBufferBGRA hdPatch, hdBody;
        if(!loadChecked(spec, spec.patch, factor, hdPatch)
           || (!spec.patchBody.empty() && !loadChecked(spec, spec.patchBody, factor, hdBody)))
            return result;
        const auto border = static_cast<int>(spec.border * factor);
        // The image in place of the one of the buffer (the part of the player color stays)
        const auto inLayout = [border, &size](const PixelBufferBGRA& hdImage, PixelBufferBGRA out) {
            const PixelBufferBGRA image = crop(hdImage, Position(border, border), size);
            for(unsigned y = 0; y < size.y; y++)
            {
                for(unsigned x = 0; x < size.x; x++)
                    out.set(x, y, image.get(x, y));
            }
            bleedColors(out);
            return out;
        };
        const PixelBufferBGRA patch = inLayout(hdPatch, PixelBufferBGRA(buffer.getWidth(), buffer.getHeight()));
        result.texture = uploadTexture(patch);
        result.core = uploadTexture(makeGroundPatchCore(patch, factor));
        result.cover = uploadTexture(makeGroundPatchCover(patch, factor));
        if(!spec.patchBody.empty())
            result.body = uploadTexture(inLayout(hdBody, buffer));
        return result;
    }

    std::optional<DirectTexture> createDirectTexture(const libsiedler2::ArchivItem_BitmapBase& bmp,
                                                     const LayerSpec& spec)
    {
        const unsigned factor = spec.factor;
        PixelBufferBGRA hdImage;
        if(!loadChecked(spec, spec.image, factor, hdImage))
            return std::nullopt;
        if(bmp.getBobType() == libsiedler2::BobType::BitmapShadow)
            return createDirectShadow(spec, hdImage);
        const int border = static_cast<int>(spec.border * factor);
        const Extent size(spec.width * factor, spec.height * factor);
        const PixelBufferBGRA image = crop(hdImage, Position(border, border), size);

        const bool isPlayer = bmp.getBobType() == libsiedler2::BobType::BitmapPlayer;
        // Like the original texture: player color part in the right half
        const Extent partSize = VIDEODRIVER.calcPreferredTextureSize(Extent(size.x + PLAYER_GAP, size.y));
        PixelBufferBGRA buffer(isPlayer ? 2 * partSize.x : partSize.x, partSize.y);
        for(unsigned y = 0; y < size.y; y++)
        {
            for(unsigned x = 0; x < size.x; x++)
                buffer.set(x, y, image.get(x, y));
        }
        if(isPlayer)
        {
            const auto& playerBmp = dynamic_cast<const libsiedler2::ArchivItem_Bitmap_Player&>(bmp);
            PixelBufferBGRA player, hdPlayer;
            if(!spec.player.empty() && loadChecked(spec, spec.player, factor, hdPlayer))
                player = playerMaskToColors(crop(hdPlayer, Position(border, border), size), factor);
            else
            {
                PixelBufferBGRA orig(spec.width, spec.height);
                playerBmp.print(orig, LOADER.getPaletteN("colors"), 128, 0, 0, 0, 0, 0, 0, true);
                player = upscale(orig, factor);
            }
            for(unsigned y = 0; y < size.y; y++)
            {
                for(unsigned x = 0; x < size.x; x++)
                    buffer.set(partSize.x + x, y, player.get(x, y));
            }
        }
        bleedColors(buffer);

        DirectTexture result;
        result.texture = uploadTexture(buffer);
        if(!result.texture)
            return std::nullopt;
        const Extent imageSize(hdImage.getWidth(), hdImage.getHeight());
        const Extent bufSize(buffer.getWidth(), buffer.getHeight());
        if(const auto map = loadLight(spec, imageSize))
        {
            HalfMap light = makeLightMap(bufSize);
            light.put(*map, Position(-border, -border));
            result.lightTexture = light.upload(bufSize, result.lightScale);
        }
        GeometryMaps geometry(bufSize);
        geometry.put(loadHalfMap(spec, spec.heightMap, "height", imageSize),
                     loadHalfMap(spec, spec.normalMap, "normal", imageSize),
                     loadHalfMap(spec, spec.groundMap, "ground mask", imageSize), Position(-border, -border));
        geometry.upload(bufSize, result);
        result.patch = createDirectPatch(spec, buffer, size);
        result.texSize = PointF(buffer.getWidth(), buffer.getHeight()) / static_cast<float>(factor);
        result.flatShadow = spec.flatShadow;
        result.bodyOffsets = spec.bodyOffsets;
        return result;
    }
    /// Item at index of the archive the indices of the entries refer to. A BOB file (carrier.bob, jobs.bob, boat.bob)
    /// is loaded as a single ArchivItem_Bob: its bodies and overlays are the items of that one, as returned by getBody
    /// and getOverlay
    const libsiedler2::ArchivItem* getBitmapItem(const libsiedler2::Archiv& archive, const unsigned index)
    {
        if(archive.size() == 1)
        {
            if(const auto* bob = dynamic_cast<const libsiedler2::ArchivItem_Bob*>(archive[0]))
                return bob->get(index);
        }
        return archive.get(index);
    }

    /// Map the layer to the bitmap of the archive if it matches
    void resolveSpec(LayerSpec& spec, const libsiedler2::Archiv& archive)
    {
        const auto* bmp = dynamic_cast<const libsiedler2::ArchivItem_BitmapBase*>(getBitmapItem(archive, spec.index));
        if(!bmp)
        {
            spec.warn("no bitmap at this index");
            return;
        }
        if(spec.isShadow && spec.owner >= 0 && !state().specs[spec.owner].bitmap)
        {
            spec.warn("the building of this entry is not the one in the archive");
            return;
        }
        if(bmp->getWidth() != spec.width || bmp->getHeight() != spec.height || bmp->getNx() != spec.nx
           || bmp->getNy() != spec.ny)
        {
            spec.warn("size or origin differ from the original");
            return;
        }
        if(!spec.contentMd5.empty() && getContentMd5(*bmp) != spec.contentMd5)
        {
            spec.warn("pixels differ from the original");
            return;
        }
        spec.bitmap = bmp;
    }

    /// Let the matching layers replace their bitmaps: those for every landscape, then those for the landscape of the
    /// map, which take the place of the others at the same graphic
    void bindSpecs()
    {
        State& s = state();
        for(SpecMap& byBitmap : s.byBitmap)
            byBitmap.clear();
        for(auto& byVariant : s.byVariant)
            byVariant.clear();
        for(auto& maxVariant : s.maxVariant)
            maxVariant.clear();
        for(auto& maxInBetween : s.maxInBetween)
            maxInBetween.clear();
        const auto bind = [&s](const LayerSpec& spec) {
            const unsigned area = idx(spec.area);
            const unsigned slot = variantSlot(spec.variant, spec.inBetween);
            if(!slot)
            {
                s.byBitmap[area][spec.bitmap] = &spec;
                return;
            }
            s.byVariant[area][{spec.bitmap, slot}] = &spec;
            if(spec.inBetween)
            {
                unsigned& maxInBetween = s.maxInBetween[area][spec.bitmap];
                maxInBetween = std::max(maxInBetween, spec.inBetween);
                return;
            }
            unsigned& maxVariant = s.maxVariant[area][spec.bitmap];
            maxVariant = std::max(maxVariant, spec.variant);
        };
        for(const LayerSpec& spec : s.specs)
        {
            if(spec.bitmap && spec.landscape.empty())
                bind(spec);
        }
        if(s.landscape.empty())
            return;
        for(const LayerSpec& spec : s.specs)
        {
            if(spec.bitmap && spec.landscape == s.landscape)
                bind(spec);
        }
    }

    bool isNationArchive(std::string_view archive)
    {
        if(archive.compare(0, WINTER_ARCHIVE_PREFIX.size(), WINTER_ARCHIVE_PREFIX) == 0)
            archive.remove_prefix(WINTER_ARCHIVE_PREFIX.size());
        return helpers::containsIf(NationNames, [archive](const char* nationName) {
            const std::string prefix = s25util::toLower(std::string(nationName, 0, NATION_ARCHIVE_NAME_LENGTH));
            return archive == prefix + std::string(NATION_ARCHIVE_SUFFIX);
        });
    }

    /// Graphics that come from the same package when several are loaded: a building with its shadow, construction site
    /// and door, else a single graphic with all its variants and landscapes
    using Unit = std::pair<std::string, unsigned>;
    Unit getUnit(const std::string& archive, const unsigned index) { return {archive, getFirstOfUnit(archive, index)}; }

    struct PackageHead
    {
        /// Head field "licht_bereich"
        float lightRange = DEFAULT_LIGHT_RANGE;
        /// True if an entry taken from the package has a light map
        bool hasLightMaps = false;
        unsigned numTaken = 0, numLeftOut = 0;
    };

    /// Append the layers of the package in the folder to specs, without the entries of a unit in takenUnits, then add
    /// the units of the package to takenUnits. Throws if the description is invalid.
    PackageHead readPackage(const boost::filesystem::path& dirPath, std::set<Unit>& takenUnits,
                            std::vector<LayerSpec>& specs)
    {
        boost::property_tree::ptree tree;
        boost::property_tree::read_json((dirPath / DESCRIPTION_FILE).string(), tree);
        if(tree.get<int>("version") != 1)
            throw std::runtime_error("unsupported version");
        PackageHead head;
        // Wall light: range of the light maps, a broken value keeps the default (the maps stay usable)
        if(const auto range = tree.get_optional<std::string>("licht_bereich"))
            head.lightRange = parseLightRange(*range);
        std::set<Unit> units;
        // (a package may bring only other data, e.g. ground textures)
        const boost::property_tree::ptree noEntries;
        for(const auto& child : std::as_const(tree).get_child("eintraege", noEntries))
        {
            const boost::property_tree::ptree& entry = child.second;
            LayerSpec spec = readLayer(entry, dirPath, "ebenen.bild");
            spec.factor = entry.get<unsigned>("faktor");
            if(spec.factor == 0 || spec.factor > 16)
                throw std::runtime_error("'faktor' must be in [1, 16]");
            // Optional, packages without it are for the world
            const auto area = parseAreaName(entry.get<std::string>("bereich", getAreaName(Area::World)));
            if(!area)
                throw std::runtime_error("'bereich' must be 'welt' or 'ui'");
            spec.area = *area;
            if(const auto landscape = entry.get_optional<std::string>("landschaft"))
            {
                if(!helpers::containsIf(LANDSCAPE_NAMES,
                                        [&landscape](const auto& names) { return names.second == *landscape; }))
                    throw std::runtime_error("'landschaft' must be 'gruen', 'oed' or 'winter'");
                spec.landscape = *landscape;
            }
            if(entry.get_child_optional("variante"))
            {
                // (without a default: a value that is no whole number is an error, not variant 0)
                const int variant = entry.get<int>("variante");
                if(variant < 0 || static_cast<unsigned>(variant) > MAX_VARIANT)
                    throw std::runtime_error("'variante' must be in [0, " + std::to_string(MAX_VARIANT) + "]");
                spec.variant = static_cast<unsigned>(variant);
            }
            if(entry.get_child_optional("zwischen"))
            {
                const int inBetween = entry.get<int>("zwischen");
                if(inBetween < 0 || inBetween > static_cast<int>(MAX_IN_BETWEEN))
                    throw std::runtime_error("'zwischen' must be in [0, " + std::to_string(MAX_IN_BETWEEN) + "]");
                spec.inBetween = static_cast<unsigned>(inBetween);
            }
            if(const auto contentMd5 = entry.get_optional<std::string>("inhalt_md5"))
            {
                if(!isContentMd5(*contentMd5))
                    throw std::runtime_error("'inhalt_md5' must be 32 lower case hexadecimal digits");
                spec.contentMd5 = *contentMd5;
            }
            if(const auto player = entry.get_optional<std::string>("ebenen.spieler"))
                spec.player = (dirPath / *player).string();
            // Wall light and G-buffer (optional, independent of each other): on the top level of the entry
            const auto readPath = [&entry, &dirPath](const char* field, std::string& path) {
                if(const auto file = entry.get_optional<std::string>(field))
                    path = (dirPath / *file).string();
            };
            readPath("licht", spec.light);
            readPath("hoehe", spec.heightMap);
            readPath("normale", spec.normalMap);
            readPath("bodenmaske", spec.groundMap);
            readPath("bodenfarbe", spec.groundColorMap);
            readPath("bodenfleck", spec.patch);
            readPath("koerper", spec.patchBody);
            spec.patchBorder = entry.get<unsigned>("bodenfleck_rand", spec.border);
            if(spec.patchBorder > MAX_BORDER)
                throw std::runtime_error("'bodenfleck_rand' must be at most " + std::to_string(MAX_BORDER));
            spec.flatShadow = entry.get<bool>("schatten_flach", false);
            if(const auto offset = entry.get_child_optional("aufsatz_versatz"))
                spec.attachmentOffset = readAttachmentOffset(*offset, "aufsatz_versatz");
            if(const auto offsets = entry.get_child_optional("aufsatz_versatz_je_koerper"))
                spec.bodyOffsets = readBodyOffsets(*offsets);
            std::optional<LayerSpec> shadow;
            if(const auto shadowNode = entry.get_child_optional("schatten"))
            {
                shadow = readLayer(*shadowNode, dirPath, "bild");
                shadow->factor = spec.factor;
                shadow->area = spec.area;
                shadow->landscape = spec.landscape;
                shadow->variant = spec.variant;
                shadow->inBetween = spec.inBetween;
                shadow->isShadow = true;
                shadow->flatShadow = spec.flatShadow;
            }
            const Unit unit = getUnit(spec.archive, spec.index);
            units.insert(unit);
            if(helpers::contains(takenUnits, unit))
            {
                head.numLeftOut++;
                continue;
            }
            head.numTaken++;
            head.hasLightMaps |= !spec.light.empty();
            // The building layer first: the shadow is resolved after it (owner)
            specs.push_back(std::move(spec));
            if(shadow)
            {
                shadow->owner = static_cast<int>(specs.size()) - 1;
                specs.push_back(std::move(*shadow));
            }
        }
        takenUnits.merge(units);
        return head;
    }

    /// Number of the layers with the file
    unsigned countWith(const std::vector<LayerSpec>& specs, std::string LayerSpec::*file)
    {
        return static_cast<unsigned>(
          helpers::countIf(specs, [file](const LayerSpec& spec) { return !(spec.*file).empty(); }));
    }

    /// Work of making the texture of a layer, for the progress of a loading: thousands of pixels of its HD image.
    /// Reading and uploading take about that long, an image of 2000x2000 pixels as long as hundreds of small ones.
    unsigned getWorkUnits(const LayerSpec& spec)
    {
        const uint64_t width = (static_cast<uint64_t>(spec.width) + 2u * spec.border) * spec.factor;
        const uint64_t height = (static_cast<uint64_t>(spec.height) + 2u * spec.border) * spec.factor;
        return std::max(1u, static_cast<unsigned>((width * height + 999) / 1000));
    }

    /// Work of making the textures of a sprite in the world: its layers in each variant and in-between image
    unsigned getWorkUnits(const glSmartBitmap& sprite)
    {
        unsigned units = 0;
        for(unsigned variant = 0; variant < numVariants(sprite, Area::World); variant++)
        {
            for(unsigned inBetween = 0; inBetween < numInBetween(sprite, Area::World); inBetween++)
            {
                for(const glBitmapItem& item : sprite.getItems())
                {
                    if(const LayerSpec* spec = findLayer(item.bmp, Area::World, variantSlot(variant, inBetween)))
                        units += getWorkUnits(*spec);
                }
            }
        }
        return std::max(units, 1u);
    }
} // namespace

const char* getAreaName(Area area)
{
    return area == Area::World ? "welt" : "ui";
}

std::optional<Area> parseAreaName(const std::string& name)
{
    for(const Area area : {Area::World, Area::Ui})
    {
        if(name == getAreaName(area))
            return area;
    }
    return std::nullopt;
}

bool load(const std::string& dir)
{
    return load(std::vector<std::string>{dir});
}

bool load(const std::vector<std::string>& dirs)
{
    RTTR_Assert(!dirs.empty());
    if(!isPngSupported())
    {
        LOG.write("HD assets: this build cannot load PNG files (RTTR_HD_ASSETS is off)\n");
        return false;
    }
    std::vector<LayerSpec> specs;
    std::set<Unit> takenUnits;
    std::vector<std::pair<std::string, PackageHead>> heads;
    for(const std::string& dir : dirs)
    {
        const std::string descPath = (boost::filesystem::path(dir) / DESCRIPTION_FILE).string();
        try
        {
            heads.emplace_back(descPath, readPackage(dir, takenUnits, specs));
        } catch(const std::exception& e)
        {
            LOG.write("HD assets: cannot load %1%: %2%\n") % descPath % e.what();
            return false;
        }
    }
    // The light maps are drawn with the range of the first package with light maps, else of the first package
    const auto itLightMaps = helpers::findIf(heads, [](const auto& head) { return head.second.hasLightMaps; });
    const float lightRange = (itLightMaps == heads.end() ? heads.front() : *itLightMaps).second.lightRange;
    unload();
    State& s = state();
    s.specs = std::move(specs);
    s.numEntries =
      static_cast<unsigned>(helpers::countIf(s.specs, [](const LayerSpec& spec) { return !spec.isShadow; }));
    s.numLightMaps = countWith(s.specs, &LayerSpec::light);
    s.numHeightMaps = countWith(s.specs, &LayerSpec::heightMap);
    s.numNormalMaps = countWith(s.specs, &LayerSpec::normalMap);
    s.numGroundMasks = countWith(s.specs, &LayerSpec::groundMap);
    s.numGroundColors = countWith(s.specs, &LayerSpec::groundColorMap);
    s.numGroundPatches = countWith(s.specs, &LayerSpec::patch);
    s.lightRange = lightRange;
    s.loaded = true;
    s.dirs = dirs;
    s.shown = true;
    // Archives loaded before the package (menus, or the previous game)
    for(LayerSpec& spec : s.specs)
    {
        try
        {
            spec.resId = ResourceId::make(spec.archive);
        } catch(const std::exception&)
        {
            spec.warn("invalid archive name");
            continue;
        }
        if(const libsiedler2::Archiv* archive = LOADER.findArchive(*spec.resId))
            resolveSpec(spec, *archive);
    }
    bindSpecs();
    for(const auto& [descPath, head] : heads)
    {
        LOG.write("HD assets: %1% entries from %2%, the HD key switches HD on and off\n") % head.numTaken % descPath;
        if(head.numLeftOut)
            LOG.write("HD assets: %1% entries of %2% left out, a package before it has their graphics\n")
              % head.numLeftOut % descPath;
        if(head.hasLightMaps && head.lightRange != lightRange)
            LOG.write("HD assets: the light maps of %1% are drawn with the range %2% instead of %3%\n") % descPath
              % lightRange % head.lightRange;
    }
    return true;
}

unsigned getFirstOfUnit(const std::string& archive, const unsigned index)
{
    if(index >= BUILDING_GRAPHICS_START && index < BUILDING_GRAPHICS_END && isNationArchive(archive))
        return index - ((index - BUILDING_GRAPHICS_START) % GRAPHICS_PER_BUILDING);
    return index;
}

void unload()
{
    State& s = state();
    deleteTextures();
    for(SpecMap& byBitmap : s.byBitmap)
        byBitmap.clear();
    for(auto& byVariant : s.byVariant)
        byVariant.clear();
    for(auto& maxVariant : s.maxVariant)
        maxVariant.clear();
    for(auto& maxInBetween : s.maxInBetween)
        maxInBetween.clear();
    s.specs.clear();
    s.numEntries = 0;
    s.numLightMaps = 0;
    s.numHeightMaps = s.numNormalMaps = s.numGroundMasks = s.numGroundColors = s.numGroundPatches = 0;
    s.geometryBytes = 0;
    s.lightRange = DEFAULT_LIGHT_RANGE;
    s.loaded = s.shown = false;
    s.dirs.clear();
    s.bodyMd5s.clear();
}

bool isLoaded()
{
    return state().loaded;
}

const std::vector<std::string>& getDirs()
{
    return state().dirs;
}

bool isShown()
{
    return state().shown && !state().heldBack;
}

void setShown(bool shown)
{
    state().shown = shown && state().loaded;
}

bool isSwitchedOn()
{
    return state().shown;
}

void setHeldBack(bool heldBack)
{
    state().heldBack = heldBack;
}

unsigned getPlayerSmooth()
{
    return state().playerSmooth;
}

void setPlayerSmooth(unsigned level)
{
    level = std::min(level, 2u);
    if(level == state().playerSmooth)
        return;
    state().playerSmooth = level;
    // The textures made so far have the old mask: they are made again on first use
    if(state().loaded)
        releaseGl(true);
}

bool toggle()
{
    if(!state().loaded)
        return false;
    setShown(!state().shown);
    return true;
}

bool isAreaEnabled(Area area)
{
    return state().areaEnabled[idx(area)];
}

void setAreaEnabled(Area area, bool enabled)
{
    state().areaEnabled[idx(area)] = enabled;
}

bool isActive()
{
    const State& s = state();
    return s.shown && !s.heldBack && s.areaEnabled[idx(s.currentArea)];
}

float getLightRange()
{
    return state().lightRange;
}

unsigned getNumLightMaps()
{
    return state().numLightMaps;
}

unsigned getNumHeightMaps()
{
    return state().numHeightMaps;
}

unsigned getNumNormalMaps()
{
    return state().numNormalMaps;
}

unsigned getNumGroundMasks()
{
    return state().numGroundMasks;
}

unsigned getNumGroundColors()
{
    return state().numGroundColors;
}

GroundColorTexel getGroundColorTexel(uint8_t alpha, uint8_t share, uint8_t shading)
{
    const float a = alpha / 255.f, w = share / 255.f, k = static_cast<float>(shading) / GROUND_SHADING_NEUTRAL;
    // The body keeps its parts that are not ground: alpha a * (1 - w)
    const float bodyAlpha = a * (1.f - w);
    // Ground under it times f, then the body over it: ground * f * (1 - bodyAlpha) must be the ground the original
    // let through (1 - a) plus the shaded ground color where it is ground (a * w * k)
    const float rest = 1.f - bodyAlpha;
    const float f = rest > 1.f / 255.f ? ((a * w * k) + 1.f - a) / rest : 1.f;
    const auto shade = static_cast<uint8_t>(std::min(std::lround(f * GROUND_SHADING_NEUTRAL), 255L));
    return GroundColorTexel{static_cast<uint8_t>(std::lround(bodyAlpha * 255.f)), shade};
}

namespace {
    /// Share of the neighbourhood of each texel of a patch covered by it (GROUND_PATCH_RIM)
    std::vector<float> getGroundPatchCover(const PixelBufferBGRA& patch, const unsigned factor)
    {
        const unsigned w = patch.getWidth(), h = patch.getHeight();
        std::vector<float> cover(static_cast<size_t>(w) * h);
        for(uint32_t i = 0; i < cover.size(); i++)
            cover[i] = patch.get(i).getAlpha() / 255.f;
        // (a Gaussian of half the rim reaches about the rim)
        blurChannel(cover, w, h, GROUND_PATCH_RIM * static_cast<float>(factor) / 2.f);
        return cover;
    }
} // namespace

PixelBufferBGRA makeGroundPatchCover(const PixelBufferBGRA& patch, const unsigned factor)
{
    const std::vector<float> cover = getGroundPatchCover(patch, factor);
    PixelBufferBGRA result(patch.getWidth(), patch.getHeight());
    for(uint32_t i = 0; i < cover.size(); i++)
        result.set(i,
                   ColorBGRA(255, 255, 255, static_cast<uint8_t>(std::lround(std::clamp(cover[i], 0.f, 1.f) * 255.f))));
    return result;
}

PixelBufferBGRA makeGroundPatchCore(const PixelBufferBGRA& patch, const unsigned factor)
{
    // Share of the neighbourhood covered from which on a texel is core, and from which on it is wholly core
    constexpr float CORE_FROM = 0.7f;
    constexpr float CORE_FULL = 0.95f;
    const std::vector<float> cover = getGroundPatchCover(patch, factor);
    PixelBufferBGRA result = patch;
    for(uint32_t i = 0; i < cover.size(); i++)
    {
        ColorBGRA texel = patch.get(i);
        const float share = graphicsMod::math::smoothstep(CORE_FROM, CORE_FULL, cover[i]);
        texel.setAlpha(static_cast<uint8_t>(std::lround(texel.getAlpha() * share)));
        result.set(i, texel);
    }
    return result;
}

unsigned getNumGroundPatches()
{
    return state().numGroundPatches;
}

uint8_t getShadowAlpha(const uint8_t alpha)
{
    return std::min(alpha, ORIGINAL_SHADOW_ALPHA);
}

size_t getGeometryBytes()
{
    return state().geometryBytes;
}

float parseLightRange(const std::optional<std::string>& value)
{
    if(!value)
        return DEFAULT_LIGHT_RANGE;
    // Independent of the locale of the game (decimal point)
    std::istringstream stream(*value);
    stream.imbue(std::locale::classic());
    float range = 0.f;
    if(stream >> range && stream.peek() == std::char_traits<char>::eof() && range > 0.f && range <= MAX_LIGHT_RANGE)
        return range;
    LOG.write("HD assets: 'licht_bereich' must be a number in (0, %1%], using %2%\n") % MAX_LIGHT_RANGE
      % DEFAULT_LIGHT_RANGE;
    return DEFAULT_LIGHT_RANGE;
}

unsigned getNumEntries()
{
    return state().numEntries;
}

unsigned getNumResolved()
{
    size_t result = 0;
    for(const SpecMap& byBitmap : state().byBitmap)
        result += byBitmap.size();
    for(const auto& byVariant : state().byVariant)
        result += byVariant.size();
    return static_cast<unsigned>(result);
}

unsigned getNumVariants(const glSmartBitmap& bmp)
{
    return numVariants(bmp, state().currentArea);
}

unsigned getNumVariants(const libsiedler2::ArchivItem_BitmapBase& bmp)
{
    return numVariants(bmp, state().currentArea);
}

unsigned chooseVariant(const MapPoint pt, const unsigned numVariants)
{
    RTTR_Assert(numVariants > 0);
    constexpr graphicsMod::math::GridHash gridHash(graphicsMod::math::HASH_KEYS_C);
    // Any salt other than those of the ground features (the letters "vari"): the variants do not follow their patterns
    constexpr uint32_t VARIANT_SALT = 0x76617269u;
    return gridHash(pt.x, pt.y, VARIANT_SALT) % numVariants;
}

VariantScope::VariantScope(const unsigned variant) : prevVariant_(state().currentVariant)
{
    state().currentVariant = variant;
}

VariantScope::~VariantScope()
{
    state().currentVariant = prevVariant_;
}

unsigned getNumInBetween(const glSmartBitmap& bmp)
{
    return numInBetween(bmp, state().currentArea);
}

InBetweenScope::InBetweenScope(const unsigned inBetween) : prevInBetween_(state().currentInBetween)
{
    RTTR_Assert(inBetween <= MAX_IN_BETWEEN);
    state().currentInBetween = inBetween;
}

InBetweenScope::~InBetweenScope()
{
    state().currentInBetween = prevInBetween_;
}

NodeVariantScope::NodeVariantScope(const MapPoint pt) : prevNode_(state().variantNode)
{
    state().variantNode = pt;
}

NodeVariantScope::~NodeVariantScope()
{
    state().variantNode = prevNode_;
}

bool areVariantsShown()
{
    return state().variantsShown;
}

void setVariantsShown(const bool shown)
{
    state().variantsShown = shown;
}

WorldScope::WorldScope() : prevArea_(state().currentArea)
{
    state().currentArea = Area::World;
}

WorldScope::~WorldScope()
{
    state().currentArea = prevArea_;
}

PixelBufferBGRA getPlayerColors(const PixelBufferBGRA& mask, unsigned factor)
{
    return playerMaskToColors(mask, factor);
}

std::string getContentMd5(const libsiedler2::ArchivItem_BitmapBase& bmp)
{
    std::vector<uint8_t> pixels;
    pixels.reserve(static_cast<size_t>(bmp.getWidth()) * bmp.getHeight() * 4u);
    for(uint16_t y = 0; y < bmp.getHeight(); y++)
    {
        for(uint16_t x = 0; x < bmp.getWidth(); x++)
        {
            const libsiedler2::ColorBGRA clr = bmp.getPixel(x, y);
            if(clr.getAlpha() == 0)
                pixels.insert(pixels.end(), 4, 0);
            else
                pixels.insert(pixels.end(), {clr.getBlue(), clr.getGreen(), clr.getRed(), clr.getAlpha()});
        }
    }
    return s25util::md5(pixels.data(), pixels.size()).toString();
}

void onArchiveLoaded(const ResourceId& id, const libsiedler2::Archiv& archive)
{
    State& s = state();
    s.bodyMd5s.clear();
    if(!s.loaded)
        return;
    bool found = false;
    for(LayerSpec& spec : s.specs)
    {
        if(spec.resId != id)
            continue;
        spec.bitmap = nullptr;
        resolveSpec(spec, archive);
        found = true;
    }
    // HD textures may be made from bitmaps of the replaced archive: create them again (preload or on first use)
    if(found)
    {
        bindSpecs();
        deleteTextures();
    }
}

void setLandscape(const std::string& landscapeName)
{
    State& s = state();
    std::string landscape;
    for(const auto& [name, packageName] : LANDSCAPE_NAMES)
    {
        if(name == landscapeName)
            landscape = packageName;
    }
    if(landscape == s.landscape)
        return;
    s.landscape = landscape;
    if(!s.loaded)
        return;
    // The textures of the sprites belong to the layers bound so far: create them again (preload or on first use)
    bindSpecs();
    deleteTextures();
}

void preload(const std::vector<glSmartBitmap*>& sprites)
{
    State& s = state();
    s.preloadOrder.assign(sprites.begin(), sprites.end());
    s.preloaded.clear();
    s.preloaded.insert(sprites.begin(), sprites.end());
    graphicsMod::loadProgress::enter(graphicsMod::loadProgress::Part::HdTextures);
    repeatPreload();
    graphicsMod::loadProgress::enter(graphicsMod::loadProgress::Part::Packing);
}

void repeatPreload()
{
    State& s = state();
    if(!s.loaded || s.heldBack)
        return;
    const auto start = std::chrono::steady_clock::now();
    deleteTextures();
    s.uploadedBytes = s.geometryBytes = 0;
    unsigned numTextures = 0;

    // Sprites of the world
    const unsigned world = idx(Area::World);
    std::unordered_set<const libsiedler2::ArchivItem_BitmapBase*> inSprites;
    std::vector<const glSmartBitmap*> withLayer;
    for(const glSmartBitmap* sprite : s.preloadOrder)
    {
        if(!helpers::contains(s.preloaded, sprite))
            continue;
        bool hasLayer = false;
        for(const glBitmapItem& item : sprite->getItems())
        {
            inSprites.insert(item.bmp);
            hasLayer |= s.byBitmap[world].count(item.bmp) > 0;
        }
        if(hasLayer)
            withLayer.push_back(sprite);
    }
    // Bitmaps drawn on their own: everything in the UI, in the world only what is not part of a sprite
    std::vector<std::pair<Area, SpecMap::value_type>> direct;
    for(const Area area : {Area::World, Area::Ui})
    {
        for(const auto& entry : s.byBitmap[idx(area)])
        {
            if(area != Area::World || !inSprites.count(entry.first))
                direct.emplace_back(area, entry);
        }
    }
    // A loading screen shows the progress by the work done
    std::vector<unsigned> spriteUnits;
    spriteUnits.reserve(withLayer.size());
    unsigned unitsToDo = 0;
    for(const glSmartBitmap* sprite : withLayer)
        unitsToDo += spriteUnits.emplace_back(getWorkUnits(*sprite));
    for(const auto& entry : direct)
        unitsToDo += getWorkUnits(*entry.second.second);
    unsigned unitsDone = 0;
    graphicsMod::loadProgress::count(unitsDone, unitsToDo);
    auto spriteUnit = spriteUnits.begin();
    for(const glSmartBitmap* sprite : withLayer)
    {
        const auto it = s.textures[world].emplace(sprite, createTexture(*sprite, Area::World, 0)).first;
        numTextures += it->second ? 1 : 0;
        for(unsigned variant = 0; variant < numVariants(*sprite, Area::World); variant++)
        {
            for(unsigned inBetween = 0; inBetween < numInBetween(*sprite, Area::World); inBetween++)
            {
                const unsigned slot = variantSlot(variant, inBetween);
                if(!slot || !hasVariant(*sprite, Area::World, slot))
                    continue;
                const auto itVariant = s.variantTextures[world].emplace(VariantKey<glSmartBitmap>(sprite, slot),
                                                                        createTexture(*sprite, Area::World, slot));
                numTextures += itVariant.first->second ? 1 : 0;
            }
        }
        unitsDone += *spriteUnit++;
        graphicsMod::loadProgress::count(unitsDone, unitsToDo);
    }
    for(const auto& [area, entry] : direct)
    {
        // The loading screen may have made the texture of its picture already, when it drew itself in between
        auto& textures = s.directTextures[idx(area)];
        auto it = textures.find(entry.first);
        if(it == textures.end())
            it = textures.emplace(entry.first, createDirectTexture(*entry.first, *entry.second)).first;
        numTextures += it->second ? 1 : 0;
        unitsDone += getWorkUnits(*entry.second);
        graphicsMod::loadProgress::count(unitsDone, unitsToDo);
    }
    const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    LOG.write("HD assets: %1% layers match the loaded graphics, %2% textures (%3% MiB) preloaded in %4% ms\n")
      % getNumResolved() % numTextures % ((s.uploadedBytes + (1u << 19)) >> 20) % ms;
    if(s.geometryBytes)
        LOG.write("HD assets: G-buffer maps (height, normal, ground) %1% KiB of them\n")
          % ((s.geometryBytes + 512u) >> 10);
}

const Texture* getTexture(const glSmartBitmap& bmp)
{
    State& s = state();
    const Area area = s.currentArea;
    if(!isActive())
        return nullptr;
    const unsigned slot = drawnSlot(bmp, area);
    if(slot && !s.byVariant[idx(area)].empty() && hasVariant(bmp, area, slot))
    {
        auto& textures = s.variantTextures[idx(area)];
        const VariantKey<glSmartBitmap> key(&bmp, slot);
        auto it = textures.find(key);
        if(it == textures.end())
            it = textures.emplace(key, createTexture(bmp, area, slot)).first;
        return it->second ? &*it->second : nullptr;
    }
    if(s.byBitmap[idx(area)].empty())
        return nullptr;
    auto& textures = s.textures[idx(area)];
    auto it = textures.find(&bmp);
    if(it == textures.end())
        it = textures.emplace(&bmp, createTexture(bmp, area, 0)).first;
    return it->second ? &*it->second : nullptr;
}

const DirectTexture* getDirectTexture(const libsiedler2::ArchivItem_BitmapBase& bmp)
{
    State& s = state();
    if(!isActive())
        return nullptr;
    const unsigned area = idx(s.currentArea);
    if(const unsigned slot = drawnSlot(bmp, s.currentArea))
    {
        if(const LayerSpec* spec = findLayer(&bmp, s.currentArea, slot))
        {
            auto& textures = s.directVariantTextures[area];
            const VariantKey<libsiedler2::ArchivItem_BitmapBase> key(&bmp, slot);
            auto it = textures.find(key);
            if(it == textures.end())
                it = textures.emplace(key, createDirectTexture(bmp, *spec)).first;
            return it->second ? &*it->second : nullptr;
        }
    }
    const auto spec = s.byBitmap[area].find(&bmp);
    if(spec == s.byBitmap[area].end())
        return nullptr;
    auto& textures = s.directTextures[area];
    auto it = textures.find(&bmp);
    if(it == textures.end())
        it = textures.emplace(&bmp, createDirectTexture(bmp, *spec->second)).first;
    return it->second ? &*it->second : nullptr;
}

PointF getAttachmentOffset(const libsiedler2::ArchivItem_BitmapBase& attachment, const glSmartBitmap& body)
{
    if(!isActive())
        return PointF(0.f, 0.f);
    const DirectTexture* hdAttachment = getDirectTexture(attachment);
    if(!hdAttachment || !hdAttachment->bodyOffsets)
    {
        const Texture* hdBody = getTexture(body);
        return hdBody ? hdBody->attachmentOffset.value_or(PointF(0.f, 0.f)) : PointF(0.f, 0.f);
    }
    const auto& items = body.getItems();
    const auto bodyItem = std::find_if(
      items.begin(), items.end(), [](const glBitmapItem& item) { return item.type != glBitmapItemType::ShadowBitmap; });
    if(bodyItem == items.end())
        return PointF(0.f, 0.f);
    auto& bodyMd5s = state().bodyMd5s;
    auto bodyMd5 = bodyMd5s.find(bodyItem->bmp);
    if(bodyMd5 == bodyMd5s.end())
        bodyMd5 = bodyMd5s.emplace(bodyItem->bmp, getContentMd5(*bodyItem->bmp)).first;
    const auto offset = hdAttachment->bodyOffsets->find(bodyMd5->second);
    return offset != hdAttachment->bodyOffsets->end() ? offset->second : PointF(0.f, 0.f);
}

void extendToMargin(const Texture& texture, const Extent& size, Rect& dstArea, Rect& srcArea)
{
    extendToMargin(texture.margin, size, dstArea, srcArea);
}

void extendToMargin(const int m, const Extent& size, Rect& dstArea, Rect& srcArea)
{
    if(!m)
        return;
    // Only at the edges of the sprite, not where drawPercent cuts it
    if(srcArea.left == 0)
    {
        srcArea.left -= m;
        dstArea.left -= m;
    }
    if(srcArea.top == 0)
    {
        srcArea.top -= m;
        dstArea.top -= m;
    }
    if(srcArea.right == static_cast<int>(size.x))
    {
        srcArea.right += m;
        dstArea.right += m;
    }
    if(srcArea.bottom == static_cast<int>(size.y))
    {
        srcArea.bottom += m;
        dstArea.bottom += m;
    }
}

void forget(const glSmartBitmap& bmp)
{
    if(isStateDestroyed)
        return;
    state().preloaded.erase(&bmp);
    for(auto& textures : state().textures)
    {
        if(textures.empty())
            continue;
        const auto it = textures.find(&bmp);
        if(it == textures.end())
            continue;
        if(it->second)
            deleteGl(*it->second);
        textures.erase(it);
    }
    for(auto& textures : state().variantTextures)
    {
        for(auto it = textures.begin(); it != textures.end();)
        {
            if(it->first.first != &bmp)
            {
                ++it;
                continue;
            }
            if(it->second)
                deleteGl(*it->second);
            it = textures.erase(it);
        }
    }
}

} // namespace hdAssets
