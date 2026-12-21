// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/WallLight.h"
#include "CaptureMask.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/MaskProgram.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "hd/HdAssets.h"
#include "world/GameWorldBase.h"
#include "s25util/Log.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>

namespace graphicsMod::wallLight {

namespace {
    struct Gl
    {
        bool tried = false;
        gl::Program filterProgram;
        GLint filterInvSize = -1, filterK = -1, filterKBright = -1, filterShoulder = -1, filterRange = -1,
              filterView = -1, filterReceivedOn = -1;
        /// 1x1 map of the neutral value 128 for objects without a map on a shaded slope (created on first use)
        gl::Texture neutralTexture;
    };

    /// What getMaskBody takes from the node drawn now, the same for each of its sprites: computed by the first of them
    struct NodeBody
    {
        Curve curve{};
        float range = 0.f;
        bool slopeOn = false;
        /// Ground light under the object in stops (groundStopsAtNode), 0 without the slope
        float ground = 0.f;
        /// Shadow of the terrain at the node with the sun height, nullptr without it
        const terrainShadow::NodeShadow* sun = nullptr;
        float sunRamp = 0.f;
        float sunCenter = 0.f;
        bool sunShades = false;
        /// Shade of the slope at the foot of an object in the sun (with the sun height)
        SlopeFoot foot;
    };

    struct State
    {
        int k = 0;
        bool view = false;
        /// Share kept by the far zoom simplification (setFarKeep)
        float farKeep = 1.f;
        /// Node of the object drawn now and the y of its foot (NodeScope), only while recording
        const GameWorldBase* world = nullptr;
        MapPoint node;
        float footY = 0.f;
        /// Shadow of the terrain of the frame of the NodeScope (frame::World::shadowField)
        const terrainShadow::Field* shadowField = nullptr;
        unsigned slopeSprites = 0;
        float slopeMin = 0.f;
        unsigned objectSprites = 0;
        unsigned sunSprites = 0;
        /// Between beginMask and endMask: the light is written into the mask
        bool recording = false;
        /// The mask of this frame holds the light
        bool recorded = false;
        unsigned lightTexture = 0;
        PointF lightScale = PointF(1.f, 1.f);
        unsigned sprites = 0;
        /// getMaskBody of the node drawn now: for the layers the sun height shades, for figures and flags
        std::array<std::optional<NodeBody>, 2> nodeBodies;
        Stats stats;
        Gl gl;
    };
    State& state()
    {
        static State s;
        return s;
    }

    void release(bool /*contextCurrent*/)
    {
        State& s = state();
        s.gl = Gl{};
    }

    // Full screen pass, position in clip space
    const graphicsMod::glsl::Source VERTEX_SHADER("light/WallLight.vert.glsl");

    // Image * 2^(k * w) in linear light, w from the alpha of the mask
    const graphicsMod::glsl::Source FILTER_SHADER("light/WallLight.filter.frag.glsl");

