// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TexturePacks.h"
#include "Loader.h"
#include "ObjectOverride.h"
#include "RTTR_Assert.h"
#include "RttrConfig.h"
#include "files.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "resources/ResourceId.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ErrorCodes.h"
#include "libsiedler2/libsiedler2.h"
#include "s25util/Log.h"
#include <boost/algorithm/string/predicate.hpp>
#include <boost/filesystem/directory.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/pointer_cast.hpp>
#include <cstdint>
#include <cstring>
#include <exception>
#include <iterator>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <stdexcept>
#include <utility>

namespace bfs = boost::filesystem;

namespace texturePacks {
namespace {
    /// Description file of an HD package
    constexpr const char* HD_DESCRIPTION = "hd.json";
    /// The positions in the landscape descriptions (gamedata/world) address images of this size
    constexpr unsigned ATLAS_SIZE = 256;
    /// Compression field of the header of an LBM file: run-length encoded body
    constexpr uint8_t LBM_RUN_LENGTH = 1;
    /// Offset of the compression field in the header of an LBM file
    constexpr size_t LBM_COMPRESSION_OFFSET = 10;
    /// Bytes of the chunk id and its length in front of each chunk of an LBM file
    constexpr size_t LBM_CHUNK_HEADER = 8;
    /// Bytes of "FORM", the length and the type in front of the first chunk of an LBM file
    constexpr size_t LBM_FILE_HEADER = 12;

    std::optional<Pack> activePack;
    using Atlases = std::array<std::unique_ptr<glArchivItem_Bitmap>, NUM_LANDSCAPES>;
    /// Atlases of the active pack by landscape. Made at their first use as the loader is, so they are destroyed before
    /// the video driver at the exit of the program: their destructor asks it to delete their textures.
    Atlases& activeAtlases()
    {
        static Atlases atlases;
        return atlases;
    }
    /// Archives of the active pack by landscape, owned by the object override of the loader
    std::array<libsiedler2::Archiv*, NUM_LANDSCAPES> activeObjects{};

