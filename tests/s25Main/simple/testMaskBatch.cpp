// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/MaskBatch.h"
#include "graphicsMod/MaskProgram.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ostream>
#include <vector>

namespace mb = graphicsMod::maskBatch;
namespace mp = graphicsMod::maskProgram;

namespace {
constexpr std::array<GLboolean, 4> BODY = {GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE};
constexpr std::array<GLboolean, 4> SHADOW = {GL_FALSE, GL_FALSE, GL_TRUE, GL_FALSE};
constexpr std::array<GLboolean, 4> PLAYER = {GL_FALSE, GL_TRUE, GL_FALSE, GL_FALSE};

mp::Values flat(std::array<GLfloat, 3> color, GLfloat minAlpha = 0.5f)
{
    mp::Values v;
    v.mode = mp::Mode::Flat;
    v.color = color;
    v.minAlpha = minAlpha;
    return v;
}

/// A sprite of two quads (8 vertices) of 10 x 10 units each at (x, y), texture coordinate (i / 8, 1 - i / 8)
struct Sprite
{
    std::array<GLfloat, 16> vertices{}, texCoords{};
    Sprite(float x, float y)
    {
        const std::array<float, 8> corners = {0.f, 0.f, 10.f, 0.f, 10.f, 10.f, 0.f, 10.f};
        for(unsigned i = 0; i < 8; i++)
        {
            vertices[i * 2] = x + corners[(i % 4) * 2];
            vertices[i * 2 + 1] = y + corners[(i % 4) * 2 + 1];
            texCoords[i * 2] = static_cast<float>(i) / 8.f;
            texCoords[i * 2 + 1] = 1.f - static_cast<float>(i) / 8.f;
        }
    }
};

mb::Key body(unsigned texture)
{
    return mb::makeKey(mb::Kind::Body, texture, 0, BODY, flat({}));
}
mb::Key shadow(unsigned texture)
{
    return mb::makeKey(mb::Kind::Shadow, texture, 0, SHADOW, flat({0.f, 0.f, 1.f}, 0.f));
}
mb::Key player(unsigned texture)
{
    return mb::makeKey(mb::Kind::Player, texture, 0, PLAYER, flat({}));
}

/// Adds the first quad of a sprite at (x, y)
void add(mb::Batch& batch, const mb::Key& key, float x, float y = 0.f)
{
    const Sprite s(x, y);
    batch.add(key, flat({}), s.vertices.data(), s.texCoords.data(), 0, 4);
}

/// Per run its texture and the first vertices of its draws (vertex 4 n = the n-th draw added)
struct RunOf
{
    unsigned texture;
    std::vector<GLint> firsts;
    bool operator==(const RunOf& o) const { return texture == o.texture && firsts == o.firsts; }
};
std::ostream& operator<<(std::ostream& os, const RunOf& r)
{
    os << "tex " << r.texture << ":";
    for(const GLint f : r.firsts)
        os << " " << f / 4;
    return os;
}
std::vector<RunOf> runsOf(mb::Batch& batch)
{
    std::vector<RunOf> result;
    for(const mb::Run& r : batch.getRuns())
    {
        RunOf run{r.key.texture, {}};
        for(size_t i = r.begin; i < r.begin + r.size; i++)
        {
            run.firsts.push_back(batch.getFirsts()[i]);
            BOOST_TEST(batch.getCounts()[i] == 4);
        }
        result.push_back(run);
    }
    return result;
}
} // namespace

BOOST_AUTO_TEST_SUITE(MaskBatch)