    /// The filter program and the program of the mask pass (maskProgram), false if the driver lacks GLSL or a shader
    /// fails (logged once)
    bool ensurePrograms()
    {
        State& s = state();
        if(reg::isFailed(reg::Key::wall_light))
            return false;
        if(s.gl.tried)
            return s.gl.filterProgram.isValid() && maskProgram::get();
        s.gl.tried = true;
        static const bool registered = (glContext::addReleaser(release), true);
        (void)registered;
        if(!glCreateShader || !glCreateProgram || !glUseProgram || !glActiveTexture)
        {
            reg::fail(reg::Key::wall_light, "no GLSL");
            LOG.write("Wall light: no GLSL, drawing without it\n");
            return false;
        }
        try
        {
            s.gl.filterProgram = glProgram::build(VERTEX_SHADER, FILTER_SHADER, "wall light shader (vertex)",
                                                  "wall light shader (filter)", "wall light shader (link filter)");
            glUseProgram(s.gl.filterProgram.get());
            glUniform1i(glGetUniformLocation(s.gl.filterProgram.get(), "image"), 0);
            glUniform1i(glGetUniformLocation(s.gl.filterProgram.get(), "mask"), 1);
            glUniform1i(glGetUniformLocation(s.gl.filterProgram.get(), "received"), 2);
            s.gl.filterInvSize = glGetUniformLocation(s.gl.filterProgram.get(), "invSize");
            s.gl.filterK = glGetUniformLocation(s.gl.filterProgram.get(), "k");
            s.gl.filterKBright = glGetUniformLocation(s.gl.filterProgram.get(), "kBright");
            s.gl.filterShoulder = glGetUniformLocation(s.gl.filterProgram.get(), "shoulder");
            s.gl.filterRange = glGetUniformLocation(s.gl.filterProgram.get(), "range");
            s.gl.filterView = glGetUniformLocation(s.gl.filterProgram.get(), "view");
            s.gl.filterReceivedOn = glGetUniformLocation(s.gl.filterProgram.get(), "receivedOn");
            glUseProgram(0);
        } catch(const std::exception& e)
        {
            glUseProgram(0);
            release(true);
            s.gl.tried = true;
            reg::fail(reg::Key::wall_light, e.what());
            LOG.write("Wall light is not available: %1%\n") % e.what();
            return false;
        }
        return maskProgram::get() != 0;
    }

    /// Shadow of the terrain at the node of the object drawn now, nullptr without the field of this map
    const terrainShadow::NodeShadow* nodeShadow(const terrainShadow::Field* field, const GameWorldBase& world,
                                                const MapPoint pt)
    {
        if(!field || field->empty() || field->getWidth() != world.getWidth() || field->getHeight() != world.getHeight()
           || pt.x >= field->getWidth() || pt.y >= field->getHeight())
            return nullptr;
        return &field->get(static_cast<unsigned>(pt.y) * field->getWidth() + pt.x);
    }

    /// The neutral map (value 128) on texture unit 1, created once; 0 if that fails
    GLuint neutralTexture()
    {
        State& s = state();
        if(!s.gl.neutralTexture.isValid())
        {
            const uint8_t neutral = 128;
            // The mask pass keeps its map bound on unit 1 between the draws (captureMask): put it back
            GLint bound = 0;
            glActiveTexture(GL_TEXTURE1);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
            s.gl.neutralTexture.create();
            glBindTexture(GL_TEXTURE_2D, s.gl.neutralTexture.get());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, 1, 1, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, &neutral);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
            glActiveTexture(GL_TEXTURE0);
        }
        return s.gl.neutralTexture.get();
    }

    /// Ground light in stops under the object drawn now: mean shade of its node and the neighbours west, north west
    /// and north east (where big buildings stand)
    float groundStopsAtNode(const GameWorldBase& world, const MapPoint pt)
    {
        const float shade =
          (groundShade(world.getNode(pt).shadow) + groundShade(world.getNeighbourNode(pt, Direction::West).shadow)
           + groundShade(world.getNeighbourNode(pt, Direction::NorthWest).shadow)
           + groundShade(world.getNeighbourNode(pt, Direction::NorthEast).shadow))
          / 4.f;
        return groundStops(shade);
    }

