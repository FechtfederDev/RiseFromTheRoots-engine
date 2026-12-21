// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/overview/OverviewPainter.h"
#include <boost/test/unit_test.hpp>
#include <atomic>
#include <cmath>
#include <memory>
#include <random>
#include <utility>
#include <vector>

namespace overview = graphicsMod::overview;
using overview::Growth;
using overview::Node;
using overview::Painter;
using overview::Scene;
using overview::Sight;
using overview::Surface;

namespace {
constexpr unsigned WIDTH = 48, HEIGHT = 40;
constexpr unsigned MAX_WIDTH = 384;
constexpr float LAND_STRENGTH = 0.3f;
constexpr unsigned NUM_TERRAINS = 4;

Scene makeScene()
{
    Scene scene;
    scene.width = WIDTH;
    scene.height = HEIGHT;
    scene.terrains.resize(NUM_TERRAINS);
    scene.terrains[0] = {Surface::Land, {{120.f, 150.f, 70.f}}, nullptr};
    scene.terrains[1] = {Surface::Water, {{20.f, 50.f, 90.f}}, nullptr};
    scene.terrains[2] = {Surface::Snow, {{230.f, 230.f, 235.f}}, nullptr};
    scene.terrains[3] = {Surface::Lava, {{186.f, 62.f, 22.f}}, nullptr};
    overview::GroundTexture texture;
    texture.size = 16;
    for(unsigned i = 0; i < texture.size * texture.size * 3u; ++i)
        texture.rgb.push_back(static_cast<uint8_t>(60u + i * 37u % 130u));
    scene.terrains[0].texture = std::make_shared<const overview::GroundTexture>(std::move(texture));
    scene.playerColors = {{{32.f, 64.f, 216.f}}, {{232.f, 24.f, 24.f}}};
    return scene;
}

struct Randomizer
{
    std::mt19937 rng{42}; // NOLINT(cert-msc51-cpp): the same map in every run
    unsigned operator()(const unsigned count) { return static_cast<unsigned>(rng() % count); }
    void change(Node& node)
    {
        node.terrain1 = static_cast<uint8_t>((*this)(NUM_TERRAINS));
        node.terrain2 = static_cast<uint8_t>((*this)(NUM_TERRAINS));
        node.altitude = static_cast<uint8_t>((*this)(40));
        node.growth = static_cast<Growth>((*this)(3));
        node.owner = static_cast<uint8_t>((*this)(3));
    }
};

/// Random ground: a visible disc, fog around it and the rest never seen
std::vector<Node> makeNodes(Randomizer& random)
{
    std::vector<Node> nodes(static_cast<size_t>(WIDTH) * HEIGHT);
    for(unsigned i = 0; i < nodes.size(); ++i)
    {
        random.change(nodes[i]);
        const float distance =
          std::hypot(static_cast<float>(i % WIDTH) - WIDTH / 2.f, static_cast<float>(i / WIDTH) - HEIGHT / 2.f);
        nodes[i].sight = distance < 9.f ? Sight::Visible : distance < 14.f ? Sight::Fog : Sight::Unseen;
    }
    return nodes;
}
} // namespace

BOOST_AUTO_TEST_SUITE(OverviewPainterSuite)

// Nothing about a node the player has not seen changes a single pixel
BOOST_AUTO_TEST_CASE(UnseenNodesAreNotInThePicture)
{
    Randomizer random;
    std::vector<Node> nodes = makeNodes(random);
    Painter painter(makeScene(), MAX_WIDTH);
    painter.paint(nodes, LAND_STRENGTH);
    unsigned numUnseen = 0;
    for(Node& node : nodes)
    {
        if(node.sight == Sight::Unseen)
        {
            random.change(node);
            ++numUnseen;
        }
    }
    BOOST_TEST_REQUIRE(numUnseen > 100u);
    Painter other(makeScene(), MAX_WIDTH);
    other.paint(nodes, LAND_STRENGTH);
    BOOST_TEST((painter.getPixels() == other.getPixels()));
}

// Where the nearest node is unseen all is black, so a filter of the texture brings in nothing but black
BOOST_AUTO_TEST_CASE(UnseenNodesAreBlack)
{
    Randomizer random;
    const std::vector<Node> nodes = makeNodes(random);
    Painter painter(makeScene(), MAX_WIDTH);
    painter.paint(nodes, LAND_STRENGTH);
    const float pxPerNode = static_cast<float>(painter.getWidth()) / WIDTH;
    const float pxPerRow = static_cast<float>(painter.getHeight()) / HEIGHT;
    unsigned numLit = 0;
    for(unsigned i = 0; i < nodes.size(); ++i)
    {
        const unsigned row = i / WIDTH;
        const float nodeX = static_cast<float>(i % WIDTH) + (row % 2u ? 1.f : 0.5f);
        const auto x = static_cast<unsigned>(nodeX * pxPerNode) % painter.getWidth();
        const auto y = static_cast<unsigned>((static_cast<float>(row) + 0.5f) * pxPerRow);
        const uint8_t* const pixel = &painter.getPixels()[(static_cast<size_t>(y) * painter.getWidth() + x) * 4u];
        const unsigned sum = pixel[0] + pixel[1] + pixel[2];
        if(nodes[i].sight == Sight::Unseen)
            BOOST_TEST_REQUIRE(sum == 0u);
        else if(sum > 0u)
            ++numLit;
        BOOST_TEST_REQUIRE(pixel[3] == 0xFF);
    }
    BOOST_TEST(numLit > 100u);
}

// Painting only the changed parts gives the picture of painting all of it
BOOST_AUTO_TEST_CASE(PartsEqualTheWhole)
{
    Randomizer random;
    std::vector<Node> nodes = makeNodes(random);
    Painter painter(makeScene(), MAX_WIDTH);
    painter.paint(nodes, LAND_STRENGTH);
    BOOST_TEST(painter.paint(nodes, LAND_STRENGTH).empty());
    bool hasPaintedParts = false;
    for(unsigned round = 0; round < 8u; ++round)
    {
        Node& node = nodes[random(static_cast<unsigned>(nodes.size()))];
        if(round % 2u)
            node.owner = static_cast<uint8_t>((node.owner + 1u) % 3u);
        else
            random.change(node);
        node.sight = static_cast<Sight>(random(3));
        const float strength = round == 5u ? 0.f : LAND_STRENGTH;
        size_t numPixels = 0;
        for(const overview::PixelRect& part : painter.paint(nodes, strength))
            numPixels += static_cast<size_t>(part.width) * part.height;
        hasPaintedParts |= numPixels > 0u && numPixels * 4u < painter.getPixels().size();
        Painter whole(makeScene(), MAX_WIDTH);
        whole.paint(nodes, strength);
        BOOST_TEST((painter.getPixels() == whole.getPixels()));
    }
    BOOST_TEST(hasPaintedParts);
}

BOOST_AUTO_TEST_CASE(CancelledPaintingStopsAtOnce)
{
    Randomizer random;
    Painter painter(makeScene(), MAX_WIDTH);
    const std::atomic<bool> isCancelled{true};
    BOOST_TEST(painter.paint(makeNodes(random), LAND_STRENGTH, &isCancelled).empty());
}

BOOST_AUTO_TEST_SUITE_END()
