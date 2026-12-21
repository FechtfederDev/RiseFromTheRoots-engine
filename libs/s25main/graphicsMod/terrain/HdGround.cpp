// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "HdGround.h"
#include "RTTR_Assert.h"
#include "graphicsMod/core/ColorMatrix.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/JsonNumber.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/frame/FrameContext.h"
#include "helpers/containerUtils.h"
#include <glad/glad.h>
#include <boost/filesystem/path.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace graphicsMod::hdGround {

namespace {
    /// A mean color channel below this is taken as black (no factor is derived from it)
    constexpr float MIN_MEAN = 1.f / 255.f;
    const graphicsMod::glsl::Source GLSL("terrain/HdGround.glsl");

    /// An image of the package uploaded once, however many terrains and materials use it
    struct LoadedImage
    {
        gl::Texture texture;
        unsigned size = 0;
        /// Mean color (RGB 0..1) and mean alpha (0..1)
        std::array<float, 4> mean = {};
    };

    struct Uniforms
    {
        unsigned program = 0;
        GLint on = -1, texture = -1, uv = -1, cell = -1, cells = -1, mean = -1, tint = -1, tintOnGrass = -1;
        GLint mipBias = -1;
        GLint materials = -1, materialTextures = -1, materialUv = -1, materialMean = -1, leads = -1, blend = -1,
              weights = -1, weightScale = -1;
    };

