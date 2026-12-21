// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/SwitchNotice.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlProgram.h"
#include "helpers/format.hpp"
#include "mygettext/mygettext.h"
#include <boost/test/unit_test.hpp>
#include <set>
#include <stdexcept>
#include <string>

namespace fallback = graphicsMod::fallback;
namespace glFramebuffer = graphicsMod::glFramebuffer;
namespace glProgram = graphicsMod::glProgram;
namespace reg = graphicsMod::reg;

namespace {
/// No failures and no forced failures before and after a test
struct Clean
{
    Clean() { clear(); }
    ~Clean() { clear(); }
    static void clear()
    {
        for(const auto step :
            {fallback::Step::Capability, fallback::Step::Compile, fallback::Step::Link, fallback::Step::Framebuffer})
            fallback::forceFailure(step, "");
        fallback::reset();
    }
};

bool tried = false;

GLenum APIENTRY completeStatus(GLenum)
{
    return glFramebuffer::FRAMEBUFFER_COMPLETE;
}

/// What a feature does when it sets up its GL objects: on an exception it reports the failure and draws the original
bool setUp(const std::string& feature, void (*steps)())
{
    if(fallback::isFailed(feature))
        return false;
    try
    {
        steps();
        return true;
    } catch(const std::exception& e)
    {
        fallback::fail(feature, e.what());
        return false;
    }
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(GraphicsModFallback, Clean)

BOOST_AUTO_TEST_CASE(NothingFailedWithoutFailure)
{
    BOOST_TEST(!fallback::anyFailed());
    BOOST_TEST(!fallback::isFailed("water"));
    BOOST_TEST(fallback::getError("water").empty());
    BOOST_TEST(fallback::takeUnreported().empty());
    BOOST_CHECK_NO_THROW(fallback::require(true, "OpenGL shaders (2.0) are not available"));
    BOOST_CHECK_THROW(fallback::require(false, "OpenGL shaders (2.0) are not available"), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ForcedShaderFailureSwitchesTheFeatureOff)
{
    fallback::forceFailure(fallback::Step::Compile, "smoke shader");
    // The hook fails before GL is touched (no GL context in the tests)
    BOOST_CHECK_THROW(glProgram::compile(0x8B30, "void main() {}", "smoke shader (fragment)"), std::runtime_error);
    BOOST_TEST(!setUp("smoke_render", [] {
        glProgram::build("", "", "smoke shader (vertex)", "smoke shader (fragment)", "smoke link");
    }));
    BOOST_TEST(fallback::isFailed("smoke_render"));
    BOOST_TEST(fallback::anyFailed());
    BOOST_TEST(fallback::getError("smoke_render") == "smoke shader (vertex): forced failure (test)");
    BOOST_TEST(!fallback::isFailed("fire_render"));
    // Reported once, the first error only; a failed feature does not try again
    fallback::fail("smoke_render", "second error");
    const auto reported = fallback::takeUnreported();
    BOOST_TEST_REQUIRE(reported.size() == 1u);
    BOOST_TEST(reported[0].first == "smoke_render");
    BOOST_TEST(reported[0].second == "smoke shader (vertex): forced failure (test)");
    BOOST_TEST(fallback::takeUnreported().empty());
    tried = false;
    BOOST_TEST(!setUp("smoke_render", [] { tried = true; }));
    BOOST_TEST(!tried);
    // Another pattern: other features are not hit
    BOOST_CHECK_NO_THROW(fallback::require(true, "fire"));
    BOOST_TEST(!fallback::isForced(fallback::Step::Compile, "fire shader (flame)"));
    BOOST_TEST(!fallback::isForced(fallback::Step::Link, "smoke shader (link)"));
}

BOOST_AUTO_TEST_CASE(ForcedLinkAndCapabilityFailures)
{
    fallback::forceFailure(fallback::Step::Link, "lava shader (link)");
    BOOST_CHECK_THROW(glProgram::link({}, {}, "lava shader (link)"), std::runtime_error);
    fallback::forceFailure(fallback::Step::Capability, "OpenGL 2.0");
    BOOST_CHECK_THROW(fallback::require(true, "OpenGL 2.0 functions are missing"), std::runtime_error);
    BOOST_CHECK_NO_THROW(fallback::require(true, "no framebuffer objects"));
}

BOOST_AUTO_TEST_CASE(ForcedFramebufferFailure)
{
    glFramebuffer::Functions fb;
    fb.checkFramebufferStatus = completeStatus;
    BOOST_TEST(fb.isComplete("cast shadow"));
    fallback::forceFailure(fallback::Step::Framebuffer, "cast shadow");
    BOOST_TEST(!fb.isComplete("cast shadow"));
    BOOST_TEST(fb.isComplete("g-buffer"));
    fallback::fail("cast_shadow", "cast shadow: framebuffer incomplete");
    BOOST_TEST(fallback::isFailed("cast_shadow"));
    fallback::forceFailure(fallback::Step::Framebuffer, "");
    BOOST_TEST(fb.isComplete("cast shadow"));
}

BOOST_AUTO_TEST_CASE(ResetLetsEveryFeatureTryAgain)
{
    fallback::fail("water", "water surface shader: error");
    fallback::fail("look", "framebuffer object is incomplete");
    BOOST_TEST(fallback::isFailed("water"));
    fallback::reset();
    BOOST_TEST(!fallback::anyFailed());
    BOOST_TEST(fallback::takeUnreported().empty());
    // After the reset a new failure is reported again
    fallback::fail("water", "again");
    BOOST_TEST(fallback::takeUnreported().size() == 1u);
}

BOOST_AUTO_TEST_CASE(ClearLetsOneFeatureTryAgain)
{
    reg::fail(reg::Key::look, "framebuffer object is incomplete");
    reg::fail(reg::Key::water, "x");
    BOOST_TEST(reg::isFailed(reg::Key::look_passes));
    // Another look package: the look tries again, the water stays off
    reg::clearFailure(reg::Key::look);
    BOOST_TEST(!reg::isFailed(reg::Key::look));
    BOOST_TEST(!reg::isFailed(reg::Key::look_passes));
    BOOST_TEST(reg::isFailed(reg::Key::water));
}

BOOST_AUTO_TEST_CASE(DependenciesOfTheRegisterHaveNoCycle)
{
    for(const reg::Entry& e : reg::ENTRIES)
    {
        BOOST_TEST_INFO(e.key);
        std::set<const reg::Entry*> seen;
        for(const reg::Entry* d = &e; d; d = reg::find(d->dependsOn))
            BOOST_TEST_REQUIRE(seen.insert(d).second);
    }
}

BOOST_AUTO_TEST_CASE(FailureSwitchesOffWhatDependsOnIt)
{
    using K = reg::Key;
    BOOST_TEST(!reg::isFailed(K::water));
    reg::fail(K::water, "water surface shader (fragment): forced failure (test)");
    BOOST_TEST(reg::isFailed(K::water));
    // Directly and over a chain (water_river_lake -> water_river -> water)
    BOOST_TEST(reg::isFailed(K::water_reflection));
    BOOST_TEST(reg::isFailed(K::water_river_lake));
    BOOST_TEST(reg::getError(K::water_river_lake) == "water surface shader (fragment): forced failure (test)");
    BOOST_TEST(!reg::isFailed(K::terrain));
    BOOST_TEST(reg::getError(K::terrain).empty());
    // A dependent key fails alone without its parent
    reg::fail(K::cast_shadow_strength, "x");
    BOOST_TEST(!reg::isFailed(K::cast_shadow));
    // The value stays (the settings keep it), only the feature is off
    BOOST_TEST(reg::value(K::water) == reg::entry(K::water).defaultValue);
}

BOOST_AUTO_TEST_CASE(NoticeNamesTheFailedFeature)
{
    namespace switchNotice = graphicsMod::switchNotice;
    BOOST_TEST(switchNotice::failureText({}).empty());
    const std::string text = switchNotice::failureText({{"water", "water surface shader (fragment): log"}});
    // The text of the menu row and the short reason: up to the details in parentheses
    const reg::Entry& water = reg::entry(reg::Key::water);
    BOOST_TEST(text == helpers::format(_("%1% not available: %2%"), _(water.text), "water surface shader"));
    const std::string two = switchNotice::failureText({{"water", "a"}, {"lava", "b"}});
    BOOST_TEST(two.substr(two.size() - 4) == "(+1)");
    // A part without a key of its own is named as it is
    BOOST_TEST(switchNotice::failureText({{"water_route", "a"}}).find("water_route") == 0u);
}

BOOST_AUTO_TEST_SUITE_END()
