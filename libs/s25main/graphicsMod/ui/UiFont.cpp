// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiFont.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <boost/nowide/detail/utf.hpp>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <utility>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

namespace graphicsMod::uiFont {

namespace {
    namespace utf = boost::nowide::detail::utf;
    using utf8 = utf::utf_traits<char>;

    /// Code points in the atlases: Latin with Latin-1 and Latin Extended-A, Greek, Cyrillic, punctuation (dashes,
    /// quotes, ellipsis) and the euro sign; the languages of RttR. A text with other letters keeps the bitmap font.
    struct CodeRange
    {
        constexpr CodeRange(char32_t firstCode, unsigned numCodes) : first(firstCode), count(numCodes) {}
        char32_t first;
        unsigned count;
    };
    constexpr std::array<CodeRange, 6> CODE_RANGES = {{
      CodeRange(0x20, 0x5F),   // Basic Latin
      CodeRange(0xA0, 0xE0),   // Latin-1 and Latin Extended-A
      CodeRange(0x391, 0x39),  // Greek
      CodeRange(0x400, 0x60),  // Cyrillic
      CodeRange(0x2010, 0x20), // General punctuation
      CodeRange(0x20AC, 1),    // Euro
    }};
    /// Atlas sizes tried until all glyphs fit
    constexpr unsigned MIN_ATLAS_SIZE = 256;
    constexpr unsigned MAX_ATLAS_SIZE = 4096;
    /// Empty pixels around every glyph, so the linear filter does not reach the neighbours
    constexpr int GLYPH_PADDING = 1;

    struct FaceData
    {
        std::vector<unsigned char> file;
        stbtt_fontinfo info{};
    };

    struct Atlas
    {
        unsigned width = 0, height = 0;
        std::array<std::vector<stbtt_packedchar>, CODE_RANGES.size()> glyphs;
        std::vector<unsigned char> pixels;
        gl::Texture texture; // created on first use (needs the GL context)
        bool isValid = false;
    };

    struct State
    {
        std::array<FaceData, 2> faces;
        bool loaded = false;
        std::map<std::pair<Face, unsigned>, Atlas> atlases;
    };
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }
    void releaseGl(bool /*contextCurrent*/)
    {
        for(auto& entry : state().atlases)
            entry.second.texture.reset();
    }

    FaceData& getFace(Face face) { return state().faces[face == Face::Title ? 1 : 0]; }

    bool readFace(const std::string& path, FaceData& face)
    {
        std::ifstream file(path, std::ios::binary);
        if(!file)
            return false;
        face.file.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        const int offset = stbtt_GetFontOffsetForIndex(face.file.data(), 0);
        return offset >= 0 && stbtt_InitFont(&face.info, face.file.data(), offset) != 0;
    }

    bool pack(const FaceData& face, unsigned pixels, Atlas& atlas)
    {
        for(unsigned size = MIN_ATLAS_SIZE; size <= MAX_ATLAS_SIZE; size *= 2)
        {
            atlas.width = atlas.height = size;
            atlas.pixels.assign(static_cast<size_t>(size) * size, 0);
            std::array<stbtt_pack_range, CODE_RANGES.size()> ranges{};
            for(unsigned i = 0; i < CODE_RANGES.size(); ++i)
            {
                atlas.glyphs[i].assign(CODE_RANGES[i].count, stbtt_packedchar{});
                ranges[i].font_size = STBTT_POINT_SIZE(static_cast<float>(pixels));
                ranges[i].first_unicode_codepoint_in_range = static_cast<int>(CODE_RANGES[i].first);
                ranges[i].num_chars = static_cast<int>(CODE_RANGES[i].count);
                ranges[i].chardata_for_range = atlas.glyphs[i].data();
            }
            stbtt_pack_context context;
            if(!stbtt_PackBegin(&context, atlas.pixels.data(), static_cast<int>(size), static_cast<int>(size), 0,
                                GLYPH_PADDING, nullptr))
                return false;
            const int packed =
              stbtt_PackFontRanges(&context, face.file.data(), 0, ranges.data(), static_cast<int>(ranges.size()));
            stbtt_PackEnd(&context);
            if(packed)
                return true;
        }
        LOG.write("UI font: the glyphs of size %1% do not fit into an atlas\n") % pixels;
        return false;
    }

    Atlas* getAtlas(Face face, unsigned pixels)
    {
        State& s = state();
        if(!s.loaded || pixels == 0)
            return nullptr;
        Atlas& atlas = s.atlases[{face, pixels}];
        if(!atlas.isValid && atlas.pixels.empty())
            atlas.isValid = pack(getFace(face), pixels, atlas);
        return atlas.isValid ? &atlas : nullptr;
    }

    bool ensureTexture(Atlas& atlas)
    {
        if(atlas.texture.isValid())
            return true;
        GLint prevTexture = 0, prevAlignment = 4;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlignment);
        atlas.texture.create();
        glBindTexture(GL_TEXTURE_2D, atlas.texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, static_cast<GLsizei>(atlas.width), static_cast<GLsizei>(atlas.height),
                     0, GL_ALPHA, GL_UNSIGNED_BYTE, atlas.pixels.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlignment);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture));
        return atlas.texture.isValid();
    }

    /// Index of the glyph of c in the atlas: range and position, nothing if the atlas or the face lacks it
    std::optional<std::pair<unsigned, int>> findGlyph(const FaceData& face, char32_t c)
    {
        for(unsigned i = 0; i < CODE_RANGES.size(); ++i)
        {
            const CodeRange& range = CODE_RANGES[i];
            if(c < range.first || c >= range.first + range.count)
                continue;
            // The space has no outline but a glyph; other code points without a glyph show the notdef box
            if(c != U' ' && stbtt_FindGlyphIndex(&face.info, static_cast<int>(c)) == 0)
                return std::nullopt;
            return std::make_pair(i, static_cast<int>(c - range.first));
        }
        return std::nullopt;
    }

    float getKerning(const FaceData& face, unsigned pixels, char32_t prev, char32_t c)
    {
        if(!prev)
            return 0.f;
        const float scale = stbtt_ScaleForMappingEmToPixels(&face.info, static_cast<float>(pixels));
        return scale * stbtt_GetCodepointKernAdvance(&face.info, static_cast<int>(prev), static_cast<int>(c));
    }
} // namespace

