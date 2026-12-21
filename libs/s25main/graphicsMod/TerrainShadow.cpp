// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/TerrainShadow.h"
#include "CaptureMask.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include "gameData/MapConsts.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>

namespace graphicsMod::terrainShadow {

namespace {
    struct State
    {
        Stats stats;
    };
    State& state()
    {
        static State s;
        return s;
    }

    /// Rays per node: the slope of the sun ray spread by +-SOFT_PER_DISTANCE (the sun is not a point). The mean of
    /// their shadow heights is the shadow height, their spread the soft edge: both change continuously over the map.
    constexpr unsigned NUM_RAYS = 4;
    constexpr std::array<float, NUM_RAYS> RAY_SPREAD = {-1.f, -1.f / 3.f, 1.f / 3.f, 1.f};
    /// A ray starts below the ground by this much: farther down nothing changes for the ground or the objects
    constexpr float FLOOR = -2.f * MIN_SOFT;
    /// Terrain touching the sun ray is still lit: the shadow height lies this much below the highest blocking point
    constexpr float GRAZE = MIN_SOFT / 2.f;

    /// Node position on the flat map (getNodePos without heights)
    std::array<float, 2> flatPos(int x, int y)
    {
        return {{static_cast<float>(x * TR_W + ((y & 1) ? TR_W / 2 : 0)), static_cast<float>(y * TR_H)}};
    }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::terrain_shadow).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::terrain_shadow, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_shadow));
}

bool isShown(const frame::FrameContext& context)
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_shadow)) > 0 && context.isLookActive()
           && !captureMask::isActive();
}

bool isFieldWanted(const frame::FrameContext& context)
{
    // The shadow heights are built for the objects of the wall light also without the shadow on the ground
    return reg::value(reg::Key::wall_light_sun_height) > 0
           || (static_cast<unsigned>(reg::value(reg::Key::terrain_shadow)) > 0 && context.isLookActive());
}

float getLit(const NodeShadow& s, float h)
{
    return std::clamp((h - s.height) / std::max(s.soft, 1e-3f) + 0.5f, 0.f, 1.f);
}

float getGroundFactor(float lit, float nodeShade, unsigned level)
{
    if(level == 0 || !(lit < 1.f))
        return 1.f;
    // In the shadow the ground loses the direct sun: it ends at the shade of the level; a slope already darker by the
    // shading of the original stays as it is (no double darkening)
    const float shadow = std::min(1.f, SHADE[std::min(level, MAX_LEVEL)] / std::max(nodeShade, 1e-3f));
    return 1.f - (1.f - std::max(lit, 0.f)) * (1.f - shadow);
}

float getNodeShade(unsigned shadow)
{
    // TerrainRenderer::updateVertexColor
    const auto color = [](float s) { return -1.f / (256.f * 256.f) * s * s + 1.f / 90.f * s + 0.38f; };
    return color(static_cast<float>(std::min(shadow, 128u))) / color(64.f);
}

float Field::heightAt(int x, int y) const
{
    return heights_[math::wrapIndex(y, height_) * width_ + math::wrapIndex(x, width_)];
}

float Field::getTerrainHeight(float x, float y) const
{
    // Band between the rows y0 and y0 + 1; sheared so that the nodes of both rows lie on whole numbers u: the cell
    // [i, i + 1] holds two triangles of the renderer (TerrainRenderer: (pt, SW, SE) and (pt, SE, E))
    const float fy = y / static_cast<float>(TR_H);
    const int y0 = static_cast<int>(std::floor(fy));
    const float v = fy - static_cast<float>(y0);
    const bool odd = (y0 & 1) != 0;
    const float shift = odd ? -0.5f : 0.5f;
    const float u = (x - (odd ? (static_cast<float>(TR_W) / 2.f) : 0.f)) / static_cast<float>(TR_W) - shift * v;
    const int i = static_cast<int>(std::floor(u));
    const float a = u - static_cast<float>(i);
    const float t0 = heightAt(i, y0), t1 = heightAt(i + 1, y0);
    const float b0 = heightAt(i, y0 + 1), b1 = heightAt(i + 1, y0 + 1);
    if(!odd)
    {
        // Diagonal from the bottom left to the top right
        if(a + v <= 1.f)
            return t0 + a * (t1 - t0) + v * (b0 - t0);
        return b1 + (1.f - a) * (b0 - b1) + (1.f - v) * (t1 - b1);
    }
    // Diagonal from the top left to the bottom right
    if(a >= v)
        return t0 + a * (t1 - t0) + v * (b1 - t1);
    return t0 + v * (b0 - t0) + a * (b1 - b0);
}

