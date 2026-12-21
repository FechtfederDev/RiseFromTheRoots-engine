// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "pngFiles.hpp"
#include "libsiedler2/PixelBufferBGRA.h"
#include <boost/nowide/fstream.hpp>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace uiHelper {
namespace {
    void appendU32(std::vector<uint8_t>& data, uint32_t value)
    {
        for(int shift = 24; shift >= 0; shift -= 8)
            data.push_back(static_cast<uint8_t>(value >> shift));
    }

    void appendChunk(std::vector<uint8_t>& data, const char* type, const std::vector<uint8_t>& content)
    {
        appendU32(data, static_cast<uint32_t>(content.size()));
        data.insert(data.end(), type, type + 4);
        data.insert(data.end(), content.begin(), content.end());
        appendU32(data, 0); // CRC is not checked by the loader
    }
} // namespace

void writePng(const boost::filesystem::path& path, const libsiedler2::PixelBufferBGRA& buffer)
{
    std::vector<uint8_t> raw;
    for(unsigned y = 0; y < buffer.getHeight(); y++)
    {
        raw.push_back(0);
        for(unsigned x = 0; x < buffer.getWidth(); x++)
        {
            const libsiedler2::ColorBGRA clr = buffer.get(x, y);
            raw.insert(raw.end(), {clr.getRed(), clr.getGreen(), clr.getBlue(), clr.getAlpha()});
        }
    }
    std::vector<uint8_t> zdata = {0x78, 0x01};
    for(size_t pos = 0; pos < raw.size();)
    {
        const auto len = static_cast<uint16_t>(std::min<size_t>(raw.size() - pos, 0xFFFF));
        const bool last = pos + len == raw.size();
        zdata.insert(zdata.end(), {static_cast<uint8_t>(last ? 1 : 0), static_cast<uint8_t>(len & 0xFF),
                                   static_cast<uint8_t>(len >> 8), static_cast<uint8_t>(~len & 0xFF),
                                   static_cast<uint8_t>((~len >> 8) & 0xFF)});
        zdata.insert(zdata.end(), raw.begin() + pos, raw.begin() + pos + len);
        pos += len;
    }
    uint32_t a = 1, b = 0;
    for(const uint8_t v : raw)
    {
        a = (a + v) % 65521;
        b = (b + a) % 65521;
    }
    appendU32(zdata, (b << 16) | a);

    std::vector<uint8_t> data = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<uint8_t> header;
    appendU32(header, buffer.getWidth());
    appendU32(header, buffer.getHeight());
    header.insert(header.end(), {8, 6, 0, 0, 0});
    appendChunk(data, "IHDR", header);
    appendChunk(data, "IDAT", zdata);
    appendChunk(data, "IEND", {});
    boost::nowide::ofstream file(path.string(), std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

} // namespace uiHelper