    struct State
    {
        /// Folder of the package the tiles are from and the source they were read for; nullopt: nothing read yet
        std::optional<std::string> dir;
        Source source = Source::Materials;
        std::vector<std::string> terrains;
        /// The images by their path in the package
        std::unordered_map<std::string, std::unique_ptr<LoadedImage>> images;
        std::unordered_map<std::string, std::unique_ptr<Material>> materials;
        std::unordered_map<std::string, std::unique_ptr<Tile>> tiles;
        /// The stones of the lava terrains (block "boden_lava")
        std::unordered_map<std::string, std::unique_ptr<Tile>> lavaTiles;
        /// The weight map of the map with this period
        gl::Texture weights;
        std::array<float, 2> weightPeriod = {};
        Uniforms uniforms;
    };
    /// The textures belong to a GL context: a new one reads the package again
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered =
          (graphicsMod::glContext::addReleaser(releaseGl, graphicsMod::glContext::Objects::FromData), true);
        (void)registered;
        return s;
    }
    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.tiles.clear();
        s.lavaTiles.clear();
        s.materials.clear();
        s.images.clear();
        s.weights.reset();
        s.weightPeriod = {};
        s.dir.reset();
        s.uniforms = Uniforms{};
    }

    bool isPowerOfTwo(unsigned value) { return value != 0u && (value & (value - 1u)) == 0u; }

    /// Names of EXT_texture_filter_anisotropic (core since OpenGL 4.6, not in the loader of OpenGL 2.1)
    constexpr GLenum TEXTURE_MAX_ANISOTROPY = 0x84FE;
    constexpr GLenum MAX_TEXTURE_MAX_ANISOTROPY = 0x84FF;
    /// Anisotropy of the filtering: the ground plane is seen shortened by sqrt(3) in y, the textures have blades of a
    /// few texels that would blur with the mipmap of the shorter direction
    constexpr float ANISOTROPY = 4.f;

    /// Anisotropic filtering of the bound texture, if the driver has it
    void setAnisotropy()
    {
        if(!glContext::hasExtension("GL_EXT_texture_filter_anisotropic")
           && !glContext::hasExtension("GL_ARB_texture_filter_anisotropic"))
            return;
        GLfloat maxAnisotropy = 1.f;
        glGetFloatv(MAX_TEXTURE_MAX_ANISOTROPY, &maxAnisotropy);
        glTexParameterf(GL_TEXTURE_2D, TEXTURE_MAX_ANISOTROPY, std::min(ANISOTROPY, maxAnisotropy));
    }

    /// Upload with mipmaps, repeating and filtered linearly (anisotropic if available)
    gl::Texture upload(const Image& image)
    {
        gl::Texture texture;
        texture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        setAnisotropy();
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(image.width), static_cast<GLsizei>(image.height),
                     0, GL_BGRA, GL_UNSIGNED_BYTE, image.bgra.data());
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        return texture;
    }

    /// The image of a texture of the package: square, power of two, 4 bytes per pixel
    Image readImage(const boost::filesystem::path& path, const Decoder& decode)
    {
        Image image = decode(path.string());
        if(!isValidSize(image.width, image.height))
        {
            throw std::runtime_error("the image must be square with an edge of a power of two in ["
                                     + std::to_string(MIN_TEXTURE_SIZE) + ", " + std::to_string(MAX_TEXTURE_SIZE)
                                     + "], it is " + std::to_string(image.width) + " x "
                                     + std::to_string(image.height));
        }
        if(image.bgra.size() != static_cast<size_t>(image.width) * image.height * 4u)
            throw std::runtime_error("the image has not 4 bytes per pixel");
        return image;
    }

    /// The image of the package at file, read and uploaded on its first use
    const LoadedImage& getImage(State& s, const std::string& file, const boost::filesystem::path& dir,
                                const Decoder& decode)
    {
        const auto it = s.images.find(file);
        if(it != s.images.end())
            return *it->second;
        const Image image = readImage(dir / file, decode);
        auto read = std::make_unique<LoadedImage>();
        read->texture = upload(image);
        read->size = image.width;
        const std::array<float, 3> color = getMeanColor(image);
        double alpha = 0.;
        for(size_t i = 3; i < image.bgra.size(); i += 4u)
            alpha += image.bgra[i];
        read->mean = {{color[0], color[1], color[2],
                       static_cast<float>(alpha / (255.0 * (static_cast<double>(image.bgra.size()) / 4.)))}};
        return *(s.images[file] = std::move(read));
    }

    std::unique_ptr<Tile> loadTile(State& s, const Spec& spec, const boost::filesystem::path& dir,
                                   const Decoder& decode)
    {
        const LoadedImage& image = getImage(s, spec.file, dir, decode);
        auto tile = std::make_unique<Tile>();
        tile->texture = image.texture.get();
        tile->size = image.size;
        tile->pxPerNode = spec.pxPerNode;
        tile->colorMatch = spec.colorMatch;
        tile->meanColor = {{image.mean[0], image.mean[1], image.mean[2]}};
        return tile;
    }

    std::unique_ptr<Material> loadMaterial(State& s, const MaterialSpec& spec, const boost::filesystem::path& dir,
                                           const Decoder& decode)
    {
        const LoadedImage& image = getImage(s, spec.file, dir, decode);
        auto material = std::make_unique<Material>();
        material->texture = image.texture.get();
        material->size = image.size;
        material->pxPerNode = spec.pxPerNode;
        material->mean = image.mean;
        return material;
    }

    /// The blend of the materials of spec (all of them read), nullptr if one is missing
    std::unique_ptr<Tile> makeBlend(const Spec& spec, const State& s)
    {
        auto loaded = std::make_unique<Tile>();
        Tile& tile = *loaded;
        for(const MaterialLead& m : spec.mix)
        {
            const auto it = s.materials.find(m.material);
            if(it == s.materials.end())
                return nullptr;
            tile.materials[tile.numMaterials] = it->second.get();
            tile.leads[tile.numMaterials] = m.lead;
            tile.numMaterials++;
        }
        // (the lattice of the cells follows the first material)
        tile.size = tile.materials[0]->size;
        tile.pxPerNode = tile.materials[0]->pxPerNode;
        tile.colorMatch = spec.colorMatch;
        tile.variety = spec.variety;
        tile.edge = spec.edge;
        tile.heightBlend = spec.heightBlend;
        const auto shares = getBlendShares(tile.leads, tile.numMaterials, tile.variety, tile.edge);
        for(unsigned i = 0; i < tile.numMaterials; i++)
        {
            for(unsigned c = 0; c < 3; c++)
                tile.meanColor[c] += shares[i] * tile.materials[i]->mean[c];
        }
        return loaded;
    }

    /// The fragment shader has texture units for the materials and the weight map
    bool hasMaterialUnits()
    {
        GLint units = 0;
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
        return units > static_cast<GLint>(WEIGHT_UNIT);
    }

    float checkValue(float value, const std::string& key, float minValue, float maxValue, const std::string& owner)
    {
        if(value < minValue || value > maxValue || std::isnan(value))
        {
            throw std::runtime_error("'" + key + "' of " + owner + " must be in [" + std::to_string(minValue) + ", "
                                     + std::to_string(maxValue) + "]");
        }
        return value;
    }
    float readValue(const boost::property_tree::ptree& element, const std::string& key, float fallback, float minValue,
                    float maxValue, const std::string& owner)
    {
        return checkValue(jsonNumber::get<float>(element, key, fallback), key, minValue, maxValue, owner);
    }

    /// Weight map: texels per node distance and at most per axis (a map of 1024 nodes then has 2 texels per node)
    constexpr float WEIGHT_TEXELS_PER_NODE = 2.f;
    constexpr unsigned MAX_WEIGHT_TEXELS = 2048;
    /// Its noise: three octaves as the patches of the ground (waves of 8, 4 and 2 node distances; 2 texels per node
    /// keep the shortest smooth with linear filtering), each channel and octave on a lattice of its own rotation
    constexpr std::array<float, 3> WEIGHT_WAVE_NODES = {{8.f, 4.f, 2.f}};
    constexpr std::array<float, 3> WEIGHT_OCTAVE_AMPLITUDES = {{0.55f, 0.3f, 0.15f}};
    constexpr std::array<std::array<float, 2>, MAX_MATERIALS * WEIGHT_WAVE_NODES.size()> WEIGHT_ROTATIONS = {
      {{{1.f, 2.f}},
       {{2.f, 1.f}},
       {{1.f, 3.f}},
       {{3.f, 1.f}},
       {{2.f, 3.f}},
       {{3.f, 2.f}},
       {{1.f, 4.f}},
       {{4.f, 1.f}},
       {{3.f, 4.f}},
       {{4.f, 3.f}},
       {{2.f, 5.f}},
       {{5.f, 2.f}}}};
    /// Map whose weight map gives the samples for getBlendShares (64 x 64 nodes)
    constexpr std::array<float, 2> SAMPLE_PERIOD_PX = {
      {64.f * frame::NODE_DX, 64.f * frame::NODE_DX / 2.f * frame::GROUND_Y_SCALE}};
    /// Lead of an unused slot of the shader: never within the edge of the highest value
    constexpr float UNUSED_LEAD = -1000.f;
    /// Floats of the uniforms with a vec4 per material slot
    constexpr size_t MATERIAL_VEC4S = 4 * MAX_MATERIALS;

    /// Value of a texel of the weight map
    float fromWeightByte(uint8_t value) { return ((static_cast<float>(value) / 127.5f) - 1.f) * WEIGHT_RANGE; }

    /// The weight map of the sample map, decoded
    const std::vector<float>& getSamples()
    {
        static const std::vector<float> samples = [] {
            const auto size = getWeightMapSize(SAMPLE_PERIOD_PX);
            const std::vector<uint8_t> map = getWeightMap(SAMPLE_PERIOD_PX, size[0], size[1]);
            std::vector<float> values(map.size());
            std::transform(map.begin(), map.end(), values.begin(), fromWeightByte);
            return values;
        }();
        return samples;
    }

    void uploadWeights(gl::Texture& texture, const std::array<float, 2>& periodPx)
    {
        const auto size = getWeightMapSize(periodPx);
        const std::vector<uint8_t> map = getWeightMap(periodPx, size[0], size[1]);
        texture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(size[0]), static_cast<GLsizei>(size[1]), 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, map.data());
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
    }

    /// Whole repeats of a length over a period (at least 1), as a factor per ground pixel
    float repeatsPerPx(float lengthPx, float periodPx, unsigned multiple = 1)
    {
        if(periodPx <= 0.f || lengthPx <= 0.f)
            return 0.f;
        const float repeats = std::max(1.f, std::round(periodPx / (lengthPx * static_cast<float>(multiple))))
                              * static_cast<float>(multiple);
        return repeats / periodPx;
    }

    using Tiles = std::unordered_map<std::string, std::unique_ptr<Tile>>;
    const Tile* findTile(const Tiles& tiles, const std::string& terrain)
    {
        const auto it = tiles.find(terrain);
        return it == tiles.end() ? nullptr : it->second.get();
    }

    /// Elements of a block with terrain, file and texture pixels per node, each terrain once; readMore reads the other
    /// values of an element
    std::vector<Spec> parseTerrainBlock(const boost::property_tree::ptree& description, const std::string& block,
                                        const std::function<void(const boost::property_tree::ptree&, Spec&)>& readMore)
    {
        std::vector<Spec> specs;
        const auto elements = description.get_child_optional(block);
        if(!elements)
            return specs;
        for(const auto& child : *elements)
        {
            const boost::property_tree::ptree& element = child.second;
            Spec spec;
            spec.terrain = element.get<std::string>("terrain", "");
            spec.file = element.get<std::string>("datei", "");
            if(spec.terrain.empty() || spec.file.empty())
                throw std::runtime_error("every element of '" + block + "' needs 'terrain' and 'datei'");
            spec.pxPerNode = readValue(element, "px_pro_knoten", DEFAULT_PX_PER_NODE, 1.f,
                                       static_cast<float>(MAX_TEXTURE_SIZE), spec.terrain);
            if(readMore)
                readMore(element, spec);
            const bool twice =
              helpers::containsIf(specs, [&](const Spec& other) { return other.terrain == spec.terrain; });
            if(twice)
                throw std::runtime_error("terrain " + spec.terrain + " is twice in '" + block + "'");
            specs.push_back(spec);
        }
        return specs;
    }
} // namespace

