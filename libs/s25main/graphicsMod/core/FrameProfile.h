// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

/// Frame profiler of the graphics mod (Steam Deck performance). Measures where the time of a frame goes, on the
/// real GPU of the real device, in the normal game (not in the capture mode). Display only: it reads clocks and, in the
/// sync modes, waits for the GPU (glFinish); it never changes the game.
///
/// Off by default, switched on by the environment (so that no setting ends up in a CONFIG.INI): the variable
/// FRAMEPROFILE and the PROFILE_* ones of core/DevConfig, which reads them.
namespace graphicsMod::frameProfile {

enum Section
{
    World,       ///< GameWorldView::Draw as a whole
    TerrainPrep, ///< TerrainRenderer::Draw: hook frame start and sorting the visible triangles
    TerrainDraw, ///< terrain triangles (the shaders of land, water, lava, mountains) without the overlays
    Overlays,    ///< overlays of the soft transitions, coast, decoration, plants (including the next three)
    Deco,        ///< ground decoration (build of the vertices and draw)
    Plants,      ///< reeds and swamp plants
    Edges,       ///< edges between terrains
    Roads,       ///< roads
    Objects,     ///< buildings, figures, trees, flags: the loop over the visible nodes
    LookBegin,   ///< start of the world look (target of the world, mask), the parts below included
    LookSetup,   ///< variant and textures of the look chain
    MaskClear,   ///< mask target bound and cleared
    Clear,       ///< clearScreen of the frame (first use of the buffer of the window)
    MaskPass,    ///< second draw of the world with flat ids for the look (inner sections are not recorded)
    Look,        ///< passes of the look package (color, light net), the part outside of the passes below
    Pass0,
    Pass1,
    Pass2,
    Pass3,
    Pass4,
    Pass5,
    Pass6,
    Pass7,  ///< the first eight passes of the look package one by one
    Gui,    ///< names and productivity overlay, construction aids
    Shadow, ///< cast shadows: ground snapshot before the objects, silhouettes, blur and composite after them
    Other,  ///< everything else of the frame draw (windows, desktop, cursor), only as GPU time
    // Inside the mask pass, CPU only (the GPU time of the mask pass is one section): the sections of the world drawn
    // a second time
    MaskTerrainPrep,
    MaskTerrainDraw,
    MaskOverlays,
    MaskDeco,
    MaskPlants,
    MaskEdges,
    MaskRoads,
    MaskObjects,
    MaskShadow,
    // Per draw of a sprite in the mask pass, only with PROFILE_MASK_SPRITES=1 (a clock read per draw)
    MaskSprites,    ///< captureMask: bodies, shadows and player colors of the sprites
    MaskSoftShadow, ///< of these the soft shadows of HD textures (GLSL)
    MaskLight,      ///< of these the bodies with the program of the wall light
    ObjectShadow,   ///< shadows of the objects on each other (ray marching in the G-buffer), before the look
    // Inside the mask pass with the G-buffer, CPU only
    MaskGBufferFlush,  ///< bodies recorded in the main pass drawn into the G-buffer (gbuffer::flushBodies)
    MaskGBufferMargin, ///< margin pass: heights and bodies of the strips left of and above the view
    WaterReflection,   ///< reflections in the water: copy of the world and the pass (after the object shadows)
    LavaGlow,          ///< glow of the lava on its surroundings (after the passes of the look)
    CloudShadow,       ///< shadows of the clouds over the world (after the object shadows, before the reflections)
    GroundApron,       ///< calm ground at the foot of the buildings (before the object shadows)
    ColourBalance,     ///< colour balance of the classes of the world (last pass of the look)
    /// Inside t_prep, CPU only and outside the mask pass (addCpu, the terrain hook): per layer of the terrain its start
    /// of the frame (with a build) and its share of the visible nodes
    TerrainLayerWater,
    TerrainLayerGround,
    TerrainLayerSnow,
    TerrainLayerLava,
    TerrainLayerDeco,
    TerrainLayerPlants,
    TerrainLayerGrass,
    TerrainLayerRoads,
    TerrainLayerShadow,
    TerrainLayersBegin, ///< of these: the starts of the frame of all layers
    TerrainLayersNodes, ///< of these: the visible nodes of all layers
    // Inside Shadow (the cast shadows after the objects), one by one
    ShadowGround,       ///< flat objects drawn into the snapshot of the ground (castShadow::Receiver)
    ShadowBuild,        ///< silhouettes sorted and their vertices built (CPU)
    ShadowSharp,        ///< silhouettes drawn into the shadow buffers
    ShadowHeights,      ///< silhouettes drawn into the height buffer (the objects take on the shadows)
    ShadowBlur,         ///< blur of the shadow buffers and the height buffer
    ShadowReceived,     ///< visible sprites drawn into the buffer of the shadow on the objects
    ShadowComposite,    ///< copy of the frame and the shadows put onto it
    ShadowReceiveBuild, ///< of ShadowReceived: the vertices of the visible sprites built (CPU)
    NumSections
};

bool isOn();
/// True if the terrain hook times its layers (tl_* sections): only with PROFILE_LAYERS=1 (devConfig), the timing itself
/// costs CPU time
bool isLayerTiming();
/// Adds CPU time measured by the caller to a section of this frame (inclusive only, no GPU time, not in a group);
/// nothing inside the mask pass or while the profiler is off
void addCpu(Section section, double ms);
/// True while a GL timer query of the profiler is running (other timer queries must not nest into it)
bool isGpuTiming();

void beginFrame();
/// After the draw of the windows, before the buffer swap
void endDraw();
/// After the buffer swap
void endFrame();
/// Called by endFrame at the end of every frame, also while the profiler is off (the frame statistics of the log,
/// graphicsMod::frameStats, outside the core); nullptr: none
void setFrameListener(void (*listener)());

/// Zoom level the profiler wants to hold now (the index into ZOOM_FACTORS), with or without a smooth transition. The
/// driver of the game applies the camera wishes to the world view once per main loop (the capture mode, also without
/// its control socket).
struct ZoomWish
{
    unsigned level;
    bool smooth;
};
std::optional<ZoomWish> getZoomWish();

/// Pixels of the world the profiler wants to scroll the view in this frame (none without PROFILE_PAN); zoom is
/// the zoom factor of the view (the speed is given in screen pixels). Only the first call of a frame scrolls.
struct PanWish
{
    int dx, dy;
};
std::optional<PanWish> getPanWish(float zoom);

/// True once every PROFILE_ALL_KEY seconds of the world frames: the driver of the game presses the all key of the mod
/// then (to measure its fade)
bool takeAllKeyWish();

/// Offset of the world view in pixels of the world the profiler wants (PROFILE_CAMERA): once, at the first world frame
std::optional<std::pair<int, int>> takeCameraWish();

/// Input the profiler wants now (PROFILE_INPUT), from 1 s after the first world frame one item every 0.3 s, at most one
/// per call: a click is a move of the mouse to the point (pixels of the window) and a left click there in a later
/// frame, after the world view has drawn the point under the mouse
struct InputWish
{
    enum class Kind
    {
        Move,
        Click,
        Escape,
        Key
    };
    Kind kind;
    char32_t key;
    int x, y;
};
std::optional<InputWish> takeInputWish();

/// File for the frame just drawn (PROFILE_SHOT): once, 0.5 s after the last input (1 s after the first world frame
/// without input), so that a run shows what it measured
std::optional<std::string> takeShotWish();

/// Sections reported together under one name (the passes of the frame, graphicsMod::frame::getPasses). Per group the
/// GPU times of its sections are summed (exclusive) and their CPU times without the sections nested in them
/// (exclusive, so nested sections of the same group are not counted twice): columns p_<name>_cpu and p_<name>_gpu of
/// the file of the frames and pass:<name>=cpu/gpu per interval. A section belongs to one group at most.
struct Group
{
    std::string name;
    std::vector<Section> sections;
};
void setGroups(std::vector<Group> groups);
/// Ends the program at the end of the recording (PROFILE_SECONDS), set by the adapter; nullptr: it goes on
void setQuit(void (*quit)());

/// Measures the section from construction to destruction (nested sections are allowed, times are inclusive)
class Scope
{
    int section_;
    double start_ = 0.;
    bool inner_ = false;

public:
    explicit Scope(Section section);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

/// Fine timing of the mask pass per draw (MaskSprites, MaskSoftShadow, MaskLight): only while the profiler runs, inside
/// the mask pass and with PROFILE_MASK_SPRITES=1, else it does nothing
class MaskScope
{
    int section_ = -1;
    double start_ = 0.;

public:
    explicit MaskScope(Section section);
    ~MaskScope();
    MaskScope(const MaskScope&) = delete;
    MaskScope& operator=(const MaskScope&) = delete;
};

} // namespace graphicsMod::frameProfile
