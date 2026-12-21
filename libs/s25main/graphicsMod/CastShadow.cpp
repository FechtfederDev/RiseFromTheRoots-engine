// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/CastShadow.h"
#include "CaptureMask.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/EffectBatch.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "hd/HdAssets.h"
#include "ogl/glBitmapItem.h"
#include "ogl/glSmartBitmap.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "s25util/Log.h"
#include "s25util/colors.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace graphicsMod::castShadow {

namespace {
    using Clock = std::chrono::steady_clock;

    // CAST SHADOW PRESETS: strength, length, fade, softness of the levels 1..3
    constexpr std::array<Params, MAX_LEVEL + 1> PRESETS = {
      {{0.f, 0.f, 0.f, 0.f}, {0.60f, 0.9f, 0.45f, 0.5f}, {0.84f, 1.0f, 0.55f, 0.7f}, {1.04f, 1.15f, 0.55f, 0.85f}}};
    /// The colours of the silhouettes carry the darkness divided by this, the texture environment of the silhouette
    /// pass multiplies it back (GL_RGB_SCALE): a darkness above 1 (black near the foot) is interpolated linearly along
    /// the silhouette and only clamped per pixel
    constexpr float COLOR_SCALE = 2.f;
    /// Height (sprite pixels) over which a shadow fades at least: low objects (figures, fields) keep their darkness
    constexpr float MIN_FADE_HEIGHT = 40.f;
    /// Height of a decoration sprite (world pixels) from which on its shadow is not lengthened any more (DecoScope)
    constexpr float DECO_TALL = 40.f;
    /// Columns (sprite pixels) between two points of the foot line of a body (Foot::Body)
    constexpr int BODY_STRIP = 4;

    /// Steepest rise to the right (rows per column) of the foot line of a body: a little above that of the edges of
    /// the ground in the isometric view (1/2). Eaves overhanging the right wall end much higher than it, but do not
    /// stand on the ground there: their shadow would start next to them instead of further right on the ground (the
    /// shadow falls to the right, that of eaves on the left lies under the body).
    constexpr float BODY_FOOT_SLOPE = 0.6f;

    /// Level of the setting "cast_shadow_ground" from which a body stands on its parts that are not ground
    constexpr int GROUND_FOOT_LINE_LEVEL = 2;

    /// Length of the shadow (world pixels) per step of the height buffer (getReceiveRamp): 8 bits reach 510 pixels,
    /// the shadow of a tall building at four times the length
    constexpr float HEIGHT_UNIT = 2.f;
    /// Texels of the height buffer around the place a point casts onto whose own silhouette may be higher (the
    /// maximum within a texel and the linear sampling)
    constexpr float HEIGHT_SPREAD_TEXELS = 2.f;
    /// Smallest vertical component of the sun the spread is computed with (a sun from the side shears along the rows)
    constexpr float MIN_SUN_Y = 0.05f;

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
        /// Ground mask of the texture (isGroundLeftOut, 0: none): its ground parts cast no shadow
        GLuint ground = 0;
        PointF groundScale;
        /// Collected under an OwnShadowScope: kept at its end only if its object drew a shadow bitmap on its foot
        bool needsOwnShadow = false;
        /// Alpha test of the sprite as drawn into the frame (getReceiveRamp)
        GLfloat alphaMin = 0.f;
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

    /// How a sprite that receives shadows is drawn into the snapshot of the ground
    enum class ReceiverKind
    {
        /// As into the frame (a field)
        Sprite,
        /// Only its texels of the ground mask (groundMask): the yard of the HD graphic of a building
        Ground,
        /// The shade of the ground under the ground parts of an HD graphic, as spriteBatch::Blend::Shade draws it
        Shade
    };

    /// One sprite drawn by a flat object on the ground (Receiver) or the ground of a body: its vertices in
    /// State::receiver*
    struct ReceiverDraw
    {
        GLuint texture;
        GLfloat alphaMin;
        GLint first;
        GLsizei count;
        ReceiverKind kind = ReceiverKind::Sprite;
        GLuint groundMask = 0;
        PointF groundScale = PointF(1.f, 1.f);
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
        /// Draws the texels of a ground mask into the snapshot (ReceiverKind::Ground), built on first use
        gl::Program receiverProgram;
        bool receiverTried = false;
        GLint recTex = -1, recGround = -1, recGroundScale = -1, recAlphaMin = -1;
        GLint blurTex = -1, blurStep = -1;
        GLint compFrame = -1, compGround = -1, compSharp = -1, compSoft = -1, compSoftOn = -1, compTexel = -1,
              compPadEdge = -1;
        gl::Texture ground, frame, sharp, blurA, blurB;
        gl::Framebuffer sharpFbo, blurAFbo, blurBFbo, groundFbo;
        int width = 0, height = 0;
        /// Shadow buffer of the buildings (getBuildingBlurRadius), made on first use in the size of the others
        GLint compBuildingOn = -1, compBuildingSharp = -1, compBuildingSoft = -1;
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
    };

    struct State
    {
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
        std::vector<Quad> quads;
        std::vector<Vertex> vertices;
        /// Texture coordinates of the vertices in their ground mask (Quad::ground), filled only if ground is left out
        std::vector<GLfloat> groundCoords;
        /// Coordinates in the same ground mask of the place each vertex lands on, in the sprite where it was drawn
        /// (not sheared): the ground parts of a body receive the shadows around but not its own
        std::vector<GLfloat> ownCoords;
        std::vector<unsigned> order, sorted;
        std::vector<uint64_t> sortKeys;
        /// Length of the shadows of the sprites drawn now relative to Params::length (a rock under a RockScope)
        float lengthScale = 1.f;
        /// Decoration under a DecoScope: its low sprites cast a longer shadow (getDecoLength, DECO_TALL)
        bool decoOn = false;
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
        Gl gl;
        Stats stats;
    };

    void releaseGl(bool /*contextCurrent*/);

    State& state()
    {
        static State s;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }

    void clearReceivers(State& s)
    {
        s.receivers.clear();
        s.receiverPos.clear();
        s.receiverTexCoords.clear();
        s.receiverColors.clear();
        s.seen.clear();
    }

    void deleteTargets(Gl& gl)
    {
        for(gl::Framebuffer* fbo :
            {&gl.sharpFbo, &gl.blurAFbo, &gl.blurBFbo, &gl.groundFbo, &gl.buildingSharpFbo, &gl.buildingBlurAFbo,
             &gl.buildingBlurBFbo, &gl.casterHeightFbo, &gl.receivedShadowFbo, &gl.receivedDepthFbo, &gl.heightBlurAFbo,
             &gl.heightBlurBFbo})
            fbo->reset();
        for(gl::Texture* texture :
            {&gl.ground, &gl.frame, &gl.sharp, &gl.blurA, &gl.blurB, &gl.buildingSharp, &gl.buildingBlurA,
             &gl.buildingBlurB, &gl.casterHeight, &gl.receivedShadow, &gl.heightBlurA, &gl.heightBlurB})
            texture->reset();
        gl.casterDepth.reset();
        gl.width = gl.height = 0;
        gl.buildingWidth = gl.buildingHeight = 0;
        gl.receiveWidth = gl.receiveHeight = 0;
    }

