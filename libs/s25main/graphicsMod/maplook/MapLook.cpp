// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/maplook/MapLook.h"
#include "CaptureMask.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/borderband/BorderBand.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include "graphicsMod/roadglow/RoadGlow.h"
#include "graphicsMod/roadtraffic/RoadTraffic.h"
#include "helpers/containerUtils.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

namespace graphicsMod::mapLook {

namespace {
    /// Weights of the brightness of an sRGB colour (Rec. 709)
    constexpr std::array<float, 3> LUMA = {0.2126f, 0.7152f, 0.0722f};
    /// Brightness the contrast turns around: a little below the middle, the mean of the world far out
    constexpr float CONTRAST_PIVOT = 0.45f;
    /// Colour the world grows paler towards: a warm grey like the paper of an old map, divided by its brightness. Plain
    /// grey takes the yellow out of the grass first, and the paler world looks cool.
    constexpr std::array<float, 3> PAPER_TINT_RAW = {1.06f, 1.f, 0.88f};
    constexpr float PAPER_BRIGHTNESS =
      (LUMA[0] * PAPER_TINT_RAW[0]) + (LUMA[1] * PAPER_TINT_RAW[1]) + (LUMA[2] * PAPER_TINT_RAW[2]);
    constexpr std::array<float, 3> PAPER_TINT = {
      PAPER_TINT_RAW[0] / PAPER_BRIGHTNESS, PAPER_TINT_RAW[1] / PAPER_BRIGHTNESS, PAPER_TINT_RAW[2] / PAPER_BRIGHTNESS};
    /// Colour of the light on the roads: warm like lamplight, so they read as paths and not as borders
    constexpr std::array<float, 3> ROAD_LIGHT_TINT = {1.f, 0.86f, 0.62f};
    /// Half the width of the body of a road in world pixels (its quads reach 3 to 4 pixels from the line)
    constexpr float ROAD_BODY_RADIUS = 4.f;
    /// Radius of the light of the roads in world pixels while it follows their traffic: half that of the band of a
    /// border, so the borders read as the stronger lines
    constexpr float TRAFFIC_ROAD_LIGHT_RADIUS = STONE_RADIUS / 2.f;
    /// A dashed border: share of the step between two nodes a dash covers (without the round ends of its light), its
    /// width and its strength as shares of those of a stone
    constexpr float DASH_SHARE = 0.4f;
    constexpr float DASH_RADIUS_SHARE = 0.7f;
    constexpr float DASH_GLOW_SHARE = 0.8f;
    /// Saturation from which a pixel can be in the colour of a player, fully from the second
    constexpr float PLAYER_FROM_SATURATION = 0.3f;
    constexpr float PLAYER_FULL_SATURATION = 0.5f;
    /// Distance of the hue of a pixel to a player colour (both divided by their brightest channel) up to which it is
    /// fully in that colour, none from the second: blue and green of the players lie far from the green of the grass
    constexpr float PLAYER_HUE_NEAR = 0.12f;
    constexpr float PLAYER_HUE_FAR = 0.3f;
    /// Player colours below this saturation have no hue (black, white, grey)
    constexpr float PLAYER_MIN_SATURATION = 0.3f;
    /// Side of the texture of a light in texels
    constexpr unsigned LIGHT_TEXTURE_SIDE = 64;
    /// Texture coordinate of the middle of the light texture: a line light reads the fall off across it there
    constexpr float LIGHT_MIDDLE = 0.5f;
    /// Opacity of the texture from which a sprite counts as its body in the mask of the look (as in the mask pass)
    constexpr float MASK_BODY_MIN_ALPHA = 0.5f;

    struct Gl
    {
        bool tried = false;
        glFramebuffer::Functions fb;
        gl::Program program;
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
        size_t first;
        size_t count;
    };

    /// A piece of road from (x1, y1) to (x2, y2), the share of the light of the roads it gets and of its width
    struct RoadPiece
    {
        float x1, y1, x2, y2;
        float lightShare;
        float widthShare;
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
    };

    void releaseGl(bool /*contextCurrent*/);

    Gl& gl()
    {
        static Gl g;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return g;
    }

    void releaseGl(bool /*contextCurrent*/) { gl() = Gl(); }

    State& state()
    {
        static State s;
        return s;
    }

