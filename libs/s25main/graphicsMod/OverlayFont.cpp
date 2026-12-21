// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "OverlayFont.h"
#include "CaptureMask.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "s25util/Log.h"
#include "s25util/colors.h"
#include "s25util/utf8.h"
#include <glad/glad.h>
#include <boost/nowide/detail/utf.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

namespace graphicsMod { namespace overlayFont {

    namespace {
        namespace utf = boost::nowide::detail::utf;
        using utf8 = utf::utf_traits<char>;

        struct Glyph
        {
            int x = 0, y = 0, w = 0, h = 0, xoff = 0, yoff = 0, advance = 0;
        };

        struct Size
        {
            unsigned pixels = 0;
            unsigned atlasW = 0, atlasH = 0;
            unsigned line = 0;
            std::string file;
            std::map<char32_t, Glyph> glyphs;
            gl::Texture texture; // created on first use (needs the GL context)
            /// Pixels of the atlas until they are uploaded (read again from the file for a new GL context)
            std::vector<uint8_t> data;
        };

        struct State
        {
            std::string folder;
            std::vector<Size> sizes;
            bool enabled = true;
            bool shown = true;
            bool heldBack = false;
            double zoom = 1.0, diffX = 0, diffY = 0; // projection zoom of the world view (setWorldZoom)
        };
        /// The textures of the atlases belong to a GL context: a new one uploads them again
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
            for(Size& sz : state().sizes)
                sz.texture.reset();
        }

        /// Read the pixels of the atlas of sz from the font folder, false if the file is missing or too short
        bool readAtlas(const std::string& folder, Size& sz)
        {
            std::ifstream atlas(folder + "/" + sz.file, std::ios::binary);
            sz.data.resize(size_t(sz.atlasW) * sz.atlasH * 4);
            if(atlas.read(reinterpret_cast<char*>(sz.data.data()), sz.data.size()))
                return true;
            sz.data.clear();
            return false;
        }

        /// Pixel size of the text at 800 rows (cap height 7 px like the original font, so it covers less of the
        /// buildings), it grows with the square root of the height (11 px at 1080, 16 px at 2160), because the sprites
        /// do not grow with the screen. The width (stretched by 1.15) and the letter spacing
        /// (0.03) are baked into the atlas.
        constexpr double BASE_PIXELS = 10.0;
        /// Growth with the zoom: the sprites grow with zoom^1, the text with zoom^0.6 (10 px at 100 %, 15 px at 200 %,
        /// 19 px at 300 % on 800 rows). The atlas of the size really drawn is picked, so the glyphs are drawn 1:1.
        constexpr double ZOOM_EXPONENT = 0.6;

        /// Render height the base size is given for, and the unit of the smallest zoom in the register
        constexpr double BASE_ROWS = 800.0;
        constexpr double PERCENT = 100.0;

        /// Zoom of the world drawing: the world view scales the projection (setWorldZoom), the modelview only moves
        double currentZoom(GLfloat* matrix = nullptr)
        {
            if(matrix)
                glGetFloatv(GL_MODELVIEW_MATRIX, matrix);
            return state().zoom;
        }

        /// Screen pixels of one unit of the interface: the projection maps the render size (in units of the
        /// interface) onto the window, so with a GUI scale above 100 % a unit covers more than one pixel
        double getGuiScale() { return VIDEODRIVER.getGuiScale().scaleFactor(); }

        /// The text grows with zoom^ZOOM_EXPONENT (less than the sprites, the original font grows with them),
        /// but the atlas is chosen for the size really drawn on the screen, so the glyphs are drawn 1:1 and stay sharp.
        const Size* pickSize()
        {
            State& s = state();
            if(s.sizes.empty())
                return nullptr;
            const double want = getScreenTextPixels(VIDEODRIVER.getRenderSize().y, getGuiScale(), currentZoom());
            const Size* best = &s.sizes.front();
            for(const Size& sz : s.sizes)
            {
                if(std::abs(sz.pixels - want) < std::abs(static_cast<double>(best->pixels) - want))
                    best = &sz;
            }
            return best;
        }

