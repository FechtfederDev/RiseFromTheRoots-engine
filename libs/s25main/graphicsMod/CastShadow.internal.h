// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Internals of the cast shadows (graphicsMod::castShadow) shared by the files of the module: CastShadow.cpp (settings,
// scopes and the sprites collected in a frame), CastShadowSilhouettes.cpp (the silhouettes into the shadow buffers),
// CastShadowReceive.cpp (the shadows on the flat objects and on the objects) and CastShadowPasses.cpp (the GL objects
// and the passes at the end of the objects). Private to these files.

#include "Point.h"
#include "graphicsMod/CastShadow.h"
#include "graphicsMod/EffectBatch.h"
#include "graphicsMod/SpriteBatch.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

class glSmartBitmap;

namespace graphicsMod::castShadow::detail {

/// The colours of the silhouettes carry the darkness divided by this, the texture environment of the silhouette
/// pass multiplies it back (GL_RGB_SCALE): a darkness above 1 (black near the foot) is interpolated linearly along
/// the silhouette and only clamped per pixel
constexpr float COLOR_SCALE = 2.f;
/// Length of the shadow (world pixels) per step of the height buffer (getReceiveRamp): 8 bits reach 510 pixels,
/// the shadow of a tall building at four times the length
constexpr float HEIGHT_UNIT = 2.f;

/// Foot line of a body (Foot::Body) in rows above the origin of its bitmap, at the columns 0, BODY_STRIP, ...,
/// width: the lower edge of the columns, at least the median over all columns (the front edge of a yard stands
/// below the walls behind it), rising to the right at most BODY_FOOT_SLOPE. A wing further back casts from its own
/// lower edge, not onto the ground in front of it.
struct BodyFoot
{
    int width;
    int raise;
    std::vector<int> columns;
    std::vector<float> raises;
};

/// One silhouette: the first quad of a sprite as it was drawn (vertices 0..3 = left top, left bottom, right bottom,
/// right top), its texture and the foot it stands on
struct Quad
{
    GLuint texture;
    std::array<GLfloat, 8> v;
    std::array<GLfloat, 8> tc;
    GLfloat footX, footY;
    /// Flat (the pad of a ship, collectPad): not sheared, darkness given
    bool flat;
    /// Length of the shadow relative to Params::length (a rock, getRockLength; a building, getBuildingLength)
    float lengthScale = 1.f;
    /// Darkness relative to Params::strength (a building, getBuildingStrength)
    float strengthScale = 1.f;
    /// Cast into the shadow buffer of the buildings (getBuildingBlurRadius above 0)
    bool ownBuffer = false;
    float darkness;
    /// Stands on the lower edge of its body (Foot::Body): nothing below the foot in place
    bool body;
    /// Foot line of the body (footY is its median) and the foot of the origin it is measured from
    std::shared_ptr<const BodyFoot> bodyFoot;
    GLfloat originY;
    /// The shadow bitmap of a ship (Foot::Hull): flat, only its rows at the waterline (getHullPad), soft
    bool pad = false;
    /// The shadow bitmap of an object lying on the ground (flatShadow): flat, all of it, darkness and softness
    /// LYING_DARKNESS, LYING_SOFTNESS
    bool lying = false;
    /// Ground mask of the HD texture (0: none, texture coordinate * groundScale): its ground parts cast no shadow
    GLuint ground = 0;
    PointF groundScale = PointF(1.f, 1.f);
    /// Collected under an OwnShadowScope: kept at its end only if its object drew a shadow bitmap on its foot
    bool needsOwnShadow = false;
    /// Alpha test of the sprite as drawn into the frame (getReceiveRamp)
    GLfloat alphaMin = 0.f;
    /// The nature of the map (EdgeScope): the edge of a sprite next to the ground takes its shadow (EDGE_MARK)
    bool edgeMark = false;
    /// Share of the sprite in its pixels, a frame of a blend (BlendScope): it casts getBlendCast of it
    float share = 1.f;
};

/// A vertex of a visible sprite in the receive pass (getReceiveRamp): where it is drawn, where the sun ray through
/// it meets the ground, its height above its foot and the length of its shadow per pixel of height
struct ReceiveVertex
{
    GLfloat x, y, u, v;
    GLfloat landsX, landsY, height, length;
};

/// Visible sprites drawn together in the receive pass, in the order they were drawn into the frame
struct ReceiveRun
{
    GLuint texture;
    GLfloat alphaMin;
    unsigned count;
};

/// Silhouettes drawn together: same texture, same kind (pads have another alpha test)
struct Run
{
    GLuint texture;
    bool pad;
    GLuint ground;
    bool ownBuffer;
    unsigned count;
};

/// One sprite drawn by a flat object on the ground (Receiver): its vertices in State::receiver*
struct ReceiverDraw
{
    GLuint texture;
    GLfloat alphaMin;
    GLint first;
    GLsizei count;
};

/// Vertices of the first quad of a sprite: its body (a quad of its player color may follow)
constexpr GLsizei QUAD_VERTICES = 4;

struct Vertex
{
    GLfloat x, y, u, v;
    GLubyte r, g, b, a;
};

struct Gl
{
    glFramebuffer::Functions fb;
    bool tried = false;
    gl::Program blurProgram, compositeProgram;
    GLint blurTex = -1, blurStep = -1;
    GLint compFrame = -1, compGround = -1, compSharp = -1, compSoft = -1, compSoftOn = -1, compTexel = -1,
          compPadEdge = -1;
    gl::Texture ground, frame, sharp, blurA, blurB;
    gl::Framebuffer sharpFbo, blurAFbo, blurBFbo, groundFbo;
    int width = 0, height = 0;
    /// Shadow buffer of the buildings (getBuildingBlurRadius), made on first use in the size of the others
    GLint compBuildingOn = -1, compBuildingSharp = -1, compBuildingSoft = -1, compBuildingFootSoft = -1,
          compObjectFootSoft = -1;
    gl::Texture buildingSharp, buildingBlurA, buildingBlurB;
    gl::Framebuffer buildingSharpFbo, buildingBlurAFbo, buildingBlurBFbo;
    int buildingWidth = 0, buildingHeight = 0;
    /// The shadow on the objects (getReceiveRamp): programs built and buffers made on first use
    bool receiveTried = false;
    gl::Program heightProgram, receiveProgram;
    GLint heightTex = -1, heightGround = -1, heightGroundOn = -1, heightAlphaMin = -1;
    GLint rcvTex = -1, rcvAlphaMin = -1, rcvHeight = -1, rcvHeightScale = -1, rcvDarknessScale = -1, rcvMargin = -1,
          rcvRamp = -1, rcvDepthOn = -1;
    GLint compReceivedOn = -1, compReceived = -1;
    /// casterHeight: per place the highest caster whose shadow ends there (r its length, g its darkness), kept by
    /// the depth casterDepth; heightBlurB: the same blurred at half size
    gl::Texture casterHeight, receivedShadow, heightBlurA, heightBlurB;
    gl::Framebuffer casterHeightFbo, receivedShadowFbo, heightBlurAFbo, heightBlurBFbo;
    /// receivedShadow with the depth buffer casterDepth (the visible sprites drawn sorted, in front by depth)
    gl::Framebuffer receivedDepthFbo;
    gl::Renderbuffer casterDepth;
    int receiveWidth = 0, receiveHeight = 0;
    /// The vertices of the cover pass (drawCover)
    gl::Buffer coverBuffer;
};

/// getEffectCover: the alpha of the effects into that of the snapshot of the ground (cleared when the objects began)
class EffectCover final : public effectBatch::Cover
{
public:
    explicit EffectCover(State& state) : state_(state) {}
    void bind() const override;
    void blend() const override;
    void unbind() const override;

private:
    State& state_;
};

struct State
{
    State() : effectCover(*this) {}
    State(const State&) = delete;
    State& operator=(const State&) = delete;

