// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Core of the family water: distance to the shore per node and corner, the smooth surf distance and the water layer
// of the coast (waterSurface::ShoreDistance, appendShoreEdge). No GL.

#include "RTTR_Assert.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <queue>
#include <stdexcept>
#include <utility>
#include <vector>

namespace graphicsMod::waterSurface {

namespace {
    /// Fetch of the wind a water passes on through a strait per edge between two nodes at its shores (step distance 0,
    /// a water triangle at the edge): a bay behind a narrow strait belongs to the sea, a pond at the end of a brook of
    /// several nodes stays a pond
    constexpr float STRAIT_FETCH_PER_EDGE = 3.f;

    /// The whole water per node
    struct BodyMeasure
    {
        /// The largest fetch of the connected water nodes (step distance 1 and more), reaching through straits less by
        /// STRAIT_FETCH_PER_EDGE per edge along the shore
        std::vector<float> fetch;
        /// The number of the connected water nodes (not through straits)
        std::vector<float> area;
    };

    /// Per node the directions (bit d for neighbour d) whose edge has water at it (node i: triangle 0 = (i, SW, SE),
    /// 1 = (i, SE, E))
    std::vector<uint8_t> measureWaterEdges(const std::vector<bool>& isWater, unsigned width, unsigned height)
    {
        const unsigned numNodes = width * height;
        const auto neighbour = [&](unsigned node, unsigned dir) {
            return math::neighbourIndex(node % width, node / width, dir, width, height);
        };
        const auto isWaterEdge = [&](unsigned node, unsigned dir) {
            if(dir < 3)
            {
                node = neighbour(node, dir);
                dir += 3;
            }
            if(dir == 3)
                return isWater[node * 2 + 1] || isWater[neighbour(node, 2) * 2];
            if(dir == 4)
                return isWater[node * 2] || isWater[node * 2 + 1];
            return isWater[node * 2] || isWater[neighbour(node, 0) * 2 + 1];
        };
        std::vector<uint8_t> edges(numNodes, 0);
        for(unsigned node = 0; node < numNodes; node++)
        {
            for(unsigned dir = 0; dir < 6; dir++)
            {
                if(isWaterEdge(node, dir))
                    edges[node] |= static_cast<uint8_t>(1u << dir);
            }
        }
        return edges;
    }

    /// Fetch of the wind and size of the whole water per node; a land node takes those of the water nearest to it (the
    /// larger on a tie, 0 on a map without water)
    BodyMeasure measureBody(const std::vector<uint8_t>& waterEdges, const std::vector<unsigned char>& steps,
                            const std::vector<float>& fetch, unsigned width, unsigned height)
    {
        const unsigned numNodes = width * height;
        const auto neighbour = [&](unsigned node, unsigned dir) {
            return math::neighbourIndex(node % width, node / width, dir, width, height);
        };
        std::vector<float> body(numNodes, 0.f);
        std::vector<float> area(numNodes, 0.f);
        std::vector<unsigned> component(numNodes, 0);
        std::vector<unsigned> members;
        std::vector<unsigned> stack;
        unsigned count = 0;
        for(unsigned start = 0; start < numNodes; start++)
        {
            if(steps[start] == 0 || component[start] != 0)
                continue;
            count++;
            members.clear();
            stack.assign(1, start);
            component[start] = count;
            float largest = 0.f;
            while(!stack.empty())
            {
                const unsigned node = stack.back();
                stack.pop_back();
                members.push_back(node);
                largest = std::max(largest, fetch[node]);
                for(unsigned dir = 0; dir < 6; dir++)
                {
                    const unsigned nb = neighbour(node, dir);
                    if(steps[nb] == 0 || component[nb] != 0)
                        continue;
                    component[nb] = count;
                    stack.push_back(nb);
                }
            }
            for(const unsigned node : members)
            {
                body[node] = largest;
                area[node] = static_cast<float>(members.size());
            }
        }
        // Through the straits: along the edges with water at them, the largest fetch first
        std::priority_queue<std::pair<float, unsigned>> open;
        for(unsigned node = 0; node < numNodes; node++)
        {
            if(steps[node] != 0)
                open.emplace(body[node], node);
        }
        std::vector<float> reached(numNodes, -1.f);
        while(!open.empty())
        {
            const auto [value, node] = open.top();
            open.pop();
            if(value < reached[node])
                continue;
            reached[node] = value;
            for(unsigned dir = 0; dir < 6; dir++)
            {
                if(!(waterEdges[node] & (1u << dir)))
                    continue;
                const unsigned nb = neighbour(node, dir);
                const float passed = (steps[node] == 0 && steps[nb] == 0) ? value - STRAIT_FETCH_PER_EDGE : value;
                if(passed > reached[nb] && passed > 0.f)
                {
                    reached[nb] = passed;
                    open.emplace(passed, nb);
                }
            }
        }
        for(unsigned node = 0; node < numNodes; node++)
        {
            if(steps[node] != 0)
                body[node] = std::max(body[node], reached[node]);
        }
        // (the land takes the water nearest to it, ring by ring, the larger on a tie: the wet sand and the swash up
        // the beach of the sea must not count as a pond)
        constexpr unsigned UNREACHED = std::numeric_limits<unsigned>::max();
        std::vector<unsigned> ring(numNodes, UNREACHED);
        std::vector<unsigned> frontier;
        std::vector<unsigned> next;
        for(unsigned node = 0; node < numNodes; node++)
        {
            if(steps[node] == 0)
                continue;
            ring[node] = 0;
            frontier.push_back(node);
        }
        for(unsigned current = 1; !frontier.empty(); current++)
        {
            next.clear();
            for(const unsigned node : frontier)
            {
                for(unsigned dir = 0; dir < 6; dir++)
                {
                    const unsigned nb = neighbour(node, dir);
                    if(ring[nb] == UNREACHED)
                    {
                        ring[nb] = current;
                        next.push_back(nb);
                    }
                    if(ring[nb] == current)
                    {
                        body[nb] = std::max(body[nb], body[node]);
                        area[nb] = std::max(area[nb], area[node]);
                    }
                }
            }
            frontier.swap(next);
        }
        return {std::move(body), std::move(area)};
    }

