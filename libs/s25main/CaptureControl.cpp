// Copyright (C) 2026 s2RttFuture
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureControl.h"
#include "GlobalVars.h"
#include "WindowManager.h"
#include "desktops/dskGameInterface.h"
#include "drivers/VideoDriverWrapper.h"
#include "network/GameClient.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "gameData/GuiConsts.h"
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
            Frame
        } kind;
        json::object response;
        unsigned targetGF = 0;
        /// Step: draw only the frame of the target GF, not the ones in between (fast forward)
        bool drawSteps = true;
        std::string path;
    };

    struct Server
    {
        std::string socketPath;
        int listenFd = -1;
        int clientFd = -1;
        std::string inBuffer;
        std::optional<Pending> pending;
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

    const std::vector<const char*> COMMANDS = {"hello", "status", "pause",  "resume", "step",
                                               "camera", "zoom",  "frame", "quit"};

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
            server->pending = Pending{Pending::Kind::Step, res, target, !draw || draw->as_bool(), {}};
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
        } else if(cmd == "frame")
        {
            const json::value* path = req.if_contains("path");
            if(!path || !path->is_string() || path->as_string().empty())
                throw CommandError("missing 'path'");
            server->pending = Pending{Pending::Kind::Frame, res, 0, true, std::string(path->as_string())};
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
        } else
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
