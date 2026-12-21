// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WorldLook.h"
#include "CaptureMask.h"
#include "GamePlayer.h"
#include "GlobalVars.h"
#include "Register.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/ObjectHook.h"
#include "graphicsMod/ObjectList.h"
#include "graphicsMod/ObjectShadow.h"
#include "graphicsMod/SpriteHook.h"
#include "graphicsMod/WallLight.h"
#include "graphicsMod/WaterReflection.h"
#include "graphicsMod/clouds/CloudShadow.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/PostChain.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/frame/Pass.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "gameTypes/RoadBuildState.h"
#include "gameData/MapConsts.h"
#include "gameData/WorldDescription.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <boost/filesystem.hpp>
#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <utility>

namespace graphicsMod::worldLook {
namespace reg = graphicsMod::reg;

namespace {
    struct State
    {
        std::optional<graphicsMod::PostChainDesc> desc;
        std::unique_ptr<graphicsMod::PostChain> chain;
        bool passesEnabled = true;
        std::string error;
        /// The mask pass of this frame drew the G-buffer for the object shadows: size of the world
        bool objectShadow = false;
        unsigned objectShadowSize[2] = {0, 0};
        /// Water reflections in this frame and the world position at the centre of the view
        bool waterReflection = false;
        PointF reflectionCenter;
        unsigned reflectionMapHeight = 0;
        /// Folder of the package and the mood wanted (setting); its moods (sub folders mood1..moodN) and the one shown
        /// are in the frame context
        std::string dir;
        unsigned wantedMood = 0;

        ~State()
        {
            // At exit the GL context is already gone: the driver frees the resources
            (void)chain.release();
        }
    };
    State& state()
    {
        static State s;
        return s;
    }
    /// What the features read of the look (shown, suppressed, drawing, mood)
    graphicsMod::frame::FrameContext& context() { return graphicsMod::frame::detail::edit(); }

    /// Chain for the current GL context, created on first use. nullptr if the driver lacks something.
    graphicsMod::PostChain* getChain()
    {
        State& s = state();
        if(s.chain || reg::isFailed(reg::Key::look) || !s.desc)
            return s.chain.get();
        // A new GL context gets a new chain (programs, textures and framebuffers belong to the old one)
        static const bool registered = [] {
            graphicsMod::glContext::addReleaser([](bool contextCurrent) noexcept {
                if(contextCurrent)
                    state().chain.reset();
                else
                    (void)state().chain.release();
            });
            return true;
        }();
        (void)registered;
        try
        {
            s.chain = std::make_unique<graphicsMod::PostChain>(*s.desc, graphicsMod::glContext::getProcLoader());
            LOG.write("World look '%1%': %2% shader passes ready\n") % s.desc->name % s.desc->passes.size();
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::look, e.what());
            s.error = e.what();
            LOG.write("World look '%1%' is not available, drawing the original: %2%\n") % s.desc->name % s.error;
        }
        return s.chain.get();
    }
    std::string moodDir(const std::string& dir, unsigned mood)
    {
        return mood == 0 ? dir : (boost::filesystem::path(dir) / ("mood" + std::to_string(mood))).string();
    }
    /// Mood of the package a setting look_mood shows
    unsigned getPackageMood(unsigned mood) { return mood == MOOD_GRASS_CLOSER ? MOOD_ORIGINAL : mood; }
    /// The grass of the greenland in the game data (meadows, steppe, savannah, mountain meadow); not its sand
    bool isGreenlandGrass(const std::string& terrain)
    {
        constexpr std::array<const char*, 7> grass = {"gl_meadow1",       "gl_meadow2", "gl_meadow3",
                                                      "gl_meadowFlowers", "gl_steppe",  "gl_savannah",
                                                      "gl_mountainMeadow"};
        return helpers::contains(grass, terrain);
    }
    /// Share of the move of the grass with MOOD_GRASS_CLOSER
    float getGrassColorMatch()
    {
        // The switch is in percent of the whole way
        constexpr float percentOfWay = 100.f;
        static const reg::Entry* const entry = reg::find("look_grass_match");
        return entry ? static_cast<float>(reg::value(reg::keyOf(*entry))) / percentOfWay : GRASS_COLOR_MATCH;
    }

