// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiTokens.h"
#include <optional>
#include <string>

/// TrueType fonts of the interface theme (stb_truetype): one glyph atlas per face and pixel size, made on first use, so
/// the texts are drawn 1:1 in screen pixels at every GUI scale. Glyphs the font lacks are reported, the caller draws
/// such a text with the bitmap font of the original.
namespace graphicsMod::uiFont {

enum class Face
{
    /// Running text (Inter)
    Text,
    /// Titles in inscription capitals (Libertinus Serif Display)
    Title,
    /// The face of the titles in capitals and small letters, for a text to read (a message on parchment)
    Letter
};

/// Files of the faces in the font folder of RTTR
constexpr const char* TEXT_FILE = "Inter-Regular.ttf";
constexpr const char* TITLE_FILE = "LibertinusSerifDisplay-Regular.otf";

/// Read the faces from the folder. False (and logged) if one is missing or unreadable; the fonts stay off then.
bool load(const std::string& folder);
bool isLoaded();
/// Forget the faces and atlases (tests, a new folder)
void unload();

/// Height of the capital letters at the size in pixels (em size)
float getCapHeight(Face face, unsigned pixels);
/// Width of the text in pixels, letterSpacing in units of the size added after every letter; nothing if the face
/// lacks a glyph of the text
std::optional<float> getWidth(Face face, unsigned pixels, const std::u32string& text, float letterSpacing = 0.f);
/// Draw the text with the baseline starting at (x, baseline) in the units of the current matrix, which must map one
/// unit to one screen pixel. False without drawing if the face lacks a glyph or the atlas could not be made.
bool draw(Face face, unsigned pixels, float x, float baseline, const std::u32string& text, uiTokens::Rgba color,
          float letterSpacing = 0.f);

/// Text decoded from UTF-8
std::u32string decode(const std::string& text);
/// UTF-8 of the text
std::string encode(const std::u32string& text);
/// The text in capitals (Latin, Greek and Cyrillic letters), for the inscription capitals of titles
std::u32string toUpper(std::u32string text);

} // namespace graphicsMod::uiFont
