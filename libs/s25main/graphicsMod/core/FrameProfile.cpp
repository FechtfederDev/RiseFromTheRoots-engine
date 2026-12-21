// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FrameProfile.h"
#include "DevConfig.h"
#include "GlCallCount.h"
#include "GpuTimer.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace graphicsMod::frameProfile {

namespace {

    constexpr unsigned LATENCY = 3; ///< frames until the queries of a frame are read at the earliest
    /// Frames the queries of a frame may stay unavailable before they are dropped (GPU time -1). Without a swap chain
    /// that throttles (offscreen, no vsync) the CPU can run many frames ahead of a busy GPU; a short limit then drops
    /// exactly the frames in which the GPU is the bottleneck.
    constexpr unsigned MAX_LAG = 600;

    constexpr std::array<const char*, NumSections> NAMES = {
      "world",       "t_prep",     "t_draw",     "overlays",   "deco",       "plants",   "edges",      "roads",
      "objects",     "look_begin", "look_setup", "mask_clear", "clear",      "mask",     "look",       "pass0",
      "pass1",       "pass2",      "pass3",      "pass4",      "pass5",      "pass6",    "pass7",      "gui",
      "shadow",      "other",      "m_t_prep",   "m_t_draw",   "m_overlays", "m_deco",   "m_plants",   "m_edges",
      "m_roads",     "m_objects",  "m_shadow",   "m_sprites",  "m_soft",     "m_light",  "o_shadow",   "m_gb_flush",
      "m_gb_margin", "w_refl",     "l_glow",     "c_cloud",    "g_apron",    "balance",  "tl_water",   "tl_ground",
      "tl_snow",     "tl_lava",    "tl_deco",    "tl_plants",  "tl_grass",   "tl_roads", "tl_shadow",  "tl_begin",
      "tl_nodes",    "s_ground",   "s_build",    "s_sharp",    "s_heights",  "s_blur",   "s_received", "s_comp",
      "s_rcv_build"};

    /// The section recorded for a section opened inside the mask pass, -1: none
    int maskSection(int section)
    {
        switch(section)
        {
            case TerrainPrep: return MaskTerrainPrep;
            case TerrainDraw: return MaskTerrainDraw;
            case Overlays: return MaskOverlays;
            case Deco: return MaskDeco;
            case Plants: return MaskPlants;
            case Edges: return MaskEdges;
            case Roads: return MaskRoads;
            case Objects: return MaskObjects;
            case Shadow: return MaskShadow;
            case MaskGBufferFlush:
            case MaskGBufferMargin: return section;
            default: return -1;
        }
    }

    double nowMs()
    {
        using clock = std::chrono::steady_clock;
        return std::chrono::duration<double, std::milli>(clock::now().time_since_epoch()).count();
    }

    struct Stats
    {
        double med = 0., p99 = 0., max = 0., mean = 0.;
    };

    Stats stats(std::vector<double>& v)
    {
        Stats s;
        if(v.empty())
            return s;
        std::sort(v.begin(), v.end());
        s.med = v[v.size() / 2];
        s.p99 = v[std::min(v.size() - 1, static_cast<size_t>(v.size() * 0.99))];
        s.max = v.back();
        double sum = 0.;
        for(double d : v)
            sum += d;
        s.mean = sum / static_cast<double>(v.size());
        return s;
    }

    struct Query
    {
        unsigned id = 0;
        int section = 0;
    };

    struct FrameQueries
    {
        std::vector<Query> queries;
        bool recorded = false; ///< belongs to a frame inside the recording
        unsigned long frame = 0;
    };

    /// One recorded frame for the file of the frames, written once its GPU times are known
    struct Row
    {
        unsigned long frame = 0;
        double t = 0., zoom = 1., settle = 0., time = 0., cpuDraw = 0., swap = 0., gpu = -1.;
        int level = -1;
        int gpuLag = -1; ///< frames from the end of the draw to the read of the GPU times, -1: not read
        bool gpuDone = false;
        std::array<double, NumSections> cpu{}, cpuExclusive{}, gpuSection{};
    };