    /// Where the world of view lies in a framebuffer of the given height (the projection of GameWorldView::Draw: the
    /// world pixel offset + size / 2 sits at the centre of the view, zoom times DPI scale screen pixels per world
    /// pixel)
    graphicsMod::cloudShadow::View getCloudView(const GameWorldView& view, unsigned height)
    {
        const PointF viewCenter = PointF(view.getPos()) + PointF(view.getSize()) / 2.f;
        const auto screenCenter = VIDEODRIVER.getGuiScale().viewToScreen<PointF>(viewCenter);
        const GameWorldBase& world = view.getWorld();
        graphicsMod::cloudShadow::View cloudView;
        cloudView.worldCenter = PointF(view.getOffset()) + PointF(view.getSize()) / 2.f;
        cloudView.screenCenter = PointF(screenCenter.x, static_cast<float>(height) - screenCenter.y);
        cloudView.screenPerWorld = view.getZoomFactor() * VIDEODRIVER.getDpiScale();
        cloudView.mapSize =
          PointF(static_cast<float>(world.getWidth() * TR_W), static_cast<float>(world.getHeight() * TR_H));
        return cloudView;
    }

    /// Show the mood wanted (or the highest the package has): load its description, the chain is set up on first use
    void applyMood()
    {
        State& s = state();
        if(!s.desc)
            return;
        const unsigned target = std::min(getPackageMood(s.wantedMood), context().numMoods);
        if(target == context().mood)
            return;
        try
        {
            graphicsMod::PostChainDesc desc = graphicsMod::PostChainDesc::load(moodDir(s.dir, target));
            s.chain.reset();
            s.desc = std::move(desc);
            // (another package: it may try again)
            reg::clearFailure(reg::Key::look);
            s.error.clear();
            context().mood = target;
            LOG.write("World look: mood %1% ('%2%')\n") % target % s.desc->name;
        } catch(const std::exception& e)
        {
            LOG.write("World look: cannot load mood %1% from %2%: %3%\n") % target % moodDir(s.dir, target) % e.what();
        }
    }
} // namespace

bool load(const std::string& dir)
{
    unload();
#ifdef RTTR_WORLD_LOOK
    try
    {
        State& s = state();
        s.desc = graphicsMod::PostChainDesc::load(dir);
        context().lookLoaded = true;
        context().lookOn = true;
        s.dir = dir;
        unsigned& numMoods = context().numMoods;
        while(boost::filesystem::exists(boost::filesystem::path(moodDir(dir, numMoods + 1)) / "look.json"))
            numMoods++;
        LOG.write("World look '%1%' loaded from %2%: %3% passes%4%\n") % s.desc->name % dir % s.desc->passes.size()
          % (s.desc->needsMask() ? ", uses the mask" : "");
        if(numMoods)
            LOG.write("World look: %1% mood(s) besides the package\n") % numMoods;
        applyMood();
        return true;
    } catch(const std::exception& e)
    {
        LOG.write("World look: cannot load %1%: %2%\n") % dir % e.what();
        return false;
    }
#else
    LOG.write("World look (--look %1%) is not available: this build was configured without RTTR_WORLD_LOOK\n") % dir;
    return false;
#endif
}

void unload()
{
    State& s = state();
    s.chain.reset();
    s.desc.reset();
    context().lookLoaded = context().lookOn = false;
    reg::clearFailure(reg::Key::look);
    s.error.clear();
    s.dir.clear();
    context().numMoods = context().mood = 0;
}

bool isLoaded()
{
    return state().desc.has_value();
}

void setShadersWithoutPackage(bool enabled)
{
    reg::set(reg::Key::shaders, enabled ? 1 : 0);
}

bool isShadersWithoutPackage()
{
    return (reg::value(reg::Key::shaders) != 0);
}

bool isAvailable()
{
    return context().isLookAvailable();
}

bool isShown()
{
    return context().isLookShown();
}

void setShown(bool shown)
{
    context().lookOn = shown;
}

void setHeldBack(bool heldBack)
{
    context().lookHeldBack = heldBack;
}

