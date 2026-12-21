// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FrameStats.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <boost/format.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

namespace graphicsMod::frameStats {

namespace {
    /// Zoom factors closer than this are written as one
    constexpr float SAME_ZOOM = 0.005f;

    double nowMs()
    {
        using clock = std::chrono::steady_clock;
        return std::chrono::duration<double, std::milli>(clock::now().time_since_epoch()).count();
    }

    struct State
    {
        Report report;
        /// End of the frame before (ms of nowMs), < 0: none with the world drawn
        double lastEnd = -1.;
        /// Start of the view of the world drawn now (< 0: none) and the CPU time of the views of this frame
        double worldBegin = -1.;
        double worldMs = 0.;
        bool worldDrawn = false;
        /// endFrame and writeReport are called at the end of each frame and when the GL context is released
        bool isListening = false;
        /// The GL context whose driver is in the log (glContext::getId, 0: none)
        unsigned driverContext = 0;
    };
    /// (an object of the namespace: it still exists when the GL context is released at the end of the program, before
    /// the log)
    State stats;
    void writeReport(bool contextCurrent);
    State& state()
    {
        if(!stats.isListening)
        {
            stats.isListening = true;
            graphicsMod::frameProfile::setFrameListener(endFrame);
            graphicsMod::glContext::addReleaser(writeReport);
        }
        return stats;
    }

    /// Vendor, GPU and version of the GL driver in the log, so that reports of drawing errors say which one drew
    void writeDriver()
    {
        const auto glText = [](GLenum name) {
            const auto* text = glGetString ? reinterpret_cast<const char*>(glGetString(name)) : nullptr;
            return std::string(text ? text : "?");
        };
        LOG.write("OpenGL driver: %1% | %2% | %3% | GLSL %4%\n") % glText(GL_VENDOR) % glText(GL_RENDERER)
          % glText(GL_VERSION) % glText(GL_SHADING_LANGUAGE_VERSION);
    }

    /// Writes the frames so far, if they cover at least minSeconds, and starts anew
    void flush(State& s, double minSeconds)
    {
        if(s.report.seconds >= minSeconds && !s.report.frameMs.empty())
            LOG.write("%1%\n") % formatReport(std::move(s.report));
        s.report = Report();
        s.lastEnd = -1.;
    }
    void writeReport(bool /*contextCurrent*/) { flush(state(), MIN_REPORT_SECONDS); }

    /// Value at this share of the sorted values (nearest rank), values not empty
    float percentile(std::vector<float>& values, double share)
    {
        const auto rank = static_cast<std::size_t>(std::ceil(share * static_cast<double>(values.size())));
        const auto it = values.begin() + static_cast<std::ptrdiff_t>(std::max<std::size_t>(rank, 1) - 1);
        std::nth_element(values.begin(), it, values.end());
        return *it;
    }
} // namespace

void beginWorld(const float zoom, const bool newLook)
{
    State& s = state();
    if(s.driverContext != glContext::getId())
    {
        s.driverContext = glContext::getId();
        writeDriver();
    }
    if(!s.report.frameMs.empty() && newLook != s.report.newLook)
    {
        flush(s, MIN_REPORT_SECONDS);
        s.worldMs = 0.;
    }
    s.worldBegin = nowMs();
    if(!s.worldDrawn && s.report.frameMs.empty())
    {
        s.report.zoomMin = s.report.zoomMax = zoom;
        s.report.newLook = newLook;
    }
    s.report.zoomMin = std::min(s.report.zoomMin, zoom);
    s.report.zoomMax = std::max(s.report.zoomMax, zoom);
    s.worldDrawn = true;
}

void endWorld()
{
    State& s = state();
    if(s.worldBegin < 0.)
        return;
    s.worldMs += nowMs() - s.worldBegin;
    s.worldBegin = -1.;
}

void endFrame()
{
    State& s = state();
    const double now = nowMs();
    if(!s.worldDrawn)
    {
        flush(s, MIN_REPORT_SECONDS);
        return;
    }
    if(s.lastEnd >= 0.)
    {
        s.report.frameMs.push_back(static_cast<float>(now - s.lastEnd));
        s.report.worldMs.push_back(static_cast<float>(s.worldMs));
        s.report.seconds += (now - s.lastEnd) / 1000.;
    }
    s.lastEnd = now;
    s.worldMs = 0.;
    s.worldDrawn = false;
    if(s.report.seconds >= REPORT_SECONDS)
    {
        flush(s, REPORT_SECONDS);
        s.lastEnd = now;
    }
}

std::string formatReport(Report report)
{
    if(report.frameMs.empty() || report.seconds <= 0.)
        return std::string();
    const std::string zoom = report.zoomMax - report.zoomMin < SAME_ZOOM ?
                               (boost::format("%.2f") % report.zoomMin).str() :
                               (boost::format("%.2f-%.2f") % report.zoomMin % report.zoomMax).str();
    const std::size_t frames = report.frameMs.size();
    const float frameMax = *std::max_element(report.frameMs.begin(), report.frameMs.end());
    return (boost::format(
              "Frame times at zoom %1%, new look %2%, over %3$.0f s (%4% frames): %5$.1f fps, frame median "
              "%6$.1f ms, 95%% %7$.1f ms, max %8$.1f ms; drawing the world median %9$.1f ms, 95%% %10$.1f ms")
            % zoom % (report.newLook ? "on" : "off") % report.seconds % frames
            % (static_cast<double>(frames) / report.seconds) % percentile(report.frameMs, 0.5)
            % percentile(report.frameMs, 0.95) % frameMax % percentile(report.worldMs, 0.5)
            % percentile(report.worldMs, 0.95))
      .str();
}

} // namespace graphicsMod::frameStats