    struct State
    {
        bool init = false;
        bool on = false;
        bool gpu = false;
        bool gpuChecked = false;
        std::FILE* file = nullptr;
        double interval = 3000., skip = 5000., seconds = 0.;
        int zoomLevel = -1;
        bool zoomSweep = false;
        std::vector<int> zoomLevels; ///< list of levels, each held `hold` ms of the recording
        double hold = 8000.;
        int curLevel = -1;
        double levelSince = 0.;      ///< time of the last change of the wished zoom level
        double panX = 0., panY = 0.; ///< screen px/s
        double lastPan = -1.;
        double panRestX = 0., panRestY = 0.;
        unsigned long panFrame = 0;
        double allKey = 0.;                        ///< ms between presses of the all key, 0: none
        double lastAllKey = -1.;                   ///< time of the last press
        std::optional<std::pair<int, int>> camera; ///< offset of the view still to be set
        std::vector<devConfig::Profile::Input> input;
        size_t nextInput = 0;
        bool inputMoved = false; ///< the mouse is at the point of the next click
        std::string shotFile;    ///< empty: no shot (anymore)
        double zoom = 1.;        ///< zoom factor of the view in this frame

        std::FILE* frames = nullptr;
        bool framesHeader = false;
        unsigned long frameCounter = 0;
        std::deque<Row> rows;

        bool worldSeen = false;
        double firstWorld = -1., recordStart = -1., intervalStart = -1.;
        double frameStart = 0., drawEnd = 0., swapStart = 0., lastEnd = -1.;

        std::vector<double> frame, cpuDraw, swap, other, gpuFrame;
        std::array<std::vector<double>, NumSections> cpu, cpuExclusive, gpuSection;
        std::array<double, NumSections> cpuFrame{}, cpuExclusiveFrame{};
        /// Per open scope (also inside the mask pass) the CPU time of the scopes nested in it
        std::vector<double> nestedMs;
        std::vector<Group> groups;
        void (*quit)() = nullptr;

        // GPU queries
        std::vector<int> stack; ///< sections that are open (nesting)
        int activeSection = -1; ///< section of the running query, -1: none
        unsigned activeQuery = 0;
        FrameQueries current;
        std::deque<FrameQueries> pending; ///< ring of the frames whose queries are not read yet, oldest first
        unsigned long resolved = 0;       ///< last frame whose queries are read or dropped
        int maskDepth = 0;
        bool maskSprites = false; ///< MaskScope records (devConfig PROFILE_MASK_SPRITES)
        /// The terrain hook times its layers (tl_*, isLayerTiming; about 1.5 ms CPU at zoom 0.5)
        bool layers = false;

        /// GL calls per section and zoom level (glCallCount), mean per frame of the frames settled at least 1.5 s after
        /// a zoom change; glTime: also the CPU time inside the calls
        std::FILE* glFile = nullptr;
        bool glTime = false;
        std::array<glCallCount::Counts, NumSections> glFrame{};
        std::vector<int> glStack; ///< sections the calls are counted into, innermost last
        struct GlLevel
        {
            unsigned long frames = 0;
            double zoom = 0.;
            std::array<glCallCount::Counts, NumSections> sum{};
        };
        std::map<int, GlLevel> glLevels;
    };

    void glTarget(State& s)
    {
        if(s.glFile)
            glCallCount::setTarget(&s.glFrame[s.glStack.empty() ? Other : s.glStack.back()]);
    }

    void glPush(State& s, int section)
    {
        if(!s.glFile)
            return;
        s.glStack.push_back(section);
        glTarget(s);
    }

    void glPop(State& s)
    {
        if(!s.glFile || s.glStack.empty())
            return;
        s.glStack.pop_back();
        glTarget(s);
    }

    void glWrite(State& s)
    {
        if(!s.glFile)
            return;
        std::fprintf(s.glFile, "level,zoom,frames,section");
        for(int c = 0; c < glCallCount::NumCategories; c++)
            std::fprintf(s.glFile, ",%s", glCallCount::getName(static_cast<glCallCount::Category>(c)));
        std::fprintf(s.glFile, "\n");
        for(const auto& [level, l] : s.glLevels)
        {
            for(int i = 0; i < NumSections; i++)
            {
                if(l.sum[i][glCallCount::Calls] <= 0.)
                    continue;
                std::fprintf(s.glFile, "%d,%.3f,%lu,%s", level, l.zoom, l.frames, NAMES[i]);
                for(double v : l.sum[i])
                    std::fprintf(s.glFile, ",%.3f", v / static_cast<double>(l.frames));
                std::fprintf(s.glFile, "\n");
            }
        }
        std::fclose(s.glFile);
        s.glFile = nullptr;
        glCallCount::setTarget(nullptr);
    }

