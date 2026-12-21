// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/CastShadow.h"
#include "CaptureMask.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/CastShadow.internal.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/SpriteBatch.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/frame/FrameContext.h"
#include "ogl/glSmartBitmap.h"
#include "s25util/colors.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <memory>
#include <vector>

namespace graphicsMod::castShadow::detail {

Scope::Scope(Renderer& shadows) : state_(*shadows.state_) {}

void clearReceivers(State& s)
{
    s.receivers.clear();
    s.receiverPos.clear();
    s.receiverTexCoords.clear();
    s.receiverColors.clear();
    s.seen.clear();
    s.covers.clear();
    s.coverVertices.clear();
}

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

} // namespace graphicsMod::castShadow::detail

namespace graphicsMod::castShadow {

using detail::bodyFoot;
using detail::BodyFoot;
using detail::clearBuffer;
using detail::clearReceivers;
using detail::collectReceiver;
using detail::drawReceivers;
using detail::ensureGl;
using detail::Quad;
using detail::ReceiverDraw;
using detail::renderShadows;
using detail::spriteArrays;
using detail::State;

namespace {
    using Clock = std::chrono::steady_clock;

    // CAST SHADOW PRESETS: strength, length, fade, softness of the levels 1..3
    constexpr std::array<Params, MAX_LEVEL + 1> PRESETS = {
      {{0.f, 0.f, 0.f, 0.f}, {0.60f, 0.9f, 0.45f, 0.5f}, {0.84f, 1.0f, 0.55f, 0.7f}, {1.04f, 1.15f, 0.55f, 0.85f}}};
    /// Height of a decoration sprite (world pixels) from which on its shadow is not lengthened any more (DecoScope)
    constexpr float DECO_TALL = 40.f;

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
    bool makeQuad(const State& s, Quad& q, const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays,
                  const DrawPoint& foot, bool flat, float darkness, bool body)
    {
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
        q.edgeMark = s.edgeOn;
        q.share = s.blendShare > 0.f ? s.blendShare : 1.f;
        if(s.decoOn)
            q.lengthScale *= getDecoBoost(q.v[3] - q.v[1]);
        q.darkness = darkness;
        q.body = body;
        q.alphaMin = texture.bakedShadow ? BODY_MIN_ALPHA : 0.f;
        // The ground drawn with the HD graphic (the yard of a farm) lies flat: as a part of the silhouette it cast at
        // the height 0 at full darkness into the gaps of its frayed edge, black dots in front of the building
        if(!flat && texture.ground)
        {
            q.ground = texture.ground;
            q.groundScale = texture.geometryScale;
        }
        if(body)
        {
            q.lengthScale = getBuildingLength();
            q.strengthScale = getBuildingStrength();
            q.ownBuffer = getBuildingBlurRadius() > 0.f;
        }
        if(body && texture.smartBitmap)
        {
            q.bodyFoot = bodyFoot(*texture.smartBitmap);
            if(q.bodyFoot->columns.size() < 2)
                q.bodyFoot.reset();
            else
                q.footY -= static_cast<GLfloat>(q.bodyFoot->raise);
        }
        return true;
    }

    /// A visible sprite on the facade of a building (FacadeScope) whose foot lies behind the foot line of its body:
    /// standing on that line with the length of the shadow of the building
    Quad onFacade(const State& s, Quad q)
    {
        if(!s.facadeImage || q.body)
            return q;
        const std::shared_ptr<const BodyFoot> foot = bodyFoot(*s.facadeImage);
        const int raise = foot->columns.size() < 2 ? 0 : foot->raise;
        const float line = getFacadeFoot(q.footY, static_cast<float>(s.facadeFoot.y - raise));
        if(line == q.footY)
            return q;
        q.footY = line;
        q.originY = line;
        q.bodyFoot.reset();
        q.lengthScale = getBuildingLength();
        return q;
    }

    /// Collects the first quad of the sprite whose vertex arrays are set now as a silhouette (and, unless flat, as a
    /// visible sprite that takes on the shadows of the others)
    void collect(State& s, const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays,
                 const DrawPoint& foot, bool flat, float darkness, bool body = false)
    {
        Quad q;
        if(!makeQuad(s, q, texture, arrays, foot, flat, darkness, body))
            return;
        if(s.receiving && !flat)
            s.seen.push_back(onFacade(s, q));
        s.quads.push_back(std::move(q));
    }

    /// A visible sprite that casts no shadow standing on its own foot: it takes on the shadows of the others
    void collectSeen(State& s, const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays)
    {
        Quad q;
        if(s.receiving && makeQuad(s, q, texture, arrays, texture.foot, false, 0.f, false))
            s.seen.push_back(onFacade(s, std::move(q)));
    }

