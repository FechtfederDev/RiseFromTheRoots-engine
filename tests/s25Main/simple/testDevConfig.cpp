// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/core/DevConfig.h"
#include <boost/test/unit_test.hpp>
#include <map>
#include <string>
#include <vector>

namespace devConfig = graphicsMod::devConfig;

namespace {
/// An environment with the given variables (names after the prefix)
struct Environment
{
    std::map<std::string, std::string> variables;

    void set(const std::string& name, const std::string& value) { variables[devConfig::ENV_PREFIX + name] = value; }
    devConfig::Config read() const
    {
        return devConfig::read([this](const std::string& name) -> const char* {
            const auto it = variables.find(name);
            return it == variables.end() ? nullptr : it->second.c_str();
        });
    }
};
} // namespace

BOOST_AUTO_TEST_SUITE(DevConfigSuite)

BOOST_FIXTURE_TEST_CASE(WithoutVariablesEverythingHasItsDefault, Environment)
{
    const devConfig::Config config = read();
    const devConfig::Profile& profile = config.profile;
    BOOST_TEST(profile.file.empty());
    BOOST_TEST(profile.gpu);
    BOOST_TEST(profile.intervalS == 3.);
    BOOST_TEST(profile.skipS == 5.);
    BOOST_TEST(profile.recordS == 0.);
    BOOST_TEST(profile.holdS == 8.);
    BOOST_TEST(profile.panX == 0.);
    BOOST_TEST(profile.panY == 0.);
    BOOST_TEST(!profile.zoomSweep);
    BOOST_TEST(profile.zoomLevels.empty());
    BOOST_TEST(profile.framesFile.empty());
    BOOST_TEST(profile.glCountFile.empty());
    BOOST_TEST(!profile.glTime);
    BOOST_TEST(!profile.maskSprites);
    BOOST_TEST(!profile.layers);
    BOOST_TEST((config.glState == devConfig::Mode::On));
    BOOST_TEST(config.streamArrays);
    BOOST_TEST((config.nodeCache == devConfig::Mode::On));
    BOOST_TEST(config.mudNoise);
}

BOOST_FIXTURE_TEST_CASE(ProfileReadsFilesNumbersAndFlags, Environment)
{
    set("FRAMEPROFILE", "/tmp/profile.txt");
    set("PROFILE_GPU", "0");
    set("PROFILE_INTERVAL", "2.5");
    set("PROFILE_SKIP", "");
    set("PROFILE_SECONDS", "no number");
    set("PROFILE_HOLD", "4");
    set("PROFILE_FRAMES", "/tmp/frames.csv");
    set("PROFILE_GLCOUNT", "/tmp/gl.csv");
    set("PROFILE_GLTIME", "1");
    set("PROFILE_MASK_SPRITES", "1");
    set("PROFILE_LAYERS", "0");
    const devConfig::Profile profile = read().profile;
    BOOST_TEST(profile.file == "/tmp/profile.txt");
    BOOST_TEST(!profile.gpu);
    BOOST_TEST(profile.intervalS == 2.5);
    // (empty and not a number: the default)
    BOOST_TEST(profile.skipS == 5.);
    BOOST_TEST(profile.recordS == 0.);
    BOOST_TEST(profile.holdS == 4.);
    BOOST_TEST(profile.framesFile == "/tmp/frames.csv");
    BOOST_TEST(profile.glCountFile == "/tmp/gl.csv");
    BOOST_TEST(profile.glTime);
    BOOST_TEST(profile.maskSprites);
    BOOST_TEST(!profile.layers);
}

BOOST_FIXTURE_TEST_CASE(PanTakesOneOrTwoSpeeds, Environment)
{
    set("PROFILE_PAN", "300");
    BOOST_TEST(read().profile.panX == 300.);
    BOOST_TEST(read().profile.panY == 0.);
    set("PROFILE_PAN", "-120,40.5");
    BOOST_TEST(read().profile.panX == -120.);
    BOOST_TEST(read().profile.panY == 40.5);
}

BOOST_FIXTURE_TEST_CASE(ZoomIsAListOfClampedLevelsOrSweep, Environment)
{
    set("PROFILE_ZOOM", "0,2,9,-1");
    BOOST_TEST(read().profile.zoomLevels == (std::vector<int>{0, 2, 6, 0}), boost::test_tools::per_element());
    BOOST_TEST(!read().profile.zoomSweep);
    set("PROFILE_ZOOM", "3");
    BOOST_TEST(read().profile.zoomLevels == (std::vector<int>{3}), boost::test_tools::per_element());
    set("PROFILE_ZOOM", "sweep");
    BOOST_TEST(read().profile.zoomSweep);
    BOOST_TEST(read().profile.zoomLevels.empty());
    set("PROFILE_ZOOM", "x");
    BOOST_TEST(read().profile.zoomLevels.empty());
}

BOOST_FIXTURE_TEST_CASE(DiagnosisSwitchesTakeOffAndCheck, Environment)
{
    set("GLSTATE", "0");
    set("STREAM_ARRAYS", "0");
    set("NODE_CACHE", "check");
    set("MUD_NOISE", "0");
    devConfig::Config config = read();
    BOOST_TEST((config.glState == devConfig::Mode::Off));
    BOOST_TEST(!config.streamArrays);
    BOOST_TEST((config.nodeCache == devConfig::Mode::Check));
    BOOST_TEST(!config.mudNoise);

    set("GLSTATE", "check");
    set("STREAM_ARRAYS", "1");
    set("NODE_CACHE", "0");
    set("MUD_NOISE", "");
    config = read();
    BOOST_TEST((config.glState == devConfig::Mode::Check));
    BOOST_TEST(config.streamArrays);
    BOOST_TEST((config.nodeCache == devConfig::Mode::Off));
    BOOST_TEST(config.mudNoise);
}

BOOST_AUTO_TEST_SUITE_END()