    State& st()
    {
        static State s;
        if(!s.init)
        {
            s.init = true;
            const devConfig::Profile& config = devConfig::get().profile;
            if(!config.file.empty())
            {
                s.file = std::fopen(config.file.c_str(), "a");
                s.on = s.file != nullptr;
            }
            s.gpu = config.gpu;
            s.interval = config.intervalS * 1000.;
            s.skip = config.skipS * 1000.;
            s.seconds = config.recordS * 1000.;
            s.panX = config.panX;
            s.panY = config.panY;
            s.hold = config.holdS * 1000.;
            s.allKey = config.allKeyS * 1000.;
            s.camera = config.camera;
            s.input = config.input;
            s.shotFile = config.shotFile;
            s.maskSprites = config.maskSprites;
            s.layers = config.layers;
            s.zoomSweep = config.zoomSweep;
            if(config.zoomLevels.size() == 1)
                s.zoomLevel = config.zoomLevels.front();
            else if(config.zoomLevels.size() > 1)
                s.zoomLevels = config.zoomLevels;
            if(s.on && !config.framesFile.empty())
                s.frames = std::fopen(config.framesFile.c_str(), "w");
            if(s.on && !config.glCountFile.empty())
            {
                s.glFile = std::fopen(config.glCountFile.c_str(), "w");
                s.glTime = config.glTime;
            }
            if(s.on)
                std::fprintf(
                  s.file,
                  "# interval=%.0fs skip=%.0fs gpu=%d; ms per frame (med/p99/max); sections: cpu mean/gpu mean "
                  "per frame (cpu inclusive, gpu exclusive)\n",
                  s.interval / 1000., s.skip / 1000., s.gpu ? 1 : 0);
        }
        return s;
    }

    bool gpuAvailable(State& s)
    {
        if(!s.gpuChecked)
        {
            s.gpuChecked = true;
            // Only times that come without waiting for the driver thread (OpenGL 4.5 query buffer), else none
            if(!gpuTimer::isBuffered())
                s.gpu = false;
        }
        return s.gpu;
    }

    void endQuery(State& s)
    {
        if(s.activeSection < 0)
            return;
        gpuTimer::end(s.activeQuery);
        s.current.queries.push_back({s.activeQuery, s.activeSection});
        s.activeSection = -1;
        s.activeQuery = 0;
    }

    void startQuery(State& s, int section)
    {
        if(!s.gpu)
            return;
        // (gpuTimer: the results are read without waiting for the driver thread)
        s.activeQuery = gpuTimer::begin();
        if(s.activeQuery != gpuTimer::NONE)
            s.activeSection = section;
    }

    /// True when the GPU has finished all queries of the frame (the last one first, it is usually the last to finish)
    bool available(const FrameQueries& fq)
    {
        for(auto it = fq.queries.rbegin(); it != fq.queries.rend(); ++it)
        {
            double ms = 0.;
            if(!gpuTimer::poll(it->id, ms))
                return false;
        }
        return true;
    }

    /// Reads the queries of the frames in the ring that the GPU has finished, oldest first and at the earliest LATENCY
    /// frames later; never waits for the GPU unless `wait` (end of the recording). The queries of a frame that are
    /// still unavailable after MAX_LAG frames are dropped (GPU time -1).
    void collect(State& s, bool wait = false)
    {
        if(wait && !s.pending.empty())
            glFinish();
        while(!s.pending.empty() && (wait || s.pending.size() > LATENCY))
        {
            FrameQueries& fq = s.pending.front();
            const bool ready = available(fq);
            if(!ready && s.frameCounter - fq.frame < MAX_LAG)
                return;
            if(ready && fq.recorded)
            {
                std::array<double, NumSections> sum{};
                double total = 0.;
                for(const Query& q : fq.queries)
                {
                    double ms = 0.;
                    gpuTimer::poll(q.id, ms);
                    sum[q.section] += ms;
                    total += ms;
                }
                for(int i = 0; i < NumSections; i++)
                    s.gpuSection[i].push_back(sum[i]);
                s.gpuFrame.push_back(total);
                for(Row& r : s.rows)
                {
                    if(r.frame != fq.frame)
                        continue;
                    r.gpu = total;
                    r.gpuSection = sum;
                    r.gpuLag = static_cast<int>(s.frameCounter - fq.frame);
                    r.gpuDone = true;
                    break;
                }
            }
            for(const Query& q : fq.queries)
                gpuTimer::release(q.id);
            s.resolved = fq.frame;
            s.pending.pop_front();
        }
    }

