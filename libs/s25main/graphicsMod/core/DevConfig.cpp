// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DevConfig.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace graphicsMod::devConfig {

namespace {
    /// Highest index into ZOOM_FACTORS
    constexpr long MAX_ZOOM_LEVEL = 6;

    bool reproducible = false;

    class Reader
    {
    public:
        explicit Reader(const std::function<const char*(const std::string&)>& getVariable) : getVariable_(getVariable)
        {}

        /// The value of the variable ENV_PREFIX + name, nullptr if it is not set
        const char* raw(const char* name) const { return getVariable_(std::string(ENV_PREFIX) + name); }
        /// The value, empty if the variable is not set
        std::string text(const char* name) const
        {
            const char* v = raw(name);
            return v ? v : "";
        }
        /// A number, the default if the variable is not set, empty or no number
        double number(const char* name, double def) const
        {
            const char* v = raw(name);
            if(!v || !*v)
                return def;
            char* end = nullptr;
            const double d = std::strtod(v, &end);
            return end == v ? def : d;
        }
        bool isSet(const char* name) const { return number(name, 0.) != 0.; }
        /// False only for the value 0
        bool isNotZero(const char* name) const
        {
            const char* v = raw(name);
            return !(v && std::strcmp(v, "0") == 0);
        }
        /// 0: off, check: check, anything else or not set: on
        Mode mode(const char* name) const
        {
            const char* v = raw(name);
            if(v && std::strcmp(v, "0") == 0)
                return Mode::Off;
            if(v && std::strcmp(v, "check") == 0)
                return Mode::Check;
            return Mode::On;
        }

    private:
        const std::function<const char*(const std::string&)>& getVariable_;
    };

    void readPan(const char* v, Profile& profile)
    {
        char* end = nullptr;
        profile.panX = std::strtod(v, &end);
        if(end && *end == ',')
            profile.panY = std::strtod(end + 1, nullptr);
    }

    void readZoom(const char* v, Profile& profile)
    {
        if(std::strcmp(v, "sweep") == 0)
        {
            profile.zoomSweep = true;
            return;
        }
        while(*v)
        {
            char* end = nullptr;
            const long level = std::strtol(v, &end, 10);
            if(end == v)
                break;
            profile.zoomLevels.push_back(static_cast<int>(std::clamp(level, 0l, MAX_ZOOM_LEVEL)));
            v = *end == ',' ? end + 1 : end;
        }
    }

    Profile readProfile(const Reader& env)
    {
        Profile profile;
        profile.file = env.text("FRAMEPROFILE");
        profile.gpu = env.number("PROFILE_GPU", 1.) != 0.;
        profile.intervalS = env.number("PROFILE_INTERVAL", profile.intervalS);
        profile.skipS = env.number("PROFILE_SKIP", profile.skipS);
        profile.recordS = env.number("PROFILE_SECONDS", profile.recordS);
        profile.holdS = env.number("PROFILE_HOLD", profile.holdS);
        profile.allKeyS = env.number("PROFILE_ALL_KEY", profile.allKeyS);
        if(const char* pan = env.raw("PROFILE_PAN"))
            readPan(pan, profile);
        if(const char* zoom = env.raw("PROFILE_ZOOM"))
            readZoom(zoom, profile);
        profile.framesFile = env.text("PROFILE_FRAMES");
        profile.glCountFile = env.text("PROFILE_GLCOUNT");
        profile.glTime = env.isSet("PROFILE_GLTIME");
        profile.maskSprites = env.isSet("PROFILE_MASK_SPRITES");
        profile.layers = env.isSet("PROFILE_LAYERS");
        return profile;
    }
} // namespace

Config read(const std::function<const char*(const std::string&)>& getVariable)
{
    const Reader env(getVariable);
    Config config;
    config.profile = readProfile(env);
    config.glState = env.mode("GLSTATE");
    config.streamArrays = env.isNotZero("STREAM_ARRAYS");
    config.nodeCache = env.mode("NODE_CACHE");
    config.mudNoise = env.isNotZero("MUD_NOISE");
    return config;
}

const Config& get()
{
    static const Config config = read([](const std::string& name) { return std::getenv(name.c_str()); });
    return config;
}

std::optional<std::string> getGlslFolder()
{
    if(const char* folder = std::getenv("RTTR_GLSL_DIR"))
        return folder;
    return std::nullopt;
}

void setReproducible(bool isOn)
{
    reproducible = isOn;
}

bool isReproducible()
{
    return reproducible;
}

} // namespace graphicsMod::devConfig
