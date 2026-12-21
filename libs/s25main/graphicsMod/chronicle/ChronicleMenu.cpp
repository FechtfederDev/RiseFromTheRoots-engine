// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/chronicle/ChronicleMenu.h"
#include "ListDir.h"
#include "Loader.h"
#include "RttrConfig.h"
#include "enum_cast.hpp"
#include "files.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/chronicle/ChronicleEffects.h"
#include "graphicsMod/chronicle/ChronicleGhosts.h"
#include "graphicsMod/chronicle/ChronicleOutline.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/ui/UiMenus.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/EnumArray.h"
#include "helpers/EnumRange.h"
#include "gameData/BuildingConsts.h"
#include "gameData/MapConsts.h"
#include "gameData/NationConsts.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_BitmapBase.h"
#include "libsiedler2/ColorBGRA.h"
#include "s25util/strAlgos.h"
#include <boost/nowide/fstream.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

namespace graphicsMod::chronicleMenu {

namespace {
    namespace tok = uiTokens;
    using chronicle::Chronicle;
    using uiPainter::RectF;
    using uiPainter::Segment;

    // Course of a cycle in seconds
    constexpr float CHRONICLE_FADE_IN = 0.5f;
    constexpr float CHRONICLE_DURATION = 60.f;
    constexpr float CHRONICLE_HOLD = 4.f;
    constexpr float CHRONICLE_FADE = 2.5f;

    /// Room of the chronicle in parts of the desktop: right of the buttons at the left edge, which end
    /// at 240 of 800 (220 wide), from below the frame at the top to above the frieze of the status line; the title
    /// stays left of it
    constexpr float ROOM_LEFT = 0.34f;
    constexpr float ROOM_RIGHT = 0.975f;
    constexpr float ROOM_TOP = 0.05f;
    constexpr float ROOM_BOTTOM = 0.92f;
    /// In the layouts 1 and 2 the HQ, where the chronicle starts, stays at this part of the width of the room. The
    /// drawing may run past the right edge by this factor of the room that is left
    constexpr float HQ_ROOM_X = 0.55f;
    constexpr float RIGHT_CLIP = 1.5f;
    /// The growing zoom looks ahead this part of the course of the chronicle and starts at most this many times
    /// larger than the final fit
    constexpr float ZOOM_LOOKAHEAD = 0.12f;
    constexpr float ZOOM_START_MAX = 3.f;
    constexpr unsigned ZOOM_SAMPLES = 24;
    /// Free nodes around the largest extent of the border
    constexpr float MARGIN_NODES = 2.f;
    /// A node of the map is at least this many screen pixels wide, so the drawing stays legible in a small room (the
    /// Steam Deck); the camera then follows the newest sites, weighted over this part of the course before and after
    /// the frame shown, the HQ with this weight, and the drawing fades out over this part of the room at its edges
    constexpr float MIN_NODE_PIXELS = 20.f;
    /// A node is at least this part of the height of the room wide, so the drawing fills a large room: a wide realm
    /// is followed by the camera rather than drawn small
    constexpr float MIN_NODE_ROOM_HEIGHT = 1.f / 20.f;
    constexpr float FOCUS_SPREAD = 0.08f;
    constexpr float FOCUS_HQ_WEIGHT = 0.05f;
    constexpr float EDGE_FADE = 0.1f;

