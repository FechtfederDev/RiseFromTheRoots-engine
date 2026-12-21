// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMenuTree.h"
#include "RttrConfig.h"
#include "UiFont.h"
#include "UiTheme.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "hd/HdPng.h"
#include "ogl/FontStyle.h"
#include "s25util/Log.h"
#include "s25util/colors.h"
#include <glad/glad.h>
#include <boost/nowide/fstream.hpp>
#include <map>
#include <mygettext/mygettext.h>
#include <optional>
#include <sstream>
#include <vector>

namespace graphicsMod::uiMenuTree {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;

    constexpr const char* DESCRIPTION_FILE = "menutree.txt";
    constexpr const char* FORMAT = "rttr-menu-tree 1";
    /// The buttons of the main menu of RttR are 30 units apart, the first one at 180
    constexpr float ORIGINAL_ROW = 30.f;
    constexpr float ORIGINAL_FIRST_TOP = 180.f;
    /// Text below the title, shared with the title page of the theme
    constexpr const char* SUBTITLE = gettext_noop("An HD mod for Return to the Roots");
    /// Colour of the subtitle in the design: warm white at 92 %
    constexpr tok::Rgba SUBTITLE_COLOR(0xec, 0xe8, 0xe1, 0xeb);
    /// Number of symbols side by side in their picture
    constexpr unsigned SYMBOL_COUNT = 8;

    /// A layer of the tree for one screen height: its place in pixels of that height and its texture
    struct Picture
    {
        std::string file;
        int left = 0, top = 0, width = 0, height = 0;
        gl::Texture texture;
    };
    /// A root drawn once more inside a rectangle of the canvas (where it lies above another one)
    struct Weave
    {
        unsigned root;
        RectF rect;
    };

    struct Description
    {
        float canvasWidth = 0.f, canvasHeight = 0.f;
        float columnLeft = 0.f, columnRight = 0.f, firstTop = 0.f, buttonHeight = 0.f, rowPitch = 0.f;
        float symbolWidth = 0.f, symbolGap = 0.f;
        float subtitleLeft = 0.f, subtitleBaseline = 0.f, subtitleSize = 0.f;
        RectF chronicle{0.f, 0.f, 0.f, 0.f};
        /// Pictures per screen height, by name
        std::map<unsigned, std::map<std::string, Picture>> pictures;
        /// Picture of each root
        std::vector<std::string> rootPictures;
        std::vector<Weave> weaves;
    };

