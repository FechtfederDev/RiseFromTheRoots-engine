// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "hd/HdAssets.h"
#include "rttr/test/TmpFolder.hpp"
#include "s25util/System.h"
#include <boost/algorithm/string/predicate.hpp>
#include <boost/filesystem/fstream.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/test/unit_test.hpp>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

namespace glsl = graphicsMod::glsl;

namespace {
/// Embedded text of the file path before its includes are resolved
std::string embeddedFile(const std::string& path)
{
    for(std::size_t i = 0; i < glsl::detail::NUM_EMBEDDED_FILES; i++)
    {
        if(path == glsl::detail::EMBEDDED_FILES[i].path)
            return glsl::detail::EMBEDDED_FILES[i].text;
    }
    throw std::runtime_error("not embedded: " + path);
}
} // namespace

BOOST_AUTO_TEST_SUITE(GlslSuite)

BOOST_AUTO_TEST_CASE(EmbeddedFiles)
{
    // The build embeds every .glsl file below graphicsMod/, sorted by path, without its licence header
    BOOST_TEST_REQUIRE(glsl::getNumFiles() > 0u);
    for(std::size_t i = 0; i < glsl::getNumFiles(); i++)
    {
        const std::string path = glsl::getPath(i);
        BOOST_TEST(path.size() > 5u);
        BOOST_TEST(path.compare(path.size() - 5, 5, ".glsl") == 0, path);
        if(i > 0)
            BOOST_TEST(std::strcmp(glsl::getPath(i - 1), glsl::getPath(i)) < 0, path);
        BOOST_TEST(!std::string(glsl::Source(glsl::getPath(i)).text()).empty(), path);
    }
    BOOST_TEST(glslTest::parse(glsl::Source("core/glsl/WorldNoise.glsl").text()).functions.count("worldNoise") == 1u);
}

BOOST_AUTO_TEST_CASE(EmbeddedFilesAreTheSourceFiles)
{
    // Read from the source folder (which requires the licence header) every file gives its embedded text
    BOOST_TEST_REQUIRE(glsl::hasFolder());
    std::map<std::string, std::string> embedded;
    for(std::size_t i = 0; i < glsl::getNumFiles(); i++)
        embedded[glsl::getPath(i)] = glsl::Source(glsl::getPath(i)).text();
    glsl::setFromFiles(true);
    for(const auto& file : embedded)
        BOOST_TEST(glsl::Source(file.first.c_str()).text() == file.second, file.first);
    glsl::setFromFiles(false);
}