bool toggle()
{
    if(!isAvailable())
        return false;
    setShown(!isShown());
    const State& s = state();
    if(!s.desc)
    {
        LOG.write("World shaders (without look package) switched %1%\n") % (context().lookOn ? "on" : "off");
        return true;
    }
    // Set the shaders up now, so the state below (and a message in game) tells whether the look is available
    if(isShown())
        getChain();
    // Make a key press without visible effect traceable in the log
    if(reg::isFailed(reg::Key::look))
        LOG.write("World look '%1%' switched %2%, but it is not available, drawing the original: %3%\n") % s.desc->name
          % (context().lookOn ? "on" : "off") % s.error;
    else
        LOG.write("World look '%1%' switched %2%\n") % s.desc->name % (context().lookOn ? "on" : "off");
    return true;
}

void setPassesEnabled(bool enabled)
{
    state().passesEnabled = enabled;
}

void setMood(unsigned mood)
{
    state().wantedMood = mood;
    applyMood();
}

unsigned getMood()
{
    const unsigned mood = context().mood;
    return state().wantedMood == MOOD_GRASS_CLOSER && mood == MOOD_ORIGINAL ? MOOD_GRASS_CLOSER : mood;
}

float getGroundColorMatch(const std::string& terrain)
{
    return state().wantedMood == MOOD_GRASS_CLOSER && isGreenlandGrass(terrain) ? getGrassColorMatch() : 0.f;
}

unsigned getNumMoods()
{
    return context().numMoods;
}

bool arePassesEnabled()
{
    return state().passesEnabled;
}

Info getInfo()
{
    const State& s = state();
    Info info;
    if(!s.desc)
        return info;
    info.name = s.desc->name;
    info.package = true;
    info.numPasses = static_cast<unsigned>(s.desc->passes.size());
    info.needsMask = s.desc->needsMask();
    info.failed = reg::isFailed(reg::Key::look);
    info.error = s.error;
    info.mood = context().mood;
    info.numMoods = context().numMoods;
    if(s.chain)
    {
        info.gpuMs = s.chain->getLastGpuMs();
        info.variant = s.chain->getVariant();
        info.textureMB = s.chain->getTextureBytes() / (1024. * 1024.);
    }
    return info;
}

bool readMask(std::vector<uint8_t>& rgba, unsigned& width, unsigned& height)
{
    const State& s = state();
    const unsigned texture = s.chain ? s.chain->getMaskTexture() : 0u;
    if(!texture)
        return false;
    width = s.chain->getSize()[0];
    height = s.chain->getSize()[1];
    rgba.resize(static_cast<size_t>(width) * height * 4u);
    VIDEODRIVER.bindTexture(texture);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    VIDEODRIVER.bindTexture(0);
    return true;
}

