// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlButton.h"
#include "ctrlBaseText.h"

/// Button mit Text
class ctrlTextButton : public ctrlButton, public ctrlBaseText
{
public:
    ctrlTextButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                   const std::string& text, const glFont* font, const std::string& tooltip);

    /// Changes width so at most this many chars can be shown
    void resizeForMaxChars(unsigned numChars);

protected:
    /// Offset of text to origin of the button
    static constexpr unsigned contentOffset = 2;

    /// Draw actual content (text here)
    void drawContent() const override;
    /// Color of the text in the current state of the button
    unsigned GetCurrentTextColor() const;
};
