// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "graphicsMod/core/UnwindCheck.h"
#include "gameTypes/MapCoordinates.h"
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

class GameWorldBase;
class noBase;
namespace graphicsMod::maskProgram {
struct Values;
}
namespace graphicsMod::frame {
struct FrameContext;
} // namespace graphicsMod::frame

/// G-buffer of the world (graphics mod): a second render target
/// of the mask pass with the absolute height and an object id per pixel, as input of a later ray marched shadow pass.
///
/// The mask pass draws as before into the mask of the world look (the mask stays the same bit for bit). The terrain
/// heights (after the roads) and the bodies of the objects (recorded, after the objects) go into the G-buffer, its
/// visible area at the bottom right (same projection, viewport moved by the margin). Shadows fall to the right and
/// downwards, so casters left of and above the visible area matter too: a margin pass afterwards draws only the terrain
/// heights and the objects there, with a projection moved by the margin, into the rest of the G-buffer. Its pixels
/// differ slightly from those the main pass would draw (other rounding of the projection); they only feed the shadows.
///
/// Display only: no game state, only in the mask pass of the world look and only while the switch
/// (setting "gbuffer") is on. Without it, the mask pass draws as before.
namespace graphicsMod::gbuffer {

/// Setting "gbuffer": 0 off (default), 1 the mask pass draws the G-buffer
constexpr unsigned MAX_LEVEL = 1;
void setLevel(unsigned level);
unsigned getLevel();
/// True if the next mask pass draws the G-buffer (switched on, not failed)
bool isWanted();
/// True if the G-buffer can be drawn (not failed): passes that read it (objectShadow) switch it on with them
bool isAvailable();

/// Margin left of and above the visible area in world pixels: the longest shadow (highest caster, Roman harbour
/// 117 pixels, times 0.55 of the sun used by the ray marching)
constexpr unsigned MARGIN_WORLD = 65;
/// Reach of a sprite above its foot and to the sides (world pixels), for the objects of the margin pass
constexpr int SPRITE_UP = 140;
constexpr int SPRITE_SIDE = 80;
/// Margin in screen pixels for screen pixels per world pixel (zoom times DPI scale)
unsigned marginFor(float screenPerWorld);

/// G-buffer: GL_RG16 (without GL 3 or ARB_texture_rg GL_RGBA16, blue and alpha unused), red = absolute height (ground
/// height of the node plus the height above it, world pixels at zoom 1) * HEIGHT_SCALE, green = object id (0 terrain
/// and nothing, else nodeId). A depth buffer (24 bit) beside it keeps the order of the bodies (flushBodies).
constexpr float HEIGHT_SCALE = 64.f;
constexpr float HEIGHT_MAX = 1023.f;
/// Object id of a node: locally unique (repeats every 128 columns and 256 rows), 1..32768
inline unsigned nodeId(const MapPoint pt)
{
    return 1u + (pt.x & 127u) + 128u * (pt.y & 255u);
}

/// Mask pass with the G-buffer: the mask is bound and drawn as before (PostChain::bindMask). The terrain heights and
/// the bodies of the objects (recorded, flushBodies) go into the G-buffer with the margin, its visible part at the
/// bottom right. drawMargin() then draws the margin. Throws if the driver lacks something (the
/// switch then fails, the mask pass draws as before). extras: the figures of this pass go into the G-buffer if the
/// extras are switched on (getExtras; false while no water reflection is drawn in this frame, e.g. far out). margin:
/// false if only passes read it that stay in the view (water reflections): drawMargin() then draws nothing into the
/// margin (its layout stays, so the view lands on the same pixels as with the margin drawn).
class MaskScope
{
public:
    MaskScope(unsigned width, unsigned height, float screenPerWorld, unsigned maskTexture, bool extras = false,
              bool margin = true);
    ~MaskScope();
    MaskScope(const MaskScope&) = delete;
    MaskScope& operator=(const MaskScope&) = delete;
    /// After the main pass: calls draw with the margin pass set up (framebuffer, viewport, projection moved by the
    /// margin); restores them afterwards
    void drawMargin(const std::function<void()>& draw);

private:
    void restore();