    /// Parts of the course of the chronicle a road needs to grow, an outline to be traced and something gone to fade
    constexpr float GROW = 0.02f;
    constexpr float TRACE = 0.03f;
    constexpr float FADE = 0.02f;
    /// Parts of the course a new border needs to grow out and the light on a finished building to fade
    constexpr float BORDER_GROW = 0.012f;
    constexpr float LIGHT = 0.045f;
    /// The outline of a finished building glows like fresh gilding for this part of the light, the tip of the burin
    /// tracing a new site is a spark of this radius (pixels of the world)
    constexpr float GILDING = 0.6f;
    constexpr float BURIN_RADIUS = 14.f;
    constexpr tok::Rgba GOLD(0xf6, 0xd0, 0x8a, 0xff);
    /// Opacity of the threads between the flags away from their wandering light
    constexpr float THREAD_ALPHA = 0.16f;
    /// Opacities as in the plan of the temple: finished buildings like its outline, sites like its construction lines
    constexpr float BUILDING_ALPHA = 0.6f;
    constexpr float SITE_ALPHA = 0.3f;
    constexpr float ROAD_ALPHA = 0.45f;
    constexpr float FLAG_ALPHA = 0.7f;
    constexpr float BORDER_ALPHA = 0.8f;
    constexpr float CARRIER_ALPHA = 0.85f;
    /// Sizes in pixels of the world
    constexpr float FLAG_HEIGHT = 14.f;
    /// Simplification of the outlines of the buildings (pixels of the graphics)
    constexpr float OUTLINE_TOLERANCE = 1.5f;
    /// First picture of the buildings in the nation archives, five per building type (as Loader::getBuildingTex)
    constexpr unsigned BUILDING_PICTURES = 250;
    constexpr unsigned PICTURES_PER_BUILDING = 5;

    float clamp01(float v) { return std::clamp(v, 0.f, 1.f); }

    /// Outline of a building around its node in pixels of the world, empty if the graphics are missing
    using Outlines = helpers::EnumArray<std::vector<PointF>, BuildingType>;

    using Pictures = helpers::EnumArray<chronicleGhosts::Picture, BuildingType>;
    /// The outlines of the buildings of a nation and their pictures as faint shapes
    struct Graphics
    {
        Outlines outlines;
        Pictures pictures;
    };

    /// The opaque pixels of the buildings of the nation: the original nations from the local S2 files, the others
    /// (Babylonians) from the archive shipped with RttR
    Graphics loadGraphics(Nation nation)
    {
        Graphics graphics;
        Outlines& outlines = graphics.outlines;
        const std::string shortName(NationNames[nation], 0, 3);
        // Same places and spelling as Loader::getNationResourcesSource
        const bool isNative = rttr::enumCast(nation) < NUM_NATIVE_NATIONS;
        const auto path = isNative ?
                            RTTRCONFIG.expandPath(s25::folders::mbob) / s25util::toUpper(shortName + "_Z.LST") :
                            RTTRCONFIG.expandPath(s25::folders::assetsNations) / NationNames[nation]
                              / s25util::toLower(shortName + "_Z.LST");
        libsiedler2::Archiv archive;
        if(!LOADER.load(archive, path, LOADER.getPaletteN("pal5")))
            return graphics;
        for(const auto type : helpers::enumRange<BuildingType>())
        {
            // The charburner has its own archive: drawn as a house
            if(type == BuildingType::Charburner)
                continue;
            const auto* bmp = dynamic_cast<const libsiedler2::ArchivItem_BitmapBase*>(
              archive.get(BUILDING_PICTURES + rttr::enumCast(type) * PICTURES_PER_BUILDING));
            if(!bmp || bmp->getWidth() == 0 || bmp->getHeight() == 0)
                continue;
            chronicle::Mask mask;
            mask.width = bmp->getWidth();
            mask.height = bmp->getHeight();
            mask.pixels.resize(mask.width * mask.height);
            for(unsigned y = 0; y < mask.height; ++y)
                for(unsigned x = 0; x < mask.width; ++x)
                    mask.pixels[y * mask.width + x] = bmp->getPixel(x, y).getAlpha() != 0;
            std::vector<PointF> outline = chronicle::traceOutline(mask, OUTLINE_TOLERANCE);
            const PointF origin(bmp->getNx(), bmp->getNy());
            for(PointF& pt : outline)
                pt -= origin;
            outlines[type] = std::move(outline);
            graphics.pictures[type] = chronicleGhosts::makePicture(*bmp);
        }
        return graphics;
    }

