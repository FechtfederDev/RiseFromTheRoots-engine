// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GpuTimer.h"
#include <glad/glad.h>
#include <boost/test/unit_test.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace glContext = graphicsMod::glContext;
namespace gpuTimer = graphicsMod::gpuTimer;

namespace {
/// A GL driver without a context: counts the queries that would wait for a threaded driver
struct FakeGl
{
    static std::string version;
    static std::string extensions;
    static unsigned waits;
    static GLuint nextQuery;
    static std::vector<uint32_t> memory;

    static const GLubyte* APIENTRY getString(GLenum name)
    {
        if(name == GL_EXTENSIONS)
            return reinterpret_cast<const GLubyte*>(extensions.c_str());
        return reinterpret_cast<const GLubyte*>(name == GL_VERSION ? version.c_str() : "");
    }
    static void APIENTRY genQueries(GLsizei n, GLuint* ids)
    {
        for(GLsizei i = 0; i < n; i++)
            ids[i] = ++nextQuery;
    }
    static void APIENTRY deleteQueries(GLsizei, const GLuint*) {}
    static void APIENTRY beginQuery(GLenum, GLuint) {}
    static void APIENTRY endQuery(GLenum) {}
    static void APIENTRY getQueryObjectuiv(GLuint, GLenum, GLuint* params)
    {
        waits++;
        *params = 1;
    }
    static void APIENTRY genBuffers(GLsizei n, GLuint* ids)
    {
        for(GLsizei i = 0; i < n; i++)
            ids[i] = 7;
    }
    static void APIENTRY deleteBuffers(GLsizei, const GLuint*) {}
    static void APIENTRY bindBuffer(GLenum, GLuint) {}
    static void APIENTRY bufferStorage(GLenum, GLsizeiptr bytes, const void*, GLbitfield)
    {
        memory.assign(static_cast<size_t>(bytes) / sizeof(uint32_t), 0);
    }
    static void* APIENTRY mapBufferRange(GLenum, GLintptr, GLsizeiptr, GLbitfield) { return memory.data(); }
    /// The GPU has run the query: 2.5 ms
    static void APIENTRY getQueryBufferObjectuiv(GLuint, GLuint, GLenum, GLintptr offset)
    {
        memory[static_cast<size_t>(offset) / sizeof(uint32_t)] = 2500000;
    }

    /// The loader of the context: the functions of OpenGL 4.5 named in `functions`
    static std::function<void*(const std::string&)> loader(const std::vector<std::string>& functions)
    {
        return [functions](const std::string& name) -> void* {
            for(const std::string& f : functions)
            {
                if(f != name)
                    continue;
                if(name == "glBufferStorage")
                    return reinterpret_cast<void*>(&bufferStorage);
                if(name == "glMapBufferRange")
                    return reinterpret_cast<void*>(&mapBufferRange);
                if(name == "glGetQueryBufferObjectuiv")
                    return reinterpret_cast<void*>(&getQueryBufferObjectuiv);
            }
            return nullptr;
        };
    }
};
std::string FakeGl::version;
std::string FakeGl::extensions;
unsigned FakeGl::waits = 0;
GLuint FakeGl::nextQuery = 0;
std::vector<uint32_t> FakeGl::memory;

/// Puts the fake driver into the glad pointers for the test and the real ones back after it
struct FakeGlFixture
{
    PFNGLGETSTRINGPROC getString = glad_glGetString;
    PFNGLGENQUERIESPROC genQueries = glad_glGenQueries;
    PFNGLDELETEQUERIESPROC deleteQueries = glad_glDeleteQueries;
    PFNGLBEGINQUERYPROC beginQuery = glad_glBeginQuery;
    PFNGLENDQUERYPROC endQuery = glad_glEndQuery;
    PFNGLGETQUERYOBJECTUIVPROC getQueryObjectuiv = glad_glGetQueryObjectuiv;
    PFNGLGENBUFFERSPROC genBuffers = glad_glGenBuffers;
    PFNGLDELETEBUFFERSPROC deleteBuffers = glad_glDeleteBuffers;
    PFNGLBINDBUFFERPROC bindBuffer = glad_glBindBuffer;

