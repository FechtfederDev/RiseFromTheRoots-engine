// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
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
namespace graphicsMod::hdGround {
struct Paint;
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
/// -SUN_Y * h) on the screen, right and up (backwards). The light comes from the front left. The sun of the settings
/// (getSun) is this one turned and tilted; at their defaults it is this one exactly.
constexpr float SUN_X = 0.55f;
constexpr float SUN_Y = 0.45f;
/// The measured sun in degrees, rounded: its azimuth on the ground plane as seen from above (clockwise from the back
/// of the map, so 90 is from the right, 180 from the front, 270 from the left) and its elevation (the shadow of
/// SUN_X, SUN_Y lies 0.95 pixels of the ground plane away per pixel of height on the screen, a pixel of height is 1.22
/// pixels of the ground as the map is seen from 35.3 degrees: tan 52 degrees). The settings sun_azimuth and
/// sun_elevation turn it, their defaults a little further round and lower.
constexpr int SUN_AZIMUTH_DEG = 215;
constexpr int SUN_ELEVATION_DEG = 52;

/// Ground plane: screen y of the map times this (rows 28 pixels apart for nodes 56 pixels wide: the triangles of the
/// map are equilateral on the ground)
constexpr float GROUND_Y_SCALE = 1.7320508f;
/// Distance of two nodes in a row of the map in world pixels (on the screen and on the ground plane)
constexpr float NODE_DX = 56.f;

/// Where the world is on the screen in the frame drawn now, for the patterns fixed to the world of the passes over the
/// whole screen (the shadows of the clouds, the glow of the lava)
struct WorldOnScreen
{
    /// World pixel at the centre of the view (GameWorldView offset plus half its size)
    PointF worldCenter;
    /// Centre of the view in pixels of the framebuffer (x right, y up)
    PointF screenCenter;
    /// Screen pixels per world pixel (zoom times the DPI scale)
    float screenPerWorld = 1.f;
    /// Size of the map in world pixels
    PointF mapSize;
};
/// Number of cells of a pattern along a side of the map of mapPx world pixels: about mapPx / cellPx, at least 1, so
/// the pattern repeats exactly with the map
unsigned getPatternCells(float mapPx, float cellPx);

/// The sun as the shear of the cast shadows: a point h pixels above the ground casts its shadow to (x * h, -y * h) on
/// the screen
struct Sun
{
    float x = SUN_X;
    float y = SUN_Y;

    bool operator==(const Sun& other) const { return x == other.x && y == other.y; }
    bool operator!=(const Sun& other) const { return !(*this == other); }
};
/// The sun at these angles in degrees (see SUN_AZIMUTH_DEG): the measured one turned on the ground plane by
/// azimuthDeg - SUN_AZIMUTH_DEG and its shadows longer by getSunLengthScale(elevationDeg); the measured one exactly
/// at its own angles
Sun getSun(int azimuthDeg, int elevationDeg);
/// The sun of the settings sun_azimuth and sun_elevation, one for the shadows of the objects, the terrain, the tall
/// grass, the ground detail, the light of the mountains and the light of the shaders (core/glsl/sun.glsl)
Sun getSun();
/// Length of the shadows at an elevation relative to the measured sun: tan(SUN_ELEVATION_DEG) / tan(elevationDeg),
/// exactly 1 at SUN_ELEVATION_DEG
float getSunLengthScale(int elevationDeg);
/// That of the settings: the shadows with a length of their own (terrain, light of the mountains) scale with it
float getSunLengthScale();
/// Number of the sun of the settings, changes with it (for data built from it)
unsigned getSunKey();

/// Unit direction towards the sun along the ground as seen on the screen (x right, y down): (-x, y) of getSun()
std::array<float, 2> getSunOnScreen();
/// Unit direction towards the sun on the ground plane (x right, y towards the front: screen y times GROUND_Y_SCALE)
std::array<float, 2> getSunOnGround();
/// Unit vector towards the sun in a space with x right, y on the ground towards the front and z up, whose y is drawn
/// shortened by yScale: the sun whose shadow of a point h above the ground falls to (x * h, -y * h) of getSun() on the
/// screen, i.e. its elevation
std::array<float, 3> getSunLight(float yScale) noexcept;

/// Direction of the wind on the screen (x right, y down), unit length, the same for everything that moves with it (the
/// shadows of the clouds, the crowns of the trees): towards the upper right like the flags of the original, which wave
/// to the right; the direction in which the gusts of the ground decoration run over the grass (their phase wave
/// sin(t + dot(root, (-0.045, 0.027))) travels against that vector)
constexpr PointF WIND_DIRECTION(0.857493f, -0.514496f);
/// Time of the wind in seconds: the real time (the clouds and the trees move on while the game is paused); with
/// reproducible frames (devConfig::isReproducible) the time of the game, so every capture shows the same; setting
/// "cloud_shadow_still" holds it at time 0 (measurements of flicker)
double getWindSeconds();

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
    /// Area of the view drawn now on the screen in screen pixels (0 outside a view) and the screen pixels per pixel of
    /// the view (high DPI screens): where the far view starts (getFarViewRange)
    float screenArea = 0.f;
    float screenPerView = 1.f;
    /// The terrain drawn now has HD ground textures (hdGround) for some of its terrains
    bool hdGround = false;
    /// HD ground of the sand of the landscape drawn now, the ground patches of the objects are filled with it
    /// (groundPatches), nullptr: none; and the period of the map in ground pixels (x, y times GROUND_Y_SCALE)
    const hdGround::Paint* sandPaint = nullptr;
    std::array<float, 2> groundPeriodPx = {};
};

