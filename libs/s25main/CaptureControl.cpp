// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureControl.h"
#include "CaptureChronicle.h"
#include "CaptureMask.h"
#include "GamePlayer.h"
#include "GlobalVars.h"
#include "Loader.h"
#include "RttrForeachPt.h"
#include "Settings.h"
#include "WindowManager.h"
#include "desktops/dskGameInterface.h"
#include "drivers/VideoDriverWrapper.h"
#include "enum_cast.hpp"
#include "graphicsMod/CastShadow.h"
#include "graphicsMod/EffectBatch.h"
#include "graphicsMod/Fire.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/GroundDecoration.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/LavaSurface.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/ObjectHook.h"
#include "graphicsMod/ObjectList.h"
#include "graphicsMod/ObjectShadow.h"
#include "graphicsMod/RiverFlow.h"
#include "graphicsMod/ShipWake.h"
#include "graphicsMod/Smoke.h"
#include "graphicsMod/SoftRoads.h"
#include "graphicsMod/TallGrass.h"
#include "graphicsMod/TerrainLavaGround.h"
#include "graphicsMod/TerrainMountainMeadow.h"
#include "graphicsMod/TerrainShadow.h"
#include "graphicsMod/TerrainSnow.h"
#include "graphicsMod/TerrainSurface.h"
#include "graphicsMod/WallLight.h"
#include "graphicsMod/WaterFish.h"
#include "graphicsMod/WaterReflection.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/WorldLook.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/course/CourseSession.h"
#include "graphicsMod/frame/FrameContext.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "network/GameClient.h"
#include "texturePacks/ObjectOverride.h"
#include "texturePacks/TexturePacks.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "nodeObjs/noFighting.h"
#include "gameTypes/RoadBuildState.h"
#include "gameData/GuiConsts.h"
#include "gameData/NationConsts.h"
#include "gameData/WorldDescription.h"
#include "s25util/Log.h"
#include <boost/json.hpp>
// Header-only Boost.JSON: compiled into this translation unit only
#include <glad/glad.h>
#include <boost/json/src.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <zlib.h>
#ifndef _WIN32
#    include <cerrno>
#    include <cstring>
#    include <fcntl.h>
#    include <poll.h>
#    include <sys/socket.h>
#    include <sys/un.h>
#    include <unistd.h>
#endif

namespace json = boost::json;

namespace capture {
namespace {
    /// GetTickCount in capture mode: fixed base plus game time. The base lies above any real tick count at game
    /// start, so the time source only jumps forward when the game starts.
    constexpr unsigned TICK_BASE = 1u << 30;

    // The implicit assignment copies boost::json values, which may throw bad_alloc; that is an acceptable abort here
    struct Pending // NOLINT(bugprone-exception-escape)
    {
        enum class Kind
        {
            Step,
            Frame,
            World
        } kind;
        json::object response;
        unsigned targetGF = 0;
        /// Step: draw only the frame of the target GF, not the ones in between (fast forward)
        bool drawSteps = true;
        std::string path;
        /// World: size of the image
        Extent size;
        /// World: path of the mask image, empty for none
        std::string maskPath;
        /// World: apply the world look (--look) to the image (not to the mask)
        bool look = false;
        /// Frame: path of the G-buffer image (graphicsMod::gbuffer) and of the mask of the world look, empty for none
        std::string gbufferPath;
        std::string lookMaskPath;
    };

    struct Server
    {
        std::string socketPath;
        int listenFd = -1;
        int clientFd = -1;
        std::string inBuffer;
        std::optional<Pending> pending;
        /// Fog of war off: everything visible for the local player (display only, game logic unchanged)
        bool allVisible = false;
    };

    std::unique_ptr<Server> server;

    struct CommandError : std::runtime_error
    {
        using std::runtime_error::runtime_error;
    };

    const char* stateName(ClientState state)
    {
        switch(state)
        {
            case ClientState::Stopped: return "stopped";
            case ClientState::Connect: return "connect";
            case ClientState::Config: return "config";
            case ClientState::Loading: return "loading";
            case ClientState::Loaded: return "loaded";
            case ClientState::Game: return "game";
        }
        return "unknown";
    }

    /// World view of the running game or nullptr (menu, lobby, loading screen)
    GameWorldView* getView()
    {
        if(GAMECLIENT.getState() != ClientState::Game)
            return nullptr;
        auto* desktop = dynamic_cast<dskGameInterface*>(WINDOWMANAGER.getCurrentDesktop());
        return desktop ? &desktop->getWorldView() : nullptr;
    }

    GameWorldView& requireView()
    {
        GameWorldView* view = getView();
        if(!view)
            throw CommandError(std::string("no running game (state: ") + stateName(GAMECLIENT.getState()) + ")");
        return *view;
    }

    /// Input of the frame profiler as the driver sends it, points in the space of the GUI
    void applyProfilerInput(const graphicsMod::frameProfile::InputWish& input)
    {
        using Kind = graphicsMod::frameProfile::InputWish::Kind;
        MouseCoords mc(VIDEODRIVER.getGuiScale().screenToView(Position(input.x, input.y)));
        switch(input.kind)
        {
            case Kind::Move:
                // The world view takes the point under the mouse of the driver when it draws (the point of a click)
                VIDEODRIVER.setMouseWarping(true);
                VIDEODRIVER.setMousePos(mc.pos);
                VIDEODRIVER.setMouseWarping(SETTINGS.global.smartCursor);
                WINDOWMANAGER.msgMouseMove(mc);
                break;
            case Kind::Click:
                mc.ldown = true;
                WINDOWMANAGER.msgLeftDown(mc);
                mc.ldown = false;
                WINDOWMANAGER.msgLeftUp(mc);
                break;
            case Kind::Escape: WINDOWMANAGER.msgKeyDown(KeyEvent(KeyType::Escape)); break;
            case Kind::Key: WINDOWMANAGER.msgKeyDown(KeyEvent(input.key)); break;
        }
    }

    /// The frame profiler holds the zoom level, scrolls the world view and presses the all key of the mod for its
    /// measurement, also without the control socket (nothing without its environment, graphicsMod::devConfig)
    void applyProfilerCamera()
    {
        namespace frameProfile = graphicsMod::frameProfile;
        GameWorldView* view = getView();
        if(!view)
            return;
        if(const auto wish = frameProfile::getZoomWish())
        {
            const float wanted = ZOOM_FACTORS[wish->level];
            if(view->getCurrentTargetZoomFactor() != wanted) //-V550
                view->setZoomFactor(wanted, wish->smooth);
        }
        if(const auto pan = frameProfile::getPanWish(view->getEffectiveZoomFactor()))
            view->moveBy(DrawPoint(pan->dx, pan->dy));
        if(frameProfile::takeAllKeyWish())
            WINDOWMANAGER.msgKeyDown(KeyEvent(SETTINGS.getGraphicsMod().allKey));
        if(const auto offset = frameProfile::takeCameraWish())
            view->moveTo(DrawPoint(offset->first, offset->second));
        if(const auto input = frameProfile::takeInputWish())
            applyProfilerInput(*input);
    }

    json::array toArray(int x, int y) { return json::array{x, y}; }

    int getInt(const json::object& req, const char* key, std::optional<int> defaultValue = std::nullopt)
    {
        const json::value* val = req.if_contains(key);
        if(!val)
        {
            if(!defaultValue)
                throw CommandError(std::string("missing parameter '") + key + "'");
            return *defaultValue;
        }
        if(!val->is_number())
            throw CommandError(std::string("parameter '") + key + "' must be a number");
        return val->to_number<int>();
    }

    /// Two numbers [x, y]
    std::optional<std::pair<int, int>> getPair(const json::object& req, const char* key)
    {
        const json::value* val = req.if_contains(key);
        if(!val)
            return std::nullopt;
        const json::array* arr = val->if_array();
        if(!arr || arr->size() != 2 || !(*arr)[0].is_number() || !(*arr)[1].is_number())
            throw CommandError(std::string("parameter '") + key + "' must be [x, y]");
        return std::make_pair((*arr)[0].to_number<int>(), (*arr)[1].to_number<int>());
    }

    void addGameInfo(json::object& res, const GameWorldView& view)
    {
        res["gf"] = GAMECLIENT.getGFNumber();
        res["offset"] = toArray(view.getOffset().x, view.getOffset().y);
    }

