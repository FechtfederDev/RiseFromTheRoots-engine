// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "libsiedler2/PixelBufferBGRA.h"
#include <string>

namespace hdAssets {

/// True if PNG files can be decoded (built with RTTR_HD_ASSETS and zlib)
bool isPngSupported();
/// Decode a non-interlaced 8 bit PNG (gray, gray+alpha, RGB or RGBA). Throws std::runtime_error on errors.
libsiedler2::PixelBufferBGRA loadPng(const std::string& path);

} // namespace hdAssets