    struct State
    {
        bool isLoaded = false;
        std::optional<Description> description;
        std::string folder;
        /// Screen height whose pictures are loaded, 0 for none
        unsigned loadedHeight = 0;
    };
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered = (glContext::addReleaser(releaseGl, glContext::Objects::FromData), true);
        (void)registered;
        return s;
    }
    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        if(s.description)
        {
            for(auto& entry : s.description->pictures)
            {
                for(auto& picture : entry.second)
                    picture.second.texture.reset();
            }
        }
        s.loadedHeight = 0;
    }

    bool isEnabled()
    {
        static const reg::Entry* const entry = reg::find("ui_menu_tree");
        return entry && reg::value(reg::keyOf(*entry)) != 0;
    }

    std::optional<Description> readDescription(const std::string& folder)
    {
        boost::nowide::ifstream file(folder + "/" + DESCRIPTION_FILE);
        std::string line;
        if(!file || !std::getline(file, line) || line != FORMAT)
            return std::nullopt;
        Description d;
        unsigned height = 0;
        while(std::getline(file, line))
        {
            std::istringstream in(line);
            std::string kind;
            in >> kind;
            if(kind == "canvas")
                in >> d.canvasWidth >> d.canvasHeight;
            else if(kind == "buttons")
                in >> d.columnLeft >> d.columnRight >> d.firstTop >> d.buttonHeight >> d.rowPitch;
            else if(kind == "icon")
                in >> d.symbolWidth >> d.symbolGap;
            else if(kind == "subtitle")
                in >> d.subtitleLeft >> d.subtitleBaseline >> d.subtitleSize;
            else if(kind == "chronicle")
                in >> d.chronicle.left >> d.chronicle.top >> d.chronicle.right >> d.chronicle.bottom;
            else if(kind == "height")
                in >> height;
            else if(kind == "image")
            {
                std::string name;
                Picture p;
                in >> name >> p.file >> p.left >> p.top >> p.width >> p.height;
                if(height > 0)
                    d.pictures[height][name] = std::move(p);
            } else if(kind == "root")
            {
                std::string picture;
                in >> picture;
                d.rootPictures.push_back(picture);
            } else if(kind == "weave")
            {
                Weave w{0, RectF(0.f, 0.f, 0.f, 0.f)};
                float width = 0.f, weaveHeight = 0.f;
                in >> w.root >> w.rect.left >> w.rect.top >> width >> weaveHeight;
                w.rect.right = w.rect.left + width;
                w.rect.bottom = w.rect.top + weaveHeight;
                d.weaves.push_back(w);
            }
            if(in.fail())
            {
                LOG.write("Menu tree: unreadable line in %1%: %2%\n") % DESCRIPTION_FILE % line;
                return std::nullopt;
            }
        }
        if(d.canvasHeight <= 0.f || d.pictures.empty())
            return std::nullopt;
        return d;
    }

    Description* getDescription()
    {
        State& s = state();
        if(!s.isLoaded)
        {
            s.isLoaded = true;
            s.folder = RTTRCONFIG.expandPath(s25::folders::menuTree).string();
            s.description = readDescription(s.folder);
            if(!s.description)
                LOG.write("Menu tree: no usable pictures in %1%, the main menu keeps its title page\n") % s.folder;
        }
        return s.description ? &*s.description : nullptr;
    }

    bool loadTexture(const std::string& folder, Picture& p)
    {
        try
        {
            const libsiedler2::PixelBufferBGRA pixels = hdAssets::loadPng(folder + "/" + p.file);
            p.texture.create();
            VIDEODRIVER.bindTexture(p.texture.get());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pixels.getWidth(), pixels.getHeight(), 0, GL_BGRA,
                         GL_UNSIGNED_BYTE, pixels.getPixelPtr());
            return true;
        } catch(const std::exception& e)
        {
            LOG.write("Menu tree: %1%\n") % e.what();
            p.texture.reset();
            return false;
        }
    }

    /// Screen height of the pictures for the screen: the smallest one at least as high, else the highest
    unsigned chooseHeight(const Description& d, float screenHeight)
    {
        for(const auto& entry : d.pictures)
        {
            if(static_cast<float>(entry.first) >= screenHeight)
                return entry.first;
        }
        return d.pictures.rbegin()->first;
    }

    /// The pictures for the visible desktop, loaded on first use; nullptr if they cannot be loaded
    std::map<std::string, Picture>* getPictures(Description& d, const RectF& visible)
    {
        State& s = state();
        const unsigned height = chooseHeight(d, visible.getHeight() * uiPainter::getScale());
        auto& pictures = d.pictures[height];
        if(s.loadedHeight != height)
        {
            if(s.loadedHeight != 0)
            {
                for(auto& entry : d.pictures[s.loadedHeight])
                    entry.second.texture.reset();
            }
            s.loadedHeight = height;
            for(auto& entry : pictures)
            {
                if(!loadTexture(s.folder, entry.second))
                {
                    s.description.reset();
                    return nullptr;
                }
            }
        }
        return &pictures;
    }

    /// Units of the desktop per pixel of the canvas
    float getCanvasScale(const Description& d, const RectF& visible) { return visible.getHeight() / d.canvasHeight; }

    RectF toDesktop(const Description& d, const RectF& visible, const RectF& canvasRect)
    {
        const float scale = getCanvasScale(d, visible);
        return RectF(visible.left + canvasRect.left * scale, visible.top + canvasRect.top * scale,
                     visible.left + canvasRect.right * scale, visible.top + canvasRect.bottom * scale);
    }

    /// Rectangle of a picture on the desktop
    RectF getPlace(const RectF& visible, unsigned height, const Picture& p)
    {
        const float scale = visible.getHeight() / static_cast<float>(height);
        return RectF(visible.left + static_cast<float>(p.left) * scale, visible.top + static_cast<float>(p.top) * scale,
                     visible.left + static_cast<float>(p.left + p.width) * scale,
                     visible.top + static_cast<float>(p.top + p.height) * scale);
    }

    void drawPicture(const RectF& visible, unsigned height, const Picture& p, float alpha)
    {
        uiPainter::texturedRect(getPlace(visible, height, p), RectF(0.f, 0.f, 1.f, 1.f), p.texture.get(),
                                tok::withAlpha(tok::Rgba(0xff, 0xff, 0xff, 0xff), alpha));
    }

    /// The part of the picture inside the rectangle of the desktop
    void drawPart(const RectF& visible, unsigned height, const Picture& p, const RectF& part, float alpha)
    {
        const RectF place = getPlace(visible, height, p);
        const RectF clipped(std::max(part.left, place.left), std::max(part.top, place.top),
                            std::min(part.right, place.right), std::min(part.bottom, place.bottom));
        if(clipped.right <= clipped.left || clipped.bottom <= clipped.top)
            return;
        const RectF texCoords(
          (clipped.left - place.left) / place.getWidth(), (clipped.top - place.top) / place.getHeight(),
          (clipped.right - place.left) / place.getWidth(), (clipped.bottom - place.top) / place.getHeight());
        uiPainter::texturedRect(clipped, texCoords, p.texture.get(),
                                tok::withAlpha(tok::Rgba(0xff, 0xff, 0xff, 0xff), alpha));
    }

    const Picture* findPicture(const std::map<std::string, Picture>& pictures, const std::string& name)
    {
        const auto it = pictures.find(name);
        return it == pictures.end() ? nullptr : &it->second;
    }
} // namespace