    /// The body of the node drawn now for the sprites of a layer the sun height shades (sunLayer) or not, computed once
    /// per node
    const NodeBody& nodeBody(State& s, const bool sunLayer)
    {
        std::optional<NodeBody>& cached = s.nodeBodies[sunLayer ? 0 : 1];
        if(cached)
            return *cached;
        NodeBody& body = cached.emplace();
        body.curve = getEffectiveCurve();
        body.range = hdAssets::getLightRange();
        body.slopeOn = getSlope() && s.world && body.curve.dark > 0.f;
        if(!body.slopeOn)
            return body;
        body.ground = groundStopsAtNode(*s.world, s.node);
        // Sun height: the shadow of the terrain at the node replaces the slope (only with the field of this map;
        // without it the slope stays)
        if(sunLayer && getSunHeight())
            body.sun = nodeShadow(s.shadowField, *s.world, s.node);
        if(!body.sun)
            return body;
        // The terrain may hide some of the object (lit < 1 at its foot), else it is all in the sun
        body.sunRamp = getSunRamp(*body.sun, getSunHeight());
        body.sunCenter = getSunCenter(*body.sun, getSunHeight());
        body.sunShades = body.sunCenter > -body.sunRamp / 2.f;
        // With the sun height an object on a shaded slope that the terrain does not hide keeps the shade of the slope
        // at its foot (wall_light_slope_foot)
        if(!body.sunShades)
            body.foot = getSlopeFoot(body.ground, getSlope(), getSlopeFootHeight());
        return body;
    }

    /// The node drawn now changed: getMaskBody computes its body again
    void forgetNodeBodies(State& s) { s.nodeBodies = {}; }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::wall_light).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::wall_light, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::wall_light));
}

void setK(int hundredths)
{
    state().k = std::clamp(hundredths, -MAX_K, MAX_K);
    forgetNodeBodies(state());
}

int getK()
{
    return state().k;
}

void setPercent(GraphicsModSettings& settings, unsigned percent)
{
    const int value = static_cast<int>(std::min(percent, 100u));
    settings.set(reg::Key::wall_light_percent, value);
    reg::set(reg::Key::wall_light_percent, value);
}

unsigned getPercent()
{
    return static_cast<unsigned>(reg::value(reg::Key::wall_light_percent));
}

Curve getCurve(unsigned level, int hundredths)
{
    if(level == 0)
        return LEVELS[0];
    Curve curve = LEVELS[std::min(level, MAX_LEVEL)];
    if(hundredths != 0)
        curve.dark = curve.bright = static_cast<float>(std::clamp(hundredths, -MAX_K, MAX_K)) / 100.f;
    return curve;
}

float getK(unsigned level, int hundredths)
{
    return getCurve(level, hundredths).dark;
}

void setFarKeep(float keep)
{
    state().farKeep = keep;
    forgetNodeBodies(state());
}

Curve getEffectiveCurve()
{
    Curve curve = getCurve(static_cast<unsigned>(reg::value(reg::Key::wall_light)), state().k);
    // (faded out far out, the shoulder stays: with nothing to bend it does nothing)
    // (strength of the graphics set, 100 percent: the level as it is)
    const float strength = static_cast<float>(getPercent()) / 100.f;
    curve.dark *= state().farKeep * strength;
    curve.bright *= state().farKeep * strength;
    return curve;
}

float getEffectiveK()
{
    return getEffectiveCurve().dark;
}

static_assert(static_cast<int>(MAX_SLOPE) == reg::entry(reg::Key::wall_light_slope).maxValue);
void setSlope(unsigned level)
{
    reg::set(reg::Key::wall_light_slope, static_cast<int>(std::min(level, MAX_SLOPE)));
}

unsigned getSlope()
{
    return static_cast<unsigned>(reg::value(reg::Key::wall_light_slope));
}

static_assert(static_cast<int>(MAX_SLOPE_OBJECTS) == reg::entry(reg::Key::wall_light_slope_objects).maxValue);
void setSlopeObjects(unsigned level)
{
    reg::set(reg::Key::wall_light_slope_objects, static_cast<int>(std::min(level, MAX_SLOPE_OBJECTS)));
}

unsigned getSlopeObjects()
{
    return static_cast<unsigned>(reg::value(reg::Key::wall_light_slope_objects));
}

static_assert(static_cast<int>(MAX_SUN_HEIGHT) == reg::entry(reg::Key::wall_light_sun_height).maxValue);
void setSunHeight(unsigned level)
{
    reg::set(reg::Key::wall_light_sun_height, static_cast<int>(std::min(level, MAX_SUN_HEIGHT)));
}