DrawScope::DrawScope(GameWorldView& view) : view_(view), active_(false), prevViewer_(context().world.viewer)
{
    // The ground decoration of the terrain leaves out what the game shows on the ground in this view
    graphicsMod::frame::FrameContext& ctx = context();
    ctx.world.viewer = &view.getViewer();
    // The far zoom simplification follows the zoom of this view (FrameContext::farZoomKeep)
    ctx.world.zoom = view.getZoomFactor();
    graphicsMod::wallLight::setFarKeep(ctx.farZoomKeep(1));
    // The frame profiler reports the time per pass of the frame (graphicsMod::frame::getPasses)
    static const bool profileGroups = [] {
        graphicsMod::frame::setProfileGroups();
        graphicsMod::frameProfile::setQuit([] { GLOBALVARS.notdone = false; });
        return true;
    }();
    (void)profileGroups;
    // Parts of the mod that draw a bitmap themselves take its texture from the sprite hook (e.g. the rubble of a fire)
    ctx.spriteTexture = [](glArchivItem_BitmapBase& bmp) { return graphicsMod::spriteHook::getTexture(bmp); };
    State& s = state();
    // Without package there are no passes: the shaders of the world draw with the world (appliesToWorld)
    if(!isShown() || !s.desc || !s.passesEnabled || ctx.lookSuppressed || ctx.lookDrawing || captureMask::isActive())
        return;
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    graphicsMod::PostChain* chain = getChain();
    if(!chain || viewport[0] != 0 || viewport[1] != 0 || viewport[2] <= 0 || viewport[3] <= 0)
        return;
    // Uniform values per landscape (e.g. white balance), if the package has variants for it
    const GameWorldBase& world = view.getWorld();
    std::optional<graphicsMod::frameProfile::Scope> profileSetup;
    profileSetup.emplace(graphicsMod::frameProfile::LookSetup);
    chain->setVariant(world.getDescription().get(world.getLandscapeType()).name);
    // Wall light: needs the mask pass, also if the look itself does not read the mask
    const bool wallLight = graphicsMod::wallLight::isWanted();
    // The G-buffer is drawn in the mask pass too, also for the object shadows that read it
    const bool objectShadow = graphicsMod::objectShadow::isWanted();
    // Water reflections only where the zoom shows them: far out neither the pass nor the figures in the G-buffer
    const float screenPerWorld = view.getZoomFactor() * VIDEODRIVER.getDpiScale();
    const bool waterReflection = graphicsMod::waterReflection::beginFrame(screenPerWorld);
    const bool gbuffer = graphicsMod::gbuffer::isWanted() || objectShadow || waterReflection;
    s.objectShadow = false;
    s.waterReflection = false;
    chain->setMaskWanted(wallLight || gbuffer);
    chain->setSourceFilter(nullptr);
    try
    {
        chain->begin(static_cast<unsigned>(viewport[2]), static_cast<unsigned>(viewport[3]));
    } catch(const std::exception& e)
    {
        reg::fail(reg::Key::look, e.what());
        s.error = e.what();
        s.chain.reset();
        LOG.write("World look is not available, drawing the original: %1%\n") % s.error;
        return;
    }
    profileSetup.reset();
    if(chain->hasMask())
    {
        // Mask pass after the image (finish): the image records its objects for it (graphicsMod::objectList)
        Mask mask{wallLight,
                  gbuffer,
                  objectShadow,
                  waterReflection,
                  screenPerWorld,
                  static_cast<unsigned>(viewport[2]),
                  static_cast<unsigned>(viewport[3]),
                  {},
                  {}};
        glGetFloatv(GL_PROJECTION_MATRIX, mask.projection.data());
        glGetFloatv(GL_MODELVIEW_MATRIX, mask.modelview.data());
        mask_ = mask;
        graphicsMod::objectList::request();
    }
    ctx.lookDrawing = true;
    active_ = true;
}

void DrawScope::drawMask(const Mask& mask)
{
    graphicsMod::frame::FrameContext& ctx = context();
    State& s = state();
    graphicsMod::PostChain* chain = s.chain.get();
    GameWorldView& view = view_;
    const GameWorldBase& world = view.getWorld();
    // The world is drawn again from the matrices of the frame (GameWorldView::Draw has moved them for the image)
    std::array<float, 16> projection{}, modelview{};
    glGetFloatv(GL_PROJECTION_MATRIX, projection.data());
    glGetFloatv(GL_MODELVIEW_MATRIX, modelview.data());
    GLint scissor[4];
    glGetIntegerv(GL_SCISSOR_BOX, scissor);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(mask.projection.data());
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(mask.modelview.data());
    const auto restore = [&]() {
        glScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(projection.data());
        glMatrixMode(GL_MODELVIEW);
        glLoadMatrixf(modelview.data());
    };
    try
    {
        // Mask pass: the world a second time with flat ids (layers, player colors, shadows) into the mask
        // (the G-buffer from the same pass, see graphicsMod::gbuffer::MaskScope)
        std::optional<graphicsMod::gbuffer::MaskScope> gbufferScope;
        {
            const graphicsMod::frameProfile::Scope profileClear(graphicsMod::frameProfile::MaskClear);
            if(mask.gbuffer)
            {
                // Set by the terrain hook in this pass if only some figures can mirror in water
                ctx.world.reflectingNodes = nullptr;
                try
                {
                    // The water reflections stay in the view: a margin only for the object shadows (and to
                    // look at the G-buffer)
                    gbufferScope.emplace(mask.width, mask.height, mask.screenPerWorld, chain->getMaskTexture(),
                                         mask.waterReflection, graphicsMod::gbuffer::isWanted() || mask.objectShadow);
                } catch(const std::exception&)
                {}
            }
            chain->bindMask();
        }
        std::vector<unsigned> playerColors;
        for(unsigned i = 0; i < world.getNumPlayers(); i++)
            playerColors.push_back(world.getPlayer(i).isUsed() ? world.getPlayer(i).color : 0u);
        RoadBuildState road;
        road.mode = RoadBuildMode::Disabled;
        const bool recordLight = mask.wallLight && graphicsMod::wallLight::beginMask();
        {
            const MaskScope maskScope(std::move(playerColors));
            const graphicsMod::frameProfile::Scope profileMask(graphicsMod::frameProfile::MaskPass);
            view.draw(road, MapPoint::invalid(), false);
            // G-buffer: the strips left of and above the view (only into the G-buffer, the mask is complete)
            if(gbufferScope)
            {
                gbufferScope->drawMargin([&view]() { graphicsMod::objectHook::drawGBufferMargin(view); });
                s.objectShadow = mask.objectShadow;
                s.waterReflection = mask.waterReflection;
                s.reflectionCenter = PointF(view.getOffset()) + PointF(view.getSize()) / 2.f;
                s.reflectionMapHeight = world.getHeight();
                s.objectShadowSize[0] = mask.width;
                s.objectShadowSize[1] = mask.height;
            }
        }
        ctx.world.reflectingNodes = nullptr;
        if(recordLight)
        {
            graphicsMod::wallLight::endMask();
            const unsigned width = mask.width, height = mask.height;
            chain->setSourceFilter([width, height](unsigned image, unsigned maskTexture) {
                graphicsMod::wallLight::filterImage(image, maskTexture, width, height);
            });
        }
        chain->endMask();
    } catch(const std::exception& e)
    {
        ctx.world.reflectingNodes = nullptr;
        if(graphicsMod::wallLight::isRecording())
            graphicsMod::wallLight::endMask();
        reg::fail(reg::Key::look, e.what());
        s.error = e.what();
        s.chain.reset();
        s.objectShadow = false;
        s.waterReflection = false;
        LOG.write("World look is not available, drawing the original: %1%\n") % s.error;
    }
    restore();
}