std::vector<Spec> parseSpecs(const boost::property_tree::ptree& description)
{
    return parseTerrainBlock(description, "boden", [](const boost::property_tree::ptree& element, Spec& spec) {
        spec.colorMatch = readValue(element, "farbangleich", 0.f, 0.f, 1.f, spec.terrain);
        if(const auto mix = element.get_child_optional("mischung"))
        {
            for(const auto& lead : *mix)
            {
                spec.mix.push_back(
                  MaterialLead{lead.first, checkValue(jsonNumber::get<float>(lead.second), "mischung", -MAX_BLEND_VALUE,
                                                      MAX_BLEND_VALUE, spec.terrain)});
            }
            // (the materials with the highest leads, the others would hardly ever show)
            std::stable_sort(spec.mix.begin(), spec.mix.end(),
                             [](const MaterialLead& a, const MaterialLead& b) { return a.lead > b.lead; });
            if(spec.mix.size() > MAX_MATERIALS)
                spec.mix.resize(MAX_MATERIALS);
            spec.variety = readValue(element, "vielfalt", spec.variety, 0.f, MAX_BLEND_VALUE, spec.terrain);
            spec.edge = readValue(element, "kante", spec.edge, 1e-3f, MAX_BLEND_VALUE, spec.terrain);
            spec.heightBlend = readValue(element, "hoehenblende", spec.heightBlend, 0.f, MAX_BLEND_VALUE, spec.terrain);
        }
    });
}

