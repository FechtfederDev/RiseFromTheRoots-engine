// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <iosfwd>
#include <map>
#include <set>
#include <string>

/// What the driver sees of a GLSL 1.20 shader: the text after the preprocessor and the declarations at file scope.
/// Lets the tests check the interface between the code and its shaders (the uniforms the code sets, the constants
/// both share, the variants chosen by #define, the varyings of a program) without a GL context.
namespace glslTest {

/// GLSL version of the shaders of the graphics mod (OpenGL 2.1)
constexpr unsigned MOD_VERSION = 120;

struct Variable
{
    std::string type;
    /// Number of elements of an array, 0 for a single value
    unsigned count = 0;

    bool operator==(const Variable& other) const { return type == other.type && count == other.count; }
    bool operator!=(const Variable& other) const { return !(*this == other); }
};
std::ostream& operator<<(std::ostream& out, const Variable& variable);

struct Interface
{
    /// Number of the #version line, 0 without one
    unsigned version = 0;
    std::map<std::string, Variable> uniforms;
    std::map<std::string, Variable> attributes;
    std::map<std::string, Variable> varyings;
    /// Constants at file scope whose value is a number or an expression of numbers and earlier constants
    std::map<std::string, double> constants;
    /// Functions defined at file scope
    std::set<std::string> functions;
    /// Macros defined at the end of the text, with their values
    std::map<std::string, std::string> defines;
    /// Identifiers in the compiled code (variables, functions, built-ins such as gl_FragCoord or fwidth)
    std::set<std::string> identifiers;

    bool uses(const std::string& name) const { return identifiers.count(name) > 0; }
    std::set<std::string> getUniformNames() const;
};

/// Runs the preprocessor over source and collects the declarations of the text it keeps. Understands #version,
/// #define without parameters, #undef, #if, #ifdef, #ifndef, #elif, #else and #endif with defined, !, comparisons,
/// arithmetic, && and ||. Throws std::runtime_error for what it does not understand (an unbalanced #endif, a macro
/// with parameters, #error in the kept text), so a test does not pass by accident.
Interface parse(const std::string& source);

/// Functions of library (e.g. the world noise) that program does not define (empty if the program includes it)
std::set<std::string> getMissingFunctions(const Interface& program, const Interface& library);

/// Names that keep the two stages from linking: varyings the fragment shader reads that the vertex shader does not
/// write with the same type, uniforms both declare with different types. Empty if they link.
std::set<std::string> getLinkErrors(const Interface& vertex, const Interface& fragment);

} // namespace glslTest
