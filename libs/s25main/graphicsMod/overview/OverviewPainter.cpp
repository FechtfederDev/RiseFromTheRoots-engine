// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/overview/OverviewPainter.h"
#include "RTTR_Assert.h"
#include "graphicsMod/core/MathHelpers.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace graphicsMod::overview {

namespace {
    /// Pixels per node distance: more show nothing new, with less the trees merge into the ground
    constexpr unsigned MAX_PX_PER_NODE = 12;
    constexpr unsigned MIN_PX_PER_NODE = 2;
    /// Node distance over the distance of two rows on the map (MINIMAP_SCALE_X)
    constexpr float ROW_SCALE = 1.1547f;
    /// Side of the squares the picture is painted in, in nodes
    constexpr unsigned TILE_NODES = 16;
    /// A node shows at most this many nodes away from itself: the reach of the samples and of its trees
    constexpr unsigned NODE_REACH = 2;

    constexpr unsigned NO_TERRAIN = 0xFFFFFFFFu;
    constexpr math::GridHash HASH(math::HASH_KEYS_B);
    /// Salts of the hash
    constexpr uint32_t SALT_WARP_X = 1, SALT_WARP_Y = 2, SALT_PATCHES = 3, SALT_GROWTH = 16;

    /// The edges between two terrains wander by this many node distances
    constexpr float EDGE_WARP = 0.16f;
    /// Radius of the samples around a pixel in node distances, they soften the edges
    constexpr float SAMPLE_RADIUS = 0.3f;
    constexpr unsigned NUM_SAMPLES = 9;
    constexpr float GOLDEN_ANGLE = 2.39996f;

    /// Altitude steps to node distances (HEIGHT_FACTOR / TR_W)
    constexpr float ALTITUDE_SCALE = 5.f / 56.f;
    /// Direction to the light: from the left, as the shading of the nodes
    constexpr Rgb LIGHT = {{-0.723f, -0.1f, 0.683f}};
    constexpr float RELIEF_STRENGTH = 1.35f;
    /// Slopes darker or brighter than this show their full relief, the bumps of even ground only this share of it
    constexpr float FULL_RELIEF = 0.22f;
    constexpr float CALM_RELIEF = 0.35f;

    /// Node distances a texture covers
    constexpr float TEXTURE_NODES = 22.f;
    constexpr float FOG_BRIGHTNESS = 0.5f;
    /// More of the colour of the player towards the border of the land
    constexpr float BORDER_GLOW = 0.8f;

    struct ClimateColors
    {
        Rgb deep, middle, shallow, foam;
        Rgb tree;
    };
    constexpr ClimateColors GREEN_COLORS = {{{22.f, 56.f, 96.f}},
                                            {{40.f, 92.f, 130.f}},
                                            {{92.f, 152.f, 160.f}},
                                            {{214.f, 222.f, 206.f}},
                                            {{46.f, 74.f, 34.f}}};
    constexpr ClimateColors WASTELAND_COLORS = {{{58.f, 60.f, 36.f}},
                                                {{80.f, 80.f, 48.f}},
                                                {{106.f, 102.f, 64.f}},
                                                {{156.f, 146.f, 108.f}},
                                                {{66.f, 68.f, 40.f}}};
    constexpr ClimateColors WINTER_COLORS = {{{20.f, 50.f, 88.f}},
                                             {{44.f, 88.f, 124.f}},
                                             {{116.f, 160.f, 182.f}},
                                             {{232.f, 240.f, 244.f}},
                                             {{58.f, 78.f, 66.f}}};
    constexpr Rgb GRANITE_STONE = {{150.f, 146.f, 138.f}};
    /// Snow in the textures is bluish: share of grey in it and on everything else in winter
    constexpr float SNOW_GREY = 0.9f;
    constexpr float WINTER_GREY = 0.7f;
    constexpr float SNOW_BRIGHTNESS = 1.08f;
    /// The textures of the wasteland are dark for a map
    constexpr float WASTELAND_BRIGHTNESS = 1.22f;

    const ClimateColors& getColors(const Climate climate)
    {
        switch(climate)
        {
            case Climate::Green: return GREEN_COLORS;
            case Climate::Wasteland: return WASTELAND_COLORS;
            case Climate::Winter: return WINTER_COLORS;
        }
        return GREEN_COLORS;
    }