    /// A house as a sign for a building without graphics: wider for larger buildings
    std::vector<PointF> getHouse(BuildingType type)
    {
        float width = 30.f;
        switch(BUILDING_SIZE[type])
        {
            case BuildingQuality::Hut: width = 24.f; break;
            case BuildingQuality::Mine: width = 28.f; break;
            case BuildingQuality::Castle:
            case BuildingQuality::Harbor: width = 44.f; break;
            default: break;
        }
        const float half = width / 2.f, wall = width * 0.6f, roof = width * 0.45f;
        return {PointF(-half, 0.f), PointF(-half, -wall), PointF(0.f, -wall - roof), PointF(half, -wall),
                PointF(half, 0.f)};
    }

    /// Fits pixels of the world into the room
    struct Fit
    {
        float left = 0.f, top = 0.f, size = 1.f;
        RectF world{0.f, 0.f, 0.f, 0.f};

        PointF operator()(PointF pt) const noexcept
        {
            return PointF(left + ((pt.x - world.left) * size), top + ((pt.y - world.top) * size));
        }
    };

    /// Extent in pixels of the world of the borders sampled up to a game frame (the HQ if there is none yet)
    RectF getExtent(const Chronicle& c, float gf)
    {
        RectF world(1e9f, 1e9f, -1e9f, -1e9f);
        for(const chronicle::Sample& s : c.borders)
        {
            if(static_cast<float>(s.gf) > gf)
                break;
            for(const MapPoint pt : s.points)
            {
                const PointF p = chronicle::getWorldPos(pt);
                world = RectF(std::min(world.left, p.x), std::min(world.top, p.y), std::max(world.right, p.x),
                              std::max(world.bottom, p.y));
            }
        }
        if(world.left > world.right)
        {
            const PointF hq = chronicle::getWorldPos(c.hq);
            world = RectF(hq.x, hq.y, hq.x, hq.y);
        }
        return RectF(world.left - (MARGIN_NODES * TR_W), world.top - (MARGIN_NODES * TR_H * 2.f),
                     world.right + (MARGIN_NODES * TR_W), world.bottom + (MARGIN_NODES * TR_H));
    }

    Fit makeFit(const RectF& world, const RectF& room)
    {
        Fit fit;
        fit.world = world;
        fit.size = std::min(room.getWidth() / world.getWidth(), room.getHeight() / world.getHeight());
        fit.left = (room.left + room.right - (world.getWidth() * fit.size)) / 2.f;
        fit.top = (room.top + room.bottom - (world.getHeight() * fit.size)) / 2.f;
        return fit;
    }

    /// 0 the whole chronicle fits into the room, 1 the HQ at a fixed place, 2 that with the camera following the growth
    int getLayout()
    {
        static const reg::Entry* const entry = reg::find("ui_menu_chronicle_full");
        return entry ? reg::value(reg::keyOf(*entry)) : 0;
    }

    /// The layouts 1 and 2 put the HQ at a fixed place: horizontally at HQ_ROOM_X of the room, vertically where the
    /// whole chronicle centred in the room has it
    PointF getAnchor(const Chronicle& c, const RectF& room)
    {
        const Fit centred = makeFit(getExtent(c, static_cast<float>(c.endGf)), room);
        return PointF(room.left + (room.getWidth() * HQ_ROOM_X), centred(chronicle::getWorldPos(c.hq)).y);
    }

    /// Fits the world into the room with the HQ at the anchor; the right edge may be cut off
    Fit makeAnchoredFit(const Chronicle& c, const RectF& world, const RectF& room)
    {
        const PointF hq = chronicle::getWorldPos(c.hq);
        const PointF anchor = getAnchor(c, room);
        const auto ratio = [](float avail, float need) { return need > 0.f ? avail / need : 1e9f; };
        Fit fit;
        fit.world = world;
        fit.size =
          std::min({ratio(anchor.x - room.left, hq.x - world.left),
                    ratio(room.right - anchor.x, world.right - hq.x) * RIGHT_CLIP,
                    ratio(anchor.y - room.top, hq.y - world.top), ratio(room.bottom - anchor.y, world.bottom - hq.y)});
        fit.left = anchor.x - ((hq.x - world.left) * fit.size);
        fit.top = anchor.y - ((hq.y - world.top) * fit.size);
        return fit;
    }

