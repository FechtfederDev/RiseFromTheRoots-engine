// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "HdGround.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "helpers/containerUtils.h"
#include <glad/glad.h>
#include <boost/filesystem/path.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <unordered_map>

namespace graphicsMod::hdGround {

namespace {
    const graphicsMod::glsl::Source GLSL("terrain/HdGround.glsl");

    struct LoadedTile
    {
        gl::Texture texture;
        Tile tile;
    };

    struct Uniforms
    {
        unsigned program = 0;
        GLint on = -1, texture = -1, uv = -1, cell = -1, cells = -1, mean = -1, tint = -1;
    };

    struct State
    {
        /// Folder of the package the tiles are from; nullopt: nothing read yet
        std::optional<std::string> dir;
        std::unordered_map<std::string, std::unique_ptr<LoadedTile>> tiles;
        Uniforms uniforms;
    };
    /// The textures belong to a GL context: a new one reads the package again
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }
    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.tiles.clear();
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

    std::unique_ptr<LoadedTile> loadTile(const Spec& spec, const boost::filesystem::path& dir, const Decoder& decode)
    {
        const Image image = decode((dir / spec.file).string());
        if(!isValidSize(image.width, image.height))
        {
            throw std::runtime_error("the image must be square with an edge of a power of two in ["
                                     + std::to_string(MIN_TEXTURE_SIZE) + ", " + std::to_string(MAX_TEXTURE_SIZE)
                                     + "], it is " + std::to_string(image.width) + " x "
                                     + std::to_string(image.height));
        }
        if(image.bgra.size() != static_cast<size_t>(image.width) * image.height * 4u)
            throw std::runtime_error("the image has not 4 bytes per pixel");
        auto loaded = std::make_unique<LoadedTile>();
        loaded->texture = upload(image);
        loaded->tile.texture = loaded->texture.get();
        loaded->tile.size = image.width;
        loaded->tile.pxPerNode = spec.pxPerNode;
        loaded->tile.colorMatch = spec.colorMatch;
        loaded->tile.meanColor = getMeanColor(image);
        return loaded;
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
} // namespace

std::vector<Spec> parseSpecs(const boost::property_tree::ptree& description)
{
    std::vector<Spec> specs;
    const auto ground = description.get_child_optional("boden");
    if(!ground)
        return specs;
    for(const auto& child : *ground)
    {
        const boost::property_tree::ptree& element = child.second;
        Spec spec;
        spec.terrain = element.get<std::string>("terrain", "");
        spec.file = element.get<std::string>("datei", "");
        if(spec.terrain.empty() || spec.file.empty())
            throw std::runtime_error("every element of 'boden' needs 'terrain' and 'datei'");
        spec.pxPerNode = element.get<float>("px_pro_knoten", DEFAULT_PX_PER_NODE);
        if(spec.pxPerNode < 1.f || spec.pxPerNode > static_cast<float>(MAX_TEXTURE_SIZE) || std::isnan(spec.pxPerNode))
            throw std::runtime_error("'px_pro_knoten' of " + spec.terrain + " must be in [1, "
                                     + std::to_string(MAX_TEXTURE_SIZE) + "]");
        spec.colorMatch = element.get<float>("farbangleich", 0.f);
        if(spec.colorMatch < 0.f || spec.colorMatch > 1.f || std::isnan(spec.colorMatch))
            throw std::runtime_error("'farbangleich' of " + spec.terrain + " must be in [0, 1]");
        const bool twice =
          helpers::containsIf(specs, [&](const Spec& other) { return other.terrain == spec.terrain; });
        if(twice)
            throw std::runtime_error("terrain " + spec.terrain + " is twice in 'boden'");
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

std::vector<std::string> sync(const std::string& dir, const Decoder& decode)
{
    State& s = state();
    std::vector<std::string> messages;
    if(s.dir == dir)
        return messages;
    s.tiles.clear();
    s.dir = dir;
    if(dir.empty())
        return messages;
    const boost::filesystem::path dirPath(dir);
    const std::string descPath = (dirPath / "hd.json").string();
    std::vector<Spec> specs;
    try
    {
        boost::property_tree::ptree tree;
        boost::property_tree::read_json(descPath, tree);
        specs = parseSpecs(tree);
    } catch(const std::exception& e)
    {
        messages.push_back("cannot read " + descPath + ": " + e.what());
        return messages;
    }
    for(const Spec& spec : specs)
    {
        try
        {
            s.tiles[spec.terrain] = loadTile(spec, dirPath, decode);
        } catch(const std::exception& e)
        {
            messages.push_back(spec.terrain + " keeps its original texture, " + spec.file + ": " + e.what());
        }
    }
    if(!specs.empty())
    {
        messages.push_back(std::to_string(s.tiles.size()) + " of " + std::to_string(specs.size()) + " terrains from "
                           + descPath);
    }
    return messages;
}

const Tile* find(const std::string& terrain)
{
    const State& s = state();
    const auto it = s.tiles.find(terrain);
    return it == s.tiles.end() ? nullptr : &it->second->tile;
}

std::array<float, 3> getTint(const Tile& tile, const std::optional<std::array<float, 3>>& originalMean)
{
    std::array<float, 3> tint = {{1.f, 1.f, 1.f}};
    if(!originalMean)
        return tint;
    // (a channel that is almost black in the texture keeps its value instead of being blown up)
    constexpr float MIN_MEAN = 1.f / 255.f;
    for(unsigned c = 0; c < 3; c++)
    {
        if(tile.meanColor[c] >= MIN_MEAN)
            tint[c] = 1.f + (tile.colorMatch * (((*originalMean)[c] / tile.meanColor[c]) - 1.f));
    }
    return tint;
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

bool apply(unsigned program, const Paint* paint, const std::array<float, 2>& periodPx)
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
    glActiveTexture(GL_TEXTURE0 + TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, tile.texture);
    glActiveTexture(static_cast<GLenum>(active));
    glUniform1i(u.texture, static_cast<GLint>(TEXTURE_UNIT));
    glUniform4fv(u.uv, 1, lattice.uv.data());
    glUniform4fv(u.cell, 1, lattice.cell.data());
    glUniform4f(u.cells, static_cast<float>(lattice.cellsX), static_cast<float>(lattice.cellsY), 0.f, 0.f);
    glUniform3fv(u.mean, 1, tile.meanColor.data());
    glUniform3fv(u.tint, 1, paint->tint.data());
    return true;
}

} // namespace graphicsMod::hdGround