    /// The GL context goes away: delete the objects (if it is still current) and create them again on the next use
    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.gl = Gl{};
        s.active = false;
        s.hasReceived = false;
        s.quads.clear();
        clearReceivers(s);
    }

    // Full screen passes, position in clip space
    const graphicsMod::glsl::Source VERTEX_SHADER("light/CastShadow.vert.glsl");

    // 9 taps of a Gaussian with linear sampling, one direction
    const graphicsMod::glsl::Source BLUR_SHADER("light/CastShadow.blur.frag.glsl");

    // uFrame: the frame after the objects, uGround: the frame before them (terrain and roads), uSharp: the silhouettes
    // (r darkness, g darkness * relative height, b darkness of the pads of ships), uSoft: the same blurred. Only pixels
    // the objects left untouched get the shadow; near the foot it is sharp, towards the far end the blurred one. In the
    // pad of a ship, the outermost pixels of an object next to the ground (its soft edge, partly ground) get a share
    // (HULL_PAD_EDGE): else they stay as a bright seam between the hull and its shadow.
    const graphicsMod::glsl::Source COMPOSITE_SHADER("light/CastShadow.composite.frag.glsl");

    // The ground of a body into the snapshot: the sprite as drawn into the frame, only its texels of the ground mask
    const graphicsMod::glsl::Source RECEIVER_VERTEX_SHADER("light/CastShadow.receiver.vert.glsl");
    const graphicsMod::glsl::Source RECEIVER_SHADER("light/CastShadow.receiver.frag.glsl");

    // The silhouettes into the height buffer: the length of the shadow of each of their points, the maximum of all
    const graphicsMod::glsl::Source HEIGHT_VERTEX_SHADER("light/CastShadow.height.vert.glsl");
    const graphicsMod::glsl::Source HEIGHT_SHADER("light/CastShadow.height.frag.glsl");

    // The visible sprites in the order drawn: per pixel the shadow of the other objects on it
    const graphicsMod::glsl::Source RECEIVE_VERTEX_SHADER("light/CastShadow.receive.vert.glsl");
    const graphicsMod::glsl::Source RECEIVE_SHADER("light/CastShadow.receive.frag.glsl");

    gl::Program link(const char* fragment, const char* name)
    {
        return graphicsMod::glProgram::build(VERTEX_SHADER, fragment, "cast shadow shader (vertex)",
                                             std::string("cast shadow shader (") + name + ")",
                                             std::string("cast shadow shader (link ") + name + ")");
    }

    gl::Texture makeTexture(int width, int height, GLint filter)
    {
        gl::Texture tex;
        tex.create();
        glBindTexture(GL_TEXTURE_2D, tex.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        return tex;
    }

    gl::Framebuffer makeFramebuffer(const glFramebuffer::Functions& fb, GLuint texture)
    {
        gl::Framebuffer fbo;
        fbo.create(fb);
        fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, fbo.get());
        fb.framebufferTexture2D(glFramebuffer::FRAMEBUFFER, glFramebuffer::COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture,
                                0);
        if(!fb.isComplete("cast shadow"))
            throw std::runtime_error("cast shadow: framebuffer incomplete");
        return fbo;
    }

    /// Programs, functions and buffers of the size of the current viewport. False if the driver lacks something
    /// (then the shadows of the original are drawn).
    bool ensureGl(int width, int height)
    {
        Gl& gl = state().gl;
        if(reg::isFailed(reg::Key::cast_shadow))
            return false;
        try
        {
            if(!gl.tried)
            {
                gl.tried = true;
                graphicsMod::fallback::require(glCreateShader && glUseProgram && glBlendEquation && glActiveTexture
                                                 && glGetPointerv,
                                               "OpenGL 2.0 functions are missing");
                graphicsMod::fallback::require(gl.fb.load(graphicsMod::glContext::getProcLoader()),
                                               "no framebuffer objects");
                gl.blurProgram = link(BLUR_SHADER, "blur");
                gl.blurTex = glGetUniformLocation(gl.blurProgram.get(), "uTex");
                gl.blurStep = glGetUniformLocation(gl.blurProgram.get(), "uStep");
                gl.compositeProgram = link(COMPOSITE_SHADER, "composite");
                gl.compFrame = glGetUniformLocation(gl.compositeProgram.get(), "uFrame");
                gl.compGround = glGetUniformLocation(gl.compositeProgram.get(), "uGround");
                gl.compSharp = glGetUniformLocation(gl.compositeProgram.get(), "uSharp");
                gl.compSoft = glGetUniformLocation(gl.compositeProgram.get(), "uSoft");
                gl.compSoftOn = glGetUniformLocation(gl.compositeProgram.get(), "uSoftOn");
                gl.compTexel = glGetUniformLocation(gl.compositeProgram.get(), "uTexel");
                gl.compPadEdge = glGetUniformLocation(gl.compositeProgram.get(), "uPadEdge");
                gl.compBuildingOn = glGetUniformLocation(gl.compositeProgram.get(), "uBuildingOn");
                gl.compBuildingSharp = glGetUniformLocation(gl.compositeProgram.get(), "uBuildingSharp");
                gl.compBuildingSoft = glGetUniformLocation(gl.compositeProgram.get(), "uBuildingSoft");
                gl.compReceivedOn = glGetUniformLocation(gl.compositeProgram.get(), "uReceivedOn");
                gl.compReceived = glGetUniformLocation(gl.compositeProgram.get(), "uReceived");
            }
            if(gl.width != width || gl.height != height)
            {
                GLint prevFbo = 0;
                glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
                deleteTargets(gl);
                const int halfW = (width + 1) / 2, halfH = (height + 1) / 2;
                gl.ground = makeTexture(width, height, GL_NEAREST);
                gl.frame = makeTexture(width, height, GL_NEAREST);
                gl.sharp = makeTexture(width, height, GL_LINEAR);
                gl.blurA = makeTexture(halfW, halfH, GL_LINEAR);
                gl.blurB = makeTexture(halfW, halfH, GL_LINEAR);
                gl.sharpFbo = makeFramebuffer(gl.fb, gl.sharp.get());
                gl.blurAFbo = makeFramebuffer(gl.fb, gl.blurA.get());
                gl.blurBFbo = makeFramebuffer(gl.fb, gl.blurB.get());
                gl.groundFbo = makeFramebuffer(gl.fb, gl.ground.get());
                gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
                glBindTexture(GL_TEXTURE_2D, 0);
                VIDEODRIVER.bindTexture(0);
                gl.width = width;
                gl.height = height;
            }
            return true;
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::cast_shadow, e.what());
            LOG.write("Cast shadows are not available, drawing the shadows of the original: %1%\n") % e.what();
            return false;
        }
    }

    /// The shadow buffer of the buildings in the size of the others (ensureGl). False if it cannot be made (then the
    /// buildings cast into the buffer of the others).
    bool ensureBuildingTargets(Gl& gl)
    {
        if(gl.buildingWidth == gl.width && gl.buildingHeight == gl.height)
            return true;
        GLint prevFbo = 0;
        glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
        try
        {
            const int halfW = (gl.width + 1) / 2, halfH = (gl.height + 1) / 2;
            gl.buildingSharp = makeTexture(gl.width, gl.height, GL_LINEAR);
            gl.buildingBlurA = makeTexture(halfW, halfH, GL_LINEAR);
            gl.buildingBlurB = makeTexture(halfW, halfH, GL_LINEAR);
            gl.buildingSharpFbo = makeFramebuffer(gl.fb, gl.buildingSharp.get());
            gl.buildingBlurAFbo = makeFramebuffer(gl.fb, gl.buildingBlurA.get());
            gl.buildingBlurBFbo = makeFramebuffer(gl.fb, gl.buildingBlurB.get());
            gl.buildingWidth = gl.width;
            gl.buildingHeight = gl.height;
        } catch(const std::exception& e)
        {
            LOG.write("Cast shadows: the buildings cast with the blur of the others: %1%\n") % e.what();
            gl.buildingWidth = gl.buildingHeight = 0;
        }
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
        glBindTexture(GL_TEXTURE_2D, 0);
        VIDEODRIVER.bindTexture(0);
        return gl.buildingWidth == gl.width && gl.buildingHeight == gl.height;
    }

    /// Programs and buffers of the shadow on the objects (getReceiveRamp) in the size of the others (ensureGl). False
    /// if they cannot be made (then only the ground takes the shadows).
    bool ensureReceive(Gl& gl)
    {
        if(!gl.receiveTried)
        {
            gl.receiveTried = true;
            try
            {
                gl.heightProgram = graphicsMod::glProgram::build(
                  HEIGHT_VERTEX_SHADER, HEIGHT_SHADER, "cast shadow shader (height vertex)",
                  "cast shadow shader (height)", "cast shadow shader (link height)");
                GLuint program = gl.heightProgram.get();
                gl.heightTex = glGetUniformLocation(program, "uTex");
                gl.heightGround = glGetUniformLocation(program, "uGround");
                gl.heightGroundOn = glGetUniformLocation(program, "uGroundOn");
                gl.heightAlphaMin = glGetUniformLocation(program, "uAlphaMin");
                gl.receiveProgram = graphicsMod::glProgram::build(
                  RECEIVE_VERTEX_SHADER, RECEIVE_SHADER, "cast shadow shader (receive vertex)",
                  "cast shadow shader (receive)", "cast shadow shader (link receive)");
                program = gl.receiveProgram.get();
                gl.rcvTex = glGetUniformLocation(program, "uTex");
                gl.rcvAlphaMin = glGetUniformLocation(program, "uAlphaMin");
                gl.rcvHeight = glGetUniformLocation(program, "uHeight");
                gl.rcvHeightScale = glGetUniformLocation(program, "uHeightScale");
                gl.rcvMargin = glGetUniformLocation(program, "uMargin");
                gl.rcvRamp = glGetUniformLocation(program, "uRamp");
                gl.rcvDarknessScale = glGetUniformLocation(program, "uDarknessScale");
                gl.rcvDepthOn = glGetUniformLocation(program, "uDepthOn");
            } catch(const std::exception& e)
            {
                gl.heightProgram.reset();
                gl.receiveProgram.reset();
                LOG.write("Cast shadows: the objects take on no shadows of others: %1%\n") % e.what();
            }
        }
        if(!gl.heightProgram.isValid() || !gl.receiveProgram.isValid())
            return false;
        if(gl.receiveWidth == gl.width && gl.receiveHeight == gl.height)
            return true;
        GLint prevFbo = 0;
        glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
        try
        {
            gl.casterHeight = makeTexture(gl.width, gl.height, GL_LINEAR);
            gl.receivedShadow = makeTexture(gl.width, gl.height, GL_NEAREST);
            gl.heightBlurA = makeTexture((gl.width + 1) / 2, (gl.height + 1) / 2, GL_LINEAR);
            gl.heightBlurB = makeTexture((gl.width + 1) / 2, (gl.height + 1) / 2, GL_LINEAR);
            gl.receivedShadowFbo = makeFramebuffer(gl.fb, gl.receivedShadow.get());
            gl.heightBlurAFbo = makeFramebuffer(gl.fb, gl.heightBlurA.get());
            gl.heightBlurBFbo = makeFramebuffer(gl.fb, gl.heightBlurB.get());
            gl.casterHeightFbo = makeFramebuffer(gl.fb, gl.casterHeight.get());
            if(!gl.casterDepth.isValid())
                gl.casterDepth.create(gl.fb);
            gl.fb.bindRenderbuffer(glFramebuffer::RENDERBUFFER, gl.casterDepth.get());
            gl.fb.renderbufferStorage(glFramebuffer::RENDERBUFFER, GL_DEPTH_COMPONENT24, gl.width, gl.height);
            gl.fb.bindRenderbuffer(glFramebuffer::RENDERBUFFER, 0);
            gl.fb.framebufferRenderbuffer(glFramebuffer::FRAMEBUFFER, glFramebuffer::DEPTH_ATTACHMENT,
                                          glFramebuffer::RENDERBUFFER, gl.casterDepth.get());
            if(!gl.fb.isComplete("cast shadow height"))
                throw std::runtime_error("cast shadow: height buffer incomplete");
            gl.receivedDepthFbo = makeFramebuffer(gl.fb, gl.receivedShadow.get());
            gl.fb.framebufferRenderbuffer(glFramebuffer::FRAMEBUFFER, glFramebuffer::DEPTH_ATTACHMENT,
                                          glFramebuffer::RENDERBUFFER, gl.casterDepth.get());
            if(!gl.fb.isComplete("cast shadow received"))
                throw std::runtime_error("cast shadow: buffer of the received shadow incomplete");
            gl.receiveWidth = gl.width;
            gl.receiveHeight = gl.height;
        } catch(const std::exception& e)
        {
            LOG.write("Cast shadows: the objects take on no shadows of others: %1%\n") % e.what();
            gl.receiveWidth = gl.receiveHeight = 0;
        }
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
        glBindTexture(GL_TEXTURE_2D, 0);
        VIDEODRIVER.bindTexture(0);
        return gl.receiveWidth == gl.width && gl.receiveHeight == gl.height;
    }

    unsigned fine(unsigned value) { return std::min(value, MAX_FINE); }

    /// Setting "far_zoom_shadows": the cast shadows stay where the far view leaves out the effects of the look. They
    /// need no mask pass.
    bool keepsCastShadowsFarOut(const frame::FrameContext& context)
    {
        switch(context.farZoomShadows())
        {
            case frame::FarZoomShadows::All:
            case frame::FarZoomShadows::None: return false;
            case frame::FarZoomShadows::CastShadows:
            case frame::FarZoomShadows::GroundOnly: return true;
        }
        return false;
    }

    /// Setting "far_zoom_cast_shadow": share of the darkness the cast shadows keep where far_zoom_shadows keeps them
    /// far out (keepsCastShadowsFarOut), 0 otherwise
    float getFarCastShadowShare(const frame::FrameContext& context)
    {
        if(!keepsCastShadowsFarOut(context))
            return 0.f;
        constexpr float percent = 100.f;
        return static_cast<float>(reg::value(reg::Key::far_zoom_cast_shadow)) / percent;
    }

    /// The far view is at its full share: the mask pass and the effects of the look are left out
    bool isFarOut(const frame::FrameContext& context) { return context.farViewKeep() <= 0.f; }

    /// Setting "cast_shadow_receive_batch": the receive pass draws the visible sprites sorted by texture (a call per
    /// texture instead of one per sprite), the later in front of the earlier by the depth of its place in the order
    bool isReceiveBatched() { return reg::value(reg::Key::cast_shadow_receive_batch) != 0; }

    /// The objects take on the shadows of the others: not far out where far_zoom_shadows keeps the cast shadows on the
    /// ground only
    bool isReceiving(const frame::FrameContext& context)
    {
        if(isFarOut(context) && context.farZoomShadows() == frame::FarZoomShadows::GroundOnly)
            return false;
        return getReceiveRamp() > 0.f;
    }

    /// The receive pass draws sorted by texture (isReceiveBatched), and always far out where far_zoom_shadows keeps
    /// the cast shadows on the ground and the objects
    bool isReceiveSorted(const frame::FrameContext& context)
    {
        return isReceiveBatched()
               || (isFarOut(context) && context.farZoomShadows() == frame::FarZoomShadows::CastShadows);
    }

    // getEffectCover: the alpha of the effects into that of the snapshot of the ground (cleared when the objects began)
    void bindCover()
    {
        State& s = state();
        glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &s.coverPrevFbo);
        s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, s.gl.groundFbo.get());
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    }
    void blendCover() { glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); }
    void unbindCover()
    {
        const State& s = state();
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(s.coverPrevFbo));
    }
    constexpr effectBatch::Cover EFFECT_COVER = {bindCover, blendCover, unbindCover};

    /// Vertex and texture coordinate arrays of the sprite drawn now: from the sprite class, else asked from GL
    std::pair<const GLvoid*, const GLvoid*> spriteArrays(const frame::SpriteArrays* arrays)
    {
        if(arrays && arrays->vertices && arrays->texCoords)
            return {arrays->vertices, arrays->texCoords};
        GLvoid* vp = nullptr;
        GLvoid* tp = nullptr;
        glGetPointerv(GL_VERTEX_ARRAY_POINTER, &vp);
        glGetPointerv(GL_TEXTURE_COORD_ARRAY_POINTER, &tp);
        return {vp, tp};
    }

    /// Foot line of the body of a glSmartBitmap (bodyFoot), with what it was computed from: the address of a bitmap may
    /// be reused by another one after the caches of the loader were filled again
    struct BodyEdge
    {
        const void* firstItem;
        size_t numItems;
        Position origin;
        Extent size;
        /// GroundMap::id of the ground left out of the body, 0: none
        unsigned groundId;
        std::shared_ptr<const BodyFoot> foot;
    };

    std::unordered_map<const glSmartBitmap*, BodyEdge>& bodyEdges()
    {
        static std::unordered_map<const glSmartBitmap*, BodyEdge> edges;
        return edges;
    }

    /// ground: the ground mask of the HD texture of the bitmap (texture coordinates texCoords), its texels are not part
    /// of the body (nullptr: every texel above the alpha of the baked shadow is)
    std::shared_ptr<const BodyFoot> computeBodyFoot(const glSmartBitmap& bmp, const hdAssets::GroundMap* ground,
                                                    const std::array<PointF, 8>* texCoords)
    {
        auto foot = std::make_shared<BodyFoot>();
        const Extent size = bmp.getSize();
        foot->width = static_cast<int>(size.x);
        foot->raise = 0;
        if(size.x == 0 || size.y == 0)
            return foot;
        const auto width = static_cast<uint16_t>(size.x), height = static_cast<uint16_t>(size.y);
        libsiedler2::PixelBufferBGRA buffer(width, height);
        bmp.drawTo(buffer);
        // The baked shadow has alpha 0x40
        const auto isBody = [&](unsigned x, unsigned y) {
            if(buffer.get(x, y).getAlpha() <= 0x40)
                return false;
            if(!ground || !texCoords)
                return true;
            const PointF& first = (*texCoords)[0];
            const PointF& last = (*texCoords)[2];
            const PointF texCoord(
              first.x + ((last.x - first.x) * (static_cast<float>(x) + 0.5f) / static_cast<float>(width)),
              first.y + ((last.y - first.y) * (static_cast<float>(y) + 0.5f) / static_cast<float>(height)));
            return !ground->isGround(texCoord);
        };
        const std::vector<int> columnRaises = getLowerEdges(width, height, bmp.getOrigin().y, isBody);
        std::vector<int> raises;
        raises.reserve(width);
        for(const int raise : columnRaises)
        {
            if(raise != NO_EDGE)
                raises.push_back(raise);
        }
        if(!raises.empty())
        {
            auto median = raises.begin() + raises.size() / 2;
            std::nth_element(raises.begin(), median, raises.end());
            foot->raise = std::max(*median, 0);
        }
        // Lower edge per column, at least the median, then rising to the right at most BODY_FOOT_SLOPE
        std::vector<float> line(width);
        for(uint16_t x = 0; x < width; ++x)
            line[x] = static_cast<float>(std::max(columnRaises[x], foot->raise));
        for(uint16_t x = 1; x < width; ++x)
            line[x] = std::min(line[x], line[x - 1] + BODY_FOOT_SLOPE);
        // Points of the line: the highest of the columns around them (the strips between them lie on their columns)
        for(int column = 0;; column = std::min(column + BODY_STRIP, foot->width))
        {
            float raise = line[std::min(column, foot->width - 1)];
            for(int x = std::max(column - BODY_STRIP / 2, 0); x < std::min(column + BODY_STRIP / 2, foot->width); ++x)
                raise = std::max(raise, line[x]);
            foot->columns.push_back(column);
            foot->raises.push_back(raise);
            if(column == foot->width)
                break;
        }
        return foot;
    }

    std::shared_ptr<const BodyFoot> bodyFoot(const frame::SpriteTexture& texture)
    {
        const glSmartBitmap& bmp = *texture.smartBitmap;
        const std::vector<glBitmapItem>& items = bmp.getItems();
        const void* firstItem = items.empty() ? nullptr : items.front().bmp;
        const hdAssets::GroundMap* ground = isGroundFootLine() ? texture.groundFootMap : nullptr;
        const unsigned groundId = ground ? ground->id : 0;
        BodyEdge& edge = bodyEdges()[&bmp];
        if(!edge.foot || edge.firstItem != firstItem || edge.numItems != items.size() || edge.origin != bmp.getOrigin()
           || edge.size != bmp.getSize() || edge.groundId != groundId)
            edge = BodyEdge{firstItem,     items.size(), bmp.getOrigin(),
                            bmp.getSize(), groundId,     computeBodyFoot(bmp, ground, texture.texCoords)};
        return edge.foot;
    }

    /// The sprite is drawn with the colour of the shadow bitmaps of the original (COLOR_SHADOW), also where the bitmap
    /// is not of the type of a shadow (BobType::BitmapShadow)
    bool hasShadowColor(const frame::SpriteArrays* arrays)
    {
        if(!arrays)
            return false;
        const GLubyte* color = arrays->colors ? arrays->colors : arrays->color.data();
        return color[0] == getRed(COLOR_SHADOW) && color[1] == getGreen(COLOR_SHADOW)
               && color[2] == getBlue(COLOR_SHADOW) && color[3] == getAlpha(COLOR_SHADOW);
    }

    /// The first quad of the sprite whose vertex arrays are set now, false if there are none. A body (Foot::Body)
    /// stands on the foot line of its bitmap above foot.
    bool makeQuad(Quad& q, const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays,
                  const DrawPoint& foot, bool flat, float darkness, bool body)
    {
        State& s = state();
        const auto [vp, tp] = spriteArrays(arrays);
        if(!vp || !tp || s.silent)
            return false;
        q.texture = texture.texture;
        std::copy_n(static_cast<const GLfloat*>(vp), 8, q.v.begin());
        std::copy_n(static_cast<const GLfloat*>(tp), 8, q.tc.begin());
        q.footX = static_cast<GLfloat>(foot.x);
        q.footY = static_cast<GLfloat>(foot.y);
        q.originY = q.footY;
        q.flat = flat;
        q.lengthScale = s.lengthScale;
        if(s.decoOn)
            q.lengthScale *= getDecoBoost(q.v[3] - q.v[1]);
        q.darkness = darkness;
        q.body = body;
        q.alphaMin = texture.bakedShadow ? BODY_MIN_ALPHA : 0.f;
        if(body)
        {
            q.lengthScale = getBuildingLength();
            q.strengthScale = getBuildingStrength();
            q.ownBuffer = getBuildingBlurRadius() > 0.f;
        }
        if(!flat && texture.ground && isGroundLeftOut())
        {
            q.ground = texture.ground;
            q.groundScale = texture.geometryScale;
        }
        if(body && texture.smartBitmap)
        {
            q.bodyFoot = bodyFoot(texture);
            if(q.bodyFoot->columns.size() < 2)
                q.bodyFoot.reset();
            else
                q.footY -= static_cast<GLfloat>(q.bodyFoot->raise);
        }
        return true;
    }

    /// Collects the first quad of the sprite whose vertex arrays are set now as a silhouette (and, unless flat, as a
    /// visible sprite that takes on the shadows of the others)
    void collect(const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays, const DrawPoint& foot,
                 bool flat, float darkness, bool body = false)
    {
        State& s = state();
        Quad q;
        if(!makeQuad(q, texture, arrays, foot, flat, darkness, body))
            return;
        if(s.receiving && !flat)
            s.seen.push_back(q);
        s.quads.push_back(std::move(q));
    }

    /// A visible sprite that casts no shadow standing on its own foot: it takes on the shadows of the others
    void collectSeen(const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays)
    {
        State& s = state();
        Quad q;
        if(s.receiving && makeQuad(q, texture, arrays, texture.foot, false, 0.f, false))
            s.seen.push_back(std::move(q));
    }

    /// Collects the shadow bitmap drawn now of an object lying on the ground (flatShadow) flat as it is: the sheared
    /// silhouette of a trunk that reaches up on the screen because it lies towards the back would stand like a board
    void collectLying(const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays, const DrawPoint& foot)
    {
        collect(texture, arrays, foot, true, 0.f);
        State& s = state();
        if(!s.quads.empty() && s.quads.back().flat && s.quads.back().texture == texture.texture)
            s.quads.back().lying = true;
    }

    /// Collects the shadow bitmap of a ship drawn now (Foot::Hull) as the pad at its waterline
    void collectPad(const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays, const DrawPoint& foot)
    {
        collect(texture, arrays, foot, true, 0.f);
        State& s = state();
        if(!s.quads.empty() && s.quads.back().flat && s.quads.back().texture == texture.texture)
            s.quads.back().pad = true;
    }

    /// Keeps a sprite whose vertex arrays are set now (draw.count of them) for drawReceivers
    void collectReceiver(State& s, ReceiverDraw draw, const frame::SpriteArrays* arrays)
    {
        const auto [vp, tp] = spriteArrays(arrays);
        if(!vp || !tp || draw.count <= 0 || s.silent)
            return;
        const auto n = static_cast<size_t>(draw.count);
        draw.first = static_cast<GLint>(s.receiverPos.size() / 2);
        s.receivers.push_back(draw);
        const auto* pos = static_cast<const GLfloat*>(vp);
        const auto* tc = static_cast<const GLfloat*>(tp);
        s.receiverPos.insert(s.receiverPos.end(), pos, pos + 2 * n);
        s.receiverTexCoords.insert(s.receiverTexCoords.end(), tc, tc + 2 * n);
        const bool given = arrays && arrays->vertices && arrays->texCoords;
        const GLvoid* cp = nullptr;
        if(given)
            cp = arrays->colors;
        else if(glIsEnabled(GL_COLOR_ARRAY) == GL_TRUE)
        {
            GLvoid* p = nullptr;
            glGetPointerv(GL_COLOR_ARRAY_POINTER, &p);
            cp = p;
        }
        if(cp)
        {
            const auto* colors = static_cast<const GLubyte*>(cp);
            s.receiverColors.insert(s.receiverColors.end(), colors, colors + 4 * n);
        } else
        {
            std::array<GLubyte, 4> color{};
            if(given)
                color = arrays->color;
            else
            {
                std::array<GLfloat, 4> current{};
                glGetFloatv(GL_CURRENT_COLOR, current.data());
                std::transform(current.begin(), current.end(), color.begin(), toByte);
            }
            for(size_t i = 0; i < n; ++i)
                s.receiverColors.insert(s.receiverColors.end(), color.begin(), color.end());
        }
    }

    /// The ground parts of the HD graphic of a body (isGroundLeftOut) receive the shadows around as the terrain does:
    /// kept for drawReceivers as the frame shows them. groundShaded: they are drawn as a shade of the ground under
    /// them, followed by the body without them (spriteHook::collect); else the texels of the ground mask.
    void collectGround(State& s, const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays,
                       const bool groundShaded)
    {
        if(!isGroundLeftOut() || !texture.hd)
            return;
        const GLfloat alphaMin = texture.bakedShadow ? BODY_MIN_ALPHA : 0.f;
        if(groundShaded)
        {
            RTTR_Assert(arrays);
            frame::SpriteArrays shade = *arrays;
            shade.colors = nullptr;
            shade.color = {255, 255, 255, 255};
            collectReceiver(s, ReceiverDraw{texture.groundShade, 0.f, 0, QUAD_VERTICES, ReceiverKind::Shade}, &shade);
        }
        if(texture.ground)
        {
            const GLuint body = groundShaded ? texture.groundBody : texture.texture;
            collectReceiver(s,
                            ReceiverDraw{body, alphaMin, 0, QUAD_VERTICES, ReceiverKind::Ground, texture.ground,
                                         texture.geometryScale},
                            arrays);
        }
    }

    /// The program of ReceiverKind::Ground, false if it cannot be built (the ground of the bodies stays without
    /// shadows then)
    bool ensureReceiverProgram(Gl& gl)
    {
        if(!gl.receiverTried)
        {
            gl.receiverTried = true;
            try
            {
                gl.receiverProgram = graphicsMod::glProgram::build(
                  RECEIVER_VERTEX_SHADER, RECEIVER_SHADER, "cast shadow shader (receiver vertex)",
                  "cast shadow shader (receiver)", "cast shadow shader (link receiver)");
                const GLuint program = gl.receiverProgram.get();
                gl.recTex = glGetUniformLocation(program, "uTex");
                gl.recGround = glGetUniformLocation(program, "uGround");
                gl.recGroundScale = glGetUniformLocation(program, "uGroundScale");
                gl.recAlphaMin = glGetUniformLocation(program, "uAlphaMin");
            } catch(const std::exception& e)
            {
                LOG.write("Cast shadows: the ground of the buildings receives none: %1%\n") % e.what();
            }
        }
        return gl.receiverProgram.get() != 0;
    }

    /// Draws one ReceiverKind::Ground with the receiver program
    void drawGroundReceiver(const Gl& gl, const ReceiverDraw& d)
    {
        glUseProgram(gl.receiverProgram.get());
        glUniform1i(gl.recTex, 0);
        glUniform1i(gl.recGround, 1);
        glUniform2f(gl.recGroundScale, d.groundScale.x, d.groundScale.y);
        glUniform1f(gl.recAlphaMin, d.alphaMin);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, d.groundMask);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, d.texture);
        glDrawArrays(GL_QUADS, d.first, d.count);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glUseProgram(0);
    }

    /// Draws the sprites of the flat objects and the ground of the bodies into the snapshot of the ground, as they
    /// were drawn into the frame (same state, same order). A pixel the objects drew over later differs from the
    /// snapshot and stays without shadow, as if the fields had been drawn into it right away.
    void drawReceivers(State& s)
    {
        if(s.receivers.empty())
            return;
        Gl& gl = s.gl;
        GLint prevFbo = 0;
        glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.groundFbo.get());
        // (its alpha keeps the cover of the effects)
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, 0, s.receiverPos.data());
        glTexCoordPointer(2, GL_FLOAT, 0, s.receiverTexCoords.data());
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, s.receiverColors.data());
        for(const ReceiverDraw& d : s.receivers)
        {
            switch(d.kind)
            {
                case ReceiverKind::Sprite:
                    glBindTexture(GL_TEXTURE_2D, d.texture);
                    glAlphaFunc(GL_GREATER, d.alphaMin);
                    glDrawArrays(GL_QUADS, d.first, d.count);
                    break;
                case ReceiverKind::Ground:
                    if(ensureReceiverProgram(gl))
                        drawGroundReceiver(gl, d);
                    break;
                case ReceiverKind::Shade:
                    // As spriteBatch::Blend::Shade: dst * src + src * dst, the alpha of the buffer kept
                    glBindTexture(GL_TEXTURE_2D, d.texture);
                    glAlphaFunc(GL_GREATER, d.alphaMin);
                    glBlendFuncSeparate(GL_DST_COLOR, GL_SRC_COLOR, GL_ZERO, GL_ONE);
                    glDrawArrays(GL_QUADS, d.first, d.count);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    break;
            }
        }
        glAlphaFunc(GL_GREATER, 0.f);
        glDisableClientState(GL_COLOR_ARRAY);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
        glBindTexture(GL_TEXTURE_2D, 0);
        VIDEODRIVER.bindTexture(0);
    }

    /// Alpha of the vertex colour of a silhouette: the length of its shadow (world pixels) in the height buffer
    GLubyte lengthByte(float length)
    {
        constexpr float maxStep = 255.f;
        return toByte(length / (HEIGHT_UNIT * maxStep));
    }

    /// Appends the vertices of a quad of the silhouette: rows from y0 to y1 (y0 < y1) of the sprite quad q
    void addPart(std::vector<Vertex>& out, const Quad& q, const Params& p, float y0, float y1)
    {
        const float left = q.v[0], right = q.v[4], top = q.v[1], bottom = q.v[3];
        const float height = bottom - top;
        if(height <= 0.f || y1 <= y0)
            return;
        const float u0 = q.tc[0], u1 = q.tc[4];
        const float vTop = q.tc[1], vBottom = q.tc[3];
        const float fadeHeight = std::max(q.footY - top, MIN_FADE_HEIGHT);
        const frame::Sun sun = frame::getSun();
        const float shearX = sun.x * p.length * q.lengthScale, shearY = sun.y * p.length * q.lengthScale;
        // Corner rows: y and texture v
        const std::array<float, 2> ys = {y0, y1};
        std::array<Vertex, 4> corners;
        for(unsigned row = 0; row < 2; ++row)
        {
            const float y = ys[row];
            const float texV = vTop + (vBottom - vTop) * (y - top) / height;
            float h = q.footY - y;
            float darkness;
            float far;
            if(q.flat)
            {
                h = 0.f;
                darkness = q.lying ? p.strength * q.strengthScale * LYING_DARKNESS : q.darkness;
                far = q.lying ? LYING_SOFTNESS : 0.f;
            } else
            {
                h = std::max(h, 0.f);
                far = std::min(h / fadeHeight, 1.f);
                darkness = p.strength * q.strengthScale * (1.f - p.fade * far);
            }
            const float yOut = q.flat || y >= q.footY ? y : q.footY - shearY * h;
            const float dx = q.flat ? 0.f : shearX * h;
            const GLubyte r = toByte(darkness / COLOR_SCALE), g = toByte(darkness * far / COLOR_SCALE);
            const GLubyte a = lengthByte(h * p.length * q.lengthScale);
            // left, right
            corners[row == 0 ? 0 : 1] = Vertex{left + dx, yOut, u0, texV, r, g, 0, a};
            corners[row == 0 ? 3 : 2] = Vertex{right + dx, yOut, u1, texV, r, g, 0, a};
        }
        out.insert(out.end(), corners.begin(), corners.end());
    }

    /// Appends the vertices of a body standing on its foot line (Quad::bodyFoot): per strip of BODY_STRIP columns the
    /// rows above the line, sheared from it. Neighbouring strips share their corners, the silhouette has no gaps.
    void addBody(std::vector<Vertex>& out, const Quad& q, const Params& p)
    {
        const BodyFoot& foot = *q.bodyFoot;
        const float left = q.v[0], right = q.v[4], top = q.v[1], bottom = q.v[3];
        const float height = bottom - top;
        if(height <= 0.f || foot.width <= 0)
            return;
        const float u0 = q.tc[0], u1 = q.tc[4];
        const float vTop = q.tc[1], vBottom = q.tc[3];
        const float fadeHeight = std::max(q.footY - top, MIN_FADE_HEIGHT);
        const frame::Sun sun = frame::getSun();
        const float shearX = sun.x * p.length * q.lengthScale, shearY = sun.y * p.length * q.lengthScale;
        const auto corner = [&](size_t point, bool upper) {
            const float t = static_cast<float>(foot.columns[point]) / static_cast<float>(foot.width);
            const float footY = std::min(q.originY - foot.raises[point], bottom);
            const float y = upper ? std::min(top, footY) : footY;
            const float h = footY - y;
            const float far = std::min(h / fadeHeight, 1.f);
            const float darkness = p.strength * q.strengthScale * (1.f - p.fade * far);
            const GLubyte r = toByte(darkness / COLOR_SCALE), g = toByte(darkness * far / COLOR_SCALE);
            return Vertex{left + (right - left) * t + shearX * h,
                          footY - shearY * h,
                          u0 + (u1 - u0) * t,
                          vTop + (vBottom - vTop) * (y - top) / height,
                          r,
                          g,
                          0,
                          lengthByte(h * p.length * q.lengthScale)};
        };
        if(foot.columns.size() < 2)
            return;
        // Neighbouring strips share their corners: each computed once
        Vertex leftTop = corner(0, true), leftBottom = corner(0, false);
        for(size_t point = 0; point + 1 < foot.columns.size(); ++point)
        {
            const Vertex rightTop = corner(point + 1, true), rightBottom = corner(point + 1, false);
            // left top, left bottom, right bottom, right top
            out.insert(out.end(), {leftTop, leftBottom, rightBottom, rightTop});
            leftTop = rightTop;
            leftBottom = rightBottom;
        }
    }

    /// Appends the vertices of the pad of a ship (Quad::pad): the rows of its shadow bitmap from HULL_PAD_HEIGHT above
    /// the foot down, flat, the darkness fading upwards (getHullPad), soft (relative height 1: the blurred buffer)
    void addPad(std::vector<Vertex>& out, const Quad& q, const Params& p)
    {
        const float left = q.v[0], right = q.v[4], top = q.v[1], bottom = q.v[3];
        const float height = bottom - top;
        const float y0 = std::max(top, q.footY - HULL_PAD_HEIGHT);
        if(height <= 0.f || bottom <= y0)
            return;
        const float u0 = q.tc[0], u1 = q.tc[4];
        const float vTop = q.tc[1], vBottom = q.tc[3];
        const auto row = [&](float y) {
            const float darkness = p.strength * HULL_PAD_DARKNESS * getHullPad(q.footY - y);
            const GLubyte shade = toByte(darkness / COLOR_SCALE);
            const float texV = vTop + (vBottom - vTop) * (y - top) / height;
            return std::array<Vertex, 2>{Vertex{left, y, u0, texV, shade, shade, shade, 255},
                                         Vertex{right, y, u1, texV, shade, shade, shade, 255}};
        };
        // Rows: start of the pad, the foot (where the fading ends), the bottom of the bitmap
        std::array<float, 3> ys = {y0, std::clamp(q.footY, y0, bottom), bottom};
        for(unsigned i = 0; i + 1 < ys.size(); ++i)
        {
            if(ys[i + 1] <= ys[i])
                continue;
            const auto upper = row(ys[i]), lower = row(ys[i + 1]);
            // left top, left bottom, right bottom, right top
            out.insert(out.end(), {upper[0], lower[0], lower[1], upper[1]});
        }
    }

    /// order: the indices of keys sorted by them, equal ones in the order of their index (as a stable sort): counting
    /// sort over the bytes of the key, the lowest byte first (sorted: room for the passes)
    void sortByKeys(const std::vector<uint64_t>& keys, const uint64_t maxKey, std::vector<unsigned>& order,
                    std::vector<unsigned>& sorted)
    {
        const size_t n = keys.size();
        order.resize(n);
        std::iota(order.begin(), order.end(), 0u);
        sorted.resize(n);
        for(unsigned shift = 0; shift < 64 && (maxKey >> shift) != 0; shift += 8)
        {
            std::array<size_t, 257> start{};
            for(const unsigned i : order)
                start[((keys[i] >> shift) & 0xFF) + 1]++;
            for(size_t b = 1; b < start.size(); b++)
                start[b] += start[b - 1];
            for(const unsigned i : order)
                sorted[start[(keys[i] >> shift) & 0xFF]++] = i;
            order.swap(sorted);
        }
    }

    /// s.order: the indices of the quads sorted by buffer (those of the buildings last), texture and pad, quads of
    /// equal ones in the order they were collected (as a stable sort): counting sort over the bytes of the key, the
    /// lowest byte first
    void sortQuads(State& s)
    {
        const size_t n = s.quads.size();
        s.sortKeys.resize(n);
        uint64_t maxKey = 0;
        for(size_t i = 0; i < n; i++)
        {
            const Quad& q = s.quads[i];
            s.sortKeys[i] = (static_cast<uint64_t>(q.ownBuffer ? 1u : 0u) << 63u)
                            | (static_cast<uint64_t>(q.texture) << 1u) | (q.pad ? 1u : 0u);
            maxKey = std::max(maxKey, s.sortKeys[i]);
        }
        sortByKeys(s.sortKeys, maxKey, s.order, s.sorted);
    }

    /// Width of a sprite at least (a pixel): the place a vertex lands on in it is divided by the width
    constexpr float MIN_SPRITE_WIDTH = 1.f;

    /// Vertices of all silhouettes, sorted by texture (runs of the same texture are drawn together)
    void buildVertices(State& s, const Params& p, std::vector<Run>& runs)
    {
        sortQuads(s);
        s.vertices.clear();
        s.vertices.reserve(s.quads.size() * 8);
        s.groundCoords.clear();
        s.ownCoords.clear();
        const bool groundLeftOut = isGroundLeftOut();
        runs.clear();
        for(const unsigned i : s.order)
        {
            const Quad& q = s.quads[i];
            const float top = q.v[1], bottom = q.v[3];
            const size_t before = s.vertices.size();
            if(q.pad)
                addPad(s.vertices, q, p);
            else if(q.bodyFoot)
                addBody(s.vertices, q, p);
            else if(q.flat || (q.footY <= top && !q.body))
                addPart(s.vertices, q, p, top, bottom);
            else
            {
                // Above the foot: sheared; below it: where it is (hidden by the sprite, it only darkens soft edges),
                // except for a body standing on its lower edge (the ground between its parts stays lit)
                addPart(s.vertices, q, p, top, std::min(q.footY, bottom));
                if(q.footY < bottom && !q.body)
                    addPart(s.vertices, q, p, std::max(q.footY, top), bottom);
            }
            const auto added = static_cast<unsigned>((s.vertices.size() - before) / 4);
            if(!added)
                continue;
            if(groundLeftOut)
            {
                const float left = q.v[0], width = std::max(q.v[4] - q.v[0], MIN_SPRITE_WIDTH),
                            height = q.v[3] - q.v[1];
                for(size_t v = before; v < s.vertices.size(); ++v)
                {
                    const Vertex& vertex = s.vertices[v];
                    s.groundCoords.push_back(vertex.u * q.groundScale.x);
                    s.groundCoords.push_back(vertex.v * q.groundScale.y);
                    // Linear in the position: exact across the quad
                    const float ownU = q.tc[0] + (q.tc[4] - q.tc[0]) * (vertex.x - left) / width;
                    const float ownV = q.tc[1] + (q.tc[3] - q.tc[1]) * (vertex.y - top) / height;
                    s.ownCoords.push_back(ownU * q.groundScale.x);
                    s.ownCoords.push_back(ownV * q.groundScale.y);
                }
            }
            if(runs.empty() || runs.back().texture != q.texture || runs.back().pad != q.pad
               || runs.back().ground != q.ground || runs.back().ownBuffer != q.ownBuffer)
                runs.push_back(Run{q.texture, q.pad, q.ground, q.ownBuffer, added});
            else
                runs.back().count += added;
        }
    }

    /// Texture units of the silhouette pass that leaves out the own ground: the sprite, its ground mask where it
    /// casts and where its shadow lands (setGroundUnits)
    constexpr GLint OWN_GROUND_UNITS = 3;

    /// The fixed function has the units to leave out the own ground
    bool hasOwnUnit()
    {
        static const bool has = [] {
            GLint units = 0;
            glGetIntegerv(GL_MAX_TEXTURE_UNITS, &units);
            return units >= OWN_GROUND_UNITS;
        }();
        return has;
    }

    /// The second texture unit of the silhouette pass: the darkness times 1 - the ground mask of the texel (0 or 255),
    /// so the ground parts add nothing to the maximum. Its texture coordinates are State::groundCoords. The third unit
    /// (if there is one) multiplies with 1 - the same mask where the shadow lands in the sprite (State::ownCoords):
    /// its foot line lies on the front edge of its ground, so a body cast onto its own ground as if high above it.
    void setGroundUnits(const State& s, bool on)
    {
        const std::array<std::pair<GLenum, const std::vector<GLfloat>*>, 2> units = {
          std::pair{GL_TEXTURE1, &s.groundCoords}, std::pair{GL_TEXTURE2, &s.ownCoords}};
        for(const auto& [unit, coords] : units)
        {
            if(unit == GL_TEXTURE2 && !hasOwnUnit())
                break;
            glActiveTexture(unit);
            glClientActiveTexture(unit);
            if(on)
            {
                glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
                glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
                glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PREVIOUS);
                glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_TEXTURE);
                glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_ONE_MINUS_SRC_COLOR);
                glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
                glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PREVIOUS);
                glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                glTexCoordPointer(2, GL_FLOAT, 0, coords->data());
            } else
            {
                // Defaults of the texture environment
                glDisable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, 0);
                glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
                glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
                glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PREVIOUS);
                glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
                glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
                glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
                glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
                glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            }
        }
        glClientActiveTexture(GL_TEXTURE0);
        glActiveTexture(GL_TEXTURE0);
    }

    /// Binds the ground mask of a run to the units of setGroundUnits (0: none, the units pass the darkness on)
    void bindGround(const GLuint ground, const bool ownUnit)
    {
        for(const GLenum unit : {GL_TEXTURE1, GL_TEXTURE2})
        {
            if(unit == GL_TEXTURE2 && !ownUnit)
                break;
            glActiveTexture(unit);
            if(ground)
            {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, ground);
            } else
                glDisable(GL_TEXTURE_2D);
        }
        glActiveTexture(GL_TEXTURE0);
    }

    void drawFullScreen()
    {
        static const std::array<GLfloat, 8> pos = {-1.f, -1.f, 1.f, -1.f, 1.f, 1.f, -1.f, 1.f};
        static const std::array<GLfloat, 8> uv = {0.f, 0.f, 1.f, 0.f, 1.f, 1.f, 0.f, 1.f};
        glVertexPointer(2, GL_FLOAT, 0, pos.data());
        glTexCoordPointer(2, GL_FLOAT, 0, uv.data());
        glDrawArrays(GL_QUADS, 0, 4);
    }

    /// Screen pixels per pixel of the world (zoom and GUI scale) from the projection
    float worldScale(const GLint* viewport)
    {
        std::array<GLfloat, 16> projection{};
        glGetFloatv(GL_PROJECTION_MATRIX, projection.data());
        const float scale = std::abs(projection[0]) * static_cast<float>(viewport[2]) / 2.f;
        return scale > 0.f ? scale : 1.f;
    }

    /// Blurs the shadow buffer source (full size width x height) into targetB at half size, the blur program and
    /// the half viewport set: horizontally into targetA, then vertically
    void blur(Gl& gl, const GLuint source, const GLuint fboA, const GLuint targetA, const GLuint fboB,
              const float radius, const int width, const int height)
    {
        // The 9 taps reach about 3.5 steps
        const float step = std::max(radius / 3.5f, 1.f);
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, fboA);
        glBindTexture(GL_TEXTURE_2D, source);
        glUniform2f(gl.blurStep, step / static_cast<float>(width), 0.f);
        drawFullScreen();
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, fboB);
        glBindTexture(GL_TEXTURE_2D, targetA);
        glUniform2f(gl.blurStep, 0.f, step / static_cast<float>(height));
        drawFullScreen();
    }

    /// Appends the vertices of a visible sprite for the receive pass: the rows above its foot (per strip of the foot
    /// line of a body) with the place their sun ray meets the ground as the silhouette is sheared, the rows below it
    /// in place at the height 0
    void addSeen(std::vector<ReceiveVertex>& out, const Quad& q, const Params& p, const frame::Sun& sun)
    {
        const float left = q.v[0], right = q.v[4], top = q.v[1], bottom = q.v[3];
        const float height = bottom - top;
        if(height <= 0.f)
            return;
        const float u0 = q.tc[0], u1 = q.tc[4];
        const float vTop = q.tc[1], vBottom = q.tc[3];
        const float length = p.length * q.lengthScale;
        const auto vertex = [&](float t, float y, float footY) {
            const float x = left + (right - left) * t;
            const float h = std::max(footY - y, 0.f);
            return ReceiveVertex{x,
                                 y,
                                 u0 + (u1 - u0) * t,
                                 vTop + (vBottom - vTop) * (y - top) / height,
                                 x + sun.x * length * h,
                                 y < footY ? footY - sun.y * length * h : y,
                                 h,
                                 length};
        };
        // A strip from t0 to t1 standing on footY0..footY1: above the line and below it
        const auto strip = [&](float t0, float t1, float footY0, float footY1) {
            const float upper0 = std::min(top, footY0), upper1 = std::min(top, footY1);
            if(upper0 < footY0 || upper1 < footY1)
                out.insert(out.end(), {vertex(t0, upper0, footY0), vertex(t0, footY0, footY0),
                                       vertex(t1, footY1, footY1), vertex(t1, upper1, footY1)});
            const float lower0 = std::clamp(footY0, top, bottom), lower1 = std::clamp(footY1, top, bottom);
            if(lower0 < bottom || lower1 < bottom)
                out.insert(out.end(), {vertex(t0, lower0, footY0), vertex(t0, bottom, footY0),
                                       vertex(t1, bottom, footY1), vertex(t1, lower1, footY1)});
        };
        if(!q.bodyFoot)
        {
            strip(0.f, 1.f, q.footY, q.footY);
            return;
        }
        const BodyFoot& foot = *q.bodyFoot;
        const auto t = [&foot](size_t i) {
            return static_cast<float>(foot.columns[i]) / static_cast<float>(foot.width);
        };
        const auto footY = [&](size_t i) { return std::min(q.originY - foot.raises[i], bottom); };
        for(size_t point = 0; point + 1 < foot.columns.size(); ++point)
            strip(t(point), t(point + 1), footY(point), footY(point + 1));
    }

    /// Vertices of the visible sprites in the order drawn, runs of the same texture and alpha test drawn together
    void buildReceiveVertices(State& s, const Params& p, const bool sorted)
    {
        s.receiveVertices.clear();
        s.receiveRuns.clear();
        s.receiveDepths.clear();
        // Sorted: by texture and alpha test, the later sprite in front of the earlier by its depth
        if(sorted)
        {
            s.sortKeys.resize(s.seen.size());
            uint64_t maxKey = 0;
            for(size_t i = 0; i < s.seen.size(); i++)
            {
                s.sortKeys[i] = (static_cast<uint64_t>(s.seen[i].texture) << 8u) | toByte(s.seen[i].alphaMin);
                maxKey = std::max(maxKey, s.sortKeys[i]);
            }
            sortByKeys(s.sortKeys, maxKey, s.seenOrder, s.sorted);
        } else
        {
            s.seenOrder.resize(s.seen.size());
            std::iota(s.seenOrder.begin(), s.seenOrder.end(), 0u);
        }
        const auto count = static_cast<float>(s.seen.size() + 1);
        const frame::Sun sun = frame::getSun();
        for(const unsigned i : s.seenOrder)
        {
            const Quad& q = s.seen[i];
            const size_t before = s.receiveVertices.size();
            addSeen(s.receiveVertices, q, p, sun);
            if(sorted)
                s.receiveDepths.resize(s.receiveVertices.size(), 1.f - static_cast<float>(i + 1) / count);
            const auto added = static_cast<unsigned>((s.receiveVertices.size() - before) / QUAD_VERTICES);
            if(!added)
                continue;
            if(s.receiveRuns.empty() || s.receiveRuns.back().texture != q.texture
               || s.receiveRuns.back().alphaMin != q.alphaMin)
                s.receiveRuns.push_back(ReceiveRun{q.texture, q.alphaMin, added});
            else
                s.receiveRuns.back().count += added;
        }
    }

    /// Clears the colour buffer of the framebuffer bound now to 0, also outside the scissor box
    void clearBuffer(const GLbitfield mask)
    {
        const bool scissor = glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE;
        glDisable(GL_SCISSOR_TEST);
        std::array<GLfloat, 4> clearColor{};
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor.data());
        glClearColor(0.f, 0.f, 0.f, 0.f);
        glClear(mask);
        glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        if(scissor)
            glEnable(GL_SCISSOR_TEST);
    }

    /// The silhouettes (s.vertices, runs as drawn into the shadow buffer) into the height buffer: per place the
    /// length of the shadow of the highest of them ending there and its darkness. Leaves the alpha test and blending
    /// off.
    void drawHeights(State& s, const std::vector<Run>& runs)
    {
        Gl& gl = s.gl;
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.casterHeightFbo.get());
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_BLEND);
        glPushAttrib(GL_DEPTH_BUFFER_BIT);
        glDepthMask(GL_TRUE);
        clearBuffer(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if(s.vertices.empty())
        {
            glPopAttrib();
            return;
        }
        // The highest caster wins (its depth is 1 - its length), its darkness comes with it
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glUseProgram(gl.heightProgram.get());
        glUniform1i(gl.heightTex, 0);
        glUniform1i(gl.heightGround, 1);
        glUniform1f(gl.heightAlphaMin, BODY_MIN_ALPHA);
        const Vertex* base = s.vertices.data();
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, sizeof(Vertex), &base->x);
        glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &base->u);
        glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), &base->r);
        const bool groundCoords = !s.groundCoords.empty();
        if(groundCoords)
        {
            glClientActiveTexture(GL_TEXTURE1);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2, GL_FLOAT, 0, s.groundCoords.data());
            glClientActiveTexture(GL_TEXTURE0);
        }
        unsigned first = 0;
        for(const Run& run : runs)
        {
            // The pads of ships lie flat on the water
            if(!run.pad)
            {
                const bool ground = run.ground && groundCoords;
                glUniform1f(gl.heightGroundOn, ground ? 1.f : 0.f);
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, ground ? run.ground : 0);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, run.texture);
                glDrawArrays(GL_QUADS, static_cast<GLint>(first * QUAD_VERTICES),
                             static_cast<GLsizei>(run.count * QUAD_VERTICES));
            }
            first += run.count;
        }
        if(groundCoords)
        {
            glClientActiveTexture(GL_TEXTURE1);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            glClientActiveTexture(GL_TEXTURE0);
        }
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glDisableClientState(GL_COLOR_ARRAY);
        glUseProgram(0);
        glPopAttrib();
    }

    /// The visible sprites in the order drawn into the buffer of the shadow on the objects (getReceivedTexture), the
    /// front one over the back, reading the casters from heights (the height buffer or its blurred copy). Blend and
    /// alpha test are off. scale: screen pixels per pixel of the world.
    void drawReceived(State& s, const Params& p, const GLuint heights, const float scale)
    {
        Gl& gl = s.gl;
        const bool sorted = s.receiveSorted;
        {
            const frameProfile::Scope profileBuild(frameProfile::ShadowReceiveBuild);
            buildReceiveVertices(s, p, sorted);
        }
        const GLuint target = sorted ? gl.receivedDepthFbo.get() : gl.receivedShadowFbo.get();
        if(s.hasCover)
        {
            // The cover of the effects from the snapshot of the ground into the alpha, the colour cleared
            gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.groundFbo.get());
            glBindTexture(GL_TEXTURE_2D, gl.receivedShadow.get());
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, gl.width, gl.height);
            glBindTexture(GL_TEXTURE_2D, 0);
            VIDEODRIVER.bindTexture(0);
            gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, target);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
            clearBuffer(GL_COLOR_BUFFER_BIT);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        } else
        {
            gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, target);
            clearBuffer(GL_COLOR_BUFFER_BIT);
        }
        s.hasReceived = true;
        if(s.receiveVertices.empty())
            return;
        if(sorted)
        {
            glPushAttrib(GL_DEPTH_BUFFER_BIT);
            glDepthMask(GL_TRUE);
            clearBuffer(GL_DEPTH_BUFFER_BIT);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LESS);
            glClientActiveTexture(GL_TEXTURE2);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(1, GL_FLOAT, 0, s.receiveDepths.data());
            glClientActiveTexture(GL_TEXTURE0);
        }
        // (the alpha keeps the cover of the effects)
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        constexpr float maxStep = 255.f;
        const float sunY = std::max(std::abs(frame::getSun().y), MIN_SUN_Y);
        glUseProgram(gl.receiveProgram.get());
        glUniform1i(gl.rcvTex, 0);
        glUniform1i(gl.rcvHeight, 1);
        glUniform1f(gl.rcvHeightScale, HEIGHT_UNIT * maxStep);
        glUniform1f(gl.rcvDarknessScale, COLOR_SCALE);
        // One texel of the screen upwards is 1 / (scale * sunY) of length, the steps of the buffer come on top
        glUniform1f(gl.rcvMargin, HEIGHT_SPREAD_TEXELS / (scale * sunY) + HEIGHT_UNIT);
        glUniform1f(gl.rcvRamp, getReceiveRamp());
        glUniform1f(gl.rcvDepthOn, sorted ? 1.f : 0.f);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, heights);
        glActiveTexture(GL_TEXTURE0);
        const ReceiveVertex* base = s.receiveVertices.data();
        glVertexPointer(2, GL_FLOAT, sizeof(ReceiveVertex), &base->x);
        glTexCoordPointer(2, GL_FLOAT, sizeof(ReceiveVertex), &base->u);
        glClientActiveTexture(GL_TEXTURE1);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(4, GL_FLOAT, sizeof(ReceiveVertex), &base->landsX);
        glClientActiveTexture(GL_TEXTURE0);
        unsigned first = 0;
        for(const ReceiveRun& run : s.receiveRuns)
        {
            glUniform1f(gl.rcvAlphaMin, run.alphaMin);
            glBindTexture(GL_TEXTURE_2D, run.texture);
            glDrawArrays(GL_QUADS, static_cast<GLint>(first * QUAD_VERTICES),
                         static_cast<GLsizei>(run.count * QUAD_VERTICES));
            first += run.count;
        }
        glClientActiveTexture(GL_TEXTURE1);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        if(sorted)
        {
            glClientActiveTexture(GL_TEXTURE2);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            glPopAttrib();
        }
        glClientActiveTexture(GL_TEXTURE0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glUseProgram(0);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }

    void renderShadows(State& s, const GLint* viewport)
    {
        Gl& gl = s.gl;
        Params p = getParams();
        p.strength *= s.farKeep;
        const int width = viewport[2], height = viewport[3];
        GLint prevFbo = 0;
        glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
        std::array<GLfloat, 4> clearColor{};
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor.data());
        const bool scissor = glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE;
        const bool cull = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
        glDisable(GL_CULL_FACE);

        // 1. Silhouettes into the shadow buffer: r = darkness, g = darkness * relative height, maximum of all
        std::optional<frameProfile::Scope> step(std::in_place, frameProfile::ShadowBuild);
        std::vector<Run> runs;
        buildVertices(s, p, runs);
        step.reset();
        step.emplace(frameProfile::ShadowSharp);
        // The buildings into a buffer of their own if they have a blur of their own (their runs come last)
        const bool buildingBuffer = !runs.empty() && runs.back().ownBuffer && ensureBuildingTargets(gl);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.f, 0.f, 0.f, 0.f);
        if(buildingBuffer)
        {
            gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.buildingSharpFbo.get());
            glClear(GL_COLOR_BUFFER_BIT);
        }
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.sharpFbo.get());
        glClear(GL_COLOR_BUFFER_BIT);
        glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        if(scissor)
            glEnable(GL_SCISSOR_TEST);
        // The scale is set here: the terrain leaves its own (Modulate2x, or 1 with GL4ES) set
        GLfloat prevRgbScale = 1.f;
        glGetTexEnvfv(GL_TEXTURE_ENV, GL_RGB_SCALE, &prevRgbScale);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, COLOR_SCALE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PRIMARY_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
        glAlphaFunc(GL_GREATER, BODY_MIN_ALPHA);
        glBlendEquation(GL_MAX);
        if(!s.vertices.empty())
        {
            const Vertex* base = s.vertices.data();
            glEnableClientState(GL_COLOR_ARRAY);
            glVertexPointer(2, GL_FLOAT, sizeof(Vertex), &base->x);
            glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &base->u);
            glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), &base->r);
            const bool groundUnit = !s.groundCoords.empty();
            if(groundUnit)
                setGroundUnits(s, true);
            unsigned first = 0;
            bool padTest = false;
            GLuint ground = 0;
            bool inBuildingBuffer = false;
            for(const Run& run : runs)
            {
                if(buildingBuffer && run.ownBuffer && !inBuildingBuffer)
                {
                    inBuildingBuffer = true;
                    gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.buildingSharpFbo.get());
                }
                if(run.pad != padTest)
                {
                    padTest = run.pad;
                    glAlphaFunc(GL_GREATER, padTest ? HULL_PAD_MIN_ALPHA : BODY_MIN_ALPHA);
                }
                if(run.ground != ground)
                {
                    ground = run.ground;
                    bindGround(ground, hasOwnUnit());
                }
                glBindTexture(GL_TEXTURE_2D, run.texture);
                glDrawArrays(GL_QUADS, static_cast<GLint>(first * 4), static_cast<GLsizei>(run.count * 4));
                first += run.count;
            }
            if(groundUnit)
                setGroundUnits(s, false);
            glDisableClientState(GL_COLOR_ARRAY);
        }
        glBlendEquation(GL_FUNC_ADD);
        glAlphaFunc(GL_GREATER, 0.f);
        // Defaults as set by VideoDriverWrapper::Initialize and expected by TerrainRenderer (as captureMask::end)
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
        glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, prevRgbScale);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        // The silhouettes into the height buffer as well (the objects take on the shadows of the others)
        const bool receive = s.receiving && ensureReceive(gl);
        step.reset();
        step.emplace(frameProfile::ShadowHeights);
        if(receive)
            drawHeights(s, runs);
        step.reset();
        step.emplace(frameProfile::ShadowBlur);

        // 2. Blur at half resolution (radius in world pixels, scaled to the screen)
        const float radius = BLUR_RADIUS * p.softness * worldScale(viewport);
        const bool soft = radius >= 1.f;
        const float buildingRadius = getBuildingBlurRadius() * worldScale(viewport);
        const bool buildingSoft = buildingBuffer && buildingRadius >= 1.f;
        // The casters over the objects as soft as their shadows on the ground
        const float heightRadius = std::max(soft ? radius : 0.f, buildingSoft ? buildingRadius : 0.f);
        const bool heightSoft = receive && heightRadius >= 1.f;
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        if(soft || buildingSoft || heightSoft)
        {
            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, (width + 1) / 2, (height + 1) / 2);
            glUseProgram(gl.blurProgram.get());
            glUniform1i(gl.blurTex, 0);
            if(soft)
                blur(gl, gl.sharp.get(), gl.blurAFbo.get(), gl.blurA.get(), gl.blurBFbo.get(), radius, width, height);
            if(buildingSoft)
                blur(gl, gl.buildingSharp.get(), gl.buildingBlurAFbo.get(), gl.buildingBlurA.get(),
                     gl.buildingBlurBFbo.get(), buildingRadius, width, height);
            if(heightSoft)
                blur(gl, gl.casterHeight.get(), gl.heightBlurAFbo.get(), gl.heightBlurA.get(), gl.heightBlurBFbo.get(),
                     heightRadius, width, height);
            glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
            if(scissor)
                glEnable(GL_SCISSOR_TEST);
        }
        // The shadow of the others on the visible pixels of the objects
        step.reset();
        step.emplace(frameProfile::ShadowReceived);
        if(receive)
            drawReceived(s, p, heightSoft ? gl.heightBlurB.get() : gl.casterHeight.get(), worldScale(viewport));
        step.reset();
        step.emplace(frameProfile::ShadowComposite);

        // 3. The frame as it is now, 4. the shadows onto the pixels that are still ground
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
        glBindTexture(GL_TEXTURE_2D, gl.frame.get());
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
        glUseProgram(gl.compositeProgram.get());
        glUniform1i(gl.compFrame, 0);
        glUniform1i(gl.compGround, 1);
        glUniform1i(gl.compSharp, 2);
        glUniform1i(gl.compSoft, 3);
        glUniform1f(gl.compSoftOn, soft ? 1.f : 0.f);
        glUniform2f(gl.compTexel, 1.f / static_cast<float>(width), 1.f / static_cast<float>(height));
        glUniform1f(gl.compPadEdge, HULL_PAD_EDGE);
        glUniform1f(gl.compBuildingOn, buildingBuffer ? 1.f : 0.f);
        glUniform1i(gl.compBuildingSharp, 4);
        glUniform1i(gl.compBuildingSoft, 5);
        glUniform1f(gl.compReceivedOn, receive ? 1.f : 0.f);
        glUniform1i(gl.compReceived, 6);
        if(receive)
        {
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D, gl.receivedShadow.get());
        }
        if(buildingBuffer)
        {
            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_2D, gl.buildingSharp.get());
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D, buildingSoft ? gl.buildingBlurB.get() : gl.buildingSharp.get());
        }
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, gl.ground.get());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, gl.sharp.get());
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, soft ? gl.blurB.get() : gl.sharp.get());
        glActiveTexture(GL_TEXTURE0);
        drawFullScreen();
        glUseProgram(0);
        for(const GLenum unit :
            {GL_TEXTURE6, GL_TEXTURE5, GL_TEXTURE4, GL_TEXTURE3, GL_TEXTURE2, GL_TEXTURE1, GL_TEXTURE0})
        {
            glActiveTexture(unit);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        VIDEODRIVER.bindTexture(0);
        glEnable(GL_ALPHA_TEST);
        glEnable(GL_BLEND);
        if(cull)
            glEnable(GL_CULL_FACE);
    }
} // namespace

