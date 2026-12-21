// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMenuTree.h"
#include "RttrConfig.h"
#include "UiFont.h"
#include "UiMenuTreeMotion.h"
#include "UiTheme.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/MathHelpers.h"
#include "hd/HdPng.h"
#include "ogl/FontStyle.h"
#include "s25util/Log.h"
#include "s25util/StringConversion.h"
#include "s25util/colors.h"
#include <glad/glad.h>
#include <boost/nowide/fstream.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <map>
#include <mygettext/mygettext.h>
#include <optional>
#include <sstream>
#include <vector>

namespace graphicsMod::uiMenuTree {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;
    using uiPainter::ScissorScope;
    using Clock = std::chrono::steady_clock;

    constexpr const char* DESCRIPTION_FILE = "menutree.txt";
    /// Pictures of the decoration of the pages without the tree, at the left and at the right edge of the canvas
    constexpr const char* DECORATION_LEFT = "decoleft";
    constexpr const char* DECORATION_RIGHT = "decoright";
    /// Picture of the roots with young branches at the left bottom corner of a page (the selection of maps)
    constexpr const char* DECORATION_CORNER = "decocorner";
    constexpr const char* FORMAT = "rttr-menu-tree 2";
    /// The buttons of the main menu of RttR are 30 units apart, the first one at 180
    constexpr float ORIGINAL_ROW = 30.f;
    constexpr float ORIGINAL_FIRST_TOP = 180.f;
    /// Text below the title, shared with the title page of the theme
    constexpr const char* SUBTITLE = gettext_noop("An HD mod for Return to the Roots");
    /// Colour of the subtitle in the design: warm white at 92 %
    constexpr tok::Rgba SUBTITLE_COLOR(0xec, 0xe8, 0xe1, 0xeb);
    /// The switch of the still counts frames of a video at this rate
    constexpr float STILL_FRAMES_PER_SECOND = 30.f;
    /// A menu made within this time after the last frame with the tree continues it: a few frames of a slow switch
    constexpr std::chrono::milliseconds CONTINUE_WINDOW(200);
    /// A growing root fades out over this length at its end (pixels of the canvas), as the round end of its mask
    constexpr float GROW_FADE = 20.f;
    /// Sap: colour and opacity of the pulse and the deviation of its glow (pixels of the canvas) as in the design
    constexpr tok::Rgba SAP_COLOR(0xf1, 0xc5, 0x84, 0xff);
    constexpr float SAP_ALPHA = 0.7f;
    constexpr float SAP_GLOW_BLUR = 6.f;
    /// Colour of the mist as in the design
    constexpr tok::Rgba MIST_COLOR(0xef, 0xc8, 0x8f, 0xff);
    /// Soft shapes (sap, mist) use a Gaussian reaching this many deviations from its centre to the edge of its texture
    constexpr float SOFT_EXTENT = 3.f;
    constexpr unsigned SOFT_TEXTURE_SIZE = 64;
    /// Bytes of a pixel of the soft texture (RGBA) and the place of its alpha, the colour stays white
    constexpr unsigned SOFT_TEXTURE_BYTES = 4;
    constexpr unsigned SOFT_TEXTURE_ALPHA = 3;
    /// Full width at half the height of a Gaussian in deviations: the core of a line of sap is as wide as the line
    constexpr float GAUSSIAN_FWHM = 2.3548f;