BOOST_AUTO_TEST_CASE(DrawAttributeCodes)
{
    // Flat: color code r * 65536 + g * 256 + b of the 8 bit channels, exact in float
    const mp::DrawAttribute bodyValues = mp::drawAttribute(flat({3.f / 255.f, 0.f, 0.f}, 0.5f));
    BOOST_TEST(bodyValues[0] == 0.f);
    BOOST_TEST(bodyValues[1] == 0.5f);
    BOOST_TEST(bodyValues[2] == 3.f * 65536.f);
    BOOST_TEST(mp::drawAttribute(flat({1.f, 1.f, 1.f}))[2] == 16777215.f);
    BOOST_TEST(mp::drawAttribute(flat({0.f, 7.f / 255.f, 0.f}))[2] == 7.f * 256.f);
    // Soft shadow: the strength; light and sun: the layer code
    mp::Values soft;
    soft.mode = mp::Mode::SoftShadow;
    soft.strength = 255.f / 64.f;
    BOOST_TEST(mp::drawAttribute(soft)[0] == 1.f);
    BOOST_TEST(mp::drawAttribute(soft)[2] == 255.f / 64.f);
    mp::Values sun;
    sun.mode = mp::Mode::Sun;
    sun.layer = 5.f / 255.f;
    sun.foot = 12.f;
    sun.shadow = {3.f, 4.f};
    BOOST_TEST(mp::drawAttribute(sun)[0] == 3.f);
    BOOST_TEST(mp::drawAttribute(sun)[2] == 5.f);
    const mp::LightAttribute sunLight = mp::lightAttribute(sun);
    BOOST_TEST(sunLight[0] == 12.f);
    BOOST_TEST(sunLight[1] == 3.f);
    BOOST_TEST(sunLight[2] == 4.f);
    mp::Values light;
    light.mode = mp::Mode::Light;
    light.slope = {2.f, -1.f};
    const mp::LightAttribute slope = mp::lightAttribute(light);
    BOOST_TEST(slope[0] == 2.f);
    BOOST_TEST(slope[1] == -1.f);
    BOOST_TEST(slope[2] == 0.f);
    BOOST_TEST(mp::lightAttribute(flat({0.f, 0.f, 0.f}))[0] == 0.f);
}

BOOST_AUTO_TEST_CASE(RoundHalfAwayAsLround)
{
    // Both are monotonic step functions with their steps at the halves: equal at each half and the float before it
    // means equal in between (here [-1024, 1024], the codes are in [0, 255])
    for(int k = -1024; k < 1024; k++)
    {
        const float half = static_cast<float>(k) + 0.5f;
        for(const float v : {half, std::nextafter(half, -2048.f), std::nextafter(half, 2048.f)})
            BOOST_TEST(mp::roundHalfAway(v) == std::lround(v));
    }
    // A sweep over the floats in [0, 256), the colors and layers as codes
    unsigned differ = 0;
    const auto fromBits = [](uint32_t bits) {
        float f;
        std::memcpy(&f, &bits, sizeof(f));
        return f;
    };
    for(uint32_t bits = 0; fromBits(bits) < 256.f; bits += 997)
        differ += mp::roundHalfAway(fromBits(bits)) != std::lround(fromBits(bits)) ? 1u : 0u;
    BOOST_TEST(differ == 0u);
    for(const float v : {0.f, -0.f, 0.49999997f, -0.49999997f, 8388607.5f, 16777216.f, -16777216.f, 1e12f, -1e12f})
        BOOST_TEST(mp::roundHalfAway(v) == std::lround(v));
}

BOOST_AUTO_TEST_CASE(KeysOfDraws)
{
    // Unlit draws: the uniforms do not count, the texture, map, kind and mask do
    const mb::Key a = mb::makeKey(mb::Kind::Body, 3, 0, BODY, flat({1.f / 255.f, 0.f, 0.f}));
    const mb::Key b = mb::makeKey(mb::Kind::Body, 3, 0, BODY, flat({2.f / 255.f, 0.f, 0.f}, 0.f));
    BOOST_TEST((a == b));
    BOOST_TEST(mb::KeyHash()(a) == mb::KeyHash()(b));
    BOOST_TEST(!(a == mb::makeKey(mb::Kind::Body, 4, 0, BODY, flat({}))));
    BOOST_TEST(!(a == mb::makeKey(mb::Kind::Body, 3, 9, BODY, flat({}))));
    BOOST_TEST(!(a == mb::makeKey(mb::Kind::Player, 3, 0, BODY, flat({}))));
    BOOST_TEST(!(a == mb::makeKey(mb::Kind::Body, 3, 0, {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE}, flat({}))));
    // Lit draws: their uniforms are part of the key, the attributes are not
    mp::Values sun;
    sun.mode = mp::Mode::Sun;
    sun.lightScale = {0.5f, 0.25f};
    sun.steps = 4.f;
    sun.full = {0.75f, -2.f};
    sun.foot = 10.f;
    const mb::Key lit = mb::makeKey(mb::Kind::Body, 3, 9, BODY, sun);
    BOOST_TEST(lit.lit);
    mp::Values sun2 = sun;
    sun2.foot = 20.f;
    sun2.layer = 7.f / 255.f;
    BOOST_TEST((lit == mb::makeKey(mb::Kind::Body, 3, 9, BODY, sun2)));
    sun2.steps = 2.f;
    BOOST_TEST(!(lit == mb::makeKey(mb::Kind::Body, 3, 9, BODY, sun2)));
    const mp::Values back = mb::uniformsOf(lit);
    BOOST_TEST((back.mode == mp::Mode::Sun));
    BOOST_TEST(back.lightScale[0] == 0.5f);
    BOOST_TEST(back.lightScale[1] == 0.25f);
    BOOST_TEST(back.steps == 4.f);
    BOOST_TEST(back.full[0] == 0.75f);
    BOOST_TEST(back.full[1] == -2.f);
    // Light: steps and full shadow do not count
    mp::Values light = sun;
    light.mode = mp::Mode::Light;
    mp::Values light2 = light;
    light2.steps = 1.f;
    light2.full = {};
    BOOST_TEST((mb::makeKey(mb::Kind::Body, 3, 9, BODY, light) == mb::makeKey(mb::Kind::Body, 3, 9, BODY, light2)));
    BOOST_TEST(!(mb::makeKey(mb::Kind::Body, 3, 9, BODY, light) == lit));
}