    /// Writes an RGB PNG (alpha: RGBA). rgba holds the rows bottom-up as returned by glReadPixels.
    void writePng(const std::string& path, unsigned width, unsigned height, const std::vector<uint8_t>& rgba,
                  bool alpha = false)
    {
        const unsigned channels = alpha ? 4 : 3;
        // Scanlines top-down with filter type 1 (Sub): smaller files, still cheap
        const size_t stride = 1 + width * channels;
        std::vector<uint8_t> raw(stride * height);
        for(unsigned y = 0; y < height; y++)
        {
            const uint8_t* src = &rgba[static_cast<size_t>(height - 1 - y) * width * 4];
            uint8_t* dst = &raw[y * stride];
            dst[0] = 1;
            for(unsigned x = 0; x < width; x++)
            {
                for(unsigned c = 0; c < channels; c++)
                {
                    const uint8_t left = x ? src[(x - 1) * 4 + c] : 0;
                    dst[1 + x * channels + c] = static_cast<uint8_t>(src[x * 4 + c] - left);
                }
            }
        }
        uLongf compressedSize = compressBound(static_cast<uLong>(raw.size()));
        std::vector<uint8_t> compressed(compressedSize);
        if(compress2(compressed.data(), &compressedSize, raw.data(), static_cast<uLong>(raw.size()), 6) != Z_OK)
            throw CommandError("PNG compression failed");
        compressed.resize(compressedSize);

        std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
        const auto addU32 = [&png](uint32_t v) {
            for(int shift = 24; shift >= 0; shift -= 8)
                png.push_back(static_cast<uint8_t>(v >> shift));
        };
        const auto addChunk = [&png, &addU32](const char* type, const std::vector<uint8_t>& data) {
            addU32(static_cast<uint32_t>(data.size()));
            const size_t start = png.size();
            png.insert(png.end(), type, type + 4);
            png.insert(png.end(), data.begin(), data.end());
            addU32(static_cast<uint32_t>(crc32(0, &png[start], static_cast<uInt>(png.size() - start))));
        };
        std::vector<uint8_t> header;
        for(uint32_t v : {width, height})
        {
            for(int shift = 24; shift >= 0; shift -= 8)
                header.push_back(static_cast<uint8_t>(v >> shift));
        }
        // 8 bit, RGB or RGBA, deflate, adaptive filter, no interlace
        header.insert(header.end(), {8, static_cast<uint8_t>(alpha ? 6 : 2), 0, 0, 0});
        addChunk("IHDR", header);
        addChunk("IDAT", compressed);
        addChunk("IEND", {});

        // Write to a temporary file first so a reader never sees a partial image
        const std::string tmpPath = path + ".part";
        FILE* file = std::fopen(tmpPath.c_str(), "wb");
        if(!file)
            throw CommandError("cannot write " + tmpPath);
        const bool ok = std::fwrite(png.data(), 1, png.size(), file) == png.size();
        if(std::fclose(file) != 0 || !ok || std::rename(tmpPath.c_str(), path.c_str()) != 0)
        {
            std::remove(tmpPath.c_str());
            throw CommandError("cannot write " + path);
        }
    }

    /// Framebuffer objects (graphicsMod::glFramebuffer), loaded on first use in each GL context
    namespace fbo {
        using namespace graphicsMod::glFramebuffer;

        /// Offscreen target for the world, kept between requests and recreated when the size changes
        struct Target
        {
            graphicsMod::gl::Framebuffer framebuffer;
            graphicsMod::gl::Renderbuffer colorBuffer;
            Extent size;
        };
        struct State
        {
            Functions gl;
            /// graphicsMod::glContext id the functions and the target belong to
            unsigned context = 0;
            bool tried = false;
            bool loaded = false;
            Target target;
        };
        State& state()
        {
            static State s;
            static const bool registered = [] {
                graphicsMod::glContext::addReleaser([](bool /*contextCurrent*/) { fbo::state() = State{}; });
                return true;
            }();
            (void)registered;
            return s;
        }

        /// Functions for the current context, nullptr if not available
        const Functions* get()
        {
            State& s = state();
            const unsigned context = graphicsMod::glContext::getId();
            if(!s.tried || s.context != context)
            {
                s.context = context;
                s.tried = true;
                s.loaded = s.gl.load(graphicsMod::glContext::getProcLoader());
            }
            return s.loaded ? &s.gl : nullptr;
        }

        void bindTarget(const Extent& size)
        {
            const Functions* gl = get();
            if(!gl)
                throw CommandError("OpenGL framebuffer objects are not available");
            Target& target = state().target;
            if(target.framebuffer.isValid() && target.size != size)
                target = Target{};
            if(!target.framebuffer.isValid())
            {
                target.framebuffer.create(*gl);
                target.colorBuffer.create(*gl);
                gl->bindRenderbuffer(RENDERBUFFER, target.colorBuffer.get());
                gl->renderbufferStorage(RENDERBUFFER, GL_RGBA8, size.x, size.y);
                gl->bindFramebuffer(FRAMEBUFFER, target.framebuffer.get());
                gl->framebufferRenderbuffer(FRAMEBUFFER, COLOR_ATTACHMENT0, RENDERBUFFER, target.colorBuffer.get());
                target.size = size;
            } else
                gl->bindFramebuffer(FRAMEBUFFER, target.framebuffer.get());
            if(gl->checkFramebufferStatus(FRAMEBUFFER) != FRAMEBUFFER_COMPLETE)
            {
                gl->bindFramebuffer(FRAMEBUFFER, 0);
                throw CommandError("framebuffer object is incomplete");
            }
        }
    } // namespace fbo

    /// Draws only the game world (no UI, no mouse cursor, no road building) into an offscreen buffer of the given
    /// size, independent of the window size. The current camera offset is the top left corner of the image.
    /// Returns the pixels bottom-up as RGBA.
    std::vector<uint8_t> renderWorld(GameWorldView& view, const Extent& size, bool mask = false, bool look = false)
    {
        // Raw images unless the world look is requested
        std::optional<graphicsMod::worldLook::Suppress> noLook;
        if(!look || mask)
            noLook.emplace();
        GLint prevFramebuffer = 0;
        glGetIntegerv(fbo::FRAMEBUFFER_BINDING, &prevFramebuffer);
        fbo::bindTarget(size);

        glViewport(0, 0, size.x, size.y);
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0, size.x, size.y, 0, -100, 100);
        glMatrixMode(GL_MODELVIEW);
        // GameWorldView::Draw sets a scissor rectangle relative to the window, which does not fit the buffer
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);

        const Position oldPos = view.getPos();
        const Extent oldSize = view.getSize();
        view.setPos(Position(0, 0));
        view.resize(size);
        RoadBuildState road;
        road.mode = RoadBuildMode::Disabled;
        if(mask)
        {
            const GameWorldBase& world = view.getWorld();
            std::vector<unsigned> playerColors;
            for(unsigned i = 0; i < world.getNumPlayers(); i++)
                playerColors.push_back(world.getPlayer(i).isUsed() ? world.getPlayer(i).color : 0u);
            const graphicsMod::worldLook::MaskScope maskScope(std::move(playerColors));
            view.draw(road, MapPoint::invalid(), false);
        } else
            view.draw(road, MapPoint::invalid(), false);
        view.setPos(oldPos);
        view.resize(oldSize);

        std::vector<uint8_t> rgba(static_cast<size_t>(size.x) * size.y * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());

