// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/SpriteBatch.h"
#include "graphicsMod/core/Glsl.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <set>
#include <string>
#include <vector>

namespace sb = graphicsMod::spriteBatch;

BOOST_AUTO_TEST_SUITE(GraphicsModSpriteBatch)

BOOST_AUTO_TEST_CASE(VerticesAsTheSpriteClassesSetThemUp)
{
    sb::Batch batch;
    // A sprite with a color per vertex (glSmartBitmap), then one with a constant color (glArchivItem_Bitmap)
    const std::array<float, 8> v1 = {1.f, 2.f, 1.f, 5.f, 4.f, 5.f, 4.f, 2.f};
    const std::array<float, 8> t1 = {0.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f, 0.f};
    const std::array<unsigned char, 16> c1 = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    graphicsMod::frame::SpriteArrays a1;
    a1.vertices = v1.data();
    a1.texCoords = t1.data();
    a1.colors = c1.data();
    batch.add(7, 4, a1, 0.f);
    BOOST_TEST(!batch.hasColor());
    graphicsMod::frame::SpriteArrays a2 = a1;
    a2.colors = nullptr;
    a2.color = {200, 100, 50, 25};
    batch.add(7, 4, a2, 0.5f);
    BOOST_TEST(batch.hasColor());
    BOOST_TEST(batch.getColor()[0] == 200);
    BOOST_TEST(batch.getColor()[3] == 25);

    const std::vector<sb::Vertex>& vertices = batch.getVertices();
    BOOST_TEST_REQUIRE(vertices.size() == 8u);
    BOOST_TEST(vertices[2].x == 4.f);
    BOOST_TEST(vertices[2].y == 5.f);
    BOOST_TEST(vertices[2].u == 1.f);
    BOOST_TEST(vertices[2].v == 1.f);
    BOOST_TEST(vertices[2].color[0] == 9);
    BOOST_TEST(vertices[2].color[3] == 12);
    BOOST_TEST(vertices[5].color[0] == 200);
    BOOST_TEST(vertices[5].color[2] == 50);
    const std::vector<sb::Draw>& draws = batch.getDraws();
    BOOST_TEST_REQUIRE(draws.size() == 2u);
    BOOST_TEST(draws[1].first == 4);
    BOOST_TEST(draws[1].count == 4);
    BOOST_TEST(draws[1].minAlpha == 0.5f);
    // A constant color after one per vertex: the current color stays the last constant one
    batch.add(8, 4, a1, 0.f);
    BOOST_TEST(batch.getColor()[0] == 200);
    batch.clear();
    BOOST_TEST(batch.empty());
    BOOST_TEST(!batch.hasColor());
}

BOOST_AUTO_TEST_CASE(RunsKeepTheOrder)
{
    sb::Batch batch;
    const std::array<float, 16> v = {};
    graphicsMod::frame::SpriteArrays a;
    a.vertices = v.data();
    a.texCoords = v.data();
    // textures 1 1 2 1 1, the last with the alpha test of a body
    batch.add(1, 4, a, 0.f);
    batch.add(1, 8, a, 0.f);
    batch.add(2, 4, a, 0.f);
    batch.add(1, 4, a, 0.f);
    batch.add(1, 4, a, 0.3f);
    BOOST_TEST(batch.runEnd(0) == 2u);
    BOOST_TEST(batch.runEnd(2) == 3u);
    BOOST_TEST(batch.runEnd(3) == 4u);
    BOOST_TEST(batch.runEnd(4) == 5u);
    BOOST_TEST(batch.getDraws()[2].first == 12);
}

BOOST_AUTO_TEST_CASE(ShadingDrawsKeepTheColorAndRunApart)
{
    sb::Batch batch;
    const std::array<float, 8> v = {};
    graphicsMod::frame::SpriteArrays body;
    body.vertices = v.data();
    body.texCoords = v.data();
    body.color = {10, 20, 30, 40};
    graphicsMod::frame::SpriteArrays shade = body;
    shade.color = {255, 255, 255, 255};
    // The shade of the ground under a sprite, then its body; the same texture shading again
    batch.add(1, 4, body, 0.f);
    batch.add(2, 4, shade, 0.f, sb::Blend::Shade);
    batch.add(2, 4, shade, 0.f, sb::Blend::Shade);
    batch.add(2, 4, body, 0.f);
    BOOST_TEST((batch.getDraws()[1].blend == sb::Blend::Shade));
    BOOST_TEST((batch.getDraws()[3].blend == sb::Blend::Normal));
    BOOST_TEST(batch.runEnd(1) == 3u);
    BOOST_TEST(batch.runEnd(3) == 4u);
    // The color after the batch is that of the last sprite, not of the shade
    BOOST_TEST(batch.getVertices()[4].color[0] == 255);
    BOOST_TEST(batch.getColor()[0] == 10);
    batch.clear();
    batch.add(2, 4, shade, 0.f, sb::Blend::Shade);
    BOOST_TEST(!batch.hasColor());
}