std::vector<Spec> parseLavaSpecs(const boost::property_tree::ptree& description)
{
    return parseTerrainBlock(description, "boden_lava", nullptr);
}

std::vector<MaterialSpec> parseMaterialSpecs(const boost::property_tree::ptree& description)
{
    std::vector<MaterialSpec> specs;
    const auto materials = description.get_child_optional("boden_materialien");
    if(!materials)
        return specs;
    for(const auto& child : *materials)
    {
        MaterialSpec spec;
        spec.name = child.first;
        spec.file = child.second.get<std::string>("datei", "");
        if(spec.name.empty() || spec.file.empty())
            throw std::runtime_error("every element of 'boden_materialien' needs a name and 'datei'");
        spec.pxPerNode = readValue(child.second, "px_pro_knoten", DEFAULT_PX_PER_NODE, 1.f,
                                   static_cast<float>(MAX_TEXTURE_SIZE), spec.name);
        specs.push_back(spec);
    }
    return specs;
}

bool isValidSize(unsigned width, unsigned height)
{
    return width == height && isPowerOfTwo(width) && width >= MIN_TEXTURE_SIZE && width <= MAX_TEXTURE_SIZE;
}

std::array<float, 3> getMeanColor(const Image& image)
{
    std::array<double, 3> sum = {};
    const size_t numPixels = image.bgra.size() / 4u;
    for(size_t i = 0; i < numPixels; i++)
    {
        for(unsigned c = 0; c < 3; c++)
            sum[c] += image.bgra[(i * 4u) + 2u - c];
    }
    std::array<float, 3> mean = {};
    for(unsigned c = 0; c < 3; c++)
        mean[c] = numPixels ? static_cast<float>(sum[c] / (255.0 * static_cast<double>(numPixels))) : 0.f;
    return mean;
}