BOOST_AUTO_TEST_CASE(BodiesKeepTheirOrderWhereTheyOverlap)
{
    mb::Batch batch;
    BOOST_TEST(batch.empty());
    // Far apart: the third joins the first, past the second
    add(batch, body(1), 0.f);
    add(batch, body(2), 1000.f);
    add(batch, body(1), 2000.f);
    BOOST_TEST(batch.getNumDraws() == 3u);
    BOOST_TEST(runsOf(batch) == (std::vector<RunOf>{{1, {0, 8}}, {2, {4}}}), boost::test_tools::per_element());
    batch.clear();
    BOOST_TEST(batch.empty());
    BOOST_TEST(batch.getVertices().empty());
    // Overlapping (or near, in the same cell): drawn in their order
    add(batch, body(1), 0.f);
    add(batch, body(2), 5.f);
    add(batch, body(1), 0.f);
    add(batch, body(2), 10.5f, 10.5f);
    BOOST_TEST(runsOf(batch) == (std::vector<RunOf>{{1, {0}}, {2, {4}}, {1, {8}}, {2, {12}}}),
               boost::test_tools::per_element());
    batch.clear();
    // The same key one after the other joins, overlapping or not
    add(batch, body(1), 0.f);
    add(batch, body(1), 0.f);
    add(batch, body(1), 3000.f);
    BOOST_TEST(runsOf(batch) == (std::vector<RunOf>{{1, {0, 4, 8}}}), boost::test_tools::per_element());
    batch.clear();
    // A body past a shadow mark or a player color it overlaps: no
    add(batch, body(1), 0.f);
    add(batch, shadow(5), 0.f);
    add(batch, body(1), 0.f);
    add(batch, player(1), 100.f);
    add(batch, body(1), 100.f);
    BOOST_TEST(runsOf(batch) == (std::vector<RunOf>{{1, {0}}, {5, {4}}, {1, {8}}, {1, {12}}, {1, {16}}}),
               boost::test_tools::per_element());
    // (the cells wrap around: a draw a whole grid away counts as near)
    batch.clear();
    const float grid = mb::CELL_SIZE * static_cast<float>(mb::GRID_SIZE);
    add(batch, body(1), 0.f);
    add(batch, body(2), grid);
    add(batch, body(1), 0.f, grid);
    BOOST_TEST(runsOf(batch).size() == 3u);
}

