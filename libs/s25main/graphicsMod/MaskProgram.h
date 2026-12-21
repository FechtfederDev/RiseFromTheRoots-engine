// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <glad/glad.h>
#include <array>

/// One GLSL program for all draws of sprites in the mask pass (captureMask): the flat ids of a body, the soft shadow
/// of an HD texture and the light of the wall light (graphicsMod::wallLight). What a draw writes (mode, value, minimum
/// alpha) comes as vertex attributes, so draws of different sprites need no change of uniforms in between and the
/// mask pass can draw many of them with one call (captureMask::beginBatch).
///
/// Why one program: a sprite takes two or three draws with different outputs, a few thousand sprites per frame at
/// small zoom. With a program each for the soft shadow and the light and the fixed function for the rest, the mask
/// pass changed the program up to four times per sprite, and every change between the fixed function and a program
/// costs the driver far more than the draw itself (CPU bound at small zoom). The output is the same as that of
/// the fixed function and the programs before, bit for bit.
namespace graphicsMod::maskProgram {

enum class Mode : GLint
{
    /// Output (color, texture alpha) where the texture alpha is above minAlpha: the texture environment of the fixed
    /// function body (constant color, texture alpha) with its alpha test
    Flat = 0,
    /// Soft shadow of an HD texture: only black pixels, blue = min(alpha * strength, 1), alpha 1
    SoftShadow = 1,
    /// Body with a light map (texture unit 1): red = layer, alpha = light of the map moved by the slope
    Light = 2,
    /// As Light, the slope from the height of the pixel above the foot of the object (wall_light_sun_height)
    Sun = 3
};

/// Values of a draw; only those of its mode count
struct Values
{
    Mode mode = Mode::Flat;
    /// Flat: the output color, each channel a multiple of 1/255
    std::array<GLfloat, 3> color{};
    GLfloat minAlpha = 0.f;
    GLfloat strength = 1.f;
    /// Light and sun: the layer in red, a multiple of 1/255
    GLfloat layer = 0.f;
    /// Texture coordinate of the image * lightScale = that of the map
    std::array<GLfloat, 2> lightScale{1.f, 1.f};
    /// Light: sunny side times x, then plus y steps of the mask
    std::array<GLfloat, 2> slope{1.f, 0.f};
    /// Sun: y of the foot, height of half the sun on the object (wallLight::getSunCenter) and width of the ramp, number
    /// of steps (0 none), and in full shadow: sunny side times x, then plus y steps
    GLfloat foot = 0.f;
    std::array<GLfloat, 2> shadow{};
    GLfloat steps = 0.f;
    std::array<GLfloat, 2> full{};
};

/// As std::lround(value) for |value| < 2^62 (rounding half away from zero) without the call into the library: the sum
/// in double is exact for every float
inline long roundHalfAway(float value)
{
    const double d = value;
    return static_cast<long>(d < 0. ? d - 0.5 : d + 0.5);
}

/// Generic vertex attributes of the program, bound before it is linked (not aliased with the conventional ones on any
/// driver, the G-buffer uses 6 for its bodies as well)
constexpr GLuint DRAW_ATTRIBUTE = 6;
constexpr GLuint LIGHT_ATTRIBUTE = 7;
/// Mode, minimum alpha and value of the mode (flat: color code r * 65536 + g * 256 + b, soft shadow: strength, light
/// and sun: layer code)
using DrawAttribute = std::array<GLfloat, 3>;
/// Light: slope; sun: foot and shadow; else 0
using LightAttribute = std::array<GLfloat, 3>;

/// The attributes of a draw with v
DrawAttribute drawAttribute(const Values& v);
LightAttribute lightAttribute(const Values& v);

/// Variants of the program with the same output
enum class Variant
{
    /// The output into the target (draw buffer 0, nothing into draw buffer 1), the draw sets write mask and blending
    Single,
    /// The output and its write mask as source of dual source blending (GL 3.3): a batch draws all its runs with one
    /// write mask and blend function (captureMask), the vertices carry the channels written (DRAW_ATTRIBUTE w)
    Batch
};

/// The program, linked on first use in this GL context; 0 without GLSL or if it fails (logged once)
GLuint get(Variant variant = Variant::Single);
/// Sets the uniforms of the mode of v (light and sun: map scale, steps, full shadow) that differ from those set last
/// in the variant. Its program must be bound.
void setUniforms(const Values& v, Variant variant = Variant::Single);
/// Sets the attributes of a draw without attribute arrays (glVertexAttrib), if they differ from those set last
void setAttributes(const Values& v);
/// The values of the attributes in GL are unknown: after a draw with arrays for them (GL leaves them undefined)
void forgetAttributes();

} // namespace graphicsMod::maskProgram
