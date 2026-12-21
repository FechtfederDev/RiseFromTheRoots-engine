// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include <boost/test/unit_test.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace glContext = graphicsMod::glContext;
namespace glFramebuffer = graphicsMod::glFramebuffer;

BOOST_AUTO_TEST_SUITE(GlContextSuite)

BOOST_AUTO_TEST_CASE(EveryContextHasItsOwnId)
{
    glContext::created();
    const unsigned first = glContext::getId();
    BOOST_TEST(first != 0u);
    glContext::destroying();
    BOOST_TEST(glContext::getId() == 0u);
    glContext::created();
    const unsigned second = glContext::getId();
    BOOST_TEST(second != 0u);
    BOOST_TEST(second != first);
    // A context replaced without being reported as destroyed gets a new id, too
    glContext::created();
    BOOST_TEST(glContext::getId() != second);
    glContext::destroying();
}

BOOST_AUTO_TEST_CASE(ModulesReleaseTheirObjectsOncePerContext)
{
    // (static: the release function stays registered for the rest of the process)
    static std::vector<bool> calls;
    glContext::addReleaser([](bool contextCurrent) { calls.push_back(contextCurrent); });

    // Destroyed while current: delete the objects
    glContext::created();
    glContext::destroying();
    BOOST_TEST(calls == std::vector<bool>({true}));
    // Nothing held any more: nothing to release
    glContext::destroying();
    BOOST_TEST(calls.size() == 1u);

    // A new context without the old one reported destroyed: the objects are gone, only forget them
    glContext::created();
    glContext::created();
    BOOST_TEST(calls == std::vector<bool>({true, false}));
    glContext::destroying();
    BOOST_TEST(calls == std::vector<bool>({true, false, true}));
}

BOOST_AUTO_TEST_CASE(RebuildReleasesWhileCurrent)
{
    // (static: the release function stays registered for the rest of the process)
    static std::vector<std::pair<bool, bool>> calls;
    glContext::addReleaser(
      [](bool contextCurrent) { calls.emplace_back(contextCurrent, graphicsMod::fallback::isFailed("rebuild_test")); });

    // Without a context there is nothing to rebuild
    glContext::rebuild();
    BOOST_TEST(calls.empty());
    graphicsMod::fallback::fail("rebuild_test", "error");
    glContext::created();
    // A new context alone keeps a failure
    BOOST_TEST(graphicsMod::fallback::isFailed("rebuild_test"));
    calls.clear();
    const unsigned id = glContext::getId();
    glContext::rebuild();
    // Deleted while current, the failures forgotten before (the features try again), a new number for the objects
    // created again
    BOOST_TEST_REQUIRE(calls.size() == 1u);
    BOOST_TEST(calls[0].first);
    BOOST_TEST(!calls[0].second);
    BOOST_TEST(glContext::getId() != id);
    BOOST_TEST(glContext::getId() != 0u);
    glContext::destroying();
    BOOST_TEST_REQUIRE(calls.size() == 2u);
    BOOST_TEST(calls[1].first);
}

BOOST_AUTO_TEST_CASE(RebuildOfTheShadersKeepsTheDataAndTheContext)
{
    // (static: the release functions stay registered for the rest of the process)
    static unsigned shaderCalls = 0, dataCalls = 0;
    glContext::addReleaser([](bool /*contextCurrent*/) { shaderCalls++; });
    glContext::addReleaser([](bool /*contextCurrent*/) { dataCalls++; }, glContext::Objects::FromData);

    glContext::created();
    const unsigned id = glContext::getId();
    graphicsMod::fallback::fail("rebuild_shaders_test", "error");
    glContext::rebuildShaders();
    // The shaders go and the features try again, the textures of images stay in the same context
    BOOST_TEST(shaderCalls == 1u);
    BOOST_TEST(dataCalls == 0u);
    BOOST_TEST(!graphicsMod::fallback::isFailed("rebuild_shaders_test"));
    BOOST_TEST(glContext::getId() == id);
    // A full rebuild and the end of the context release both
    glContext::rebuild();
    BOOST_TEST(shaderCalls == 2u);
    BOOST_TEST(dataCalls == 1u);
    glContext::destroying();
    BOOST_TEST(dataCalls == 2u);
    // Without a context there is nothing to rebuild
    glContext::rebuildShaders();
    BOOST_TEST(shaderCalls == 3u);
}

BOOST_AUTO_TEST_CASE(FramebufferFunctionsLoadCoreOrExt)
{
    static int dummy = 0;
    const std::vector<std::string> names = {
      "glGenFramebuffers",      "glDeleteFramebuffers",      "glBindFramebuffer",  "glCheckFramebufferStatus",
      "glFramebufferTexture2D", "glFramebufferRenderbuffer", "glGenRenderbuffers", "glDeleteRenderbuffers",
      "glBindRenderbuffer",     "glRenderbufferStorage"};
    const auto loaderFor = [](std::set<std::string> available) {
        return [available](const std::string& name) -> void* {
            return available.count(name) ? static_cast<void*>(&dummy) : nullptr;
        };
    };

    std::set<std::string> core(names.begin(), names.end());
    glFramebuffer::Functions fns;
    BOOST_TEST(fns.load(loaderFor(core)));
    BOOST_TEST(fns.genFramebuffers != nullptr);
    BOOST_TEST(fns.renderbufferStorage != nullptr);

    // Only the EXT variants (EXT_framebuffer_object)
    std::set<std::string> ext;
    for(const std::string& name : names)
        ext.insert(name + "EXT");
    glFramebuffer::Functions extFns;
    BOOST_TEST(extFns.load(loaderFor(ext)));
    BOOST_TEST(extFns.bindFramebuffer != nullptr);

    // One missing: not usable
    for(const std::string& missing : names)
    {
        std::set<std::string> partial = core;
        partial.erase(missing);
        glFramebuffer::Functions partialFns;
        BOOST_TEST(!partialFns.load(loaderFor(partial)), missing);
    }
}

BOOST_AUTO_TEST_SUITE_END()