    bool active = false;
    /// Share of the darkness kept in the far view of this frame (frame::FrameContext::farViewKeep); at 0 the frame
    /// is silent: the shadows of the original stay left out, nothing is collected or drawn
    float farKeep = 1.f;
    bool silent = false;
    /// A Caster exists: sprites drawn now cast with this foot
    bool casterOn = false;
    DrawPoint casterFoot;
    Foot casterStand = Foot::Origin;
    /// A BodyScope exists: the sprites of this bitmap cast as under a Caster(bodyFoot, Foot::Body)
    const glSmartBitmap* bodyImage = nullptr;
    DrawPoint bodyFoot;
    /// A FacadeScope exists: visible sprites behind the foot line of the body of this bitmap on this foot take on
    /// the shadows of others as its wall
    const glSmartBitmap* facadeImage = nullptr;
    DrawPoint facadeFoot;
    /// An OwnShadowScope exists: single bitmaps drawn now cast if their object draws a shadow bitmap on their foot.
    /// ownShadowFirst: the first quad collected in it, ownShadowFeet: the feet of its shadow bitmaps.
    bool ownShadowOn = false;
    Foot ownShadowStand = Foot::Origin;
    size_t ownShadowFirst = 0;
    std::vector<Position> ownShadowFeet;
    /// A Receiver exists: sprites drawn now are drawn into the snapshot of the ground as well
    bool receiverOn = false;
    std::vector<ReceiverDraw> receivers;
    std::vector<GLfloat> receiverPos, receiverTexCoords;
    std::vector<GLubyte> receiverColors;
    /// The bodies of the trees leaning in the wind (addCover): their cover into the alpha of the snapshot of the
    /// ground
    std::vector<ReceiverDraw> covers;
    std::vector<spriteBatch::Vertex> coverVertices, coverSorted;
    std::vector<Quad> quads;
    std::vector<Vertex> vertices;
    /// Texture coordinates of the vertices in the ground mask of their quad (Quad::ground), empty without one
    std::vector<GLfloat> groundCoords;
    std::vector<unsigned> order, sorted;
    std::vector<uint64_t> sortKeys;
    /// Length of the shadows of the sprites drawn now relative to Params::length (a rock under a RockScope)
    float lengthScale = 1.f;
    /// Decoration under a DecoScope: its low sprites cast a longer shadow (getDecoLength, DECO_TALL)
    bool decoOn = false;
    /// Sprites under an EdgeScope
    bool edgeOn = false;
    /// Share of the frame of a blend drawn now (BlendScope), 0 without one
    float blendShare = 0.f;
    /// Sprites under an Unshaded scope: drawn as they are
    bool unshadedOn = false;
    /// The objects take on the shadows of the others in this frame (getReceiveRamp): every visible sprite in the
    /// order drawn, the vertices of the receive pass
    bool receiving = false;
    /// The receive pass of this frame draws sorted by texture (isReceiveSorted)
    bool receiveSorted = false;
    std::vector<Quad> seen;
    std::vector<ReceiveVertex> receiveVertices;
    std::vector<ReceiveRun> receiveRuns;
    /// Drawn sorted (receiveBatch): per vertex of receiveVertices the depth of its sprite, the sprites sorted
    std::vector<GLfloat> receiveDepths;
    std::vector<unsigned> seenOrder;
    /// getReceivedTexture holds the shadow on the objects of this frame
    bool hasReceived = false;
    /// The alpha of the snapshot of the ground takes on the effects of this frame (getEffectCover)
    bool hasCover = false;
    GLint coverPrevFbo = 0;
    EffectCover effectCover;
    Gl gl;
    Stats stats;
};

void clearReceivers(State& s);

// CastShadow.cpp

/// Vertex and texture coordinate arrays of the sprite drawn now: from the sprite class, else asked from GL
std::pair<const GLvoid*, const GLvoid*> spriteArrays(const frame::SpriteArrays* arrays);

// CastShadowSilhouettes.cpp: the silhouettes into the shadow buffers

/// Foot line of the body of a glSmartBitmap (Foot::Body), computed once per bitmap
std::shared_ptr<const BodyFoot> bodyFoot(const glSmartBitmap& bmp);
/// order: the indices of keys sorted by them, equal ones in the order of their index (as a stable sort): counting
/// sort over the bytes of the key, the lowest byte first (sorted: room for the passes)
void sortByKeys(const std::vector<uint64_t>& keys, uint64_t maxKey, std::vector<unsigned>& order,
                std::vector<unsigned>& sorted);
/// Vertices of all silhouettes, sorted by texture (runs of the same texture are drawn together)
void buildVertices(State& s, const Params& p, std::vector<Run>& runs);
/// The silhouettes (s.vertices in runs) into the shadow buffer of the others and, with buildingBuffer, the runs of the
/// buildings into theirs: r = darkness, g = darkness * relative height, the maximum of all. Both are cleared first,
/// the scissor test (on if scissor) is kept. Leaves the shadow buffer of the last run bound.
void drawSilhouettes(const State& s, const std::vector<Run>& runs, bool buildingBuffer, bool scissor);

// CastShadowReceive.cpp: the shadows on the flat objects (Receiver) and on the objects (getReceiveRamp)

/// Keeps a sprite whose vertex arrays are set now (draw.count of them) for drawReceivers
void collectReceiver(State& s, ReceiverDraw draw, const frame::SpriteArrays* arrays);
/// Draws the sprites of the flat objects into the snapshot of the ground, as they were drawn into the frame (same
/// state, same order). A pixel the objects drew over later differs from the snapshot and stays without shadow, as
/// if the fields had been drawn into it right away.
void drawReceivers(State& s);
/// The cover of the bodies of the trees leaning in the wind (addCover) into the alpha of the snapshot of the
/// ground, over that of the effects: the composite lays the shadow on the ground behind their soft edges as behind
/// the effects. One draw per texture: the cover of all bodies on a pixel is the same in every order. Leaves the
/// alpha test and blending as they were.
void drawCover(State& s);
/// Programs and buffers of the shadow on the objects (getReceiveRamp) in the size of the others (ensureGl). False
/// if they cannot be made (then only the ground takes the shadows).
bool ensureReceive(Gl& gl);
/// The silhouettes (s.vertices, runs as drawn into the shadow buffer) into the height buffer: per place the
/// length of the shadow of the highest of them ending there and its darkness. Leaves the alpha test and blending
/// off.
void drawHeights(State& s, const std::vector<Run>& runs);
/// The visible sprites in the order drawn into the buffer of the shadow on the objects (getReceivedTexture), the
/// front one over the back, reading the casters from heights (the height buffer or its blurred copy). Blend and
/// alpha test are off. scale: screen pixels per pixel of the world.
void drawReceived(State& s, const Params& p, GLuint heights, float scale);

// CastShadowPasses.cpp: the GL objects and the passes at the end of the objects

/// An RGBA8 texture of this size, clamped at its edges, bound to the active unit
gl::Texture makeTexture(int width, int height, GLint filter);
/// A framebuffer drawing into texture, bound. Throws std::runtime_error if it is incomplete.
gl::Framebuffer makeFramebuffer(const glFramebuffer::Functions& fb, GLuint texture);
/// Programs, functions and buffers of the size of the current viewport. False if the driver lacks something
/// (then the shadows of the original are drawn).
bool ensureGl(Gl& gl, int width, int height);
/// Clears the colour buffer of the framebuffer bound now to 0, also outside the scissor box
void clearBuffer(GLbitfield mask);
/// The shadows of the objects collected in s onto the frame bound now (endObjects; viewport: that of the frame, the
/// size of the buffers): the silhouettes into the shadow buffers, the height buffer and the shadow on the objects,
/// the blur, the cover of the effects, then the composite onto the pixels that are still ground
void renderShadows(State& s, const GLint* viewport);
} // namespace graphicsMod::castShadow::detail