    // The full screen quad of the object shadows
    const graphicsMod::glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");
    const graphicsMod::glsl::Source FRAGMENT_SHADER("maplook/MapLook.colour.frag.glsl");

    /// Texture of a light: its colour and opacity falling smoothly from the centre to the rim, (1 - r^2)^2, already
    /// multiplied (the brightest light of a pixel counts, GL_MAX does not multiply)
    void createLightTexture(Gl& g)
    {
        std::vector<GLubyte> texels(static_cast<size_t>(LIGHT_TEXTURE_SIDE) * LIGHT_TEXTURE_SIDE * 4u);
        const float half = static_cast<float>(LIGHT_TEXTURE_SIDE) / 2.f;
        for(unsigned y = 0; y < LIGHT_TEXTURE_SIDE; y++)
        {
            for(unsigned x = 0; x < LIGHT_TEXTURE_SIDE; x++)
            {
                const float dx = (static_cast<float>(x) + 0.5f - half) / half;
                const float dy = (static_cast<float>(y) + 0.5f - half) / half;
                const float rim = std::max(1.f - ((dx * dx) + (dy * dy)), 0.f);
                const auto value = static_cast<GLubyte>(std::lround(rim * rim * 255.f));
                const size_t texel = ((static_cast<size_t>(y) * LIGHT_TEXTURE_SIDE) + x) * 4u;
                std::fill_n(texels.begin() + static_cast<std::ptrdiff_t>(texel), 4, value);
            }
        }
        g.light.create();
        glBindTexture(GL_TEXTURE_2D, g.light.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, LIGHT_TEXTURE_SIDE, LIGHT_TEXTURE_SIDE, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     texels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    /// Sets the program and the texture of the lights up on first use; false if they are not available
    bool ensureGl(Gl& g)
    {
        if(g.tried)
            return g.program.isValid();
        g.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram && glActiveTexture && glBlendEquation && glGetPointerv,
                              "OpenGL 2.0 functions are missing");
            fallback::require(g.fb.load(glContext::getProcLoader()), "no framebuffer objects");
            g.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "map look shader", "map look shader",
                                         "map look program");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::map_look, e.what());
            LOG.write("The map look is not available: %1%\n") % e.what();
            return false;
        }
        const GLuint program = g.program.get();
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "image"), 0);
        glUniform1i(glGetUniformLocation(program, "cover"), 1);
        glUniform1i(glGetUniformLocation(program, "glow"), 2);
        g.invSize = glGetUniformLocation(program, "invSize");
        g.colour = glGetUniformLocation(program, "colour");
        g.contrast = glGetUniformLocation(program, "contrast");
        g.colourKept = glGetUniformLocation(program, "colourKept");
        g.roadKept = glGetUniformLocation(program, "roadKept");
        g.pivot = glGetUniformLocation(program, "pivot");
        g.paper = glGetUniformLocation(program, "paper");
        g.roadLight = glGetUniformLocation(program, "roadLight");
        g.playerTints = glGetUniformLocation(program, "playerTints");
        g.numPlayerTints = glGetUniformLocation(program, "numPlayerTints");
        g.saturation = glGetUniformLocation(program, "saturation");
        g.hue = glGetUniformLocation(program, "hue");
        g.style = glGetUniformLocation(program, "style");
        g.planShare = glGetUniformLocation(program, "planShare");
        g.planStrong = glGetUniformLocation(program, "planStrong");
        g.planOrigin = glGetUniformLocation(program, "planOrigin");
        g.planScale = glGetUniformLocation(program, "planScale");
        glUseProgram(0);
        createLightTexture(g);
        return true;
    }

    gl::Texture createTarget(int width, int height)
    {
        gl::Texture texture;
        texture.create();
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        return texture;
    }

    gl::Framebuffer attach(const glFramebuffer::Functions& fb, const gl::Texture& texture)
    {
        gl::Framebuffer fbo;
        fbo.create(fb);
        fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, fbo.get());
        fb.framebufferTexture2D(glFramebuffer::FRAMEBUFFER, glFramebuffer::COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                texture.get(), 0);
        if(!fb.isComplete("map look"))
            throw std::runtime_error("map look: framebuffer incomplete");
        return fbo;
    }

    /// The textures of what covers the pixels and of the glow in the size of the image; false if they cannot be set up
    bool ensureTargets(Gl& g, int width, int height, GLuint prevFbo)
    {
        if(g.targetWidth == width && g.targetHeight == height)
            return true;
        try
        {
            g.coverFbo.reset();
            g.glowFbo.reset();
            g.cover = createTarget(width, height);
            g.glow = createTarget(width, height);
            g.coverFbo = attach(g.fb, g.cover);
            g.glowFbo = attach(g.fb, g.glow);
        } catch(const std::exception& e)
        {
            g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, prevFbo);
            reg::fail(reg::Key::map_look, e.what());
            LOG.write("The map look is not available: %1%\n") % e.what();
            return false;
        }
        g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, prevFbo);
        glBindTexture(GL_TEXTURE_2D, 0);
        g.targetWidth = width;
        g.targetHeight = height;
        return true;
    }

    void copyImage(Gl& g, unsigned width, unsigned height)
    {
        const auto w = static_cast<int>(width), h = static_cast<int>(height);
        if(!g.image.isValid())
            g.image.create();
        glBindTexture(GL_TEXTURE_2D, g.image.get());
        if(g.imageWidth != w || g.imageHeight != h)
        {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            g.imageWidth = w;
            g.imageHeight = h;
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    }

    /// A colour divided by its brightest channel: its hue and saturation without its brightness
    std::array<float, 3> getTint(const std::array<float, 3>& rgb)
    {
        const float high = std::max({rgb[0], rgb[1], rgb[2]});
        if(high <= 0.f)
            return {0.f, 0.f, 0.f};
        return {rgb[0] / high, rgb[1] / high, rgb[2] / high};
    }

    /// Tints of the player colours with a hue, at most MAX_PLAYER_COLOURS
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

    std::array<float, 3> toColour(const unsigned color)
    {
        constexpr float byteMax = 255.f;
        return {static_cast<float>((color >> 16) & 0xFF) / byteMax, static_cast<float>((color >> 8) & 0xFF) / byteMax,
                static_cast<float>(color & 0xFF) / byteMax};
    }

    /// The colours of the players of the lights of this frame
    Colours getLightColours(const std::vector<Light>& lights)
    {
        Colours colours;
        std::vector<unsigned> seen;
        for(const Light& light : lights)
        {
            if(helpers::contains(seen, light.color))
                continue;
            seen.push_back(light.color);
            colours.push_back(toColour(light.color));
        }
        return colours;
    }

    /// Adds the quad of a light to the arrays of s: a point (dx = dy = 0) samples the whole light texture, a line from
    /// (x - dx, y - dy) to (x + dx, y + dy) its fall off across the middle row
    void addLightQuad(State& s, const Light& light, const std::array<GLubyte, 4>& color)
    {
        constexpr std::array<std::array<float, 2>, 4> corners = {{{-1.f, -1.f}, {1.f, -1.f}, {1.f, 1.f}, {-1.f, 1.f}}};
        const float length = std::hypot(light.dx, light.dy);
        for(const auto& corner : corners)
        {
            if(length > 0.f)
            {
                // Along the line from one end to the other, across it within the radius
                const float nx = -light.dy / length * light.radius, ny = light.dx / length * light.radius;
                s.vertices.push_back(light.x + (corner[0] * light.dx) + (corner[1] * nx));
                s.vertices.push_back(light.y + (corner[0] * light.dy) + (corner[1] * ny));
                s.texCoords.push_back((corner[1] + 1.f) / 2.f);
                s.texCoords.push_back(LIGHT_MIDDLE);
            } else
            {
                s.vertices.push_back(light.x + (corner[0] * light.radius));
                s.vertices.push_back(light.y + (corner[1] * light.radius));
                s.texCoords.push_back((corner[0] + 1.f) / 2.f);
                s.texCoords.push_back((corner[1] + 1.f) / 2.f);
            }
            s.colors.insert(s.colors.end(), color.begin(), color.end());
        }
    }

    /// Draws the quads in the arrays of s with the light texture, the brightest one of a pixel counts
    void drawLightQuads(const Gl& g, State& s)
    {
        if(s.vertices.empty())
            return;
        glBindTexture(GL_TEXTURE_2D, g.light.get());
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, 0, s.vertices.data());
        glTexCoordPointer(2, GL_FLOAT, 0, s.texCoords.data());
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, s.colors.data());
        glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(s.vertices.size() / 2u));
        glDisableClientState(GL_COLOR_ARRAY);
        s.vertices.clear();
        s.texCoords.clear();
        s.colors.clear();
    }

    std::array<GLubyte, 4> toBytes(const float r, const float g, const float b)
    {
        const auto byte = [](float value) {
            return static_cast<GLubyte>(std::lround(std::clamp(value, 0.f, 1.f) * 255.f));
        };
        return {byte(r), byte(g), byte(b), 255u};
    }

    /// The lights with the corners of the bands of the borders rounded (borderBand)
    std::vector<Light> getRoundedLights(const std::vector<Light>& lights)
    {
        std::vector<Light> rounded;
        std::vector<borderBand::Stone> stones;
        for(const Light& light : lights)
        {
            if(light.isBorder)
                stones.push_back(borderBand::Stone{light.x, light.y, light.dx, light.dy, light.color});
            else
                rounded.push_back(light);
        }
        for(const borderBand::Stone& piece : borderBand::roundCorners(stones, STONE_RADIUS))
        {
            rounded.push_back(Light{.x = piece.x,
                                    .y = piece.y,
                                    .dx = piece.dx,
                                    .dy = piece.dy,
                                    .radius = STONE_RADIUS,
                                    .strength = STONE_GLOW,
                                    .color = piece.color,
                                    .isBorder = true});
        }
        return rounded;
    }

    /// The lights of the frame into the glow target: their colours times their opacity
    void drawGlow(const Gl& g, State& s, const float glow)
    {
        const auto addQuads = [&s, glow](const std::vector<Light>& lights) {
            for(const Light& light : lights)
            {
                const auto colour = toColour(light.color);
                const float opacity = std::clamp(glow * light.strength, 0.f, 1.f);
                addLightQuad(s, light, toBytes(colour[0] * opacity, colour[1] * opacity, colour[2] * opacity));
            }
        };
        if(reg::value(reg::Key::map_look_border_smooth) > 0)
            addQuads(getRoundedLights(s.lights));
        else
            addQuads(s.lights);
        drawLightQuads(g, s);
    }

    /// The pieces of road of a frame with a length, in pixels of the drawing (the map offset taken off), and the share
    /// of the light of each
    struct RoadPieces
    {
        std::vector<std::array<roadGlow::Vec2, 2>> ends;
        std::vector<float> lightShares;
        std::vector<float> widthShares;
    };

    RoadPieces getRoadPieces(const State& s)
    {
        const auto offsetX = static_cast<float>(s.mapOffset.x), offsetY = static_cast<float>(s.mapOffset.y);
        RoadPieces pieces;
        pieces.ends.reserve(s.roads.size());
        pieces.lightShares.reserve(s.roads.size());
        pieces.widthShares.reserve(s.roads.size());
        for(const RoadPiece& road : s.roads)
        {
            if(road.x1 == road.x2 && road.y1 == road.y2)
                continue;
            pieces.ends.push_back({{{road.x1 - offsetX, road.y1 - offsetY}, {road.x2 - offsetX, road.y2 - offsetY}}});
            pieces.lightShares.push_back(road.lightShare);
            pieces.widthShares.push_back(road.widthShare);
        }
        return pieces;
    }

    /// How far a straight light must reach past the join of a line at `at` (from `from`, on to `to`) in units of its
    /// half width so that the turn there leaves no gap on its outside: the tangent of half the turn, at most 1
    float getJoinReach(const roadGlow::Vec2& from, const roadGlow::Vec2& at, const roadGlow::Vec2& to)
    {
        const float inX = at[0] - from[0], inY = at[1] - from[1], outX = to[0] - at[0], outY = to[1] - at[1];
        const float cross = std::abs((inX * outY) - (inY * outX));
        const float lengths = std::sqrt(((inX * inX) + (inY * inY)) * ((outX * outX) + (outY * outY)));
        const float dot = (inX * outX) + (inY * outY);
        // (tan(turn / 2) = sin / (1 + cos); a turn of 90 degrees and more reaches on by the half width)
        return lengths + dot > cross ? cross / (lengths + dot) : 1.f;
    }

    /// Adds a line light along the middle line of a road (numPoints points from first) to the arrays of s: a straight
    /// light from each point to the next, reaching past the joins inside the line so that a bend there has no gap on
    /// its outside, and a round light at both ends
    void addLineLight(State& s, const roadGlow::Vec2* first, const size_t numPoints, const float radius,
                      const std::array<GLubyte, 4>& color)
    {
        RTTR_Assert(numPoints >= 2);
        const roadGlow::Vec2* const last = first + numPoints - 1;
        for(const roadGlow::Vec2* end : {first, last})
        {
            const Light point{
              .x = (*end)[0], .y = (*end)[1], .dx = 0.f, .dy = 0.f, .radius = radius, .strength = 1.f, .color = 0u};
            addLightQuad(s, point, color);
        }
        for(const roadGlow::Vec2* to = first + 1; to <= last; to++)
        {
            const roadGlow::Vec2& from = *(to - 1);
            const float dx = (*to)[0] - from[0], dy = (*to)[1] - from[1];
            const float length = std::sqrt((dx * dx) + (dy * dy));
            if(!(length > 0.f))
                continue;
            const float before = to - 1 > first ? getJoinReach(*(to - 2), from, *to) * radius : 0.f;
            const float after = to < last ? getJoinReach(from, *to, *(to + 1)) * radius : 0.f;
            const float ux = dx / length, uy = dy / length;
            const float halfLength = (length + before + after) / 2.f;
            const Light piece{.x = from[0] + (ux * (halfLength - before)),
                              .y = from[1] + (uy * (halfLength - before)),
                              .dx = ux * halfLength,
                              .dy = uy * halfLength,
                              .radius = radius,
                              .strength = 1.f,
                              .color = 0u};
            addLightQuad(s, piece, color);
        }
    }

    /// The light of the roads with their bends rounded (roadGlow) into the arrays of s, along their middle lines
    void addRoundedRoadLights(State& s, const float maxDeviation)
    {
        const RoadPieces pieces = getRoadPieces(s);
        const roadGlow::Lines lines = roadGlow::roundBends(pieces.ends, maxDeviation);
        size_t first = 0;
        for(size_t i = 0; i < lines.ends.size(); i++)
        {
            const auto light = toBytes(0.f, 0.f, pieces.lightShares[i] / s.roadLightScale);
            addLineLight(s, &lines.points[first], lines.ends[i] - first, s.roadLightRadius * pieces.widthShares[i],
                         light);
            first = lines.ends[i];
        }
    }

    /// The roads into the cover target: their bodies flat into green, their light falling off into blue
    void drawRoads(const Gl& g, State& s)
    {
        const float maxDeviation =
          roadGlow::getMaxDeviation(static_cast<unsigned>(reg::value(reg::Key::map_look_roads_smooth)));
        const bool isRounded = maxDeviation > 0.f;
        if(isRounded)
            addRoundedRoadLights(s, maxDeviation);
        for(const RoadPiece& road : s.roads)
        {
            Light piece{};
            piece.x = ((road.x1 + road.x2) / 2.f) - static_cast<float>(s.mapOffset.x);
            piece.y = ((road.y1 + road.y2) / 2.f) - static_cast<float>(s.mapOffset.y);
            piece.dx = (road.x2 - road.x1) / 2.f;
            piece.dy = (road.y2 - road.y1) / 2.f;
            if(piece.dx == 0.f && piece.dy == 0.f)
                continue;
            piece.radius = ROAD_BODY_RADIUS;
            const size_t body = s.texCoords.size();
            addLightQuad(s, piece, toBytes(0.f, 1.f, 0.f));
            // (the body has no fall off: the middle of the light all across)
            for(size_t k = body; k < s.texCoords.size(); k += 2)
                s.texCoords[k] = LIGHT_MIDDLE;
            if(isRounded)
                continue;
            piece.radius = s.roadLightRadius * road.widthShare;
            const auto light = toBytes(0.f, 0.f, road.lightShare / s.roadLightScale);
            addLightQuad(s, piece, light);
            // Round ends: where pieces meet at an angle the light goes on around the corner
            for(const float side : {-1.f, 1.f})
            {
                const Light end{.x = piece.x + (side * piece.dx),
                                .y = piece.y + (side * piece.dy),
                                .dx = 0.f,
                                .dy = 0.f,
                                .radius = piece.radius,
                                .strength = 1.f,
                                .color = 0u};
                addLightQuad(s, end, light);
            }
        }
        drawLightQuads(g, s);
    }

    /// The sprites kept into red of the bound target: for the cover by their opacity above their alpha test, as
    /// layers flat with the value of their layer where they are a body (red only)
    enum class SpriteMode
    {
        Cover,  ///< the objects that keep their colour into red
        Layers, ///< those as flat layers
        Alpha   ///< all collected objects into the alpha of the target by their opacity (cover of the ground)
    };
    void drawSprites(State& s, const SpriteMode mode)
    {
        const bool asLayers = mode == SpriteMode::Layers;
        if(s.sprites.empty())
            return;
        // The sprites keep their vertices where they were collected: sorted by texture, alpha test and layer in place
        std::ranges::stable_sort(s.sprites, [](const Sprite& a, const Sprite& b) {
            if(a.texture != b.texture)
                return a.texture < b.texture;
            return a.minAlpha != b.minAlpha ? a.minAlpha < b.minAlpha : a.layer < b.layer;
        });
        // Red times the alpha of the texture (cover) or red as it is (layers), the alpha for the alpha test
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, asLayers ? GL_REPLACE : GL_MODULATE);
        if(asLayers)
        {
            // The game draws with a scale of 2, which would double the layer ids
            glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.f);
        }
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PRIMARY_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_TEXTURE);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_ALPHA);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
        glEnable(GL_ALPHA_TEST);
        for(size_t begin = 0; begin < s.sprites.size();)
        {
            const Sprite& first = s.sprites[begin];
            // (the cover holds the share of the highlighted in its red and their pulse in its blue: one of each for all
            // quads drawn at once)
            std::optional<std::pair<float, float>> highlight;
            size_t end = begin;
            for(; end < s.sprites.size(); end++)
            {
                const Sprite& sprite = s.sprites[end];
                if(sprite.texture != first.texture || sprite.minAlpha != first.minAlpha
                   || (asLayers && sprite.layer != first.layer))
                    break;
                if(sprite.onlyCover && mode != SpriteMode::Alpha)
                    continue;
                // (in the blueprint view only the highlighted objects keep their colour)
                if(mode == SpriteMode::Cover && farView::showsPlanLook() && !sprite.isHighlighted)
                    continue;
                if(mode == SpriteMode::Cover)
                {
                    const std::pair<float, float> own(sprite.highlightShare, sprite.pulseLevel);
                    if(highlight && *highlight != own)
                        break;
                    highlight = own;
                }
                const auto from = static_cast<std::ptrdiff_t>(sprite.first * 2u);
                const auto to = static_cast<std::ptrdiff_t>((sprite.first + sprite.count) * 2u);
                s.vertices.insert(s.vertices.end(), s.spriteVertices.begin() + from, s.spriteVertices.begin() + to);
                s.texCoords.insert(s.texCoords.end(), s.spriteTexCoords.begin() + from, s.spriteTexCoords.begin() + to);
            }
            if(asLayers)
            {
                glAlphaFunc(GL_GREATER, std::max(first.minAlpha, MASK_BODY_MIN_ALPHA));
                glColor4f(static_cast<float>(first.layer) / 255.f, 0.f, 0.f, 1.f);
            } else
            {
                glAlphaFunc(GL_GREATER, first.minAlpha);
                glColor4f(highlight ? highlight->first : 1.f, 0.f, highlight ? highlight->second : 0.f, 1.f);
            }
            if(!s.vertices.empty())
            {
                glBindTexture(GL_TEXTURE_2D, first.texture);
                glVertexPointer(2, GL_FLOAT, 0, s.vertices.data());
                glTexCoordPointer(2, GL_FLOAT, 0, s.texCoords.data());
                glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(s.vertices.size() / 2u));
            }
            s.vertices.clear();
            s.texCoords.clear();
            begin = end;
        }
        glDisable(GL_ALPHA_TEST);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glColor4f(1.f, 1.f, 1.f, 1.f);
    }

    /// Draws what covers the pixels and the glow into their targets in the matrices of the world
    void drawTargets(Gl& g, State& s, const Params& p, const bool colouring, const GLuint prevFbo)
    {
        glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_SCISSOR_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendEquation(GL_MAX);
        glActiveTexture(GL_TEXTURE0);
        glClientActiveTexture(GL_TEXTURE0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glClearColor(0.f, 0.f, 0.f, 0.f);
        g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, g.coverFbo.get());
        glClear(GL_COLOR_BUFFER_BIT);
        if(colouring)
        {
            // The roads and the objects that keep their colour into the colours of the cover, the opacity of all
            // objects into its alpha
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
            drawRoads(g, s);
            drawSprites(s, SpriteMode::Cover);
            if(s.coverObjects)
            {
                glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
                drawSprites(s, SpriteMode::Alpha);
            }
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        }
        g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, g.glowFbo.get());
        glClear(GL_COLOR_BUFFER_BIT);
        drawGlow(g, s, p.glow);
        g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, prevFbo);
        glBlendEquation(GL_FUNC_ADD);
        glBindTexture(GL_TEXTURE_2D, 0);
        glPopAttrib();
    }

    /// Style of the map, share of the far view and place of the map on the screen for the colour pass
    struct Plan
    {
        Style style = Style::PalerWorld;
        float share = 0.f;
        bool isStrong = false;
        /// Pixel of the map at the pixel (0, 0) of the viewport and per pixel of it
        std::array<float, 2> origin = {0.f, 0.f};
        std::array<float, 2> scale = {1.f, 1.f};
    };

    /// The plan of this frame: its place from the matrices of the objects (orthographic, without rotation) in a
    /// viewport of width x height and the offset of the view (the objects are drawn mapOffset before the map)
    Plan getPlan(const frame::FrameContext& context, const DrawPoint& mapOffset, int width, int height)
    {
        Plan plan;
        plan.style = getStyle();
        plan.share = context.farViewShare();
        plan.isStrong = context.farViewStage() >= MAX_STAGE;
        std::array<GLfloat, 16> projection{}, modelview{};
        glGetFloatv(GL_PROJECTION_MATRIX, projection.data());
        glGetFloatv(GL_MODELVIEW_MATRIX, modelview.data());
        // Entry (row, column) of projection * modelview, both column major
        const auto entry = [&projection, &modelview](size_t row, size_t column) {
            float sum = 0.f;
            for(size_t k = 0; k < 4u; k++)
                sum += projection[(k * 4u) + row] * modelview[(column * 4u) + k];
            return sum;
        };
        const float scaleX = entry(0, 0), shiftX = entry(0, 3), scaleY = entry(1, 1), shiftY = entry(1, 3);
        if(scaleX == 0.f || scaleY == 0.f)
            return plan;
        // A pixel of the viewport is at (ndc + 1) / 2 * size, an object at ndc = scale * position + shift
        plan.scale = {2.f / (static_cast<float>(width) * scaleX), 2.f / (static_cast<float>(height) * scaleY)};
        plan.origin = {(-(1.f + shiftX) / scaleX) + static_cast<float>(mapOffset.x),
                       (-(1.f + shiftY) / scaleY) + static_cast<float>(mapOffset.y)};
        return plan;
    }

    void drawColour(Gl& g, const State& s, const Params& p, const Plan& plan, const Colours& playerColours,
                    unsigned width, unsigned height)
    {
        glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
        glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, g.glow.get());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, g.cover.get());
        glActiveTexture(GL_TEXTURE0);
        copyImage(g, width, height);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_BLEND);
        glUseProgram(g.program.get());
        glUniform2f(g.invSize, 1.f / static_cast<float>(width), 1.f / static_cast<float>(height));
        glUniform1f(g.colour, p.colour);
        glUniform1f(g.contrast, p.contrast);
        glUniform1f(g.colourKept, p.colourKept);
        glUniform1f(g.roadKept, p.roadKept);
        glUniform1f(g.pivot, CONTRAST_PIVOT);
        glUniform3fv(g.paper, 1, PAPER_TINT.data());
        glUniform3f(g.roadLight, ROAD_LIGHT_TINT[0] * p.roadGlow, ROAD_LIGHT_TINT[1] * p.roadGlow,
                    ROAD_LIGHT_TINT[2] * p.roadGlow);
        const std::vector<GLfloat> tints = getPlayerTints(playerColours);
        const auto numTints = static_cast<GLsizei>(tints.size() / 3u);
        if(numTints > 0)
            glUniform3fv(g.playerTints, numTints, tints.data());
        glUniform1i(g.numPlayerTints, numTints);
        glUniform2f(g.saturation, PLAYER_FROM_SATURATION, PLAYER_FULL_SATURATION);
        glUniform2f(g.hue, PLAYER_HUE_NEAR, PLAYER_HUE_FAR);
        glUniform1i(g.style, static_cast<GLint>(plan.style));
        glUniform1f(g.planShare, plan.share);
        glUniform1f(g.planStrong, plan.isStrong ? 1.f : 0.f);
        glUniform2fv(g.planOrigin, 1, plan.origin.data());
        glUniform2fv(g.planScale, 1, plan.scale.data());
        getPlanHooks().upload(g.program.get(), plan.style);
        // The screen in tiles, each with the spots of the overlay reaching into it (the shader holds only so many)
        const farView::overlay::Screen screen{plan.origin, plan.scale, width, height, s.mapOffset};
        for(const farView::overlay::Tile& tile : farView::overlay::getTiles(farView::overlay::getSpots(), screen))
        {
            farView::overlay::upload(g.program.get(), screen, tile);
            const auto toNdc = [](unsigned pixel, unsigned size) {
                return (2.f * static_cast<float>(pixel) / static_cast<float>(size)) - 1.f;
            };
            const float left = toNdc(tile.x0, width), right = toNdc(tile.x1, width);
            const float bottom = toNdc(tile.y0, height), top = toNdc(tile.y1, height);
            glBegin(GL_QUADS);
            glVertex2f(left, bottom);
            glVertex2f(right, bottom);
            glVertex2f(right, top);
            glVertex2f(left, top);
            glEnd();
        }
        glUseProgram(0);
        getPlanHooks().unbind();
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glPopAttrib();
    }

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

    void clearFrame(State& s)
    {
        s.sprites.clear();
        s.spriteVertices.clear();
        s.spriteTexCoords.clear();
        s.roads.clear();
        s.roadsCollected = false;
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

void drawObjectLayers()
{
    State& s = state();
    if(!s.spritesCollected || s.sprites.empty())
        return;
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_SCISSOR_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glColorMask(GL_TRUE, GL_FALSE, GL_FALSE, GL_FALSE);
    glActiveTexture(GL_TEXTURE0);
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    drawSprites(s, SpriteMode::Layers);
    glBindTexture(GL_TEXTURE_2D, 0);
    glPopClientAttrib();
    glPopAttrib();
    // The texture cache of the video driver: texture 0 is bound
    VIDEODRIVER.bindTexture(0);
}

void apply(const frame::FrameContext& context)
{
    // (the mask pass of the look draws the world again: what the image collected stays for the look after it)
    if(context.isMaskPass())
        return;
    State& s = state();
    if(!isGlowing(context))
    {
        clearFrame(s);
        return;
    }
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    Gl& g = gl();
    if(viewport[0] != 0 || viewport[1] != 0 || viewport[2] <= 0 || viewport[3] <= 0 || !ensureGl(g))
    {
        clearFrame(s);
        return;
    }
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    if(!ensureTargets(g, viewport[2], viewport[3], static_cast<GLuint>(prevFbo)))
    {
        clearFrame(s);
        return;
    }
    const auto width = static_cast<unsigned>(viewport[2]), height = static_cast<unsigned>(viewport[3]);
    Params p = getParams(context.farViewStage(), s.roadStage, context.farViewShare(), context.farViewGlowShare());
    p.roadGlow *= s.roadLightScale;
    // Only the transport view of the far view shows the light of the roads
    if(!farView::showsRoadLight())
        p.roadGlow = 0.f;
    const Plan plan = getPlan(context, s.mapOffset, viewport[2], viewport[3]);
    drawTargets(g, s, p, isColouring(context), static_cast<GLuint>(prevFbo));
    drawColour(g, s, p, plan, getLightColours(s.lights), width, height);
    clearFrame(s);
    // The texture cache of the video driver: texture 0 is bound
    VIDEODRIVER.bindTexture(0);
}

} // namespace graphicsMod::mapLook