    /// Collects the shadow bitmap drawn now of an object lying on the ground (flatShadow) flat as it is: the sheared
    /// silhouette of a trunk that reaches up on the screen because it lies towards the back would stand like a board
    void collectLying(State& s, const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays,
                      const DrawPoint& foot)
    {
        collect(s, texture, arrays, foot, true, 0.f);
        if(!s.quads.empty() && s.quads.back().flat && s.quads.back().texture == texture.texture)
            s.quads.back().lying = true;
    }

    /// Collects the shadow bitmap of a ship drawn now (Foot::Hull) as the pad at its waterline
    void collectPad(State& s, const frame::SpriteTexture& texture, const frame::SpriteArrays* arrays,
                    const DrawPoint& foot)
    {
        collect(s, texture, arrays, foot, true, 0.f);
        if(!s.quads.empty() && s.quads.back().flat && s.quads.back().texture == texture.texture)
            s.quads.back().pad = true;
    }
} // namespace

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
    Params p = getParams(getLevel(), getStrength(), getLength(), getSoftness());
    // The darkness of the stage scaled by the player (cast_shadow_darkness_percent), not the bitmaps of the original
    if(getLevel() > 0)
        p.strength *= static_cast<float>(reg::value(reg::Key::cast_shadow_darkness_percent)) / 100.f;
    return p;
}

bool isShown(const frame::FrameContext& context)
{
    return static_cast<unsigned>(reg::value(reg::Key::cast_shadow)) > 0 && context.isLookActive()
           && !captureMask::isActive();
}

Renderer::Renderer() : state_(std::make_unique<State>()) {}

Renderer::~Renderer() = default;

void Renderer::release() noexcept
{
    State& s = *state_;
    s.gl = detail::Gl{};
    s.active = false;
    s.hasReceived = false;
    s.quads.clear();
    clearReceivers(s);
}

bool Renderer::isActive() const
{
    return state_->active;
}

