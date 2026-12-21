// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Internals of the map look (graphicsMod::mapLook) shared by the files of the module: MapLook.cpp (settings, stages,
// colours and what a frame collects), MapLookLights.cpp (the quads of the glow and of the roads) and
// MapLookPasses.cpp (the GL objects and the passes after the world look). Private to these files.

#include "CaptureMask.h"
#include "DrawPoint.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/maplook/MapLook.h"
#include <glad/glad.h>
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace graphicsMod::mapLook::detail {

/// Weights of the brightness of an sRGB colour (Rec. 709)
constexpr std::array<float, 3> LUMA = {0.2126f, 0.7152f, 0.0722f};
/// Brightness the contrast turns around: a little below the middle, the mean of the world far out
constexpr float CONTRAST_PIVOT = 0.45f;
/// Colour the world grows paler towards: a warm grey like the paper of an old map, divided by its brightness. Plain
/// grey takes the yellow out of the grass first, and the paler world looks cool.
constexpr std::array<float, 3> PAPER_TINT_RAW = {1.06f, 1.f, 0.88f};
constexpr float PAPER_BRIGHTNESS =
  (LUMA[0] * PAPER_TINT_RAW[0]) + (LUMA[1] * PAPER_TINT_RAW[1]) + (LUMA[2] * PAPER_TINT_RAW[2]);
constexpr std::array<float, 3> PAPER_TINT = {PAPER_TINT_RAW[0] / PAPER_BRIGHTNESS, PAPER_TINT_RAW[1] / PAPER_BRIGHTNESS,
                                             PAPER_TINT_RAW[2] / PAPER_BRIGHTNESS};
/// Colour of the light on the roads: warm like lamplight, so they read as paths and not as borders
constexpr std::array<float, 3> ROAD_LIGHT_TINT = {1.f, 0.86f, 0.62f};
/// Saturation from which a pixel can be in the colour of a player, fully from the second
constexpr float PLAYER_FROM_SATURATION = 0.3f;
constexpr float PLAYER_FULL_SATURATION = 0.5f;
/// Distance of the hue of a pixel to a player colour (both divided by their brightest channel) up to which it is
/// fully in that colour, none from the second: blue and green of the players lie far from the green of the grass
constexpr float PLAYER_HUE_NEAR = 0.12f;
constexpr float PLAYER_HUE_FAR = 0.3f;

struct Gl
{
    bool tried = false;
    glFramebuffer::Functions fb;
    gl::Program program;
    /// The frames of a blended sway into the cover (MapLook.fade.frag.glsl) and its alpha test
    gl::Program fadeProgram;
    GLint fadeMinAlpha = -1;
    gl::Texture image;
    int imageWidth = 0, imageHeight = 0;
    gl::Texture light;
    /// What covers the pixels (r objects, g roads, b light of the roads) and the light of the glow, of the size of
    /// the image
    gl::Texture cover, glow;
    gl::Framebuffer coverFbo, glowFbo;
    int targetWidth = 0, targetHeight = 0;
    GLint invSize = -1, colour = -1, contrast = -1, colourKept = -1, roadKept = -1, pivot = -1, paper = -1,
          roadLight = -1, playerTints = -1, numPlayerTints = -1, saturation = -1, hue = -1;
    /// Style of the map and the place of the sepia plan (MapLook.sepia.glsl)
    GLint style = -1, planShare = -1, planStrong = -1, planOrigin = -1, planScale = -1;
};

/// A sprite that keeps its colour: its quads in State::spriteVertices and spriteTexCoords
struct Sprite
{
    unsigned texture;
    float minAlpha;
    captureMask::Layer layer;
    /// Only for the cover of the ground (trees, rocks): not an object that keeps its colour
    bool onlyCover;
    /// Highlighted in the blueprint view: keeps its colour while the others are toned
    bool isHighlighted;
    /// How much it is highlighted and the level of its pulse (setHighlight)
    float highlightShare;
    float pulseLevel;
    /// A frame of a blended sway: its share in the crossfade
    std::optional<float> fadeShare;
    size_t first;
    size_t count;
};

/// A piece of road from (x1, y1) to (x2, y2), the share of the light of the roads it gets and of its width, on the
/// ground or on the water
struct RoadPiece
{
    float x1, y1, x2, y2;
    float lightShare;
    float widthShare;
    RoadBed bed;
};

struct State
{
    std::vector<Light> lights;
    std::vector<RoadPiece> roads;
    bool roadsCollected = false;
    /// Stage of the light of the roads of this frame (setting map_look_roads) and its radius in world pixels
    unsigned roadStage = 0;
    float roadLightRadius = ROAD_LIGHT_RADIUS;
    /// Largest share of the light of a piece of road (roadTraffic::getLightScale): the cover target holds the
    /// shares divided by it, the light of the roads is multiplied by it
    float roadLightScale = 1.f;
    /// Offset of the view: the objects are drawn this far before the map (and its roads)
    DrawPoint mapOffset;
    /// The objects of this frame are kept for the colours and the mask of the far view (isFarView at beginObjects
    /// of the image)
    bool spritesCollected = false;
    /// Sprites are collected now: from beginObjects to endObjects of a frame with spritesCollected
    bool isCollectingSprites = false;
    /// The objects that do not keep their colour are collected too, for the cover of the ground (the overlay of the
    /// views of the far view lies on the ground only)
    bool coverObjects = false;
    /// What is drawn now is highlighted (setHighlight), how much and with the level of its pulse
    bool isHighlighting = false;
    float highlightShare = 1.f;
    float highlightPulse = 0.f;
    std::vector<Sprite> sprites;
    std::vector<GLfloat> spriteVertices, spriteTexCoords;
    std::vector<GLfloat> vertices, texCoords;
    std::vector<GLubyte> colors;
    /// The GL objects of the passes (MapLookPasses.cpp)
    Gl gl;
};

// MapLook.cpp
State& state();
/// Tints of the player colours with a hue, at most MAX_PLAYER_COLOURS
std::vector<GLfloat> getPlayerTints(const Colours& playerColours);

// MapLookLights.cpp
/// Texture of a light: its colour and opacity falling smoothly from the centre to the rim, (1 - r^2)^2, already
/// multiplied (the brightest light of a pixel counts, GL_MAX does not multiply)
void createLightTexture(Gl& g);
/// The colours of the players of the lights of this frame
Colours getLightColours(const std::vector<Light>& lights);
/// The lights of the frame into the glow target: their colours times their opacity
void drawGlow(const Gl& g, State& s, float glow);
/// The roads into the cover target: their bodies flat into green, their light falling off into blue
void drawRoads(const Gl& g, State& s);

} // namespace graphicsMod::mapLook::detail