bool load(const std::string& folder)
{
    State& s = state();
    unload();
    if(!readFace(folder + "/" + TEXT_FILE, s.faces[0]) || !readFace(folder + "/" + TITLE_FILE, s.faces[1]))
    {
        LOG.write("UI font: no usable fonts in %1%, the interface keeps the bitmap fonts\n") % folder;
        s.faces = {};
        return false;
    }
    s.loaded = true;
    return true;
}

bool isLoaded()
{
    return state().loaded;
}

void unload()
{
    State& s = state();
    s.atlases.clear();
    s.faces = {};
    s.loaded = false;
}

float getCapHeight(Face face, unsigned pixels)
{
    RTTR_Assert(pixels > 0);
    if(!isLoaded())
        return 0.f;
    const FaceData& data = getFace(face);
    int x0, y0, x1, y1;
    if(!stbtt_GetCodepointBox(&data.info, 'H', &x0, &y0, &x1, &y1))
        return 0.f;
    return static_cast<float>(y1) * stbtt_ScaleForMappingEmToPixels(&data.info, static_cast<float>(pixels));
}

std::optional<float> getWidth(Face face, unsigned pixels, const std::u32string& text, float letterSpacing)
{
    Atlas* atlas = getAtlas(face, pixels);
    if(!atlas)
        return std::nullopt;
    const FaceData& data = getFace(face);
    float width = 0.f;
    char32_t prev = 0;
    for(const char32_t c : text)
    {
        const auto glyph = findGlyph(data, c);
        if(!glyph)
            return std::nullopt;
        width += getKerning(data, pixels, prev, c) + atlas->glyphs[glyph->first][glyph->second].xadvance
                 + (letterSpacing * static_cast<float>(pixels));
        prev = c;
    }
    // No spacing after the last letter
    if(!text.empty())
        width -= letterSpacing * static_cast<float>(pixels);
    return width;
}

bool draw(Face face, unsigned pixels, float x, float baseline, const std::u32string& text, uiTokens::Rgba color,
          float letterSpacing)
{
    RTTR_Assert(pixels > 0);
    Atlas* atlas = getAtlas(face, pixels);
    if(!atlas || !ensureTexture(*atlas))
        return false;
    const FaceData& data = getFace(face);
    std::vector<GLfloat> vertices, texCoords;
    vertices.reserve(text.size() * 8);
    texCoords.reserve(text.size() * 8);
    float penX = x, penY = baseline;
    char32_t prev = 0;
    for(const char32_t c : text)
    {
        const auto glyph = findGlyph(data, c);
        if(!glyph)
            return false;
        penX += getKerning(data, pixels, prev, c);
        stbtt_aligned_quad q;
        stbtt_GetPackedQuad(atlas->glyphs[glyph->first].data(), static_cast<int>(atlas->width),
                            static_cast<int>(atlas->height), glyph->second, &penX, &penY, &q, 1);
        if(q.x1 > q.x0)
        {
            vertices.insert(vertices.end(), {q.x0, q.y0, q.x0, q.y1, q.x1, q.y1, q.x1, q.y0});
            texCoords.insert(texCoords.end(), {q.s0, q.t0, q.s0, q.t1, q.s1, q.t1, q.s1, q.t0});
        }
        penX += letterSpacing * static_cast<float>(pixels);
        prev = c;
    }
    if(vertices.empty())
        return true;
    glVertexPointer(2, GL_FLOAT, 0, vertices.data());
    glTexCoordPointer(2, GL_FLOAT, 0, texCoords.data());
    VIDEODRIVER.bindTexture(atlas->texture.get());
    glColor4ub(color.r, color.g, color.b, color.a);
    glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(vertices.size() / 2));
    return true;
}

std::u32string decode(const std::string& text)
{
    std::u32string out;
    out.reserve(text.size());
    for(auto it = text.begin(); it != text.end();)
        out.push_back(static_cast<char32_t>(utf8::decode(it, text.end())));
    return out;
}

std::string encode(const std::u32string& text)
{
    std::string out;
    out.reserve(text.size());
    for(const char32_t c : text)
        utf8::encode(static_cast<utf::code_point>(c), std::back_inserter(out));
    return out;
}

std::u32string toUpper(std::u32string text)
{
    for(char32_t& c : text)
    {
        if((c >= U'a' && c <= U'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3CB)
           || (c >= 0x430 && c <= 0x44F))
            c = (c == 0x3C2) ? static_cast<char32_t>(0x3A3) : c - 0x20; // final sigma
        else if(c >= 0x450 && c <= 0x45F)
            c -= 0x50;
        else if(c == 0xFF)
            c = 0x178;
        else if((((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) && (c % 2) == 1)
                || (((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) && (c % 2) == 0))
            c -= 1; // Latin Extended-A: pairs of capital and small letter
    }
    return text;
}

} // namespace graphicsMod::uiFont