    /// A layer of the tree for one screen height: its place in pixels of that height and its part of its file (a
    /// file may hold several pictures side by side)
    struct Picture
    {
        std::string file;
        float left = 0.f, top = 0.f, width = 0.f, height = 0.f;
        float fileLeft = 0.f, fileTop = 0.f;
    };
    struct LoadedTexture
    {
        gl::Texture texture;
        float width = 0.f, height = 0.f;
    };
    /// A root drawn as a band along its centre line, which winds with the wave and grows from its head
    struct Root
    {
        std::string picture;
        float start = 0.f, duration = 0.f, length = 0.f;
        /// First point of the path of the sap, its begin (none if negative) and its width
        unsigned sapFrom = 0;
        float sapBegin = -1.f, sapWidth = 0.f;
        std::vector<motion::RootPoint> points;
        /// Lengths along the centre line at phase 0
        std::vector<float> arcLengths;
    };
    /// A pulse of sap along a fixed path in the tree
    struct SapPath
    {
        float begin = 0.f, width = 0.f;
        std::vector<PointF> points;
        std::vector<float> arcLengths;
    };
    struct MistParticle
    {
        float begin = 0.f, duration = 0.f, radius = 0.f, brightness = 0.f, blur = 0.f;
        std::vector<PointF> points;
        std::vector<float> arcLengths;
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
        /// Line of the frame on the canvas the roots of the decoration dive under, 0 without a decoration
        float decorationBottom = 0.f;
        /// Left edge of the content the corner of the decoration is designed for and the distance from it where the
        /// roots along the bottom begin beside the corner
        float cornerContentLeft = 0.f, cornerRootsFrom = 0.f;
        /// Pictures per screen height, by name
        std::map<unsigned, std::map<std::string, Picture>> pictures;
        float wavePeriod = 0.f;
        motion::Pulse sap{0.f, 0.f, 0.f, 0.f};
        std::vector<Root> roots;
        std::vector<Weave> weaves;
        std::vector<SapPath> branchSaps;
        std::vector<MistParticle> mist;
    };

    struct State
    {
        bool isLoaded = false;
        std::optional<Description> description;
        std::string folder;
        /// Screen height whose pictures are loaded, 0 for none, and their textures by file
        unsigned loadedHeight = 0;
        std::map<std::string, LoadedTexture> textures;
        /// Soft disc for the sap and the mist
        gl::Texture softTexture;
        /// The tree was first shown then: its roots grow from there
        std::optional<Clock::time_point> firstShown;
        /// The tree was drawn last then
        std::optional<Clock::time_point> lastDrawn;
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
        s.textures.clear();
        s.softTexture.reset();
        s.loadedHeight = 0;
    }

    /// Reads count points (x y) of a path and the lengths along it
    bool readPath(std::istream& in, std::vector<PointF>& points, std::vector<float>& arcLengths)
    {
        unsigned count = 0;
        in >> count;
        for(unsigned i = 0; i < count && in; ++i)
        {
            PointF pt;
            in >> pt.x >> pt.y;
            points.push_back(pt);
        }
        arcLengths = motion::getArcLengths(points);
        return in && points.size() >= 2;
    }

