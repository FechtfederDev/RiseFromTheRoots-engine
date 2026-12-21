// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace graphicsMod {

/// Index into a table of the map view (like DescIdx of the game): 0xFF is none
template<class T>
struct MapIdx
{
    static constexpr uint8_t INVALID = 0xFF;
    uint8_t value = INVALID;

    constexpr MapIdx() = default;
    explicit constexpr MapIdx(uint8_t value) : value(value) {}
    constexpr explicit operator bool() const { return value != INVALID; }
    constexpr bool operator==(MapIdx rhs) const { return value == rhs.value; }
    constexpr bool operator!=(MapIdx rhs) const { return value != rhs.value; }
};

/// A point of the map view: a node (x, y) or a position in pixels, like Point of the game
template<typename T>
struct MapVec
{
    T x = 0, y = 0;

    constexpr MapVec() = default;
    constexpr MapVec(T x, T y) : x(x), y(y) {}
    /// Conversion by static_cast (truncating floats, like Point(Point::Truncate, pt))
    template<typename U>
    constexpr explicit MapVec(const MapVec<U>& pt) : x(static_cast<T>(pt.x)), y(static_cast<T>(pt.y))
    {}

    constexpr bool operator==(const MapVec& other) const { return x == other.x && y == other.y; }
    constexpr bool operator!=(const MapVec& other) const { return !(*this == other); }
    constexpr MapVec operator+(const MapVec& other) const { return MapVec(x + other.x, y + other.y); }
    constexpr MapVec operator-(const MapVec& other) const { return MapVec(x - other.x, y - other.y); }
};
/// A node of the map (MapPoint), a position in pixels (Position), the same with floats (PointF)
using MapPt = MapVec<uint16_t>;
using MapPos = MapVec<int>;
using MapPosF = MapVec<float>;

/// The six neighbours of a node, in the order of the game (Direction)
enum class MapDir : uint8_t
{
    West,
    NorthWest,
    NorthEast,
    East,
    SouthEast,
    SouthWest
};
constexpr std::array<MapDir, 6> MAP_DIRS = {
  {MapDir::West, MapDir::NorthWest, MapDir::NorthEast, MapDir::East, MapDir::SouthEast, MapDir::SouthWest}};

/// Kind of a terrain, in the order of the game (TerrainKind)
enum class MapTerrainKind : uint8_t
{
    Land,
    Water,
    Lava,
    Snow,
    Mountain
};
/// What can be done on a terrain, bits as in the game (ETerrain)
enum class MapTerrainFlag : uint8_t
{
    Walkable = 2,
    Buildable = 8 | 2,
    Mineable = 16 | 2
};

/// A landscape of the description of the map (LandscapeDesc): greenland, wasteland, winter
struct MapLandscape
{
    /// Id in the original game
    uint8_t s2Id = 0;
    bool isWinter = false;
};
/// Tag of the edge types (EdgeDesc)
struct MapEdgeType;

/// What the layers know of a terrain of the description of the map (TerrainDesc and the textures of the renderer):
/// copied when the map is shown, it does not change while it is
struct MapTerrain
{
    MapTerrainKind kind = MapTerrainKind::Land;
    /// Name in the game data (e.g. gl_meadow1)
    std::string name;
    /// Id of the terrain in the original game
    uint8_t s2Id = 0;
    MapIdx<MapLandscape> landscape;
    MapIdx<MapEdgeType> edgeType;
    /// Bits of MapTerrainFlag (ETerrain)
    uint8_t flags = 0;
    /// Number of the animation frames of its texture (0: not loaded, the terrain is not on the map)
    unsigned numFrames = 0;
    /// Texture coordinates of the two triangles (TerrainRenderer: right side up, up side down)
    std::array<MapPosF, 3> rsuCoords, usdCoords;

    /// TerrainDesc::Is
    bool is(MapTerrainFlag what) const { return (flags & static_cast<uint8_t>(what)) == static_cast<uint8_t>(what); }
};

/// The edges drawn between the triangles of a node (TerrainRenderer::Borders): per direction the two edge types
/// and the index of their edge triangles
struct MapEdges
{
    std::array<MapIdx<MapEdgeType>, 2> left_right, right_left, top_down;
    std::array<unsigned, 2> left_right_offset, right_left_offset, top_down_offset;
};

/// Type of a road, in the order of the game (LandRoadType)
enum class MapRoadType : uint8_t
{
    Normal,
    Upgraded,
    Boat,
    Mountain
};

/// A road texture of the renderer (TerrainRenderer::roadTextures, per landscape the road types)
struct MapRoad
{
    /// The renderer has the texture
    bool texture = false;
    MapRoadType type = MapRoadType::Normal;
    MapIdx<MapLandscape> landscape;
};

/// View of the map for the layers of the terrain (graphicsMod::TerrainLayer), without types of the game: filled by the
/// terrain hook (the adapter) from the TerrainRenderer and the WorldDescription. What does not change while the map is
/// shown is copied (size, terrain per triangle, the table of the terrains, the edges per node, the road textures). What
/// the game changes (heights and shading of the nodes and triangles) is read live from the arrays of the renderer:
/// the hook gives the view their addresses again before each frame. Display only, read only.
class MapView
{
public:
    /// Size of a triangle in pixels and of a step of height (gameData/MapConsts.h)
    static constexpr int TR_W = 56;
    static constexpr int TR_H = 28;
    static constexpr int HEIGHT_FACTOR = 5;