NodeShadow Field::computeNode(unsigned x, unsigned y) const
{
    const std::array<float, 2>& dir = sunDir_;
    const std::array<float, 2> p = flatPos(static_cast<int>(x), static_cast<int>(y));
    const float h0 = heights_[y * width_ + x];
    const float slope = 1.f / length_;
    std::array<float, NUM_RAYS> slopes{}, best{};
    for(unsigned k = 0; k < NUM_RAYS; k++)
    {
        slopes[k] = slope * (1.f + SOFT_PER_DISTANCE * RAY_SPREAD[k]);
        best[k] = FLOOR;
    }
    // The flattest ray reaches farthest; stop where even it is above all terrain
    const float flattest = slopes[0];
    for(float d = STEP;; d += STEP)
    {
        const float room = maxHeight_ - h0 - *std::min_element(best.begin(), best.end());
        if(d * flattest > room)
            break;
        const float t = getTerrainHeight(p[0] + (dir[0] * d), p[1] + (dir[1] * d)) - h0;
        for(unsigned k = 0; k < NUM_RAYS; k++)
            best[k] = std::max(best[k], t - d * slopes[k]);
    }
    NodeShadow s;
    float sum = 0.f;
    for(const float b : best)
        sum += b;
    // The nearest samples see the ground of the node itself below the ray (flat ground: -STEP / length): grazing
    // terrain is lit, the soft edge lies below it
    s.height = sum / static_cast<float>(NUM_RAYS) - GRAZE;
    s.soft = MIN_SOFT + (*std::max_element(best.begin(), best.end()) - *std::min_element(best.begin(), best.end()));
    return s;
}

void Field::build(unsigned width, unsigned height, const std::vector<float>& heights, float length)
{
    width_ = width;
    height_ = height;
    length_ = std::max(length, 0.1f);
    sunDir_ = frame::getSunOnScreen();
    heights_ = heights;
    heights_.resize(static_cast<size_t>(width_) * height_, 0.f);
    maxHeight_ = heights_.empty() ? 0.f : *std::max_element(heights_.begin(), heights_.end());
    nodes_.assign(heights_.size(), NodeShadow());
    for(unsigned y = 0; y < height_; y++)
        for(unsigned x = 0; x < width_; x++)
            nodes_[y * width_ + x] = computeNode(x, y);
}

unsigned Field::update(const std::vector<unsigned>& changed, const std::vector<float>& heights)
{
    if(nodes_.empty() || heights.size() != heights_.size())
        return 0;
    heights_ = heights;
    maxHeight_ = *std::max_element(heights_.begin(), heights_.end());
    const float minHeight = *std::min_element(heights_.begin(), heights_.end());
    const std::array<float, 2>& dir = sunDir_;
    const float flattest = (1.f / length_) * (1.f + SOFT_PER_DISTANCE * RAY_SPREAD[0]);
    // A node whose ray can reach a changed node lies behind it, against the direction of the sun, at most this far
    const float reach = (maxHeight_ - minHeight - FLOOR) / flattest + static_cast<float>(TR_W);
    std::vector<bool> marked(nodes_.size(), false);
    const auto mark = [&](int x, int y) {
        // The node and its two rings of neighbours (rays passing the triangles around the changed node)
        for(int dy = -2; dy <= 2; dy++)
            for(int dx = -3; dx <= 3; dx++)
                marked[math::wrapIndex(y + dy, height_) * width_ + math::wrapIndex(x + dx, width_)] = true;
    };
    // Half a row per step along the ray: whole pixels, so i * step is exact
    const float step = static_cast<float>(TR_H) / 2.f;
    for(const unsigned c : changed)
    {
        if(c >= nodes_.size())
            continue;
        const std::array<float, 2> p = flatPos(static_cast<int>(c % width_), static_cast<int>(c / width_));
        for(unsigned i = 0; static_cast<float>(i) * step <= reach; i++)
        {
            const float d = static_cast<float>(i) * step;
            const float fx = p[0] - (dir[0] * d), fy = p[1] - (dir[1] * d);
            const int y = static_cast<int>(std::lround(fy / static_cast<float>(TR_H)));
            const int x = static_cast<int>(
              std::lround((fx - ((y & 1) ? (static_cast<float>(TR_W) / 2.f) : 0.f)) / static_cast<float>(TR_W)));
            mark(x, y);
        }
    }
    unsigned count = 0;
    for(unsigned i = 0; i < nodes_.size(); i++)
    {
        if(!marked[i])
            continue;
        nodes_[i] = computeNode(i % width_, i / width_);
        count++;
    }
    return count;
}

