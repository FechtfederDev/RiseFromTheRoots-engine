// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "HdPng.h"
#include <boost/nowide/fstream.hpp>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <stdexcept>
#include <vector>
#ifdef RTTR_HD_ASSETS
#    include <zlib.h>
#endif

namespace hdAssets {

#ifdef RTTR_HD_ASSETS

namespace {
    uint32_t readU32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

    uint8_t paeth(int a, int b, int c)
    {
        const int p = a + b - c;
        const int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
        if(pa <= pb && pa <= pc)
            return static_cast<uint8_t>(a);
        return static_cast<uint8_t>(pb <= pc ? b : c);
    }
} // namespace

bool isPngSupported()
{
    return true;
}

libsiedler2::PixelBufferBGRA loadPng(const std::string& path)
{
    boost::nowide::ifstream file(path, std::ios::binary);
    if(!file)
        throw std::runtime_error("cannot open " + path);
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if(data.size() < 8 || !std::equal(signature, signature + 8, data.begin()))
        throw std::runtime_error(path + " is not a PNG file");

    uint32_t width = 0, height = 0;
    unsigned channels = 0;
    std::vector<uint8_t> compressed;
    size_t pos = 8;
    while(pos + 12 <= data.size())
    {
        const uint32_t len = readU32(&data[pos]);
        if(pos + 12 + len > data.size())
            throw std::runtime_error(path + ": truncated chunk");
        const std::string type(reinterpret_cast<const char*>(&data[pos + 4]), 4);
        const uint8_t* chunk = &data[pos + 8];
        if(type == "IHDR")
        {
            if(len < 13)
                throw std::runtime_error(path + ": invalid IHDR");
            width = readU32(chunk);
            height = readU32(chunk + 4);
            const uint8_t bitDepth = chunk[8], colorType = chunk[9], interlace = chunk[12];
            switch(colorType)
            {
                case 0: channels = 1; break;
                case 2: channels = 3; break;
                case 4: channels = 2; break;
                case 6: channels = 4; break;
                default: throw std::runtime_error(path + ": only gray, gray+alpha, RGB and RGBA are supported");
            }
            if(bitDepth != 8 || interlace != 0)
                throw std::runtime_error(path + ": only 8 bit non-interlaced images are supported");
            if(width == 0 || height == 0 || width > 16384 || height > 16384)
                throw std::runtime_error(path + ": invalid image size");
        } else if(type == "IDAT")
            compressed.insert(compressed.end(), chunk, chunk + len);
        else if(type == "IEND")
            break;
        pos += 12 + len;
    }
    if(!channels || compressed.empty())
        throw std::runtime_error(path + ": missing image data");

    const size_t stride = width * channels;
    std::vector<uint8_t> raw(height * (stride + 1));
    auto rawLen = static_cast<uLongf>(raw.size());
    if(uncompress(raw.data(), &rawLen, compressed.data(), static_cast<uLong>(compressed.size())) != Z_OK
       || rawLen != raw.size())
        throw std::runtime_error(path + ": corrupt image data");

    // Undo the per-row filters in place
    std::vector<uint8_t> prevRow(stride, 0);
    libsiedler2::PixelBufferBGRA result(static_cast<uint16_t>(width), static_cast<uint16_t>(height));
    for(uint32_t y = 0; y < height; y++)
    {
        uint8_t* row = &raw[y * (stride + 1)];
        const uint8_t filter = *row++;
        for(size_t i = 0; i < stride; i++)
        {
            const int a = i >= channels ? row[i - channels] : 0;
            const int b = prevRow[i];
            const int c = i >= channels ? prevRow[i - channels] : 0;
            switch(filter)
            {
                case 0: break;
                case 1: row[i] += a; break;
                case 2: row[i] += b; break;
                case 3: row[i] += (a + b) / 2; break;
                case 4: row[i] += paeth(a, b, c); break;
                default: throw std::runtime_error(path + ": invalid filter");
            }
        }
        std::copy(row, row + stride, prevRow.begin());
        for(uint32_t x = 0; x < width; x++)
        {
            const uint8_t* px = row + x * channels;
            libsiedler2::ColorBGRA clr;
            switch(channels)
            {
                case 1: clr = libsiedler2::ColorBGRA(px[0], px[0], px[0], 0xFF); break;
                case 2: clr = libsiedler2::ColorBGRA(px[0], px[0], px[0], px[1]); break;
                case 3: clr = libsiedler2::ColorBGRA(px[2], px[1], px[0], 0xFF); break;
                default: clr = libsiedler2::ColorBGRA(px[2], px[1], px[0], px[3]); break;
            }
            result.set(static_cast<uint16_t>(x), static_cast<uint16_t>(y), clr);
        }
    }
    return result;
}

#else

bool isPngSupported()
{
    return false;
}

libsiedler2::PixelBufferBGRA loadPng(const std::string& path)
{
    throw std::runtime_error("cannot load " + path + ": built without RTTR_HD_ASSETS (zlib)");
}

#endif

} // namespace hdAssets