    Rgb mix(const Rgb& a, const Rgb& b, const float share)
    {
        return {{a[0] + (b[0] - a[0]) * share, a[1] + (b[1] - a[1]) * share, a[2] + (b[2] - a[2]) * share}};
    }
    Rgb scaled(const Rgb& c, const float factor) { return {{c[0] * factor, c[1] * factor, c[2] * factor}}; }
    void add(Rgb& sum, const Rgb& c, const float factor = 1.f)
    {
        for(unsigned i = 0; i < 3; ++i)
            sum[i] += c[i] * factor;
    }
    Rgb greyed(const Rgb& c, const float share)
    {
        const float grey = (c[0] + c[1] + c[2]) / 3.f;
        return mix(c, {{grey, grey, grey}}, share);
    }
    uint8_t toByte(const float v) { return static_cast<uint8_t>(std::clamp(v + 0.5f, 0.f, 255.f)); }
    /// 1 at the centre, falling to nothing over a few widths
    float bell(const float distance, const float width)
    {
        const float d = distance / width;
        return std::exp(-d * d);
    }

    /// Offset of a sample in node distances, spread evenly over a disc of radius 1
    struct Offset
    {
        float x, y;
    };
    std::array<Offset, NUM_SAMPLES> makeSamples() noexcept
    {
        std::array<Offset, NUM_SAMPLES> samples{};
        for(unsigned i = 0; i < NUM_SAMPLES; ++i)
        {
            const float angle = static_cast<float>(i) * GOLDEN_ANGLE;
            const float radius = std::sqrt((static_cast<float>(i) + 0.5f) / static_cast<float>(NUM_SAMPLES));
            samples[i] = {radius * std::cos(angle), radius * std::sin(angle)};
        }
        return samples;
    }
    const std::array<Offset, NUM_SAMPLES> SAMPLES = makeSamples();

    /// A crown of a tree or a stone
    struct Dab
    {
        /// Centre in node distances and rows, radius in node distances
        float x, y, radius;
        Rgb color;
    };
} // namespace

Painter::Painter(Scene scene, const unsigned maxWidth) : scene_(std::move(scene))
{
    RTTR_Assert(scene_.width > 0u && scene_.height > 0u);
    pxPerNode_ = std::clamp(maxWidth / scene_.width, MIN_PX_PER_NODE, MAX_PX_PER_NODE);
    width_ = scene_.width * pxPerNode_;
    height_ = static_cast<unsigned>(std::lround(static_cast<float>(scene_.height * pxPerNode_) / ROW_SCALE));
    pxPerRow_ = static_cast<float>(height_) / static_cast<float>(scene_.height);

    const unsigned numNodes = scene_.width * scene_.height;
    neighbours_.resize(numNodes);
    for(unsigned node = 0; node < numNodes; ++node)
    {
        for(unsigned dir = 0; dir < 6u; ++dir)
            neighbours_[node][dir] =
              math::neighbourIndex(node % scene_.width, node / scene_.width, dir, scene_.width, scene_.height);
    }

    // The textures repeat a whole number of times, so the ground goes on across the edges of the map
    const auto getRepeats = [](const float nodes) {
        return std::max(1u, static_cast<unsigned>(std::lround(nodes / TEXTURE_NODES)));
    };
    const unsigned repeatsX = getRepeats(static_cast<float>(scene_.width));
    const unsigned repeatsY = getRepeats(static_cast<float>(scene_.height) / ROW_SCALE);
    // In 1/65536 of a texture, for any size of it
    for(unsigned x = 0; x < width_; ++x)
        textureX_.push_back(static_cast<unsigned>((uint64_t(x) * repeatsX * 65536u / width_) & 0xFFFFu));
    for(unsigned y = 0; y < height_; ++y)
        textureY_.push_back(static_cast<unsigned>((uint64_t(y) * repeatsY * 65536u / height_) & 0xFFFFu));

    patches_.resize(numNodes);
    for(unsigned node = 0; node < numNodes; ++node)
        patches_[node] = HASH.unit(node % scene_.width, node / scene_.width, SALT_PATCHES) * 2.f - 1.f;
    constexpr unsigned PATCH_STEPS = 3;
    for(unsigned step = 0; step < PATCH_STEPS; ++step)
    {
        std::vector<float> smooth(numNodes);
        for(unsigned node = 0; node < numNodes; ++node)
        {
            float sum = patches_[node];
            for(const unsigned n : neighbours_[node])
                sum += patches_[n];
            // (the mean of seven values that differ by chance is smaller by the root of seven)
            smooth[node] = std::clamp(sum / 3.f, -1.f, 1.f);
        }
        patches_ = std::move(smooth);
    }

    ground_.assign(static_cast<size_t>(width_) * height_ * 3u, 0);
    pixels_.assign(static_cast<size_t>(width_) * height_ * 4u, 0);
}