unsigned Field::getShadowValue(unsigned node) const
{
    // World::recalcShadow on the heights (altitude = height / HEIGHT_FACTOR)
    const int x = static_cast<int>(node % width_), y = static_cast<int>(node / width_);
    const bool odd = (y & 1) != 0;
    const float h = heights_[node];
    const float a = heightAt(x + (odd ? 1 : 0), y - 1) - h; // north east
    const float b = heightAt(x - 2, y) - h;                 // getNeighbour2 0
    const float c = heightAt(x - 1, y) - h;                 // west
    const float d = heightAt(x - (odd ? 1 : 2), y + 1) - h; // getNeighbour2 11
    const float s = 64.f + (9.f * a - 3.f * b - 6.f * c - 9.f * d) / static_cast<float>(HEIGHT_FACTOR);
    return static_cast<unsigned>(std::lround(std::clamp(s, 0.f, 128.f)));
}

Stats getStats()
{
    return state().stats;
}

void setBuildStats(bool built, unsigned shadedNodes, float buildMs)
{
    Stats& s = state().stats;
    s.built = built;
    s.shadedNodes = shadedNodes;
    s.buildMs = buildMs;
}

void setUpdateStats(float updateMs, unsigned nodes, unsigned shadedNodes)
{
    Stats& s = state().stats;
    s.updateMs = updateMs;
    s.updateNodes = nodes;
    s.shadedNodes = shadedNodes;
}

void drawGround(const std::vector<std::array<float, 2>>& positions, const std::vector<float>& factors)
{
    state().stats.triangles = static_cast<unsigned>(positions.size() / 3);
    if(positions.empty() || factors.size() != positions.size())
        return;
    std::vector<std::array<GLfloat, 3>> colors(factors.size());
    for(unsigned i = 0; i < factors.size(); i++)
        colors[i] = {{factors[i], factors[i], factors[i]}};
    GLint blendSrc = GL_SRC_ALPHA, blendDst = GL_ONE_MINUS_SRC_ALPHA;
    glGetIntegerv(GL_BLEND_SRC, &blendSrc);
    glGetIntegerv(GL_BLEND_DST, &blendDst);
    const GLboolean blend = glIsEnabled(GL_BLEND);
    const GLboolean texture = glIsEnabled(GL_TEXTURE_2D);
    const GLboolean colorArray = glIsEnabled(GL_COLOR_ARRAY);
    const GLboolean texArray = glIsEnabled(GL_TEXTURE_COORD_ARRAY);
    // image = image * factor
    glEnable(GL_BLEND);
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    glDisable(GL_TEXTURE_2D);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, positions.data());
    glColorPointer(3, GL_FLOAT, 0, colors.data());
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(positions.size()));
    if(texArray)
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    if(!colorArray)
        glDisableClientState(GL_COLOR_ARRAY);
    if(texture)
        glEnable(GL_TEXTURE_2D);
    if(!blend)
        glDisable(GL_BLEND);
    glBlendFunc(static_cast<GLenum>(blendSrc), static_cast<GLenum>(blendDst));
}

} // namespace graphicsMod::terrainShadow