    /// Writes the recorded frames whose GPU times are known (all of them with `all`, unknown GPU times as -1)
    void writeRows(State& s, bool all)
    {
        if(!s.frames)
        {
            s.rows.clear();
            return;
        }
        if(!s.framesHeader)
        {
            s.framesHeader = true;
            const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
            GLint viewport[4] = {0, 0, 0, 0};
            glGetIntegerv(GL_VIEWPORT, viewport);
            std::fprintf(s.frames,
                         "# renderer=%s viewport=%dx%d gpu=%d (ms; c_ cpu inclusive, g_ gpu exclusive, p_ groups: cpu "
                         "and gpu exclusive)\n",
                         renderer ? renderer : "?", viewport[2], viewport[3], s.gpu ? 1 : 0);
            std::fprintf(s.frames, "frame,t,zoom_level,zoom,settle,frame_ms,cpu_draw,swap,gpu");
            for(const char* n : NAMES)
                std::fprintf(s.frames, ",c_%s", n);
            for(const char* n : NAMES)
                std::fprintf(s.frames, ",g_%s", n);
            std::fprintf(s.frames, ",gpu_lag");
            for(const Group& g : s.groups)
                std::fprintf(s.frames, ",p_%s_cpu,p_%s_gpu", g.name.c_str(), g.name.c_str());
            std::fprintf(s.frames, "\n");
        }
        while(!s.rows.empty())
        {
            const Row& r = s.rows.front();
            // A row waits until the queries of its frame are read or dropped
            if(!all && s.gpu && r.frame > s.resolved)
                break;
            std::fprintf(s.frames, "%lu,%.1f,%d,%.3f,%.0f,%.3f,%.3f,%.3f,%.3f", r.frame, r.t, r.level, r.zoom, r.settle,
                         r.time, r.cpuDraw, r.swap, r.gpuDone ? r.gpu : -1.);
            for(double v : r.cpu)
                std::fprintf(s.frames, ",%.3f", v);
            for(double v : r.gpuSection)
                std::fprintf(s.frames, ",%.3f", r.gpuDone ? v : -1.);
            std::fprintf(s.frames, ",%d", r.gpuDone ? r.gpuLag : -1);
            for(const Group& g : s.groups)
            {
                double cpu = 0., gpu = 0.;
                for(Section sec : g.sections)
                {
                    cpu += r.cpuExclusive[sec];
                    gpu += r.gpuSection[sec];
                }
                std::fprintf(s.frames, ",%.3f,%.3f", cpu, r.gpuDone ? gpu : -1.);
            }
            std::fprintf(s.frames, "\n");
            s.rows.pop_front();
        }
        if(all)
            std::fflush(s.frames);
    }

