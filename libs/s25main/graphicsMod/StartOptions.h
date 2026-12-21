// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <optional>
#include <string>

struct GraphicsModSettings;

/// Start of the graphics mod: loads the HD graphics, the font of the texts over the buildings and the look and applies
/// the switches, from the settings and the options of the command line
namespace graphicsMod::startOptions {

/// The options of the command line, nothing where one is not given
struct Options
{
    /// Folder of the HD graphics, of the look and of the font
    std::optional<std::string> hd, look, overlayFont;
    /// --hd behaves as the folder of the settings does, which is tried next if nothing in it can be loaded
    bool lookNeedsHd = false;
    /// The shaders of the world also without a look package
    bool shaders = false;
};

/// Returns false if a folder given as option cannot be loaded; one of the settings is left out then
bool apply(const Options& options, GraphicsModSettings& settings);

} // namespace graphicsMod::startOptions