Painter::Place Painter::getPlace(const float nodeX, const float row) const
{
    const float rowFloor = std::floor(row);
    const float down = row - rowFloor;
    const unsigned y = math::wrapIndex(static_cast<int>(rowFloor), scene_.height);
    const float along = nodeX - 0.5f * static_cast<float>(y & 1u) + down / 2.f;
    const float alongFloor = std::floor(along);
    const float right = along - alongFloor;
    const unsigned node = y * scene_.width + math::wrapIndex(static_cast<int>(alongFloor), scene_.width);
    const unsigned belowRight = getNeighbour(node, 4);
    if(right < down)
        return {{{node, getNeighbour(node, 5), belowRight}}, {{1.f - down, down - right, right}}, node * 2u};
    return {{{node, belowRight, getNeighbour(node, 3)}}, {{1.f - right, down, right - down}}, node * 2u + 1u};
}

template<typename T>
auto Painter::interpolate(const Place& place, const T& getValue)
{
    return getValue(place.corners[0]) * place.weights[0] + getValue(place.corners[1]) * place.weights[1]
           + getValue(place.corners[2]) * place.weights[2];
}

unsigned Painter::getTerrain(const Place& place) const
{
    const unsigned owner = place.triangle / 2u;
    if(isSeen(owner))
        return place.triangle & 1u ? nodes_[owner].terrain2 : nodes_[owner].terrain1;
    // The triangle belongs to a node nobody has seen: the next known ground goes on
    unsigned nearest = NO_TERRAIN;
    float weight = 0.f;
    for(unsigned i = 0; i < 3; ++i)
    {
        if(isSeen(place.corners[i]) && place.weights[i] >= weight)
        {
            nearest = place.corners[i];
            weight = place.weights[i];
        }
    }
    return nearest == NO_TERRAIN ? NO_TERRAIN : nodes_[nearest].terrain1;
}

