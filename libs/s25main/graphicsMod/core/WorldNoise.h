// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <vector>

/// Noise for shaders of the graphics mod that is fixed to the world and wraps with the map: gradient noise on a square
/// lattice rotated by a rational angle, so neither the lattice nodes nor the axes show (value noise on an axis aligned
/// grid gives square patterns). Game independent, used by the water surface and offered to other terrain shaders.
///
/// A layer is described by its cell size (ground pixels) and its rotation (p, q), whole numbers: the lattice is spanned
/// by (q, p) and (-p, q) in "base units", its cells are sqrt(p^2 + q^2) base units wide and rotated by atan2(p, q).
/// Since the base units per map period (getBase) are a multiple of p^2 + q^2, the rotated lattice repeats exactly with
/// the map, so the noise continues seamlessly where the map wraps around. Lattice nodes are hashed by their base
/// coordinates modulo the period, exactly (small whole numbers in float).
namespace graphicsMod::worldNoise {

/// GLSL 1.20 functions without #version (also valid GLSL 3.30), to be put in front of a shader:
///   vec3 worldNoise(vec2 b, vec2 base, vec2 rot)
/// b: position in base units (ground position * base / period + shift), base: getBase, rot: (p, q).
/// Returns the noise value (about -1..1, standard deviation about 0.43) and its derivative per base unit.
const char* getGlsl();

/// Base units of a layer across the map period (per axis at least p^2 + q^2 and a multiple of it), chosen so the
/// rotated cells are close to cellSize ground pixels
std::array<float, 2> getBase(float cellSize, const std::array<float, 2>& rotation,
                             const std::array<float, 2>& periodPx);
/// Size of the rotated cells in ground pixels along x for the given base
float getCellPx(const std::array<float, 2>& rotation, const std::array<float, 2>& base,
                const std::array<float, 2>& periodPx);

/// Value of the noise at b (base units) on the CPU, the twin of worldNoise in GLSL (same hash, same lattice)
float evaluate(const std::array<float, 2>& b, const std::array<float, 2>& base, const std::array<float, 2>& rot);
/// Largest absolute value that bake() keeps (the noise itself stays below sqrt(2))
constexpr float BAKE_RANGE = 1.5f;
/// The noise of one layer over one map period as a grid of width x height bytes: texel (i, j) holds the value at the
/// center ((i + 0.5) / width * base.x, (j + 0.5) / height * base.y), mapped from -BAKE_RANGE..BAKE_RANGE to 0..255.
/// Read with linear filtering and repeat at b / base, the noise comes without hashing (and wraps with the map).
std::vector<std::uint8_t> bake(const std::array<float, 2>& base, const std::array<float, 2>& rot, unsigned width,
                               unsigned height);

} // namespace graphicsMod::worldNoise