std::vector<std::string> sync(const std::string& dir, const Decoder& decode, const std::vector<std::string>& terrains,
                              Source source)
{
    State& s = state();
    std::vector<std::string> messages;
    if(s.dir == dir && s.source == source && s.terrains == terrains)
        return messages;
    s.tiles.clear();
    s.lavaTiles.clear();
    s.materials.clear();
    s.images.clear();
    s.dir = dir;
    s.source = source;
    s.terrains = terrains;
    if(dir.empty())
        return messages;
    const boost::filesystem::path dirPath(dir);
    const std::string descPath = (dirPath / "hd.json").string();
    std::vector<Spec> specs;
    std::vector<Spec> lavaSpecs;
    std::vector<MaterialSpec> materialSpecs;
    try
    {
        boost::property_tree::ptree tree;
        boost::property_tree::read_json(descPath, tree);
        specs = parseSpecs(tree);
        lavaSpecs = parseLavaSpecs(tree);
        materialSpecs = parseMaterialSpecs(tree);
        // (only the terrains of the map)
        const auto notOnMap = [&](const Spec& spec) { return !helpers::contains(terrains, spec.terrain); };
        helpers::eraseIf(specs, notOnMap);
        helpers::eraseIf(lavaSpecs, notOnMap);
    } catch(const std::exception& e)
    {
        messages.push_back("cannot read " + descPath + ": " + e.what());
        return messages;
    }
    const bool blend = source == Source::Materials && !materialSpecs.empty();
    if(blend && !hasMaterialUnits())
        messages.push_back("too few texture units for the materials, the terrains show their textures");
    if(blend && hasMaterialUnits())
    {
        // (only the materials some terrain blends)
        for(const MaterialSpec& spec : materialSpecs)
        {
            const bool used = helpers::containsIf(specs, [&](const Spec& t) {
                return helpers::containsIf(t.mix, [&](const MaterialLead& m) { return m.material == spec.name; });
            });
            if(!used)
                continue;
            try
            {
                s.materials[spec.name] = loadMaterial(s, spec, dirPath, decode);
            } catch(const std::exception& e)
            {
                messages.push_back("material " + spec.name + " is missing, " + spec.file + ": " + e.what());
            }
        }
    }
    unsigned numBlends = 0;
    for(const Spec& spec : specs)
    {
        if(!spec.mix.empty() && !s.materials.empty())
        {
            if(auto loaded = makeBlend(spec, s))
            {
                s.tiles[spec.terrain] = std::move(loaded);
                numBlends++;
                continue;
            }
        }
        try
        {
            s.tiles[spec.terrain] = loadTile(s, spec, dirPath, decode);
        } catch(const std::exception& e)
        {
            messages.push_back(spec.terrain + " keeps its original texture, " + spec.file + ": " + e.what());
        }
    }
    if(!specs.empty())
    {
        messages.push_back(std::to_string(s.tiles.size()) + " of " + std::to_string(specs.size())
                           + " terrains of the map (" + std::to_string(numBlends) + " blended of "
                           + std::to_string(s.materials.size()) + " materials, " + std::to_string(s.images.size())
                           + " images) from " + descPath);
    }
    for(const Spec& spec : lavaSpecs)
    {
        try
        {
            s.lavaTiles[spec.terrain] = loadTile(s, spec, dirPath, decode);
        } catch(const std::exception& e)
        {
            messages.push_back(spec.terrain + " keeps the stones of its original texture, " + spec.file + ": "
                               + e.what());
        }
    }
    if(!lavaSpecs.empty())
    {
        messages.push_back(std::to_string(s.lavaTiles.size()) + " of " + std::to_string(lavaSpecs.size())
                           + " lava terrains of the map with HD stones from " + descPath);
    }
    return messages;
}