    Pack readFolder(const bfs::path& dir)
    {
        Pack pack;
        pack.name = dir.filename().string();
        pack.dir = dir;
        std::set<bfs::path> files;
        boost::system::error_code ec;
        for(bfs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
            files.insert(it->path());
        for(const bfs::path& file : files)
        {
            const std::string fileName = file.filename().string();
            pack.isHd = pack.isHd || fileName == HD_DESCRIPTION;
            if(const auto packFile = parseFileName(fileName))
            {
                bfs::path& slot =
                  (packFile->kind == FileKind::Atlas ? pack.atlases : pack.objects)[packFile->landscape];
                if(slot.empty())
                    slot = file;
            }
        }
        return pack;
    }

    uint16_t readU16(const std::vector<uint8_t>& data, const size_t pos)
    {
        return static_cast<uint16_t>(data[pos] << 8 | data[pos + 1]);
    }

    uint32_t readU32(const std::vector<uint8_t>& data, const size_t pos)
    {
        return static_cast<uint32_t>(readU16(data, pos)) << 16 | readU16(data, pos + 2);
    }

    bool isChunk(const std::vector<uint8_t>& data, const size_t pos, const char* id)
    {
        return std::memcmp(&data[pos], id, 4) == 0;
    }

    /// Pixels a run-length encoded body starting at pos decodes to. Counts like the loader of libsiedler2: it also goes
    /// on to the end of the file if a run is longer than what is left of the chunk.
    size_t countRunLengthPixels(const std::vector<uint8_t>& data, size_t pos, uint32_t chunkLength)
    {
        size_t pixels = 0;
        while(chunkLength > 0 && pos < data.size())
        {
            const auto runType = static_cast<int8_t>(data[pos++]);
            --chunkLength;
            if(chunkLength == 0)
                continue;
            if(runType > 0)
            {
                const unsigned count = 1 + runType;
                pixels += count;
                pos += count;
                chunkLength -= count;
            } else
            {
                pixels += 1 - runType;
                ++pos;
                --chunkLength;
            }
        }
        return pixels;
    }

    /// Checks size and body of an LBM file before it is loaded: the loader of libsiedler2 trusts the run lengths of the
    /// body and writes past the image if they are too long. It also takes a cut off body without an error.
    void checkLbmFile(const bfs::path& file)
    {
        boost::nowide::ifstream stream(file, std::ios::binary);
        if(!stream)
            throw std::runtime_error("cannot be opened");
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        if(data.size() < LBM_FILE_HEADER)
            throw std::runtime_error("too short");
        bool isCompressed = false;
        for(size_t pos = LBM_FILE_HEADER; pos + LBM_CHUNK_HEADER <= data.size();)
        {
            const uint32_t chunkLength = readU32(data, pos + 4);
            const size_t body = pos + LBM_CHUNK_HEADER;
            if(isChunk(data, pos, "BODY") && body + chunkLength > data.size())
                throw std::runtime_error("the image data is cut off");
            if(isChunk(data, pos, "BMHD") && body + LBM_COMPRESSION_OFFSET < data.size())
            {
                if(readU16(data, body) != ATLAS_SIZE || readU16(data, body + 2) != ATLAS_SIZE)
                    throw std::runtime_error("the image does not have the size of the original");
                isCompressed = data[body + LBM_COMPRESSION_OFFSET] == LBM_RUN_LENGTH;
            } else if(isChunk(data, pos, "BODY") && isCompressed
                      && countRunLengthPixels(data, body, chunkLength + (chunkLength & 1u)) > ATLAS_SIZE * ATLAS_SIZE)
            {
                throw std::runtime_error("the image data is longer than the image");
            }
            pos = body + chunkLength + (chunkLength & 1u);
        }
    }

    std::unique_ptr<glArchivItem_Bitmap> readAtlas(const bfs::path& file)
    {
        checkLbmFile(file);
        libsiedler2::Archiv archive;
        if(const int ec = libsiedler2::load(file, archive))
            throw std::runtime_error(libsiedler2::getErrorString(ec));
        auto image = boost::dynamic_pointer_cast<glArchivItem_Bitmap>(archive.release(0));
        if(!image || !image->getPalette())
            throw std::runtime_error("no image with a palette");
        if(image->getWidth() != ATLAS_SIZE || image->getHeight() != ATLAS_SIZE)
            throw std::runtime_error("the image does not have the size of the original");
        return image;
    }

    struct PackFiles
    {
        std::array<std::unique_ptr<glArchivItem_Bitmap>, NUM_LANDSCAPES> atlases;
        std::array<libsiedler2::Archiv*, NUM_LANDSCAPES> objects{};
    };

    libsiedler2::Archiv& readObjects(const bfs::path& file)
    {
        libsiedler2::Archiv* archive = LOADER.getMapOverride().read(file, LOADER.getPaletteN("pal5"));
        if(!archive)
            throw std::runtime_error("cannot be read");
        return *archive;
    }

    PackFiles readFiles(const Pack& pack)
    {
        if(pack.isHd)
            throw std::runtime_error("this is an HD package");
        if(!hasFiles(pack))
            throw std::runtime_error("no files of a texture pack");
        PackFiles files;
        const bfs::path* file = nullptr;
        try
        {
            for(unsigned i = 0; i < NUM_LANDSCAPES; i++)
            {
                file = &pack.atlases[i];
                if(!file->empty())
                    files.atlases[i] = readAtlas(*file);
                file = &pack.objects[i];
                if(!file->empty())
                    files.objects[i] = &readObjects(*file);
            }
        } catch(const std::exception& e)
        {
            throw std::runtime_error(file->filename().string() + ": " + e.what());
        }
        return files;
    }

    /// The files of the pack, nullopt with a log line if they cannot be used
    std::optional<PackFiles> tryReadFiles(const Pack& pack)
    {
        try
        {
            return readFiles(pack);
        } catch(const std::exception& e)
        {
            LOG.write("Texture pack %1%: %2%\n") % pack.name % e.what();
            return std::nullopt;
        }
    }
} // namespace

bool hasLandscape(const Pack& pack, const unsigned landscape)
{
    RTTR_Assert(landscape < NUM_LANDSCAPES);
    return !pack.atlases[landscape].empty() || !pack.objects[landscape].empty();
}

bool hasFiles(const Pack& pack)
{
    for(unsigned i = 0; i < NUM_LANDSCAPES; i++)
    {
        if(hasLandscape(pack, i))
            return true;
    }
    return false;
}

std::optional<PackFile> parseFileName(const std::string& fileName)
{
    static const std::regex pattern(R"(^(?:TEX([567])(?:\(.*\))?\.LBM|MAP_([012])_Z(?:\(.*\))?\.LST)$)",
                                    std::regex::ECMAScript | std::regex::icase);
    std::smatch match;
    if(!std::regex_match(fileName, match, pattern))
        return std::nullopt;
    PackFile file;
    file.kind = match[1].matched ? FileKind::Atlas : FileKind::Objects;
    file.landscape = static_cast<unsigned>(match[1].matched ? match[1].str()[0] - '5' : match[2].str()[0] - '0');
    return file;
}

std::vector<bfs::path> getDefaultRoots()
{
    return {RTTRCONFIG.expandPath(s25::folders::texturePacksUser), RTTRCONFIG.expandPath(s25::folders::texturePacks)};
}

std::vector<Pack> findPacks(const std::vector<bfs::path>& roots)
{
    std::map<std::string, Pack> packs;
    for(const bfs::path& root : roots)
    {
        boost::system::error_code ec;
        for(bfs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        {
            boost::system::error_code statusError;
            if(!bfs::is_directory(it->path(), statusError))
                continue;
            const std::string name = it->path().filename().string();
            if(boost::algorithm::iequals(name, ORIGINAL_NAME))
                LOG.write("Texture pack %1%: the name stands for the original files, the folder is ignored\n") % name;
            else
                packs.emplace(name, readFolder(it->path()));
        }
    }
    std::vector<Pack> result;
    result.reserve(packs.size());
    for(auto& entry : packs)
        result.push_back(std::move(entry.second));
    return result;
}

bool canRead(const Pack& pack)
{
    return tryReadFiles(pack).has_value();
}

bool activate(const Pack& pack)
{
    std::optional<PackFiles> files = tryReadFiles(pack);
    if(!files)
        return false;
    activeAtlases() = std::move(files->atlases);
    activeObjects = files->objects;
    activePack = pack;
    return true;
}

void deactivate()
{
    activePack.reset();
    for(auto& atlas : activeAtlases())
        atlas.reset();
    activeObjects.fill(nullptr);
}

const Pack* getActive()
{
    return activePack ? &*activePack : nullptr;
}

bool syncObjects()
{
    static const std::array<ResourceId, NUM_LANDSCAPES> OBJECT_IDS{ResourceId("map_0_z"), ResourceId("map_1_z"),
                                                                   ResourceId("map_2_z")};
    libsiedler2::Archiv* entries = nullptr;
    for(unsigned i = 0; i < NUM_LANDSCAPES; i++)
    {
        if(activeObjects[i] && LOADER.isMapFile(OBJECT_IDS[i]))
            entries = activeObjects[i];
    }
    return LOADER.showMapEntries(entries);
}

void hideObjects()
{
    LOADER.showMapEntries(nullptr);
}

glArchivItem_Bitmap& getAtlas(const ResourceId& atlas, glArchivItem_Bitmap& original)
{
    static const std::array<ResourceId, NUM_LANDSCAPES> ATLAS_IDS{ResourceId("tex5"), ResourceId("tex6"),
                                                                  ResourceId("tex7")};
    for(unsigned i = 0; i < NUM_LANDSCAPES; i++)
    {
        if(atlas == ATLAS_IDS[i] && activeAtlases()[i])
            return *activeAtlases()[i];
    }
    return original;
}

} // namespace texturePacks