bool isGroundLeftOut()
{
    // The switch is looked up by its key, without it every texel casts
    static const reg::Entry* const entry = reg::find("cast_shadow_ground");
    return entry && reg::value(reg::keyOf(*entry)) > 0;
}

bool isGroundFootLine()
{
    return reg::value(reg::Key::cast_shadow_ground) >= GROUND_FOOT_LINE_LEVEL;
}

std::vector<int> getLowerEdges(const unsigned width, const unsigned height, const int originY,
                               const std::function<bool(unsigned x, unsigned y)>& isBody)
{
    std::vector<int> edges(width, NO_EDGE);
    for(unsigned x = 0; x < width; ++x)
    {
        for(unsigned y = height; y-- > 0;)
        {
            if(isBody(x, y))
            {
                edges[x] = originY - (static_cast<int>(y) + 1);
                break;
            }
        }
    }
    return edges;
}

float getHullPad(float heightAboveFoot)
{
    return std::clamp(1.f - heightAboveFoot / HULL_PAD_HEIGHT, 0.f, 1.f);
}

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::cast_shadow).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::cast_shadow, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::cast_shadow));
}

void setStrength(unsigned value)
{
    reg::set(reg::Key::cast_shadow_strength, static_cast<int>(fine(value)));
}

unsigned getStrength()
{
    return static_cast<unsigned>(reg::value(reg::Key::cast_shadow_strength));
}