const Tile* find(const std::string& terrain)
{
    return findTile(state().tiles, terrain);
}

const Tile* findLava(const std::string& terrain)
{
    return findTile(state().lavaTiles, terrain);
}

std::array<float, 3> getTint(const Tile& tile, const std::optional<std::array<float, 3>>& originalMean,
                             float colorMatch)
{
    RTTR_Assert(colorMatch >= 0.f && colorMatch <= 1.f);
    std::array<float, 3> tint = {{1.f, 1.f, 1.f}};
    if(!originalMean)
        return tint;
    // (a channel that is almost black in the texture keeps its value instead of being blown up)
    for(unsigned c = 0; c < 3; c++)
    {
        if(tile.meanColor[c] >= MIN_MEAN)
            tint[c] = 1.f + (colorMatch * (((*originalMean)[c] / tile.meanColor[c]) - 1.f));
    }
    return tint;
}

std::array<float, 9> getTone(const Paint& paint, const std::optional<std::array<float, 3>>& originalMean)
{
    if(!paint.tile || !originalMean)
        return colorMatrix::IDENTITY;
    std::array<float, 3> shown{};
    for(unsigned c = 0; c < 3; c++)
        shown[c] = paint.tile->meanColor[c] * (paint.grassMix == GrassMix::OnSand ? 1.f : paint.tint[c]);
    const auto chroma = [](const std::array<float, 3>& color) {
        const float luma = colorMatrix::getLuma(color);
        float sum = 0.f;
        for(const float c : color)
            sum += (c - luma) * (c - luma);
        return std::sqrt(sum);
    };
    // (the saturation as the chroma against the luma, so the chroma ends at that of the ground with the brightness)
    const float originalLuma = colorMatrix::getLuma(*originalMean), shownLuma = colorMatrix::getLuma(shown);
    if(originalLuma < MIN_MEAN || shownLuma < MIN_MEAN)
        return colorMatrix::IDENTITY;
    const float brightness = std::clamp(shownLuma / originalLuma, MIN_TONE, MAX_TONE);
    const float originalSaturation = chroma(*originalMean) / originalLuma;
    const float saturation = originalSaturation < MIN_MEAN ?
                               1.f :
                               std::clamp(chroma(shown) / shownLuma / originalSaturation, MIN_TONE, MAX_TONE);
    return colorMatrix::makeToneMatrix(brightness, saturation);
}

std::array<float, MAX_MATERIALS> getBlendShares(const std::array<float, MAX_MATERIALS>& leads, unsigned numMaterials,
                                                float variety, float edge)
{
    numMaterials = std::min(numMaterials, MAX_MATERIALS);
    std::array<double, MAX_MATERIALS> sum = {};
    const std::vector<float>& samples = getSamples();
    for(size_t i = 0; i + MAX_MATERIALS <= samples.size(); i += MAX_MATERIALS)
    {
        std::array<float, MAX_MATERIALS> value = {};
        float top = UNUSED_LEAD;
        for(unsigned k = 0; k < numMaterials; k++)
        {
            value[k] = leads[k] + (variety * samples[i + k]);
            top = std::max(top, value[k]);
        }
        float total = 0.f;
        for(unsigned k = 0; k < numMaterials; k++)
        {
            value[k] = std::max(value[k] - top + edge, 0.f);
            total += value[k];
        }
        for(unsigned k = 0; k < numMaterials && total > 0.f; k++)
            sum[k] += value[k] / total;
    }
    const auto numSamples = static_cast<double>(samples.size()) / MAX_MATERIALS;
    std::array<float, MAX_MATERIALS> shares = {};
    for(unsigned k = 0; k < numMaterials; k++)
        shares[k] = static_cast<float>(sum[k] / numSamples);
    return shares;
}

std::array<unsigned, 2> getWeightMapSize(const std::array<float, 2>& periodPx)
{
    std::array<unsigned, 2> size;
    for(unsigned i = 0; i < 2; i++)
    {
        const float texels = std::round(periodPx[i] / frame::NODE_DX * WEIGHT_TEXELS_PER_NODE);
        size[i] = static_cast<unsigned>(std::clamp(texels, 1.f, static_cast<float>(MAX_WEIGHT_TEXELS)));
    }
    return size;
}

