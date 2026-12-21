// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/SpriteBatch.h"
#include "graphicsMod/terrain/GroundPatches.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <vector>

namespace gp = graphicsMod::groundPatches;
namespace sb = graphicsMod::spriteBatch;

BOOST_AUTO_TEST_SUITE(GroundPatches)

BOOST_AUTO_TEST_CASE(RimsOfAllPatchesBeforeTheirCores)
{
    // Two patches of overlapping objects: textures 1/2/3 and 4/5/6 (patch, core, cover)
    const std::array<float, 8> vertices = {0.f, 0.f, 0.f, 8.f, 8.f, 8.f, 8.f, 0.f};
    const std::array<float, 8> texCoords = {0.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f, 0.f};
    graphicsMod::frame::SpriteArrays arrays;
    arrays.vertices = vertices.data();
    arrays.texCoords = texCoords.data();
    arrays.color = {255, 255, 255, 128};
    graphicsMod::frame::SpriteTexture first;
    first.patch = 1;
    first.patchCore = 2;
    first.patchCover = 3;
    graphicsMod::frame::SpriteTexture second;
    second.patch = 4;
    second.patchCore = 5;
    second.patchCover = 6;

    gp::Patches patches;
    BOOST_TEST(patches.empty());
    patches.add(first, arrays);
    patches.setShade(0.5f);
    patches.add(second, arrays);
    BOOST_TEST(patches.size() == 2u);

    // Each whole in the order of adding, then the cores: the rim of the first shows only where the second leaves it
    sb::Batch batch;
    patches.appendTo(batch);
    const std::vector<sb::Draw>& draws = batch.getDraws();
    BOOST_TEST_REQUIRE(draws.size() == 4u);
    BOOST_TEST(draws[0].texture == 1u);
    BOOST_TEST(draws[1].texture == 4u);
    BOOST_TEST(draws[2].texture == 2u);
    BOOST_TEST(draws[3].texture == 5u);
    // Drawn in the colors of the sprite (its constant color per vertex), as the sprite would have been
    const std::vector<sb::Vertex>& drawn = batch.getVertices();
    BOOST_TEST_REQUIRE(drawn.size() == 16u);
    BOOST_TEST(drawn[2].x == 8.f);
    BOOST_TEST(drawn[2].v == 1.f);
    BOOST_TEST(drawn[5].color[3] == 128);

    patches.clear();
    BOOST_TEST(patches.empty());
}

BOOST_AUTO_TEST_SUITE_END()
