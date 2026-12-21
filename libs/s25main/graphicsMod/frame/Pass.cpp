// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/frame/Pass.h"
#include <utility>

namespace graphicsMod::frame {

namespace {
    using K = reg::Key;
    namespace fp = frameProfile;
} // namespace

const std::array<Pass, NUM_PASSES>& getPasses()
{
    static const std::array<Pass, NUM_PASSES> passes = {{
      // World is the rest of GameWorldView::Draw outside its sections, Clear the first use of the window buffer
      {PassId::Begin,
       "P0_begin",
       0,
       Scene,
       {},
       "without package no look",
       {fp::World, fp::LookBegin, fp::LookSetup, fp::Clear}},
      // The world a second time with flat ids; with the G-buffer also its margin and the bodies of the main pass
      {PassId::MaskGBuffer,
       "P1_mask",
       0,
       Mask | GBuffer,
       {K::wall_light, K::gbuffer, K::object_shadow, K::ground_apron, K::water_reflection},
       "without the mask the passes that read it are off",
       {fp::MaskClear, fp::MaskPass, fp::MaskTerrainPrep, fp::MaskTerrainDraw, fp::MaskOverlays, fp::MaskDeco,
        fp::MaskPlants, fp::MaskEdges, fp::MaskRoads, fp::MaskObjects, fp::MaskShadow, fp::MaskGBufferFlush,
        fp::MaskGBufferMargin}},
      {PassId::Terrain,
       "P2_terrain",
       0,
       Scene,
       {K::terrain, K::water, K::lava, K::deco, K::roads},
       "a layer off draws the original triangles",
       {fp::TerrainPrep, fp::TerrainDraw, fp::Overlays, fp::Deco, fp::Plants, fp::Edges, fp::Roads}},
      // The snapshot and the composite share one section (measured with P5)
      {PassId::ShadowSnapshot, "P3_shadow_snapshot", Scene, Shadow, {K::cast_shadow}, "shadows of the original", {}},
      {PassId::Objects,
       "P4_objects",
       0,
       Scene | Shadow | GBuffer,
       {},
       "the original texture per sprite",
       {fp::Objects}},
      {PassId::ShadowBlend,
       "P5_shadow",
       Shadow,
       Scene,
       {K::cast_shadow},
       "shadows of the original",
       {fp::Shadow, fp::ShadowGround, fp::ShadowBuild, fp::ShadowSharp, fp::ShadowHeights, fp::ShadowBlur,
        fp::ShadowReceived, fp::ShadowComposite, fp::ShadowReceiveBuild}},
      {PassId::GBufferLight,
       "P6_object_shadow",
       GBuffer | Mask | SceneCopy,
       Scene,
       {K::object_shadow, K::cloud_shadow, K::ground_apron, K::lava_glow},
       "pass off",
       {fp::ObjectShadow, fp::GroundApron, fp::CloudShadow, fp::LavaGlow}},
      {PassId::Reflection,
       "P7_reflection",
       GBuffer | Mask | SceneCopy,
       Scene,
       {K::water_reflection},
       "pass off",
       {fp::WaterReflection}},
      {PassId::PostChain,
       "P8_look",
       SceneCopy | Mask,
       Scene,
       {K::look},
       "the world without the look",
       {fp::Look, fp::Pass0, fp::Pass1, fp::Pass2, fp::Pass3, fp::Pass4, fp::Pass5, fp::Pass6, fp::Pass7,
        fp::StoneSpray, fp::ColourBalance}},
      {PassId::Overlays, "P9_overlays", 0, Scene, {K::overlay_font_shown}, "font of the original", {fp::Gui}},
      // Other is the GPU time of the frame outside the world (windows, desktop, cursor)
      {PassId::Ui, "P10_ui", 0, Scene, {}, "the original user interface", {fp::Other}},
    }};
    return passes;
}

const Pass& getPass(PassId id)
{
    return getPasses()[static_cast<unsigned>(id)];
}

void setProfileGroups()
{
    std::vector<frameProfile::Group> groups;
    for(const Pass& pass : getPasses())
    {
        if(!pass.sections.empty())
            groups.push_back({pass.name, pass.sections});
    }
    frameProfile::setGroups(std::move(groups));
}

} // namespace graphicsMod::frame
