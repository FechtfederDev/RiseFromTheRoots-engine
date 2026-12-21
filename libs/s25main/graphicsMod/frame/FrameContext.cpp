// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/frame/FrameContext.h"
#include "RTTR_Assert.h"
#include "graphicsMod/GameTime.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "gameData/GuiConsts.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace graphicsMod::frame {

namespace {
    constexpr float RADIANS_PER_DEGREE = math::PI / 180.f;
    /// Names of the shear in the GLSL library of the sun (core/glsl/sun.glsl)
    constexpr const char* GLSL_SUN_X = "GRAPHICS_MOD_SUN_X";
    constexpr const char* GLSL_SUN_Y = "GRAPHICS_MOD_SUN_Y";

    // (the settings are looked up by their keys: the measured sun without them)
    int getAzimuthSetting()
    {
        static const reg::Entry* const entry = reg::find("sun_azimuth");
        return entry ? reg::value(reg::keyOf(*entry)) : SUN_AZIMUTH_DEG;
    }
    int getElevationSetting()
    {
        static const reg::Entry* const entry = reg::find("sun_elevation");
        return entry ? reg::value(reg::keyOf(*entry)) : SUN_ELEVATION_DEG;
    }
    /// Number of a sun by its angles (elevations below 100 degrees)
    constexpr unsigned toKey(const int azimuthDeg, const int elevationDeg)
    {
        return (static_cast<unsigned>(azimuthDeg) * 100u) + static_cast<unsigned>(elevationDeg);
    }

    /// Value of a #define of the GLSL library: a float literal with a point (GLSL 1.20 converts no int), in brackets if
    /// negative (it follows a minus there)
    std::string toGlsl(const float value)
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::fixed << std::setprecision(7) << value;
        return value < 0.f ? "(" + out.str() + ")" : out.str();
    }
} // namespace

Sun getSun(const int azimuthDeg, const int elevationDeg)
{
    Sun sun;
    if(azimuthDeg != SUN_AZIMUTH_DEG)
    {
        // Turned clockwise as seen from above on the ground plane (x right, y towards the back: screen y up times
        // GROUND_Y_SCALE)
        const float turn = static_cast<float>(azimuthDeg - SUN_AZIMUTH_DEG) * RADIANS_PER_DEGREE;
        const float c = std::cos(turn), s = std::sin(turn);
        const float groundY = SUN_Y * GROUND_Y_SCALE;
        sun.x = (SUN_X * c) + (groundY * s);
        sun.y = ((groundY * c) - (SUN_X * s)) / GROUND_Y_SCALE;
    }
    const float scale = getSunLengthScale(elevationDeg);
    sun.x *= scale;
    sun.y *= scale;
    return sun;
}

Sun getSun()
{
    // (asked many times per frame: computed again only when the settings change)
    static int azimuth = SUN_AZIMUTH_DEG, elevation = SUN_ELEVATION_DEG;
    static Sun sun;
    if(azimuth != getAzimuthSetting() || elevation != getElevationSetting())
    {
        azimuth = getAzimuthSetting();
        elevation = getElevationSetting();
        sun = getSun(azimuth, elevation);
    }
    return sun;
}

float getSunLengthScale(const int elevationDeg)
{
    RTTR_Assert(elevationDeg > 0 && elevationDeg < 90);
    if(elevationDeg == SUN_ELEVATION_DEG)
        return 1.f;
    return std::tan(static_cast<float>(SUN_ELEVATION_DEG) * RADIANS_PER_DEGREE)
           / std::tan(static_cast<float>(elevationDeg) * RADIANS_PER_DEGREE);
}

float getSunLengthScale()
{
    return getSunLengthScale(getElevationSetting());
}

unsigned getSunKey()
{
    return toKey(getAzimuthSetting(), getElevationSetting());
}

std::array<float, 2> getSunOnScreen()
{
    const Sun sun = getSun();
    const float n = std::hypot(sun.x, sun.y);
    return {{-sun.x / n, sun.y / n}};
}

std::array<float, 2> getSunOnGround()
{
    const Sun sun = getSun();
    const float y = GROUND_Y_SCALE * sun.y;
    const float n = std::hypot(sun.x, y);
    return {{-sun.x / n, y / n}};
}

