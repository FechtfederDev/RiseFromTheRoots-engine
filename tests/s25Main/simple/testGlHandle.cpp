// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include <glad/glad.h>
#include <boost/test/unit_test.hpp>
#include <cstddef>
#include <utility>
#include <vector>

namespace gl = graphicsMod::gl;
namespace glContext = graphicsMod::glContext;

namespace {
/// A GL driver without a context: hands out new names and records the names deleted and the calls
struct FakeGl
{
    static GLuint nextName;
    static std::vector<GLuint> deleted;
    static unsigned genCalls, deleteCalls;

    static void APIENTRY gen(GLsizei n, GLuint* names)
    {
        genCalls++;
        for(GLsizei i = 0; i < n; i++)
            names[i] = ++nextName;
    }
    static void APIENTRY remove(GLsizei n, const GLuint* names)
    {
        deleteCalls++;
        deleted.insert(deleted.end(), names, names + n);
    }
    static GLuint APIENTRY createProgram() { return ++nextName; }
    static void APIENTRY deleteProgram(GLuint name) { remove(1, &name); }
    /// The framebuffer functions of a second loader: deleting with them is an error
    static void APIENTRY removeOther(GLsizei, const GLuint*) { BOOST_FAIL("deleted with other functions"); }
};
GLuint FakeGl::nextName = 0;
std::vector<GLuint> FakeGl::deleted;
unsigned FakeGl::genCalls = 0, FakeGl::deleteCalls = 0;

/// Puts the fake driver into the glad pointers for the test (in a context of its own) and the real ones back after it
struct FakeGlFixture
{
    PFNGLGENBUFFERSPROC genBuffers = glad_glGenBuffers;
    PFNGLDELETEBUFFERSPROC deleteBuffers = glad_glDeleteBuffers;
    PFNGLGENQUERIESPROC genQueries = glad_glGenQueries;
    PFNGLDELETEQUERIESPROC deleteQueries = glad_glDeleteQueries;
    PFNGLCREATEPROGRAMPROC createProgram = glad_glCreateProgram;
    PFNGLDELETEPROGRAMPROC deleteProgram = glad_glDeleteProgram;
    graphicsMod::glFramebuffer::Functions framebuffers;

