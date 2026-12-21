// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "gameTypes/Nation.h"
#include "gameData/MaxPlayers.h"
#include <array>
#include <cstdint>
#include <vector>

enum class Visibility : uint8_t;

/// The military view as a map table (register far_view_military_table, a part of the military view as a plan): under
/// each own military building a circle like one engraved in bronze pulses by the power of its troops (a ring with
/// ticks, a light running round it, a wave of light from the middle and sparks rising), the stronger the faster and
/// the brighter. A grid of hexagons lies on the ground, a cell round a node as the triangles of the terrain meet at it.
/// The own border is strong, those of others where the viewer sees them are dashes. The military buildings and
/// catapults of enemies the viewer sees now are highlighted all alike, without a circle, or bear one plain mark in the
/// colour of their owner. A headquarters, the own one or that of an enemy seen now, bears the circle of the full power
/// whatever soldiers stand in it, what rises from it in the colour of its owner.
///
/// Display only: the power is that of the own buildings the military view as a plan reads already; of an enemy the
/// highlight or the mark tells only what the map shows anyway, a building where the viewer sees it, nothing of its
/// troops.
namespace graphicsMod::farView::mapTable {

/// The values of the settings in their units
struct Params
{
    bool isShown;              ///< "far_view_military_table" in the military view as a plan
    float rune;                ///< "far_view_military_rune_percent" as a share, 0 the plain light of the plan
    float slowestSeconds;      ///< "far_view_military_rune_slow_ms" in seconds: the loop of a single private
    float fastestSeconds;      ///< "far_view_military_rune_fast_ms" in seconds: the loop at the full power
    float grid = 0.f;          ///< "far_view_military_grid_percent" as a share: opacity of the lines of the grid
    unsigned gridNodes = 1;    ///< "far_view_military_grid_nodes": nodes across a cell of the grid
    float gridWidth = 1.f;     ///< "far_view_military_grid_width_percent" as a share: width of a line in pixels of the
                               ///< interface
    bool hasBorders = false;   ///< "far_view_military_borders": the own border strong, those of others dashed
    float enemies = 0.f;       ///< "far_view_military_enemy_percent" as a share: the highlight of an enemy, 1 as an own
    bool hasEnemyMark = false; ///< "far_view_military_enemy_mark": a mark of enemies besides the highlight
    bool hasNationOrnament = false; ///< "far_view_military_rune_nation": the ornament of the nation in the circle
    float risePx = 0.f;        ///< "far_view_military_rune_rise_px": world pixels the ornament of a strong circle rises
    unsigned motes = 0;        ///< "far_view_military_rune_motes": motes of light rising from a strong circle
    float enemySoldiers = 0.f; ///< "far_view_military_enemy_soldier_percent" as a share: the light of an enemy
                               ///< soldier, 1 as an own
    float zones = 0.f;         ///< "far_view_military_zones_percent" as a share: opacity of the hatching of the zones
                               ///< of the own land (militaryZones)
    float enemyLand = 0.f;     ///< "far_view_military_enemy_land_percent" as a share: opacity of the dots on the
                               ///< land of enemies
    float zoneLine = 1.f;      ///< Width of a line of the hatching of the zones in pixels of the interface
    float zoneSpacing = 20.f;  ///< World pixels from a line of the hatching of the zones to the next
    float landDot = 2.f;       ///< Width of a dot on the land of enemies in pixels of the interface
    float landSpacing = 20.f;  ///< World pixels from a dot on the land of enemies to the next in its row
};
/// The values of the settings; isShown only while the military view as a plan is shown
Params getParams();

/// The circle is drawn under the military buildings (shown and a share above 0)
bool hasRuneCircle(const Params& params);

/// Seconds of a loop of the circle of a building of a power from 0 to 1: from the slowest to the fastest, the stronger
/// the faster
float getLoopSeconds(const Params& params, float power);

/// The border of a player (ownerPlusOne, as the boundary stones keep it) is dashed for the viewer: that of every other
/// player while the borders of the map table are shown. The own one is solid and its light stronger (getBorderGain).
bool isDashedBorder(const Params& params, unsigned viewerId, unsigned ownerPlusOne);
/// The light of the borders on the plan times this: more while the borders of the map table are shown, else 1
float getBorderGain(const Params& params);

/// The kind of the circle under a building of the nation: with the ornament of the nations that of its nation (the
/// ticks of RuneCircle are those of the Vikings), else RuneCircle for all
SpotKind getCircleKind(bool hasNationOrnament, Nation nation);
/// Share of the ornament between the rings of a circle of radiusPx world pixels at the zoom (pixels of the screen per
/// world pixel): it fades out when the band between the rings gets too narrow to read, then only the plain rings are
/// left
float getOrnamentShare(float radiusPx, float zoom);

/// How strong a circle of a power (0 to 1, getMilitaryStrength) is: 0 up to that of a fortress full of privates,
/// 1 from that of strong troops on; only a strong circle rises and sends up motes
float getRiseShare(float power);
/// World pixels the ornament of a circle of a power rises into the air (at most the setting, the shader bobs it
/// between that and a little lower with the pulse)
float getRisePx(const Params& params, float power);
/// The motes of light a circle of a power sends up (the weaker ones fade in)
float getMotes(const Params& params, float power);
/// Most world pixels the ornament rises: the motes rise from it and stay within the circle's reach upwards
constexpr float MAX_RISE_PX = 30.f;
/// Most motes of a circle (the shader loops over as many)
constexpr unsigned MAX_MOTES = 16;

/// The phase (cycles, 0 to 1) of the pulse of the circle of the military building with this id at the time of the
/// views: the clock of the pulses of the workshops (workshops::PulseClock), its period getLoopSeconds of the power, so
/// a change of the troops changes the speed of the pulse, never its phase
float getPulsePhase(unsigned objId, float power);
/// Forgets the pulses of buildings not seen for a while (a new frame starts)
void forgetPulses();

/// A military building, catapult or headquarters of a player the viewer is not allied with (isEnemy) is highlighted (by
/// Params::enemies): while the map table and the highlight of enemies are shown and only where the viewer sees the
/// building now, never in the fog of war (there the map shows what it saw last). Also with the mark of enemies.
bool highlightsEnemy(const Params& params, bool isEnemy, Visibility visibility);
/// A soldier of a player the viewer is not allied with (isEnemy) keeps his colours and glows in the colour of his owner
/// (by Params::enemySoldiers): while the map table and the light of enemy soldiers are shown and only where the viewer
/// sees his node now
bool lightsEnemySoldier(const Params& params, bool isEnemy, Visibility visibility);
/// Such a building bears the mark of an enemy besides: the same as highlightsEnemy with the mark of enemies chosen
bool marksEnemy(const Params& params, bool isEnemy, Visibility visibility);
/// The mark of an enemy round (x, y) in world pixels, the middle of the ground of the building, in the colour of its
/// owner (0xAARRGGBB): the same for every building, whatever its type or its troops
Spot getEnemyMark(const Params& params, float x, float y, unsigned color);

/// The nodes of the ground are needed: for the grid to follow them or for the zones of the land (the map table and a
/// share of the one or the other above 0)
bool needsGround(const Params& params);
/// The zones of the land are drawn (the map table and a share of the own zones or of the land of enemies above 0)
bool showsZones(const Params& params);
/// The pattern of the zones as the shader takes it (fvZonePattern): the spacing of the lines of the hatching, the width
/// of a line, the spacing of the dots on the land of enemies and the width of a dot; the spacings at least a pixel
std::array<float, 4> getZonePattern(const Params& params);
/// Width of a line of the grid in pixels of the screen at the scale of the interface guiScale (1 at 100 %): as wide at
/// every zoom, wider only with the scale of the interface
float getGridLinePx(const Params& params, float guiScale);
/// The nodes of the ground of a frame: rows of columns nodes from the node (firstX, firstY) as the world view counts
/// them (beyond the edge of the map as it repeats)
struct Ground
{
    int firstX = 0, firstY = 0;
    unsigned columns = 0;
    /// The altitude of each node; empty for none, the grid then lies flat and no zone is drawn
    std::vector<uint8_t> altitudes;
    /// The code of each node by its zone (militaryZones::getCodes), empty for none
    std::vector<uint8_t> zones;
    /// Colour of each player (0xAARRGGBB) for the land of enemies
    std::array<unsigned, MAX_PLAYERS> colors{};
};
/// The nodes of the ground of a frame for the grid and the zones and their texture: a texel per node, its luminance
/// the altitude and its alpha the code of the zone. The adapter keeps it from frame to frame.
class GroundTexture
{
public:
    /// The nodes of the ground of this frame
    void setNodes(Ground nodes);
    const Ground& getNodes() const { return nodes_; }
    /// Uploads the nodes into the texture and binds it to the unit of the ground, false without any nodes
    bool upload();

private:
    Ground nodes_;
    gl::Texture texture_;
};

/// Sets the uniforms of the map table in the colour program (bound) of the map look, every frame, and binds the
/// texture of the ground: the circles glow as much as runeGlow, the glow of the military view as a plan
/// (militaryPlan::Params::glow)
void upload(unsigned program, float runeGlow, GroundTexture& ground);
/// Unbinds the texture of the ground after the colour pass drew
void unbind();

} // namespace graphicsMod::farView::mapTable