void setLength(unsigned value)
{
    reg::set(reg::Key::cast_shadow_length, static_cast<int>(fine(value)));
}

unsigned getLength()
{
    return static_cast<unsigned>(reg::value(reg::Key::cast_shadow_length));
}

void setSoftness(unsigned value)
{
    reg::set(reg::Key::cast_shadow_soft, static_cast<int>(fine(value)));
}

unsigned getSoftness()
{
    return static_cast<unsigned>(reg::value(reg::Key::cast_shadow_soft));
}

Params getParams(unsigned level, unsigned strength, unsigned length, unsigned softness)
{
    Params p = PRESETS[std::min(level, MAX_LEVEL)];
    if(level == 0)
        return p;
    // Fine values (the menu has room for 5 stages): strength 0.5..1.1, length 0.7..1.15 (3: as the original),
    // softness 0.25..1
    if(strength)
        p.strength = 0.3f + 0.2f * static_cast<float>(fine(strength));
    if(length)
        p.length = 0.55f + 0.15f * static_cast<float>(fine(length));
    if(softness)
    {
        p.softness = 0.25f * static_cast<float>(fine(softness));
        p.fade = 0.25f + 0.4f * p.softness;
    }
    return p;
}

Params getParams()
{
    return getParams(getLevel(), getStrength(), getLength(), getSoftness());
}