std::vector<Painter::NodeGround> Painter::getNodeGrounds() const
{
    // Steps of the mean over the neighbours for the land far around a node
    constexpr unsigned FAR_STEPS = 8;
    // Directions to the neighbours in node distances on the ground, in the order of Direction
    constexpr float ROW = 0.866f;
    constexpr std::array<std::array<float, 2>, 6> DIRS = {
      {{{-1.f, 0.f}}, {{-0.5f, -ROW}}, {{0.5f, -ROW}}, {{1.f, 0.f}}, {{0.5f, ROW}}, {{-0.5f, ROW}}}};

    const auto numNodes = static_cast<unsigned>(nodes_.size());
    std::vector<NodeGround> result(numNodes);
    const auto getOwnLand = [this](const unsigned node) {
        const auto isLand = [this](const unsigned terrain) {
            return scene_.terrains[terrain].surface == Surface::Water ? 0.f : 1.f;
        };
        return (isLand(nodes_[node].terrain1) + isLand(nodes_[node].terrain2)) / 2.f;
    };
    // The mean of the values of the seen neighbours and the node itself, 0 for an unseen node
    const auto getMean = [this](const unsigned node, const auto& getValue) {
        float sum = getValue(node);
        unsigned count = 1;
        for(const unsigned n : neighbours_[node])
        {
            if(isSeen(n))
            {
                sum += getValue(n);
                ++count;
            }
        }
        return sum / static_cast<float>(count);
    };

    std::vector<std::array<float, 2>> slopes(numNodes);
    std::vector<float> land(numNodes), next(numNodes);
    for(unsigned node = 0; node < numNodes; ++node)
    {
        if(!isSeen(node))
            continue;
        land[node] = getOwnLand(node);
        for(unsigned dir = 0; dir < 6u; ++dir)
        {
            const unsigned n = getNeighbour(node, dir);
            if(!isSeen(n))
                continue;
            const float rise =
              static_cast<float>(int(nodes_[n].altitude) - int(nodes_[node].altitude)) * ALTITUDE_SCALE / 3.f;
            slopes[node][0] += rise * DIRS[dir][0];
            slopes[node][1] += rise * DIRS[dir][1];
        }
    }
    for(unsigned node = 0; node < numNodes; ++node)
    {
        if(!isSeen(node))
            continue;
        NodeGround& ground = result[node];
        ground.slopeX = getMean(node, [&slopes](const unsigned n) { return slopes[n][0]; });
        ground.slopeY = getMean(node, [&slopes](const unsigned n) { return slopes[n][1]; });
        ground.land = getMean(node, [&land](const unsigned n) { return land[n]; });
    }
    for(unsigned step = 0; step < FAR_STEPS; ++step)
    {
        for(unsigned node = 0; node < numNodes; ++node)
            next[node] = isSeen(node) ? getMean(node, [&land](const unsigned n) { return land[n]; }) : 0.f;
        std::swap(land, next);
    }
    for(unsigned node = 0; node < numNodes; ++node)
    {
        // In steps too small to see, so a change far away does not repaint half of the sea
        constexpr float STEPS = 64.f;
        result[node].landFar = std::round(land[node] * STEPS) / STEPS;
    }
    return result;
}

void Painter::findPlainTriangles()
{
    const auto numNodes = static_cast<unsigned>(nodes_.size());
    plainTriangles_.assign(static_cast<size_t>(numNodes) * 2u, 0);
    // The six triangles around a node are of one terrain and belong to seen nodes
    std::vector<uint8_t> isPlain(numNodes);
    for(unsigned node = 0; node < numNodes; ++node)
    {
        const unsigned terrain = nodes_[node].terrain1;
        const unsigned west = getNeighbour(node, 0), northWest = getNeighbour(node, 1),
                       northEast = getNeighbour(node, 2);
        isPlain[node] = isSeen(node) && isSeen(west) && isSeen(northWest) && isSeen(northEast)
                        && nodes_[node].terrain2 == terrain && nodes_[west].terrain2 == terrain
                        && nodes_[northWest].terrain1 == terrain && nodes_[northWest].terrain2 == terrain
                        && nodes_[northEast].terrain1 == terrain;
    }
    for(unsigned node = 0; node < numNodes; ++node)
    {
        const unsigned east = getNeighbour(node, 3), southEast = getNeighbour(node, 4),
                       southWest = getNeighbour(node, 5);
        const bool isRightPlain = isPlain[node] && isPlain[southEast];
        plainTriangles_[node * 2u] = isRightPlain && isPlain[southWest];
        plainTriangles_[node * 2u + 1u] = isRightPlain && isPlain[east];
    }
}

float Painter::getRelief(const Place& place, const float strength) const
{
    const float slopeX = interpolate(place, [this](const unsigned n) { return grounds_[n].slopeX; }) * strength;
    const float slopeY = interpolate(place, [this](const unsigned n) { return grounds_[n].slopeY; }) * strength;
    const float light =
      (LIGHT[2] - slopeX * LIGHT[0] - slopeY * LIGHT[1]) / std::sqrt(slopeX * slopeX + slopeY * slopeY + 1.f);
    const float relief = light / LIGHT[2] - 1.f;
    return std::clamp(1.f + relief * std::clamp(std::abs(relief) / FULL_RELIEF, CALM_RELIEF, 1.f), 0.45f, 1.5f);
}

