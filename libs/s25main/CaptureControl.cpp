// Copyright (C) 2026 s2RttFuture
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureControl.h"
#include "CaptureMask.h"
#include "GamePlayer.h"
#include "GlobalVars.h"
#include "RttrForeachPt.h"
#include "WindowManager.h"
#include "desktops/dskGameInterface.h"
#include "drivers/VideoDriverWrapper.h"
#include "network/GameClient.h"
#include "nodeObjs/noFighting.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "gameData/GuiConsts.h"
#include "gameData/NationConsts.h"
#include "gameData/WorldDescription.h"
#include "gameTypes/RoadBuildState.h"
#include "helpers/format.hpp"
#include "s25util/Log.h"
#include <boost/json.hpp>
// Header-only Boost.JSON: compiled into this translation unit only
#include <boost/json/src.hpp>
#include <glad/glad.h>
#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>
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

    struct Pending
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

    /// Writes an RGB PNG. rgba holds the rows bottom-up as returned by glReadPixels.
    void writePng(const std::string& path, unsigned width, unsigned height, const std::vector<uint8_t>& rgba)
    {
        // Scanlines top-down with filter type 1 (Sub): smaller files, still cheap
        const size_t stride = 1 + width * 3;
        std::vector<uint8_t> raw(stride * height);
        for(unsigned y = 0; y < height; y++)
        {
            const uint8_t* src = &rgba[static_cast<size_t>(height - 1 - y) * width * 4];
            uint8_t* dst = &raw[y * stride];
            dst[0] = 1;
            for(unsigned x = 0; x < width; x++)
            {
                for(unsigned c = 0; c < 3; c++)
                {
                    const uint8_t left = x ? src[(x - 1) * 4 + c] : 0;
                    dst[1 + x * 3 + c] = static_cast<uint8_t>(src[x * 4 + c] - left);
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
        header.insert(header.end(), {8, 2, 0, 0, 0}); // 8 bit, RGB, deflate, adaptive filter, no interlace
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

    /// Framebuffer objects (GL 3.0 / ARB_framebuffer_object, EXT as fallback). glad is generated for OpenGL 2.0
    /// without them, so they are loaded here on first use.
    namespace fbo {
        constexpr GLenum FRAMEBUFFER = 0x8D40;
        constexpr GLenum RENDERBUFFER = 0x8D41;
        constexpr GLenum COLOR_ATTACHMENT0 = 0x8CE0;
        constexpr GLenum FRAMEBUFFER_COMPLETE = 0x8CD5;
        constexpr GLenum FRAMEBUFFER_BINDING = 0x8CA6;

        void(APIENTRYP genFramebuffers)(GLsizei, GLuint*) = nullptr;
        void(APIENTRYP deleteFramebuffers)(GLsizei, const GLuint*) = nullptr;
        void(APIENTRYP bindFramebuffer)(GLenum, GLuint) = nullptr;
        GLenum(APIENTRYP checkFramebufferStatus)(GLenum) = nullptr;
        void(APIENTRYP framebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint) = nullptr;
        void(APIENTRYP genRenderbuffers)(GLsizei, GLuint*) = nullptr;
        void(APIENTRYP deleteRenderbuffers)(GLsizei, const GLuint*) = nullptr;
        void(APIENTRYP bindRenderbuffer)(GLenum, GLuint) = nullptr;
        void(APIENTRYP renderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei) = nullptr;

        template<typename T>
        bool load(T& fn, const std::string& name)
        {
            void* ptr = VIDEODRIVER.loadExtension(name);
            if(!ptr)
                ptr = VIDEODRIVER.loadExtension(name + "EXT");
            fn = reinterpret_cast<T>(ptr);
            return ptr != nullptr;
        }

        bool loadAll()
        {
            static const bool loaded =
              load(genFramebuffers, "glGenFramebuffers") && load(deleteFramebuffers, "glDeleteFramebuffers")
              && load(bindFramebuffer, "glBindFramebuffer") && load(checkFramebufferStatus, "glCheckFramebufferStatus")
              && load(framebufferRenderbuffer, "glFramebufferRenderbuffer")
              && load(genRenderbuffers, "glGenRenderbuffers") && load(deleteRenderbuffers, "glDeleteRenderbuffers")
              && load(bindRenderbuffer, "glBindRenderbuffer") && load(renderbufferStorage, "glRenderbufferStorage");
            return loaded;
        }

        /// Offscreen target for the world, kept between requests and recreated when the size changes
        struct Target
        {
            GLuint framebuffer = 0;
            GLuint colorBuffer = 0;
            Extent size;
        };
        Target target;

        void bindTarget(const Extent& size)
        {
            if(!loadAll())
                throw CommandError("OpenGL framebuffer objects are not available");
            if(target.framebuffer && target.size != size)
            {
                deleteFramebuffers(1, &target.framebuffer);
                deleteRenderbuffers(1, &target.colorBuffer);
                target = Target{};
            }
            if(!target.framebuffer)
            {
                genFramebuffers(1, &target.framebuffer);
                genRenderbuffers(1, &target.colorBuffer);
                bindRenderbuffer(RENDERBUFFER, target.colorBuffer);
                renderbufferStorage(RENDERBUFFER, GL_RGBA8, size.x, size.y);
                bindFramebuffer(FRAMEBUFFER, target.framebuffer);
                framebufferRenderbuffer(FRAMEBUFFER, COLOR_ATTACHMENT0, RENDERBUFFER, target.colorBuffer);
                target.size = size;
            } else
                bindFramebuffer(FRAMEBUFFER, target.framebuffer);
            if(checkFramebufferStatus(FRAMEBUFFER) != FRAMEBUFFER_COMPLETE)
            {
                bindFramebuffer(FRAMEBUFFER, 0);
                throw CommandError("framebuffer object is incomplete");
            }
        }
    } // namespace fbo

    /// Draws only the game world (no UI, no mouse cursor, no road building) into an offscreen buffer of the given
    /// size, independent of the window size. The current camera offset is the top left corner of the image.
    /// Returns the pixels bottom-up as RGBA.
    std::vector<uint8_t> renderWorld(GameWorldView& view, const Extent& size, bool mask = false)
    {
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
            captureMask::begin(playerColors);
            view.draw(road, MapPoint::invalid(), false);
            captureMask::end();
        } else
            view.draw(road, MapPoint::invalid(), false);
        view.setPos(oldPos);
        view.resize(oldSize);

        std::vector<uint8_t> rgba(static_cast<size_t>(size.x) * size.y * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());

        // Restore the state of the window frame
        fbo::bindFramebuffer(fbo::FRAMEBUFFER, static_cast<GLuint>(prevFramebuffer));
        const auto windowSize = VIDEODRIVER.getWindowSize();
        glViewport(0, 0, windowSize.width, windowSize.height);
        glScissor(0, 0, windowSize.width, windowSize.height);
        glEnable(GL_SCISSOR_TEST);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        return rgba;
    }

    void captureWorld(json::object& res, const std::string& path, const Extent& size, const std::string& maskPath)
    {
        GameWorldView* view = getView();
        if(!view)
            throw CommandError("game ended");
        writePng(path, size.x, size.y, renderWorld(*view, size));
        res["path"] = path;
        if(!maskPath.empty())
        {
            writePng(maskPath, size.x, size.y, renderWorld(*view, size, true));
            res["mask"] = maskPath;
        }
        res["size"] = toArray(size.x, size.y);
        addGameInfo(res, *view);
    }

    void captureFrame(json::object& res, const std::string& path)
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

    const std::vector<const char*> COMMANDS = {"hello", "status", "pause", "resume", "step", "camera",
                                               "zoom",  "fow",    "frame", "world",  "quit"};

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
                    players.push_back(json::object{
                      {"id", i},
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
            const unsigned target = GAMECLIENT.getGFNumber() + static_cast<unsigned>(n);
            GAMECLIENT.setCaptureHold(target);
            server->pending = Pending{Pending::Kind::Step, res, target, !draw || draw->as_bool(), {}, {}, {}};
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
            const int level = getInt(req, "level");
            if(level < 0 || level >= static_cast<int>(ZOOM_FACTORS.size()))
                throw CommandError("'level' must be in [0, " + std::to_string(ZOOM_FACTORS.size() - 1) + "]");
            view.setZoomFactor(ZOOM_FACTORS[level], false);
            res["zoom"] = ZOOM_FACTORS[level];
            res["zoom_level"] = level;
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
        } else if(cmd == "frame")
        {
            const json::value* path = req.if_contains("path");
            if(!path || !path->is_string() || path->as_string().empty())
                throw CommandError("missing 'path'");
            server->pending = Pending{Pending::Kind::Frame, res, 0, true, std::string(path->as_string()), {}, {}};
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
            server->pending =
              Pending{Pending::Kind::World, res, 0, true, std::string(path->as_string()), size, maskPath};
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
    server.reset();
}

void poll()
{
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
void poll() {}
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
            captureWorld(res, pending.path, pending.size, pending.maskPath);
        else
            captureFrame(res, pending.path);
    } catch(const std::exception& e)
    {
        res["ok"] = false;
        res["error"] = e.what();
    }
    send(res);
    server->pending.reset();
}

} // namespace capture