    void flush(State& s, double now)
    {
        if(s.frame.empty())
            return;
        const double span = now - s.intervalStart;
        const double fps = s.frame.size() * 1000. / span;
        const Stats f = stats(s.frame), c = stats(s.cpuDraw), w = stats(s.swap), o = stats(s.other),
                    g = stats(s.gpuFrame);
        std::fprintf(s.file,
                     "t=%.1f n=%zu fps=%.1f frame=%.2f/%.2f/%.2f cpu_draw=%.2f/%.2f/%.2f gpu=%.2f/%.2f/%.2f "
                     "swap=%.2f/%.2f/%.2f other=%.2f/%.2f/%.2f",
                     (now - s.recordStart) / 1000., s.frame.size(), fps, f.med, f.p99, f.max, c.med, c.p99, c.max,
                     g.med, g.p99, g.max, w.med, w.p99, w.max, o.med, o.p99, o.max);
        for(int i = 0; i < NumSections; i++)
            std::fprintf(s.file, " %s=%.2f/%.2f", NAMES[i], stats(s.cpu[i]).mean, stats(s.gpuSection[i]).mean);
        for(const Group& g : s.groups)
        {
            double cpu = 0., gpu = 0.;
            for(Section sec : g.sections)
            {
                cpu += stats(s.cpuExclusive[sec]).mean;
                gpu += stats(s.gpuSection[sec]).mean;
            }
            std::fprintf(s.file, " pass:%s=%.2f/%.2f", g.name.c_str(), cpu, gpu);
        }
        for(int i = 0; i < NumSections; i++)
        {
            s.cpu[i].clear();
            s.cpuExclusive[i].clear();
            s.gpuSection[i].clear();
        }
        std::fprintf(s.file, "\n");
        std::fflush(s.file);
        s.frame.clear();
        s.cpuDraw.clear();
        s.swap.clear();
        s.other.clear();
        s.gpuFrame.clear();
        s.intervalStart = now;
    }

} // namespace

bool isOn()
{
    return st().on;
}

bool isLayerTiming()
{
    const State& s = st();
    return s.on && s.layers;
}

void addCpu(Section section, double ms)
{
    State& s = st();
    if(s.on && s.maskDepth == 0)
        s.cpuFrame[section] += ms;
}

bool isGpuTiming()
{
    const State& s = st();
    return s.on && s.gpu;
}

void beginFrame()
{
    State& s = st();
    if(!s.on)
        return;
    s.frameStart = nowMs();
    s.frameCounter++;
    s.cpuFrame.fill(0.);
    s.cpuExclusiveFrame.fill(0.);
    s.nestedMs.clear();
    s.stack.clear();
    s.maskDepth = 0;
    s.current = FrameQueries();
    s.current.recorded = s.recordStart >= 0.;
    s.current.frame = s.frameCounter;
    if(s.glFile)
    {
        glCallCount::install(s.glTime);
        for(auto& c : s.glFrame)
            c.fill(0.);
        s.glStack.clear();
        glTarget(s);
    }
    if(gpuAvailable(s))
        startQuery(s, Other);
}

void endDraw()
{
    State& s = st();
    if(!s.on)
        return;
    s.drawEnd = nowMs();
    if(s.glFile)
        glCallCount::setTarget(nullptr);
    endQuery(s);
    s.pending.push_back(std::move(s.current));
    s.current = FrameQueries();
    collect(s);
    s.swapStart = nowMs();
}

namespace {
    void (*frameListener)() = nullptr;
} // namespace

void setFrameListener(void (*listener)())
{
    frameListener = listener;
}

void endFrame()
{
    if(frameListener)
        frameListener();
    State& s = st();
    if(!s.on)
        return;
    const double now = nowMs();
    if(!s.worldSeen)
    {
        if(s.cpuFrame[World] > 0.)
        {
            s.worldSeen = true;
            s.firstWorld = now;
        }
        s.lastEnd = now;
        return;
    }
    if(s.recordStart < 0.)
    {
        if(now - s.firstWorld >= s.skip)
            s.recordStart = s.intervalStart = now;
        s.lastEnd = now;
        return;
    }
    const double cpu = s.drawEnd - s.frameStart;
    const double swap = now - s.swapStart;
    const double frame = now - s.lastEnd;
    s.frame.push_back(frame);
    s.cpuDraw.push_back(cpu);
    s.swap.push_back(swap);
    s.other.push_back(frame - cpu - swap);
    for(int i = 0; i < NumSections; i++)
    {
        s.cpu[i].push_back(s.cpuFrame[i]);
        s.cpuExclusive[i].push_back(s.cpuExclusiveFrame[i]);
    }
    if(s.frames)
    {
        Row r;
        r.frame = s.frameCounter;
        r.t = now - s.recordStart;
        r.level = s.curLevel;
        r.zoom = s.zoom;
        r.settle = now - s.levelSince;
        r.time = frame;
        r.cpuDraw = cpu;
        r.swap = swap;
        r.cpu = s.cpuFrame;
        r.cpuExclusive = s.cpuExclusiveFrame;
        s.rows.push_back(r);
        writeRows(s, false);
    }
    if(s.glFile && now - s.levelSince >= 1500.)
    {
        State::GlLevel& l = s.glLevels[s.curLevel];
        l.frames++;
        l.zoom = s.zoom;
        for(int i = 0; i < NumSections; i++)
            for(int c = 0; c < glCallCount::NumCategories; c++)
                l.sum[i][c] += s.glFrame[i][c];
    }
    s.lastEnd = now;
    if(now - s.intervalStart >= s.interval)
        flush(s, now);
    if(s.seconds > 0. && now - s.recordStart >= s.seconds)
    {
        // End of the recording: wait for the GPU once, so that the last frames get their GPU times as well
        collect(s, true);
        writeRows(s, true);
        flush(s, now);
        glWrite(s);
        std::fprintf(s.file, "# done\n");
        std::fflush(s.file);
        if(s.quit)
            s.quit();
    }
}

