// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/fade/LookFade.h"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace lookFade = graphicsMod::lookFade;
namespace reg = graphicsMod::reg;
using lookFade::Fade;
using lookFade::Weights;
using std::chrono::milliseconds;

namespace {
/// Records what the fade does with the pictures
struct FakeImages : lookFade::Images
{
    bool canKeep = true;
    unsigned numKept = 0, numReleased = 0;
    std::vector<Weights> drawn;

    bool keep(unsigned /*width*/, unsigned /*height*/) override
    {
        numKept++;
        return canKeep;
    }
    void draw(const Weights& weights) override { drawn.push_back(weights); }
    void release() override { numReleased++; }
};

bool operator==(const Weights& a, const Weights& b)
{
    return a.oldBlur == b.oldBlur && a.toNew == b.toNew && a.newBlur == b.newBlur; //-V550
}

const KeyEvent ALL_KEY(KeyType::F5);
const Fade::Clock::time_point T0;

/// Sends the keys into sent and answers changed
struct Sender
{
    std::vector<KeyType> sent;
    bool changed = true;
    Fade::Send get()
    {
        return [this](const KeyEvent& ke) {
            sent.push_back(ke.kt);
            return changed;
        };
    }
};

/// Settings and failures of the register as at the start
struct CleanRegister
{
    CleanRegister() { clear(); }
    ~CleanRegister() { clear(); }
    static void clear()
    {
        reg::resetToDefaults();
        graphicsMod::fallback::reset();
    }
};
} // namespace

BOOST_AUTO_TEST_SUITE(LookFade)

BOOST_AUTO_TEST_CASE(StagesOfTheTime)
{
    BOOST_TEST(lookFade::getDurationMs(0) == 150u);
    BOOST_TEST(lookFade::getDurationMs(1) == 250u);
    BOOST_TEST(lookFade::getDurationMs(2) == 350u);
    BOOST_TEST(lookFade::getDurationMs(-1) == 150u);
    BOOST_TEST(lookFade::getDurationMs(9) == 350u);
    BOOST_TEST(lookFade::getDurationMs(reg::entry(reg::Key::look_fade_time).defaultValue) == 250u);
    BOOST_TEST(reg::entry(reg::Key::look_fade_time).maxValue == 2);
}