        // Restore the state of the window frame
        fbo::get()->bindFramebuffer(fbo::FRAMEBUFFER, static_cast<GLuint>(prevFramebuffer));
        const auto windowSize = VIDEODRIVER.getWindowSize();
        glViewport(0, 0, windowSize.width, windowSize.height);
        glScissor(0, 0, windowSize.width, windowSize.height);
        glEnable(GL_SCISSOR_TEST);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        return rgba;
    }

    /// State of the world look (--look): null without package and without the shaders of the world (--shaders)
    json::value lookInfo()
    {
        if(!graphicsMod::worldLook::isAvailable())
            return nullptr;
        const graphicsMod::worldLook::Info info = graphicsMod::worldLook::getInfo();
        json::object res;
        res["name"] = info.name;
        res["package"] = info.package;
        res["shown"] = graphicsMod::worldLook::isShown();
        res["passes"] = info.numPasses;
        res["mask"] = info.needsMask;
        res["failed"] = info.failed;
        if(info.failed)
            res["error"] = info.error;
        if(info.gpuMs >= 0)
            res["gpu_ms"] = info.gpuMs;
        res["texture_mb"] = info.textureMB;
        res["variant"] = info.variant;
        res["mood"] = info.mood;
        res["moods"] = info.numMoods;
        return res;
    }

    /// State of the river flow (water_river): level, data view and the field of the map shown ("built" false until
    /// the terrain renderer drew a frame with the flow wanted)
    json::value riverInfo()
    {
        json::object res;
        res["level"] = graphicsMod::riverFlow::getLevel();
        res["lake"] = graphicsMod::riverFlow::getLake();
        res["view"] = graphicsMod::riverFlow::isViewOn();
        const graphicsMod::riverFlow::Field* field = graphicsMod::frame::current().world.riverField;
        res["built"] = field != nullptr;
        if(field)
        {
            res["width"] = field->getWidth();
            res["height"] = field->getHeight();
            res["nodes"] = field->getNumFlowing();
            res["build_ms"] =
              std::round(static_cast<double>(graphicsMod::frame::current().world.riverBuildMs) * 100.) / 100.;
        }
        return res;
    }

    /// Nodes with a flow as [x, y, strength, dx, dy, wildness] (rounded to 3 digits), for comparisons
    /// with an offline reference
    json::value riverNodes()
    {
        const graphicsMod::riverFlow::Field* field = graphicsMod::frame::current().world.riverField;
        if(!field)
            return nullptr;
        const auto round3 = [](float v) { return std::round(static_cast<double>(v) * 1000.) / 1000.; };
        json::array res;
        for(unsigned y = 0; y < field->getHeight(); y++)
        {
            for(unsigned x = 0; x < field->getWidth(); x++)
            {
                const float strength = field->getStrength(x, y);
                if(strength <= 0.f)
                    continue;
                const std::array<float, 2> dir = field->getDirection(x, y);
                res.push_back(
                  json::array{x, y, round3(strength), round3(dir[0]), round3(dir[1]), round3(field->getWild(x, y))});
            }
        }
        return res;
    }

    /// State of the water surface shader: null if not built. "shown": the world look is shown and water is on,
    /// so window images and world images with "look" show the shader water
    json::value waterInfo()
    {
        const graphicsMod::waterSurface::Info info = graphicsMod::waterSurface::getInfo();
        if(!info.available)
            return nullptr;
        json::object res;
        res["enabled"] = info.enabled;
        res["style"] = info.style;
        res["waves"] = info.waves;
        res["depth"] = info.depth;
        res["swamp"] = info.swamp;
        res["wet"] = info.wet;
        res["mud_shore"] = info.mudShore;
        res["surf"] = info.surf;
        res["swash"] = info.swash;
        res["surf_rock"] = info.surfRock;
        res["swash_edge"] = info.swashEdge;
        res["toxic"] = info.toxic;
        res["route_alpha"] = info.routeAlpha;
        res["reflection"] = json::object{{"level", graphicsMod::waterReflection::getLevel()},
                                         {"shown", graphicsMod::waterReflection::wasShown()},
                                         {"error", graphicsMod::waterReflection::getError()}};
        res["wake"] = json::object{{"level", graphicsMod::shipWake::getLevel()},
                                   {"points", graphicsMod::shipWake::getShownPoints()}};
        res["fish"] = json::object{{"level", graphicsMod::waterFish::getLevel()},
                                   {"drawn", graphicsMod::waterFish::getNumDrawn()},
                                   {"shore_nodes", graphicsMod::waterFish::getNodeCounts().shore},
                                   {"shore_empty_nodes", graphicsMod::waterFish::getNodeCounts().shoreEmpty},
                                   {"open_nodes", graphicsMod::waterFish::getNodeCounts().open},
                                   {"error", graphicsMod::waterFish::getError()}};
        res["river"] = riverInfo();
        res["shown"] = info.enabled && graphicsMod::worldLook::isShown() && !info.failed;
        res["failed"] = info.failed;
        if(info.failed)
            res["error"] = info.error;
        return res;
    }

    /// State of the terrain surface shader: null if not built. "shown": the world look is shown and terrain is on,
    /// so window images and world images with "look" show the shader terrain
    json::value terrainInfo()
    {
        const graphicsMod::terrainSurface::Info info = graphicsMod::terrainSurface::getInfo();
        if(!info.available)
            return nullptr;
        json::object res;
        res["enabled"] = info.enabled;
        res["variation"] = info.variation;
        res["blend"] = info.blend;
        res["desert_edge"] = graphicsMod::terrainSurface::getDesertEdge();
        res["detail"] = graphicsMod::terrainDetail::getLevel();
        res["detail_style"] = graphicsMod::terrainDetail::getStyle();
        res["zoom_soft"] = graphicsMod::terrainDetail::getZoomSoft();
        res["snow"] = graphicsMod::terrainSnow::getLevel();
        {
            namespace ts = graphicsMod::terrainShadow;
            const ts::Stats stats = ts::getStats();
            res["shadow"] = ts::getLevel();
            res["shadow_shown"] = ts::isShown(graphicsMod::frame::current());
            res["shadow_built"] = stats.built;
            res["shadow_nodes"] = stats.shadedNodes;
            res["shadow_build_ms"] = stats.buildMs;
            res["shadow_update_ms"] = stats.updateMs;
            res["shadow_update_nodes"] = stats.updateNodes;
            res["shadow_triangles"] = stats.triangles;
        }
        res["lava_ground"] = graphicsMod::terrainLavaGround::getLevel();
        res["mountain_meadow"] = graphicsMod::terrainMountainMeadow::getLevel();
        res["mountain_meadow_size"] = graphicsMod::terrainMountainMeadow::getSizeLevel();
        res["shown"] = info.enabled && graphicsMod::worldLook::isShown() && !info.failed;
        res["failed"] = info.failed;
        if(info.failed)
            res["error"] = info.error;
        return res;
    }

    /// State of the lava surface shader: null if not built. "shown": the world look is shown and lava is on, so
    /// window images and world images with "look" show the shader lava
    json::value lavaInfo()
    {
        const graphicsMod::lavaSurface::Info info = graphicsMod::lavaSurface::getInfo();
        if(!info.available)
            return nullptr;
        json::object res;
        res["enabled"] = info.enabled;
        res["style"] = info.style;
        res["bright"] = info.bright;
        res["rim"] = info.rim;
        res["shown"] = info.enabled && graphicsMod::worldLook::isShown() && !info.failed;
        res["failed"] = info.failed;
        if(info.failed)
            res["error"] = info.error;
        return res;
    }

    /// State of the ground decoration: null if not built. "shown": the world look is shown and the decoration is on
    json::value decoInfo()
    {
        const graphicsMod::groundDecoration::Info info = graphicsMod::groundDecoration::getInfo();
        if(!info.available)
            return nullptr;
        json::object res;
        res["enabled"] = info.enabled;
        res["density"] = info.density;
        res["wind"] = info.wind;
        res["variation"] = info.variation;
        res["greenland"] = info.landscapes[0];
        res["wasteland"] = info.landscapes[1];
        res["winter"] = info.landscapes[2];
        res["wasteland_look"] = info.wastelandLook;
        // (swamp plants: stage, clumps drawn in the last frame and the CPU time for them)
        res["swamp"] = info.swamp;
        res["coast"] = info.coast;
        res["swamp_clumps"] = info.swampClumps;
        res["swamp_cpu_ms"] = info.swampCpuMs;
        // (coast: clumps of the whole map per stage 0 to 4 and the shore nodes: the density per length of shore)
        res["coast_clumps"] = json::array(info.coastClumps.begin(), info.coastClumps.end());
        res["coast_shore_nodes"] = info.coastShoreNodes;
        // (tall grass: stage, clumps drawn in the last frame, the CPU time for them, the scale of the view, clumps of
        // the whole map per stage)
        const graphicsMod::tallGrass::Info grass = graphicsMod::tallGrass::getInfo();
        res["grass"] = grass.stage;
        res["grass_fill"] = graphicsMod::tallGrass::getFill();
        res["grass_free"] = graphicsMod::tallGrass::getFree();
        res["wasteland_grass"] = graphicsMod::wastelandGrass::getStage();
        res["grass_clumps"] = grass.clumps;
        res["grass_cpu_ms"] = grass.cpuMs;
        res["grass_scale"] = grass.scale;
        res["grass_map_clumps"] = json::array(grass.mapClumps.begin(), grass.mapClumps.end());
        if(grass.failed)
            res["grass_error"] = grass.error;
        if(info.swampFailed)
            res["swamp_error"] = info.swampError;
        res["shown"] = info.enabled && graphicsMod::worldLook::isShown() && !info.failed;
        // (last frame: decorated triangles and the CPU time to build them)
        res["triangles"] = info.triangles;
        res["cpu_ms"] = info.cpuMs;
        res["failed"] = info.failed;
        if(info.failed)
            res["error"] = info.error;
        return res;
    }

    /// State of the soft roads: null if not built. "shown": the world look is shown and the soft roads are on
    json::value roadsInfo()
    {
        const graphicsMod::softRoads::Info info = graphicsMod::softRoads::getInfo();
        if(!info.available)
            return nullptr;
        json::object res;
        res["enabled"] = info.enabled;
        res["round"] = info.round;
        res["detail"] = info.detail;
        res["wild"] = info.wild;
        res["holes"] = info.holes;
        res["shown"] = info.enabled && graphicsMod::worldLook::isShown() && !info.failed;
        // (last frame drawn: pieces of road, bends between two pieces, of these rounded, largest distance of a rounded
        // road from its node in world pixels, limit of the stage, CPU time)
        res["segments"] = info.stats.segments;
        res["bends"] = info.stats.bends;
        res["rounded"] = info.stats.rounded;
        res["max_deviation"] = info.stats.maxDeviation;
        res["deviation_limit"] = graphicsMod::softRoads::getMaxDeviation(info.round);
        res["cpu_ms"] = info.cpuMs;
        res["failed"] = info.failed;
        if(info.failed)
            res["error"] = info.error;
        return res;
    }

    void captureWorld(json::object& res, const std::string& path, const Extent& size, const std::string& maskPath,
                      bool look)
    {
        GameWorldView* view = getView();
        if(!view)
            throw CommandError("game ended");
        if(look && !graphicsMod::worldLook::isShown())
            throw CommandError("'look' needs a look package or the shaders (--shaders), switched on (look on)");
        // The mask drawn right after the image takes its objects from the object list of the image
        if(!maskPath.empty())
            graphicsMod::objectList::request();
        writePng(path, size.x, size.y, renderWorld(*view, size, false, look));
        if(look)
        {
            res["look"] = lookInfo();
            res["water"] = waterInfo();
            res["terrain"] = terrainInfo();
            res["lava"] = lavaInfo();
            res["deco"] = decoInfo();
            res["roads"] = roadsInfo();
        }
        res["path"] = path;
        if(!maskPath.empty())
        {
            writePng(maskPath, size.x, size.y, renderWorld(*view, size, true));
            res["mask"] = maskPath;
        }
        res["size"] = toArray(size.x, size.y);
        addGameInfo(res, *view);
    }

    void captureFrame(json::object& res, const std::string& path, const std::string& gbufferPath,
                      const std::string& lookMaskPath)
    {
        const auto size = VIDEODRIVER.getWindowSize();
        std::vector<uint8_t> rgba(static_cast<size_t>(size.width) * size.height * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, size.width, size.height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        writePng(path, size.width, size.height, rgba);
        res["path"] = path;
        res["size"] = toArray(size.width, size.height);
        if(const GameWorldView* view = getView())
            addGameInfo(res, *view);
        if(!gbufferPath.empty())
        {
            // The G-buffer of the mask pass of this frame: height and id, 16 bit each, packed into RGBA
            std::vector<uint8_t> packed;
            unsigned width = 0, height = 0;
            if(!graphicsMod::gbuffer::read(packed, width, height))
                throw CommandError("no G-buffer in this frame (gbuffer 1 and a world look with its mask pass)");
            writePng(gbufferPath, width, height, packed, true);
            res["gbuffer"] = json::object{
              {"path", gbufferPath}, {"size", toArray(width, height)}, {"margin", graphicsMod::gbuffer::getMargin()}};
        }
        if(!lookMaskPath.empty())
        {
            // The mask of the world look of this frame (diagnosis: the same with and without the G-buffer)
            std::vector<uint8_t> mask;
            unsigned width = 0, height = 0;
            if(!graphicsMod::worldLook::readMask(mask, width, height))
                throw CommandError("no mask of the world look in this frame");
            writePng(lookMaskPath, width, height, mask, true);
            res["look_mask"] = lookMaskPath;
        }
    }

#ifndef _WIN32
    void closeClient()
    {
        if(server->clientFd >= 0)
            close(server->clientFd);
        server->clientFd = -1;
        server->inBuffer.clear();
    }

    void send(json::object& res)
    {
        if(server->clientFd < 0)
            return; // Controller is gone, the result is dropped
        std::string line = json::serialize(res) + "\n";
        size_t sent = 0;
        while(sent < line.size())
        {
            const ssize_t n = ::send(server->clientFd, line.data() + sent, line.size() - sent, MSG_NOSIGNAL);
            if(n > 0)
                sent += static_cast<size_t>(n);
            else if(n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
            {
                pollfd pfd{server->clientFd, POLLOUT, 0};
                ::poll(&pfd, 1, 100);
            } else
            {
                closeClient();
                return;
            }
        }
    }
#else
    void send(json::object&) {}
#endif

    constexpr std::array COMMANDS = {"hello",        "status",    "pause", "resume",     "step",        "camera",
                                     "zoom",         "fow",       "set",   "get",        "water",       "terrain",
                                     "frame",        "world",     "quit",  "wall_light", "glsl_reload", "hd",
                                     "texture_pack", "chronicle", "course"};

    /// The graphics set that applies to each landscape (empty: the HD package) and to the landscape of the game
    json::object texturePackChoiceInfo()
    {
        const GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
        json::object chosen;
        for(unsigned i = 0; i < GraphicsModSettings::NUM_TEXTURE_PACK_KEYS; i++)
            chosen[GraphicsModSettings::TEXTURE_PACK_KEYS[i]] = graphicsMod::landscapeChoice::getChoice(settings, i);
        const auto landscape = graphicsMod::landscapeChoice::getLandscape();
        const texturePacks::Pack* active = texturePacks::getActive();
        return json::object{{"chosen", std::move(chosen)},
                            {"landscape", landscape ? json::value(*landscape) : json::value(nullptr)},
                            {"held_back", graphicsMod::landscapeChoice::isHeldBack(settings)},
                            {"active", active ? json::value(active->name) : json::value(nullptr)}};
    }

    /// State of the texture packs of the list of graphics sets
    json::object texturePackInfo()
    {
        const auto hasFile = [](const auto& files) {
            json::array result;
            for(const boost::filesystem::path& file : files)
                result.push_back(json::value(!file.empty()));
            return result;
        };
        json::array packs;
        for(const texturePacks::Pack& pack : texturePacks::findPacks(texturePacks::getDefaultRoots()))
        {
            packs.push_back(json::object{{"name", pack.name},
                                         {"dir", pack.dir.string()},
                                         {"is_hd", pack.isHd},
                                         {"atlases", hasFile(pack.atlases)},
                                         {"objects", hasFile(pack.objects)}});
        }
        const std::string& failed = graphicsMod::landscapeChoice::getFailedPack();
        json::object info = texturePackChoiceInfo();
        info["objects_shown"] = static_cast<uint64_t>(LOADER.getMapOverride().getNumShown());
        info["failed"] = failed.empty() ? json::value(nullptr) : json::value(failed);
        info["packs"] = std::move(packs);
        return info;
    }

    /// State of the main switch of the new look
    json::value newLookInfo()
    {
        json::object info;
        info["available"] = graphicsMod::newLook::isAvailable();
        info["on"] = graphicsMod::newLook::isOn();
        return info;
    }

    /// State of the HD graphics (--hd): null without package
    json::value hdInfo()
    {
        if(!hdAssets::isLoaded())
            return nullptr;
        json::object info;
        info["shown"] = hdAssets::isShown();
        info["player_smooth"] = hdAssets::getPlayerSmooth();
        info["entries"] = hdAssets::getNumEntries();
        info["layers"] = hdAssets::getNumResolved();
        json::object areas;
        for(const auto area : {hdAssets::Area::World, hdAssets::Area::Ui})
            areas[hdAssets::getAreaName(area)] = hdAssets::isAreaEnabled(area);
        info["areas"] = areas;
        const hdAssets::PackageInfo* active = hdAssets::getActivePackage();
        info["package"] = active ? json::value(active->id) : json::value(nullptr);
        const hdAssets::PackageInfo* crafted = hdAssets::getCraftedPackage();
        info["crafted"] = crafted ? json::value(crafted->id) : json::value(nullptr);
        const hdAssets::PackageInfo* ground = hdAssets::getGroundPackage();
        info["ground"] = ground ? json::value(ground->id) : json::value(nullptr);
        json::array packages;
        for(const hdAssets::PackageInfo& package : hdAssets::getPackages())
        {
            packages.push_back(json::object{{"id", package.id},
                                            {"title", package.title},
                                            {"experimental", package.isExperimental},
                                            {"crafted", package.isCrafted},
                                            {"entries", package.numEntries},
                                            {"ground_textures", package.numGroundTextures},
                                            {"texture_pack", hdAssets::isTexturePack(package)}});
        }
        info["packages"] = std::move(packages);
        return info;
    }

    /// G-buffer of the mask pass and the shadows of the objects made from it
    json::value gbufferInfo()
    {
        return json::object{{"level", graphicsMod::gbuffer::getLevel()},
                            {"margin", graphicsMod::gbuffer::getMargin()},
                            {"error", graphicsMod::gbuffer::getError()}};
    }

    json::value objectShadowInfo()
    {
        namespace os = graphicsMod::objectShadow;
        const os::Pass& pass = graphicsMod::worldLook::getObjectShadow();
        const os::Stats& stats = pass.getStats();
        return json::object{
          {"level", os::getLevel()}, {"shown", stats.shown}, {"strength", stats.strength}, {"error", pass.getError()}};
    }

    /// Rendered smoke and fire: plumes and CPU time drawn since the last call, effects, runs and batches of their batch
    json::value smokeInfo()
    {
        const graphicsMod::smoke::Stats stats = graphicsMod::objectHook::takeSmokeStats();
        const graphicsMod::effectBatch::Stats batch = graphicsMod::effectBatch::getStats();
        return json::object{
          {"level", graphicsMod::smoke::getLevel()},
          {"shown", graphicsMod::smoke::isShown(graphicsMod::frame::current())},
          {"plumes", stats.plumes},
          {"cpu_ms", stats.cpuMs},
          {"batch", json::object{{"effects", batch.effects}, {"runs", batch.runs}, {"batches", batch.batches}}}};
    }

    json::value fireInfo()
    {
        namespace fi = graphicsMod::fire;
        const fi::Stats stats = graphicsMod::objectHook::takeFireStats();
        json::object info{{"level", fi::getLevel()}, {"shown", fi::isShown(graphicsMod::frame::current())}};
        info["fires"] = stats.fires;
        info["plumes"] = stats.plumes;
        info["cpu_ms"] = stats.cpuMs;
        return info;
    }

    /// Cast shadows of the last frame
    json::value shadowInfo()
    {
        namespace cs = graphicsMod::castShadow;
        const cs::Stats stats = graphicsMod::objectHook::getCastShadows().getStats();
        return json::object{{"level", cs::getLevel()},
                            {"strength", cs::getStrength()},
                            {"length", cs::getLength()},
                            {"soft", cs::getSoftness()},
                            {"shown", cs::isShown(graphicsMod::frame::current())},
                            {"casters", stats.casters},
                            {"cpu_ms", stats.cpuMs}};
    }

    /// Wall light of the HD buildings: curve, maps of the package and sprites of the last mask pass
    json::value wallLightInfo()
    {
        namespace wl = graphicsMod::wallLight;
        const wl::Stats stats = wl::getStats();
        const wl::Curve curve = wl::getEffectiveCurve();
        return json::object{{"level", wl::getLevel()},
                            {"k", wl::getK()},
                            {"k_effective", curve.dark},
                            {"k_bright", curve.bright},
                            {"shoulder", curve.shoulder},
                            {"view", wl::getView()},
                            {"wanted", wl::isWanted()},
                            {"range", hdAssets::getLightRange()},
                            {"maps", hdAssets::getNumLightMaps()},
                            {"shown", stats.shown},
                            {"sprites", stats.sprites},
                            {"slope", wl::getSlope()},
                            {"slope_sprites", stats.slopeSprites},
                            {"slope_min", stats.slopeMin},
                            {"objects", wl::getSlopeObjects()},
                            {"object_sprites", stats.objectSprites},
                            {"sun_height", wl::getSunHeight()},
                            {"sun_sprites", stats.sunSprites}};
    }

    /// Families of the switches: the state reported with a switch of its tab
    void addFamilyInfo(json::object& res, graphicsMod::reg::Tab tab)
    {
        using Tab = graphicsMod::reg::Tab;
        switch(tab)
        {
            case Tab::Main:
                res["new_look"] = newLookInfo();
                res["hd"] = hdInfo();
                res["look"] = lookInfo();
                break;
            case Tab::Hd: res["hd"] = hdInfo(); break;
            case Tab::Terrain: res["terrain"] = terrainInfo(); break;
            case Tab::Water: res["water"] = waterInfo(); break;
            case Tab::Lava: res["lava"] = lavaInfo(); break;
            case Tab::Deco: res["deco"] = decoInfo(); break;
            case Tab::Roads: res["roads"] = roadsInfo(); break;
            case Tab::Light:
                res["look"] = lookInfo();
                res["shadow"] = shadowInfo();
                res["object_shadow"] = objectShadowInfo();
                res["wall_light"] = wallLightInfo();
                break;
            case Tab::Smoke:
                res["smoke"] = smokeInfo();
                res["fire"] = fireInfo();
                break;
            case Tab::Font: break;
            case Tab::Diagnosis:
                res["look"] = lookInfo();
                res["gbuffer"] = gbufferInfo();
                res["object_shadow"] = objectShadowInfo();
                break;
        }
    }

    /// Key, value and default of a switch of the register with the state of its family
    void addSwitchInfo(json::object& res, const std::string& key)
    {
        const graphicsMod::switches::Switch* sw = graphicsMod::switches::find(key);
        if(!sw)
            throw CommandError("unknown key '" + key + "'");
        res["key"] = key;
        res["value"] = static_cast<int>(*graphicsMod::switches::getByKey(key));
        res["default"] = graphicsMod::switches::getDefault(*sw);
        res["available"] = !sw->available || sw->available();
        addFamilyInfo(res, sw->group);
    }

    /// Commands that only measure or show something take no other parameters (no switch any more, see 'set')
    void requireOnly(const json::object& req, std::initializer_list<const char*> allowed)
    {
        for(const auto& it : req)
        {
            const std::string name(it.key());
            if(name == "cmd" || name == "id")
                continue;
            if(std::none_of(allowed.begin(), allowed.end(), [&name](const char* a) { return name == a; }))
                throw CommandError("unknown parameter '" + name + "' (switches are set with 'set')");
        }
    }

    json::array toArray(const std::vector<MapPoint>& points)
    {
        json::array result;
        for(const MapPoint pt : points)
            result.push_back(toArray(pt.x, pt.y));
        return result;
    }

    /// The settlement of a player at this game frame
    void addChronicle(json::object& res, const GameWorldBase& world, const json::object& req)
    {
        const int player = getInt(req, "player");
        if(player < 0 || static_cast<unsigned>(player) >= world.getNumPlayers()
           || !world.getPlayer(static_cast<unsigned>(player)).isUsed())
            throw CommandError("'player' is no player of the game");
        const capture::ChronicleSnapshot snapshot =
          capture::takeChronicleSnapshot(world, static_cast<unsigned char>(player));
        json::array buildings;
        for(const auto& building : snapshot.buildings)
        {
            buildings.push_back(
              json::array{building.pos.x, building.pos.y, rttr::enumCast(building.type), building.isSite ? 1 : 0});
        }
        json::array roads;
        for(const auto& road : snapshot.roads)
            roads.push_back(toArray(road));
        res["gf"] = GAMECLIENT.getGFNumber();
        res["player"] = player;
        res["buildings"] = std::move(buildings);
        res["flags"] = toArray(snapshot.flags);
        res["paths"] = std::move(roads);
        res["carriers"] = toArray(snapshot.carriers);
        res["border_nodes"] = toArray(snapshot.border);
    }

    /// The record of the game at its end: write it, go on with one of an older game or show the window with the winners
    void runCourseCommand(json::object& res, const GameWorldBase& world, const json::object& req)
    {
        requireOnly(req, {"write", "resume", "show"});
        if(req.count("write") + req.count("resume") + req.count("show") != 1)
            throw CommandError("one of 'write', 'resume' (path of the file) and 'show' (list of the winners)");
        res["gf"] = GAMECLIENT.getGFNumber();
        if(const json::value* const show = req.if_contains("show"))
        {
            std::vector<unsigned> winners;
            for(const json::value& player : show->is_array() ? show->as_array() : json::array())
            {
                if(player.is_int64() && player.as_int64() >= 0 && player.as_int64() < world.getNumPlayers())
                    winners.push_back(static_cast<unsigned>(player.as_int64()));
            }
            if(winners.empty())
                throw CommandError("'show' needs the list of the winners");
            if(!graphicsMod::gameCourse::showVictory(winners))
                throw CommandError("the review of the game is off or the interface is hidden");
            return;
        }
        const json::value* const write = req.if_contains("write");
        const json::value& path = write ? *write : req.at("resume");
        if(!path.is_string())
            throw CommandError("'write' and 'resume' need the path of the file");
        const std::string file(path.as_string());
        if(!(write ? graphicsMod::gameCourse::writeCourse(file) : graphicsMod::gameCourse::resumeCourse(file)))
            throw CommandError("no course recorded, or the file cannot be used for this game at this time");
    }

    /// Executes a request. Returns true if the response is complete, false if it is pending (step, frame).
    bool execute(const json::object& req, json::object& res)
    {
        const json::value* cmdVal = req.if_contains("cmd");
        if(!cmdVal || !cmdVal->is_string())
            throw CommandError("missing 'cmd'");
        const std::string cmd(cmdVal->as_string());
        res["cmd"] = cmd;

        if(cmd == "hello")
        {
            json::array commands;
            for(const char* c : COMMANDS)
                commands.emplace_back(c);
            res["commands"] = std::move(commands);
            res["game"] = "rttr";
        } else if(cmd == "status")
        {
            res["state"] = stateName(GAMECLIENT.getState());
            const auto windowSize = VIDEODRIVER.getWindowSize();
            res["window"] = toArray(windowSize.width, windowSize.height);
            res["new_look"] = newLookInfo();
            res["hd"] = hdInfo();
            res["texture_pack"] = texturePackChoiceInfo();
            res["look"] = lookInfo();
            res["water"] = waterInfo();
            res["terrain"] = terrainInfo();
            res["lava"] = lavaInfo();
            res["deco"] = decoInfo();
            res["roads"] = roadsInfo();
            if(const GameWorldView* view = getView())
            {
                const unsigned gf = GAMECLIENT.getGFNumber();
                const auto hold = GAMECLIENT.getCaptureHold();
                addGameInfo(res, *view);
                res["held"] = hold.has_value();
                res["paused"] = GAMECLIENT.isPaused() || (hold && gf >= *hold);
                res["gf_length_ms"] = static_cast<int>(GAMECLIENT.getGFLength().count());
                const auto mapSize = view->getWorld().getSize();
                res["map"] = toArray(mapSize.x, mapSize.y);
                if(GAMECLIENT.isReplayModeOn())
                {
                    res["replay_last_gf"] = GAMECLIENT.getLastReplayGF();
                    const auto desyncGF = GAMECLIENT.getReplayDesyncGF();
                    res["replay_desync_gf"] = desyncGF ? json::value(*desyncGF) : json::value(nullptr);
                }
                const float zoom = view->getCurrentTargetZoomFactor();
                res["zoom"] = zoom;
                int level = -1;
                for(unsigned i = 0; i < ZOOM_FACTORS.size(); i++)
                {
                    if(ZOOM_FACTORS[i] == zoom) //-V550
                        level = static_cast<int>(i);
                }
                res["zoom_level"] = level;
                res["fow"] = !server->allVisible;
                const GameWorldBase& world = view->getWorld();
                res["landscape"] = world.getDescription().get(world.getLandscapeType()).name;
                json::array players;
                for(unsigned i = 0; i < world.getNumPlayers(); i++)
                {
                    const GamePlayer& player = world.getPlayer(i);
                    if(!player.isUsed())
                        continue;
                    const MapPoint hq = player.getHQPos();
                    players.push_back(
                      json::object{{"id", i},
                                   {"name", player.name},
                                   {"nation", NationNames[player.nation]},
                                   {"color", helpers::format("#%06x", player.color & 0xFFFFFF)},
                                   {"ai", player.ps == PlayerState::AI},
                                   {"defeated", player.isDefeated()},
                                   {"hq", hq.isValid() ? json::value(toArray(hq.x, hq.y)) : json::value(nullptr)}});
                }
                res["players"] = std::move(players);
                // Running fights: position and the two players involved (to find combat scenes)
                json::array fights;
                RTTR_FOREACH_PT(MapPoint, world.getSize())
                {
                    for(const noBase& figure : world.getFigures(pt))
                    {
                        if(figure.getGOT() != GO_Type::Fighting)
                            continue;
                        const auto& fight = static_cast<const noFighting&>(figure);
                        json::array fighters;
                        for(unsigned i = 0; i < world.getNumPlayers(); i++)
                        {
                            if(fight.isSoldierOfPlayer(i))
                                fighters.push_back(i);
                        }
                        fights.push_back(json::object{
                          {"pt", toArray(pt.x, pt.y)}, {"players", fighters}, {"active", fight.isActive()}});
                    }
                }
                res["fights"] = std::move(fights);
            }
        } else if(cmd == "chronicle")
        {
            requireOnly(req, {"player"});
            addChronicle(res, requireView().getWorld(), req);
        } else if(cmd == "course")
        {
            runCourseCommand(res, requireView().getWorld(), req);
        } else if(cmd == "pause")
        {
            addGameInfo(res, requireView());
            GAMECLIENT.setCaptureHold(GAMECLIENT.getGFNumber());
        } else if(cmd == "resume")
        {
            addGameInfo(res, requireView());
            GAMECLIENT.setCaptureHold(std::nullopt);
        } else if(cmd == "step")
        {
            requireView();
            const int n = getInt(req, "n", 1);
            if(n < 0 || n > 1000000)
                throw CommandError("'n' must be in [0, 1000000]");
            const json::value* draw = req.if_contains("draw");
            if(draw && !draw->is_bool())
                throw CommandError("'draw' must be a bool");
            // Time within the target GF that the held frames show (sub-GF frames for smooth videos), default 0
            const int subMs = getInt(req, "sub_ms", 0);
            const int gfLengthMs = static_cast<int>(GAMECLIENT.getGFLength().count());
            if(subMs < 0 || subMs >= gfLengthMs)
                throw CommandError("'sub_ms' must be in [0, " + std::to_string(gfLengthMs - 1) + "]");
            const unsigned target = GAMECLIENT.getGFNumber() + static_cast<unsigned>(n);
            GAMECLIENT.setCaptureSubFrame(std::chrono::milliseconds(subMs));
            res["sub_ms"] = subMs;
            GAMECLIENT.setCaptureHold(target);
            server->pending =
              Pending{Pending::Kind::Step, res, target, !draw || draw->as_bool(), {}, {}, {}, false, {}, {}};
            return false;
        } else if(cmd == "camera")
        {
            GameWorldView& view = requireView();
            if(const auto pt = getPair(req, "pt"))
            {
                const auto mapSize = view.getWorld().getSize();
                if(pt->first < 0 || pt->second < 0 || pt->first >= mapSize.x || pt->second >= mapSize.y)
                    throw CommandError("'pt' outside of the map");
                view.moveToMapPt(MapPoint(static_cast<MapCoord>(pt->first), static_cast<MapCoord>(pt->second)));
            } else if(const auto offset = getPair(req, "offset"))
                view.moveTo(DrawPoint(offset->first, offset->second));
            else
                throw CommandError("'camera' needs 'pt': [x, y] (map point) or 'offset': [x, y] (pixels)");
            addGameInfo(res, view);
        } else if(cmd == "zoom")
        {
            GameWorldView& view = requireView();
            if(const json::value* factor = req.if_contains("factor"))
            {
                // Free zoom factor (smooth zoom in videos), from the smallest zoom level up to twice the largest:
                // close-ups beyond the game's zoom range are only possible in capture mode
                if(!factor->is_number())
                    throw CommandError("'factor' must be a number");
                const auto value = factor->to_number<double>();
                const double maxFactor = 2.0 * ZOOM_FACTORS.back();
                if(!(value >= ZOOM_FACTORS.front() && value <= maxFactor))
                    throw CommandError("'factor' must be in [" + std::to_string(ZOOM_FACTORS.front()) + ", "
                                       + std::to_string(maxFactor) + "]");
                view.setZoomFactor(static_cast<float>(value), false);
                res["zoom"] = view.getZoomFactor();
            } else
            {
                const int level = getInt(req, "level");
                if(level < 0 || level >= static_cast<int>(ZOOM_FACTORS.size()))
                    throw CommandError("'level' must be in [0, " + std::to_string(ZOOM_FACTORS.size() - 1) + "]");
                view.setZoomFactor(ZOOM_FACTORS[level], false);
                res["zoom"] = ZOOM_FACTORS[level];
                res["zoom_level"] = level;
            }
            addGameInfo(res, view);
        } else if(cmd == "fow")
        {
            GameWorldView& view = requireView();
            const json::value* enabled = req.if_contains("enabled");
            if(!enabled || !enabled->is_bool())
                throw CommandError("'fow' needs 'enabled': bool");
            server->allVisible = !enabled->as_bool();
            // Terrain colors and minimap cache the visibility, like after toggling it in a replay
            if(auto* desktop = dynamic_cast<dskGameInterface*>(WINDOWMANAGER.getCurrentDesktop()))
                desktop->GI_UpdateMapVisibility();
            res["fow"] = enabled->as_bool();
            addGameInfo(res, view);
        } else if(cmd == "set")
        {
            // Any switch of the register by its key (graphicsMod::switches), display only
            const json::value* key = req.if_contains("key");
            const json::value* value = req.if_contains("value");
            if(!key || !key->is_string())
                throw CommandError("missing 'key'");
            if(!value || !(value->is_int64() || value->is_bool()))
                throw CommandError("'value' must be an integer or a bool");
            const int64_t number = value->is_bool() ? (value->as_bool() ? 1 : 0) : value->as_int64();
            const std::string name(key->as_string());
            const std::string error = graphicsMod::switches::setByKey(
              name, static_cast<int>(
                      std::clamp<int64_t>(number, std::numeric_limits<int>::min(), std::numeric_limits<int>::max())));
            if(!error.empty())
                throw CommandError(error);
            addSwitchInfo(res, name);
        } else if(cmd == "get")
        {
            // One switch with the state of its family, or the values of all switches
            if(const json::value* key = req.if_contains("key"))
            {
                if(!key->is_string())
                    throw CommandError("'key' must be a string");
                addSwitchInfo(res, std::string(key->as_string()));
            } else
            {
                json::object values;
                for(const graphicsMod::switches::Switch& sw : graphicsMod::switches::getAll())
                    values[sw.key] = static_cast<int>(*graphicsMod::switches::getByKey(sw.key));
                res["values"] = std::move(values);
            }
        } else if(cmd == "water")
        {
            // Diagnosis of the water (the switches are set with 'set'): the nodes of the river field on request
            requireOnly(req, {"river_nodes"});
            if(const json::value* riverNodesWanted = req.if_contains("river_nodes"))
            {
                if(!riverNodesWanted->is_bool())
                    throw CommandError("'river_nodes' must be a bool");
                if(riverNodesWanted->as_bool())
                    res["river_nodes"] = riverNodes();
            }
            res["water"] = waterInfo();
        } else if(cmd == "terrain")
        {
            // Measurement only (the switches are set with 'set'): ice without its material, no setting
            requireOnly(req, {"ice"});
            if(!graphicsMod::terrainSurface::isAvailable())
                throw CommandError("the terrain surface shader is not built (RTTR_TERRAIN_SHADER)");
            if(const json::value* ice = req.if_contains("ice"))
            {
                if(!ice->is_int64() || ice->as_int64() < 0 || ice->as_int64() > 1)
                    throw CommandError("'ice' must be 0 or 1");
                graphicsMod::terrainSurface::setIceMaterial(ice->as_int64() != 0);
            }
            res["terrain"] = terrainInfo();
        } else if(cmd == "wall_light")
        {
            // The curve and the view of the wall light (the switches are set with 'set')
            requireOnly(req, {"k", "view"});
            namespace wl = graphicsMod::wallLight;
            if(const json::value* k = req.if_contains("k"))
            {
                if(!k->is_int64() || k->as_int64() < -wl::MAX_K || k->as_int64() > wl::MAX_K)
                    throw CommandError("'k' must be -" + std::to_string(wl::MAX_K) + " to " + std::to_string(wl::MAX_K)
                                       + " (hundredths, 0 = that of the level)");
                wl::setK(static_cast<int>(k->as_int64()));
            }
            if(const json::value* view = req.if_contains("view"))
            {
                if(!view->is_bool())
                    throw CommandError("'view' must be a bool");
                wl::setView(view->as_bool());
            }
            res["wall_light"] = wallLightInfo();
        } else if(cmd == "glsl_reload")
        {
            // Development: read the GLSL files of the mod again from the source folder and build all shaders anew
            requireOnly(req, {});
            namespace glsl = graphicsMod::glsl;
            if(!glsl::isFromFiles())
                throw CommandError("the switch glsl_reload is off (set glsl_reload 1 reads the files)");
            const std::size_t files = glsl::reload();
            graphicsMod::glContext::rebuild();
            res["glsl"] = json::object{{"folder", glsl::getFolder()},
                                       {"files", files},
                                       {"generation", glsl::getGeneration()},
                                       {"context", graphicsMod::glContext::getId()}};
        } else if(cmd == "hd")
        {
            // HD packages of the --hd folder: switch the texture pack and the package of the ground textures ("": the
            // original ground). Display only, not saved in the settings.
            requireOnly(req, {"package", "ground"});
            const auto getId = [&req](const char* key) -> std::optional<std::string> {
                const json::value* value = req.if_contains(key);
                if(!value)
                    return std::nullopt;
                if(!value->is_string())
                    throw CommandError(std::string("'") + key + "' must be a string");
                return std::string(value->as_string());
            };
            const auto hasId = [](const std::vector<const hdAssets::PackageInfo*>& packages, const std::string& id) {
                return helpers::containsIf(packages,
                                           [&id](const hdAssets::PackageInfo* info) { return info->id == id; });
            };
            if(const auto id = getId("package"))
            {
                if(!hasId(hdAssets::getTexturePacks(), *id))
                    throw CommandError("unknown HD texture pack '" + *id + "'");
                if(!graphicsMod::landscapeChoice::selectHdPackage(*id))
                    throw CommandError("cannot load the HD package '" + *id + "'");
            }
            if(const auto id = getId("ground"))
            {
                if(!id->empty() && !hasId(hdAssets::getGroundPackages(), *id))
                    throw CommandError("unknown HD package with ground textures '" + *id + "'");
                hdAssets::selectGroundPackage(*id);
            }
            res["hd"] = hdInfo();
        } else if(cmd == "texture_pack")
        {
            // Graphics set like in the menu: a texture pack for the landscapes it has files for, "original" for all
            // of them, "": all of them follow the HD package again. The terrain and the objects follow with the next
            // frame. A damaged pack changes nothing and shows in "failed". Not written to the settings file.
            requireOnly(req, {"name"});
            if(const json::value* name = req.if_contains("name"))
            {
                if(!name->is_string())
                    throw CommandError("'name' must be a string");
                namespace choice = graphicsMod::landscapeChoice;
                choice::findPacks();
                const std::string wanted(name->as_string());
                GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
                const auto isKnownPack = [&wanted]() {
                    return helpers::containsIf(
                      texturePacks::findPacks(texturePacks::getDefaultRoots()),
                      [&wanted](const texturePacks::Pack& pack) { return pack.name == wanted && !pack.isHd; });
                };
                if(wanted.empty())
                    choice::useHdPackage(settings);
                else if(wanted == texturePacks::ORIGINAL_NAME)
                    choice::select(choice::Entry{}, settings);
                else if(isKnownPack())
                    choice::selectPack(wanted, settings);
                else
                    throw CommandError("unknown texture pack '" + wanted + "'");
            }
            res["texture_pack"] = texturePackInfo();
        } else if(cmd == "frame")
        {
            const json::value* path = req.if_contains("path");
            if(!path || !path->is_string() || path->as_string().empty())
                throw CommandError("missing 'path'");
            const auto optionalPath = [&req](const char* key) {
                const json::value* value = req.if_contains(key);
                if(!value)
                    return std::string();
                if(!value->is_string() || value->as_string().empty())
                    throw CommandError(std::string("'") + key + "' must be a path");
                return std::string(value->as_string());
            };
            server->pending = Pending{Pending::Kind::Frame,
                                      res,
                                      0,
                                      true,
                                      std::string(path->as_string()),
                                      {},
                                      {},
                                      false,
                                      optionalPath("gbuffer"),
                                      optionalPath("look_mask")};
            return false;
        } else if(cmd == "world")
        {
            requireView();
            const json::value* path = req.if_contains("path");
            if(!path || !path->is_string() || path->as_string().empty())
                throw CommandError("missing 'path'");
            const auto windowSize = VIDEODRIVER.getWindowSize();
            Extent size(windowSize.width, windowSize.height);
            if(const auto reqSize = getPair(req, "size"))
            {
                if(reqSize->first < 1 || reqSize->second < 1 || reqSize->first > 8192 || reqSize->second > 8192)
                    throw CommandError("'size' must be in [1, 8192]");
                size = Extent(reqSize->first, reqSize->second);
            }
            std::string maskPath;
            if(const json::value* mask = req.if_contains("mask"))
            {
                if(!mask->is_string() || mask->as_string().empty())
                    throw CommandError("'mask' must be a path");
                maskPath = std::string(mask->as_string());
            }
            bool look = false;
            if(const json::value* lookVal = req.if_contains("look"))
            {
                if(!lookVal->is_bool())
                    throw CommandError("'look' must be a bool");
                look = lookVal->as_bool();
            }
            server->pending =
              Pending{Pending::Kind::World, res, 0, true, std::string(path->as_string()), size, maskPath, look, {}, {}};
            return false;
        } else if(cmd == "quit")
            GLOBALVARS.notdone = false;
        else
            throw CommandError("unknown command '" + cmd + "'");
        return true;
    }

    void handleLine(const std::string& line)
    {
        json::object res;
        res["ok"] = true;
        res["v"] = PROTOCOL_VERSION;
        try
        {
            json::value parsed = json::parse(line);
            json::object* req = parsed.if_object();
            if(!req)
                throw CommandError("request must be a JSON object");
            if(const json::value* id = req->if_contains("id"))
                res["id"] = *id;
            if(!execute(*req, res))
                return;
        } catch(const std::exception& e)
        {
            res["ok"] = false;
            res["error"] = e.what();
        }
        send(res);
    }
} // namespace

bool isActive()
{
    return server != nullptr;
}

#ifndef _WIN32
bool start(const std::string& socketPath)
{
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if(socketPath.empty() || socketPath.size() >= sizeof(addr.sun_path))
    {
        LOG.write("Capture mode: socket path must have 1 to %1% characters: %2%\n") % (sizeof(addr.sun_path) - 1)
          % socketPath;
        return false;
    }
    std::strncpy(addr.sun_path, socketPath.c_str(), sizeof(addr.sun_path) - 1);
    unlink(socketPath.c_str()); // Stale socket of a previous run

    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if(fd < 0 || bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(fd, 4) != 0
       || fcntl(fd, F_SETFL, O_NONBLOCK) != 0)
    {
        LOG.write("Capture mode: cannot open control socket %1%: %2%\n") % socketPath % std::strerror(errno);
        if(fd >= 0)
            close(fd);
        return false;
    }
    server = std::make_unique<Server>();
    server->socketPath = socketPath;
    server->listenFd = fd;
    graphicsMod::devConfig::setReproducible(true);
    VIDEODRIVER.setTickCountOverride([]() -> std::optional<unsigned> {
        if(GAMECLIENT.getState() != ClientState::Game)
            return std::nullopt;
        return TICK_BASE + GAMECLIENT.getGameTime();
    });
    LOG.write("Capture mode: control socket %1% (protocol v%2%)\n") % socketPath % PROTOCOL_VERSION;
    return true;
}

void stop()
{
    if(!server)
        return;
    closeClient();
    close(server->listenFd);
    unlink(server->socketPath.c_str());
    VIDEODRIVER.setTickCountOverride(nullptr);
    graphicsMod::devConfig::setReproducible(false);
    server.reset();
}

void poll()
{
    applyProfilerCamera();
    if(!server)
        return;
    if(server->clientFd < 0)
    {
        const int fd = accept(server->listenFd, nullptr, nullptr);
        if(fd < 0)
            return;
        fcntl(fd, F_SETFL, O_NONBLOCK);
        server->clientFd = fd;
    }
    char buffer[4096];
    while(server->clientFd >= 0)
    {
        const ssize_t n = recv(server->clientFd, buffer, sizeof(buffer), 0);
        if(n > 0)
            server->inBuffer.append(buffer, static_cast<size_t>(n));
        else if(n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR))
        {
            // Controller disconnected. Requests already received are still executed.
            close(server->clientFd);
            server->clientFd = -1;
        } else
            break;
    }
    // One request after another: the next one waits until a pending one is answered
    size_t lineEnd;
    while(!server->pending && (lineEnd = server->inBuffer.find('\n')) != std::string::npos)
    {
        const std::string line = server->inBuffer.substr(0, lineEnd);
        server->inBuffer.erase(0, lineEnd + 1);
        if(line.find_first_not_of(" \t\r") != std::string::npos)
            handleLine(line);
    }
    if(server->clientFd < 0 && !server->pending)
        server->inBuffer.clear();
}
#else
bool start(const std::string&)
{
    LOG.write("Capture mode: control socket is not supported on Windows\n");
    return false;
}
void stop() {}
void poll()
{
    applyProfilerCamera();
}
#endif