bool isShown(const frame::FrameContext& context)
{
    return static_cast<unsigned>(reg::value(reg::Key::cast_shadow)) > 0 && context.isLookActive()
           && !captureMask::isActive();
}

bool isActive()
{
    return state().active;
}

void beginObjects(const frame::FrameContext& context)
{
    State& s = state();
    s.active = false;
    s.silent = false;
    s.quads.clear();
    clearReceivers(s);
    // (the mask pass draws the objects again before the look reads the shadow on them)
    if(!captureMask::isActive())
        s.hasReceived = false;
    s.receiving = false;
    s.hasCover = false;
    if(!isShown(context))
        return;
    s.receiving = isReceiving(context);
    s.receiveSorted = isReceiveSorted(context);
    s.farKeep = std::max(context.farViewKeep(), getFarCastShadowShare(context));
    if(s.farKeep <= 0.f)
    {
        s.active = true;
        s.silent = true;
        return;
    }
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    if(viewport[0] != 0 || viewport[1] != 0 || viewport[2] <= 0 || viewport[3] <= 0)
        return;
    if(!ensureGl(viewport[2], viewport[3]))
        return;
    // Snapshot of the ground: terrain, water, roads and the ground decoration are drawn, no object yet
    glBindTexture(GL_TEXTURE_2D, s.gl.ground.get());
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, viewport[2], viewport[3]);
    glBindTexture(GL_TEXTURE_2D, 0);
    VIDEODRIVER.bindTexture(0);
    s.active = true;
    s.hasCover = !captureMask::isActive();
    // No cover of the effects yet (the composite reads it from the alpha)
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, s.gl.groundFbo.get());
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    clearBuffer(GL_COLOR_BUFFER_BIT);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
}

