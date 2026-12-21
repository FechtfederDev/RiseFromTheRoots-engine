// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMapTable.h"
#include "RTTR_Assert.h"
#include "driver/GuiScale.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "gameTypes/MapTypes.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace graphicsMod::farView::mapTable {

namespace {
    constexpr float MS_PER_SECOND = 1000.f;
    /// The light of the borders on the map table: the own one strong (the dashes of others take less of it, see
    /// mapLook::BorderLine)
    constexpr float BORDER_GAIN = 2.2f;
    /// The phase as the fraction of the radius stays below a whole pixel
    constexpr float PHASE_SHARE = 0.999f;

    /// The mark of an enemy is as wide as the circle under the weakest own building, a node and a fifth (in world
    /// pixels)
    constexpr float ENEMY_MARK_RADIUS = 1.2f * NODE_WIDTH;
    /// The ornament fades out over a band between the rings of these pixels of the screen and is all there from the
    /// second (FV_ORNAMENT_LOD_FROM_PX and FV_ORNAMENT_LOD_FULL_PX of the shader); the band lies between the rings at
    /// these shares of the radius (FV_RUNE_INNER and FV_RUNE_RING)
    constexpr float ORNAMENT_LOD_FROM_PX = 6.f;
    constexpr float ORNAMENT_LOD_FULL_PX = 12.f;
    constexpr float RUNE_INNER_SHARE = 0.64f;
    constexpr float RUNE_RING_SHARE = 0.8f;
    /// A circle starts to rise at the power of a fortress full of privates and rises all of its height from that of
    /// strong troops on (FV_RUNE_STRONG_FROM and FV_RUNE_STRONG_FULL of the shader)
    constexpr float STRONG_FROM = 0.5f;
    constexpr float STRONG_FULL = 0.8f;
    /// Texture unit of the altitudes of the ground in the colour pass of the map look (it binds 0 to 2)
    constexpr int GROUND_UNIT = 3;

    /// The altitudes of the nodes of this frame for the grid and their texture
    struct Ground
    {
        int firstX = 0, firstY = 0;
        unsigned columns = 0;
        std::vector<uint8_t> altitudes;
        gl::Texture texture;
    };
    Ground& ground()
    {
        static Ground g;
        return g;
    }

    workshops::PulseClock& clock()
    {
        static workshops::PulseClock pulses;
        return pulses;
    }
} // namespace

Params getParams()
{
    return Params{showsMilitaryPlan() && reg::value(reg::Key::far_view_military_table) > 0,
                  static_cast<float>(reg::value(reg::Key::far_view_military_rune_percent)) / 100.f,
                  static_cast<float>(reg::value(reg::Key::far_view_military_rune_slow_ms)) / MS_PER_SECOND,
                  static_cast<float>(reg::value(reg::Key::far_view_military_rune_fast_ms)) / MS_PER_SECOND,
                  static_cast<float>(reg::value(reg::Key::far_view_military_grid_percent)) / 100.f,
                  static_cast<unsigned>(reg::value(reg::Key::far_view_military_grid_nodes)),
                  static_cast<float>(reg::value(reg::Key::far_view_military_grid_width_percent)) / 100.f,
                  reg::value(reg::Key::far_view_military_borders) > 0,
                  static_cast<float>(reg::value(reg::Key::far_view_military_enemy_percent)) / 100.f,
                  reg::value(reg::Key::far_view_military_enemy_mark) > 0,
                  reg::value(reg::Key::far_view_military_rune_nation) > 0,
                  static_cast<float>(reg::value(reg::Key::far_view_military_rune_rise_px)),
                  static_cast<unsigned>(reg::value(reg::Key::far_view_military_rune_motes)),
                  static_cast<float>(reg::value(reg::Key::far_view_military_enemy_soldier_percent)) / 100.f};
}

SpotKind getCircleKind(const bool hasNationOrnament, const Nation nation)
{
    if(!hasNationOrnament)
        return SpotKind::RuneCircle;
    switch(nation)
    {
        case Nation::Romans: return SpotKind::CircleMeander;
        case Nation::Vikings: return SpotKind::RuneCircle;
        case Nation::Africans: return SpotKind::CircleZigzag;
        case Nation::Japanese: return SpotKind::CircleWaves;
        case Nation::Babylonians: return SpotKind::CircleRosettes;
    }
    return SpotKind::RuneCircle;
}

float getOrnamentShare(const float radiusPx, const float zoom)
{
    RTTR_Assert(zoom > 0.f);
    return math::smoothstep(ORNAMENT_LOD_FROM_PX, ORNAMENT_LOD_FULL_PX,
                            (RUNE_RING_SHARE - RUNE_INNER_SHARE) * radiusPx * zoom);
}

float getRiseShare(const float power)
{
    return math::smoothstep(STRONG_FROM, STRONG_FULL, power);
}

float getRisePx(const Params& params, const float power)
{
    return std::min(params.risePx, MAX_RISE_PX) * getRiseShare(power);
}

float getMotes(const Params& params, const float power)
{
    return static_cast<float>(std::min(params.motes, MAX_MOTES)) * getRiseShare(power);
}

bool hasRuneCircle(const Params& params)
{
    return params.isShown && params.rune > 0.f;
}