    /// Size of the map in nodes
    MapPt size;
    /// Triangles of the map: 2 per node, then the edge triangles
    unsigned numTriangles = 0;
    /// Per node the terrain of its two triangles (bottom, bottom right)
    std::vector<std::array<MapIdx<MapTerrain>, 2>> terrain;
    /// Per terrain index (all terrains of the description), per landscape index
    std::vector<MapTerrain> terrains;
    std::vector<MapLandscape> landscapes;
    /// Per node
    std::vector<MapEdges> borders;
    /// Per road index (landscape * number of road types + road type)
    std::vector<MapRoad> roads;

    /// Live arrays of the renderer: per triangle 3 corners (x, y), per triangle 3 colors (r, g, b), per node its
    /// position (x, y) every nodeStride floats
    struct Live
    {
        const float* corners = nullptr;
        const float* colors = nullptr;
        const float* nodes = nullptr;
        unsigned nodeStride = 0;
    };
    Live live;

    unsigned numNodes() const { return static_cast<unsigned>(size.x) * static_cast<unsigned>(size.y); }
    /// Index of a node (TerrainRenderer::getVertexIdx)
    unsigned vertexIdx(const MapPt pt) const
    {
        return static_cast<unsigned>(pt.y) * static_cast<unsigned>(size.x) + static_cast<unsigned>(pt.x);
    }
    /// The node of an index
    MapPt nodeOf(unsigned idx) const
    {
        return MapPt(static_cast<uint16_t>(idx % size.x), static_cast<uint16_t>(idx / size.x));
    }
    /// The terrain, the landscape of an index (WorldDescription::get)
    const MapTerrain& get(MapIdx<MapTerrain> t) const { return terrains[t.value]; }
    const MapLandscape& get(MapIdx<MapLandscape> l) const { return landscapes[l.value]; }
    unsigned getNumTerrains() const { return static_cast<unsigned>(terrains.size()); }
    /// All terrain indices (DescriptionVector::indices)
    struct TerrainRange
    {
        struct It
        {
            uint8_t i;
            MapIdx<MapTerrain> operator*() const { return MapIdx<MapTerrain>(i); }
            It& operator++()
            {
                ++i;
                return *this;
            }
            bool operator!=(const It& other) const { return i != other.i; }
        };
        uint8_t n;
        It begin() const { return It{0}; }
        It end() const { return It{n}; }
    };
    TerrainRange terrainIndices() const { return TerrainRange{static_cast<uint8_t>(terrains.size())}; }
    /// Neighbour of a node, wrapped around the map (TerrainRenderer::getNeighbour, MapBase::getNeighbour)
    MapPt neighbour(MapPt pt, MapDir dir) const;
    /// Node at distance 2 in one of 12 directions (MapGeometry getNeighbour2: 0 is west, then clockwise), wrapped
    MapPt neighbour2(MapPt pt, unsigned dir) const;
    /// Wraps a position of nodes around the map (makeMapPoint)
    MapPt wrap(MapPos pt) const;
    /// Position of a node on a flat map in pixels (MapGeometry getNodePos)
    static MapPos nodePos(MapPt pt)
    {
        MapPos result(pt.x * TR_W, pt.y * TR_H);
        if(pt.y & 1)
            result.x += TR_W / 2;
        return result;
    }

    /// Live: position of a node in pixels with its height (TerrainRenderer::getVertexPos)
    MapPosF vertexPos(unsigned node) const
    {
        const float* p = live.nodes + static_cast<size_t>(node) * live.nodeStride;
        return MapPosF(p[0], p[1]);
    }
    MapPosF vertexPos(MapPt pt) const { return vertexPos(vertexIdx(pt)); }
    /// Live: corner (0..2) of a triangle in pixels (TerrainRenderer::gl_vertices)
    MapPosF corner(unsigned triangle, unsigned i) const
    {
        const float* p = live.corners + (static_cast<size_t>(triangle) * 3 + i) * 2;
        return MapPosF(p[0], p[1]);
    }
    /// Live: the corners of all triangles (x, y per corner, 3 per triangle)
    const float* corners() const { return live.corners; }
    /// Live: shading of a corner of a triangle (red of TerrainRenderer::gl_colors) and the color
    float shade(unsigned triangle, unsigned i) const
    {
        return live.colors[(static_cast<size_t>(triangle) * 3 + i) * 3];
    }
    std::array<float, 3> color(unsigned triangle, unsigned i) const
    {
        const float* c = live.colors + (static_cast<size_t>(triangle) * 3 + i) * 3;
        return {{c[0], c[1], c[2]}};
    }
};

} // namespace graphicsMod

/// All nodes of a map of this size (MapPt pt), row by row like RTTR_FOREACH_PT
#define GRAPHICS_MOD_FOREACH_NODE(SIZE)                                                 \
    if(const uint16_t graphicsModForeachWidth = (SIZE).x)                               \
        if(const uint16_t graphicsModForeachHeight = (SIZE).y)                          \
            for(::graphicsMod::MapPt pt(0, 0); pt.y < graphicsModForeachHeight; ++pt.y) \
                for(pt.x = 0; pt.x < graphicsModForeachWidth; ++pt.x)