bool isShown()
{
    return uiTheme::isActive() && isEnabled() && getDescription();
}

RectF getButtonRect(const RectF& visible, const int originalTop)
{
    const Description& d = *getDescription();
    const float top = d.firstTop + (static_cast<float>(originalTop) - ORIGINAL_FIRST_TOP) * d.rowPitch / ORIGINAL_ROW;
    return toDesktop(d, visible, RectF(d.columnLeft, top, d.columnRight, top + d.buttonHeight));
}

RectF getChronicleRoom(const RectF& visible)
{
    const Description& d = *getDescription();
    RectF room = toDesktop(d, visible, d.chronicle);
    // A narrower screen than the canvas keeps the margin of the canvas at the right
    const float margin = (d.canvasWidth - d.chronicle.right) * getCanvasScale(d, visible);
    room.right = std::min(room.right, visible.right - margin);
    return room;
}

bool draw(const RectF& visible, const float alpha)
{
    if(!isShown())
        return false;
    Description& d = *getDescription();
    const std::map<std::string, Picture>* pictures = getPictures(d, visible);
    if(!pictures)
        return false;
    const unsigned height = state().loadedHeight;
    // The roots in the order of the design: the side roots, the main roots, then the parts where one lies above another
    if(const Picture* p = findPicture(*pictures, "children"))
        drawPicture(visible, height, *p, alpha);
    for(unsigned i = 0;; ++i)
    {
        const Picture* p = findPicture(*pictures, "root" + std::to_string(i));
        if(!p)
            break;
        drawPicture(visible, height, *p, alpha);
    }
    for(const Weave& w : d.weaves)
    {
        if(w.root >= d.rootPictures.size())
            continue;
        if(const Picture* p = findPicture(*pictures, d.rootPictures[w.root]))
            drawPart(visible, height, *p, toDesktop(d, visible, w.rect), alpha);
    }
    if(const Picture* p = findPicture(*pictures, "tree"))
        drawPicture(visible, height, *p, alpha);

    const float scale = getCanvasScale(d, visible);
    const float size = d.subtitleSize * scale;
    // The design puts the baseline; the label is aligned at the top of a line of its size
    const DrawPoint pos(static_cast<int>(visible.left + d.subtitleLeft * scale),
                        static_cast<int>(visible.top + d.subtitleBaseline * scale - size));
    uiTheme::drawLabel(uiFont::Face::Text, size, pos, _(SUBTITLE), FontStyle::LEFT | FontStyle::TOP,
                       makeColor(static_cast<unsigned char>(SUBTITLE_COLOR.a * alpha), SUBTITLE_COLOR.r,
                                 SUBTITLE_COLOR.g, SUBTITLE_COLOR.b));

    if(const Picture* p = findPicture(*pictures, "front"))
        drawPicture(visible, height, *p, alpha);
    return true;
}

float getSymbolWidth(const RectF& visible)
{
    const Description& d = *getDescription();
    return d.symbolWidth * getCanvasScale(d, visible);
}

float getSymbolGap(const RectF& visible)
{
    const Description& d = *getDescription();
    return d.symbolGap * getCanvasScale(d, visible);
}

void drawSymbol(const Symbol symbol, const RectF& visible, const float x, const float y, const tok::Rgba color)
{
    Description* d = getDescription();
    if(!d)
        return;
    const std::map<std::string, Picture>* pictures = getPictures(*d, visible);
    const Picture* p = pictures ? findPicture(*pictures, "icons") : nullptr;
    if(!p)
        return;
    const float cell = static_cast<float>(p->width) / SYMBOL_COUNT;
    const float half = cell * visible.getHeight() / static_cast<float>(state().loadedHeight) / 2.f;
    const auto index = static_cast<float>(static_cast<unsigned>(symbol));
    uiPainter::texturedRect(RectF(x - half, y - half, x + half, y + half),
                            RectF(index / SYMBOL_COUNT, 0.f, (index + 1.f) / SYMBOL_COUNT, 1.f), p->texture.get(),
                            color);
}

void reload()
{
    releaseGl(true);
    state().isLoaded = false;
}

} // namespace graphicsMod::uiMenuTree