unsigned getSunHeight()
{
    return static_cast<unsigned>(reg::value(reg::Key::wall_light_sun_height));
}

float getSunRamp(const terrainShadow::NodeShadow& shadow, unsigned level)
{
    return std::max(shadow.soft, SUN_RAMP[std::min(level, MAX_SUN_HEIGHT)]);
}

float getSunCenter(const terrainShadow::NodeShadow& shadow, unsigned level)
{
    return shadow.height + (shadow.soft - getSunRamp(shadow, level)) / 2.f;
}

float getObjectLit(float h, const terrainShadow::NodeShadow& shadow, unsigned level)
{
    if(level == 0)
        return 1.f;
    level = std::min(level, MAX_SUN_HEIGHT);
    const float ramp = std::max(getSunRamp(shadow, level), 1e-3f);
    const float lit = std::clamp((std::max(h, 0.f) - getSunCenter(shadow, level)) / ramp + 0.5f, 0.f, 1.f);
    const unsigned steps = SUN_STEPS[level];
    if(steps < 2)
        return lit;
    const float n = static_cast<float>(steps - 1);
    return std::floor(lit * n + 0.5f) / n;
}

float getSunMaskValue(float d, float lit, float fullSunScale, float fullSteps)
{
    const float sunScale = fullSunScale + (1.f - fullSunScale) * lit;
    return std::clamp(std::floor((d > 0.f ? d * sunScale : d) + (1.f - lit) * fullSteps + 0.5f), -63.f, 63.f);
}

bool takesSlopeWithoutMap(uint8_t layer)
{
    // Figures and flags (with the wares at them) are game elements whose readability counts: they stay
    return static_cast<unsigned>(reg::value(reg::Key::wall_light_slope_objects)) > 0
           && layer != static_cast<uint8_t>(captureMask::Layer::Figure)
           && layer != static_cast<uint8_t>(captureMask::Layer::Flag);
}

float groundShade(unsigned shadow)
{
    // TerrainRenderer::updateVertexColor
    const auto color = [](float s) { return -1.f / (256.f * 256.f) * s * s + 1.f / 90.f * s + 0.38f; };
    return color(static_cast<float>(std::min(shadow, 128u))) / color(64.f);
}

float groundStops(float shade)
{
    if(!(shade < 1.f))
        return 0.f;
    // The terrain multiplies the sRGB texture: about the power 2.2 in linear light
    return 2.2f * std::log2(std::max(shade, 0.01f));
}

SlopeEffect getSlopeEffect(float groundStops, unsigned level)
{
    SlopeEffect effect;
    const float g = std::min(groundStops, 0.f) * SLOPE_STRENGTH[std::min(level, MAX_SLOPE)];
    effect.sunScale = std::clamp(1.f + g, 0.f, 1.f);
    effect.offset = g;
    return effect;
}

SlopeEffect getFullShadowEffect(unsigned slopeLevel)
{
    return getSlopeEffect(groundStops(groundShade(0)), slopeLevel);
}

float getSlopeFootHeight()
{
    static const reg::Entry* const entry = reg::find("wall_light_slope_foot");
    return entry ? static_cast<float>(reg::value(reg::keyOf(*entry))) : 0.f;
}

SlopeFoot getSlopeFoot(const float groundStops, const unsigned slopeLevel, const float height)
{
    SlopeFoot foot;
    if(!(height > 0.f))
        return foot;
    foot.effect = getSlopeEffect(groundStops, slopeLevel);
    // Shadow at the foot (lit 0 at h = 0), the sun from the height up (lit 1)
    foot.center = height / 2.f;
    foot.ramp = height;
    return foot;
}

NodeScope::NodeScope(const frame::FrameContext& context, const GameWorldBase& world, const MapPoint pt,
                     const float footY)
    : set_(state().recording)
{
    if(set_)
    {
        state().world = &world;
        state().shadowField = context.world.shadowField;
        state().node = pt;
        state().footY = footY;
        forgetNodeBodies(state());
    }
}