    Fit makeLayoutFit(const Chronicle& c, const RectF& world, const RectF& room)
    {
        return getLayout() != 0 ? makeAnchoredFit(c, world, room) : makeFit(world, room);
    }

    /// The whole chronicle fits
    Fit getFit(const Chronicle& c, const RectF& room)
    {
        return makeLayoutFit(c, getExtent(c, static_cast<float>(c.endGf)), room);
    }

    /// The camera follows the growing border: the extent is averaged over the next stretch of the course, so the scale
    /// only ever shrinks, changes smoothly and the drawing still fits (the average of later, larger extents is larger
    /// than the extent now)
    Fit getGrowingFit(const Chronicle& c, float gf, const RectF& room)
    {
        const float end = static_cast<float>(c.endGf);
        const float look = ZOOM_LOOKAHEAD * end;
        const Fit last = getFit(c, room);
        RectF sum(0.f, 0.f, 0.f, 0.f);
        for(unsigned i = 0; i < ZOOM_SAMPLES; ++i)
        {
            const float t = std::min(end, gf + (look * static_cast<float>(i) / static_cast<float>(ZOOM_SAMPLES - 1)));
            const RectF e = getExtent(c, t);
            sum = RectF(sum.left + e.left, sum.top + e.top, sum.right + e.right, sum.bottom + e.bottom);
        }
        const float n = static_cast<float>(ZOOM_SAMPLES);
        const RectF world(sum.left / n, sum.top / n, sum.right / n, sum.bottom / n);
        Fit fit = makeLayoutFit(c, world, room);
        // Not further in than a limit, around the same centre (the HQ in the layouts 1 and 2)
        const float maxSize = last.size * ZOOM_START_MAX;
        if(fit.size > maxSize)
        {
            if(getLayout() != 0)
            {
                const PointF hq = chronicle::getWorldPos(c.hq);
                const PointF anchor = getAnchor(c, room);
                fit.size = maxSize;
                fit.left = anchor.x - ((hq.x - world.left) * fit.size);
                fit.top = anchor.y - ((hq.y - world.top) * fit.size);
            } else
            {
                fit.size = maxSize;
                fit.left = (room.left + room.right - (world.getWidth() * fit.size)) / 2.f;
                fit.top = (room.top + room.bottom - (world.getHeight() * fit.size)) / 2.f;
            }
        }
        return fit;
    }

    /// Index of the chronicle shown in still and reproducible frames
    unsigned getScene()
    {
        static const reg::Entry* const entry = reg::find("ui_menu_chronicle_nr");
        return entry ? static_cast<unsigned>(reg::value(reg::keyOf(*entry))) : 0u;
    }

    /// Part of a polyline from its start, as long as the part of its length
    /// Adds the part (0..1) of the polyline, returns where it ends
    PointF addPolyline(std::vector<Segment>& out, const std::vector<PointF>& pts, float part, bool isClosed,
                       float width, tok::Rgba color)
    {
        if(pts.size() < 2 || part <= 0.f || color.a == 0)
            return pts.empty() ? PointF(0.f, 0.f) : pts.front();
        const size_t numEdges = isClosed ? pts.size() : pts.size() - 1;
        float total = 0.f;
        for(size_t i = 0; i < numEdges; ++i)
        {
            const PointF d = pts[(i + 1) % pts.size()] - pts[i];
            total += std::hypot(d.x, d.y);
        }
        float remaining = clamp01(part) * total;
        for(size_t i = 0; i < numEdges && remaining > 0.f; ++i)
        {
            const PointF a = pts[i], b = pts[(i + 1) % pts.size()];
            const float length = std::hypot(b.x - a.x, b.y - a.y);
            const float share = length > 0.f ? std::min(1.f, remaining / length) : 1.f;
            remaining -= length;
            out.push_back(Segment{a, a + (b - a) * share, width, color});
        }
        return out.back().b;
    }