std::optional<ZoomWish> getZoomWish()
{
    State& s = st();
    if(!s.on || !s.worldSeen)
        return std::nullopt;
    if(s.zoomSweep)
    {
        // (levels 0..6 and back: 0 1 2 3 4 5 6 5 4 3 2 1, every 4 s)
        const long step = static_cast<long>((nowMs() - s.firstWorld) / 4000.);
        const long k = step % 12;
        return ZoomWish{static_cast<unsigned>(k <= 6 ? k : 12 - k), true};
    }
    int level = s.zoomLevel;
    if(!s.zoomLevels.empty())
    {
        const double since = s.recordStart < 0. ? 0. : nowMs() - s.recordStart;
        const auto k = std::min(static_cast<size_t>(since / s.hold), s.zoomLevels.size() - 1);
        level = s.zoomLevels[k];
    }
    if(level < 0)
        return std::nullopt;
    if(level != s.curLevel)
    {
        s.curLevel = level;
        s.levelSince = nowMs();
    }
    return ZoomWish{static_cast<unsigned>(level), false};
}

bool takeAllKeyWish()
{
    State& s = st();
    if(!s.on || !s.worldSeen || s.allKey <= 0.)
        return false;
    const double now = nowMs();
    if(now - (s.lastAllKey < 0. ? s.firstWorld : s.lastAllKey) < s.allKey)
        return false;
    s.lastAllKey = now;
    return true;
}

namespace {
    /// The first input waits until the wishes of camera and zoom are applied and drawn
    constexpr double INPUT_START_MS = 1000.;
    /// Time between two inputs: a window opened by one is there for the next
    constexpr double INPUT_STEP_MS = 300.;
    /// Time from the move of the mouse to the click: the world view has drawn the point under the mouse by then
    constexpr double INPUT_MOVE_MS = 150.;
    /// The shot waits until the state the last input caused is drawn
    constexpr double SHOT_DELAY_MS = 500.;

    /// Time of the input with this index from the first world frame
    double getInputTime(size_t index) { return INPUT_START_MS + INPUT_STEP_MS * static_cast<double>(index); }
} // namespace

std::optional<std::pair<int, int>> takeCameraWish()
{
    State& s = st();
    if(!s.on || !s.worldSeen)
        return std::nullopt;
    return std::exchange(s.camera, std::nullopt);
}

std::optional<InputWish> takeInputWish()
{
    State& s = st();
    if(!s.on || !s.worldSeen || s.nextInput >= s.input.size() || nowMs() - s.firstWorld < getInputTime(s.nextInput))
        return std::nullopt;
    const devConfig::Profile::Input& item = s.input[s.nextInput];
    using Kind = devConfig::Profile::Input::Kind;
    if(item.kind == Kind::Click && !s.inputMoved)
    {
        s.inputMoved = true;
        return InputWish{InputWish::Kind::Move, 0, item.x, item.y};
    }
    if(item.kind == Kind::Click && nowMs() - s.firstWorld < getInputTime(s.nextInput) + INPUT_MOVE_MS)
        return std::nullopt;
    s.inputMoved = false;
    ++s.nextInput;
    switch(item.kind)
    {
        case Kind::Click: return InputWish{InputWish::Kind::Click, 0, item.x, item.y};
        case Kind::Escape: return InputWish{InputWish::Kind::Escape, 0, 0, 0};
        case Kind::Key: return InputWish{InputWish::Kind::Key, item.key, 0, 0};
    }
    return std::nullopt;
}

