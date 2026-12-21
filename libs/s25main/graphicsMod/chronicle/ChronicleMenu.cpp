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
    constexpr float TEMPLE_DELAY = 0.15f;
    constexpr float TEMPLE_TRACE = 2.4f;
    constexpr float TEMPLE_HOLD = 2.f;
    constexpr float TEMPLE_FADE = 1.f;
    constexpr float CHRONICLE_FADE_IN = 0.5f;
    constexpr float CHRONICLE_DURATION = 60.f;
    constexpr float CHRONICLE_HOLD = 4.f;
    constexpr float CHRONICLE_FADE = 2.5f;

    /// Room of the temple and the chronicle in parts of the desktop: right of the buttons at the left edge, which end
    /// at 240 of 800 (220 wide), from below the frame at the top to above the frieze of the status line; the title
    /// stays left of it
    constexpr float ROOM_LEFT = 0.34f;
    constexpr float ROOM_RIGHT = 0.975f;
    constexpr float ROOM_TOP = 0.05f;
    constexpr float ROOM_BOTTOM = 0.92f;
    /// Free nodes around the largest extent of the border
    constexpr float MARGIN_NODES = 2.f;

    /// Parts of the course of the chronicle a road needs to grow, an outline to be traced and something gone to fade
    constexpr float GROW = 0.02f;
    constexpr float TRACE = 0.03f;
    constexpr float FADE = 0.02f;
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

    /// The opaque pixels of the buildings of the nation in the local S2 files (only the original nations)
    Outlines loadOutlines(Nation nation)
    {
        Outlines outlines;
        if(rttr::enumCast(nation) >= NUM_NATIVE_NATIONS)
            return outlines;
        const auto fileName = s25util::toUpper(std::string(NationNames[nation], 0, 3) + "_Z.LST");
        libsiedler2::Archiv archive;
        if(!LOADER.load(archive, RTTRCONFIG.expandPath(s25::folders::mbob) / fileName, LOADER.getPaletteN("pal5")))
            return outlines;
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
        }
        return outlines;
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

        PointF operator()(PointF pt) const
        {
            return PointF(left + ((pt.x - world.left) * size), top + ((pt.y - world.top) * size));
        }
    };

    Fit getFit(const Chronicle& c, const RectF& room)
    {
        RectF world(1e9f, 1e9f, -1e9f, -1e9f);
        for(const chronicle::Sample& s : c.borders)
            for(const MapPoint pt : s.points)
            {
                const PointF p = chronicle::getWorldPos(pt);
                world = RectF(std::min(world.left, p.x), std::min(world.top, p.y), std::max(world.right, p.x),
                              std::max(world.bottom, p.y));
            }
        if(world.left > world.right)
        {
            const PointF hq = chronicle::getWorldPos(c.hq);
            world = RectF(hq.x, hq.y, hq.x, hq.y);
        }
        world = RectF(world.left - (MARGIN_NODES * TR_W), world.top - (MARGIN_NODES * TR_H * 2.f),
                      world.right + (MARGIN_NODES * TR_W), world.bottom + (MARGIN_NODES * TR_H));
        Fit fit;
        fit.world = world;
        fit.size = std::min(room.getWidth() / world.getWidth(), room.getHeight() / world.getHeight());
        fit.left = (room.left + room.right - (world.getWidth() * fit.size)) / 2.f;
        fit.top = (room.top + room.bottom - (world.getHeight() * fit.size)) / 2.f;
        return fit;
    }

    /// Part of a polyline from its start, as long as the part of its length
    void addPolyline(std::vector<Segment>& out, const std::vector<PointF>& pts, float part, bool isClosed, float width,
                     tok::Rgba color)
    {
        if(pts.size() < 2 || part <= 0.f || color.a == 0)
            return;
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
    }

    struct State
    {
        bool isLoaded = false;
        std::vector<Chronicle> chronicles;
        std::vector<Outlines> outlines;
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
                s.outlines.push_back(loadOutlines(c->nation));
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

    std::vector<Segment> makeSegments(const Chronicle& c, const Outlines& outlines, float gf, const RectF& room,
                                      float alpha, float scale)
    {
        std::vector<Segment> out;
        if(alpha <= 0.f)
            return out;
        const Fit fit = getFit(c, room);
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

        // The border, dotted
        if(const chronicle::Sample* border = chronicle::findSample(c.borders, static_cast<unsigned>(gf)))
        {
            const tok::Rgba color = tok::withAlpha(tok::ACCENT, BORDER_ALPHA * alpha);
            for(const MapPoint pt : border->points)
            {
                const PointF p = fit(chronicle::getWorldPos(pt));
                out.push_back(Segment{p, p, pixel * 2.f, color});
            }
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
            const bool isDone = since(b.doneGf) >= 0.f;
            const float buildingAlpha = (isDone ? BUILDING_ALPHA : SITE_ALPHA) * stay(b.goneGf) * alpha;
            addPolyline(out, pts, b.siteGf == 0 ? 1.f : placed / TRACE, !outlines[b.type].empty(), pixel,
                        tok::withAlpha(tok::ORNAMENT, buildingAlpha));
        }

        // Carriers as points
        const tok::Rgba carrier = tok::withAlpha(tok::TEXT, CARRIER_ALPHA * alpha);
        for(const PointF& pt : chronicle::getCarriers(c, gf))
        {
            const PointF p = fit(pt);
            out.push_back(Segment{p, p, pixel * 2.f, carrier});
        }
        return out;
    }
} // namespace

float getCycleSeconds()
{
    return TEMPLE_DELAY + TEMPLE_TRACE + TEMPLE_HOLD + TEMPLE_FADE + CHRONICLE_DURATION + CHRONICLE_HOLD
           + CHRONICLE_FADE;
}

Phase getPhase(float seconds)
{
    Phase p;
    float t = std::fmod(std::max(0.f, seconds), getCycleSeconds());
    if(t < TEMPLE_DELAY + TEMPLE_TRACE + TEMPLE_HOLD + TEMPLE_FADE)
    {
        p.templeProgress = math::smoothstep(0.f, 1.f, (t - TEMPLE_DELAY) / TEMPLE_TRACE);
        p.templeAlpha = 1.f - clamp01((t - TEMPLE_DELAY - TEMPLE_TRACE - TEMPLE_HOLD) / TEMPLE_FADE);
        return p;
    }
    t -= TEMPLE_DELAY + TEMPLE_TRACE + TEMPLE_HOLD + TEMPLE_FADE;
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

bool draw(const RectF& desktop, float alpha)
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
        // A new chronicle for each cycle
        const auto cycle = static_cast<unsigned>(seconds / getCycleSeconds());
        if(cycle != s.cycle)
        {
            s.cycle = cycle;
            s.current = (s.current + 1) % s.chronicles.size();
        }
    }

    const Phase phase = getPhase(seconds);
    const RectF room = getRoom(desktop);
    if(phase.templeAlpha > 0.f)
        uiMenus::drawPlan(room, phase.templeProgress, phase.templeAlpha * alpha);
    if(phase.chronicleAlpha > 0.f)
    {
        const Chronicle& c = s.chronicles[s.current];
        uiPainter::lines(makeSegments(c, s.outlines[s.current], phase.chronicleProgress * static_cast<float>(c.endGf),
                                      room, phase.chronicleAlpha * alpha, uiPainter::getScale()));
    }
    return true;
}

} // namespace graphicsMod::chronicleMenu