    bool readRoot(std::istream& in, Root& root)
    {
        unsigned count = 0;
        in >> root.picture >> root.start >> root.duration >> root.length >> root.sapFrom >> root.sapBegin
          >> root.sapWidth >> count;
        std::vector<PointF> centre;
        for(unsigned i = 0; i < count && in; ++i)
        {
            motion::RootPoint pt{};
            in >> pt.pos.x >> pt.pos.y >> pt.waveCos.x >> pt.waveCos.y >> pt.waveSin.x >> pt.waveSin.y >> pt.halfWidth;
            root.points.push_back(pt);
            centre.push_back(pt.pos);
        }
        root.arcLengths = motion::getArcLengths(centre);
        return in && root.points.size() >= 2 && root.sapFrom < root.points.size();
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
            // The numbers have a decimal point whatever the locale of the game (de_DE reads "6.86" as 6)
            s25util::ClassicImbuedStream<std::istringstream> in(line);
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
            else if(kind == "wave")
                in >> d.wavePeriod;
            else if(kind == "decoration")
                in >> d.decorationBottom;
            else if(kind == "corner")
                in >> d.cornerContentLeft >> d.cornerRootsFrom;
            else if(kind == "sap")
                in >> d.sap.period >> d.sap.speed >> d.sap.length;
            else if(kind == "height")
                in >> height;
            else if(kind == "image")
            {
                std::string name;
                Picture p;
                in >> name >> p.file >> p.left >> p.top >> p.width >> p.height;
                // A part of a file shared by several pictures names its place in the file
                if(!(in >> p.fileLeft >> p.fileTop))
                {
                    in.clear();
                    p.fileLeft = p.fileTop = 0.f;
                }
                if(height > 0)
                    d.pictures[height][name] = std::move(p);
            } else if(kind == "root")
            {
                d.roots.emplace_back();
                if(!readRoot(in, d.roots.back()))
                    in.setstate(std::ios::failbit);
            } else if(kind == "branchsap")
            {
                SapPath path;
                in >> path.begin >> path.width;
                if(!readPath(in, path.points, path.arcLengths))
                    in.setstate(std::ios::failbit);
                d.branchSaps.push_back(std::move(path));
            } else if(kind == "mist")
            {
                MistParticle m;
                in >> m.begin >> m.duration >> m.radius >> m.brightness >> m.blur;
                if(!readPath(in, m.points, m.arcLengths) || m.duration <= 0.f || m.blur <= 0.f)
                    in.setstate(std::ios::failbit);
                d.mist.push_back(std::move(m));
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
        if(d.canvasHeight <= 0.f || d.pictures.empty() || d.wavePeriod <= 0.f || d.sap.period <= 0.f
           || d.sap.speed <= 0.f)
            return std::nullopt;
        for(const Weave& w : d.weaves)
        {
            if(w.root >= d.roots.size())
                return std::nullopt;
        }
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

    bool loadTexture(const std::string& path, LoadedTexture& t)
    {
        try
        {
            const libsiedler2::PixelBufferBGRA pixels = hdAssets::loadPng(path);
            t.texture.create();
            VIDEODRIVER.bindTexture(t.texture.get());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pixels.getWidth(), pixels.getHeight(), 0, GL_BGRA,
                         GL_UNSIGNED_BYTE, pixels.getPixelPtr());
            t.width = static_cast<float>(pixels.getWidth());
            t.height = static_cast<float>(pixels.getHeight());
            return true;
        } catch(const std::exception& e)
        {
            LOG.write("Menu tree: %1%\n") % e.what();
            t.texture.reset();
            return false;
        }
    }

    /// White Gaussian disc reaching SOFT_EXTENT deviations to the edge: the glow of the sap and the particles of mist
    unsigned getSoftTexture()
    {
        State& s = state();
        if(s.softTexture.get())
            return s.softTexture.get();
        constexpr float deviation = SOFT_TEXTURE_SIZE / (2.f * SOFT_EXTENT);
        std::vector<unsigned char> pixels(SOFT_TEXTURE_SIZE * SOFT_TEXTURE_SIZE * SOFT_TEXTURE_BYTES, 0xff);
        for(unsigned y = 0; y < SOFT_TEXTURE_SIZE; ++y)
        {
            for(unsigned x = 0; x < SOFT_TEXTURE_SIZE; ++x)
            {
                const float dx = (static_cast<float>(x) + 0.5f) - (SOFT_TEXTURE_SIZE / 2.f);
                const float dy = (static_cast<float>(y) + 0.5f) - (SOFT_TEXTURE_SIZE / 2.f);
                const float a = std::exp(-((dx * dx) + (dy * dy)) / (2.f * deviation * deviation));
                pixels[((y * SOFT_TEXTURE_SIZE + x) * SOFT_TEXTURE_BYTES) + SOFT_TEXTURE_ALPHA] =
                  static_cast<unsigned char>(std::lround(a * 255.f));
            }
        }
        s.softTexture.create();
        VIDEODRIVER.bindTexture(s.softTexture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SOFT_TEXTURE_SIZE, SOFT_TEXTURE_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     pixels.data());
        return s.softTexture.get();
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

    /// The pictures for the visible desktop, their textures loaded on first use; nullptr if they cannot be loaded
    std::map<std::string, Picture>* getPictures(Description& d, const RectF& visible)
    {
        State& s = state();
        const unsigned height = chooseHeight(d, visible.getHeight() * uiPainter::getScale());
        auto& pictures = d.pictures[height];
        if(s.loadedHeight != height)
        {
            s.textures.clear();
            s.loadedHeight = height;
            for(const auto& entry : pictures)
            {
                LoadedTexture& t = s.textures[entry.second.file];
                if(!t.texture.get() && !loadTexture(s.folder + "/" + entry.second.file, t))
                {
                    s.description.reset();
                    return nullptr;
                }
            }
        }
        return &pictures;
    }

    const LoadedTexture& getTexture(const Picture& p) { return state().textures.at(p.file); }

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
        return RectF(visible.left + p.left * scale, visible.top + p.top * scale,
                     visible.left + (p.left + p.width) * scale, visible.top + (p.top + p.height) * scale);
    }

    /// Texture coordinates of the part of the picture inside the rectangle of it (in pixels of its height)
    RectF getTexCoords(const Picture& p, const RectF& part)
    {
        const LoadedTexture& t = getTexture(p);
        return RectF((p.fileLeft + part.left - p.left) / t.width, (p.fileTop + part.top - p.top) / t.height,
                     (p.fileLeft + part.right - p.left) / t.width, (p.fileTop + part.bottom - p.top) / t.height);
    }

    /// The whole picture in the rectangle of the desktop
    void drawPictureAt(const RectF& place, const Picture& p, float alpha)
    {
        uiPainter::texturedRect(place, getTexCoords(p, RectF(p.left, p.top, p.left + p.width, p.top + p.height)),
                                getTexture(p).texture.get(), tok::withAlpha(tok::Rgba(0xff, 0xff, 0xff, 0xff), alpha));
    }

    void drawPicture(const RectF& visible, unsigned height, const Picture& p, float alpha)
    {
        drawPictureAt(getPlace(visible, height, p), p, alpha);
    }

    /// Seconds since the tree was first shown; nothing for the still of reproducible frames (grown, the wave at
    /// phase 0, no sap and no mist)
    std::optional<float> getSeconds(const bool isStill)
    {
        if(isStill)
            return std::nullopt;
        const int frame = reg::value(reg::Key::ui_menu_tree_at);
        if(frame > 0)
            return static_cast<float>(frame) / STILL_FRAMES_PER_SECOND;
        if(devConfig::isReproducible())
            return std::nullopt;
        State& s = state();
        const Clock::time_point now = Clock::now();
        if(!s.firstShown)
            s.firstShown = now;
        return std::chrono::duration<float>(now - *s.firstShown).count();
    }

    /// What all layers of one frame share: the place of the canvas on the desktop, the screen height of the pictures,
    /// the time and the phase of the wave
    struct Frame
    {
        RectF visible;
        /// Units of the desktop per pixel of the canvas, pixels of the pictures per pixel of the canvas
        float scale, pictureScale;
        std::optional<float> seconds;
        float phaseCos, phaseSin;
        float alpha;

        PointF toDesktop(const PointF& canvas) const
        {
            return PointF(visible.left + canvas.x * scale, visible.top + canvas.y * scale);
        }
    };

    /// Point of a root between two of its points
    motion::RootPoint interpolate(const motion::RootPoint& a, const motion::RootPoint& b, float f)
    {
        return motion::RootPoint{a.pos + (b.pos - a.pos) * f, a.waveCos + (b.waveCos - a.waveCos) * f,
                                 a.waveSin + (b.waveSin - a.waveSin) * f,
                                 a.halfWidth + ((b.halfWidth - a.halfWidth) * f)};
    }

    /// The root as a band along its centre line at the phase of the wave, cut where it has grown to: each part of the
    /// band shows the part of the picture around the centre line at phase 0
    void drawRoot(const Frame& f, const Root& root, const Picture& picture)
    {
        const float grown =
          f.seconds ? motion::getGrownLength(root.start, root.duration, root.length, *f.seconds) : root.length;
        if(grown <= 0.f)
            return;
        std::vector<motion::RootPoint> points;
        std::vector<float> lengths;
        for(size_t i = 0; i < root.points.size(); ++i)
        {
            if(root.arcLengths[i] >= grown)
            {
                const float segment = root.arcLengths[i] - root.arcLengths[i - 1];
                points.push_back(interpolate(root.points[i - 1], root.points[i],
                                             segment > 0.f ? (grown - root.arcLengths[i - 1]) / segment : 0.f));
                lengths.push_back(grown);
                break;
            }
            points.push_back(root.points[i]);
            lengths.push_back(root.arcLengths[i]);
        }
        if(points.size() < 2)
            return;
        std::vector<PointF> still(points.size(), PointF(0.f, 0.f)), moved(points.size(), PointF(0.f, 0.f));
        for(size_t i = 0; i < points.size(); ++i)
        {
            still[i] = points[i].pos;
            moved[i] = motion::getPlace(points[i], f.phaseCos, f.phaseSin);
        }
        const std::vector<PointF> stillNormals = motion::getNormals(still);
        const std::vector<PointF> movedNormals = motion::getNormals(moved);
        const bool isGrowing = grown < root.arcLengths.back();
        const LoadedTexture& texture = getTexture(picture);
        const auto toTexture = [&](const PointF& canvas) {
            return PointF((picture.fileLeft + canvas.x * f.pictureScale - picture.left) / texture.width,
                          (picture.fileTop + canvas.y * f.pictureScale - picture.top) / texture.height);
        };
        std::vector<uiPainter::StripVertex> strip;
        strip.reserve(points.size() * 2);
        for(size_t i = 0; i < points.size(); ++i)
        {
            const float fade = isGrowing ? std::clamp((grown - lengths[i]) / GROW_FADE, 0.f, 1.f) : 1.f;
            const tok::Rgba color = tok::withAlpha(tok::Rgba(0xff, 0xff, 0xff, 0xff), f.alpha * fade);
            for(const float side : {1.f, -1.f})
            {
                const float offset = side * points[i].halfWidth;
                strip.push_back(uiPainter::StripVertex{f.toDesktop(moved[i] + movedNormals[i] * offset),
                                                       toTexture(still[i] + stillNormals[i] * offset), color});
            }
        }
        uiPainter::texturedStrip(strip, texture.texture.get());
    }

    /// A soft line along the path: a Gaussian across it of the deviation and the opacity at its centre, fading over the
    /// fade length at both ends
    void drawSoftLine(const Frame& f, const std::vector<PointF>& path, float deviation, float alpha, float fade)
    {
        const std::vector<float> lengths = motion::getArcLengths(path);
        const std::vector<PointF> normals = motion::getNormals(path);
        const float halfWidth = SOFT_EXTENT * deviation;
        std::vector<uiPainter::StripVertex> strip;
        strip.reserve(path.size() * 2);
        for(size_t i = 0; i < path.size(); ++i)
        {
            const float ends =
              math::smoothstep(0.f, fade, lengths[i]) * math::smoothstep(0.f, fade, lengths.back() - lengths[i]);
            const tok::Rgba color = tok::withAlpha(SAP_COLOR, alpha * ends * f.alpha);
            strip.push_back(
              uiPainter::StripVertex{f.toDesktop(path[i] + normals[i] * halfWidth), PointF(0.5f, 0.f), color});
            strip.push_back(
              uiPainter::StripVertex{f.toDesktop(path[i] - normals[i] * halfWidth), PointF(0.5f, 1.f), color});
        }
        uiPainter::texturedStrip(strip, getSoftTexture());
    }

    /// The pulse of sap on the path (pixels of the canvas) at the time: a line of the width with its glow
    void drawSap(const Frame& f, const motion::Pulse& pulse, const std::vector<PointF>& path,
                 const std::vector<float>& arcLengths, float width)
    {
        const std::optional<motion::Span> span = motion::getPulse(pulse, arcLengths.back(), *f.seconds);
        if(!span)
            return;
        const std::vector<PointF> part = motion::cutPolyline(path, arcLengths, *span);
        // The glow is the line blurred: a Gaussian of the same light, the line itself one as wide at half its height
        const float glowDeviation = std::sqrt((SAP_GLOW_BLUR * SAP_GLOW_BLUR) + (width * width / 12.f));
        const float glowPeak = width / (glowDeviation * std::sqrt(2.f * math::PI));
        drawSoftLine(f, part, glowDeviation, SAP_ALPHA * glowPeak, SAP_GLOW_BLUR);
        drawSoftLine(f, part, width / GAUSSIAN_FWHM, SAP_ALPHA, width);
    }

    /// The pulse of sap of the root: from its tip to the trunk, winding with the root
    void drawRootSap(const Frame& f, const motion::Pulse& pulse, const Root& root)
    {
        // A path of one point has no length to run along
        if(root.sapBegin < 0.f || root.sapFrom + 1 >= root.points.size())
            return;
        std::vector<PointF> path;
        path.reserve(root.points.size() - root.sapFrom);
        for(size_t i = root.points.size(); i-- > root.sapFrom;)
            path.push_back(motion::getPlace(root.points[i], f.phaseCos, f.phaseSin));
        drawSap(f, motion::Pulse{root.sapBegin, pulse.period, pulse.speed, pulse.length}, path,
                motion::getArcLengths(path), root.sapWidth);
    }

    void drawMist(const Frame& f, const MistParticle& m)
    {
        const std::optional<motion::MistState> state = motion::getMist(m.begin, m.duration, m.brightness, *f.seconds);
        if(!state || state->alpha <= 0.f)
            return;
        const PointF centre =
          f.toDesktop(motion::getPointAt(m.points, m.arcLengths, state->progress * m.arcLengths.back()));
        const motion::SoftDisc disc = motion::getSoftDisc(m.radius, m.blur);
        const float half = SOFT_EXTENT * disc.deviation * f.scale;
        uiPainter::texturedRect(RectF(centre.x - half, centre.y - half, centre.x + half, centre.y + half),
                                RectF(0.f, 0.f, 1.f, 1.f), getSoftTexture(),
                                tok::withAlpha(MIST_COLOR, state->alpha * disc.peak * f.alpha));
    }

    const Picture* findPicture(const std::map<std::string, Picture>& pictures, const std::string& name)
    {
        const auto it = pictures.find(name);
        return it == pictures.end() ? nullptr : &it->second;
    }
} // namespace

bool isEnabled()
{
    return reg::value(reg::Key::ui_menu_tree) != 0;
}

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

bool isContinued(const std::optional<Clock::time_point> lastDrawn, const Clock::time_point now)
{
    return lastDrawn && now >= *lastDrawn && now - *lastDrawn <= CONTINUE_WINDOW;
}

bool wasDrawnJustNow()
{
    return isContinued(state().lastDrawn, Clock::now());
}

bool draw(const RectF& visible, const float alpha, const bool isStill)
{
    if(!isShown())
        return false;
    Description& d = *getDescription();
    const std::map<std::string, Picture>* pictures = getPictures(d, visible);
    if(!pictures)
        return false;
    const unsigned height = state().loadedHeight;
    const std::optional<float> seconds = getSeconds(isStill);
    const float phase =
      seconds ?
        static_cast<float>(std::fmod(static_cast<double>(*seconds), d.wavePeriod) / d.wavePeriod * math::TWO_PI) :
        0.f;
    const Frame frame{visible,
                      getCanvasScale(d, visible),
                      static_cast<float>(height) / d.canvasHeight,
                      seconds,
                      std::cos(phase),
                      std::sin(phase),
                      alpha};
    // The roots in the order of the design (the side roots first), each with its sap, then the parts where one lies
    // above another
    for(const Root& root : d.roots)
    {
        if(const Picture* p = findPicture(*pictures, root.picture))
        {
            drawRoot(frame, root, *p);
            if(seconds)
                drawRootSap(frame, d.sap, root);
        }
    }
    for(const Weave& w : d.weaves)
    {
        const Root& root = d.roots[w.root];
        if(const Picture* p = findPicture(*pictures, root.picture))
        {
            const ScissorScope scissor(toDesktop(d, visible, w.rect));
            drawRoot(frame, root, *p);
        }
    }
    if(const Picture* p = findPicture(*pictures, "tree"))
        drawPicture(visible, height, *p, alpha);

    if(seconds)
    {
        for(const SapPath& path : d.branchSaps)
            drawSap(frame, motion::Pulse{path.begin, d.sap.period, d.sap.speed, d.sap.length}, path.points,
                    path.arcLengths, path.width);
        for(const MistParticle& m : d.mist)
            drawMist(frame, m);
    }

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
    state().lastDrawn = Clock::now();
    return true;
}

std::optional<std::array<RectF, 2>> getRootDecoration(const RectF& visible, const float frameBottom)
{
    if(!isShown())
        return std::nullopt;
    Description& d = *getDescription();
    const unsigned height = chooseHeight(d, visible.getHeight() * uiPainter::getScale());
    const std::map<std::string, Picture>& pictures = d.pictures[height];
    const Picture* left = findPicture(pictures, DECORATION_LEFT);
    const Picture* right = findPicture(pictures, DECORATION_RIGHT);
    if(!left || !right || d.decorationBottom <= 0.f)
        return std::nullopt;
    const float scale = getCanvasScale(d, visible);
    // The line of the design lies on the line of the frame, the right part keeps its distance to the right edge
    const float down = frameBottom - (visible.top + d.decorationBottom * scale);
    const float toRight = visible.right - (visible.left + d.canvasWidth * scale);
    const RectF atLeft(visible.left, visible.top + down, visible.right, visible.bottom + down);
    const RectF atRight(atLeft.left + toRight, atLeft.top, atLeft.right + toRight, atLeft.bottom);
    return std::array<RectF, 2>{getPlace(atLeft, height, *left), getPlace(atRight, height, *right)};
}

std::optional<CornerPlace> getCornerDecoration(const RectF& visible, const float frameBottom, const float contentLeft)
{
    if(!getRootDecoration(visible, frameBottom))
        return std::nullopt;
    Description& d = *getDescription();
    const unsigned height = chooseHeight(d, visible.getHeight() * uiPainter::getScale());
    const Picture* corner = findPicture(d.pictures[height], DECORATION_CORNER);
    if(!corner || d.cornerContentLeft <= 0.f)
        return std::nullopt;
    const float scale = getCanvasScale(d, visible);
    // The corner moves with the content and dives under the frame like the roots along the bottom
    const float down = frameBottom - (visible.top + d.decorationBottom * scale);
    const float right = contentLeft - (visible.left + d.cornerContentLeft * scale);
    const RectF moved(visible.left + right, visible.top + down, visible.right + right, visible.bottom + down);
    return CornerPlace{getPlace(moved, height, *corner), contentLeft + d.cornerRootsFrom * scale};
}

bool drawRootDecoration(const RectF& visible, const float frameBottom, const float contentBottom, const float alpha,
                        const std::optional<float> cornerContentLeft)
{
    const std::optional<std::array<RectF, 2>> places = getRootDecoration(visible, frameBottom);
    if(!places || std::min((*places)[0].top, (*places)[1].top) < contentBottom)
        return false;
    const std::map<std::string, Picture>* pictures = getPictures(*getDescription(), visible);
    if(!pictures)
        return false;
    const std::optional<CornerPlace> corner =
      cornerContentLeft ? getCornerDecoration(visible, frameBottom, *cornerContentLeft) : std::nullopt;
    const Picture& left = *findPicture(*pictures, DECORATION_LEFT);
    if(corner)
    {
        // Only the part of the roots along the bottom right of the corner
        const RectF& place = (*places)[0];
        const float cut = std::clamp(corner->rootsLeft, place.left, place.right);
        const float pictureCut = left.left + (cut - place.left) / place.getWidth() * left.width;
        uiPainter::texturedRect(
          RectF(cut, place.top, place.right, place.bottom),
          getTexCoords(left, RectF(pictureCut, left.top, left.left + left.width, left.top + left.height)),
          getTexture(left).texture.get(), tok::withAlpha(tok::Rgba(0xff, 0xff, 0xff, 0xff), alpha));
        drawPictureAt(corner->picture, *findPicture(*pictures, DECORATION_CORNER), alpha);
    } else
        drawPictureAt((*places)[0], left, alpha);
    drawPictureAt((*places)[1], *findPicture(*pictures, DECORATION_RIGHT), alpha);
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

bool hasSymbol(const Symbol symbol, const RectF& visible)
{
    Description* d = getDescription();
    const std::map<std::string, Picture>* pictures = d ? getPictures(*d, visible) : nullptr;
    const Picture* p = pictures ? findPicture(*pictures, "icons") : nullptr;
    return p && static_cast<float>(static_cast<unsigned>(symbol)) < std::round(p->width / std::max(p->height, 1.f));
}

void drawSymbol(const Symbol symbol, const RectF& visible, const float x, const float y, const tok::Rgba color,
                const float cellSize)
{
    Description* d = getDescription();
    if(!d)
        return;
    const std::map<std::string, Picture>* pictures = getPictures(*d, visible);
    const Picture* p = pictures ? findPicture(*pictures, "icons") : nullptr;
    if(!p)
        return;
    // The symbols stand side by side in square cells
    const float count = std::round(p->width / std::max(p->height, 1.f));
    const auto index = static_cast<float>(static_cast<unsigned>(symbol));
    if(index >= count)
        return;
    const float half = cellSize > 0.f ?
                         cellSize / 2.f :
                         p->height * visible.getHeight() / static_cast<float>(state().loadedHeight) / 2.f;
    uiPainter::texturedRect(RectF(x - half, y - half, x + half, y + half),
                            RectF(index / count, 0.f, (index + 1.f) / count, 1.f), getTexture(*p).texture.get(), color);
}

float getStartMarkSize(const float scale, const float lineHeight)
{
    constexpr float CELL = 56.f;
    constexpr float NUM_LINES = 1.4f;
    return std::max(CELL * scale, NUM_LINES * lineHeight);
}

void drawStartMark(const Symbol symbol, const RectF& visible, const float x, const float y, const unsigned playerColor,
                   const float alpha, const float size)
{
    constexpr float EDGE_ALPHA = 0.85f;
    constexpr float EDGE_PART = 1.f / 16.f;
    constexpr unsigned NUM_EDGE_STEPS = 8;
    constexpr float DOT_PART = 0.18f;
    const tok::Rgba color = tok::withAlpha(tok::fromArgb(playerColor), alpha);
    if(!hasSymbol(symbol, visible))
    {
        const float radius = DOT_PART * size;
        const RectF dot(x - radius, y - radius, x + radius, y + radius);
        uiPainter::fillRoundRect(dot, radius, color);
        uiPainter::strokeRoundRect(dot, radius, tok::LINE_WIDTH, tok::withAlpha(tok::INK, EDGE_ALPHA * alpha));
        return;
    }
    // The edge, dark for most colours and light for dark ones: the symbol drawn in it a little to each side
    const float edge = std::max(1.f, EDGE_PART * size);
    const tok::Rgba edgeColor = tok::withAlpha(tok::fromArgb(uiTheme::getTextColorOn(playerColor)), EDGE_ALPHA * alpha);
    for(unsigned step = 0; step < NUM_EDGE_STEPS; ++step)
    {
        const float angle = 2.f * math::PI * static_cast<float>(step) / static_cast<float>(NUM_EDGE_STEPS);
        drawSymbol(symbol, visible, x + edge * std::cos(angle), y + edge * std::sin(angle), edgeColor, size);
    }
    drawSymbol(symbol, visible, x, y, color, size);
}

void reload()
{
    releaseGl(true);
    state().isLoaded = false;
}

} // namespace graphicsMod::uiMenuTree