void endObjects()
{
    State& s = state();
    if(!s.active)
        return;
    s.active = false;
    s.casterOn = false;
    s.receiverOn = false;
    if(s.silent)
    {
        s.silent = false;
        s.stats.casters = 0;
        return;
    }
    const auto start = Clock::now();
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    if(viewport[2] == s.gl.width && viewport[3] == s.gl.height)
    {
        {
            const frameProfile::Scope profileGround(frameProfile::ShadowGround);
            drawReceivers(s);
        }
        renderShadows(s, viewport);
    }
    s.stats.casters = static_cast<unsigned>(s.quads.size());
    s.stats.cpuMs = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    s.quads.clear();
    clearReceivers(s);
}

Caster::Caster(const DrawPoint& foot, Foot stand)
    : prevOn_(state().casterOn), prevFoot_(state().casterFoot), prevStand_(state().casterStand)
{
    state().casterOn = true;
    state().casterFoot = foot;
    state().casterStand = stand;
}

Caster::~Caster()
{
    state().casterOn = prevOn_;
    state().casterFoot = prevFoot_;
    state().casterStand = prevStand_;
}

OwnShadowScope::OwnShadowScope(const Foot stand)
{
    State& s = state();
    RTTR_Assert(!s.ownShadowOn);
    s.ownShadowOn = true;
    s.ownShadowStand = stand;
    s.ownShadowFirst = s.quads.size();
    s.ownShadowFeet.clear();
}