BOOST_AUTO_TEST_CASE(UnknownFileThrows)
{
    const glsl::Source missing("core/glsl/missing.glsl");
    BOOST_CHECK_THROW(missing.text(), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(EmbeddedIncludesResolved)
{
    // No embedded file keeps an include line after resolving: resolving the text again changes nothing
    for(std::size_t i = 0; i < glsl::getNumFiles(); i++)
    {
        const std::string text = glsl::Source(glsl::getPath(i)).text();
        const auto noOtherFile = [&text](const std::string&) { return text; };
        BOOST_TEST(glsl::detail::resolveIncludes(glsl::getPath(i), noOtherFile) == text, glsl::getPath(i));
    }
}

BOOST_AUTO_TEST_CASE(ResolveIncludes)
{
    const std::map<std::string, std::string> files = {
      {"a.glsl", "#version 120\n#include \"lib/b.glsl\"\nvoid main() {}\n"},
      {"lib/b.glsl", "// b\n#include \"lib/c.glsl\"\nfloat b;\n"},
      {"lib/c.glsl", "float c;\n"},
      {"plain.glsl", "  #include \"lib/c.glsl\"\n// #include \"lib/c.glsl\"\n#include \"x\"y\"\nend"},
      {"last.glsl", "x\n#include \"lib/c.glsl\""},
      {"cycle1.glsl", "#include \"cycle2.glsl\"\n"},
      {"cycle2.glsl", "#include \"cycle1.glsl\"\n"},
      {"missing.glsl", "#include \"none.glsl\"\n"},
    };
    const auto lookup = [&files](const std::string& path) {
        const auto it = files.find(path);
        if(it == files.end())
            throw std::runtime_error("missing " + path);
        return it->second;
    };
    // The include line becomes the text of the file without its last line break, recursively
    BOOST_TEST(glsl::detail::resolveIncludes("a.glsl", lookup)
               == "#version 120\n// b\nfloat c;\nfloat b;\nvoid main() {}\n");
    // Only lines that are exactly an include (no indent, no comment, no quote in the path) count
    BOOST_TEST(glsl::detail::resolveIncludes("plain.glsl", lookup) == files.at("plain.glsl"));
    // An include as the last line without a line break
    BOOST_TEST(glsl::detail::resolveIncludes("last.glsl", lookup) == "x\nfloat c;");
    BOOST_CHECK_THROW(glsl::detail::resolveIncludes("cycle1.glsl", lookup), std::runtime_error);
    BOOST_CHECK_THROW(glsl::detail::resolveIncludes("missing.glsl", lookup), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ReadFromFiles)
{
    // Development (switch glsl_reload): the texts come from the folder, a file missing there keeps its embedded text
    const rttr::test::TmpFolder folder;
    const std::string header = "// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)\n//\n"
                               "// SPDX-License-Identifier: GPL-2.0-or-later\n\n";
    const auto write = [&folder](const std::string& path, const std::string& text) {
        boost::filesystem::create_directories((folder / path).parent_path());
        boost::filesystem::ofstream(folder / path, std::ios::binary) << text;
    };
    write("core/glsl/noise.glsl", header + "float changed;\n");
    BOOST_TEST_REQUIRE(System::setEnvVar("RTTR_GLSL_DIR", folder.get().string()));
    BOOST_TEST(glsl::hasFolder());
    const std::string embeddedSmoke = glsl::Source("light/Smoke.frag.glsl").text();
    const std::string embeddedNoise = glsl::Source("core/glsl/noise.glsl").text();
    glsl::Joined joined([] { return std::string("// joined\n") + glsl::Source("core/glsl/noise.glsl").text(); });
    BOOST_TEST(std::string(joined.text()) == "// joined\n" + embeddedNoise);

    const unsigned generation = glsl::getGeneration();
    glsl::setFromFiles(true);
    BOOST_TEST(glsl::isFromFiles());
    BOOST_TEST(glsl::getGeneration() != generation);
    BOOST_TEST(std::string(glsl::Source("core/glsl/noise.glsl").text()) == "float changed;\n");
    // The include of the embedded smoke resolves to the file
    const auto changedNoise = [](const std::string& path) {
        return path == "core/glsl/noise.glsl" ? std::string("float changed;\n") : embeddedFile(path);
    };
    BOOST_TEST(std::string(glsl::Source("light/Smoke.frag.glsl").text())
               == glsl::detail::resolveIncludes("light/Smoke.frag.glsl", changedNoise));
    BOOST_TEST(std::string(glsl::Source("light/Smoke.frag.glsl").text()) != embeddedSmoke);
    BOOST_TEST(std::string(joined.text()) == "// joined\nfloat changed;\n");

    // Read again after a reload; a file without the licence header throws
    write("core/glsl/noise.glsl", header + "float again;\n");
    BOOST_TEST(std::string(glsl::Source("core/glsl/noise.glsl").text()) == "float changed;\n");
    BOOST_TEST(glsl::reload() == 1u);
    BOOST_TEST(std::string(glsl::Source("core/glsl/noise.glsl").text()) == "float again;\n");
    BOOST_TEST(std::string(joined.text()) == "// joined\nfloat again;\n");
    write("core/glsl/noise.glsl", "float bare;\n");
    glsl::reload();
    BOOST_CHECK_THROW(glsl::Source("core/glsl/noise.glsl").text(), std::runtime_error);

    // Off: the embedded texts again
    glsl::setFromFiles(false);
    BOOST_TEST(!glsl::isFromFiles());
    BOOST_TEST(std::string(glsl::Source("light/Smoke.frag.glsl").text()) == embeddedSmoke);
    BOOST_TEST(std::string(joined.text()) == "// joined\n" + embeddedNoise);
    BOOST_TEST(System::removeEnvVar("RTTR_GLSL_DIR"));
}

BOOST_AUTO_TEST_CASE(ChangedFilesAreTakenOnlyIfTheirShadersPass)
{
    // Development (glsl_reload while the game runs): a changed shader that fails the check keeps the text of before
    const rttr::test::TmpFolder folder;
    const std::string header = "// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)\n//\n"
                               "// SPDX-License-Identifier: GPL-2.0-or-later\n\n";
    const auto write = [&folder, &header](const std::string& text) {
        boost::filesystem::create_directories(folder / "light");
        boost::filesystem::ofstream(folder / "light/Smoke.frag.glsl", std::ios::binary) << header << text;
    };
    const glsl::Check check = [](const std::string& /*path*/, const std::string& text) {
        if(boost::algorithm::ends_with(text, "broken\n"))
            throw std::runtime_error("does not compile");
    };
    const auto smoke = [] { return std::string(glsl::Source("light/Smoke.frag.glsl").text()); };
    write("first\n");
    BOOST_TEST_REQUIRE(System::setEnvVar("RTTR_GLSL_DIR", folder.get().string()));
    BOOST_TEST(!glsl::haveFilesChanged());
    glsl::setFromFiles(true);
    BOOST_TEST(smoke() == "first\n");
    BOOST_TEST(!glsl::haveFilesChanged());

    // A broken change: the text of before stays, and it is not tried again until the file changes again
    write("broken\n");
    BOOST_TEST(glsl::haveFilesChanged());
    const unsigned generation = glsl::getGeneration();
    BOOST_TEST(glsl::reloadChecked(check) == "does not compile");
    BOOST_TEST(smoke() == "first\n");
    BOOST_TEST(glsl::getGeneration() == generation);
    BOOST_TEST(!glsl::haveFilesChanged());

    // A good change is taken
    write("second\n");
    BOOST_TEST(glsl::haveFilesChanged());
    BOOST_TEST(glsl::reloadChecked(check).empty());
    BOOST_TEST(glsl::getGeneration() != generation);
    BOOST_TEST(smoke() == "second\n");
    BOOST_TEST(!glsl::haveFilesChanged());

    // A file without the licence header is not taken either
    boost::filesystem::ofstream(folder / "light/Smoke.frag.glsl", std::ios::binary) << "third\n";
    BOOST_TEST(!glsl::reloadChecked(check).empty());
    BOOST_TEST(smoke() == "second\n");

    glsl::setFromFiles(false);
    BOOST_TEST(!glsl::haveFilesChanged());
    BOOST_TEST(System::removeEnvVar("RTTR_GLSL_DIR"));
}

BOOST_AUTO_TEST_CASE(SunOfTheFrame)
{
    // The shear of the GLSL library written in the file is the measured sun of the frame, the direction of the cast
    // shadows
    const std::string text = glsl::Source("core/glsl/sun.glsl").text();
    const glslTest::Interface sun = glslTest::parse("#version 120\n" + text);
    BOOST_TEST(std::stof(sun.defines.at("GRAPHICS_MOD_SUN_X")) == graphicsMod::frame::SUN_X);
    BOOST_TEST(std::stof(sun.defines.at("GRAPHICS_MOD_SUN_Y")) == graphicsMod::frame::SUN_Y);
    BOOST_TEST(sun.constants.at("GROUND_Y_SCALE") == graphicsMod::frame::GROUND_Y_SCALE,
               boost::test_tools::tolerance(1e-6));
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(GlslInterfaceSuite)

BOOST_AUTO_TEST_CASE(DeclarationsAtFileScope)
{
    const glslTest::Interface shader = glslTest::parse("#version 120\n"
                                                       "#define NUM_POINTS 3\n"
                                                       "const float SCALE = 0.5; // half\n"
                                                       "const float TWICE = 2.0 * SCALE + 1.0;\n"
                                                       "const int RINGS = 4;\n"
                                                       "const vec2 DIR = vec2(1.0, 0.0);\n"
                                                       "uniform vec4 uPoints[NUM_POINTS], uColor;\n"
                                                       "uniform float uRings[RINGS];\n"
                                                       "/* uniform float uHidden;\n */\n"
                                                       "attribute vec2 aPos;\n"
                                                       "varying vec2 vTex;\n"
                                                       "struct Light { vec3 dir; float power; };\n"
                                                       "float shade(vec2 p);\n"
                                                       "float shade(vec2 p) { const float LOCAL = 1.0; return p.x; }\n"
                                                       "void main() { gl_FragColor = vec4(shade(vTex)); }\n");
    BOOST_TEST(shader.version == 120u);
    BOOST_TEST((shader.getUniformNames() == std::set<std::string>{"uColor", "uPoints", "uRings"}));
    BOOST_TEST((shader.uniforms.at("uPoints") == glslTest::Variable{"vec4", 3}));
    BOOST_TEST((shader.uniforms.at("uColor") == glslTest::Variable{"vec4", 0}));
    BOOST_TEST((shader.uniforms.at("uRings") == glslTest::Variable{"float", 4}));
    BOOST_TEST((shader.attributes.at("aPos") == glslTest::Variable{"vec2", 0}));
    BOOST_TEST(shader.varyings.size() == 1u);
    BOOST_TEST((shader.constants == std::map<std::string, double>{{"RINGS", 4.}, {"SCALE", 0.5}, {"TWICE", 2.}}));
    BOOST_TEST((shader.functions == std::set<std::string>{"main", "shade"}));
    BOOST_TEST(shader.uses("gl_FragColor"));
    BOOST_TEST(!shader.uses("uHidden"));
}

BOOST_AUTO_TEST_CASE(PreprocessorKeepsTheChosenBranches)
{
    // The way of the water shader: a part file included at docking points, chosen by a macro that changes
    const std::string part = "#if PART_ON\n"
                             "#if AT == AT_DECL\n"
                             "uniform float uPart;\n"
                             "#elif AT == AT_COLOR\n"
                             "float partColor() { return uPart; }\n"
                             "#else\n"
                             "#error unknown docking point\n"
                             "#endif\n"
                             "#endif\n";
    const auto shader = [&part](bool on) {
        return std::string("#version 120\n#define AT_DECL 1\n#define AT_COLOR 2\n#define PART_ON ") + (on ? "1" : "0")
               + "\n#define AT AT_DECL\n" + part + "#undef AT\n#define AT AT_COLOR\n" + part
               + "#ifndef PART_ON\nuniform float uNever;\n#endif\n"
                 "#if defined(PART_ON) && !defined(OTHER) || UNKNOWN\nvoid main() {}\n#endif\n";
    };
    const glslTest::Interface on = glslTest::parse(shader(true));
    BOOST_TEST((on.getUniformNames() == std::set<std::string>{"uPart"}));
    BOOST_TEST((on.functions == std::set<std::string>{"main", "partColor"}));
    BOOST_TEST(on.defines.at("AT") == "AT_COLOR");
    const glslTest::Interface off = glslTest::parse(shader(false));
    BOOST_TEST(off.uniforms.empty());
    BOOST_TEST((off.functions == std::set<std::string>{"main"}));
    // A backslash continues the line, macros are expanded in the expressions and in the code
    BOOST_TEST(
      glslTest::parse("#define SUM 1 + \\\n 2\n#if SUM == 3\nuniform float uSum;\n#endif\n").uniforms.count("uSum")
      == 1u);
    BOOST_TEST(glslTest::parse("#define TYPE vec3\nuniform TYPE uLight;\n").uniforms.at("uLight").type == "vec3");
}

BOOST_AUTO_TEST_CASE(WhatItDoesNotUnderstandThrows)
{
    for(const char* source :
        {"#define F(x) x\n", "#endif\n", "#if 1\nfloat a;\n", "#error stop\n", "#else\n",
         "#if 1\n#else\n#else\n#endif\n", "#unknown\n", "float a\n", "void main() {\n", "/* open\n"})
        BOOST_CHECK_THROW(glslTest::parse(source), std::runtime_error);
    // (#error only where it is compiled)
    BOOST_CHECK_NO_THROW(glslTest::parse("#if 0\n#error stop\n#endif\n"));
}

BOOST_AUTO_TEST_CASE(StagesLinkByNameAndType)
{
    const glslTest::Interface vertex =
      glslTest::parse("uniform vec2 uPeriod;\nvarying vec2 vTex;\nvarying float vShade;\n");
    BOOST_TEST(glslTest::getLinkErrors(vertex, glslTest::parse("uniform vec2 uPeriod;\nvarying vec2 vTex;\n")).empty());
    BOOST_TEST(glslTest::getLinkErrors(
                 vertex, glslTest::parse("uniform vec3 uPeriod;\nvarying vec3 vTex;\nvarying float vNo;\n"))
               == (std::set<std::string>{"uPeriod", "vNo", "vTex"}));
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(GBufferBodySuite)

BOOST_AUTO_TEST_CASE(GroundMaskOfTheBodies)
{
    const glslTest::Interface vertex = glslTest::parse(glsl::Source("frame/GBuffer.body.vert.glsl").text());
    const glslTest::Interface fragment = glslTest::parse(glsl::Source("frame/GBuffer.body.frag.glsl").text());
    BOOST_TEST(glslTest::getLinkErrors(vertex, fragment).empty());
    // The uniforms the G-buffer sets for each draw of bodies
    BOOST_TEST(fragment.getUniformNames()
                 == (std::set<std::string>{"gbScale", "groundTex", "hasGround", "hasHeight", "heightTex", "minAlpha",
                                           "quantized", "tex"}),
               boost::test_tools::per_element());
    BOOST_TEST(fragment.uniforms.at("groundTex").type == "sampler2D");
    // The shader reads the ground mask with the threshold of the loader
    BOOST_TEST_REQUIRE(fragment.constants.count("GROUND_MIN") == 1u);
    BOOST_TEST(fragment.constants.at("GROUND_MIN") * 255. == static_cast<double>(hdAssets::GBUFFER_GROUND_MIN),
               boost::test_tools::tolerance(1e-9));
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(MaskProgramSuite)

BOOST_AUTO_TEST_CASE(BothVariantsLinkWithTheVertexStage)
{
    const glslTest::Interface vertex = glslTest::parse(glsl::Source("frame/MaskProgram.vert.glsl").text());
    const glslTest::Interface single = glslTest::parse(glsl::Source("frame/MaskProgram.frag.glsl").text());
    const glslTest::Interface batch = glslTest::parse(glsl::Source("frame/MaskProgram.batch.frag.glsl").text());
    BOOST_TEST(glslTest::getLinkErrors(vertex, single).empty());
    BOOST_TEST(glslTest::getLinkErrors(vertex, batch).empty());
    // Both variants take the uniforms of maskProgram::setUniforms and the two texture units
    BOOST_TEST(single.getUniformNames() == (std::set<std::string>{"full", "light", "lightScale", "steps", "tex"}),
               boost::test_tools::per_element());
    BOOST_TEST(batch.getUniformNames() == single.getUniformNames(), boost::test_tools::per_element());
    // The batch reads the write bits from the fourth value of the draw attribute (dual source outputs need GLSL 1.30)
    BOOST_TEST_REQUIRE(vertex.attributes.count("drawValues") == 1u);
    BOOST_TEST(vertex.attributes.at("drawValues").type == "vec4");
    BOOST_TEST(batch.varyings.count("writeBits") == 1u);
    BOOST_TEST(single.version == 120u);
    BOOST_TEST(batch.version == 130u);
}

BOOST_AUTO_TEST_SUITE_END()
