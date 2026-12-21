// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/MountainLook.h"
#include "RTTR_Assert.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/terrain/MapView.h"
#include "graphicsMod/terrain/TerrainKinds.h"
#include "helpers/containerUtils.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>

namespace graphicsMod::mountainLook {

namespace {
    const graphicsMod::glsl::Source GLSL("terrain/MountainLook.glsl");

    /// Material per stage (see getMaterial): the strong slope light of stage 5 for comparison
    constexpr std::array<Material, MAX_STAGE + 1> MATERIALS = {{
      {.strength = 0.f, .contrast = 1.f, .tint = 0.f},
      {.strength = 0.f, .contrast = 1.f, .tint = 0.f},
      {.strength = 1.f, .contrast = 0.8f, .tint = 0.3f},
      {.strength = 2.f, .contrast = 0.6f, .tint = 0.6f},
      {.strength = 3.f, .contrast = 0.5f, .tint = 0.8f},
      {.strength = 2.f, .contrast = 1.8f, .tint = 1.f},
    }};
    /// Stage of the automatic value per landscape (greenland, wasteland, winter), the judgement of the user
    constexpr std::array<unsigned, 3> AUTO_STAGES = {2u, 1u, 2u};
    /// Stones at the foot: density right at the rock (about one stone in every fourth cell of the pebbles there) and
    /// size (1: pebbles of 1 to 3 pixels; the stones rolled down are about twice that)
    constexpr float FOOT_STONE_DENSITY = 0.25f;
    constexpr float FOOT_STONE_SIZE = 2.5f;
    /// Grass at the foot: share of the tufts left out right at the rock (the stones stay visible)
    constexpr float FOOT_GRASS_THIN = 0.25f;

    /// The 6 triangles around a node: its own two, the second of the west neighbour, both of the north west one and
    /// the first of the north east one
    std::array<unsigned, 6> getTrianglesAround(const MapView& view, MapPt pt)
    {
        const auto tri = [&](MapDir dir, unsigned j) { return (view.vertexIdx(view.neighbour(pt, dir)) * 2) + j; };
        const unsigned idx = view.vertexIdx(pt);
        return {{idx * 2, (idx * 2) + 1, tri(MapDir::West, 1), tri(MapDir::NorthWest, 0), tri(MapDir::NorthWest, 1),
                 tri(MapDir::NorthEast, 0)}};
    }

    /// Land next to the rock: not the mountain meadow (its texture has rock of its own), water, lava, ice or the swamp
    bool isOtherLand(const MapView& view, MapIdx<MapTerrain> t)
    {
        return view.get(t).kind == MapTerrainKind::Land && !terrainKinds::isIceTerrain(view, t)
               && !terrainKinds::isSwampTerrain(view, t);
    }

    /// Ground the rock keeps the edges of the original against: water, lava, ice and the swamp
    bool isHardGround(const MapView& view, MapIdx<MapTerrain> t)
    {
        const MapTerrainKind kind = view.get(t).kind;
        return kind == MapTerrainKind::Water || kind == MapTerrainKind::Lava || terrainKinds::isIceTerrain(view, t)
               || terrainKinds::isSwampTerrain(view, t);
    }

    /// Per node: rock and ground the rock keeps its edges against around it
    std::vector<bool> getHardNodes(const MapView& view, const std::vector<bool>& rock)
    {
        const MapPt size = view.size;
        std::vector<bool> hard(static_cast<size_t>(size.x) * size.y, false);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            bool hasRock = false, hasHard = false;
            for(const unsigned tri : getTrianglesAround(view, pt))
            {
                RTTR_Assert(tri < rock.size());
                hasRock = hasRock || rock[tri];
                hasHard = hasHard || (!rock[tri] && isHardGround(view, view.terrain[tri / 2][tri % 2]));
            }
            hard[view.vertexIdx(pt)] = hasRock && hasHard;
        }
        return hard;
    }

    /// Per node: rock and other land around it (the foot of the rock)
    std::vector<bool> getFootNodes(const MapView& view, const std::vector<bool>& rock)
    {
        const MapPt size = view.size;
        std::vector<bool> foot(static_cast<size_t>(size.x) * size.y, false);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            bool hasRock = false, hasLand = false;
            for(const unsigned tri : getTrianglesAround(view, pt))
            {
                RTTR_Assert(tri < rock.size());
                hasRock = hasRock || rock[tri];
                hasLand = hasLand || (!rock[tri] && isOtherLand(view, view.terrain[tri / 2][tri % 2]));
            }
            foot[view.vertexIdx(pt)] = hasRock && hasLand;
        }
        return foot;
    }
} // namespace

unsigned getAutoStage(const unsigned landscape)
{
    return landscape < AUTO_STAGES.size() ? AUTO_STAGES[landscape] : AUTO_STAGES[0];
}

unsigned getStage()
{
    // The switch is looked up by its key, without it the look is off
    static const reg::Entry* const entry = reg::find("mountain_look");
    if(!entry)
        return 0u;
    const auto value = static_cast<unsigned>(reg::value(reg::keyOf(*entry)));
    if(value != AUTO_VALUE)
        return std::min(value, MAX_STAGE);
    return getAutoStage(landscapeChoice::getLandscape().value_or(0u));
}

bool hasSeam()
{
    return getStage() >= 1;
}

bool hasMaterial()
{
    return getMaterial(getStage()).strength > 0.f;
}

Material getMaterial(unsigned stage)
{
    return MATERIALS[std::min(stage, MAX_STAGE)];
}