Rgb Painter::getWaterColor(const Place& place) const
{
    const ClimateColors& colors = getColors(scene_.climate);
    const float landFar = interpolate(place, [this](const unsigned n) { return grounds_[n].landFar; });
    const float land = interpolate(place, [this](const unsigned n) { return grounds_[n].land; });
    const Rgb open = mix(colors.deep, colors.middle, std::clamp(landFar * 2.4f, 0.f, 1.f));
    const float near = std::clamp(land * 2.f, 0.f, 1.f);
    return mix(open, colors.shallow, near * std::sqrt(near) * 0.7f);
}

Rgb Painter::getGroundColor(const unsigned x, const unsigned y, const Place& place, const float nodeX,
                            const float row) const
{
    const auto getGround = [&](const Terrain& terrain) {
        if(!terrain.texture)
            return terrain.color;
        const GroundTexture& texture = *terrain.texture;
        const unsigned tx = (textureX_[x] * texture.size) >> 16u, ty = (textureY_[y] * texture.size) >> 16u;
        const uint8_t* const texel = &texture.rgb[(static_cast<size_t>(ty) * texture.size + tx) * 3u];
        Rgb color = {{static_cast<float>(texel[0]), static_cast<float>(texel[1]), static_cast<float>(texel[2])}};
        if(terrain.surface == Surface::Snow)
            return scaled(greyed(color, SNOW_GREY), SNOW_BRIGHTNESS);
        if(scene_.climate == Climate::Winter)
            return greyed(color, WINTER_GREY);
        if(scene_.climate == Climate::Wasteland)
            return scaled(color, WASTELAND_BRIGHTNESS);
        return color;
    };
    const float relief = getRelief(place, RELIEF_STRENGTH);
    const float brightness = 1.f + 0.06f * interpolate(place, [this](const unsigned n) { return patches_[n]; });
    const auto getLit = [&](const Terrain& terrain) {
        // Lava glows by itself
        return scaled(getGround(terrain),
                      brightness * (terrain.surface == Surface::Lava ? 1.f + (relief - 1.f) * 0.4f : relief));
    };
    if(plainTriangles_[place.triangle])
    {
        const Terrain& terrain = scene_.terrains[nodes_[place.triangle / 2u].terrain1];
        return terrain.surface == Surface::Water ? getWaterColor(place) : getLit(terrain);
    }
    Rgb sum{};
    unsigned numLand = 0, numKnown = 0;
    for(const Offset& offset : SAMPLES)
    {
        const unsigned terrain =
          getTerrain(getPlace(nodeX + offset.x * SAMPLE_RADIUS, row + offset.y * SAMPLE_RADIUS * ROW_SCALE));
        if(terrain == NO_TERRAIN)
            continue;
        ++numKnown;
        if(scene_.terrains[terrain].surface != Surface::Water)
        {
            ++numLand;
            add(sum, getLit(scene_.terrains[terrain]));
        }
    }
    if(numKnown == 0u)
        return {};
    if(numLand == numKnown)
        return scaled(sum, 1.f / static_cast<float>(numLand));
    const float land = static_cast<float>(numLand) / static_cast<float>(numKnown);
    const Rgb water = getWaterColor(place);
    const Rgb color = numLand ? mix(water, scaled(sum, 1.f / static_cast<float>(numLand)), land) : water;
    return mix(color, getColors(scene_.climate).foam, bell(land - 0.42f, 0.2f) * 0.34f);
}

bool Painter::isNothingSeen(const PixelRect& rect) const
{
    constexpr auto REACH = static_cast<int>(NODE_REACH);
    const int firstRow = static_cast<int>(static_cast<float>(rect.y) / pxPerRow_) - REACH;
    const int lastRow = static_cast<int>(static_cast<float>(rect.y + rect.height) / pxPerRow_) + REACH;
    const int firstX = static_cast<int>(rect.x / pxPerNode_) - REACH;
    const int lastX = static_cast<int>((rect.x + rect.width) / pxPerNode_) + REACH;
    for(int row = firstRow; row <= lastRow; ++row)
    {
        const unsigned rowStart = math::wrapIndex(row, scene_.height) * scene_.width;
        for(int x = firstX; x <= lastX; ++x)
        {
            if(isSeen(rowStart + math::wrapIndex(x, scene_.width)))
                return false;
        }
    }
    return true;
}