NodeScope::~NodeScope()
{
    if(set_)
    {
        state().world = nullptr;
        forgetNodeBodies(state());
    }
}

void setView(bool on)
{
    state().view = on;
}

bool getView()
{
    return state().view;
}

float decode(unsigned value, float range)
{
    const float w = (static_cast<float>(value) - 128.f) / 127.f * range;
    return std::clamp(w, -range, range);
}

uint8_t maskAlpha(unsigned value)
{
    const float v = static_cast<float>(std::clamp(value, 1u, 255u));
    const int d = std::clamp(static_cast<int>(std::floor((v - 128.f) * 0.5f + 0.5f)), -63, 63);
    return static_cast<uint8_t>(ALPHA_NEUTRAL + d);
}

float decodeMaskAlpha(uint8_t alpha, float range)
{
    if(alpha >= ALPHA_FIRST_NONE)
        return 0.f;
    return decode(128u + 2u * alpha - 2u * ALPHA_NEUTRAL, range);
}

bool isWanted()
{
    const Curve curve = getEffectiveCurve();
    return (state().view || curve.dark != 0.f || curve.bright != 0.f) && hdAssets::isShown()
           && hdAssets::getNumLightMaps() > 0;
}

bool beginMask()
{
    State& s = state();
    s.recording = s.recorded = false;
    s.sprites = s.slopeSprites = s.objectSprites = s.sunSprites = 0;
    s.slopeMin = 0.f;
    s.world = nullptr;
    forgetNodeBodies(s);
    if(!isWanted() || !ensurePrograms())
        return false;
    s.recording = true;
    return true;
}

void endMask()
{
    State& s = state();
    s.recorded = s.recording;
    s.recording = false;
    s.stats.sprites = s.sprites;
    s.stats.slopeSprites = s.slopeSprites;
    s.stats.slopeMin = s.slopeMin;
    s.stats.objectSprites = s.objectSprites;
    s.stats.sunSprites = s.sunSprites;
    s.world = nullptr;
    forgetNodeBodies(s);
    s.stats.shown = false;
}

bool isRecording()
{
    return state().recording;
}

SpriteScope::SpriteScope(unsigned lightTexture, const PointF& scale)
    : prevTexture_(state().lightTexture), prevScale_(state().lightScale)
{
    state().lightTexture = lightTexture;
    state().lightScale = scale;
}

SpriteScope::~SpriteScope()
{
    state().lightTexture = prevTexture_;
    state().lightScale = prevScale_;
}