BOOST_AUTO_TEST_CASE(WeightsGoFromTheOldPictureToTheNewOne)
{
    // At the key exactly the old picture, at the end exactly the new one
    BOOST_TEST((lookFade::getWeights(0.f) == Weights{0.f, 0.f, 1.f}));
    BOOST_TEST((lookFade::getWeights(1.f) == Weights{1.f, 1.f, 0.f}));
    BOOST_TEST((lookFade::getWeights(-1.f) == lookFade::getWeights(0.f)));
    BOOST_TEST((lookFade::getWeights(2.f) == lookFade::getWeights(1.f)));
    // Blurred in the middle, where the pictures are mixed half and half
    const Weights middle = lookFade::getWeights(0.5f);
    BOOST_TEST(middle.toNew == 0.5f, boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(middle.oldBlur == 1.f);
    BOOST_TEST(middle.newBlur == 1.f);
    Weights prev = lookFade::getWeights(0.f);
    for(int i = 1; i <= 100; i++)
    {
        const Weights w = lookFade::getWeights(i / 100.f);
        BOOST_TEST(w.oldBlur >= prev.oldBlur);
        BOOST_TEST(w.toNew >= prev.toNew);
        BOOST_TEST(w.newBlur <= prev.newBlur);
        prev = w;
    }
}

BOOST_AUTO_TEST_CASE(KeyWaitsForTheFrameThenTheFadeRunsAndEnds)
{
    FakeImages images;
    Fade fade(images);
    Sender sender;
    fade.hold(ALL_KEY, 250);
    BOOST_TEST(fade.isHolding());
    BOOST_TEST(!fade.isRunning());
    // The frame drawn before the switch is kept, nothing is drawn over it
    fade.draw(100, 50, T0);
    BOOST_TEST(images.numKept == 1u);
    BOOST_TEST(images.drawn.empty());
    BOOST_TEST(sender.sent.empty());
    // Then the key goes on and switches
    fade.sendHeldKeys(sender.get());
    BOOST_TEST((sender.sent == std::vector<KeyType>{KeyType::F5}));
    BOOST_TEST(!fade.isHolding());
    BOOST_TEST(fade.isRunning());
    // The fade starts with the next frame (switching may take a while): the old picture first
    fade.draw(100, 50, T0 + milliseconds(400));
    BOOST_TEST_REQUIRE(images.drawn.size() == 1u);
    BOOST_TEST((images.drawn[0] == lookFade::getWeights(0.f)));
    fade.draw(100, 50, T0 + milliseconds(525));
    BOOST_TEST_REQUIRE(images.drawn.size() == 2u);
    BOOST_TEST((images.drawn[1] == lookFade::getWeights(0.5f)));
    BOOST_TEST(images.numReleased == 0u);
    // After its time it ends and frees its pictures
    fade.draw(100, 50, T0 + milliseconds(650));
    BOOST_TEST(!fade.isRunning());
    BOOST_TEST(images.drawn.size() == 2u);
    BOOST_TEST(images.numReleased == 1u);
    // At rest it does nothing
    fade.draw(100, 50, T0 + milliseconds(700));
    fade.sendHeldKeys(sender.get());
    BOOST_TEST(images.drawn.size() == 2u);
    BOOST_TEST(images.numKept == 1u);
    BOOST_TEST(images.numReleased == 1u);
    BOOST_TEST(sender.sent.size() == 1u);
}

BOOST_AUTO_TEST_CASE(WithoutAPictureTheKeySwitchesAtOnce)
{
    FakeImages images;
    images.canKeep = false;
    Fade fade(images);
    Sender sender;
    fade.hold(ALL_KEY, 250);
    fade.draw(100, 50, T0);
    fade.sendHeldKeys(sender.get());
    BOOST_TEST(sender.sent.size() == 1u);
    BOOST_TEST(!fade.isRunning());
    fade.draw(100, 50, T0 + milliseconds(10));
    BOOST_TEST(images.drawn.empty());
}

BOOST_AUTO_TEST_CASE(KeyThatChangesNothingHasNoFade)
{
    FakeImages images;
    Fade fade(images);
    Sender sender;
    sender.changed = false;
    fade.hold(ALL_KEY, 250);
    fade.draw(100, 50, T0);
    fade.sendHeldKeys(sender.get());
    BOOST_TEST(sender.sent.size() == 1u);
    BOOST_TEST(!fade.isRunning());
    BOOST_TEST(images.numReleased == 1u);
    fade.draw(100, 50, T0 + milliseconds(10));
    BOOST_TEST(images.drawn.empty());
}

BOOST_AUTO_TEST_CASE(KeysOfOneFrameGoOnInTheirOrder)
{
    FakeImages images;
    Fade fade(images);
    Sender sender;
    fade.hold(ALL_KEY, 250);
    fade.hold(KeyEvent(KeyType::F6), 250);
    fade.draw(100, 50, T0);
    BOOST_TEST(images.numKept == 1u);
    fade.sendHeldKeys(sender.get());
    BOOST_TEST((sender.sent == std::vector<KeyType>{KeyType::F5, KeyType::F6}));
    BOOST_TEST(fade.isRunning());
}

BOOST_AUTO_TEST_CASE(KeyDuringTheFadeStartsAgainFromThePictureShown)
{
    FakeImages images;
    Fade fade(images);
    Sender sender;
    fade.hold(ALL_KEY, 250);
    fade.draw(100, 50, T0);
    fade.sendHeldKeys(sender.get());
    fade.draw(100, 50, T0);
    fade.hold(ALL_KEY, 150);
    // The fade is drawn first, then that picture is kept as the old one
    fade.draw(100, 50, T0 + milliseconds(100));
    BOOST_TEST(images.drawn.size() == 2u);
    BOOST_TEST(images.numKept == 2u);
    fade.sendHeldKeys(sender.get());
    BOOST_TEST(fade.isRunning());
    fade.draw(100, 50, T0 + milliseconds(110));
    BOOST_TEST_REQUIRE(images.drawn.size() == 3u);
    BOOST_TEST((images.drawn[2] == lookFade::getWeights(0.f)));
    // with the time of the new key
    fade.draw(100, 50, T0 + milliseconds(260));
    BOOST_TEST(!fade.isRunning());
}

BOOST_AUTO_TEST_CASE(OtherScreenSizeEndsTheFade)
{
    FakeImages images;
    Fade fade(images);
    Sender sender;
    fade.hold(ALL_KEY, 250);
    fade.draw(100, 50, T0);
    fade.sendHeldKeys(sender.get());
    fade.draw(120, 50, T0 + milliseconds(10));
    BOOST_TEST(!fade.isRunning());
    BOOST_TEST(images.drawn.empty());
    BOOST_TEST(images.numReleased == 1u);
}

BOOST_FIXTURE_TEST_CASE(OnlyTheAllKeyWithTheSwitchAndGl, CleanRegister)
{
    const GraphicsModSettings settings;
    // On by default, part of switching the looks
    BOOST_TEST(reg::value(reg::Key::look_fade) == 1);
    // Off: the key goes on at once
    reg::set(reg::Key::look_fade, 0);
    BOOST_TEST(!lookFade::holdsKey(ALL_KEY, settings));
    reg::set(reg::Key::look_fade, 1);
    // Other keys never wait
    BOOST_TEST(!lookFade::holdsKey(KeyEvent(KeyType::F6), settings));
    // Without the GL objects (no context or no framebuffer objects here) the all key switches at once as well
    BOOST_TEST(!lookFade::holdsKey(ALL_KEY, settings));
    BOOST_TEST(reg::value(reg::Key::look_fade) == 1);
    // Nothing is drawn or sent then
    lookFade::drawOverlay();
    unsigned numRelayed = 0;
    lookFade::sendHeldKeys([&numRelayed](const KeyEvent&) { numRelayed++; });
    BOOST_TEST(numRelayed == 0u);
    BOOST_TEST(lookFade::getTextureBytes() == 0u);
}

BOOST_AUTO_TEST_SUITE_END()