void Painter::paintGround(const PixelRect& rect)
{
    if(isNothingSeen(rect))
    {
        for(unsigned y = rect.y; y < rect.y + rect.height; ++y)
            std::fill_n(&ground_[(static_cast<size_t>(y) * width_ + rect.x) * 3u], rect.width * 3u, uint8_t(0));
        return;
    }
    for(unsigned y = rect.y; y < rect.y + rect.height; ++y)
    {
        uint8_t* out = &ground_[(static_cast<size_t>(y) * width_ + rect.x) * 3u];
        const float row = (static_cast<float>(y) + 0.5f) / pxPerRow_ - 0.5f;
        for(unsigned x = rect.x; x < rect.x + rect.width; ++x, out += 3)
        {
            const float nodeX = (static_cast<float>(x) + 0.5f) / static_cast<float>(pxPerNode_) - 0.5f;
            const Place place = getPlace(nodeX, row);
            const auto getWarp = [&](const uint32_t salt) {
                return (interpolate(
                          place, [&](const unsigned n) { return HASH.unit(n % scene_.width, n / scene_.width, salt); })
                        - 0.5f)
                       * 2.f * EDGE_WARP;
            };
            float sampleX = nodeX, sampleRow = row;
            if(!plainTriangles_[place.triangle])
            {
                sampleX += getWarp(SALT_WARP_X);
                sampleRow += getWarp(SALT_WARP_Y);
            }
            const Rgb color = getGroundColor(x, y, place, sampleX, sampleRow);
            for(unsigned i = 0; i < 3; ++i)
                out[i] = toByte(color[i]);
        }
    }
}

void Painter::paintGrowth(const PixelRect& rect)
{
    const ClimateColors& colors = getColors(scene_.climate);
    std::vector<Dab> dabs;
    const auto addDabs = [&](const int nodeX, const int row) {
        const unsigned x = math::wrapIndex(nodeX, scene_.width), y = math::wrapIndex(row, scene_.height);
        const Node& node = nodes_[y * scene_.width + x];
        if(node.sight == Sight::Unseen || node.growth == Growth::None)
            return;
        const bool isTree = node.growth == Growth::Tree;
        const unsigned numDabs = isTree ? 3u : 2u;
        for(uint32_t i = 0; i < numDabs; ++i)
        {
            uint32_t salt = SALT_GROWTH + i * 8u;
            const auto getRandom = [&](const float from, const float to) {
                return from + (to - from) * HASH.unit(x, y, salt++);
            };
            const float spread = i ? 0.55f : 0.36f;
            Dab dab{};
            dab.x = static_cast<float>(nodeX) + 0.5f * static_cast<float>(y & 1u) + getRandom(-spread, spread);
            dab.y = static_cast<float>(row) + getRandom(-spread, spread);
            dab.radius = i ? getRandom(0.17f, 0.36f) : getRandom(0.28f, 0.43f);
            if(!isTree)
                dab.radius *= 0.72f;
            dab.color = scaled(isTree ? colors.tree : GRANITE_STONE, getRandom(0.8f, 1.2f));
            dabs.push_back(dab);
        }
    };
    const auto pxPerNode = static_cast<float>(pxPerNode_);
    constexpr auto REACH = static_cast<int>(NODE_REACH);
    const int firstRow = static_cast<int>(static_cast<float>(rect.y) / pxPerRow_) - REACH;
    const int lastRow = static_cast<int>(static_cast<float>(rect.y + rect.height) / pxPerRow_) + REACH;
    const int firstX = static_cast<int>(rect.x / pxPerNode_) - REACH;
    const int lastX = static_cast<int>((rect.x + rect.width) / pxPerNode_) + REACH;
    for(int row = firstRow; row <= lastRow; ++row)
    {
        for(int x = firstX; x <= lastX; ++x)
            addDabs(x, row);
    }
    // What stands further down covers what is behind it
    std::stable_sort(dabs.begin(), dabs.end(), [](const Dab& a, const Dab& b) { return a.y < b.y; });

    const auto forPixels = [&](const float centreX, const float centreY, const float radius, const auto& paintPixel) {
        const auto first = [](const float v, const unsigned limit) {
            return static_cast<unsigned>(std::max(v, static_cast<float>(limit)));
        };
        const auto end = [](const float v, const unsigned limit) {
            return static_cast<unsigned>(std::clamp(v, 0.f, static_cast<float>(limit)));
        };
        for(unsigned y = first(centreY - radius, rect.y); y < end(centreY + radius + 1.f, rect.y + rect.height); ++y)
        {
            for(unsigned x = first(centreX - radius, rect.x); x < end(centreX + radius + 1.f, rect.x + rect.width); ++x)
                paintPixel(&ground_[(static_cast<size_t>(y) * width_ + x) * 3u],
                           (static_cast<float>(x) + 0.5f - centreX) / radius,
                           (static_cast<float>(y) + 0.5f - centreY) / radius);
        }
    };
    const auto getCentre = [&](const Dab& dab) {
        return std::pair<float, float>((dab.x + 0.5f) * pxPerNode, (dab.y + 0.5f) * pxPerRow_);
    };
    // Shadows first, so they fall on the ground and not on the trees in front
    for(const Dab& dab : dabs)
    {
        const auto [x, y] = getCentre(dab);
        forPixels(x + 0.22f * pxPerNode, y + 0.12f * pxPerNode, dab.radius * 1.25f * pxPerNode,
                  [](uint8_t* pixel, const float dx, const float dy) {
                      const float dark = 0.3f * std::max(1.f - dx * dx - dy * dy, 0.f);
                      for(unsigned i = 0; i < 3; ++i)
                          pixel[i] = toByte(static_cast<float>(pixel[i]) * (1.f - dark));
                  });
    }
    for(const Dab& dab : dabs)
    {
        const auto [x, y] = getCentre(dab);
        const float radius = dab.radius * pxPerNode;
        forPixels(x, y, radius, [&](uint8_t* pixel, const float dx, const float dy) {
            const float cover = std::clamp((1.f - std::sqrt(dx * dx + dy * dy)) * radius, 0.f, 1.f);
            const float light = std::clamp(1.f - 0.42f * dx - 0.16f * dy, 0.5f, 1.5f);
            for(unsigned i = 0; i < 3; ++i)
                pixel[i] = toByte(static_cast<float>(pixel[i]) * (1.f - cover) + dab.color[i] * light * cover);
        });
    }
}