bool getMaskBody(uint8_t layer, GLfloat minAlpha, maskProgram::Values& values, GLuint& lightTexture)
{
    State& s = state();
    if(!s.recording)
        return false;
    // (not for figures and flags)
    const bool sunLayer = layer != static_cast<uint8_t>(captureMask::Layer::Figure)
                          && layer != static_cast<uint8_t>(captureMask::Layer::Flag);
    const NodeBody& body = nodeBody(s, sunLayer);
    const Curve& curve = body.curve;
    const bool slopeOn = body.slopeOn;
    const float range = body.range;
    // Slope in steps of the mask (one step = 2/127 of the range), offset divided by k of the shadow side so that the
    // darkening in the image is strength * ground light
    const auto toSteps = [&](const SlopeEffect& e) {
        const float steps = range > 0.f ? e.offset / curve.dark * 127.f / (2.f * range) : 0.f;
        return std::isfinite(steps) ? steps : 0.f;
    };
    const terrainShadow::NodeShadow* sun = body.sun;
    const float sunRamp = body.sunRamp;
    const float sunCenter = body.sunCenter;
    const bool sunShades = body.sunShades;
    const SlopeFoot& foot = body.foot;
    const float footSteps = toSteps(foot.effect);
    const bool footShades = footSteps <= -0.5f;
    SlopeEffect slope;
    float offsetSteps = 0.f;
    lightTexture = s.lightTexture;
    if(!lightTexture)
    {
        // Bodies without a map keep their flat body (no map to bind, no light), except objects on a shaded slope with
        // wall_light_slope_objects: a neutral map moved by the slope
        if(!slopeOn || !takesSlopeWithoutMap(layer))
            return false;
        if(sun)
        {
            // With the sun height: only where the terrain may hide some of it or the foot stands on a shaded slope
            const bool sunDarkens = sunShades && toSteps(getFullShadowEffect(getSlope())) <= -0.5f;
            if(!sunDarkens && !footShades)
                return false;
        } else
        {
            slope = getSlopeEffect(body.ground, getSlope());
            offsetSteps = toSteps(slope);
            // Rounded to no step the mask would say neutral, the same as no light
            if(!(offsetSteps <= -0.5f))
                return false;
        }
        lightTexture = neutralTexture();
        if(!lightTexture)
            return false;
        s.objectSprites++;
    } else
    {
        s.sprites++;
        // Slope: the mean ground under the object (not with the sun height: an object in the sun stays as it is)
        if(slopeOn && !sun)
        {
            const float g = body.ground;
            slope = getSlopeEffect(g, getSlope());
            if(g < 0.f)
            {
                s.slopeSprites++;
                s.slopeMin = std::min(s.slopeMin, g);
            }
        }
        offsetSteps = toSteps(slope);
    }
    values.layer = layer / 255.f;
    values.minAlpha = minAlpha;
    values.lightScale = {s.lightScale.x, s.lightScale.y};
    if(sunShades)
    {
        s.sunSprites++;
        const SlopeEffect full = getFullShadowEffect(getSlope());
        values.mode = maskProgram::Mode::Sun;
        values.foot = s.footY;
        values.shadow = {sunCenter, sunRamp};
        values.steps = static_cast<float>(SUN_STEPS[getSunHeight()]);
        values.full = {full.sunScale, toSteps(full)};
    } else if(footShades)
    {
        // The foot as an object whose foot the terrain hides, with the effect of the slope as the full shadow
        values.mode = maskProgram::Mode::Sun;
        values.foot = s.footY;
        values.shadow = {foot.center, foot.ramp};
        values.steps = 0.f;
        values.full = {foot.effect.sunScale, footSteps};
    } else
    {
        values.mode = maskProgram::Mode::Light;
        values.slope = {slope.sunScale, offsetSteps};
    }
    return true;
}

void filterImage(unsigned imageTexture, unsigned maskTexture, unsigned receivedTexture, unsigned width, unsigned height)
{
    State& s = state();
    if(!s.recorded || !s.gl.filterProgram.isValid() || !width || !height)
        return;
    s.recorded = false;
    glUseProgram(s.gl.filterProgram.get());
    glUniform2f(s.gl.filterInvSize, 1.f / static_cast<float>(width), 1.f / static_cast<float>(height));
    const Curve curve = getEffectiveCurve();
    glUniform1f(s.gl.filterK, curve.dark);
    glUniform1f(s.gl.filterKBright, curve.bright);
    glUniform1f(s.gl.filterShoulder, curve.shoulder);
    glUniform1f(s.gl.filterRange, hdAssets::getLightRange());
    glUniform1f(s.gl.filterView, s.view ? 1.f : 0.f);
    glUniform1f(s.gl.filterReceivedOn, receivedTexture ? 1.f : 0.f);
    if(receivedTexture)
    {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, receivedTexture);
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, maskTexture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, imageTexture);
    glBegin(GL_QUADS);
    glVertex2f(-1.f, -1.f);
    glVertex2f(1.f, -1.f);
    glVertex2f(1.f, 1.f);
    glVertex2f(-1.f, 1.f);
    glEnd();
    if(receivedTexture)
    {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    s.stats.shown = true;
}

Stats getStats()
{
    return state().stats;
}

} // namespace graphicsMod::wallLight