std::vector<uint8_t> getWeightMap(const std::array<float, 2>& periodPx, unsigned width, unsigned height)
{
    const size_t numTexels = static_cast<size_t>(width) * height;
    std::vector<uint8_t> map(numTexels * MAX_MATERIALS);
    std::vector<float> noise(numTexels);
    for(unsigned c = 0; c < MAX_MATERIALS; c++)
    {
        std::fill(noise.begin(), noise.end(), 0.f);
        for(unsigned o = 0; o < WEIGHT_WAVE_NODES.size(); o++)
        {
            const std::array<float, 2>& rotation = WEIGHT_ROTATIONS[(c * WEIGHT_WAVE_NODES.size()) + o];
            const auto base = worldNoise::getBase(WEIGHT_WAVE_NODES[o] * frame::NODE_DX, rotation, periodPx);
            const std::vector<uint8_t> layer = worldNoise::bake(base, rotation, width, height);
            for(size_t i = 0; i < numTexels; i++)
                noise[i] += WEIGHT_OCTAVE_AMPLITUDES[o] * ((static_cast<float>(layer[i]) / 127.5f) - 1.f);
        }
        // (mean 0 and standard deviation 1 over the map, as the leads are given in it)
        double sum = 0., sumSq = 0.;
        for(const float v : noise)
        {
            sum += v;
            sumSq += static_cast<double>(v) * v;
        }
        const double mean = sum / static_cast<double>(numTexels);
        const double deviation = std::sqrt(std::max((sumSq / static_cast<double>(numTexels)) - (mean * mean), 1e-12));
        for(size_t i = 0; i < numTexels; i++)
        {
            const double v = (noise[i] - mean) / deviation / WEIGHT_RANGE;
            map[(i * MAX_MATERIALS) + c] = static_cast<uint8_t>(std::lround((std::clamp(v, -1., 1.) + 1.) * 127.5));
        }
    }
    return map;
}

Lattice getLattice(float pxPerNode, unsigned textureSize, const std::array<float, 2>& periodPx)
{
    Lattice lattice;
    const float tilePx = static_cast<float>(textureSize) / pxPerNode * frame::NODE_DX;
    lattice.uv = {{repeatsPerPx(tilePx, periodPx[0]), 0.f, 0.f, repeatsPerPx(tilePx, periodPx[1])}};
    // Cells of a lattice of nearly equilateral triangles: edge cellPx in x, rows sqrt(3) / 2 of it apart, an even
    // number of rows over the period (a period in y then moves a whole number of cells in x)
    const float cellPx = CELL_PER_TILE * tilePx;
    const float perPxX = repeatsPerPx(cellPx, periodPx[0]);
    const float perPxY = repeatsPerPx(cellPx * frame::GROUND_Y_SCALE / 2.f, periodPx[1], 2);
    lattice.cellsX = std::max(1u, static_cast<unsigned>(std::lround(perPxX * periodPx[0])));
    lattice.cellsY = std::max(2u, static_cast<unsigned>(std::lround(perPxY * periodPx[1])));
    // (cell = (x / sx - y / (2 sy), y / sy) for the corners at i * (sx, 0) + j * (sx / 2, sy))
    lattice.cell = {{perPxX, -0.5f * perPxY, 0.f, perPxY}};
    return lattice;
}

std::array<int, 2> wrapCorner(int x, int y, const Lattice& lattice)
{
    const int cellsX = static_cast<int>(lattice.cellsX);
    const int cellsY = static_cast<int>(lattice.cellsY);
    const int wrappedY = ((y % cellsY) + cellsY) % cellsY;
    const int shiftedX = x + ((y - wrappedY) / 2);
    return {{((shiftedX % cellsX) + cellsX) % cellsX, wrappedY}};
}

const char* getGlsl()
{
    return GLSL;
}