OwnShadowScope::~OwnShadowScope()
{
    State& s = state();
    s.ownShadowOn = false;
    // endObjects cleared the quads in between: nothing of this scope is left
    if(s.ownShadowFirst > s.quads.size())
        return;
    const auto first = s.quads.begin() + static_cast<std::ptrdiff_t>(s.ownShadowFirst);
    const auto hasNoShadow = [&s](const Quad& q) {
        return q.needsOwnShadow
               && std::none_of(s.ownShadowFeet.begin(), s.ownShadowFeet.end(), [&q](const Position& foot) {
                      return static_cast<GLfloat>(foot.x) == q.footX && static_cast<GLfloat>(foot.y) == q.footY;
                  });
    };
    // (stable: the order of the quads stays as drawn)
    s.quads.erase(std::remove_if(first, s.quads.end(), hasNoShadow), s.quads.end());
    for(auto it = s.quads.begin() + static_cast<std::ptrdiff_t>(s.ownShadowFirst); it != s.quads.end(); ++it)
        it->needsOwnShadow = false;
}

Receiver::Receiver() : prevOn_(state().receiverOn)
{
    state().receiverOn = true;
}

Receiver::~Receiver()
{
    state().receiverOn = prevOn_;
}

Unshaded::Unshaded() : prevOn_(state().unshadedOn)
{
    state().unshadedOn = true;
}