    FakeGlFixture()
    {
        glad_glGenBuffers = &FakeGl::gen;
        glad_glDeleteBuffers = &FakeGl::remove;
        glad_glGenQueries = &FakeGl::gen;
        glad_glDeleteQueries = &FakeGl::remove;
        glad_glCreateProgram = &FakeGl::createProgram;
        glad_glDeleteProgram = &FakeGl::deleteProgram;
        framebuffers.genFramebuffers = &FakeGl::gen;
        framebuffers.deleteFramebuffers = &FakeGl::remove;
        FakeGl::deleted.clear();
        FakeGl::genCalls = FakeGl::deleteCalls = 0;
        glContext::created();
    }
    ~FakeGlFixture()
    {
        glContext::destroying();
        glad_glGenBuffers = genBuffers;
        glad_glDeleteBuffers = deleteBuffers;
        glad_glGenQueries = genQueries;
        glad_glDeleteQueries = deleteQueries;
        glad_glCreateProgram = createProgram;
        glad_glDeleteProgram = deleteProgram;
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(GlHandleSuite, FakeGlFixture)

BOOST_AUTO_TEST_CASE(OwnerDeletesItsObjectOnce)
{
    GLuint name = 0;
    {
        gl::Buffer buffer;
        BOOST_TEST(!buffer.isValid());
        buffer.create();
        BOOST_TEST_REQUIRE(buffer.isValid());
        name = buffer.get();
        BOOST_TEST(FakeGl::deleted.empty());
    }
    BOOST_TEST(FakeGl::deleted == std::vector<GLuint>({name}));

    gl::Program program;
    program.create();
    const GLuint programName = program.get();
    program.reset();
    BOOST_TEST(!program.isValid());
    // Reset again and destroyed: nothing more to delete
    program.reset();
    BOOST_TEST(FakeGl::deleted == std::vector<GLuint>({name, programName}));
}

BOOST_AUTO_TEST_CASE(CreateReplacesTheObjectHeld)
{
    gl::Buffer buffer;
    buffer.create();
    const GLuint first = buffer.get();
    buffer.create();
    BOOST_TEST(buffer.get() != first);
    BOOST_TEST(FakeGl::deleted == std::vector<GLuint>({first}));
}

BOOST_AUTO_TEST_CASE(MovingHandsTheObjectOver)
{
    gl::Buffer a;
    a.create();
    const GLuint name = a.get();
    gl::Buffer b(std::move(a));
    BOOST_TEST(!a.isValid()); // NOLINT(bugprone-use-after-move)
    BOOST_TEST(b.get() == name);
    a.reset();
    BOOST_TEST(FakeGl::deleted.empty());

    // Moved onto an owner that holds an object: that one is deleted, the moved one kept
    gl::Buffer c;
    c.create();
    const GLuint other = c.get();
    c = std::move(b);
    BOOST_TEST(c.get() == name);
    BOOST_TEST(!b.isValid()); // NOLINT(bugprone-use-after-move)
    BOOST_TEST(FakeGl::deleted == std::vector<GLuint>({other}));
    c.reset();
    BOOST_TEST(FakeGl::deleted == std::vector<GLuint>({other, name}));
}

BOOST_AUTO_TEST_CASE(ObjectsOfAGoneContextAreOnlyForgotten)
{
    gl::Buffer buffer;
    buffer.create();
    // A new context without the old one reported destroyed: the object is gone with it
    glContext::created();
    buffer.reset();
    BOOST_TEST(!buffer.isValid());
    BOOST_TEST(FakeGl::deleted.empty());

    // Destroyed after its context: nothing is deleted (as owners in static storage during exit)
    {
        gl::Buffer late;
        late.create();
        glContext::destroying();
    }
    BOOST_TEST(FakeGl::deleted.empty());
}

BOOST_AUTO_TEST_CASE(ReleaseFunctionsDeleteWhileTheContextIsCurrent)
{
    // (static: the release function stays registered for the rest of the process)
    static gl::Buffer kept;
    static const bool registered = (glContext::addReleaser([](bool) { kept.reset(); }), true);
    BOOST_TEST(registered);
    kept.create();
    const GLuint name = kept.get();
    glContext::rebuild();
    BOOST_TEST(!kept.isValid());
    BOOST_TEST(FakeGl::deleted == std::vector<GLuint>({name}));
}

BOOST_AUTO_TEST_CASE(FramebufferIsDeletedWithItsFunctions)
{
    gl::Framebuffer framebuffer;
    framebuffer.create(framebuffers);
    const GLuint name = framebuffer.get();
    // Functions loaded again (another module, another loader) do not matter for the object created before
    framebuffers.deleteFramebuffers = &FakeGl::removeOther;
    framebuffer.reset();
    BOOST_TEST(FakeGl::deleted == std::vector<GLuint>({name}));
}

BOOST_AUTO_TEST_CASE(QueriesAreCreatedInStepsAndDeletedTogether)
{
    constexpr std::size_t STEP = 4;
    gl::Queries queries;
    queries.grow(STEP);
    queries.grow(STEP);
    BOOST_TEST(queries.size() == 2 * STEP);
    BOOST_TEST(FakeGl::genCalls == 2u);
    std::vector<GLuint> names;
    for(std::size_t i = 0; i < queries.size(); i++)
        names.push_back(queries[i]);
    gl::Queries moved(std::move(queries));
    BOOST_TEST(queries.size() == 0u); // NOLINT(bugprone-use-after-move)
    moved.reset();
    moved.reset();
    BOOST_TEST(FakeGl::deleteCalls == 1u);
    BOOST_TEST(FakeGl::deleted == names);
}

BOOST_AUTO_TEST_SUITE_END()