    bool active_;
    bool drawMargin_;
    std::array<int, 4> viewport_;
};

/// True while a MaskScope draws the G-buffer (main pass and margin pass)
bool isActive();
/// True in the margin pass: only the G-buffer is drawn there (the mask is complete), captureMask leaves out its draws
/// and only records the bodies
bool isMarginPass();
/// Margin of the current (or last) G-buffer in screen pixels
unsigned getMargin();
/// Last error of the G-buffer (empty: none); after an error the switch stays without effect
const char* getError();

/// Object at a node (GameWorldView::drawObject): its sprite bodies write height and id into the G-buffer. footY: y of
/// the node point in the drawing space of the sprites (a pixel without height map is footY - its y above the foot).
class NodeScope
{
public:
    NodeScope(const GameWorldBase& world, MapPoint pt, float footY);
    ~NodeScope();
    NodeScope(const NodeScope&) = delete;
    NodeScope& operator=(const NodeScope&) = delete;

private:
    bool set_;
};

/// Object ids of figures: FIGURE_ID + figureId(pt), above every node id. Only the water reflections read them, the
/// object shadows leave them out (figures have their own shadows).
constexpr unsigned FIGURE_ID = 32768;
/// Object id of the terrain of the swamp drawn as water (with the extras): the water reflections mirror into it too
constexpr unsigned SWAMP_ID = 65535;
/// Id of a figure at a node: like nodeId, but the row repeats every 128 rows (fits into 16 bits above FIGURE_ID)
inline unsigned figureId(const MapPoint pt)
{
    return FIGURE_ID + 1u + (pt.x & 127u) + 128u * (pt.y & 127u);
}
/// Extras for the water reflections (switch water_reflection at level 2, read from the register): figures write their
/// bodies into the G-buffer too (FigureScope, only in a MaskScope with extras) and the swamp drawn as water gets the id
/// SWAMP_ID. Otherwise the G-buffer stays as before.
bool getExtras();
/// True in a MaskScope whose figures go into the G-buffer (extras switched on and wanted by the pass)
bool hasPassExtras();
/// Reach of the water reflections of a figure (graphicsMod::waterReflection, march up to U_MAX world pixels above the
/// water, sprites up to SPRITE_SIDE to the sides, the foot up to a node away while walking): the water it can mirror in
/// lies on the triangles of the nodes from REFLECT_ROWS_ABOVE rows above to REFLECT_ROWS_BELOW rows below its node and
/// REFLECT_COLUMNS columns to each side
constexpr int REFLECT_ROWS_ABOVE = 2;
constexpr int REFLECT_ROWS_BELOW = 5;
constexpr int REFLECT_COLUMNS = 5;
/// Nodes (index y * width + x) whose figures can mirror in water: waterTriangles has 2 triangles per node (as
/// TerrainRenderer), true for water and what is drawn as water. Wraps like the map. All true if the sizes do not fit.
std::vector<bool> buildReflectingNodes(const std::vector<bool>& waterTriangles, unsigned width, unsigned height);
/// In a pass with the extras the terrain hook sets the nodes figures can mirror on (buildReflectingNodes) in the frame
/// context (frame::World::reflectingNodes): only figures on these nodes go into the G-buffer, the others cannot mirror
/// in water. nullptr (the adapter clears it around each MaskScope): all figures.
/// Figure (settler, animal, ship, fight) drawn at pos, the drawing position of the node it stands on or walks from (its
/// position, else pt): its sprite bodies write height and figure id into the G-buffer. The foot is the position the
/// figure is drawn at while walking, its ground height lies between the two nodes. Display only, reads the figure.
class FigureScope
{
public:
    FigureScope(const frame::FrameContext& context, const GameWorldBase& world, const noBase& figure,
                const DrawPoint& pos, MapPoint pt = MapPoint::invalid());
    ~FigureScope();
    /// Thing without an object (boundary stone) at node pt, drawn with its foot at foot on ground altitude altitude
    FigureScope(const frame::FrameContext& context, const GameWorldBase& world, MapPoint pt, const DrawPoint& foot,
                float altitude);
    FigureScope(const FigureScope&) = delete;
    FigureScope& operator=(const FigureScope&) = delete;

private:
    bool set_;
};
/// Sprite drawn now (spriteHook::draw): its height map and ground mask (hdAssets, 0 none) and the scale of their
/// texture coordinates. With its texture and vertex arrays (2 floats per vertex) its body is recorded and drawn later
/// (recordBody). The ground of the sprite goes into the G-buffer with its height, but with the id of the terrain.
class SpriteScope
{
public:
    SpriteScope(unsigned heightTexture, unsigned groundTexture, const PointF& scale, unsigned texture = 0,
                const float* vertices = nullptr, const float* texCoords = nullptr);
    ~SpriteScope();
    SpriteScope(const SpriteScope&) = delete;
    SpriteScope& operator=(const SpriteScope&) = delete;

private:
    unsigned prevTexture_;
    unsigned prevGroundTexture_;
    PointF prevScale_;
    unsigned prevSpriteTexture_;
    const float* prevVertices_;
    const float* prevTexCoords_;
};

/// For captureMask: true if the body of the sprite drawn now goes into the G-buffer too (an object at a node in a pass
/// with the G-buffer). The mask is drawn as before; the caller then records the body (recordBody) with the uniforms of
/// the program of the mask pass. It is drawn a second time later, only into the G-buffer (a draw into both would leave
/// the mask no longer bit for bit the same: llvmpipe rasterizes a single 8 bit target on another path; switching the
/// draw buffers per sprite cost more than the whole mask pass).
bool hasBody();
/// Keeps the body (quad first..first+3 of the sprite's vertex arrays, its texture, the alpha test of the mode and the
/// minimum alpha of the uniforms; the light texture does not count) for flushBodies. False if it cannot be kept (no
/// vertex arrays known, not a quad): the body is missing in the G-buffer then.
bool recordBody(const maskProgram::Values& values, unsigned light, int first, int count);
/// Draws the recorded bodies into the G-buffer with a program of its own: in the main pass GameWorldView after its
/// objects (the transformation is still that of the recorded draws), in the margin pass StripScope at its end. One
/// draw per texture, height map and alpha test; a depth per body (its number in the frame) keeps the result that of
/// drawing them one by one in their order.
void flushBodies();

/// Terrain (TerrainHook, in the main and in the margin pass): triangles with the absolute height per vertex, only into
/// the G-buffer. positions: 2 floats per vertex in the drawing space (offset per run), heights: 1 float per vertex, or
/// with swamp 2 floats per vertex (height, 1 on the swamp drawn as water: id SWAMP_ID, else 0); runs: first vertex,
/// number of vertices and offset
struct TerrainRun
{
    int first;
    int count;
    Position offset;
};
void drawTerrainHeights(const float* positions, const float* heights, const std::vector<TerrainRun>& runs,
                        bool swamp = false);
/// Nodes beyond the view the margin needs: columns to the left, rows above (0 outside of the margin pass)
std::array<int, 2> getMarginNodes();

/// Part of the margin the scissor of a StripScope keeps: the strip left of the view (its height) or the strip above it
/// (its full width with the corner)
enum class Strip
{
    Left,
    Top
};
/// In the margin pass: what is drawn is cut to the strip. Outside of it nothing happens. Left by an exception, the
/// bodies recorded in the strip are not drawn.
class StripScope
{
public:
    explicit StripScope(Strip strip);
    ~StripScope();
    StripScope(const StripScope&) = delete;
    StripScope& operator=(const StripScope&) = delete;

private:
    bool set_;
    UnwindCheck unwind_;
};

/// The G-buffer of the last mask pass as a texture, for the passes of the same frame that read it (objectShadow).
/// The visible pixel (x, y) (window coordinates, bottom-up) is the texel (x + margin, y); the margin lies left of and
/// above it. False if there is none.
struct Target
{
    unsigned texture;
    /// Size of the texture (at least the visible size plus the margin)
    int width, height;
    unsigned margin;
    /// Screen pixels per world pixel (zoom times DPI scale) of the mask pass
    float screenPerWorld;
};
bool getTarget(Target& target);
/// The G-buffer of the last mask pass (control channel): rows bottom-up as glReadPixels, 4 bytes per pixel = height
/// (red) high, low byte, id (green) high, low byte; size with the margin. False if there is none.
bool read(std::vector<uint8_t>& packed, unsigned& width, unsigned& height);

} // namespace graphicsMod::gbuffer