Unshaded::~Unshaded()
{
    state().unshadedOn = prevOn_;
}

float getRockLength()
{
    constexpr float percent = 100.f;
    return static_cast<float>(reg::value(reg::Key::cast_shadow_rock_length)) / percent;
}

float getDecoLength()
{
    constexpr float percent = 100.f;
    return static_cast<float>(reg::value(reg::Key::cast_shadow_deco_length)) / percent;
}

float getDecoBoost(const float height)
{
    // (full at height 0, none from DECO_TALL on: tall objects such as gates and ruins cast as they are)
    return 1.f + (getDecoLength() - 1.f) * std::clamp(1.f - height / DECO_TALL, 0.f, 1.f);
}

float getBuildingLength()
{
    constexpr float percent = 100.f;
    return static_cast<float>(reg::value(reg::Key::cast_shadow_building_length)) / percent;
}

float getBuildingStrength()
{
    constexpr float percent = 100.f;
    return static_cast<float>(reg::value(reg::Key::cast_shadow_building_strength)) / percent;
}

float getBuildingBlurRadius()
{
    return static_cast<float>(reg::value(reg::Key::cast_shadow_building_soft));
}

float getReceiveRamp()
{
    return static_cast<float>(reg::value(reg::Key::cast_shadow_receive));
}

float getReceivedShare(const float casterLength, const float height, const float lengthPerHeight, const float margin,
                       const float ramp)
{
    RTTR_Assert(lengthPerHeight > 0.f && ramp > 0.f);
    const float above = casterLength - height * lengthPerHeight - margin;
    return std::clamp(above / (ramp * lengthPerHeight), 0.f, 1.f);
}

GLuint getReceivedTexture()
{
    const State& s = state();
    return s.hasReceived ? s.gl.receivedShadow.get() : 0u;
}

const effectBatch::Cover* getEffectCover()
{
    const State& s = state();
    return s.active && !s.silent && s.hasCover ? &EFFECT_COVER : nullptr;
}

RockScope::RockScope() : prevLength_(state().lengthScale)
{
    state().lengthScale = getRockLength();
}

RockScope::~RockScope()
{
    state().lengthScale = prevLength_;
}

DecoScope::DecoScope() : prevOn_(state().decoOn)
{
    state().decoOn = true;
}

DecoScope::~DecoScope()
{
    state().decoOn = prevOn_;
}

BodyScope::BodyScope(const glSmartBitmap& image, const DrawPoint& foot)
    : prevImage_(state().bodyImage), prevFoot_(state().bodyFoot)
{
    state().bodyImage = &image;
    state().bodyFoot = foot;
}

BodyScope::~BodyScope()
{
    state().bodyImage = prevImage_;
    state().bodyFoot = prevFoot_;
}

SpriteUse onSprite(const frame::SpriteTexture& texture, GLsizei numVertices, bool shadow,
                   const frame::SpriteArrays* arrays, const bool groundShaded)
{
    State& s = state();
    if(!s.active || s.unshadedOn)
        return SpriteUse::Draw;
    // A shadow of the original drawn on its own: the object casts its own (Caster, OwnShadowScope, baked)
    // A ship keeps the rows of its shadow bitmap at the waterline as a pad (Foot::Hull).
    if(shadow)
    {
        // An object lying on the ground (HD entry "schatten_flach"): its own shadow, flat
        if(texture.flatShadow && s.casterOn)
            collectLying(texture, arrays, s.casterFoot);
        else if(s.ownShadowOn && !s.casterOn)
        {
            s.ownShadowFeet.push_back(texture.foot);
            if(s.ownShadowStand == Foot::Hull)
                collectPad(texture, arrays, texture.foot);
        }
        return SpriteUse::Skip;
    }
    // The image of a building (BodyScope): as under a Caster on the foot of the building standing on its body
    if(s.bodyImage && texture.smartBitmap == s.bodyImage && !s.receiverOn)
    {
        collect(texture, arrays, texture.bakedShadow ? texture.foot : s.bodyFoot, false, 0.f, true);
        collectGround(s, texture, arrays, groundShaded);
        return texture.bakedShadow ? SpriteUse::DrawBody : SpriteUse::Draw;
    }
    // A flat object on the ground: no shadow of its own, drawn into the ground as well
    if(s.receiverOn)
    {
        collectReceiver(s, ReceiverDraw{texture.texture, texture.bakedShadow ? BODY_MIN_ALPHA : 0.f, 0, numVertices},
                        arrays);
        return texture.bakedShadow ? SpriteUse::DrawBody : SpriteUse::Draw;
    }
    const bool body = s.casterOn && s.casterStand == Foot::Body;
    if(body)
        collectGround(s, texture, arrays, groundShaded);
    if(texture.bakedShadow)
    {
        collect(texture, arrays, texture.foot, false, 0.f, body);
        return SpriteUse::DrawBody;
    }
    // (an object lying on the ground casts its shadow bitmap instead of its silhouette and takes on the others)
    if(s.casterOn && texture.flatShadow && !body)
        collectSeen(texture, arrays);
    else if(s.casterOn)
        collect(texture, arrays, s.casterFoot, false, 0.f, body);
    else if(s.ownShadowOn && !texture.smartBitmap)
    {
        // (a shadow of the original of another type, drawn with its colour: it casts like the sprites on its foot)
        if(hasShadowColor(arrays))
            s.ownShadowFeet.push_back(texture.foot);
        const size_t before = s.quads.size();
        collect(texture, arrays, texture.foot, false, 0.f);
        if(s.quads.size() > before)
            s.quads.back().needsOwnShadow = true;
    } else
        collectSeen(texture, arrays);
    return SpriteUse::Draw;
}

Stats getStats()
{
    return state().stats;
}

} // namespace graphicsMod::castShadow
