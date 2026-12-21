// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

/// Small numeric helpers shared by the features of the graphics mod (textures baked on the CPU, motion, the node grid
/// of the map). They follow the GLSL functions of the same name, so CPU and shader code read alike.
namespace graphicsMod::math {

/// Pi in single precision, for the float math of the baked textures and the motion of the figures
constexpr float PI = 3.14159265f;
/// A full turn in double precision, for the phases of the effects driven by the game time
constexpr double TWO_PI = 6.283185307179586;
/// The whole in percent, for the values of the register in percent
constexpr float PERCENT = 100.f;

/// count values at a and b the same bit for bit, unlike ==: -0 is not 0 and a NaN equals itself. For the keys of
/// caches that hold a result as long as its input stays the very same. T: no padding between its bytes.
template<typename T>
bool isSameBits(const T* a, const T* b, size_t count)
{
    static_assert(std::is_trivially_copyable_v<T>, "compared as bytes");
    // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the bytes are what is compared
    return count == 0 || std::memcmp(a, b, count * sizeof(T)) == 0;
}

/// Hermite step as GLSL smoothstep: 0 up to e0, 1 from e1 on, smooth in between
inline float smoothstep(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

/// Fractional part as GLSL fract (also for negative x: x - floor(x))
inline float fract(float x)
{
    return x - std::floor(x);
}

/// Hash of the lattice cell (cx, cy) in [0, 1) as the GLSL hash of the world noise (hash12 of Dave Hoskins)
inline float hashCell(float cx, float cy)
{
    float p0 = fract(cx * 0.1031f), p1 = fract(cy * 0.1031f), p2 = fract(cx * 0.1031f);
    const float d = p0 * (p1 + 33.33f) + p1 * (p2 + 33.33f) + p2 * (p0 + 33.33f);
    p0 += d;
    p1 += d;
    p2 += d;
    return fract((p0 + p1) * p2);
}

/// Index v wrapped into 0..size-1, also for negative v (the map and the textures repeat). size must not be 0.
inline unsigned wrapIndex(int v, unsigned size)
{
    const int s = static_cast<int>(size);
    return static_cast<unsigned>(((v % s) + s) % s);
}

/// A distance on the repeating map the short way across its edge (size is that of the map in the same unit)
inline int wrapShortest(const int distance, const int size)
{
    if(2 * distance > size)
        return distance - size;
    if(-2 * distance > size)
        return distance + size;
    return distance;
}

/// Value v wrapped into [0, period) for a positive period (phases, positions on the repeating map)
template<typename T>
T wrapPeriod(T v, T period)
{
    const T r = std::fmod(v, period);
    return r < T(0) ? r + period : r;
}

/// Dot product and length of small float vectors (std::array as used by the features)
template<std::size_t N>
float dot(const std::array<float, N>& a, const std::array<float, N>& b)
{
    float s = a[0] * b[0];
    for(std::size_t i = 1; i < N; i++)
        s += a[i] * b[i];
    return s;
}
template<std::size_t N>
float length(const std::array<float, N>& a)
{
    return std::sqrt(dot(a, a));
}

/// Index of the neighbour of node (x, y) on a map of width x height nodes that wraps around, odd rows shifted half a
/// node to the right as in RttR. dir in the order of RttR's Direction: 0 W, 1 NW, 2 NE, 3 E, 4 SE, 5 SW.
inline unsigned neighbourIndex(unsigned x, unsigned y, unsigned dir, unsigned width, unsigned height)
{
    int nx = static_cast<int>(x), ny = static_cast<int>(y);
    const int odd = static_cast<int>(y & 1u);
    switch(dir)
    {
        case 0: nx -= 1; break;
        case 1:
            nx -= 1 - odd;
            ny -= 1;
            break;
        case 2:
            nx += odd;
            ny -= 1;
            break;
        case 3: nx += 1; break;
        case 4:
            nx += odd;
            ny += 1;
            break;
        default:
            nx -= 1 - odd;
            ny += 1;
            break;
    }
    nx = (nx + static_cast<int>(width)) % static_cast<int>(width);
    ny = (ny + static_cast<int>(height)) % static_cast<int>(height);
    return static_cast<unsigned>(ny) * width + static_cast<unsigned>(nx);
}

/// Multipliers of the three inputs of GridHash. Each set gives its own stream of numbers: a feature keeps its set, so
/// its baked textures stay the same.
struct HashKeys
{
    constexpr HashKeys(uint32_t keyX, uint32_t keyY, uint32_t keySalt) : x(keyX), y(keyY), salt(keySalt) {}
    uint32_t x, y, salt;
};
/// The sets in use (odd constants with well mixed bits)
constexpr HashKeys HASH_KEYS_A{0x2c1b3c6du, 0x297a2d39u, 0x9e3779b1u};
constexpr HashKeys HASH_KEYS_B{0x8da6b343u, 0xd8163841u, 0xcb1ab31fu};
constexpr HashKeys HASH_KEYS_C{0x9e3779b1u, 0x85ebca77u, 0xc2b2ae3du};

/// Integer hash of a grid point and a salt (whole numbers only: the same on every platform), finalized like the
/// 32 bit mixer of MurmurHash3 with the constants of "lowbias32"
class GridHash
{
public:
    constexpr explicit GridHash(const HashKeys& keys) : keys_(keys) {}

    constexpr uint32_t operator()(uint32_t x, uint32_t y, uint32_t salt) const
    {
        uint32_t h = x * keys_.x ^ y * keys_.y ^ salt * keys_.salt;
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        h *= 0x846ca68bu;
        h ^= h >> 16;
        return h;
    }
    /// The hash as a number in [0, 1) (its upper 24 bits)
    constexpr float unit(uint32_t x, uint32_t y, uint32_t salt) const
    {
        return static_cast<float>((*this)(x, y, salt) >> 8) / 16777216.f;
    }

private:
    HashKeys keys_;
};

} // namespace graphicsMod::math