float getLoopSeconds(const Params& params, const float power)
{
    const float p = std::clamp(power, 0.f, 1.f);
    return params.slowestSeconds + ((params.fastestSeconds - params.slowestSeconds) * p);
}

bool isDashedBorder(const Params& params, const unsigned viewerId, const unsigned ownerPlusOne)
{
    return params.isShown && params.hasBorders && !isOwnLand(viewerId, ownerPlusOne);
}

float getBorderGain(const Params& params)
{
    return params.isShown && params.hasBorders ? BORDER_GAIN : 1.f;
}

float getPulsePhase(const unsigned objId, const float power)
{
    const Params p = getParams();
    if(!hasRuneCircle(p))
        return 0.f;
    return static_cast<float>(clock().getPhase(objId, std::max(getLoopSeconds(p, power), 0.1f), overlay::getSeconds()));
}

void forgetPulses()
{
    clock().forget(overlay::getSeconds());
}

float packRadiusAndPhase(const float radiusPx, const float phase)
{
    return std::floor(radiusPx) + (std::clamp(phase, 0.f, 1.f) * PHASE_SHARE);
}

namespace {
    bool showsEnemy(const Params& params, const bool isEnemy, const Visibility visibility)
    {
        return isEnemy && params.isShown && params.enemies > 0.f && visibility == Visibility::Visible;
    }
} // namespace

bool highlightsEnemy(const Params& params, const bool isEnemy, const Visibility visibility)
{
    return showsEnemy(params, isEnemy, visibility);
}

bool lightsEnemySoldier(const Params& params, const bool isEnemy, const Visibility visibility)
{
    return isEnemy && params.isShown && params.enemySoldiers > 0.f && visibility == Visibility::Visible;
}

bool marksEnemy(const Params& params, const bool isEnemy, const Visibility visibility)
{
    return params.hasEnemyMark && showsEnemy(params, isEnemy, visibility);
}

Spot getEnemyMark(const Params& params, const float x, const float y, const unsigned color)
{
    return Spot{x, y, ENEMY_MARK_RADIUS, std::min(params.enemies, 1.f), color, SpotKind::EnemyMark};
}

bool needsGround(const Params& params)
{
    return params.isShown && params.grid > 0.f;
}

float getGridLinePx(const Params& params, const float guiScale)
{
    RTTR_Assert(guiScale > 0.f);
    return params.gridWidth * guiScale;
}

void setGround(const int firstX, const int firstY, const unsigned columns, std::vector<uint8_t> altitudes)
{
    RTTR_Assert(columns > 0u || altitudes.empty());
    RTTR_Assert(altitudes.empty() || altitudes.size() % columns == 0u);
    Ground& g = ground();
    g.firstX = firstX;
    g.firstY = firstY;
    g.columns = columns;
    g.altitudes = std::move(altitudes);
}

namespace {
    /// Uploads the altitudes of the frame into the texture of the ground, false without any
    bool uploadGround(Ground& g)
    {
        if(g.altitudes.empty())
            return false;
        if(!g.texture.isValid())
            g.texture.create();
        glActiveTexture(GL_TEXTURE0 + GROUND_UNIT);
        glBindTexture(GL_TEXTURE_2D, g.texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, static_cast<GLsizei>(g.columns),
                     static_cast<GLsizei>(g.altitudes.size() / g.columns), 0, GL_LUMINANCE, GL_UNSIGNED_BYTE,
                     g.altitudes.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glActiveTexture(GL_TEXTURE0);
        return true;
    }
} // namespace

void upload(const unsigned program)
{
    const Params p = getParams();
    const float rune = hasRuneCircle(p) ? p.rune * militaryPlan::getParams().glow : 0.f;
    glUniform1f(glGetUniformLocation(program, "fvRune"), rune);
    glUniform1f(glGetUniformLocation(program, "fvRuneNation"), p.hasNationOrnament ? 1.f : 0.f);
    glUniform2f(glGetUniformLocation(program, "fvRuneRise"), std::min(p.risePx, MAX_RISE_PX),
                static_cast<float>(std::min(p.motes, MAX_MOTES)));
    glUniform1f(glGetUniformLocation(program, "bpBorderGain"), getBorderGain(p));
    const float guiScale = static_cast<float>(VIDEODRIVER.getGuiScale().percent()) / 100.f;
    glUniform4f(glGetUniformLocation(program, "fvGrid"), p.isShown ? p.grid : 0.f, static_cast<float>(p.gridNodes),
                getGridLinePx(p, guiScale), guiScale);
    Ground& g = ground();
    const bool hasGround = needsGround(p) && uploadGround(g);
    glUniform1i(glGetUniformLocation(program, "fvGround"), GROUND_UNIT);
    glUniform4f(glGetUniformLocation(program, "fvGroundArea"), static_cast<float>(g.firstX),
                static_cast<float>(g.firstY), hasGround ? static_cast<float>(g.columns) : 0.f,
                hasGround ? static_cast<float>(g.altitudes.size() / g.columns) : 0.f);
}

void unbind()
{
    glActiveTexture(GL_TEXTURE0 + GROUND_UNIT);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}

} // namespace graphicsMod::farView::mapTable