bool isAllVisible()
{
    return server && server->allVisible;
}

bool skipDraw()
{
    if(!server || !server->pending || server->pending->kind != Pending::Kind::Step || server->pending->drawSteps)
        return false;
    // Draw the frame of the target GF, and draw when the game stops advancing so afterDraw can report it
    return GAMECLIENT.getGFNumber() < server->pending->targetGF && !GAMECLIENT.isPaused() && getView();
}

void afterDraw()
{
    if(const auto shot = graphicsMod::frameProfile::takeShotWish())
    {
        // The frame the profiler measures, to see it (PROFILE_SHOT)
        const auto size = VIDEODRIVER.getWindowSize();
        std::vector<uint8_t> rgba(static_cast<size_t>(size.width) * size.height * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, size.width, size.height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        writePng(*shot, size.width, size.height, rgba);
    }
    if(!server || !server->pending)
        return;
    Pending& pending = *server->pending;
    json::object& res = pending.response;
    try
    {
        if(pending.kind == Pending::Kind::Step)
        {
            // The frame just drawn shows the target GF
            const GameWorldView* view = getView();
            if(!view)
                throw CommandError("game ended while stepping");
            if(GAMECLIENT.getGFNumber() < pending.targetGF)
            {
                // A paused game does not advance anymore (end of a replay)
                if(!GAMECLIENT.isPaused())
                    return;
                throw CommandError(helpers::format("game paused at GF %u before reaching GF %u (end of replay?)",
                                                   GAMECLIENT.getGFNumber(), pending.targetGF));
            }
            addGameInfo(res, *view);
        } else if(pending.kind == Pending::Kind::World)
            captureWorld(res, pending.path, pending.size, pending.maskPath, pending.look);
        else
            captureFrame(res, pending.path, pending.gbufferPath, pending.lookMaskPath);
    } catch(const std::exception& e)
    {
        res["ok"] = false;
        res["error"] = e.what();
    }
    send(res);
    server->pending.reset();
}

} // namespace capture
