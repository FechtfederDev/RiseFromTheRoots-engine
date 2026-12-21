// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>

/// 3 x 3 matrices on RGB colors (0..1), row by row; uploaded with glUniformMatrix3fv(..., GL_TRUE, ...)
namespace graphicsMod::colorMatrix {

using Matrix = std::array<float, 9>;
using Color = std::array<float, 3>;

constexpr Matrix IDENTITY = {{1.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f}};
/// Weights of the luma (as in the shaders of the mod)
constexpr Color LUMA = {{0.299f, 0.587f, 0.114f}};

inline float getLuma(const Color& color)
{
    return (LUMA[0] * color[0]) + (LUMA[1] * color[1]) + (LUMA[2] * color[2]);
}

/// The luma times brightness, the chroma (the color minus its luma) times saturation
constexpr Matrix makeToneMatrix(float brightness, float saturation)
{
    Matrix m{};
    for(unsigned row = 0; row < 3; row++)
    {
        for(unsigned col = 0; col < 3; col++)
            m[(row * 3) + col] = brightness * (((1.f - saturation) * LUMA[col]) + (row == col ? saturation : 0.f));
    }
    return m;
}

inline Color apply(const Matrix& m, const Color& color)
{
    Color out{};
    for(unsigned row = 0; row < 3; row++)
        out[row] = (m[row * 3] * color[0]) + (m[(row * 3) + 1] * color[1]) + (m[(row * 3) + 2] * color[2]);
    return out;
}

} // namespace graphicsMod::colorMatrix
