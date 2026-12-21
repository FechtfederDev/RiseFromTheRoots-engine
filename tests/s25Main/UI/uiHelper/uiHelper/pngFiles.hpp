// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/filesystem/path.hpp>

namespace libsiedler2 {
class PixelBufferBGRA;
}

namespace uiHelper {
/// Write the image as an RGBA PNG without compression (stored deflate blocks), so a test needs no zlib
void writePng(const boost::filesystem::path& path, const libsiedler2::PixelBufferBGRA& buffer);
} // namespace uiHelper