bool apply(unsigned program, const Paint* paint, const std::array<float, 2>& periodPx, float mipBias)
{
    State& s = state();
    Uniforms& u = s.uniforms;
    if(u.program != program)
    {
        u = Uniforms{};
        u.program = program;
        const auto loc = [&](const char* name) { return glGetUniformLocation(program, name); };
        u.on = loc("uHdOn");
        u.texture = loc("uHdTex");
        u.uv = loc("uHdUv");
        u.cell = loc("uHdCell");
        u.cells = loc("uHdCells");
        u.mean = loc("uHdMean");
        u.tint = loc("uHdTint");
        u.tintOnGrass = loc("uHdTintOnGrass");
        u.mipBias = loc("uHdMipBias");
        u.materials = loc("uHdMaterials");
        u.materialTextures = loc("uHdMat");
        u.materialUv = loc("uHdMatUv");
        u.materialMean = loc("uHdMatMean");
        u.leads = loc("uHdLead");
        u.blend = loc("uHdBlend");
        u.weights = loc("uHdWeights");
        u.weightScale = loc("uHdWeightScale");
    }
    if(u.on < 0)
        return false;
    if(!paint || !paint->tile)
    {
        glUniform1f(u.on, 0.f);
        return false;
    }
    const Tile& tile = *paint->tile;
    const Lattice lattice = getLattice(tile.pxPerNode, tile.size, periodPx);
    glUniform1f(u.on, 1.f);
    GLint active = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    if(tile.numMaterials == 0)
    {
        glUniform1f(u.materials, 0.f);
        glActiveTexture(GL_TEXTURE0 + TEXTURE_UNIT);
        glBindTexture(GL_TEXTURE_2D, tile.texture);
    } else
    {
        if(!s.weights.isValid() || s.weightPeriod != periodPx)
        {
            uploadWeights(s.weights, periodPx);
            s.weightPeriod = periodPx;
        }
        std::array<GLint, MAX_MATERIALS> units;
        std::array<float, MATERIAL_VEC4S> uv = {}, mean = {};
        std::array<float, MAX_MATERIALS> leads;
        for(unsigned k = 0; k < MAX_MATERIALS; k++)
        {
            // (an unused slot repeats the first material, the shader does not sample it)
            const Material& material = *tile.materials[k < tile.numMaterials ? k : 0];
            units[k] = static_cast<GLint>(MATERIAL_UNIT + k);
            glActiveTexture(GL_TEXTURE0 + MATERIAL_UNIT + k);
            glBindTexture(GL_TEXTURE_2D, material.texture);
            const Lattice own = getLattice(material.pxPerNode, material.size, periodPx);
            std::copy(own.uv.begin(), own.uv.end(), uv.begin() + (4 * k));
            std::copy(material.mean.begin(), material.mean.end(), mean.begin() + (4 * k));
            leads[k] = k < tile.numMaterials ? tile.leads[k] : UNUSED_LEAD;
        }
        glActiveTexture(GL_TEXTURE0 + WEIGHT_UNIT);
        glBindTexture(GL_TEXTURE_2D, s.weights.get());
        glUniform1f(u.materials, 1.f);
        glUniform1iv(u.materialTextures, MAX_MATERIALS, units.data());
        glUniform4fv(u.materialUv, MAX_MATERIALS, uv.data());
        glUniform4fv(u.materialMean, MAX_MATERIALS, mean.data());
        glUniform4fv(u.leads, 1, leads.data());
        glUniform4f(u.blend, tile.variety, tile.edge, tile.heightBlend, static_cast<float>(tile.numMaterials));
        glUniform1i(u.weights, static_cast<GLint>(WEIGHT_UNIT));
        glUniform2f(u.weightScale, 1.f / periodPx[0], 1.f / periodPx[1]);
    }
    glActiveTexture(static_cast<GLenum>(active));
    glUniform1i(u.texture, static_cast<GLint>(TEXTURE_UNIT));
    glUniform4fv(u.uv, 1, lattice.uv.data());
    glUniform4fv(u.cell, 1, lattice.cell.data());
    glUniform4f(u.cells, static_cast<float>(lattice.cellsX), static_cast<float>(lattice.cellsY), 0.f, 0.f);
    glUniform3fv(u.mean, 1, tile.meanColor.data());
    glUniform3fv(u.tint, 1, paint->tint.data());
    glUniform1f(u.tintOnGrass, paint->grassMix == GrassMix::None ? 0.f : 1.f);
    glUniform1f(u.mipBias, mipBias);
    return true;
}

} // namespace graphicsMod::hdGround
