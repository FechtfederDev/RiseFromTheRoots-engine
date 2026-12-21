// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

/// The picture of a whole map from above: ground, relief, water with its shore, trees and rocks. Plain data in and
/// pixels out, without the world and without GL, so it can run in a thread and serve any view of a map.
namespace graphicsMod::overview {

using Rgb = std::array<float, 3>;

/// A square texture that repeats, 3 bytes per pixel
struct GroundTexture
{
    unsigned size = 0;
    std::vector<uint8_t> rgb;
};

enum class Surface : uint8_t
{
    Land,
    Snow,
    Water,
    Lava
};
struct Terrain
{
    Surface surface = Surface::Land;
    /// 0..255, the colour where there is no texture
    Rgb color{};
    std::shared_ptr<const GroundTexture> texture;
};

/// Colours that differ between the landscapes
enum class Climate : uint8_t
{
    Green,
    Wasteland,
    Winter
};

enum class Sight : uint8_t
{
    /// Never seen: nothing of the node gets into the picture
    Unseen,
    Fog,
    Visible
};
enum class Growth : uint8_t
{
    None,
    Tree,
    Granite
};
/// What the player knows about a node. The triangles are those of MapNode: t1 below the node, t2 to its right
struct Node
{
    uint8_t terrain1 = 0, terrain2 = 0;
    uint8_t altitude = 0;
    Sight sight = Sight::Unseen;
    Growth growth = Growth::None;
    /// 0 nobody, else the number of the player + 1
    uint8_t owner = 0;

    bool operator==(const Node& o) const
    {
        return terrain1 == o.terrain1 && terrain2 == o.terrain2 && altitude == o.altitude && sight == o.sight
               && growth == o.growth && owner == o.owner;
    }
    bool operator!=(const Node& o) const { return !(*this == o); }
};

/// What stays the same during a game
struct Scene
{
    unsigned width = 0, height = 0;
    Climate climate = Climate::Green;
    std::vector<Terrain> terrains;
    std::vector<Rgb> playerColors;
};

struct PixelRect
{
    unsigned x, y, width, height;
};

class Painter
{
public:
    /// maxWidth: largest width of the picture in pixels
    Painter(Scene scene, unsigned maxWidth);

    unsigned getWidth() const { return width_; }
    unsigned getHeight() const { return height_; }
    /// BGRA, rows from the top. The centre of the first node is at half a node distance from the left and half a row
    /// from the top
    const std::vector<uint8_t>& getPixels() const { return pixels_; }

    /// Brings the picture to these nodes, with the land of the players in their colours at this strength (0 to 1).
    /// Returns the parts that were painted: the same picture as if all of it was. Stops early once isCancelled, the
    /// picture is of no use then
    std::vector<PixelRect> paint(const std::vector<Node>& nodes, float landStrength,
                                 const std::atomic<bool>* isCancelled = nullptr);

private:
    /// Everything about a node the ground around it is painted from, only from nodes the player has seen
    struct NodeGround
    {
        /// Slope to the east and to the south
        float slopeX = 0.f, slopeY = 0.f;
        /// Share of land around the node and far around it
        float land = 0.f, landFar = 0.f;

        bool operator==(const NodeGround& o) const
        {
            return slopeX == o.slopeX && slopeY == o.slopeY && land == o.land && landFar == o.landFar;
        }
    };
    /// Where a pixel is: in the triangle of three nodes
    struct Place
    {
        std::array<unsigned, 3> corners;
        std::array<float, 3> weights;
        /// The triangle: twice the index of its node, one more for t2
        unsigned triangle;
    };

    bool isSeen(unsigned node) const { return nodes_[node].sight != Sight::Unseen; }
    unsigned getNeighbour(unsigned node, unsigned dir) const { return neighbours_[node][dir]; }
    Place getPlace(float nodeX, float row) const;
    /// Index of the terrain, NO_TERRAIN where the player knows none
    unsigned getTerrain(const Place& place) const;
    std::vector<NodeGround> getNodeGrounds() const;
    void findPlainTriangles();
    template<typename T>
    static auto interpolate(const Place& place, const T& getValue);

    /// No node whose ground or trees reach into the rectangle has been seen
    bool isNothingSeen(const PixelRect& rect) const;
    void paintGround(const PixelRect& rect);
    void paintGrowth(const PixelRect& rect);
    void paintLand(const PixelRect& rect);
    Rgb getGroundColor(unsigned x, unsigned y, const Place& place, float nodeX, float row) const;
    Rgb getWaterColor(const Place& place) const;
    float getRelief(const Place& place, float strength) const;

    const Scene scene_;
    /// Pixels per node distance and per row
    unsigned pxPerNode_;
    float pxPerRow_;
    unsigned width_, height_;
    std::vector<std::array<unsigned, 6>> neighbours_;
    /// Pixel of the textures for the columns and rows of the picture
    std::vector<unsigned> textureX_, textureY_;
    /// Uneven brightness over several nodes, -1 to 1
    std::vector<float> patches_;

    std::vector<Node> nodes_;
    std::vector<NodeGround> grounds_;
    /// Triangles that touch only their own kind of terrain, in the order of Place::triangle
    std::vector<uint8_t> plainTriangles_;
    float landStrength_ = -1.f;
    /// The ground without the land of the players and the fog, RGB
    std::vector<uint8_t> ground_;
    std::vector<uint8_t> pixels_;
};

} // namespace graphicsMod::overview