    /// A spark of light: where the burin traces a new site
    struct Spark
    {
        PointF pos;
        float alpha;
    };

    struct State
    {
        bool isLoaded = false;
        std::vector<Chronicle> chronicles;
        std::vector<Graphics> graphics;
        unsigned current = 0;
        std::optional<std::chrono::steady_clock::time_point> start;
        unsigned cycle = 0;
    };
    State& state()
    {
        static State s;
        return s;
    }

    void load(State& s)
    {
        s.isLoaded = true;
        for(const auto& path : listDir(RTTRCONFIG.expandPath(s25::folders::chronicles), "chronicle"))
        {
            boost::nowide::ifstream in(path);
            if(std::optional<Chronicle> c = chronicle::parse(in))
            {
                s.graphics.push_back(loadGraphics(c->nation));
                s.chronicles.push_back(std::move(*c));
            }
        }
    }

    bool isEnabled()
    {
        static const reg::Entry* const entry = reg::find("ui_menu_chronicle");
        return entry && reg::value(reg::keyOf(*entry)) != 0;
    }

    /// Fixed point of the cycle in per cent for still frames, 0 if it runs
    int getStill()
    {
        static const reg::Entry* const entry = reg::find("ui_menu_chronicle_at");
        return entry ? reg::value(reg::keyOf(*entry)) : 0;
    }

    /// The effects of the chronicle are on: borders growing out, lights and threads
    bool hasEffects()
    {
        static const reg::Entry* const entry = reg::find("ui_menu_chronicle_fx");
        return entry && reg::value(reg::keyOf(*entry)) != 0;
    }

    /// Point of the world the camera looks at when the drawing is larger than the room: the sites placed around the
    /// frame, the nearer in time the more, and a little the HQ; it moves smoothly with the frame
    PointF getFocus(const Chronicle& c, float gf)
    {
        const float spread = FOCUS_SPREAD * std::max(1.f, static_cast<float>(c.endGf));
        PointF sum = chronicle::getWorldPos(c.hq) * FOCUS_HQ_WEIGHT;
        float weights = FOCUS_HQ_WEIGHT;
        for(const chronicle::Building& b : c.buildings)
        {
            const float dt = (static_cast<float>(b.siteGf) - gf) / spread;
            if(std::abs(dt) > 3.f)
                continue;
            const float w = std::exp(-0.5f * dt * dt);
            sum += chronicle::getWorldPos(b.pos) * w;
            weights += w;
        }
        return sum / weights;
    }

    /// The fit of the layout, or at least the legible scale around the focus if that is larger; isZoomed tells which
    Fit chooseFit(const Chronicle& c, float gf, const RectF& room, bool isGrowing, float scale,
                  bool* isZoomed = nullptr)
    {
        Fit fit = isGrowing ? getGrowingFit(c, gf, room) : getFit(c, room);
        const float minSize =
          std::max(MIN_NODE_PIXELS / std::max(scale, 0.01f), MIN_NODE_ROOM_HEIGHT * room.getHeight())
          / static_cast<float>(TR_W);
        if(isZoomed)
            *isZoomed = fit.size < minSize;
        if(fit.size >= minSize)
            return fit;
        // The view stays on the whole drawing: the focus no closer to its edge than half the room
        const RectF world = getExtent(c, static_cast<float>(c.endGf));
        const float halfW = room.getWidth() / 2.f / minSize, halfH = room.getHeight() / 2.f / minSize;
        const auto keepIn = [](float v, float lo, float hi) {
            return lo < hi ? std::clamp(v, lo, hi) : (lo + hi) / 2.f;
        };
        const PointF focus = getFocus(c, gf);
        const PointF centre(keepIn(focus.x, world.left + halfW, world.right - halfW),
                            keepIn(focus.y, world.top + halfH, world.bottom - halfH));
        fit.world = world;
        fit.size = minSize;
        fit.left = ((room.left + room.right) / 2.f) - ((centre.x - world.left) * minSize);
        fit.top = ((room.top + room.bottom) / 2.f) - ((centre.y - world.top) * minSize);
        return fit;
    }

