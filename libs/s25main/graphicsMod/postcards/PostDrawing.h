// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "graphicsMod/postcards/PostCardStack.h"
#include "graphicsMod/ui/UiFont.h"
#include <string>
#include <vector>

/// What the cards and the window of the messages draw alike. Display only.
namespace graphicsMod::postCards {

/// How strong the colour of an attack is on the ground of its card and of its row
constexpr float ATTACK_GROUND_ALPHA = 0.22f;

/// The picture fitted into the box and centred: that of the map with its HD graphic, else the symbol of the category
void drawPicture(const Picture& picture, const Rect& box);
/// The same filling its box: larger than the picture of the original, as far as the HD graphic stays clear
void drawLargePicture(const Picture& picture, const Rect& box);
/// The symbol of the category, as on the buttons of the post office
void drawCategory(PostCategory category, const Rect& box);
/// The lines of the text in this width, the last one ending in dots where there are more
std::vector<std::string> getTextLines(const std::string& text, uiFont::Face face, float size, int maxWidth,
                                      unsigned maxLines);

} // namespace graphicsMod::postCards