void Renderer::beginObjects(const frame::FrameContext& context)
{
    State& s = *state_;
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
    if(!ensureGl(s.gl, viewport[2], viewport[3]))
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

void Renderer::endObjects()
{
    State& s = *state_;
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

Caster::Caster(Renderer& shadows, const DrawPoint& foot, Foot stand)
    : Scope(shadows), prevOn_(state().casterOn), prevFoot_(state().casterFoot), prevStand_(state().casterStand)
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

OwnShadowScope::OwnShadowScope(Renderer& shadows, const Foot stand) : Scope(shadows)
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

Receiver::Receiver(Renderer& shadows) : Scope(shadows), prevOn_(state().receiverOn)
{
    state().receiverOn = true;
}

Receiver::~Receiver()
{
    state().receiverOn = prevOn_;
}

Unshaded::Unshaded(Renderer& shadows) : Scope(shadows), prevOn_(state().unshadedOn)
{
    state().unshadedOn = true;
}

Unshaded::~Unshaded()
{
    state().unshadedOn = prevOn_;
}

BlendScope::BlendScope(Renderer& shadows, const float share) : Scope(shadows), prevShare_(state().blendShare)
{
    RTTR_Assert(share > 0.f && share <= 1.f);
    state().blendShare = share;
}

BlendScope::~BlendScope()
{
    state().blendShare = prevShare_;
}

bool Renderer::isBlending() const
{
    const State& s = *state_;
    return s.active && !s.silent && s.blendShare > 0.f;
}

float getBlendCast(const float share)
{
    return std::min(2.f * share, 1.f);
}

float getBlendLength(const float length, const float share)
{
    return length * getBlendCast(share);
}

float getRockLength()
{
    constexpr float percent = 100.f;
    return static_cast<float>(reg::value(reg::Key::cast_shadow_rock_length)) / percent;
}

bool isDecoRock(const unsigned file, const unsigned id)
{
    constexpr unsigned mapFile = 0xFFFF;
    constexpr std::array<unsigned, 6> rocks = {504, 511, 552, 553, 554, 555};
    return file == mapFile && std::find(rocks.begin(), rocks.end(), id) != rocks.end();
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

float getBuildingFootSoftness()
{
    constexpr float percent = 100.f;
    return static_cast<float>(reg::value(reg::Key::cast_shadow_building_foot_soft_percent)) / percent;
}

float getObjectBlurRadius(const Params& params)
{
    const auto radius = static_cast<float>(reg::value(reg::Key::cast_shadow_object_soft));
    return radius > 0.f ? radius : BLUR_RADIUS * params.softness;
}

float getObjectFootSoftness()
{
    constexpr float percent = 100.f;
    return static_cast<float>(reg::value(reg::Key::cast_shadow_object_foot_soft_percent)) / percent;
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

GLuint Renderer::getReceivedTexture() const
{
    const State& s = *state_;
    return s.hasReceived ? s.gl.receivedShadow.get() : 0u;
}

const effectBatch::Cover* Renderer::getEffectCover() const
{
    const State& s = *state_;
    return s.active && !s.silent && s.hasCover ? &s.effectCover : nullptr;
}

RockScope::RockScope(Renderer& shadows) : Scope(shadows), prevLength_(state().lengthScale)
{
    state().lengthScale = getRockLength();
}

RockScope::~RockScope()
{
    state().lengthScale = prevLength_;
}

EdgeScope::EdgeScope(Renderer& shadows) : Scope(shadows), prevOn_(state().edgeOn)
{
    state().edgeOn = true;
}

EdgeScope::~EdgeScope()
{
    state().edgeOn = prevOn_;
}

bool Renderer::isEdgeScopeActive() const
{
    return state_->edgeOn;
}

DecoScope::DecoScope(Renderer& shadows) : Scope(shadows), prevOn_(state().decoOn)
{
    state().decoOn = true;
}

DecoScope::~DecoScope()
{
    state().decoOn = prevOn_;
}

BodyScope::BodyScope(Renderer& shadows, const glSmartBitmap& image, const DrawPoint& foot)
    : Scope(shadows), prevImage_(state().bodyImage), prevFoot_(state().bodyFoot)
{
    state().bodyImage = &image;
    state().bodyFoot = foot;
}

BodyScope::~BodyScope()
{
    state().bodyImage = prevImage_;
    state().bodyFoot = prevFoot_;
}

float getFacadeFoot(const float footY, const float lineY)
{
    return std::max(footY, lineY);
}

FacadeScope::FacadeScope(Renderer& shadows, const glSmartBitmap& image, const DrawPoint& foot)
    : Scope(shadows), prevImage_(state().facadeImage), prevFoot_(state().facadeFoot)
{
    state().facadeImage = &image;
    state().facadeFoot = foot;
}

FacadeScope::~FacadeScope()
{
    state().facadeImage = prevImage_;
    state().facadeFoot = prevFoot_;
}

SpriteUse Renderer::onSprite(const frame::SpriteTexture& texture, GLsizei numVertices, bool shadow,
                             const frame::SpriteArrays* arrays)
{
    State& s = *state_;
    if(!s.active || s.unshadedOn)
        return SpriteUse::Draw;
    // A shadow of the original drawn on its own: the object casts its own (Caster, OwnShadowScope, baked)
    // A ship keeps the rows of its shadow bitmap at the waterline as a pad (Foot::Hull).
    if(shadow)
    {
        // An object lying on the ground (HD entry "schatten_flach"): its own shadow, flat
        if(texture.flatShadow && s.casterOn)
            collectLying(s, texture, arrays, s.casterFoot);
        else if(s.ownShadowOn && !s.casterOn)
        {
            s.ownShadowFeet.push_back(texture.foot);
            if(s.ownShadowStand == Foot::Hull)
                collectPad(s, texture, arrays, texture.foot);
        }
        return SpriteUse::Skip;
    }
    // The image of a building (BodyScope): as under a Caster on the foot of the building standing on its body
    if(s.bodyImage && texture.smartBitmap == s.bodyImage && !s.receiverOn)
    {
        collect(s, texture, arrays, texture.bakedShadow ? texture.foot : s.bodyFoot, false, 0.f, true);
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
    if(texture.bakedShadow)
    {
        collect(s, texture, arrays, texture.foot, false, 0.f, body);
        return SpriteUse::DrawBody;
    }
    // (an object lying on the ground casts its shadow bitmap instead of its silhouette and takes on the others)
    const bool lying = texture.flatShadow && !body;
    if(s.casterOn && !lying)
        collect(s, texture, arrays, s.casterFoot, false, 0.f, body);
    else if(!s.casterOn && s.ownShadowOn && !texture.smartBitmap)
    {
        // (a shadow of the original of another type, drawn with its colour: it casts like the sprites on its foot)
        if(hasShadowColor(arrays))
            s.ownShadowFeet.push_back(texture.foot);
        const size_t before = s.quads.size();
        collect(s, texture, arrays, texture.foot, false, 0.f);
        if(s.quads.size() > before)
            s.quads.back().needsOwnShadow = true;
    } else
        collectSeen(s, texture, arrays);
    return SpriteUse::Draw;
}

void Renderer::addCover(const unsigned texture, const GLsizei numVertices, const frame::SpriteArrays& arrays,
                        const GLfloat minAlpha)
{
    State& s = *state_;
    if(!s.active || s.silent || !s.hasCover || numVertices <= 0 || !arrays.vertices || !arrays.texCoords)
        return;
    s.covers.push_back(ReceiverDraw{texture, minAlpha, static_cast<GLint>(s.coverVertices.size()), numVertices});
    spriteBatch::appendVertices(s.coverVertices, numVertices, arrays);
}

Stats Renderer::getStats() const
{
    return state_->stats;
}

} // namespace graphicsMod::castShadow