    /// Fetch of the wind at each node in steps: the radius of the largest disc of water that contains the node, a disc
    /// being the nodes within the step distance of its middle to the shore. A river gets about half its width, a lake
    /// about half its size, the open sea ShoreDistance::MAX_DISTANCE. Then smoothed over the water (the waves change
    /// gradually where a river opens into the sea); nodes without water take the mean of their wet neighbours, so
    /// the texture blends no zero into the water line
    std::vector<float> measureFetch(const std::vector<unsigned char>& steps, unsigned width, unsigned height)
    {
        const unsigned numNodes = width * height;
        const auto neighbour = [&](unsigned node, unsigned dir) {
            return math::neighbourIndex(node % width, node / width, dir, width, height);
        };
        std::vector<unsigned char> fetch(numNodes, 0);
        // (the discs of one radius at once, the largest first: a breadth-first search from all their middles)
        std::vector<unsigned> visitedAt(numNodes, 0);
        std::vector<unsigned> frontier;
        std::vector<unsigned> next;
        for(unsigned radius = ShoreDistance::MAX_DISTANCE; radius > 0; radius--)
        {
            frontier.clear();
            for(unsigned node = 0; node < numNodes; node++)
            {
                if(steps[node] != radius)
                    continue;
                visitedAt[node] = radius;
                fetch[node] = std::max(fetch[node], static_cast<unsigned char>(radius));
                frontier.push_back(node);
            }
            for(unsigned step = 0; step < radius && !frontier.empty(); step++)
            {
                next.clear();
                for(const unsigned node : frontier)
                {
                    for(unsigned dir = 0; dir < 6; dir++)
                    {
                        const unsigned nb = neighbour(node, dir);
                        if(visitedAt[nb] == radius)
                            continue;
                        visitedAt[nb] = radius;
                        fetch[nb] = std::max(fetch[nb], static_cast<unsigned char>(radius));
                        next.push_back(nb);
                    }
                }
                frontier.swap(next);
            }
        }
        std::vector<float> value(fetch.begin(), fetch.end());
        std::vector<float> smoothed(numNodes);
        for(unsigned round = 0; round < ShoreDistance::FETCH_SMOOTHING; round++)
        {
            for(unsigned node = 0; node < numNodes; node++)
            {
                if(fetch[node] == 0)
                {
                    smoothed[node] = 0.f;
                    continue;
                }
                float sum = 0.5f * value[node];
                float weight = 0.5f;
                for(unsigned dir = 0; dir < 6; dir++)
                {
                    const unsigned nb = neighbour(node, dir);
                    if(fetch[nb] == 0)
                        continue;
                    sum += value[nb] / 12.f;
                    weight += 1.f / 12.f;
                }
                smoothed[node] = sum / weight;
            }
            value.swap(smoothed);
        }
        for(unsigned node = 0; node < numNodes; node++)
        {
            if(fetch[node] != 0)
                continue;
            float sum = 0.f;
            unsigned wet = 0;
            for(unsigned dir = 0; dir < 6; dir++)
            {
                const unsigned nb = neighbour(node, dir);
                if(fetch[nb] == 0)
                    continue;
                sum += value[nb];
                wet++;
            }
            value[node] = wet ? sum / static_cast<float>(wet) : 0.f;
        }
        return value;
    }
} // namespace

unsigned ShoreDistance::nextSerial()
{
    static unsigned serial = 0;
    return ++serial;
}

void ShoreDistance::build(unsigned width, unsigned height, const std::vector<bool>& isWater,
                          const std::vector<bool>& isIce, const std::vector<bool>& isSwamp,
                          const std::vector<float>& nodeSand, const std::vector<float>& nodeRock)
{
    width_ = width;
    height_ = height;
    const unsigned numNodes = width * height;
    if(isWater.size() != 2u * numNodes || (!isIce.empty() && isIce.size() != isWater.size())
       || (!isSwamp.empty() && isSwamp.size() != isWater.size()) || (!nodeSand.empty() && nodeSand.size() != numNodes)
       || (!nodeRock.empty() && nodeRock.size() != numNodes))
        throw std::invalid_argument("ShoreDistance: need 2 triangles per node");
    // Corners of the triangles of node i: 0 = (i, SW, SE), 1 = (i, SE, E)
    const auto corners = [&](unsigned node, unsigned tri) {
        const unsigned x = node % width, y = node / width;
        return std::array<unsigned, 3>{{node, math::neighbourIndex(x, y, tri == 0 ? 5 : 4, width, height),
                                        math::neighbourIndex(x, y, tri == 0 ? 4 : 3, width, height)}};
    };
    // Distance in steps to the nearest node touching a shore triangle (all non-water triangles, or only those that are
    // not ice), smoothed over the neighbours (the shore stays 0, open water at the maximum stays there), so lines of
    // equal distance get round instead of hexagonal and the colors do not show the triangles
    const auto measure = [&](bool withIce, std::vector<unsigned char>& steps, std::vector<float>& smooth) {
        steps.assign(numNodes, static_cast<unsigned char>(MAX_DISTANCE));
        std::deque<unsigned> queue;
        for(unsigned node = 0; node < numNodes; node++)
        {
            for(unsigned tri = 0; tri < 2; tri++)
            {
                if(isWater[node * 2 + tri] || (!withIce && !isIce.empty() && isIce[node * 2 + tri]))
                    continue;
                for(const unsigned c : corners(node, tri))
                {
                    if(steps[c] != 0)
                    {
                        steps[c] = 0;
                        queue.push_back(c);
                    }
                }
            }
        }
        while(!queue.empty())
        {
            const unsigned node = queue.front();
            queue.pop_front();
            const unsigned next = steps[node] + 1u;
            if(next >= MAX_DISTANCE)
                continue;
            for(unsigned dir = 0; dir < 6; dir++)
            {
                const unsigned n = math::neighbourIndex(node % width, node / width, dir, width, height);
                if(steps[n] > next)
                {
                    steps[n] = static_cast<unsigned char>(next);
                    queue.push_back(n);
                }
            }
        }
        smooth.assign(steps.begin(), steps.end());
        std::vector<float> next(numNodes);
        for(unsigned round = 0; round < SMOOTHING; round++)
        {
            for(unsigned node = 0; node < numNodes; node++)
            {
                if(steps[node] == 0)
                {
                    next[node] = 0.f;
                    continue;
                }
                float sum = 0.f;
                for(unsigned dir = 0; dir < 6; dir++)
                    sum += smooth[math::neighbourIndex(node % width, node / width, dir, width, height)];
                // Not more than SMOOTHING_DROP below the steps: small lakes and narrow channels keep their depth (the
                // shore fixed at 0 would otherwise pull their middle towards the shore)
                next[node] =
                  std::max(0.5f * smooth[node] + sum / 12.f, static_cast<float>(steps[node]) - SMOOTHING_DROP);
            }
            smooth.swap(next);
        }
    };
    measure(true, nodeDistance_, smoothDistance_);
    if(std::find(isIce.begin(), isIce.end(), true) != isIce.end())
    {
        std::vector<unsigned char> landSteps;
        measure(false, landSteps, smoothLandDistance_);
    } else
        smoothLandDistance_ = smoothDistance_;
    // Direction to the shore: minus the gradient of the smoothed distance, least squares over the six neighbours. On
    // the ground plane the neighbours form a regular hexagon of radius 1 (node spacing), sum of o * o^T = 3 * I.
    static constexpr std::array<std::array<float, 2>, 6> offsets = {{{{-1.f, 0.f}},
                                                                     {{-0.5f, -0.8660254f}},
                                                                     {{0.5f, -0.8660254f}},
                                                                     {{1.f, 0.f}},
                                                                     {{0.5f, 0.8660254f}},
                                                                     {{-0.5f, 0.8660254f}}}};
    flow_.assign(static_cast<size_t>(numNodes) * 2, 0.f);
    for(unsigned node = 0; node < numNodes; node++)
    {
        std::array<float, 2> g = {{0.f, 0.f}};
        for(unsigned dir = 0; dir < 6; dir++)
        {
            const float d = smoothDistance_[math::neighbourIndex(node % width, node / width, dir, width, height)]
                            - smoothDistance_[node];
            g[0] += d * offsets[dir][0] / 3.f;
            g[1] += d * offsets[dir][1] / 3.f;
        }
        // Full speed wherever the distance clearly grows (also in narrow channels, where the smoothing flattens it),
        // slower only towards a ridge (middle of a channel, open water)
        const float len = std::sqrt(g[0] * g[0] + g[1] * g[1]);
        const float f = len > FULL_FLOW_GRADIENT ? MAX_FLOW / len : MAX_FLOW / FULL_FLOW_GRADIENT;
        flow_[node * 2] = -g[0] * f;
        flow_[node * 2 + 1] = -g[1] * f;
    }
    // Share of swamp among the water triangles around each node; nodes without water get the mean of their neighbours
    // with water (the water layer of the coast reaches onto the land triangles)
    swampNodes_.clear();
    swampCorners_.clear();
    if(std::find(isSwamp.begin(), isSwamp.end(), true) != isSwamp.end())
    {
        std::vector<unsigned> water(numNodes, 0), swamp(numNodes, 0);
        for(unsigned node = 0; node < numNodes; node++)
        {
            for(unsigned tri = 0; tri < 2; tri++)
            {
                if(!isWater[node * 2 + tri])
                    continue;
                for(const unsigned c : corners(node, tri))
                {
                    water[c]++;
                    swamp[c] += isSwamp[node * 2 + tri] ? 1u : 0u;
                }
            }
        }
        swampNodes_.assign(numNodes, 0.f);
        for(unsigned node = 0; node < numNodes; node++)
        {
            if(water[node])
                swampNodes_[node] = static_cast<float>(swamp[node]) / static_cast<float>(water[node]);
        }
        // Blended over the water nodes (half the node, half the mean of its neighbours with water): the swamp fades
        // into the open water over several nodes
        std::vector<float> next(numNodes);
        for(unsigned round = 0; round < SWAMP_BLEND_ROUNDS; round++)
        {
            for(unsigned node = 0; node < numNodes; node++)
            {
                next[node] = swampNodes_[node];
                if(!water[node])
                    continue;
                float sum = 0.f;
                unsigned n = 0;
                for(unsigned dir = 0; dir < 6; dir++)
                {
                    const unsigned nb = math::neighbourIndex(node % width, node / width, dir, width, height);
                    if(water[nb])
                    {
                        sum += swampNodes_[nb];
                        n++;
                    }
                }
                if(n)
                    next[node] = 0.5f * swampNodes_[node] + 0.5f * sum / static_cast<float>(n);
            }
            swampNodes_.swap(next);
        }
        for(unsigned node = 0; node < numNodes; node++)
        {
            if(water[node])
                continue;
            float sum = 0.f;
            unsigned n = 0;
            for(unsigned dir = 0; dir < 6; dir++)
            {
                const unsigned nb = math::neighbourIndex(node % width, node / width, dir, width, height);
                if(water[nb])
                {
                    sum += swampNodes_[nb];
                    n++;
                }
            }
            swampNodes_[node] = n ? sum / static_cast<float>(n) : 0.f;
        }
        swampCorners_.assign(static_cast<size_t>(numNodes) * 2 * 3, 0.f);
    }
    // Surf: the sand of the nearest shore (spread from the shore nodes over the water in the order of the distance,
    // then blended over the neighbours) and the open water in front (largest step distance within SURF_OPEN_ROUNDS
    // nodes)
    surfNodes_.assign(static_cast<size_t>(numNodes) * 2, 0.f);
    // (a value of the shore nodes spread over the water in the order of the distance, then blended over the neighbours)
    const auto spreadFromShore = [&](const std::vector<float>& atShore) {
        std::vector<float> value(numNodes, 0.f);
        std::vector<std::vector<unsigned>> byStep(MAX_DISTANCE + 1);
        for(unsigned node = 0; node < numNodes; node++)
            byStep[nodeDistance_[node]].push_back(node);
        for(unsigned node : byStep[0])
            value[node] = atShore[node];
        for(unsigned step = 1; step <= MAX_DISTANCE; step++)
        {
            for(unsigned node : byStep[step])
            {
                float sum = 0.f;
                unsigned n = 0;
                for(unsigned dir = 0; dir < 6; dir++)
                {
                    const unsigned nb = math::neighbourIndex(node % width, node / width, dir, width, height);
                    if(nodeDistance_[nb] + 1u == step)
                    {
                        sum += value[nb];
                        n++;
                    }
                }
                value[node] = n ? sum / static_cast<float>(n) : 0.f;
            }
        }
        std::vector<float> next(numNodes);
        for(unsigned round = 0; round < 2; round++)
        {
            for(unsigned node = 0; node < numNodes; node++)
            {
                float sum = 0.f;
                for(unsigned dir = 0; dir < 6; dir++)
                    sum += value[math::neighbourIndex(node % width, node / width, dir, width, height)];
                next[node] = 0.5f * value[node] + sum / 12.f;
            }
            value.swap(next);
        }
        return value;
    };
    rockNodes_ = nodeRock.empty() ? std::vector<float>(numNodes, 0.f) : spreadFromShore(nodeRock);
    fetchNodes_ = measureFetch(nodeDistance_, width, height);
    waterEdges_ = measureWaterEdges(isWater, width, height);
    BodyMeasure bodies = measureBody(waterEdges_, nodeDistance_, fetchNodes_, width, height);
    bodyFetchNodes_ = std::move(bodies.fetch);
    bodyAreaNodes_ = std::move(bodies.area);
    bodyFetch_.assign(static_cast<size_t>(numNodes) * 4u, 0);
    for(unsigned node = 0; node < numNodes; node++)
    {
        bodyFetch_[node * 4u] = static_cast<uint8_t>(
          std::lround(std::clamp(bodyFetchNodes_[node] / static_cast<float>(MAX_DISTANCE), 0.f, 1.f) * 255.f));
        const float areaLog2 = std::log2(std::max(bodyAreaNodes_[node], 1.f));
        bodyFetch_[node * 4u + 1u] =
          static_cast<uint8_t>(std::lround(std::clamp(areaLog2 / BODY_AREA_LOG2_MAX, 0.f, 1.f) * 255.f));
        bodyFetch_[node * 4u + 3u] = 255;
    }
    lakeShareNodes_.clear();
    lakeReach_ = {0.f, 0.f, -1.f};
    bodyFetchSerial_ = nextSerial();
    // (a node with a water triangle around it, and its neighbours: where a stone can stand at the water)
    nearWater_.assign(numNodes, 0);
    for(unsigned node = 0; node < numNodes; node++)
    {
        for(unsigned tri = 0; tri < 2; tri++)
        {
            if(!isWater[node * 2 + tri])
                continue;
            for(const unsigned c : corners(node, tri))
            {
                nearWater_[c] = 1;
                for(unsigned dir = 0; dir < 6; dir++)
                    nearWater_[math::neighbourIndex(c % width, c / width, dir, width, height)] = 1;
            }
        }
    }
    stones_.clear();
    stoneTexture_.clear();
    stoneSerial_ = nextSerial();
    {
        std::vector<float> sand(numNodes, 0.f);
        std::vector<unsigned char> reach(nodeDistance_);
        std::vector<unsigned char> nextReach(numNodes);
        if(!nodeSand.empty())
            sand = spreadFromShore(nodeSand);
        for(unsigned round = 0; round < SURF_OPEN_ROUNDS; round++)
        {
            for(unsigned node = 0; node < numNodes; node++)
            {
                unsigned char m = reach[node];
                for(unsigned dir = 0; dir < 6; dir++)
                    m = std::max(m, reach[math::neighbourIndex(node % width, node / width, dir, width, height)]);
                nextReach[node] = m;
            }
            reach.swap(nextReach);
        }
        for(unsigned node = 0; node < numNodes; node++)
        {
            surfNodes_[node * 2] = sand[node];
            surfNodes_[node * 2 + 1] = std::clamp(
              (static_cast<float>(reach[node]) - SURF_OPEN_FROM) / (SURF_OPEN_TO - SURF_OPEN_FROM), 0.f, 1.f);
        }
    }
    // Surf distance: signed Euclidean distance on the ground plane to the border between water and land triangles,
    // sampled as a texture (SURF_TEXELS per node spacing), filtered smoothly by the shader
    buildSurfDistance(isWater);
    serial_ = nextSerial();
    surfCorners_.assign(static_cast<size_t>(numNodes) * 2 * 3 * SURF_FLOATS, 0.f);
    corners_.assign(static_cast<size_t>(numNodes) * 2 * 3, 0.f);
    attributes_.assign(static_cast<size_t>(numNodes) * 2 * 3 * 4, 0.f);
    for(unsigned node = 0; node < numNodes; node++)
    {
        for(unsigned tri = 0; tri < 2; tri++)
        {
            const auto c = corners(node, tri);
            for(unsigned i = 0; i < 3; i++)
            {
                const unsigned idx = (node * 2 + tri) * 3 + i;
                corners_[idx] = smoothDistance_[c[i]] / UNIT_DISTANCE;
                attributes_[idx * 4] = corners_[idx];
                attributes_[idx * 4 + 1] = flow_[c[i] * 2];
                attributes_[idx * 4 + 2] = flow_[c[i] * 2 + 1];
                attributes_[idx * 4 + 3] = smoothLandDistance_[c[i]] / UNIT_DISTANCE;
                if(!swampCorners_.empty())
                    swampCorners_[idx] = swampNodes_[c[i]];
                float* surf = &surfCorners_[idx * SURF_FLOATS];
                surf[0] = surfNodes_[c[i] * 2];
                surf[1] = surfNodes_[c[i] * 2 + 1];
                // Position of the corner on the ground plane in node spacings, from the node of the triangle (not
                // wrapped: the corners of a triangle at the end of the map lie beyond it, the texture repeats)
                const float lx = i == 0 ? 0.f : (tri == 0 ? (i == 1 ? -0.5f : 0.5f) : (i == 1 ? 0.5f : 1.f));
                const float ly = i == 0 || (tri == 1 && i == 2) ? 0.f : SURF_ROW;
                const unsigned nodeX = node % width, nodeY = node / width;
                surf[2] = static_cast<float>(nodeX) + 0.5f * static_cast<float>(nodeY & 1u) + lx;
                surf[3] = static_cast<float>(nodeY) * SURF_ROW + ly;
            }
        }
    }
}

void ShoreDistance::appendTriangles(const std::vector<float>& cornerValues, const std::vector<float>& landValues,
                                    const std::vector<float>& swampValues, const std::vector<float>& surfValues)
{
    if((!landValues.empty() && landValues.size() != cornerValues.size())
       || (!swampValues.empty() && swampValues.size() != cornerValues.size())
       || (!surfValues.empty() && surfValues.size() != SURF_FLOATS * cornerValues.size()))
        throw std::invalid_argument("ShoreDistance: one land and swamp value and SURF_FLOATS surf values per corner");
    for(size_t i = 0; i < cornerValues.size(); i++)
    {
        surfCorners_.push_back(surfValues.empty() ? 0.f : surfValues[i * 4]);
        surfCorners_.push_back(surfValues.empty() ? 0.f : surfValues[i * 4 + 1]);
        surfCorners_.push_back(surfValues.empty() ? 0.f : surfValues[i * 4 + 2]);
        surfCorners_.push_back(surfValues.empty() ? 0.f : surfValues[i * 4 + 3]);
    }
    corners_.insert(corners_.end(), cornerValues.begin(), cornerValues.end());
    if(!swampCorners_.empty())
    {
        if(swampValues.empty())
            swampCorners_.resize(swampCorners_.size() + cornerValues.size(), 0.f);
        else
            swampCorners_.insert(swampCorners_.end(), swampValues.begin(), swampValues.end());
    }
    // (the appended triangles lie at the shore: the shade of the land)
    for(size_t i = 0; !levelCorners_.empty() && i < cornerValues.size(); i++)
    {
        levelCorners_.push_back(1.f);
        levelCorners_.push_back(0.f);
    }
    for(size_t i = 0; i < cornerValues.size(); i++)
    {
        attributes_.push_back(cornerValues[i]);
        attributes_.push_back(0.f);
        attributes_.push_back(0.f);
        attributes_.push_back(landValues.empty() ? cornerValues[i] : landValues[i]);
    }
    serial_ = nextSerial();
}

void ShoreDistance::buildSurfDistance(const std::vector<bool>& isWater)
{
    const unsigned width = width_, height = height_, numNodes = width * height;
    constexpr int R = static_cast<int>(SURF_DISTANCE_RADIUS);
    // Steps from the nodes touching both water and land (any side), to skip the texels far from any shore
    std::vector<unsigned char> steps(numNodes, 255);
    std::vector<bool> nodeWater(numNodes);
    std::deque<unsigned> queue;
    for(unsigned node = 0; node < numNodes; node++)
    {
        const unsigned x = node % width, y = node / width;
        const unsigned west = math::neighbourIndex(x, y, 0, width, height),
                       nw = math::neighbourIndex(x, y, 1, width, height),
                       ne = math::neighbourIndex(x, y, 2, width, height);
        unsigned water = 0;
        for(const unsigned tri : {node * 2, node * 2 + 1, west * 2 + 1, nw * 2, nw * 2 + 1, ne * 2})
            water += isWater[tri] ? 1u : 0u;
        nodeWater[node] = water == 6;
        if(water != 0 && water != 6)
        {
            steps[node] = 0;
            queue.push_back(node);
        }
    }
    while(!queue.empty())
    {
        const unsigned node = queue.front();
        queue.pop_front();
        if(steps[node] >= R + 3)
            continue;
        for(unsigned dir = 0; dir < 6; dir++)
        {
            const unsigned n = math::neighbourIndex(node % width, node / width, dir, width, height);
            if(steps[n] > steps[node] + 1)
            {
                steps[n] = static_cast<unsigned char>(steps[node] + 1);
                queue.push_back(n);
            }
        }
    }
    surfTextureSize_ = {{width * SURF_TEXELS, height * SURF_TEXELS}};
    surfTexture_.assign(static_cast<size_t>(surfTextureSize_[0]) * surfTextureSize_[1], 0);
    surfRock_.assign(surfTexture_.size(), 0);
    surfFetch_.assign(surfTexture_.size(), 0);
    for(unsigned j = 0; j < surfTextureSize_[1]; j++)
    {
        for(unsigned i = 0; i < surfTextureSize_[0]; i++)
        {
            const float px = (static_cast<float>(i) + 0.5f) / static_cast<float>(SURF_TEXELS);
            const float py = (static_cast<float>(j) + 0.5f) / static_cast<float>(SURF_TEXELS) * SURF_ROW;
            // Nearest node (about): far from any shore the distance is clamped
            const unsigned ny = std::min(static_cast<unsigned>(std::lround(py / SURF_ROW)), height - 1);
            const unsigned nx =
              static_cast<unsigned>(std::lround(px - 0.5f * static_cast<float>(ny & 1u)) + width) % width;
            const unsigned node = ny * width + nx;
            float d;
            if(steps[node] > R + 2)
                d = nodeWater[node] ? static_cast<float>(R) : -static_cast<float>(R);
            else
                d = getSurfDistanceAt(isWater, px, py);
            const float v = std::clamp(0.5f + 0.5f * d / static_cast<float>(R), 0.f, 1.f);
            surfTexture_[static_cast<size_t>(j) * surfTextureSize_[0] + i] =
              static_cast<uint16_t>(std::lround(v * 65535.f));
            // Rock of the nearest shore and the fetch of the wind: linear between the nodes of the two rows around the
            // texel (odd rows are shifted by half a node spacing)
            const float fy = py / SURF_ROW;
            const int y0 = static_cast<int>(std::floor(fy));
            const float ty = fy - static_cast<float>(y0);
            float rock = 0.f;
            float fetch = 0.f;
            for(int k = 0; k < 2; k++)
            {
                const int yy = y0 + k;
                const auto ry = static_cast<unsigned>((yy % static_cast<int>(height) + static_cast<int>(height))
                                                      % static_cast<int>(height));
                const float fx = px - 0.5f * static_cast<float>(ry & 1u);
                const int x0 = static_cast<int>(std::floor(fx));
                const float tx = fx - static_cast<float>(x0);
                const auto at = [&](const std::vector<float>& field, int xx) {
                    const int w = static_cast<int>(width);
                    return field[ry * width + static_cast<unsigned>((xx % w + w) % w)];
                };
                const float wy = k ? ty : 1.f - ty;
                rock += wy * ((1.f - tx) * at(rockNodes_, x0) + tx * at(rockNodes_, x0 + 1));
                fetch += wy * ((1.f - tx) * at(fetchNodes_, x0) + tx * at(fetchNodes_, x0 + 1));
            }
            surfRock_[static_cast<size_t>(j) * surfTextureSize_[0] + i] =
              static_cast<uint8_t>(std::lround(std::clamp(rock, 0.f, 1.f) * 255.f));
            surfFetch_[static_cast<size_t>(j) * surfTextureSize_[0] + i] =
              static_cast<uint8_t>(std::lround(std::clamp(fetch / static_cast<float>(MAX_DISTANCE), 0.f, 1.f) * 255.f));
        }
    }
    surfSerial_ = nextSerial();
}

float ShoreDistance::getSurfDistanceAt(const std::vector<bool>& isWater, float px, float py) const
{
    const unsigned width = width_, height = height_;
    constexpr int R = static_cast<int>(SURF_DISTANCE_RADIUS);
    // Corners of the two triangles of a node relative to it (node, SW, SE and node, SE, E)
    static constexpr std::array<std::array<std::array<float, 2>, 3>, 2> TRI = {
      {{{{{0.f, 0.f}}, {{-0.5f, SURF_ROW}}, {{0.5f, SURF_ROW}}}}, {{{{0.f, 0.f}}, {{0.5f, SURF_ROW}}, {{1.f, 0.f}}}}}};
    const auto segment = [](float ax, float ay, float bx, float by) {
        // distance of the origin to the segment a-b
        const float dx = bx - ax, dy = by - ay;
        const float len2 = dx * dx + dy * dy;
        const float t = len2 > 0.f ? std::clamp(-(ax * dx + ay * dy) / len2, 0.f, 1.f) : 0.f;
        return std::hypot(ax + t * dx, ay + t * dy);
    };
    const int y0 = static_cast<int>(std::floor(py / SURF_ROW));
    const int x0 = static_cast<int>(std::floor(px));
    const int rows = static_cast<int>(std::ceil(static_cast<float>(R) / SURF_ROW)) + 1;
    float toWater = static_cast<float>(R), toLand = static_cast<float>(R);
    for(int ay = y0 - rows; ay <= y0 + rows; ay++)
    {
        const unsigned wy = static_cast<unsigned>(((ay % static_cast<int>(height)) + static_cast<int>(height))
                                                  % static_cast<int>(height));
        const float oy = static_cast<float>(ay) * SURF_ROW - py;
        for(int ax = x0 - R - 2; ax <= x0 + R + 2; ax++)
        {
            const unsigned wx = static_cast<unsigned>(((ax % static_cast<int>(width)) + static_cast<int>(width))
                                                      % static_cast<int>(width));
            // (the geometry follows the unwrapped rows: odd rows half a node to the right)
            const float ox = static_cast<float>(ax) + 0.5f * static_cast<float>(ay & 1) - px;
            if(ox * ox + oy * oy > static_cast<float>((R + 2) * (R + 2)))
                continue;
            for(unsigned t = 0; t < 2; t++)
            {
                const bool water = isWater[(wy * width + wx) * 2 + t];
                float& best = water ? toWater : toLand;
                std::array<std::array<float, 2>, 3> c;
                for(unsigned k = 0; k < 3; k++)
                    c[k] = {{ox + TRI[t][k][0], oy + TRI[t][k][1]}};
                // Inside (all on the same side of the edges): 0
                const auto side = [&](unsigned k) {
                    const auto& a = c[k];
                    const auto& b = c[(k + 1) % 3];
                    return (b[0] - a[0]) * (-a[1]) - (b[1] - a[1]) * (-a[0]);
                };
                const float s0 = side(0), s1 = side(1), s2 = side(2);
                const bool inside = (s0 >= 0.f && s1 >= 0.f && s2 >= 0.f) || (s0 <= 0.f && s1 <= 0.f && s2 <= 0.f);
                const float d =
                  inside ?
                    0.f :
                    std::min({segment(c[0][0], c[0][1], c[1][0], c[1][1]), segment(c[1][0], c[1][1], c[2][0], c[2][1]),
                              segment(c[2][0], c[2][1], c[0][0], c[0][1])});
                best = std::min(best, d);
            }
        }
    }
    // In water: the distance to land, on land minus the distance to water (0 on the border)
    return toWater <= 0.f ? toLand : -toWater;
}

float ShoreDistance::sampleSurfDistance(float px, float py) const
{
    // As the shader: cubic B-spline over the texels (smooth, rounds the corners of the triangles off a little)
    const float tx = px * static_cast<float>(SURF_TEXELS) - 0.5f;
    const float ty = py / SURF_ROW * static_cast<float>(SURF_TEXELS) - 0.5f;
    const int ix = static_cast<int>(std::floor(tx)), iy = static_cast<int>(std::floor(ty));
    const float fx = tx - static_cast<float>(ix), fy = ty - static_cast<float>(iy);
    const auto weights = [](float f) {
        return std::array<float, 4>{{(1.f - f) * (1.f - f) * (1.f - f) / 6.f,
                                     (4.f - 6.f * f * f + 3.f * f * f * f) / 6.f,
                                     (1.f + 3.f * f + 3.f * f * f - 3.f * f * f * f) / 6.f, f * f * f / 6.f}};
    };
    const auto wx = weights(fx), wy = weights(fy);
    const int tw = static_cast<int>(surfTextureSize_[0]), th = static_cast<int>(surfTextureSize_[1]);
    float sum = 0.f;
    for(int b = 0; b < 4; b++)
    {
        const int y = (((iy - 1 + b) % th) + th) % th;
        for(int a = 0; a < 4; a++)
        {
            const int x = (((ix - 1 + a) % tw) + tw) % tw;
            sum += wx[a] * wy[b] * static_cast<float>(surfTexture_[static_cast<size_t>(y) * tw + x]) / 65535.f;
        }
    }
    return (2.f * sum - 1.f) * static_cast<float>(SURF_DISTANCE_RADIUS);
}

float packShoreEdges(const std::array<int, 3>& edges)
{
    return static_cast<float>((edges[0] + 1) + 3 * (edges[1] + 1) + 9 * (edges[2] + 1));
}

static_assert(sizeof(ShoreEdgeVertex) == 26 * sizeof(float), "ShoreEdgeVertex is read as a packed client array");

void appendShoreEdge(std::vector<ShoreEdgeVertex>& out, const ShoreDistance& shore, unsigned triangle,
                     const ShoreEdgeLayer& layer, const std::array<std::array<float, 2>, 3>& pos,
                     const std::array<float, 3>& shade)
{
    const float* attr = shore.getCornerAttributes().data() + static_cast<size_t>(triangle) * 3 * 4;
    for(unsigned i = 0; i < 3; i++)
    {
        ShoreEdgeVertex v;
        v.x = pos[i][0];
        v.y = pos[i][1];
        v.ice = layer.ice[i];
        v.edges = packShoreEdges(layer.edges);
        v.sand = layer.sand[i];
        v.swamp = shore.hasSwamp() ? shore.getCornerSwamp()[static_cast<size_t>(triangle) * 3 + i] : 0.f;
        v.r = v.g = v.b = shade[i];
        // (level water, water_natural level: the shade of the node relative to level ground and how level the water
        // lies there on the free green and blue, ShoreDistance::setLevelShade)
        const std::vector<float>& level = shore.getCornerLevel();
        if(!level.empty())
        {
            v.g = level[(static_cast<size_t>(triangle) * 3 + i) * ShoreDistance::LEVEL_FLOATS];
            v.b = level[(static_cast<size_t>(triangle) * 3 + i) * ShoreDistance::LEVEL_FLOATS + 1];
        }
        v.keep = 0.5f + 0.5f * layer.keep;
        v.shore = attr[i * 4];
        v.flowX = attr[i * 4 + 1];
        v.flowY = attr[i * 4 + 2];
        v.land = attr[i * 4 + 3];
        v.value = layer.value[i];
        v.below = layer.below[i];
        v.bary0 = i == 0 ? 1.f : 0.f;
        v.bary1 = i == 1 ? 1.f : 0.f;
        v.rays0 = static_cast<float>(layer.rays[0]);
        v.rays1 = static_cast<float>(layer.rays[1]);
        v.rays2 = static_cast<float>(layer.rays[2]);
        v.cell = static_cast<float>(triangle % 2u + (layer.water ? 2u : 0u));
        const size_t surf = (static_cast<size_t>(triangle) * 3 + i) * ShoreDistance::SURF_FLOATS;
        const bool hasSurf = surf + ShoreDistance::SURF_FLOATS <= shore.getCornerSurf().size();
        const float* sv = hasSurf ? &shore.getCornerSurf()[surf] : nullptr;
        v.surfSand = sv ? sv[0] : 0.f;
        v.surfOpen = sv ? sv[1] : 0.f;
        v.surfX = sv ? sv[2] : 0.f;
        v.surfY = sv ? sv[3] : 0.f;
        out.push_back(v);
    }
}

} // namespace graphicsMod::waterSurface