/// Far zoom simplification (setting far_zoom_lod): from FAR_ZOOM_FADE down to FAR_ZOOM_GONE the features of a level
/// fade out, below they are left out (smooth, so that nothing pops up while zooming)
constexpr float FAR_ZOOM_FADE = 0.75f;
constexpr float FAR_ZOOM_GONE = 0.6f;

/// Far view (setting map_look): far out the world is drawn as a map, the features too small to be seen fade out and
/// are left out. It starts at the zoom where a screen of this many pixels, 3840 x 2160, starts it, on another screen
/// at that zoom times (area of the reference / area of the screen) to the power of the setting map_look_exponent: a
/// smaller screen shows less of the map at the same zoom and starts further in.
constexpr float FAR_VIEW_REFERENCE_AREA = 3840.f * 2160.f;
/// Zoom of the reference screen where the far view starts with the onset in the middle of the menu
constexpr float FAR_VIEW_START_ZOOM = 1.5f;
/// Factor of that zoom per stage of the setting map_look_onset from its middle stage, higher stages start earlier
/// (further in)
constexpr float FAR_VIEW_ONSET_STEP = 1.25f;
/// The middle stage of map_look_onset, its default
constexpr int FAR_VIEW_MIDDLE_ONSET_STAGE = 2;
/// Exponent of the ratio of the areas per stage of the setting map_look_exponent: 0 starts at the same zoom on every
/// screen, 0.5 where the same part of the map is shown
constexpr float FAR_VIEW_EXPONENT_STEP = 0.05f;
/// Its default stage, 0.35: fitted to the zooms the map look was chosen to start at on a 4K screen (1.45) and on one
/// of 1280 x 800 (0.7); the area alone (0.5) would start it there at 0.53
constexpr int FAR_VIEW_DEFAULT_EXPONENT_STAGE = 7;
/// The far view is full this factor further in than the smallest zoom of the game (ZOOM_FACTORS), on every screen
constexpr float FAR_VIEW_FULL_AHEAD = 1.05f;
/// It starts at least this factor further in than where it is full: no sudden change also where it would start near
/// the smallest zoom (small screens, later onsets)
constexpr float FAR_VIEW_MIN_RANGE = 1.4f;
/// Factor of the zooms the glow of the far view starts and is full at, further in than its colours: the borders light
/// up before the world grows paler
constexpr float FAR_VIEW_GLOW_LEAD = 1.25f;
/// Zooms of the view where the far view starts (0 above) and is full (1 below), start above full
struct FarViewRange
{
    float start = 0.f;
    float full = 0.f;
};
/// Exponent of the ratio of the areas at a stage of map_look_exponent
float getFarViewExponent(int stage);
/// Factor of the zoom where the far view starts at a stage of map_look_onset (1 at FAR_VIEW_MIDDLE_ONSET_STAGE)
float getFarViewOnset(int stage);
/// Zooms where the far view starts and is full in a view of screenArea screen pixels (as the reference without an area)
/// with screenPerView screen pixels per pixel of the view
FarViewRange getFarViewRange(float screenPerView, float screenArea, float exponent, float onset);
/// The range of the glow: both zooms FAR_VIEW_GLOW_LEAD times further in
FarViewRange getFarViewGlowRange(const FarViewRange& range);
/// Share of the far view at zoom: 0 from the start of the range in, 1 from its full out, smooth over the logarithm of
/// the zoom in between (each step of the wheel changes it by as much)
float getFarViewShare(float zoom, const FarViewRange& range);

