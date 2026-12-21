// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "glFunctions.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/path.hpp>
#include <string>

namespace uiHelper {

void writeFile(const boost::filesystem::path& file, const std::string& text);

/// An HD package with two ground textures, the second one no image
struct GroundPackage
{
    rttr::test::TmpFolder dir;
    const boost::filesystem::path ground = dir / "ground";

    GroundPackage();
};

/// The maps are shown as pictures of a GroundPackage, if the game can read it (graphicsMod::overview::isShown)
class ShownGround
{
public:
    ShownGround();
    ~ShownGround();
    ShownGround(const ShownGround&) = delete;
    ShownGround& operator=(const ShownGround&) = delete;

    const GroundPackage package;

private:
    const PainterFunctions functions_;
};

} // namespace uiHelper
