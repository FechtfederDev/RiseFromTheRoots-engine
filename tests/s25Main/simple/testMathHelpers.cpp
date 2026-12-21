// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/core/MathHelpers.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <cstdint>
#include <set>

namespace math = graphicsMod::math;

BOOST_AUTO_TEST_SUITE(GraphicsModMathHelpers)

BOOST_AUTO_TEST_CASE(SmoothstepAndFractFollowGlsl)
{
    BOOST_TEST(math::smoothstep(0.2f, 0.6f, 0.1f) == 0.f);
    BOOST_TEST(math::smoothstep(0.2f, 0.6f, 0.2f) == 0.f);
    BOOST_TEST(math::smoothstep(0.2f, 0.6f, 0.4f) == 0.5f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(math::smoothstep(0.2f, 0.6f, 0.6f) == 1.f);
    BOOST_TEST(math::smoothstep(0.2f, 0.6f, 2.f) == 1.f);
    BOOST_TEST(math::fract(2.25f) == 0.25f);
    BOOST_TEST(math::fract(-0.25f) == 0.75f);
}

BOOST_AUTO_TEST_CASE(SameBitsTellsZeroSignsAndFindsNanEqual)
{
    const std::array<float, 3> a = {{1.f, 0.f, std::nanf("")}};
    std::array<float, 3> b = a;
    BOOST_TEST(math::isSameBits(a.data(), b.data(), a.size()));
    b[1] = -0.f;
    BOOST_TEST(!math::isSameBits(a.data(), b.data(), a.size()));
    BOOST_TEST(math::isSameBits(a.data(), b.data(), 1u));
    BOOST_TEST(math::isSameBits(a.data(), b.data(), 0u));
}

BOOST_AUTO_TEST_CASE(WrapRepeats)
{
    constexpr unsigned size = 5;
    for(int v = -12; v <= 12; v++)
    {
        const unsigned w = math::wrapIndex(v, size);
        BOOST_TEST(w < size);
        BOOST_TEST(static_cast<int>(w) == ((v % 5) + 5) % 5);
        BOOST_TEST(math::wrapIndex(v + static_cast<int>(size), size) == w);
    }
    BOOST_TEST(math::wrapPeriod(7.5, 3.) == 1.5);
    BOOST_TEST(math::wrapPeriod(-0.5f, 2.f) == 1.5f);
    BOOST_TEST(math::wrapPeriod(4.f, 2.f) == 0.f);
}

BOOST_AUTO_TEST_CASE(VectorsOfAnySize)
{
    const std::array<float, 2> a = {{3.f, 4.f}};
    const std::array<float, 3> b = {{1.f, 2.f, 2.f}};
    BOOST_TEST(math::dot(a, a) == 25.f);
    BOOST_TEST(math::length(a) == 5.f);
    BOOST_TEST(math::length(b) == 3.f);
}

BOOST_AUTO_TEST_CASE(NeighboursOfTheNodeGrid)
{
    // Map of 4 x 4 nodes, odd rows shifted half a node to the right: node (1, 1) and its neighbours in the order of
    // RttR's Direction (W, NW, NE, E, SE, SW)
    constexpr unsigned w = 4, h = 4;
    const std::array<unsigned, 6> odd = {{1 * w + 0, 0 * w + 1, 0 * w + 2, 1 * w + 2, 2 * w + 2, 2 * w + 1}};
    const std::array<unsigned, 6> even = {{2 * w + 0, 1 * w + 0, 1 * w + 1, 2 * w + 2, 3 * w + 1, 3 * w + 0}};
    for(unsigned dir = 0; dir < 6; dir++)
    {
        BOOST_TEST(math::neighbourIndex(1, 1, dir, w, h) == odd[dir]);
        BOOST_TEST(math::neighbourIndex(1, 2, dir, w, h) == even[dir]);
    }
    // Wraps around at the edges of the map
    BOOST_TEST(math::neighbourIndex(0, 0, 0, w, h) == 0 * w + 3);
    BOOST_TEST(math::neighbourIndex(0, 0, 1, w, h) == 3 * w + 3);
    BOOST_TEST(math::neighbourIndex(3, 3, 4, w, h) == 0 * w + 0);
}

BOOST_AUTO_TEST_CASE(GridHashIsStableAndSpreads)
{
    // The baked textures depend on these values: the hash must not change
    constexpr math::GridHash a(math::HASH_KEYS_A), b(math::HASH_KEYS_B), c(math::HASH_KEYS_C);
    static_assert(a(0, 0, 0) == 0u);
    BOOST_TEST(a(1, 2, 3) != b(1, 2, 3));
    BOOST_TEST(b(1, 2, 3) != c(1, 2, 3));
    std::set<uint32_t> values;
    float sum = 0.f;
    constexpr unsigned n = 64;
    for(unsigned y = 0; y < n; y++)
    {
        for(unsigned x = 0; x < n; x++)
        {
            values.insert(b(x, y, 7u));
            const float u = b.unit(x, y, 7u);
            BOOST_TEST((u >= 0.f && u < 1.f));
            sum += u;
        }
    }
    BOOST_TEST(values.size() == n * n);
    BOOST_TEST(sum / (n * n) == 0.5f, boost::test_tools::tolerance(0.02f));
    BOOST_TEST(b.unit(1, 2, 3) == static_cast<float>(b(1, 2, 3) >> 8) / 16777216.f);
}

BOOST_AUTO_TEST_CASE(HashCellInUnitRange)
{
    for(float y = -3.f; y < 3.f; y += 0.5f)
    {
        for(float x = -3.f; x < 3.f; x += 0.5f)
        {
            const float v = math::hashCell(x, y);
            BOOST_TEST((v >= 0.f && v < 1.f));
        }
    }
    BOOST_TEST(math::hashCell(1.f, 2.f) != math::hashCell(2.f, 1.f));
}

BOOST_AUTO_TEST_SUITE_END()
