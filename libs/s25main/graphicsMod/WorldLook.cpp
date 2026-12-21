// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WorldLook.h"
#include "CaptureMask.h"
#include "GamePlayer.h"
#include "GlobalVars.h"
#include "Register.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/CastShadow.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/ObjectHook.h"
#include "graphicsMod/ObjectList.h"
#include "graphicsMod/ObjectShadow.h"
#include "graphicsMod/SpriteHook.h"
#include "graphicsMod/WallLight.h"
#include "graphicsMod/WaterReflection.h"
#include "graphicsMod/apron/GroundApron.h"
#include "graphicsMod/clouds/CloudShadow.h"
#include "graphicsMod/colourbalance/ColourBalance.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/PostChain.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/frame/Pass.h"
#include "graphicsMod/lavaglow/LavaGlow.h"
#include "graphicsMod/maplook/MapLook.h"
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
        /// The passes of the light after the objects, with their GL objects
        graphicsMod::objectShadow::Pass objectShadowPass;
        graphicsMod::cloudShadow::Pass cloudShadowPass;
        graphicsMod::colourBalance::Pass colourBalancePass;
        /// Water reflections in this frame and the world position at the centre of the view
        bool waterReflection = false;
        PointF reflectionCenter;
        unsigned reflectionMapHeight = 0;
        /// Share of their strength the passes after the mask pass keep in the far view of this frame
        float farKeep = 1.f;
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
    /// A new GL context gets a new chain and new passes (programs, textures and framebuffers belong to the old one)
    void releaseGl(bool contextCurrent) noexcept
    {
        State& s = state();
        if(contextCurrent)
            s.chain.reset();
        else
            (void)s.chain.release(); // NOLINT(bugprone-unused-return-value): its context is gone, only forget it
        s.objectShadowPass.release();
        s.cloudShadowPass.release();
        s.colourBalancePass.release();
    }
    /// What the features read of the look (shown, suppressed, drawing, mood)
    graphicsMod::frame::FrameContext& context() { return graphicsMod::frame::detail::edit(); }

    /// Chain for the current GL context, created on first use. nullptr if the driver lacks something.
    graphicsMod::PostChain* getChain()
    {
        State& s = state();
        if(s.chain || reg::isFailed(reg::Key::look) || !s.desc)
            return s.chain.get();
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseGl), true);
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
        return static_cast<float>(reg::value(reg::Key::look_grass_match)) / percentOfWay;
    }

    /// Where the world of view lies in a framebuffer of the given height (the projection of GameWorldView::Draw: the
    /// world pixel offset + size / 2 sits at the centre of the view, zoom times DPI scale screen pixels per world
    /// pixel)
    graphicsMod::frame::WorldOnScreen getWorldOnScreen(const GameWorldView& view, unsigned height)
    {
        const PointF viewCenter = PointF(view.getPos()) + PointF(view.getSize()) / 2.f;
        const auto screenCenter = VIDEODRIVER.getGuiScale().viewToScreen<PointF>(viewCenter);
        const GameWorldBase& world = view.getWorld();
        graphicsMod::frame::WorldOnScreen onScreen;
        onScreen.worldCenter = PointF(view.getOffset()) + PointF(view.getSize()) / 2.f;
        onScreen.screenCenter = PointF(screenCenter.x, static_cast<float>(height) - screenCenter.y);
        onScreen.screenPerWorld = view.getZoomFactor() * VIDEODRIVER.getDpiScale();
        onScreen.mapSize =
          PointF(static_cast<float>(world.getWidth() * TR_W), static_cast<float>(world.getHeight() * TR_H));
        return onScreen;
    }

    /// Side of the dither pattern of the far view in the mask (the pattern of glPolygonStipple)
    constexpr unsigned DITHER_SIDE = 32;
    /// Rank of the pixel (x, y) of the ordered dither (Bayer matrix) of side DITHER_SIDE: every aligned square block
    /// of a power of two holds ranks spread evenly over [0, DITHER_SIDE^2), so the share of the pixels below a rank is
    /// the same in each block the passes of the look average over
    unsigned getDitherRank(const unsigned x, const unsigned y)
    {
        unsigned rank = 0;
        for(unsigned bit = 1; bit < DITHER_SIDE; bit <<= 1)
            rank = (rank << 2) | (((x & bit) ^ (y & bit)) != 0 ? 2u : 0u) | ((y & bit) != 0 ? 1u : 0u);
        return rank;
    }

    /// Mask value of the ground without anything on it (red = layer, green = player, blue = shadow strength)
    constexpr std::array<GLfloat, 4> NEUTRAL_MASK = {static_cast<float>(captureMask::Layer::Terrain) / 255.f, 0.f, 0.f,
                                                     1.f};

    /// Channels of the mask drawNeutralMask sets
    enum class MaskChannels
    {
        All,
        Colour, ///< layer, player and shadow strength (red, green, blue)
        Alpha   ///< what the wall light reads (graphicsMod::wallLight::filterImage)
    };

    /// Far view: from now on polygons are drawn into the share of the pixels of the dither only (glPolygonStipple)
    void setDitherStipple(const float share)
    {
        constexpr unsigned numRanks = DITHER_SIDE * DITHER_SIDE;
        const auto threshold = static_cast<unsigned>(share * static_cast<float>(numRanks));
        // glPolygonStipple: DITHER_SIDE rows from the bottom, each the bits of its pixels from the left, the first
        // pixel in the highest bit of the first byte
        std::array<GLubyte, numRanks / 8> pattern{};
        for(unsigned y = 0; y < DITHER_SIDE; y++)
        {
            for(unsigned x = 0; x < DITHER_SIDE; x++)
            {
                if(getDitherRank(x, y) < threshold)
                    pattern[((y * DITHER_SIDE) + x) / 8] |= static_cast<GLubyte>(0x80u >> (x % 8));
            }
        }
        glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_LSB_FIRST, GL_FALSE);
        glEnable(GL_POLYGON_STIPPLE);
        glPolygonStipple(pattern.data());
        glPopClientAttrib();
    }

    /// Far view: the share of the pixels of the mask bound now (width x height at the origin) becomes neutral ground in
    /// the channels given, evenly spread by an ordered dither. The passes of the look read the mask in blocks, so its
    /// features fade evenly.
    void drawNeutralMask(const float share, const unsigned width, const unsigned height, const MaskChannels channels)
    {
        const GLboolean colour = channels != MaskChannels::Alpha ? GL_TRUE : GL_FALSE;
        const GLboolean alpha = channels != MaskChannels::Colour ? GL_TRUE : GL_FALSE;
        if(share >= 1.f)
        {
            glPushAttrib(GL_COLOR_BUFFER_BIT | GL_SCISSOR_BIT);
            glDisable(GL_SCISSOR_TEST);
            glColorMask(colour, colour, colour, alpha);
            glClearColor(NEUTRAL_MASK[0], NEUTRAL_MASK[1], NEUTRAL_MASK[2], NEUTRAL_MASK[3]);
            glClear(GL_COLOR_BUFFER_BIT);
            glPopAttrib();
            return;
        }
        glPushAttrib(GL_ENABLE_BIT | GL_POLYGON_STIPPLE_BIT | GL_CURRENT_BIT | GL_COLOR_BUFFER_BIT | GL_VIEWPORT_BIT
                     | GL_PIXEL_MODE_BIT);
        glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_SCISSOR_TEST);
        setDitherStipple(share);
        glColorMask(colour, colour, colour, alpha);
        glColor4fv(NEUTRAL_MASK.data());
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
        glBegin(GL_QUADS);
        glVertex2f(-1.f, -1.f);
        glVertex2f(1.f, -1.f);
        glVertex2f(1.f, 1.f);
        glVertex2f(-1.f, 1.f);
        glEnd();
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopAttrib();
    }

    /// While it lives, the world is drawn with the matrices given (those of a frame before GameWorldView::Draw moves
    /// them); the matrices and the scissor box before are restored at the end
    class FrameMatrices
    {
    public:
        FrameMatrices(const std::array<float, 16>& projection, const std::array<float, 16>& modelview)
        {
            glGetFloatv(GL_PROJECTION_MATRIX, projection_.data());
            glGetFloatv(GL_MODELVIEW_MATRIX, modelview_.data());
            glGetIntegerv(GL_SCISSOR_BOX, scissor_.data());
            glMatrixMode(GL_PROJECTION);
            glLoadMatrixf(projection.data());
            glMatrixMode(GL_MODELVIEW);
            glLoadMatrixf(modelview.data());
        }
        ~FrameMatrices()
        {
            glScissor(scissor_[0], scissor_[1], scissor_[2], scissor_[3]);
            glMatrixMode(GL_PROJECTION);
            glLoadMatrixf(projection_.data());
            glMatrixMode(GL_MODELVIEW);
            glLoadMatrixf(modelview_.data());
        }
        FrameMatrices(const FrameMatrices&) = delete;
        FrameMatrices& operator=(const FrameMatrices&) = delete;

    private:
        std::array<float, 16> projection_{}, modelview_{};
        std::array<GLint, 4> scissor_{};
    };

    /// Colours of the players of the world for the mask (0 for a slot not used)
    std::vector<unsigned> getPlayerColors(const GameWorldBase& world)
    {
        std::vector<unsigned> playerColors;
        playerColors.reserve(world.getNumPlayers());
        for(unsigned i = 0; i < world.getNumPlayers(); i++)
            playerColors.push_back(world.getPlayer(i).isUsed() ? world.getPlayer(i).color : 0u);
        return playerColors;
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

void setNeeded(bool (*isThere)())
{
    context().isLookNeedThere = isThere;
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

hdGround::GrassMix getGrassMix(const std::string& terrain)
{
    constexpr std::array<const char*, 2> grassOnSand = {"gl_steppe", "gl_savannah"};
    if(helpers::contains(grassOnSand, terrain))
        return hdGround::GrassMix::OnSand;
    return terrain == "gl_meadowFlowers" ? hdGround::GrassMix::WithFlowers : hdGround::GrassMix::None;
}

unsigned getNumMoods()
{
    return context().numMoods;
}

bool arePassesEnabled()
{
    return state().passesEnabled;
}

const graphicsMod::objectShadow::Pass& getObjectShadow()
{
    return state().objectShadowPass;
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

DrawScope::DrawScope(GameWorldView& view)
    : view_(view), active_(false), prevViewer_(context().world.viewer), prevZoom_(context().world.zoom),
      prevScreenArea_(context().world.screenArea), prevScreenPerView_(context().world.screenPerView)
{
    // The shaders follow the sun of the settings before anything of the world is drawn
    graphicsMod::frame::detail::followSun();
    // The ground decoration of the terrain leaves out what the game shows on the ground in this view
    graphicsMod::frame::FrameContext& ctx = context();
    ctx.world.viewer = &view.getViewer();
    // The far zoom simplification follows the zoom of this view (FrameContext::farZoomKeep), the far view also its
    // size on the screen (FrameContext::farViewShare)
    ctx.world.zoom = view.getZoomFactor();
    const auto viewOnScreen = VIDEODRIVER.getGuiScale().viewToScreen<PointF>(view.getSize());
    ctx.world.screenArea = viewOnScreen.x * viewOnScreen.y;
    ctx.world.screenPerView = VIDEODRIVER.getDpiScale();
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
    // Far view: its share of the mask is neutral, at full share the world is not drawn a second time and nothing that
    // needs the mask pass is drawn (all of it has faded out by then)
    const float farShare = ctx.farViewShare();
    const bool farFull = farShare >= 1.f;
    // Wall light: needs the mask pass, also if the look itself does not read the mask
    const bool wallLight = !farFull && graphicsMod::wallLight::isWanted();
    // The G-buffer is drawn in the mask pass too, also for the object shadows and the ground apron that read it
    const bool objectShadow =
      !farFull && (graphicsMod::objectShadow::isWanted() || graphicsMod::groundApron::isWanted());
    // Water reflections only where the zoom shows them: far out neither the pass nor the figures in the G-buffer
    const float screenPerWorld = view.getZoomFactor() * VIDEODRIVER.getDpiScale();
    const bool waterReflection = !farFull && graphicsMod::waterReflection::beginFrame(ctx, screenPerWorld);
    const bool gbuffer = !farFull && (graphicsMod::gbuffer::isWanted() || objectShadow || waterReflection);
    // Below the stages of the map the world keeps its colours far out: its neutral ground keeps the layers of the
    // terrain, so the passes treat water and ways as near
    const bool groundLayers = graphicsMod::mapLook::keepsGroundLayers(ctx);
    s.objectShadow = false;
    s.waterReflection = false;
    // (kept as it was while the far view is full: changing it recreates the textures of the chain)
    if(!farFull)
        chain->setMaskWanted(wallLight || gbuffer || graphicsMod::colourBalance::isWanted());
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
                  farShare,
                  groundLayers,
                  static_cast<unsigned>(viewport[2]),
                  static_cast<unsigned>(viewport[3]),
                  {},
                  {}};
        glGetFloatv(GL_PROJECTION_MATRIX, mask.projection.data());
        glGetFloatv(GL_MODELVIEW_MATRIX, mask.modelview.data());
        mask_ = mask;
        if(!farFull)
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
    if(mask.farShare >= 1.f)
    {
        // Far view in full: the mask is neutral ground, the objects of the world are not drawn again (those of the
        // image keep their layers)
        const graphicsMod::frameProfile::Scope profileClear(graphicsMod::frameProfile::MaskClear);
        chain->bindMask();
        drawNeutralMask(mask.farShare, mask.width, mask.height, MaskChannels::All);
        if(mask.groundLayers)
            drawGroundMask(mask);
        graphicsMod::mapLook::drawObjectLayers();
        chain->endMask();
        return;
    }
    // The world is drawn again from the matrices of the frame (GameWorldView::Draw has moved them for the image)
    const FrameMatrices matrices(mask.projection, mask.modelview);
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
        RoadBuildState road;
        road.mode = RoadBuildMode::Disabled;
        const bool recordLight = mask.wallLight && graphicsMod::wallLight::beginMask();
        {
            const MaskScope maskScope(getPlayerColors(world));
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
                s.farKeep = 1.f - mask.farShare;
            }
        }
        ctx.world.reflectingNodes = nullptr;
        if(recordLight)
            graphicsMod::wallLight::endMask();
        // Filter of the image before the passes: the wall light, then (after everything else that reads the mask
        // per pixel) the share of the far view as neutral ground of the mask the passes read. With the layers of the
        // terrain the colour channels of that share are drawn before the filter (finish), the filter sets the alpha.
        const bool farDither = mask.farShare > 0.f;
        if(farDither && mask.groundLayers)
            ditheredGround_ = mask;
        if(recordLight || farDither)
        {
            const unsigned width = mask.width, height = mask.height;
            const float farShare = mask.farShare;
            const MaskChannels channels = mask.groundLayers ? MaskChannels::Alpha : MaskChannels::All;
            chain->setSourceFilter([recordLight, farDither, farShare, width, height, channels](unsigned image,
                                                                                               unsigned maskTexture) {
                if(recordLight)
                    graphicsMod::wallLight::filterImage(image, maskTexture,
                                                        graphicsMod::objectHook::getCastShadows().getReceivedTexture(),
                                                        width, height);
                graphicsMod::PostChain* const filtered = state().chain.get();
                if(farDither && filtered)
                {
                    filtered->continueMask();
                    drawNeutralMask(farShare, width, height, channels);
                    graphicsMod::mapLook::drawObjectLayers();
                    filtered->endMask();
                }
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
        ditheredGround_.reset();
        LOG.write("World look is not available, drawing the original: %1%\n") % s.error;
    }
}

void DrawScope::drawGroundMask(const Mask& mask)
{
    // The ground of the world again, without its objects, from the matrices of the frame into the mask bound now;
    // below full share only into the pixels of the dither of the far view
    const FrameMatrices matrices(mask.projection, mask.modelview);
    glPushAttrib(GL_ENABLE_BIT | GL_POLYGON_STIPPLE_BIT | GL_VIEWPORT_BIT);
    glViewport(0, 0, static_cast<GLsizei>(mask.width), static_cast<GLsizei>(mask.height));
    if(mask.farShare < 1.f)
        setDitherStipple(mask.farShare);
    RoadBuildState road;
    road.mode = RoadBuildMode::Disabled;
    {
        const MaskScope maskScope(getPlayerColors(view_.getWorld()), MaskContent::GroundOnly);
        const graphicsMod::frameProfile::Scope profileMask(graphicsMod::frameProfile::MaskPass);
        view_.draw(road, MapPoint::invalid(), false);
    }
    glPopAttrib();
}

DrawScope::~DrawScope()
{
    // Left by an exception: neither the mask pass (it draws the world again) nor the passes over what was drawn
    if(unwind_.isUnwinding())
        abandon();
    else
        finish();
    // (the mask pass draws the world again in a scope of its own: the view of this scope stays for what follows it)
    graphicsMod::frame::World& world = context().world;
    world.viewer = prevViewer_;
    world.zoom = prevZoom_;
    world.screenArea = prevScreenArea_;
    world.screenPerView = prevScreenPerView_;
}

void DrawScope::abandon()
{
    if(!active_)
        return;
    active_ = false;
    mask_.reset();
    context().lookDrawing = false;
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
        // Calm ground at the foot of the buildings, then the shadows of the objects on each other on it: onto the world
        // before the passes of the look
        if(s.objectShadow)
        {
            s.objectShadow = false;
            {
                const graphicsMod::frameProfile::Scope profileApron(graphicsMod::frameProfile::GroundApron);
                graphicsMod::groundApron::apply(s.chain->getMaskTexture(), s.objectShadowSize[0], s.objectShadowSize[1],
                                                s.farKeep);
            }
            const graphicsMod::frameProfile::Scope profileObjectShadow(graphicsMod::frameProfile::ObjectShadow);
            s.objectShadowPass.apply(s.chain->getMaskTexture(), s.objectShadowSize[0], s.objectShadowSize[1],
                                     s.farKeep);
        }
        // Shadows of the clouds over the whole world, with its objects and their shadows
        if(graphicsMod::cloudShadow::isWanted())
        {
            const graphicsMod::frameProfile::Scope profileClouds(graphicsMod::frameProfile::CloudShadow);
            const auto size = s.chain->getSize();
            s.cloudShadowPass.apply(getWorldOnScreen(view_, size[1]), size[0], size[1]);
        }
        // Reflections of the shore in the water (after the object shadows, they are part of what is mirrored)
        if(s.waterReflection)
        {
            s.waterReflection = false;
            const graphicsMod::frameProfile::Scope profileReflection(graphicsMod::frameProfile::WaterReflection);
            graphicsMod::waterReflection::apply(s.chain->getMaskTexture(), s.objectShadowSize[0], s.objectShadowSize[1],
                                                s.reflectionCenter, s.reflectionMapHeight, s.farKeep);
        }
        // The share of the far view as neutral ground with the layers of the terrain (after everything above has read
        // the mask of the world, before the filter of the chain sets the alpha the wall light reads)
        if(ditheredGround_)
        {
            const Mask mask = *ditheredGround_;
            ditheredGround_.reset();
            s.chain->continueMask();
            drawNeutralMask(mask.farShare, mask.width, mask.height, MaskChannels::Colour);
            // (the passes above bind their textures past the texture cache of the video driver the world draws with)
            glBindTexture(GL_TEXTURE_2D, 0);
            VIDEODRIVER.bindTexture(0);
            // (a mask pass of the look like the one in drawMask)
            context().lookDrawing = true;
            drawGroundMask(mask);
            context().lookDrawing = false;
            s.chain->endMask();
        }
        s.chain->finish();
        // Glow of the lava on its surroundings (before the colour balance: it is a light, not a material)
        if(graphicsMod::lavaGlow::isWanted())
        {
            const graphicsMod::frameProfile::Scope profileLavaGlow(graphicsMod::frameProfile::LavaGlow);
            const auto size = s.chain->getSize();
            graphicsMod::lavaGlow::apply(getWorldOnScreen(view_, size[1]), size[0], size[1]);
        }
        // Colour balance of the classes of the world, after the passes of the look
        if(graphicsMod::colourBalance::isWanted() && s.chain->hasMask())
        {
            const graphicsMod::frameProfile::Scope profileBalance(graphicsMod::frameProfile::ColourBalance);
            const auto size = s.chain->getSize();
            s.colourBalancePass.apply(s.chain->getMaskTexture(), size[0], size[1]);
        }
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

MaskScope::MaskScope(std::vector<unsigned> playerColors, const MaskContent content)
{
    captureMask::begin(std::move(playerColors));
    context().maskActive = true;
    context().maskGroundOnly = content == MaskContent::GroundOnly;
}

MaskScope::~MaskScope()
{
    captureMask::end();
    context().maskActive = false;
    context().maskGroundOnly = false;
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