BOOST_AUTO_TEST_CASE(SoftEdgesRunApart)
{
    sb::Batch batch;
    const std::array<float, 8> v = {};
    graphicsMod::frame::SpriteArrays a;
    a.vertices = v.data();
    a.texCoords = v.data();
    // A body with the alpha test, the same leaning with a soft edge (a tree in a gust), with and without light
    const std::array<GLubyte, 16> light = {};
    batch.add(1, 4, a, 0.3f);
    batch.addSoftEdge(1, 4, a, nullptr, 0.3f);
    batch.addSoftEdge(1, 4, a, light.data(), 0.3f);
    batch.add(1, 4, a, 0.3f);
    BOOST_TEST(!batch.getDraws()[0].softEdge);
    BOOST_TEST(batch.getDraws()[1].softEdge);
    BOOST_TEST(batch.runEnd(0) == 1u);
    BOOST_TEST(batch.runEnd(1) == 3u);
    BOOST_TEST(batch.runEnd(3) == 4u);
}

BOOST_AUTO_TEST_CASE(SoftEdgesKeepTheColorOfTheSpriteAndAddTheLight)
{
    constexpr float scale = 255.f / sb::SOFT_EDGE_WHITE;
    const std::array<float, 8> v = {};
    const std::array<GLubyte, 16> colors = {255, 128, 0, 200, 255, 128, 0, 200, 255, 128, 0, 200, 255, 128, 0, 200};
    const std::array<GLubyte, 16> light = {0, 0, 0, 7, 128, 126, 105, 7, 255, 252, 210, 7, 0, 0, 0, 7};
    graphicsMod::frame::SpriteArrays a;
    a.vertices = v.data();
    a.texCoords = v.data();
    a.colors = colors.data();
    sb::Batch batch;
    batch.addSoftEdge(1, 4, a, light.data(), 0.3f);
    batch.addSoftEdge(1, 4, a, nullptr, 0.3f);
    for(unsigned i = 0; i < 8; i++)
    {
        const sb::Vertex& vertex = batch.getVertices()[i];
        for(unsigned c = 0; c < 3; c++)
        {
            // The program scales it back: the colour of the sprite and the light, to half a step of the byte
            const int sum = colors[c] + (i < 4 ? light[i * 4 + c] : 0);
            BOOST_TEST(std::abs(vertex.color[c] * scale - static_cast<float>(sum)) <= scale / 2.f + 1e-3f);
        }
        // The alpha stays that of the sprite
        BOOST_TEST(vertex.color[3] == colors[3]);
    }
    // White without a light stays white exactly
    BOOST_TEST(batch.getVertices()[0].color[0] * scale == 255.f);
}

BOOST_AUTO_TEST_CASE(SoftEdgeProgramTakesTheTextureAndTheAlphaTest)
{
    namespace glsl = graphicsMod::glsl;
    const glslTest::Interface vertex = glslTest::parse(glsl::Source("sprites/SoftEdge.vert.glsl").text());
    const glslTest::Interface fragment = glslTest::parse(glsl::Source("sprites/SoftEdge.frag.glsl").text());
    BOOST_TEST(fragment.getUniformNames() == (std::set<std::string>{"uMinAlpha", "uTex"}),
               boost::test_tools::per_element());
    BOOST_TEST(fragment.uniforms.at("uTex").type == "sampler2D");
    BOOST_TEST(fragment.uniforms.at("uMinAlpha").type == "float");
    BOOST_TEST(vertex.uniforms.at("uColorScale").type == "float");
    BOOST_TEST(glslTest::getLinkErrors(vertex, fragment).empty(), boost::test_tools::per_element());
}

BOOST_AUTO_TEST_SUITE_END()