void Painter::paintLand(const PixelRect& rect)
{
    for(unsigned y = rect.y; y < rect.y + rect.height; ++y)
    {
        const uint8_t* in = &ground_[(static_cast<size_t>(y) * width_ + rect.x) * 3u];
        uint8_t* out = &pixels_[(static_cast<size_t>(y) * width_ + rect.x) * 4u];
        const float row = (static_cast<float>(y) + 0.5f) / pxPerRow_ - 0.5f;
        for(unsigned x = rect.x; x < rect.x + rect.width; ++x, in += 3, out += 4)
        {
            const Place place = getPlace((static_cast<float>(x) + 0.5f) / static_cast<float>(pxPerNode_) - 0.5f, row);
            float seen = 0.f, brightness = 0.f;
            for(unsigned i = 0; i < 3; ++i)
            {
                const Sight sight = nodes_[place.corners[i]].sight;
                if(sight == Sight::Unseen)
                    continue;
                seen += place.weights[i];
                brightness += place.weights[i] * (sight == Sight::Fog ? FOG_BRIGHTNESS : 1.f);
            }
            // The nearest of three nodes has at least a third of the weights: where it is unseen, all is black
            const float shown = std::clamp(1.f - 3.f * (1.f - seen), 0.f, 1.f);
            Rgb color{};
            if(shown > 0.f)
            {
                color = {{static_cast<float>(in[0]), static_cast<float>(in[1]), static_cast<float>(in[2])}};
                // The owner with the largest share of the place, so the land ends at the line between the nodes
                unsigned owner = 0;
                float ownerShare = 0.f;
                for(unsigned i = 0; i < 3; ++i)
                {
                    const Node& node = nodes_[place.corners[i]];
                    if(node.sight == Sight::Unseen)
                        continue;
                    float share = 0.f;
                    for(unsigned j = 0; j < 3; ++j)
                    {
                        const Node& other = nodes_[place.corners[j]];
                        if(other.sight != Sight::Unseen && other.owner == node.owner)
                            share += place.weights[j];
                    }
                    if(share > ownerShare)
                    {
                        owner = node.owner;
                        ownerShare = share;
                    }
                }
                if(owner && landStrength_ > 0.f)
                {
                    const float atBorder = std::clamp(2.f * (1.f - ownerShare / seen), 0.f, 1.f);
                    color = mix(color, scene_.playerColors[owner - 1u],
                                std::min(0.9f, landStrength_ * (1.f + BORDER_GLOW * atBorder)));
                }
                color = scaled(color, brightness / seen * shown);
            }
            out[0] = toByte(color[2]);
            out[1] = toByte(color[1]);
            out[2] = toByte(color[0]);
            out[3] = 0xFF;
        }
    }
}

