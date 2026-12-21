// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/maplook/MapLook.h"
#include "CaptureMask.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include "graphicsMod/maplook/MapLook.internal.h"
#include "graphicsMod/roadtraffic/RoadTraffic.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace graphicsMod::mapLook::detail {

namespace {
    /// Player colours below this saturation have no hue (black, white, grey)
    constexpr float PLAYER_MIN_SATURATION = 0.3f;

    /// A colour divided by its brightest channel: its hue and saturation without its brightness
    std::array<float, 3> getTint(const std::array<float, 3>& rgb)
    {
        const float high = std::max({rgb[0], rgb[1], rgb[2]});
        if(high <= 0.f)
            return {0.f, 0.f, 0.f};
        return {rgb[0] / high, rgb[1] / high, rgb[2] / high};
    }
} // namespace

State& state()
{
    static State s;
    return s;
}

std::vector<GLfloat> getPlayerTints(const Colours& playerColours)
{
    std::vector<GLfloat> tints;
    for(const auto& colour : playerColours)
    {
        if(getSaturation(colour) < PLAYER_MIN_SATURATION || tints.size() >= MAX_PLAYER_COLOURS * 3u)
            continue;
        const auto tint = getTint(colour);
        tints.insert(tints.end(), tint.begin(), tint.end());
    }
    return tints;
}

} // namespace graphicsMod::mapLook::detail

namespace graphicsMod::mapLook {

using detail::CONTRAST_PIVOT;
using detail::getPlayerTints;
using detail::getTint;
using detail::LUMA;
using detail::PAPER_TINT;
using detail::PLAYER_FROM_SATURATION;
using detail::PLAYER_FULL_SATURATION;
using detail::PLAYER_HUE_FAR;
using detail::PLAYER_HUE_NEAR;
using detail::ROAD_LIGHT_TINT;
using detail::RoadPiece;
using detail::Sprite;
using detail::State;
using detail::state;

namespace {
    /// Radius of the light of the roads in world pixels while it follows their traffic: half that of the band of a
    /// border, so the borders read as the stronger lines
    constexpr float TRAFFIC_ROAD_LIGHT_RADIUS = STONE_RADIUS / 2.f;
    /// A dashed border: share of the step between two nodes a dash covers (without the round ends of its light), its
    /// width and its strength as shares of those of a stone
    constexpr float DASH_SHARE = 0.4f;
    constexpr float DASH_RADIUS_SHARE = 0.7f;
    constexpr float DASH_GLOW_SHARE = 0.8f;

    void addLight(const frame::FrameContext& context, const Light& light)
    {
        if(isGlowing(context))
            state().lights.push_back(light);
    }

    constexpr Params makeParams(const float colour, const float contrast, const float colourKept, const float glow,
                                const float roadKept, const float roadGlow)
    {
        Params params{};
        params.colour = colour;
        params.contrast = contrast;
        params.colourKept = colourKept;
        params.glow = glow;
        params.roadKept = roadKept;
        params.roadGlow = roadGlow;
        return params;
    }

    /// The far view is shown in this frame (at any stage): the objects that keep their colour are collected
    bool isFarView(const frame::FrameContext& context)
    {
        return context.farViewStage() > 0 && context.isLookActive() && context.farViewShare() > 0.f;
    }

    bool isMapStage(const frame::FrameContext& context)
    {
        return context.farViewStage() >= FIRST_MAP_STAGE && context.isLookActive()
               && !reg::isFailed(reg::Key::map_look);
    }

    /// What is drawn now keeps its colour in the map: buildings, flags and figures
    bool keepsColour(const captureMask::Layer layer)
    {
        return layer == captureMask::Layer::Building || layer == captureMask::Layer::Flag
               || layer == captureMask::Layer::Figure;
    }