        bool ensureTexture(Size& sz)
        {
            if(sz.texture.isValid())
                return true;
            if(sz.data.empty() && !readAtlas(state().folder, sz))
                return false;
            GLint prev = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
            sz.texture.create();
            glBindTexture(GL_TEXTURE_2D, sz.texture.get());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, sz.atlasW, sz.atlasH, 0, GL_RGBA, GL_UNSIGNED_BYTE, sz.data.data());
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
            sz.data.clear();
            sz.data.shrink_to_fit();
            return sz.texture.isValid();
        }

        /// Glyphs of the text, false if one is missing
        bool collect(const Size& sz, const std::string& text, std::vector<const Glyph*>& out, unsigned& width)
        {
            width = 0;
            for(auto it = text.begin(); it != text.end();)
            {
                const utf::code_point cp = utf8::decode(it, text.end());
                const auto g = sz.glyphs.find(cp);
                if(g == sz.glyphs.end())
                    return false;
                out.push_back(&g->second);
                width += g->second.advance;
            }
            return true;
        }
    } // namespace

    bool load(const std::string& folder)
    {
        State& s = state();
        s = State();
        s.folder = folder;
        std::ifstream in(folder + "/overlay_font.txt");
        std::string line;
        if(!in || !std::getline(in, line) || line != "overlayfont 1")
        {
            LOG.write("Overlay font: %1%/overlay_font.txt is missing or not in the expected format\n") % folder;
            return false;
        }
        while(std::getline(in, line))
        {
            std::istringstream ls(line);
            std::string key;
            ls >> key;
            if(key == "size")
            {
                Size sz;
                std::string w1, w2;
                ls >> sz.pixels >> w1 >> sz.file >> sz.atlasW >> sz.atlasH >> w2 >> sz.line;
                if(!ls || w1 != "atlas" || w2 != "line" || !sz.atlasW || !sz.atlasH)
                {
                    LOG.write("Overlay font: bad size line '%1%'\n") % line;
                    s = State();
                    return false;
                }
                if(!readAtlas(folder, sz))
                {
                    LOG.write("Overlay font: cannot read %1%\n") % sz.file;
                    s = State();
                    return false;
                }
                s.sizes.push_back(std::move(sz));
            } else if(key == "g" && !s.sizes.empty())
            {
                unsigned cp;
                Glyph g;
                ls >> cp >> g.x >> g.y >> g.w >> g.h >> g.xoff >> g.yoff >> g.advance;
                if(ls)
                    s.sizes.back().glyphs[cp] = g;
            }
        }
        if(s.sizes.empty())
        {
            LOG.write("Overlay font: no sizes in %1%\n") % folder;
            return false;
        }
        std::sort(s.sizes.begin(), s.sizes.end(), [](const Size& a, const Size& b) { return a.pixels < b.pixels; });
        LOG.write("Overlay font: %1% sizes from %2%\n") % s.sizes.size() % folder;
        return true;
    }

    bool isLoaded() { return !state().sizes.empty(); }

    bool isEnabled() { return state().enabled; }

    bool isShown() { return state().shown; }

    bool isActive() { return isEnabled() && isShown() && !state().heldBack && isLoaded(); }

    void setEnabled(bool enabled)
    {
        state().enabled = enabled;
        if(enabled)
            setShown(true);
    }

    void setShown(bool shown) { state().shown = shown; }

    void setHeldBack(bool heldBack) { state().heldBack = heldBack; }

    double getTextPixels(const unsigned renderHeight, const double zoom)
    {
        const double minZoom = reg::value(reg::Key::overlay_font_min_zoom_percent) / PERCENT;
        return BASE_PIXELS * std::sqrt(renderHeight / BASE_ROWS) * std::pow(std::max(zoom, minZoom), ZOOM_EXPONENT);
    }

    double getScreenTextPixels(const unsigned renderHeight, const double guiScale, const double zoom)
    {
        return getTextPixels(renderHeight, zoom) * guiScale;
    }

    void setWorldZoom(double zoom, double diffX, double diffY)
    {
        State& s = state();
        s.zoom = zoom > 0.01 ? zoom : 1.0;
        s.diffX = diffX;
        s.diffY = diffY;
    }

    unsigned lineHeight()
    {
        const Size* sz = isActive() ? pickSize() : nullptr;
        // in the units of the current drawing (the atlas pixels are screen pixels)
        return sz ? static_cast<unsigned>(std::lround(sz->line / (currentZoom() * getGuiScale()))) : 0;
    }

    bool draw(DrawPoint pos, const std::string& text, FontStyle format, unsigned color)
    {
        if(!isActive() || text.empty())
            return false;
        Size& sz = *const_cast<Size*>(pickSize());
        std::vector<const Glyph*> glyphs;
        unsigned width;
        if(!collect(sz, text, glyphs, width) || !ensureTexture(sz))
            return false;

        // Glyphs are laid out in screen pixels from the origin; the matrix undoes the zoom and the GUI scale and puts
        // the origin on a whole screen pixel (sharp, no resampling)
        GLfloat m[16];
        const double scale = currentZoom(m) * getGuiScale();
        const State& st = state();
        // device pixel of the origin = scale * (modelview position - shift of the view)
        const double devX = std::round(scale * (pos.x + m[12] - st.diffX));
        const double devY = std::round(scale * (pos.y + m[13] - st.diffY));
        glPushMatrix();
        glTranslatef(static_cast<GLfloat>(devX / scale + st.diffX - m[12]),
                     static_cast<GLfloat>(devY / scale + st.diffY - m[13]), 0.f);
        glScalef(static_cast<GLfloat>(1.0 / scale), static_cast<GLfloat>(1.0 / scale), 1.f);
        pos = DrawPoint(0, 0);
        if(format.is(FontStyle::BOTTOM))
            pos.y -= sz.line;
        else if(format.is(FontStyle::VCENTER))
            pos.y -= sz.line / 2;
        if(format.is(FontStyle::RIGHT))
            pos.x -= width;
        else if(format.is(FontStyle::CENTER))
            pos.x -= width / 2;

        std::vector<GLfloat> verts, tex;
        verts.reserve(glyphs.size() * 8);
        tex.reserve(glyphs.size() * 8);
        int penX = pos.x;
        for(const Glyph* g : glyphs)
        {
            if(g->w > 0)
            {
                const GLfloat x0 = static_cast<GLfloat>(penX + g->xoff), y0 = static_cast<GLfloat>(pos.y + g->yoff);
                const GLfloat x1 = x0 + g->w, y1 = y0 + g->h;
                const GLfloat u0 = static_cast<GLfloat>(g->x) / sz.atlasW, v0 = static_cast<GLfloat>(g->y) / sz.atlasH;
                const GLfloat u1 = static_cast<GLfloat>(g->x + g->w) / sz.atlasW,
                              v1 = static_cast<GLfloat>(g->y + g->h) / sz.atlasH;
                verts.insert(verts.end(), {x0, y0, x0, y1, x1, y1, x1, y0});
                tex.insert(tex.end(), {u0, v0, u0, v1, u1, v1, u1, v0});
            }
            penX += g->advance;
        }
        if(verts.empty())
        {
            glPopMatrix();
            return true;
        }
        glVertexPointer(2, GL_FLOAT, 0, verts.data());
        glTexCoordPointer(2, GL_FLOAT, 0, tex.data());
        VIDEODRIVER.bindTexture(sz.texture.get());
        glColor4ub(getRed(color), getGreen(color), getBlue(color), getAlpha(color));
        // Mask pass: no program of it bound for the fixed function
        captureMask::restoreState();
        glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(verts.size() / 2));
        glPopMatrix();
        return true;
    }

}} // namespace graphicsMod::overlayFont