    /// Opacity of a point of the drawing by its distance to the edge of the room: fading out over its margin
    float getEdgeAlpha(const RectF& room, const PointF& pt)
    {
        const float margin = EDGE_FADE * std::min(room.getWidth(), room.getHeight());
        const float d = std::min({pt.x - room.left, room.right - pt.x, pt.y - room.top, room.bottom - pt.y});
        return clamp01(d / std::max(margin, 1e-3f));
    }

    std::vector<Segment> makeSegments(const Chronicle& c, const Outlines& outlines, float gf, const RectF& room,
                                      float alpha, float scale, bool isGrowing = false,
                                      std::vector<Spark>* sparks = nullptr)
    {
        std::vector<Segment> out;
        if(alpha <= 0.f)
            return out;
        bool isZoomed = false;
        const Fit fit = chooseFit(c, gf, room, isGrowing, scale, &isZoomed);
        const float pixel = std::max(1.f, std::round(tok::LINE_WIDTH * scale)) / scale;
        const float course = std::max(1.f, static_cast<float>(c.endGf));
        // Part of the course since a game frame (0 before it)
        const auto since = [&](unsigned startGf) {
            return startGf == chronicle::NEVER || gf < static_cast<float>(startGf) ?
                     -1.f :
                     (gf - static_cast<float>(startGf)) / course;
        };
        // Opacity of something gone at a game frame: fading out
        const auto stay = [&](unsigned goneGf) {
            const float gone = since(goneGf);
            return gone < 0.f ? 1.f : 1.f - clamp01(gone / FADE);
        };

        // The border, dotted, growing out of a new military building
        for(const chronicleEffects::BorderDot& dot :
            chronicleEffects::getGrowingBorder(c, gf, hasEffects() ? BORDER_GROW * course : 0.f))
        {
            const PointF p = fit(chronicle::getWorldPos(dot.pt));
            out.push_back(Segment{p, p, pixel * 2.f, tok::withAlpha(tok::ACCENT, BORDER_ALPHA * dot.alpha * alpha)});
        }

        // Roads grow from their start flag
        for(const chronicle::Road& road : c.roads)
        {
            const float built = since(road.builtGf);
            if(built < 0.f)
                continue;
            std::vector<PointF> pts;
            pts.reserve(road.points.size());
            for(const MapPoint pt : road.points)
                pts.push_back(fit(chronicle::getWorldPos(pt)));
            addPolyline(out, pts, built / GROW, false, pixel,
                        tok::withAlpha(tok::ORNAMENT, ROAD_ALPHA * stay(road.goneGf) * alpha));
        }

        // Flags as short poles
        for(const chronicle::Flag& flag : c.flags)
        {
            if(since(flag.placedGf) < 0.f)
                continue;
            const PointF p = fit(chronicle::getWorldPos(flag.pos));
            out.push_back(Segment{p, PointF(p.x, p.y - (FLAG_HEIGHT * fit.size)), pixel,
                                  tok::withAlpha(tok::ORNAMENT, FLAG_ALPHA * stay(flag.goneGf) * alpha)});
        }

        // Buildings: the outline traced when the site is placed, stronger when finished
        for(const chronicle::Building& b : c.buildings)
        {
            const float placed = b.siteGf == 0 ? 1.f : since(b.siteGf);
            if(placed < 0.f)
                continue;
            const std::vector<PointF>& outline = outlines[b.type].empty() ? getHouse(b.type) : outlines[b.type];
            const PointF origin = chronicle::getWorldPos(b.pos);
            std::vector<PointF> pts;
            pts.reserve(outline.size());
            for(const PointF& pt : outline)
                pts.push_back(fit(origin + pt));
            const float done = since(b.doneGf);
            const bool isDone = done >= 0.f;
            const float buildingAlpha = (isDone ? BUILDING_ALPHA : SITE_ALPHA) * stay(b.goneGf) * alpha;
            const bool isClosed = !outlines[b.type].empty();
            const float traced = b.siteGf == 0 ? 1.f : placed / TRACE;
            const PointF tip =
              addPolyline(out, pts, traced, isClosed, pixel, tok::withAlpha(tok::ORNAMENT, buildingAlpha));
            if(!sparks)
                continue;
            if(traced < 1.f)
                sparks->push_back(Spark{tip, alpha * std::sin(math::PI * std::sqrt(traced))});
            // Fresh gilding: the finished outline in gold, a wider soft one under it, cooling to bronze
            const float gilding = isDone ? 1.f - clamp01(done / (LIGHT * GILDING)) : 0.f;
            if(gilding > 0.f)
            {
                addPolyline(out, pts, 1.f, isClosed, pixel * 3.f, tok::withAlpha(GOLD, 0.25f * gilding * alpha));
                addPolyline(out, pts, 1.f, isClosed, pixel * 1.5f, tok::withAlpha(GOLD, gilding * alpha));
            }
        }

        // Carriers as points
        const tok::Rgba carrier = tok::withAlpha(tok::TEXT, CARRIER_ALPHA * alpha);
        for(const PointF& pt : chronicle::getCarriers(c, gf))
        {
            const PointF p = fit(pt);
            out.push_back(Segment{p, p, pixel * 2.f, carrier});
        }
        // Zoomed in, the drawing fades out towards the edges of the room and stops at them
        if(isZoomed)
        {
            std::vector<Segment> shown;
            shown.reserve(out.size());
            for(Segment& seg : out)
            {
                const float edge = std::min(getEdgeAlpha(room, seg.a), getEdgeAlpha(room, seg.b));
                if(edge <= 0.f)
                    continue;
                seg.color = tok::withAlpha(seg.color, edge);
                shown.push_back(seg);
            }
            out.swap(shown);
        }
        return out;
    }
} // namespace

float getCycleSeconds()
{
    return CHRONICLE_DURATION + CHRONICLE_HOLD + CHRONICLE_FADE;
}

Phase getPhase(float seconds)
{
    Phase p;
    const float t = std::fmod(std::max(0.f, seconds), getCycleSeconds());
    p.chronicleProgress = clamp01(t / CHRONICLE_DURATION);
    p.chronicleAlpha =
      clamp01(t / CHRONICLE_FADE_IN) * (1.f - clamp01((t - CHRONICLE_DURATION - CHRONICLE_HOLD) / CHRONICLE_FADE));
    return p;
}

bool isShown()
{
    if(!uiTheme::isActive() || !isEnabled())
        return false;
    State& s = state();
    if(!s.isLoaded)
        load(s);
    return !s.chronicles.empty();
}

int getButtonColumnLeft(int originalLeft)
{
    return isShown() ? BUTTON_COLUMN_LEFT : originalLeft;
}

RectF getRoom(const RectF& desktop)
{
    return RectF(desktop.left + (desktop.getWidth() * ROOM_LEFT), desktop.top + (desktop.getHeight() * ROOM_TOP),
                 desktop.left + (desktop.getWidth() * ROOM_RIGHT), desktop.top + (desktop.getHeight() * ROOM_BOTTOM));
}

std::vector<Segment> getSegments(const Chronicle& chronicle, float gf, const RectF& room, float alpha, float scale)
{
    return makeSegments(chronicle, Outlines{}, gf, room, alpha, scale);
}

float getZoom(const chronicle::Chronicle& chronicle, float gf, const RectF& room, bool isGrowing)
{
    return (isGrowing ? getGrowingFit(chronicle, gf, room) : getFit(chronicle, room)).size;
}

RectF getShownWorld(const Chronicle& chronicle, float gf, const RectF& room, bool isGrowing, float scale)
{
    const Fit fit = chooseFit(chronicle, gf, room, isGrowing, scale);
    const auto toWorld = [&fit](float x, float y) {
        return PointF(fit.world.left + ((x - fit.left) / fit.size), fit.world.top + ((y - fit.top) / fit.size));
    };
    const PointF topLeft = toWorld(room.left, room.top), bottomRight = toWorld(room.right, room.bottom);
    return RectF(topLeft.x, topLeft.y, bottomRight.x, bottomRight.y);
}

bool draw(const RectF& room, float alpha)
{
    if(!isShown())
        return false;
    State& s = state();

    // Seconds into the cycle: fixed for still frames, the whole chronicle for reproducible frames
    const int still = getStill();
    float seconds;
    if(still > 0)
        seconds = getCycleSeconds() * static_cast<float>(still) / 100.f;
    else if(devConfig::isReproducible())
        seconds = getCycleSeconds() - CHRONICLE_HOLD - CHRONICLE_FADE;
    else
    {
        const auto now = std::chrono::steady_clock::now();
        if(!s.start)
            s.start = now;
        seconds = std::chrono::duration<float>(now - *s.start).count();
        // The next chronicle for each cycle
        const auto cycle = static_cast<unsigned>(seconds / getCycleSeconds());
        if(cycle != s.cycle)
        {
            s.cycle = cycle;
            s.current = (s.current + 1) % s.chronicles.size();
        }
    }
    // A fixed chronicle for still and reproducible frames
    if(still > 0 || devConfig::isReproducible())
        s.current = getScene() % static_cast<unsigned>(s.chronicles.size());

    const Phase phase = getPhase(seconds);
    if(phase.chronicleAlpha > 0.f)
    {
        const Chronicle& c = s.chronicles[s.current];
        const float gf = phase.chronicleProgress * static_cast<float>(c.endGf);
        const bool isGrowing = getLayout() == 2;
        const float shown = phase.chronicleAlpha * alpha;
        const float scale = uiPainter::getScale();
        bool isZoomed = false;
        const Fit fit = chooseFit(c, gf, room, isGrowing, scale, &isZoomed);
        // Zoomed in, nothing is drawn beyond the room
        std::optional<uiPainter::ScissorScope> clip;
        if(isZoomed)
            clip.emplace(room);
        // Threads behind the drawing, the lights of finished buildings over it
        if(hasEffects())
        {
            chronicleEffects::drawThreads(c, gf, seconds, fit, fit.size,
                                          tok::withAlpha(tok::ORNAMENT, THREAD_ALPHA * shown), scale);
        }
        const Graphics& graphics = s.graphics[s.current];
        if(chronicleGhosts::isOn())
        {
            chronicleGhosts::draw(
              c, gf, [&graphics](BuildingType type) noexcept { return &graphics.pictures[type]; }, fit, shown);
        }
        std::vector<Spark> sparks;
        uiPainter::lines(
          makeSegments(c, graphics.outlines, gf, room, shown, scale, isGrowing, hasEffects() ? &sparks : nullptr));
        for(const Spark& spark : sparks)
        {
            uiPainter::glow(spark.pos, BURIN_RADIUS * fit.size, tok::withAlpha(GOLD, 0.8f * spark.alpha));
            uiPainter::glow(spark.pos, 2.f / scale, tok::withAlpha(GOLD, spark.alpha));
        }
        if(hasEffects())
            chronicleEffects::drawLights(c, gf, LIGHT * std::max(1.f, static_cast<float>(c.endGf)), fit, fit.size,
                                         shown, scale);
    }
    return true;
}

} // namespace graphicsMod::chronicleMenu
