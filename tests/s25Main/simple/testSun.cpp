// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainMountain.h"
#include "graphicsMod/TerrainShadow.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace frame = graphicsMod::frame;
namespace reg = graphicsMod::reg;

namespace {
/// Sets the sun of the settings
void setSun(const int azimuthDeg, const int elevationDeg)
{
    reg::set(reg::Key::sun_azimuth, azimuthDeg);
    reg::set(reg::Key::sun_elevation, elevationDeg);
}

/// Sets the measured sun: the GLSL library as in its file
void setMeasuredSun()
{
    setSun(frame::SUN_AZIMUTH_DEG, frame::SUN_ELEVATION_DEG);
    frame::detail::followSun();
}

/// Every switch at its default before and after each test but the measured sun in it
struct SunFixture
{
    SunFixture()
    {
        reg::resetToDefaults();
        setMeasuredSun();
    }
    ~SunFixture()
    {
        reg::resetToDefaults();
        frame::detail::followSun();
    }
};

float groundLength(const frame::Sun& sun)
{
    return std::hypot(sun.x, sun.y * frame::GROUND_Y_SCALE);
}

/// Shear written into the GLSL library of the sun now
frame::Sun getGlslSun()
{
    const glslTest::Interface sun =
      glslTest::parse("#version 120\n" + std::string(graphicsMod::glsl::Source("core/glsl/sun.glsl").text()));
    const auto value = [&sun](const char* name) {
        std::string text = sun.defines.at(name);
        if(text.front() == '(')
            text = text.substr(1, text.size() - 2);
        return std::stof(text);
    };
    return frame::Sun{value("GRAPHICS_MOD_SUN_X"), value("GRAPHICS_MOD_SUN_Y")};
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(SunSuite, SunFixture)

BOOST_AUTO_TEST_CASE(DefaultIsALowerSunFurtherRound)
{
    reg::resetToDefaults();
    const frame::Sun sun = frame::getSun(), measured;
    BOOST_TEST((sun == frame::getSun(220, 40)));
    // A little more from the front than the sun of the original, about one and a half times as long shadows
    const float azimuth = std::atan2(-sun.x, -sun.y * frame::GROUND_Y_SCALE) * 180.f / graphicsMod::math::PI + 360.f;
    BOOST_TEST(std::abs(azimuth - 220.f) < 0.5f);
    BOOST_TEST(groundLength(sun) == 1.525f * groundLength(measured), boost::test_tools::tolerance(0.01f));
    // The shaders take it over at the first frame
    frame::detail::followSun();
    BOOST_TEST(getGlslSun().x == sun.x, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(getGlslSun().y == sun.y, boost::test_tools::tolerance(1e-5f));
}

BOOST_AUTO_TEST_CASE(TheMeasuredSunIsThatOfTheOriginal)
{
    // Exactly the measured shear
    const frame::Sun sun = frame::getSun();
    BOOST_TEST(sun.x == frame::SUN_X);
    BOOST_TEST(sun.y == frame::SUN_Y);
    BOOST_TEST((frame::getSun(frame::SUN_AZIMUTH_DEG, frame::SUN_ELEVATION_DEG) == frame::Sun{}));
    BOOST_TEST(frame::getSunLengthScale() == 1.f);
    // The rounded angles fit the measurement: from the front left, 0.95 ground pixels per pixel of height on the
    // screen, 1.22 ground pixels per pixel of height of the terrain (terrainMountain)
    const float azimuth =
      std::atan2(-frame::SUN_X, -frame::SUN_Y * frame::GROUND_Y_SCALE) * 180.f / graphicsMod::math::PI;
    BOOST_TEST(azimuth + 360.f == static_cast<float>(frame::SUN_AZIMUTH_DEG), boost::test_tools::tolerance(0.01f));
    const float heightPerPixel = graphicsMod::terrainMountain::HEIGHT_PER_UNIT / 5.f;
    const float elevation = std::atan(heightPerPixel / groundLength(sun)) * 180.f / graphicsMod::math::PI;
    BOOST_TEST(std::abs(elevation - static_cast<float>(frame::SUN_ELEVATION_DEG)) < 0.5f);
}

BOOST_AUTO_TEST_CASE(SettingsAreClamped)
{
    const reg::Key azimuthKey = reg::Key::sun_azimuth, elevationKey = reg::Key::sun_elevation;
    reg::set(azimuthKey, 400);
    BOOST_TEST(reg::value(azimuthKey) == 359);
    reg::set(azimuthKey, -10);
    BOOST_TEST(reg::value(azimuthKey) == 0);
    reg::set(elevationKey, 0);
    BOOST_TEST(reg::value(elevationKey) == 15);
    reg::set(elevationKey, 90);
    BOOST_TEST(reg::value(elevationKey) == 80);
    // Values in units, no item of the menu: by a slider, in the settings file or by the control channel
    for(const reg::Key key : {azimuthKey, elevationKey})
    {
        BOOST_TEST(reg::entry(key).saved);
        BOOST_TEST(!graphicsMod::menu::findItem(key));
    }
}

BOOST_AUTO_TEST_CASE(TheSunTurnsOnTheGround)
{
    const frame::Sun measured;
    // From the left: the shadow falls to the right, as long on the ground
    const frame::Sun left = frame::getSun(270, frame::SUN_ELEVATION_DEG);
    BOOST_TEST(left.x > 0.f);
    BOOST_TEST(std::abs(left.y) < 0.01f);
    BOOST_TEST(groundLength(left) == groundLength(measured), boost::test_tools::tolerance(1e-5f));
    // From the right to the left, from the back to the front
    BOOST_TEST(frame::getSun(90, frame::SUN_ELEVATION_DEG).x < 0.f);
    BOOST_TEST(frame::getSun(0, frame::SUN_ELEVATION_DEG).y < 0.f);
    // Opposite: the shadow the other way
    const frame::Sun opposite = frame::getSun(frame::SUN_AZIMUTH_DEG - 180, frame::SUN_ELEVATION_DEG);
    BOOST_TEST(opposite.x == -measured.x, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(opposite.y == -measured.y, boost::test_tools::tolerance(1e-5f));
}

BOOST_AUTO_TEST_CASE(ALowerSunCastsLongerShadows)
{
    const frame::Sun measured;
    float last = 0.f;
    for(const int elevation : {80, 60, 52, 45, 30, 15})
    {
        const frame::Sun sun = frame::getSun(frame::SUN_AZIMUTH_DEG, elevation);
        const float scale = frame::getSunLengthScale(elevation);
        BOOST_TEST(scale > last);
        last = scale;
        BOOST_TEST(sun.x == measured.x * scale);
        BOOST_TEST(sun.y == measured.y * scale);
    }
    BOOST_TEST(frame::getSunLengthScale(30)
                 == std::tan(52.f * graphicsMod::math::PI / 180.f) / std::tan(30.f * graphicsMod::math::PI / 180.f),
               boost::test_tools::tolerance(1e-5f));
}

BOOST_AUTO_TEST_CASE(TheConsumersFollowTheSettings)
{
    setSun(270, 30);
    const frame::Sun sun = frame::getSun();
    BOOST_TEST((sun == frame::getSun(270, 30)));
    // Towards the sun: to the left
    const std::array<float, 2> onScreen = frame::getSunOnScreen();
    BOOST_TEST(onScreen[0] == -1.f, boost::test_tools::tolerance(1e-4f));
    const std::array<float, 2> onGround = frame::getSunOnGround();
    BOOST_TEST(onGround[0] == -1.f, boost::test_tools::tolerance(1e-4f));
    // The light of the mountains: towards the sun, lower by the same factor
    const std::array<float, 3> light = graphicsMod::terrainMountain::getLight();
    BOOST_TEST(light[0] < 0.f);
    BOOST_TEST(std::abs(light[1]) < 0.01f);
    setMeasuredSun();
    const std::array<float, 3> measured = graphicsMod::terrainMountain::getLight();
    const float tanLow = light[2] / std::hypot(light[0], light[1]);
    const float tanMeasured = measured[2] / std::hypot(measured[0], measured[1]);
    BOOST_TEST(tanLow * frame::getSunLengthScale(30) == tanMeasured, boost::test_tools::tolerance(1e-4f));
}

BOOST_AUTO_TEST_CASE(TheTerrainCastsAlongTheSun)
{
    // A wall of nodes: from the left its shadow falls on the nodes to its right, from the right on those to its left
    constexpr unsigned w = 32, h = 32, wallX = 16;
    std::vector<float> heights(w * h, 50.f);
    for(unsigned y = 0; y < h; y++)
        heights[y * w + wallX] += 60.f;
    const auto shadowAt = [&](const int azimuth, const unsigned x) {
        setSun(azimuth, frame::SUN_ELEVATION_DEG);
        graphicsMod::terrainShadow::Field field;
        field.build(w, h, heights, graphicsMod::terrainShadow::LENGTH * frame::getSunLengthScale());
        return field.get(h / 2 * w + x).height;
    };
    BOOST_TEST(shadowAt(270, wallX + 2) > 0.f);
    BOOST_TEST(shadowAt(270, wallX - 2) <= 0.f);
    BOOST_TEST(shadowAt(90, wallX - 2) > 0.f);
    BOOST_TEST(shadowAt(90, wallX + 2) <= 0.f);
}

BOOST_AUTO_TEST_CASE(TheShadersFollowTheSettings)
{
    // The measured sun is the text of the file
    BOOST_TEST((getGlslSun() == frame::Sun{}));
    const std::string measuredText = graphicsMod::glsl::Source("core/glsl/sun.glsl").text();
    setSun(300, 25);
    // Not before the start of the next frame
    BOOST_TEST((getGlslSun() == frame::Sun{}));
    const unsigned generation = graphicsMod::glsl::getGeneration();
    frame::detail::followSun();
    BOOST_TEST(graphicsMod::glsl::getGeneration() != generation);
    const frame::Sun glslSun = getGlslSun(), sun = frame::getSun();
    BOOST_TEST(glslSun.x == sun.x, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(glslSun.y == sun.y, boost::test_tools::tolerance(1e-5f));
    // A sun from behind casts towards the front: a negative value in the library
    setSun(0, 25);
    frame::detail::followSun();
    BOOST_TEST(getGlslSun().y == frame::getSun().y, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(getGlslSun().y < 0.f);
    // Back to the measured sun: the text of the file again, every character
    setMeasuredSun();
    BOOST_TEST(graphicsMod::glsl::Source("core/glsl/sun.glsl").text() == measuredText);
}

BOOST_AUTO_TEST_SUITE_END()