BOOST_AUTO_TEST_CASE(ShadowsAndPlayerColorsCommute)
{
    mb::Batch batch;
    // Shadow marks pass shadow marks and player colors, not bodies
    add(batch, shadow(5), 0.f);
    add(batch, shadow(6), 0.f);
    add(batch, player(1), 0.f);
    add(batch, shadow(5), 0.f);
    add(batch, body(2), 0.f);
    add(batch, shadow(6), 0.f);
    BOOST_TEST(runsOf(batch) == (std::vector<RunOf>{{5, {0, 12}}, {6, {4}}, {1, {8}}, {2, {16}}, {6, {20}}}),
               boost::test_tools::per_element());
    batch.clear();
    // Player colors pass shadow marks, not other player colors or bodies
    add(batch, player(1), 0.f);
    add(batch, shadow(5), 0.f);
    add(batch, player(1), 0.f);
    add(batch, player(2), 0.f);
    add(batch, player(1), 0.f);
    BOOST_TEST(runsOf(batch) == (std::vector<RunOf>{{1, {0, 8}}, {5, {4}}, {2, {12}}, {1, {16}}}),
               boost::test_tools::per_element());
    // A draw joins only the last run of its key
    batch.clear();
    add(batch, body(1), 0.f);
    add(batch, body(2), 0.f);
    add(batch, body(1), 0.f);
    add(batch, body(3), 500.f);
    add(batch, body(1), 1000.f);
    BOOST_TEST(runsOf(batch) == (std::vector<RunOf>{{1, {0}}, {2, {4}}, {1, {8, 16}}, {3, {12}}}),
               boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(ManyKeys)
{
    // More keys than the batch has slots at first: each is found again after it grew, also after a clear
    mb::Batch batch;
    constexpr unsigned NUM = 3000;
    for(unsigned round = 0; round < 2; round++)
    {
        for(unsigned pass = 0; pass < 2; pass++)
        {
            for(unsigned t = 1; t <= NUM; t++)
                add(batch, shadow(t), 0.f);
        }
        const std::vector<mb::Run>& runs = batch.getRuns();
        BOOST_TEST_REQUIRE(runs.size() == NUM);
        for(unsigned t = 1; t <= NUM; t++)
        {
            BOOST_TEST(runs[t - 1].key.texture == t);
            BOOST_TEST(runs[t - 1].size == 2u);
            BOOST_TEST(batch.getFirsts()[runs[t - 1].begin + 1] == static_cast<GLint>(4 * (NUM + t - 1)));
        }
        batch.clear();
    }
}

BOOST_AUTO_TEST_CASE(WriteBitsOfMasks)
{
    BOOST_TEST(mb::writeBits(BODY) == 7.f);
    BOOST_TEST(mb::writeBits(SHADOW) == 4.f);
    BOOST_TEST(mb::writeBits(PLAYER) == 2.f);
    BOOST_TEST(mb::writeBits({GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE}) == 15.f);
    BOOST_TEST(mb::writeBits({GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE}) == 0.f);
}

BOOST_AUTO_TEST_CASE(Vertices)
{
    mb::Batch batch;
    const Sprite s(10.f, 20.f);
    // The second quad of a sprite, a player color
    batch.add(player(1), flat({0.f, 2.f / 255.f, 0.f}), s.vertices.data(), s.texCoords.data(), 4, 4);
    mp::Values sun;
    sun.mode = mp::Mode::Sun;
    sun.layer = 5.f / 255.f;
    sun.minAlpha = 0.25f;
    sun.foot = 12.f;
    sun.shadow = {3.f, 4.f};
    batch.add(mb::makeKey(mb::Kind::Body, 1, 9, BODY, sun), sun, s.vertices.data(), s.texCoords.data(), 0, 8);
    BOOST_TEST(batch.getNumDraws() == 2u);
    // Position, texture coordinate, draw values, write bits, light values, in the order added
    const std::vector<GLfloat>& v = batch.getVertices();
    BOOST_TEST_REQUIRE(v.size() == 12u * mb::FLOATS_PER_VERTEX);
    const std::vector<GLfloat> first(v.begin(), v.begin() + mb::FLOATS_PER_VERTEX);
    BOOST_TEST(first
                 == (std::vector<GLfloat>{s.vertices[8], s.vertices[9], s.texCoords[8], s.texCoords[9], 0.f, 0.5f,
                                          512.f, 2.f, 0.f, 0.f, 0.f}),
               boost::test_tools::per_element());
    const size_t lit = 4u * mb::FLOATS_PER_VERTEX;
    const std::vector<GLfloat> second(v.begin() + lit, v.begin() + lit + mb::FLOATS_PER_VERTEX);
    BOOST_TEST(second
                 == (std::vector<GLfloat>{s.vertices[0], s.vertices[1], s.texCoords[0], s.texCoords[1], 3.f, 0.25f, 5.f,
                                          7.f, 12.f, 3.f, 4.f}),
               boost::test_tools::per_element());
    BOOST_TEST(v[11u * mb::FLOATS_PER_VERTEX + 1] == s.vertices[15]);
    // A draw of 8 vertices
    const std::vector<mb::Run>& runs = batch.getRuns();
    BOOST_TEST_REQUIRE(runs.size() == 2u);
    BOOST_TEST(batch.getFirsts()[runs[1].begin] == 4);
    BOOST_TEST(batch.getCounts()[runs[1].begin] == 8);
}

BOOST_AUTO_TEST_SUITE_END()