std::array<float, 3> getSunLight(const float yScale) noexcept
{
    // (per unit of height the shadow lies (x, -yScale * y) of the sun away on the ground)
    const Sun sun = getSun();
    const std::array<float, 3> v = {{-sun.x, yScale * sun.y, 1.f}};
    const float k = 1.f / std::sqrt((v[0] * v[0]) + (v[1] * v[1]) + (v[2] * v[2]));
    return {{v[0] * k, v[1] * k, v[2] * k}};
}

unsigned getPatternCells(const float mapPx, const float cellPx)
{
    RTTR_Assert(cellPx > 0.f);
    return std::max(1u, static_cast<unsigned>(std::lround(std::max(mapPx, 0.f) / cellPx)));
}

double getWindSeconds()
{
    if(reg::value(reg::Key::cloud_shadow_still) != 0)
        return 0.;
    if(devConfig::isReproducible())
        return gameTime::getSeconds();
    // Seconds of the wall clock since the wind is first asked for
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

bool FrameContext::isLookAvailable() const
{
    return lookLoaded || (reg::value(reg::Key::shaders) != 0);
}

float getFarViewExponent(const int stage)
{
    return static_cast<float>(std::max(stage, 0)) * FAR_VIEW_EXPONENT_STEP;
}

float getFarViewOnset(const int stage)
{
    return std::pow(FAR_VIEW_ONSET_STEP, static_cast<float>(stage - FAR_VIEW_MIDDLE_ONSET_STAGE));
}

FarViewRange getFarViewRange(const float screenPerView, const float screenArea, const float exponent, const float onset)
{
    RTTR_Assert(screenPerView > 0.f && onset > 0.f);
    const float ratio = screenArea > 0.f ? FAR_VIEW_REFERENCE_AREA / screenArea : 1.f;
    FarViewRange range;
    range.start = FAR_VIEW_START_ZOOM * onset / (screenPerView * std::pow(ratio, exponent));
    range.full = std::min(ZOOM_FACTORS.front() * FAR_VIEW_FULL_AHEAD, range.start / FAR_VIEW_MIN_RANGE);
    return range;
}

FarViewRange getFarViewGlowRange(const FarViewRange& range)
{
    FarViewRange glow;
    glow.start = range.start * FAR_VIEW_GLOW_LEAD;
    glow.full = range.full * FAR_VIEW_GLOW_LEAD;
    return glow;
}

float getFarViewShare(const float zoom, const FarViewRange& range)
{
    RTTR_Assert(range.full > 0.f && range.start > range.full);
    if(zoom <= range.full)
        return 1.f;
    if(zoom >= range.start)
        return 0.f;
    return math::smoothstep(std::log(range.start), std::log(range.full), std::log(zoom));
}

namespace {
    /// Stage of the far view in a view of the far view: the strongest stage of map_look
    constexpr unsigned FAR_VIEW_BLUEPRINT_STAGE = 3;

    /// Stage of the far view far out while the views are on and none is chosen: the stage of map_look that leaves out
    /// the effects only, the world keeps its colours and is drawn without the mask pass and the shadows that
    /// are hardly seen far out
    constexpr unsigned FAR_ZOOM_EFFECTS_STAGE = 1;

    /// Value of a switch looked up by its key, fallback without it (the far view has no effect then)
    int valueOf(const reg::Entry* entry, const int fallback)
    {
        return entry ? reg::value(reg::keyOf(*entry)) : fallback;
    }

    /// Stage of the setting map_look (0 without it)
    int mapLookStage()
    {
        static const reg::Entry* const stage = reg::find("map_look");
        return std::max(valueOf(stage, 0), 0);
    }

    /// Setting far_zoom_shadows (All without it)
    FarZoomShadows getFarZoomShadows()
    {
        static const reg::Entry* const entry = reg::find("far_zoom_shadows");
        constexpr int last = static_cast<int>(FarZoomShadows::GroundOnly);
        return static_cast<FarZoomShadows>(std::clamp(valueOf(entry, 0), 0, last));
    }

    /// The views are on, none is chosen, the map look is on and far_zoom_shadows keeps less than all: far out the
    /// effects are left out, over the zooms of the far zoom simplification
    bool leavesOutEffectsOnly()
    {
        return getFarViewHooks().isEnabled() && !getFarViewHooks().showsView() && mapLookStage() > 0
               && getFarZoomShadows() != FarZoomShadows::All;
    }

    /// Share a feature of the far zoom simplification keeps at zoom: 1 from FAR_ZOOM_FADE in, 0 from FAR_ZOOM_GONE out,
    /// smooth in between
    float getFarZoomKeep(const float zoom)
    {
        if(zoom >= FAR_ZOOM_FADE)
            return 1.f;
        const float t = std::clamp((zoom - FAR_ZOOM_GONE) / (FAR_ZOOM_FADE - FAR_ZOOM_GONE), 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }
} // namespace

unsigned FrameContext::farViewStage() const
{
    // A view takes the whole map at every zoom, at the strongest stage; the views on, none chosen is the map as it is,
    // the zoom starts no view, only its effects are left out far out (leavesOutEffectsOnly)
    if(getFarViewHooks().isEnabled())
    {
        if(getFarViewHooks().showsView())
            return FAR_VIEW_BLUEPRINT_STAGE;
        return leavesOutEffectsOnly() ? FAR_ZOOM_EFFECTS_STAGE : 0;
    }
    return static_cast<unsigned>(mapLookStage());
}

FarZoomShadows FrameContext::farZoomShadows() const
{
    return leavesOutEffectsOnly() ? getFarZoomShadows() : FarZoomShadows::All;
}

FarViewRange FrameContext::farViewRange() const
{
    // (the switches are looked up by their keys: their defaults without them)
    static const reg::Entry* const exponent = reg::find("map_look_exponent");
    static const reg::Entry* const onset = reg::find("map_look_onset");
    return getFarViewRange(world.screenPerView, world.screenArea,
                           getFarViewExponent(valueOf(exponent, FAR_VIEW_DEFAULT_EXPONENT_STAGE)),
                           getFarViewOnset(valueOf(onset, FAR_VIEW_MIDDLE_ONSET_STAGE)));
}

float FrameContext::farViewShare() const
{
    if(leavesOutEffectsOnly())
        return 1.f - getFarZoomKeep(world.zoom);
    if(getFarViewHooks().isEnabled())
        return getFarViewHooks().showsView() ? 1.f : 0.f;
    return farViewStage() == 0 ? 0.f : getFarViewShare(world.zoom, farViewRange());
}

float FrameContext::farViewGlowShare() const
{
    if(getFarViewHooks().isEnabled())
        return getFarViewHooks().showsView() ? 1.f : 0.f;
    if(farViewStage() == 0)
        return 0.f;
    return getFarViewShare(world.zoom, getFarViewGlowRange(farViewRange()));
}

float FrameContext::farZoomKeep(unsigned level) const
{
    // (leaving out the effects only, the features follow the far zoom simplification as without the far view)
    if(farViewStage() > 0 && !leavesOutEffectsOnly())
        return farViewKeep();
    // (the switch is looked up by its key: without it, e.g. after it was removed, nothing is simplified)
    static const reg::Entry* const entry = reg::find("far_zoom_lod");
    if(!entry || world.zoom >= FAR_ZOOM_FADE || reg::value(reg::keyOf(*entry)) < static_cast<int>(level))
        return 1.f;
    return getFarZoomKeep(world.zoom);
}

namespace detail {
    FrameContext& edit()
    {
        static FrameContext context;
        return context;
    }

    void followSun()
    {
        static unsigned shown = toKey(SUN_AZIMUTH_DEG, SUN_ELEVATION_DEG);
        const unsigned key = getSunKey();
        if(key == shown)
            return;
        shown = key;
        // (the measured sun is the text of the file)
        const bool isMeasured = key == toKey(SUN_AZIMUTH_DEG, SUN_ELEVATION_DEG);
        const Sun sun = getSun();
        glsl::setDefine(GLSL_SUN_X, isMeasured ? "" : toGlsl(sun.x));
        glsl::setDefine(GLSL_SUN_Y, isMeasured ? "" : toGlsl(sun.y));
        glContext::rebuildShaders();
    }
} // namespace detail

const FrameContext& current()
{
    return detail::edit();
}

} // namespace graphicsMod::frame