    /// What is drawn now stands on the ground, so the overlay of a view leaves it free: trees, rocks and the like
    bool coversGround(const captureMask::Layer layer)
    {
        return layer == captureMask::Layer::Tree || layer == captureMask::Layer::Nature
               || layer == captureMask::Layer::Other;
    }
} // namespace

static_assert(static_cast<int>(MAX_STAGE) == reg::entry(reg::Key::map_look).maxValue);
static_assert(static_cast<int>(MAX_ROAD_STAGE) == reg::entry(reg::Key::map_look_roads).maxValue);
static_assert(reg::entry(reg::Key::map_look_style).maxValue == static_cast<int>(Style::GlowOnly));
// The far view starts by default where its exponent of the screen area was fitted
static_assert(reg::entry(reg::Key::map_look_exponent).defaultValue == frame::FAR_VIEW_DEFAULT_EXPONENT_STAGE);
// The onset by default is the middle one, as many stages earlier as later (frame::getFarViewOnset)
static_assert(reg::entry(reg::Key::map_look_onset).defaultValue == frame::FAR_VIEW_MIDDLE_ONSET_STAGE);
static_assert(reg::entry(reg::Key::map_look_onset).maxValue == 2 * frame::FAR_VIEW_MIDDLE_ONSET_STAGE);

RoadLight getRoadLight(unsigned roadStage)
{
    // From none over the faint light of before to a light that marks the network of the roads at first sight
    constexpr std::array<RoadLight, MAX_ROAD_STAGE + 1> stages = {
      RoadLight{.strength = 0.f, .screenRadius = 6.f}, RoadLight{.strength = 0.2f, .screenRadius = 6.f},
      RoadLight{.strength = 0.4f, .screenRadius = 8.f}, RoadLight{.strength = 0.6f, .screenRadius = 10.f},
      RoadLight{.strength = 0.85f, .screenRadius = 12.f}};
    return stages[std::min(roadStage, MAX_ROAD_STAGE)];
}

Params getParams(unsigned stage, unsigned roadStage)
{
    // Stages from FIRST_MAP_STAGE: the colour of the world kept, contrast, colour of the player colours kept, glow,
    // colour of the roads kept, share of the light of the roads
    constexpr std::array<Params, MAX_STAGE + 1> stages = {
      makeParams(1.f, 1.f, 1.f, 0.f, 1.f, 0.f), makeParams(1.f, 1.f, 1.f, 0.f, 1.f, 0.f),
      makeParams(0.6f, 1.06f, 0.9f, 0.45f, 0.85f, 0.6f), makeParams(0.4f, 1.12f, 0.85f, 0.7f, 0.8f, 1.f)};
    Params params = stages[std::min(stage, MAX_STAGE)];
    params.roadGlow *= getRoadLight(roadStage).strength;
    return params;
}

Params getParams(unsigned stage, unsigned roadStage, float share, float glowShare)
{
    const Params full = getParams(stage, roadStage);
    const float t = std::clamp(share, 0.f, 1.f);
    const auto mix = [t](float a, float b) { return a + ((b - a) * t); };
    return makeParams(mix(1.f, full.colour), mix(1.f, full.contrast), mix(1.f, full.colourKept),
                      full.glow * std::clamp(glowShare, 0.f, 1.f), mix(1.f, full.roadKept), full.roadGlow * t);
}

Style getStyle()
{
    // The stage 0 draws only the glow as the stage 2 does, so every stage a settings file holds stays valid
    if(farView::showsPlanLook())
        return Style::Blueprint;
    const bool isSepiaPlan = reg::value(reg::Key::map_look_style) == static_cast<int>(Style::SepiaPlan);
    return isSepiaPlan ? Style::SepiaPlan : Style::GlowOnly;
}

float getSaturation(const std::array<float, 3>& rgb)
{
    const float high = std::max({rgb[0], rgb[1], rgb[2]});
    const float low = std::min({rgb[0], rgb[1], rgb[2]});
    return high > 0.f ? (high - low) / high : 0.f;
}

float getPlayerShare(const std::array<float, 3>& rgb, const Colours& playerColours)
{
    const std::vector<GLfloat> tints = getPlayerTints(playerColours);
    const auto tint = getTint(rgb);
    float closest = std::numeric_limits<float>::max();
    for(size_t i = 0; i + 2 < tints.size(); i += 3)
    {
        const float dr = tint[0] - tints[i], dg = tint[1] - tints[i + 1], db = tint[2] - tints[i + 2];
        closest = std::min(closest, std::sqrt((dr * dr) + (dg * dg) + (db * db)));
    }
    if(tints.empty())
        return 0.f;
    return math::smoothstep(PLAYER_FROM_SATURATION, PLAYER_FULL_SATURATION, getSaturation(rgb))
           * (1.f - math::smoothstep(PLAYER_HUE_NEAR, PLAYER_HUE_FAR, closest));
}

std::array<float, 3> applyColour(const std::array<float, 3>& rgb, const Params& params, const Colours& playerColours,
                                 const Cover& cover, const Style style)
{
    const auto mix = [](float a, float b, float t) { return a + ((b - a) * t); };
    const float luma = (LUMA[0] * rgb[0]) + (LUMA[1] * rgb[1]) + (LUMA[2] * rgb[2]);
    const float player = getPlayerShare(rgb, playerColours);
    float keep = mix(params.colour, std::max(params.colour, params.colourKept), player);
    keep = mix(keep, std::max(keep, params.roadKept), cover.road);
    keep = mix(keep, 1.f, cover.object);
    const bool isGlowOnly = style == Style::GlowOnly;
    const float shift = isGlowOnly ? 0.f : (luma - CONTRAST_PIVOT) * (params.contrast - 1.f) * (1.f - cover.object);
    const float roadLight = params.roadGlow * cover.roadLight * (1.f - cover.object);
    std::array<float, 3> out{};
    for(unsigned i = 0; i < 3; i++)
    {
        const float paper = luma * PAPER_TINT[i];
        out[i] = std::clamp(paper + ((rgb[i] - paper) * (isGlowOnly ? 1.f : keep)) + shift
                              + (ROAD_LIGHT_TINT[i] * roadLight) + cover.glow[i],
                            0.f, 1.f);
    }
    return out;
}

void beginObjects(const frame::FrameContext& context, const DrawPoint& mapOffset)
{
    // (the mask pass draws the objects again: it keeps the lights and the objects of the image)
    if(context.isMaskPass())
        return;
    State& s = state();
    s.lights.clear();
    s.sprites.clear();
    s.spriteVertices.clear();
    s.spriteTexCoords.clear();
    s.spritesCollected = isFarView(context);
    s.isCollectingSprites = s.spritesCollected;
    s.coverObjects = farView::isEnabled() && farView::current() != farView::View::Off;
    s.isHighlighting = false;
    s.highlightShare = 1.f;
    s.highlightPulse = 0.f;
    s.mapOffset = mapOffset;
    farView::overlay::begin();
}

void endObjects()
{
    state().isCollectingSprites = false;
}

void addStone(const frame::FrameContext& context, const float x, const float y, const float dx, const float dy,
              const unsigned color, const BorderLine line)
{
    if(line == BorderLine::Dashed)
    {
        // A dash in the middle of a step, none on the nodes; not a part of the band (its corners are not rounded)
        if(dx == 0.f && dy == 0.f)
            return;
        addLight(context, Light{.x = x,
                                .y = y,
                                .dx = dx * DASH_SHARE,
                                .dy = dy * DASH_SHARE,
                                .radius = STONE_RADIUS * DASH_RADIUS_SHARE,
                                .strength = STONE_GLOW * DASH_GLOW_SHARE,
                                .color = color});
        return;
    }
    addLight(context, Light{.x = x,
                            .y = y,
                            .dx = dx,
                            .dy = dy,
                            .radius = STONE_RADIUS,
                            .strength = STONE_GLOW,
                            .color = color,
                            .isBorder = true});
}

void addFlag(const frame::FrameContext& context, const float x, const float y, const unsigned color)
{
    addLight(context, Light{.x = x + FLAG_BANNER_X,
                            .y = y + FLAG_BANNER_Y,
                            .dx = 0.f,
                            .dy = 0.f,
                            .radius = FLAG_RADIUS,
                            .strength = FLAG_GLOW,
                            .color = color});
}

bool isGlowing(const frame::FrameContext& context)
{
    return isMapStage(context) && context.farViewGlowShare() > 0.f;
}

bool isColouring(const frame::FrameContext& context)
{
    return isMapStage(context) && context.farViewShare() > 0.f;
}

bool keepsGroundLayers(const frame::FrameContext& context)
{
    return isFarView(context) && context.farViewStage() < FIRST_MAP_STAGE;
}

const std::vector<Light>& getLights()
{
    return state().lights;
}

bool beginRoads(const frame::FrameContext& context)
{
    // (the mask pass draws the roads again: it keeps those of the image)
    if(context.isMaskPass())
        return false;
    State& s = state();
    s.roads.clear();
    s.roadsCollected = isColouring(context);
    s.roadStage = static_cast<unsigned>(reg::value(reg::Key::map_look_roads));
    s.roadLightRadius = getRoadLightRadius(context.world.zoom * context.world.screenPerView, s.roadStage);
    // With the light by the traffic the busiest roads shine brighter, all of them in a band narrower than the borders
    const auto trafficStage = static_cast<unsigned>(reg::value(reg::Key::map_look_traffic));
    s.roadLightScale = roadTraffic::getLightScale(trafficStage);
    if(trafficStage > 0 || farView::showsPlanLook())
        s.roadLightRadius = TRAFFIC_ROAD_LIGHT_RADIUS;
    // (the blueprint view lights the gold roads alone, each with the whole light)
    if(farView::showsPlanLook())
        s.roadLightScale = 1.f;
    return s.roadsCollected;
}

void addRoad(const float x1, const float y1, const float x2, const float y2, const float lightShare,
             const float widthShare)
{
    State& s = state();
    RTTR_Assert(s.roadsCollected);
    RTTR_Assert(lightShare >= 0.f && lightShare <= s.roadLightScale);
    RTTR_Assert(widthShare > 0.f);
    s.roads.push_back(
      RoadPiece{.x1 = x1, .y1 = y1, .x2 = x2, .y2 = y2, .lightShare = lightShare, .widthShare = widthShare});
}

size_t getNumRoads()
{
    return state().roads.size();
}

float getRoadLightRadius(const float screenPerWorld, const unsigned roadStage)
{
    RTTR_Assert(screenPerWorld > 0.f);
    return std::max(ROAD_LIGHT_RADIUS, getRoadLight(roadStage).screenRadius / screenPerWorld);
}

void addSprite(const unsigned texture, const int numVertices, const float minAlpha, const frame::SpriteArrays* arrays)
{
    State& s = state();
    const captureMask::Layer layer = captureMask::getLayer();
    // (a highlighted object keeps its colour whatever it is: a tree or a field lit in a work area of the workshops
    // view)
    const bool onlyCover = !keepsColour(layer) && !s.isHighlighting;
    if(!s.isCollectingSprites || numVertices <= 0 || (onlyCover && !(s.coverObjects && coversGround(layer)))
       || frame::current().isMaskPass())
        return;
    const GLfloat* vertices = arrays ? arrays->vertices : nullptr;
    const GLfloat* texCoords = arrays ? arrays->texCoords : nullptr;
    if(!vertices || !texCoords)
    {
        // The vertex arrays the sprite class set in GL (client memory, no buffer object is bound for sprites)
        GLvoid* vp = nullptr;
        GLvoid* tp = nullptr;
        glGetPointerv(GL_VERTEX_ARRAY_POINTER, &vp);
        glGetPointerv(GL_TEXTURE_COORD_ARRAY_POINTER, &tp);
        vertices = static_cast<const GLfloat*>(vp);
        texCoords = static_cast<const GLfloat*>(tp);
    }
    if(!vertices || !texCoords)
        return;
    const auto count = static_cast<size_t>(numVertices);
    s.sprites.push_back(Sprite{.texture = texture,
                               .minAlpha = minAlpha,
                               .layer = layer,
                               .onlyCover = onlyCover,
                               .isHighlighted = s.isHighlighting,
                               .highlightShare = s.isHighlighting ? s.highlightShare : 1.f,
                               .pulseLevel = s.isHighlighting ? s.highlightPulse : 0.f,
                               .first = s.spriteVertices.size() / 2u,
                               .count = count});
    s.spriteVertices.insert(s.spriteVertices.end(), vertices, vertices + (count * 2u));
    s.spriteTexCoords.insert(s.spriteTexCoords.end(), texCoords, texCoords + (count * 2u));
}

void setHighlight(const bool isHighlighted, const float pulseLevel, const float share)
{
    RTTR_Assert(pulseLevel >= 0.f && pulseLevel <= 1.f);
    RTTR_Assert(share > 0.f && share <= 1.f);
    state().isHighlighting = isHighlighted;
    state().highlightShare = isHighlighted ? share : 1.f;
    state().highlightPulse = isHighlighted ? pulseLevel : 0.f;
}

size_t getNumSprites()
{
    // (the objects collected only for the cover of the ground are not kept for the colours)
    return static_cast<size_t>(std::ranges::count_if(state().sprites, [](const Sprite& s) { return !s.onlyCover; }));
}

} // namespace graphicsMod::mapLook