/// What the frame asks of the views of the far view (graphicsMod::farView). Defined by the adapter (FarViewHooks.cpp),
/// which knows the views, so the frame knows none.
struct FarViewHooks
{
    /// The views are switched on (farView::isEnabled)
    bool (*isEnabled)();
    /// A view is chosen and shown (farView::showsView)
    bool (*showsView)();
};
const FarViewHooks& getFarViewHooks();

/// What the shadows keep far out with the views on and none chosen (setting far_zoom_shadows, in its order)
enum class FarZoomShadows
{
    All,         ///< all effects of the look as near
    None,        ///< the effects left out: no mask pass, no cast shadows, no shadows of the objects
    CastShadows, ///< the cast shadows stay on the ground and the objects, without the mask pass
    GroundOnly   ///< the cast shadows stay on the ground only, without the mask pass
};

struct FrameContext
{
    /// A look package is loaded (worldLook::load)
    bool lookLoaded = false;
    /// The look is switched on (worldLook::setShown); shown only if it is available, see isLookShown
    bool lookOn = false;
    /// Nothing of the look is shown, lookOn keeps its value (worldLook::setHeldBack)
    bool lookHeldBack = false;
    /// Tells whether what the look needs is there, nullptr: it needs nothing (worldLook::setNeeded)
    bool (*isLookNeedThere)() = nullptr;
    /// Number of worldLook::Suppress instances: the world is drawn without the look
    unsigned lookSuppressed = 0;
    /// A worldLook::DrawScope is active (the world is drawn with the look, the mask pass draws it a second time)
    bool lookDrawing = false;
    /// The mask of the capture mode or of the look is drawn (worldLook::MaskScope)
    bool maskActive = false;
    /// The mask drawn now is the ground only, the objects are left out (worldLook::MaskContent::GroundOnly)
    bool maskGroundOnly = false;
    /// Mood of the light shown and the number of moods of the package (worldLook::setMood)
    unsigned mood = 0;
    unsigned numMoods = 0;
    World world;
    /// Function of the adapter for the texture of a bitmap (graphicsMod::spriteHook::getTexture), set while the world
    /// is drawn; nullptr before
    SpriteTextureOf spriteTexture = nullptr;

    /// The look can be shown: a package is loaded or the shaders are switched on without one (setting "shaders"), and
    /// what it needs is there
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
    /// below the level, 0 far out (zoom <= FAR_ZOOM_GONE), smooth in between. While the far view is on, its keep for
    /// every level (farViewKeep).
    float farZoomKeep(unsigned level) const;
    /// Stage of the far view (setting map_look, looked up by its key: 0 without it). With the views on (far_view) the
    /// strongest stage in a view, without one 1 while map_look and far_zoom_shadows are on: far out the effects are
    /// left out, the world keeps its colours
    unsigned farViewStage() const;
    /// What the shadows keep far out where the views are on, none is chosen and the map look is on (setting
    /// far_zoom_shadows, looked up by its key); All everywhere else
    FarZoomShadows farZoomShadows() const;
    /// Zooms where the far view starts and is full in the view drawn now (getFarViewRange with the settings
    /// map_look_exponent and map_look_onset, their defaults without them)
    FarViewRange farViewRange() const;
    /// Share of the far view at the zoom of the view drawn now (getFarViewShare in farViewRange), 0 while it is off.
    /// With the views on: 1 in a view, without one (stage 1) 0 from FAR_ZOOM_FADE in and 1 from FAR_ZOOM_GONE out
    float farViewShare() const;
    /// Share of the glow of the far view: as farViewShare in its glow range (getFarViewGlowRange)
    float farViewGlowShare() const;
    /// Share of their detail the features of the far view keep: 1 - farViewShare. At 0 they are left out.
    float farViewKeep() const { return 1.f - farViewShare(); }
    /// The look draws the image of the world, its mask pass follows (worldLook::isImageBeforeMaskPass)
    bool isImageBeforeMaskPass() const { return lookDrawing && !maskActive; }
};

/// The context of the frame drawn now
const FrameContext& current();

namespace detail {
    /// Writable context: only for the adapter (world look, terrain hook), never for the features
    FrameContext& edit();
    /// Adapter, at the start of a frame: the sun of the GLSL library (core/glsl/sun.glsl) follows the settings; when
    /// they changed, the shaders and the textures made from the sun are built anew (glContext::rebuildShaders)
    void followSun();
} // namespace detail

} // namespace graphicsMod::frame