    FakeGlFixture()
    {
        glad_glGetString = &FakeGl::getString;
        glad_glGenQueries = &FakeGl::genQueries;
        glad_glDeleteQueries = &FakeGl::deleteQueries;
        glad_glBeginQuery = &FakeGl::beginQuery;
        glad_glEndQuery = &FakeGl::endQuery;
        glad_glGetQueryObjectuiv = &FakeGl::getQueryObjectuiv;
        glad_glGenBuffers = &FakeGl::genBuffers;
        glad_glDeleteBuffers = &FakeGl::deleteBuffers;
        glad_glBindBuffer = &FakeGl::bindBuffer;
        FakeGl::waits = 0;
        FakeGl::extensions.clear();
    }
    ~FakeGlFixture()
    {
        glContext::destroying();
        glad_glGetString = getString;
        glad_glGenQueries = genQueries;
        glad_glDeleteQueries = deleteQueries;
        glad_glBeginQuery = beginQuery;
        glad_glEndQuery = endQuery;
        glad_glGetQueryObjectuiv = getQueryObjectuiv;
        glad_glGenBuffers = genBuffers;
        glad_glDeleteBuffers = deleteBuffers;
        glad_glBindBuffer = bindBuffer;
    }
};

/// One measurement: true when it gave a time (ms then)
bool measure(double& ms)
{
    const unsigned slot = gpuTimer::begin();
    if(slot == gpuTimer::NONE)
        return false;
    gpuTimer::end(slot);
    const bool done = gpuTimer::poll(slot, ms);
    gpuTimer::release(slot);
    return done;
}
} // namespace

BOOST_AUTO_TEST_SUITE(GpuTimerSuite)

BOOST_AUTO_TEST_CASE(NoContextNoTimes)
{
    glContext::destroying();
    BOOST_TEST(!gpuTimer::isBuffered());
    BOOST_TEST(gpuTimer::begin() == gpuTimer::NONE);
    double ms = 0.;
    BOOST_TEST(!gpuTimer::poll(0, ms));
    gpuTimer::release(0);
}

BOOST_FIXTURE_TEST_CASE(WithoutQueryBufferNoTimesAndNoWaits, FakeGlFixture)
{
    const std::vector<std::string> all = {"glBufferStorage", "glMapBufferRange", "glGetQueryBufferObjectuiv"};
    // Timer queries, but OpenGL older than 4.5 (e.g. a driver with only 3.3); then OpenGL 4.5 with one of the
    // functions missing
    std::vector<std::pair<std::string, std::vector<std::string>>> drivers = {{"3.3 Mesa", all}};
    for(const std::string& missing : all)
    {
        std::vector<std::string> some;
        for(const std::string& f : all)
            if(f != missing)
                some.push_back(f);
        drivers.emplace_back("4.6 (Compatibility Profile)", some);
    }
    for(const auto& driver : drivers)
    {
        FakeGl::version = driver.first;
        glContext::created(FakeGl::loader(driver.second));
        BOOST_TEST(!gpuTimer::isBuffered());
        double ms = -1.;
        BOOST_TEST(!measure(ms));
        BOOST_TEST(FakeGl::waits == 0u);
        glContext::destroying();
    }
}

BOOST_FIXTURE_TEST_CASE(QueryBufferGivesTimesWithoutWaits, FakeGlFixture)
{
    FakeGl::version = "4.6 (Compatibility Profile) Mesa";
    glContext::created(FakeGl::loader({"glBufferStorage", "glMapBufferRange", "glGetQueryBufferObjectuiv"}));
    BOOST_TEST(gpuTimer::isBuffered());
    // More measurements than one step of query names
    for(unsigned i = 0; i < 300; i++)
    {
        double ms = 0.;
        BOOST_TEST_REQUIRE(measure(ms));
        BOOST_TEST(ms == 2.5);
    }
    BOOST_TEST(FakeGl::waits == 0u);
    // A result the GPU has not written yet: no time, the slot is not used again
    const unsigned slot = gpuTimer::begin();
    double ms = 0.;
    BOOST_TEST(!gpuTimer::poll(slot, ms));
    gpuTimer::release(slot);
    BOOST_TEST(gpuTimer::begin() != slot);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(GlContextSuite)

BOOST_FIXTURE_TEST_CASE(ExtensionsByWholeName, FakeGlFixture)
{
    FakeGl::extensions = "GL_ARB_texture_float GL_EXT_texture_filter_anisotropic";
    BOOST_TEST(glContext::hasExtension("GL_ARB_texture_float"));
    BOOST_TEST(glContext::hasExtension("GL_EXT_texture_filter_anisotropic"));
    BOOST_TEST(!glContext::hasExtension("GL_ARB_texture"));
    BOOST_TEST(!glContext::hasExtension("texture_float"));
    BOOST_TEST(!glContext::hasExtension(""));
}

BOOST_AUTO_TEST_SUITE_END()