std::vector<PixelRect> Painter::paint(const std::vector<Node>& nodes, const float landStrength,
                                      const std::atomic<bool>* const isCancelled)
{
    RTTR_Assert(nodes.size() == neighbours_.size());
    const std::vector<Node> oldNodes = std::exchange(nodes_, nodes);
    const std::vector<NodeGround> oldGrounds = std::exchange(grounds_, getNodeGrounds());
    const bool isAllNew = oldNodes.empty();
    const bool isLandNew = isAllNew || landStrength != landStrength_;
    landStrength_ = landStrength;
    findPlainTriangles();

    enum class Change : uint8_t
    {
        None,
        Land,
        Ground
    };
    const unsigned tilesX = (scene_.width + TILE_NODES - 1u) / TILE_NODES;
    const unsigned tilesY = (scene_.height + TILE_NODES - 1u) / TILE_NODES;
    std::vector<Change> tiles(static_cast<size_t>(tilesX) * tilesY,
                              isAllNew ? Change::Ground : isLandNew ? Change::Land : Change::None);
    const auto markTiles = [&](const unsigned node, const Change change) {
        constexpr auto REACH = static_cast<int>(NODE_REACH) + 1;
        const auto nodeX = static_cast<int>(node % scene_.width), row = static_cast<int>(node / scene_.width);
        for(const int dy : {-REACH, 0, REACH})
        {
            for(const int dx : {-REACH, 0, REACH})
            {
                Change& tile = tiles[math::wrapIndex(row + dy, scene_.height) / TILE_NODES * tilesX
                                     + math::wrapIndex(nodeX + dx, scene_.width) / TILE_NODES];
                tile = std::max(tile, change);
            }
        }
    };
    for(unsigned node = 0; !isAllNew && node < nodes_.size(); ++node)
    {
        const Node& now = nodes_[node];
        const Node& before = oldNodes[node];
        const bool isGroundSame =
          now.terrain1 == before.terrain1 && now.terrain2 == before.terrain2 && now.growth == before.growth
          && (now.sight == Sight::Unseen) == (before.sight == Sight::Unseen) && grounds_[node] == oldGrounds[node];
        if(!isGroundSame)
            markTiles(node, Change::Ground);
        else if(now != before)
            markTiles(node, Change::Land);
    }

    std::vector<PixelRect> painted;
    for(unsigned tileY = 0; tileY < tilesY; ++tileY)
    {
        const auto getTop = [this](const unsigned tile) {
            return std::min(height_, static_cast<unsigned>(static_cast<float>(tile * TILE_NODES) * pxPerRow_));
        };
        for(unsigned tileX = 0; tileX < tilesX; ++tileX)
        {
            const Change change = tiles[tileY * tilesX + tileX];
            if(change == Change::None)
                continue;
            if(isCancelled && *isCancelled)
                return painted;
            const unsigned left = tileX * TILE_NODES * pxPerNode_, top = getTop(tileY);
            const PixelRect rect{left, top, std::min(width_, left + TILE_NODES * pxPerNode_) - left,
                                 (tileY + 1u == tilesY ? height_ : getTop(tileY + 1u)) - top};
            if(change == Change::Ground)
            {
                paintGround(rect);
                paintGrowth(rect);
            }
            paintLand(rect);
            painted.push_back(rect);
        }
    }
    return painted;
}

} // namespace graphicsMod::overview
