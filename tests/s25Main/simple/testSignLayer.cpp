// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/SignLayer.h"
#include "graphicsMod/SpriteBatch.h"
#include "graphicsMod/core/Glsl.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <set>
#include <string>
#include <vector>

namespace sb = graphicsMod::spriteBatch;
namespace sl = graphicsMod::signLayer;

namespace {
/// Textures of a sign and of the sprites
constexpr unsigned SIGN = 1;
constexpr unsigned TREE = 2;
constexpr unsigned HOUSE = 3;
/// Alpha test that leaves out the shadow in the texture of a sprite
constexpr float BODY_ALPHA = 0.27f;

/// A quad of 40 x 40 pixels with its top left corner at (x, y)
class Quad
{
public:
    Quad(const float x, const float y) : corners_{x, y, x, y + SIZE, x + SIZE, y + SIZE, x + SIZE, y}
    {
        arrays_.vertices = corners_.data();
        arrays_.texCoords = corners_.data();
    }
    Quad(const Quad&) = delete;
    Quad& operator=(const Quad&) = delete;
    const graphicsMod::frame::SpriteArrays& getArrays() const { return arrays_; }

private:
    static constexpr float SIZE = 40.f;
    std::array<float, 8> corners_;
    graphicsMod::frame::SpriteArrays arrays_;
};

/// The objects of an image drawn one after the other
struct Image
{
    sl::Signs signs;
    sb::Batch sprites;

    void drawSign(const float x, const float y) { signs.add(SIGN, Quad(x, y).getArrays()); }
    void drawSprite(const unsigned texture, const float x, const float y, const sb::Blend blend = sb::Blend::Normal)
    {
        const size_t first = sprites.getDraws().size();
        sprites.add(texture, 4, Quad(x, y).getArrays(), 0.f, blend);
        signs.cover(sprites, first, BODY_ALPHA);
    }
    /// Textures of the layer in the order drawn, those that hide what is drawn before them negative
    std::vector<int> getLayer() const
    {
        std::vector<int> result;
        for(const sb::Draw& draw : signs.getBatch().getDraws())
            result.push_back(static_cast<int>(draw.texture) * (draw.blend == sb::Blend::Erase ? -1 : 1));
        return result;
    }
};
} // namespace

BOOST_AUTO_TEST_SUITE(SignLayerSuite)

BOOST_FIXTURE_TEST_CASE(SpritesDrawnAfterASignHideIt, Image)
{
    // The tree behind the sign does not hide it, the house in front of it does, also far from the origin
    for(const float x : {100.f, 50000.f, -300.f})
    {
        signs.clear();
        drawSprite(TREE, x, 180.f);
        drawSign(x, 200.f);
        BOOST_TEST(!signs.isCovered());
        drawSprite(HOUSE, x + 10.f, 220.f);
        BOOST_TEST(signs.isCovered());
        BOOST_TEST(getLayer() == (std::vector<int>{SIGN, -int(HOUSE)}), boost::test_tools::per_element());
    }
}

BOOST_FIXTURE_TEST_CASE(ASignHidesWhatIsDrawnBeforeIt, Image)
{
    // Each sprite stands between the sign behind and the sign in front of it
    drawSign(100.f, 200.f);
    drawSprite(TREE, 100.f, 210.f);
    drawSign(100.f, 228.f);
    drawSprite(HOUSE, 100.f, 240.f);
    BOOST_TEST(getLayer() == (std::vector<int>{SIGN, -int(TREE), SIGN, -int(HOUSE)}), boost::test_tools::per_element());
}

BOOST_FIXTURE_TEST_CASE(SpritesFarFromTheSignsAreNotKept, Image)
{
    drawSprite(TREE, 100.f, 200.f);
    BOOST_TEST(signs.empty());
    drawSign(100.f, 200.f);
    drawSprite(TREE, 1100.f, 200.f);
    drawSprite(TREE, 100.f, 1200.f);
    BOOST_TEST(!signs.isCovered());
    BOOST_TEST(getLayer() == (std::vector<int>{SIGN}), boost::test_tools::per_element());
    signs.clear();
    BOOST_TEST(signs.empty());
    // (the place of a sign of the image before is forgotten)
    drawSprite(TREE, 100.f, 200.f);
    BOOST_TEST(signs.empty());
}

BOOST_FIXTURE_TEST_CASE(OnlyTheBodyOfASpriteHidesASign, Image)
{
    drawSign(100.f, 200.f);
    // The shade of the ground under a sprite and the light on its leaves do not hide it
    drawSprite(HOUSE, 100.f, 200.f, sb::Blend::Shade);
    drawSprite(TREE, 100.f, 200.f, sb::Blend::add);
    BOOST_TEST(!signs.isCovered());
    // The shadow in the texture of a sprite neither: the alpha test leaves it out
    drawSprite(TREE, 100.f, 200.f);
    BOOST_TEST_REQUIRE(signs.isCovered());
    BOOST_TEST(signs.getBatch().getDraws().back().minAlpha == BODY_ALPHA);
}

BOOST_FIXTURE_TEST_CASE(ASpriteHidesAsItIsDrawn, Image)
{
    // A frame of a blended sway leaning in the wind: its vertices, its share (alpha) and its soft edge
    constexpr float treeAlpha = 0.5f;
    const Quad quad(110.f, 190.f);
    graphicsMod::frame::SpriteArrays arrays = quad.getArrays();
    arrays.color = {255, 255, 255, 80};
    drawSign(100.f, 200.f);
    sprites.add(HOUSE, 4, Quad(0.f, 0.f).getArrays(), 0.f);
    sprites.addSoftEdge(TREE, 4, arrays, nullptr, treeAlpha);
    signs.cover(sprites, 1, BODY_ALPHA);
    const std::vector<sb::Draw>& draws = signs.getBatch().getDraws();
    BOOST_TEST_REQUIRE(draws.size() == 2u);
    BOOST_TEST(draws[1].texture == TREE);
    BOOST_TEST(draws[1].softEdge);
    BOOST_TEST(draws[1].minAlpha == treeAlpha);
    BOOST_TEST_REQUIRE(draws[1].count == 4);
    for(int i = 0; i < draws[1].count; i++)
    {
        const sb::Vertex& vertex = signs.getBatch().getVertices()[draws[1].first + i];
        BOOST_TEST(vertex.x == arrays.vertices[i * 2]);
        BOOST_TEST(vertex.y == arrays.vertices[i * 2 + 1]);
        BOOST_TEST(vertex.color[3] == 80);
    }
}

BOOST_AUTO_TEST_CASE(ProgramTakesTheLayer)
{
    namespace glsl = graphicsMod::glsl;
    const glslTest::Interface vertex = glslTest::parse(glsl::Source("light/ObjectShadow.vert.glsl").text());
    const glslTest::Interface fragment = glslTest::parse(glsl::Source("sprites/SignLayer.frag.glsl").text());
    BOOST_TEST(fragment.getUniformNames() == (std::set<std::string>{"uInvSize", "uLayer"}),
               boost::test_tools::per_element());
    BOOST_TEST(fragment.uniforms.at("uLayer").type == "sampler2D");
    BOOST_TEST(fragment.uniforms.at("uInvSize").type == "vec2");
    BOOST_TEST(glslTest::getLinkErrors(vertex, fragment).empty(), boost::test_tools::per_element());
}

BOOST_AUTO_TEST_SUITE_END()
