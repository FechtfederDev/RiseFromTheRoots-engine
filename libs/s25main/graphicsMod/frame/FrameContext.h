// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <vector>

class GameWorldViewer;
class glArchivItem_BitmapBase;

namespace graphicsMod::terrainShadow {
struct Field;
}
namespace graphicsMod::riverFlow {
struct Field;
}

/// Frame context of the graphics mod: what the parts of the mod need to know about the frame drawn now, in one place.
/// Only the adapter fills it (the world look with its draw and mask scopes, the terrain hook), the features only read
/// it. It replaces the questions of the features to the world look (worldLook::appliesToWorld, isMaskPass, getMood)
/// and the hand over of data between features (setCurrentField, setReflectingNodes, TerrainHook::setViewer), so that
/// the features need not include the world look (which includes the passes of the features) and the include graph has
/// no cycle. Display only: nothing here goes into game state, savegames, replays or network.
namespace graphicsMod::frame {

/// Direction of the sun, measured on the shadow bitmaps of the original (trees MAP_0_Z 200..320 against 350..470,
/// best overlap of the sheared silhouette): a point h pixels above the ground casts its shadow to (SUN_X * h,
/// -SUN_Y * h) on the screen, right and up (backwards). The light comes from the front left. One direction for the
/// shadows of the objects, the terrain, the tall grass, the ground detail and the light of the mountains; fixed until
/// the sun can move.
constexpr float SUN_X = 0.55f;
constexpr float SUN_Y = 0.45f;

/// Ground plane: screen y of the map times this (rows 28 pixels apart for nodes 56 pixels wide: the triangles of the
/// map are equilateral on the ground)
constexpr float GROUND_Y_SCALE = 1.7320508f;
/// Distance of two nodes in a row of the map in world pixels (on the screen and on the ground plane)
constexpr float NODE_DX = 56.f;

/// Unit direction towards the sun along the ground as seen on the screen (x right, y down): (-SUN_X, SUN_Y)
std::array<float, 2> getSunOnScreen();
/// Unit direction towards the sun on the ground plane (x right, y towards the front: screen y times GROUND_Y_SCALE)
std::array<float, 2> getSunOnGround();
/// Unit vector towards the sun in a space with x right, y on the ground towards the front and z up, whose y is drawn
/// shortened by yScale: the sun whose shadow of a point h above the ground falls to (SUN_X * h, -SUN_Y * h) on the
/// screen, i.e. its elevation
std::array<float, 3> getSunLight(float yScale) noexcept;

struct SpriteTexture;
/// Texture of a single bitmap drawn directly (the HD replacement if there is one), as the sprite hook draws it
using SpriteTextureOf = SpriteTexture (*)(glArchivItem_BitmapBase& bmp);

/// Data of the world drawn now, read only (built by the terrain hook for the map)
struct World
{
    /// Viewer of the world drawn now (fog of war, what is shown on the ground), nullptr: none
    const GameWorldViewer* viewer = nullptr;
    /// Heights of the shadows of the terrain of the map drawn now (terrainShadow), nullptr: none
    const terrainShadow::Field* shadowField = nullptr;
    /// Flow of the rivers of the map drawn now and the time its build took (riverFlow), nullptr: none
    const riverFlow::Field* riverField = nullptr;
    float riverBuildMs = 0.f;
    /// Nodes figures can mirror in water on (gbuffer, map width per row), nullptr: all; only while the G-buffer of the
    /// mask pass is drawn
    const std::vector<bool>* reflectingNodes = nullptr;
    unsigned reflectingWidth = 0;
    /// Zoom factor of the view drawn now (GameWorldView::getZoomFactor), 1 outside a view
    float zoom = 1.f;
    /// The terrain drawn now has HD ground textures (hdGround) for some of its terrains
    bool hdGround = false;
};

/// Far zoom simplification (setting far_zoom_lod): from FAR_ZOOM_FADE down to FAR_ZOOM_GONE the features of a level
/// fade out, below they are left out (smooth, so that nothing pops up while zooming)
constexpr float FAR_ZOOM_FADE = 0.75f;
constexpr float FAR_ZOOM_GONE = 0.6f;

struct FrameContext
{
    /// A look package is loaded (worldLook::load)
    bool lookLoaded = false;
    /// The look is switched on (worldLook::setShown); shown only if it is available, see isLookShown
    bool lookOn = false;
    /// Nothing of the look is shown, lookOn keeps its value (worldLook::setHeldBack)
    bool lookHeldBack = false;
    /// Number of worldLook::Suppress instances: the world is drawn without the look
    unsigned lookSuppressed = 0;
    /// A worldLook::DrawScope is active (the world is drawn with the look, the mask pass draws it a second time)
    bool lookDrawing = false;
    /// The mask of the capture mode or of the look is drawn (worldLook::MaskScope)
    bool maskActive = false;
    /// Mood of the light shown and the number of moods of the package (worldLook::setMood)
    unsigned mood = 0;
    unsigned numMoods = 0;
    World world;
    /// Function of the adapter for the texture of a bitmap (graphicsMod::spriteHook::getTexture), set while the world
    /// is drawn; nullptr before
    SpriteTextureOf spriteTexture = nullptr;

    /// The look can be shown: a package is loaded or the shaders are switched on without one (setting "shaders")
    bool isLookAvailable() const;
    /// Main switch: the look is available and switched on
    bool isLookShown() const { return lookOn && !lookHeldBack && isLookAvailable(); }
    /// What is drawn of the world now gets the new look: the look is shown, not suppressed and this is not a mask
    /// pass (worldLook::appliesToWorld)
    bool isLookActive() const { return isLookShown() && !lookSuppressed && !maskActive; }
    /// The look draws the world a second time for its mask (worldLook::isMaskPass)
    bool isMaskPass() const { return lookDrawing && maskActive; }
    /// Far zoom simplification: share of its detail a feature of the level (1 hardly visible far out, 2 more visible)
    /// keeps at the zoom of the view drawn now. 1 near (zoom >= FAR_ZOOM_FADE) and while the setting far_zoom_lod is
    /// below the level, 0 far out (zoom <= FAR_ZOOM_GONE), smooth in between.
    float farZoomKeep(unsigned level) const;
    /// The look draws the image of the world, its mask pass follows (worldLook::isImageBeforeMaskPass)
    bool isImageBeforeMaskPass() const { return lookDrawing && !maskActive; }
};

/// The context of the frame drawn now
const FrameContext& current();

namespace detail {
    /// Writable context: only for the adapter (world look, terrain hook), never for the features
    FrameContext& edit();
} // namespace detail

} // namespace graphicsMod::frame
