// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/core/PostChain.h"
#include <boost/test/unit_test.hpp>
#include <locale>
#include <map>
#include <string>

using graphicsMod::PostChainDesc;

namespace {
PostChainDesc parse(const std::string& json)
{
    const std::map<std::string, std::string> files = {{"a.frag", "#version 120\nvoid main() {}\n"},
                                                      {"b.frag", "// comment\n#version 330\nvoid main() {}\n"}};
    return PostChainDesc::parse(json, [&files](const std::string& name) { return files.at(name); });
}

/// Decimal ',' and thousands separator '.', like de_DE (the system locale becomes the global locale of the game)
struct GermanNumbers : std::numpunct<char>
{
    char do_decimal_point() const override { return ','; }
    char do_thousands_sep() const override { return '.'; }
    std::string do_grouping() const override { return "\3"; }
};

struct GlobalLocale
{
    std::locale prev;
    explicit GlobalLocale(const std::locale& loc) : prev(std::locale::global(loc)) {}
    ~GlobalLocale() { std::locale::global(prev); }
};

const std::string HEAD = R"({"format": "s2rtt-look", "version": 1, "name": "test", )";
} // namespace

BOOST_AUTO_TEST_SUITE(PostChainSuite)

BOOST_AUTO_TEST_CASE(SinglePass)
{
    const PostChainDesc desc = parse(HEAD + R"("passes": [{"shader": "a.frag", "inputs": ["src"], "outputs": ["out"],
        "uniforms": {"saett": [0.2], "wbGain": [0.9, 1.0, 1.1]}}]})");
    BOOST_TEST(desc.name == "test");
    BOOST_TEST(desc.divisor == 4u);
    BOOST_TEST_REQUIRE(desc.passes.size() == 1u);
    BOOST_TEST(desc.passes[0].uniforms.at("wbGain").size() == 3u);
    BOOST_TEST(desc.passes[0].uniforms.at("saett")[0] == 0.2f);
    BOOST_TEST(!desc.needsMask());
    BOOST_TEST(!desc.needsHalfFloat());
    BOOST_TEST(desc.glslVersion() == 120u);
}

BOOST_AUTO_TEST_CASE(ChainWithMaskAndVariants)
{
    const PostChainDesc desc = parse(HEAD + R"("teiler": 2,
        "textures": {"M": {"size": "low", "format": "rgba16f", "linear": true}},
        "passes": [{"shader": "b.frag", "inputs": ["src", "maske"], "outputs": ["M"]},
                   {"shader": "a.frag", "inputs": ["src", "M"], "outputs": ["out"], "uniforms": {"k": [1]}}],
        "varianten": {"winterworld": {"a.frag": {"k": [2]}}}})");
    BOOST_TEST(desc.divisor == 2u);
    BOOST_TEST(desc.needsMask());
    BOOST_TEST(desc.needsHalfFloat());
    BOOST_TEST(desc.textures.at("M").lowRes);
    BOOST_TEST(desc.textures.at("M").linear);
    BOOST_TEST(desc.glslVersion() == 330u);
    BOOST_TEST(desc.variants.at("winterworld").at("a.frag").at("k")[0] == 2.f);
}

BOOST_AUTO_TEST_CASE(InvalidChains)
{
    const auto pass = [](const std::string& in, const std::string& out) {
        return R"({"shader": "a.frag", "inputs": [")" + in + R"("], "outputs": [")" + out + R"("]})";
    };
    // Wrong format, no passes, last pass not writing out, unknown or unwritten textures, reserved names
    BOOST_CHECK_THROW(parse(R"({"format": "other", "version": 1, "passes": []})"), std::runtime_error);
    BOOST_CHECK_THROW(parse(HEAD + R"("passes": []})"), std::runtime_error);
    BOOST_CHECK_THROW(parse(HEAD + R"("textures": {"T": {}}, "passes": [)" + pass("src", "T") + "]}"),
                      std::runtime_error);
    BOOST_CHECK_THROW(parse(HEAD + R"("passes": [)" + pass("src", "X") + "]}"), std::runtime_error);
    BOOST_CHECK_THROW(parse(HEAD + R"("textures": {"T": {}}, "passes": [)" + pass("T", "out") + "]}"),
                      std::runtime_error);
    BOOST_CHECK_THROW(parse(HEAD + R"("textures": {"src": {}}, "passes": [)" + pass("src", "out") + "]}"),
                      std::runtime_error);
    BOOST_CHECK_THROW(parse(HEAD + R"("passes": [)" + pass("src", "out") + "," + pass("src", "out") + "]}"),
                      std::runtime_error);
    BOOST_CHECK_THROW(parse(HEAD + R"("passes": [)" + pass("src", "out") + R"(], "varianten": {"v": {"c.frag": {}}}})"),
                      std::runtime_error);
    BOOST_CHECK_THROW(parse(HEAD + R"("teiler": 0, "passes": [)" + pass("src", "out") + "]}"), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(VersionsAndNumbersIgnoreLocale)
{
    const GlobalLocale german(std::locale(std::locale::classic(), new GermanNumbers));
    BOOST_TEST(graphicsMod::parseGlVersion("4.60", 100) == 460u);
    BOOST_TEST(graphicsMod::parseGlVersion("4.6 (Compatibility Profile) Mesa 25.2.3", 10) == 46u);
    BOOST_TEST(graphicsMod::parseGlVersion("1.20", 100) == 120u);
    BOOST_TEST(graphicsMod::parseGlVersion("4.60 NVIDIA", 100) == 460u);
    BOOST_TEST(graphicsMod::parseGlVersion("3.3.0 NVIDIA 550.1", 10) == 33u);
    BOOST_TEST(graphicsMod::parseGlVersion("4.5", 100) == 405u);
    BOOST_TEST(graphicsMod::parseGlVersion("", 100) == 0u);
    BOOST_TEST(graphicsMod::parseGlVersion(nullptr, 100) == 0u);
    BOOST_TEST(graphicsMod::parseGlVersion("OpenGL ES 3.2", 10) == 0u);
    const PostChainDesc desc = parse(HEAD + R"("passes": [{"shader": "b.frag", "inputs": ["src"], "outputs": ["out"],
        "uniforms": {"wbGain": [0.88, 1.0, 1.125]}}]})");
    BOOST_TEST(desc.glslVersion() == 330u);
    BOOST_TEST(desc.passes[0].uniforms.at("wbGain")[0] == 0.88f);
    BOOST_TEST(desc.passes[0].uniforms.at("wbGain")[2] == 1.125f);
}

BOOST_AUTO_TEST_SUITE_END()