DrawScope::~DrawScope()
{
    finish();
    context().world.viewer = prevViewer_;
    context().world.zoom = 1.f;
}

void DrawScope::finish()
{
    if(!active_)
        return;
    active_ = false;
    State& s = state();
    if(mask_)
    {
        const Mask mask = *mask_;
        mask_.reset();
        drawMask(mask);
    }
    context().lookDrawing = false;
    if(s.chain)
    {
        // Shadows of the objects on each other: onto the world before the passes of the look
        if(s.objectShadow)
        {
            s.objectShadow = false;
            const graphicsMod::frameProfile::Scope profileObjectShadow(graphicsMod::frameProfile::ObjectShadow);
            graphicsMod::objectShadow::apply(s.chain->getMaskTexture(), s.objectShadowSize[0], s.objectShadowSize[1]);
        }
        // Shadows of the clouds over the whole world, with its objects and their shadows
        if(graphicsMod::cloudShadow::isWanted())
        {
            const graphicsMod::frameProfile::Scope profileClouds(graphicsMod::frameProfile::ObjectShadow);
            const auto size = s.chain->getSize();
            graphicsMod::cloudShadow::apply(getCloudView(view_, size[1]), size[0], size[1]);
        }
        // Reflections of the shore in the water (after the object shadows, they are part of what is mirrored)
        if(s.waterReflection)
        {
            s.waterReflection = false;
            const graphicsMod::frameProfile::Scope profileReflection(graphicsMod::frameProfile::WaterReflection);
            graphicsMod::waterReflection::apply(s.chain->getMaskTexture(), s.objectShadowSize[0], s.objectShadowSize[1],
                                                s.reflectionCenter, s.reflectionMapHeight);
        }
        s.chain->finish();
        // The chain leaves texture 0 bound on unit 0: keep the texture cache of the video driver in sync
        VIDEODRIVER.bindTexture(0);
    }
}

bool appliesToWorld()
{
    return context().isLookActive();
}

bool isMaskPass()
{
    return context().isMaskPass();
}

bool isImageBeforeMaskPass()
{
    return context().isImageBeforeMaskPass();
}

MaskScope::MaskScope(std::vector<unsigned> playerColors)
{
    captureMask::begin(std::move(playerColors));
    context().maskActive = true;
}

MaskScope::~MaskScope()
{
    captureMask::end();
    context().maskActive = false;
}

Suppress::Suppress()
{
    context().lookSuppressed++;
}

Suppress::~Suppress()
{
    context().lookSuppressed--;
}

} // namespace graphicsMod::worldLook
