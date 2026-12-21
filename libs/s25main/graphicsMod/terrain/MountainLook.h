// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

namespace graphicsMod {
class MapView;
} // namespace graphicsMod

/// Look of the rock of the mountains of the graphics mod, two parts that can be shown alone or together:
///  - seam: the border of the rock to the land around it gets wider with tufts of the land on the rock and flecks of
///    rock on the land (the soft transition of the terrain surface, as at beaches), and stones rolled down from the
///    rock lie on the land at its foot (the pebbles of the ground decoration, denser and larger close to the rock);
///  - material: the rock by its height and slope, from the field of the heights (terrainMountain::Field): lighter,
///    bare rock on tops and ridges, darker scree in hollows and
///    at the foot towards the land. Brightness and tone only, the pattern of the ground texture stays.
/// Display only: what the game shows does not change.
namespace graphicsMod::mountainLook {

/// Stage of the switch "mountain_look", looked up by its key (0 without it): 0 off, 1 the seam, 2 to 4 the seam and the
/// material medium, strong and very strong, 5 the seam, the material strong and a strong slope light, 6 automatic:
/// the stage of the landscape of the game (getAutoStage)
constexpr unsigned MAX_STAGE = 5;
constexpr unsigned AUTO_VALUE = 6;
/// Stage the automatic value shows on a landscape (0 greenland, 1 wasteland, 2 winter; others as greenland): the
/// material on the green and the snowy mountains, only the seam on the wasteland where the material looks worse
unsigned getAutoStage(unsigned landscape);
/// Stage that applies (the automatic value resolved by the landscape of the game, greenland outside of a game)
unsigned getStage();
bool hasSeam();
bool hasMaterial();

/// Material of a stage: strength (0 off, 1 medium, 2 strong, 3 very strong) and the slope light of the original on the
/// rock: its contrast (1 as it is, below 1 calmer) and the share of warm light and cool shade (0 none)
struct Material
{
    float strength;
    float contrast;
    float tint;
};
Material getMaterial(unsigned stage);

/// Rock: the terrains of mountain 1 to 4 and the flat mountain (terrainKinds::isRockTerrain)
std::vector<bool> getRockTriangles(const MapView& view);
/// Per node: closeness to the foot of the rock on the land around it, 1 at a node with rock and other land around it,
/// falling to 0 at FOOT_NODES nodes from it; 0 on nodes with only rock or nothing but water, lava and ice around them.
/// rock per triangle (getRockTriangles)
std::vector<float> getFootCloseness(const MapView& view, const std::vector<bool>& rock);
/// Per node 1 where rock and other land meet and next to it, else 0: the border of the soft transition there is a
/// little wider with patches and flecks (the rock attribute of terrainSurface::appendOverlay)
std::vector<float> getBorder(const MapView& view, const std::vector<bool>& rock);
/// Nodes on the land the stones reach from the foot of the rock
constexpr unsigned FOOT_NODES = 2;

/// Material at the border of the rock. Against water, lava, ice and the swamp the rock keeps the edges of the original
/// (no soft transition), they are drawn without the material, so it fades out there. Per node: the share of the 6
/// triangles around it that are not other land (rock, such ground, the mountain meadow; the edge zone of the field
/// from it: the foot gets darker towards the land only, the mountain meadow has rock of its own) and the strength of
/// the material (0 next to such ground, 1 two nodes away from it)
std::vector<float> getMaterialShare(const MapView& view, const std::vector<bool>& rock);
std::vector<float> getMaterialStrength(const MapView& view, const std::vector<bool>& rock);

/// Stones at the foot of the rock: density (0..1, groundDecoration::Profile::stones) and size at a closeness
float getFootStones(float closeness);
float getFootStoneSize(float closeness);
/// Factor on the density of the grass at a closeness (fewer tufts on the scree at the foot)
float getFootGrass(float closeness);
/// Per node 1 on the rock next to its foot (only rock around it, a node of the foot next to it), else 0: tufts of the
/// land grow a little way up the rock there
std::vector<bool> getRockSide(const MapView& view, const std::vector<bool>& rock);
/// Factor on the density of the grass of the foot next to it on the rock side (getRockSide)
constexpr float ROCK_SIDE_GRASS = 0.8f;

/// GLSL 1.20: the uniform and the function of the material (mountainLookMaterial(color, ground position), reads the
/// field of the heights vMount), placed before main of the terrain surface
const char* getGlsl();
/// Material of the current stage on (the caller binds the field of the heights per vertex) or off for the terrain drawn
/// next
void apply(unsigned program, bool material);

} // namespace graphicsMod::mountainLook