std::vector<bool> getRockTriangles(const MapView& view)
{
    std::vector<bool> rock(view.terrain.size() * 2, false);
    for(unsigned tri = 0; tri < rock.size(); tri++)
    {
        const MapTerrain& td = view.get(view.terrain[tri / 2][tri % 2]);
        rock[tri] = td.kind == MapTerrainKind::Mountain && terrainKinds::isRockTerrain(td.s2Id);
    }
    return rock;
}

std::vector<float> getFootCloseness(const MapView& view, const std::vector<bool>& rock)
{
    const MapPt size = view.size;
    const std::vector<bool> foot = getFootNodes(view, rock);
    // Distance in nodes from the foot over the nodes with land around them (breadth first)
    constexpr unsigned UNREACHED = FOOT_NODES + 1;
    std::vector<unsigned> dist(foot.size(), UNREACHED);
    std::vector<MapPt> front;
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        if(foot[view.vertexIdx(pt)])
        {
            dist[view.vertexIdx(pt)] = 0;
            front.push_back(pt);
        }
    }
    for(unsigned d = 1; d < UNREACHED && !front.empty(); d++)
    {
        std::vector<MapPt> next;
        for(const MapPt pt : front)
        {
            for(const MapDir dir : MAP_DIRS)
            {
                const MapPt nb = view.neighbour(pt, dir);
                const unsigned i = view.vertexIdx(nb);
                if(dist[i] <= d)
                    continue;
                const auto around = getTrianglesAround(view, nb);
                const bool onLand = helpers::containsIf(around, [&](unsigned tri) {
                    return !rock[tri] && isOtherLand(view, view.terrain[tri / 2][tri % 2]);
                });
                if(!onLand)
                    continue;
                dist[i] = d;
                next.push_back(nb);
            }
        }
        front = std::move(next);
    }
    std::vector<float> closeness(foot.size(), 0.f);
    for(unsigned i = 0; i < closeness.size(); i++)
        closeness[i] = 1.f - (static_cast<float>(dist[i]) / static_cast<float>(UNREACHED));
    return closeness;
}

std::vector<float> getBorder(const MapView& view, const std::vector<bool>& rock)
{
    const MapPt size = view.size;
    const std::vector<bool> foot = getFootNodes(view, rock);
    std::vector<float> border(foot.size(), 0.f);
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        bool nearFoot = foot[view.vertexIdx(pt)];
        for(const MapDir dir : MAP_DIRS)
            nearFoot = nearFoot || foot[view.vertexIdx(view.neighbour(pt, dir))];
        border[view.vertexIdx(pt)] = nearFoot ? 1.f : 0.f;
    }
    return border;
}

std::vector<float> getMaterialShare(const MapView& view, const std::vector<bool>& rock)
{
    const MapPt size = view.size;
    std::vector<float> share(static_cast<size_t>(size.x) * size.y, 0.f);
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        unsigned count = 0;
        for(const unsigned tri : getTrianglesAround(view, pt))
        {
            RTTR_Assert(tri < rock.size());
            if(rock[tri] || !isOtherLand(view, view.terrain[tri / 2][tri % 2]))
                count++;
        }
        share[view.vertexIdx(pt)] = static_cast<float>(count) / 6.f;
    }
    return share;
}

std::vector<float> getMaterialStrength(const MapView& view, const std::vector<bool>& rock)
{
    const MapPt size = view.size;
    const std::vector<bool> hard = getHardNodes(view, rock);
    std::vector<float> strength(hard.size(), 1.f);
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        const unsigned i = view.vertexIdx(pt);
        if(hard[i])
        {
            strength[i] = 0.f;
            continue;
        }
        for(const MapDir dir : MAP_DIRS)
        {
            if(hard[view.vertexIdx(view.neighbour(pt, dir))])
                strength[i] = 0.5f;
        }
    }
    return strength;
}

std::vector<bool> getRockSide(const MapView& view, const std::vector<bool>& rock)
{
    const MapPt size = view.size;
    const std::vector<bool> foot = getFootNodes(view, rock);
    std::vector<bool> side(foot.size(), false);
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        const auto around = getTrianglesAround(view, pt);
        if(helpers::containsIf(around, [&](unsigned tri) { return !rock[tri]; }))
            continue;
        for(const MapDir dir : MAP_DIRS)
        {
            if(foot[view.vertexIdx(view.neighbour(pt, dir))])
                side[view.vertexIdx(pt)] = true;
        }
    }
    return side;
}

float getFootStones(float closeness)
{
    return FOOT_STONE_DENSITY * closeness * closeness;
}

float getFootGrass(float closeness)
{
    return 1.f - (FOOT_GRASS_THIN * closeness);
}

float getFootStoneSize(float closeness)
{
    return 1.f + ((FOOT_STONE_SIZE - 1.f) * closeness);
}

const char* getGlsl()
{
    return GLSL;
}

void apply(unsigned program, bool material)
{
    static unsigned cachedProgram = 0;
    static GLint on = -1, light = -1;
    if(cachedProgram != program)
    {
        cachedProgram = program;
        on = glGetUniformLocation(program, "uMountainLookOn");
        light = glGetUniformLocation(program, "uMountainLight");
    }
    const Material m = material ? getMaterial(getStage()) : MATERIALS[0];
    if(on >= 0)
        glUniform1f(on, m.strength);
    if(light >= 0)
        glUniform2f(light, m.contrast, m.tint);
}

} // namespace graphicsMod::mountainLook