std::optional<std::string> takeShotWish()
{
    State& s = st();
    if(!s.on || !s.worldSeen || s.shotFile.empty())
        return std::nullopt;
    const double due = s.input.empty() ? getInputTime(0) : getInputTime(s.input.size() - 1) + SHOT_DELAY_MS;
    if(nowMs() - s.firstWorld < due)
        return std::nullopt;
    return std::exchange(s.shotFile, std::string());
}

std::optional<PanWish> getPanWish(float zoom)
{
    State& s = st();
    if(!s.on || !s.worldSeen || s.panFrame == s.frameCounter)
        return std::nullopt;
    s.panFrame = s.frameCounter;
    s.zoom = zoom;
    if(s.panX == 0. && s.panY == 0.)
        return std::nullopt;
    const double now = nowMs();
    const double dt = s.lastPan < 0. ? 0. : std::min(now - s.lastPan, 100.);
    s.lastPan = now;
    const double dir = static_cast<long>((now - s.firstWorld) / 3000.) % 2 == 0 ? 1. : -1.;
    // Screen pixels to pixels of the world, the remainder is kept for the next frame
    const double scale = dir * dt / 1000. / std::max(zoom, 0.1f);
    s.panRestX += s.panX * scale;
    s.panRestY += s.panY * scale;
    const PanWish wish{static_cast<int>(std::lround(s.panRestX)), static_cast<int>(std::lround(s.panRestY))};
    s.panRestX -= wish.dx;
    s.panRestY -= wish.dy;
    return wish;
}

void setGroups(std::vector<Group> groups)
{
    st().groups = std::move(groups);
}

void setQuit(void (*quit)())
{
    st().quit = quit;
}

Scope::Scope(Section section) : section_(section)
{
    State& s = st();
    if(!s.on)
    {
        section_ = -1;
        return;
    }
    if(s.maskDepth > 0)
    {
        // Inside the mask pass: CPU only, into the section of the mask pass
        section_ = maskSection(section);
        inner_ = true;
        if(section_ >= 0)
        {
            start_ = nowMs();
            s.nestedMs.push_back(0.);
            glPush(s, section_);
        }
        return;
    }
    start_ = nowMs();
    s.nestedMs.push_back(0.);
    glPush(s, section);
    if(s.gpu && s.activeSection >= 0)
    {
        endQuery(s);
        startQuery(s, section);
    }
    s.stack.push_back(section);
    if(section == MaskPass)
        s.maskDepth++;
}

Scope::~Scope()
{
    if(section_ < 0)
        return;
    State& s = st();
    const double ms = nowMs() - start_;
    s.cpuFrame[section_] += ms;
    glPop(s);
    // Exclusive: without the scopes nested in this one, which count for the scope around it
    if(!s.nestedMs.empty())
    {
        s.cpuExclusiveFrame[section_] += ms - s.nestedMs.back();
        s.nestedMs.pop_back();
        if(!s.nestedMs.empty())
            s.nestedMs.back() += ms;
    }
    if(inner_)
        return;
    if(section_ == MaskPass)
        s.maskDepth--;
    s.stack.pop_back();
    if(s.gpu && s.activeSection >= 0)
    {
        endQuery(s);
        startQuery(s, s.stack.empty() ? Other : s.stack.back());
    }
}

MaskScope::MaskScope(Section section)
{
    State& s = st();
    if(s.on && (s.maskSprites || s.glFile) && s.maskDepth > 0)
    {
        section_ = section;
        if(s.maskSprites)
            start_ = nowMs();
        glPush(s, section);
    }
}

MaskScope::~MaskScope()
{
    if(section_ < 0)
        return;
    State& s = st();
    if(s.maskSprites)
        s.cpuFrame[section_] += nowMs() - start_;
    glPop(s);
}

} // namespace graphicsMod::frameProfile
