// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "groundPackage.hpp"
#include "graphicsMod/Register.h"
#include "graphicsMod/overview/OverviewFile.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "pngFiles.hpp"
#include "libsiedler2/PixelBufferBGRA.h"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>

namespace reg = graphicsMod::reg;

namespace uiHelper {

namespace {
    constexpr unsigned TEXTURE_EDGE = 256;

    void showPictures(const bool isShown)
    {
        const int value = isShown ? 1 : reg::entry(reg::Key::ui_minimap_picture).defaultValue;
        reg::set(reg::Key::ui_minimap_picture, value);
        graphicsMod::overview::releaseFilePictures();
    }
} // namespace

void writeFile(const boost::filesystem::path& file, const std::string& text)
{
    boost::nowide::ofstream stream(file, std::ios::binary);
    stream << text;
}

GroundPackage::GroundPackage()
{
    boost::filesystem::create_directories(ground);
    writeFile(ground / "hd.json", R"({"version": 1, "id": "ground", "eintraege": [], "boden": [
        {"terrain": "gl_meadow1", "datei": "meadow.png"}, {"terrain": "gl_steppe", "datei": "steppe.png"}]})");
    writePng(ground / "meadow.png", libsiedler2::PixelBufferBGRA(TEXTURE_EDGE, TEXTURE_EDGE));
    writeFile(ground / "steppe.png", "not an image");
}

ShownGround::ShownGround()
{
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(package.dir.get().string(), "", "ground"));
    hdAssets::setShown(true);
    showPictures(true);
}

ShownGround::~ShownGround()
{
    showPictures(false);
    hdAssets::unload();
}

} // namespace uiHelper
