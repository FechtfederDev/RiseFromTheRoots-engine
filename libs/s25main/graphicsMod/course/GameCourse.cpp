// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/course/GameCourse.h"
#include "RTTR_Assert.h"
#include "gameTypes/CompressedData.h"
#include "gameData/MaxPlayers.h"
#include "s25util/BinaryFile.h"
#include "s25util/Serializer.h"
#include <boost/filesystem/operations.hpp>
#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>

namespace graphicsMod::gameCourse {

namespace {
    constexpr std::string_view SIGNATURE = "RTTRCRS";
    constexpr uint8_t VERSION = 1;
    /// Larger than any course of a real game, so a damaged length does not ask for all the memory
    constexpr unsigned MAX_FILE_LENGTH = 256u * 1024u * 1024u;

    /// Neighbouring nodes with the same owner as one entry: nodes skipped, nodes changed, owner
    void serializeChanges(const std::vector<NodeChange>& changes, Serializer& ser)
    {
        std::vector<std::array<uint32_t, 3>> runs;
        uint32_t next = 0;
        for(const NodeChange& change : changes)
        {
            if(!runs.empty() && change.node == next && runs.back()[2] == change.owner)
                ++runs.back()[1];
            else
                runs.push_back({change.node - next, 1, change.owner});
            next = change.node + 1;
        }
        ser.pushVarSize(static_cast<uint32_t>(runs.size()));
        for(const auto& run : runs)
        {
            ser.pushVarSize(run[0]);
            ser.pushVarSize(run[1]);
            ser.pushUnsignedChar(static_cast<uint8_t>(run[2]));
        }
    }

    std::vector<NodeChange> deserializeChanges(Serializer& ser, const unsigned numNodes, const unsigned numPlayers)
    {
        std::vector<NodeChange> changes;
        uint32_t next = 0;
        for(uint32_t numRuns = ser.popVarSize(); numRuns > 0; --numRuns)
        {
            const uint32_t numSkipped = ser.popVarSize();
            const uint32_t length = ser.popVarSize();
            const uint8_t owner = ser.popUnsignedChar();
            if(numSkipped > numNodes - next || length > numNodes - next - numSkipped || owner > numPlayers)
                throw std::runtime_error("Node or owner outside of the map");
            next += numSkipped;
            for(const uint32_t end = next + length; next < end; ++next)
                changes.push_back({next, owner});
        }
        return changes;
    }
} // namespace

bool Counts::operator==(const Counts& other) const
{
    return built == other.built && captured == other.captured && recruited == other.recruited
           && lostSoldiers == other.lostSoldiers && goods == other.goods;
}

Playback::Playback(const Course& course) : course_(course)
{
    reset();
    seek(course.getStartGF());
}

void Playback::reset()
{
    nextStep_ = 0;
    gf_ = course_.getStartGF();
    land_.assign(course_.getNumNodes(), 0);
    buildings_.assign(course_.getNumNodes(), 0);
    changeTimes_.assign(course_.getNumNodes(), gf_);
    landSizes_.assign(course_.counts.size(), 0);
    numBuildings_.assign(course_.counts.size(), 0);
}

void Playback::apply(const Step& step)
{
    const auto change = [](std::vector<uint8_t>& owners, std::vector<unsigned>& numbers, const NodeChange& to) {
        uint8_t& owner = owners[to.node];
        if(owner)
            --numbers[owner - 1u];
        owner = to.owner;
        if(owner)
            ++numbers[owner - 1u];
    };
    for(const NodeChange& node : step.land)
    {
        change(land_, landSizes_, node);
        changeTimes_[node.node] = step.gf;
    }
    for(const NodeChange& node : step.buildings)
        change(buildings_, numBuildings_, node);
}

void Playback::seek(const unsigned gf)
{
    if(gf < gf_)
        reset();
    for(; nextStep_ < course_.steps.size() && course_.steps[nextStep_].gf <= gf; ++nextStep_)
        apply(course_.steps[nextStep_]);
    gf_ = std::max(gf, course_.getStartGF());
}

LandCurve getLandCurve(const Course& course, const unsigned maxPoints)
{
    RTTR_Assert(maxPoints >= 2);
    LandCurve curve;
    Playback playback(course);
    const unsigned start = course.getStartGF();
    const uint64_t length = course.endGF - start;
    const auto numPoints = static_cast<unsigned>(std::min<uint64_t>(maxPoints, length + 1));
    for(unsigned i = 0; i < numPoints; ++i)
    {
        const unsigned gf = numPoints > 1 ? start + static_cast<unsigned>(length * i / (numPoints - 1)) : start;
        playback.seek(gf);
        curve.points.push_back({gf, playback.getLandSizes()});
    }
    return curve;
}

std::vector<Peak> getLargestLands(const Course& course)
{
    std::vector<Peak> peaks(course.counts.size());
    Playback playback(course);
    for(const Step& step : course.steps)
    {
        playback.seek(step.gf);
        for(size_t i = 0; i < peaks.size(); ++i)
        {
            if(playback.getLandSizes()[i] > peaks[i].size)
                peaks[i] = Peak{playback.getLandSizes()[i], step.gf};
        }
    }
    return peaks;
}

void serialize(const Course& course, Serializer& ser)
{
    ser.pushUnsignedShort(course.mapSize.x);
    ser.pushUnsignedShort(course.mapSize.y);
    ser.pushUnsignedInt(course.endGF);
    ser.pushUnsignedChar(static_cast<uint8_t>(course.counts.size()));
    for(const Counts& counts : course.counts)
    {
        ser.pushUnsignedInt(counts.built);
        ser.pushUnsignedInt(counts.captured);
        ser.pushUnsignedInt(counts.recruited);
        ser.pushUnsignedInt(counts.lostSoldiers);
        for(const unsigned amount : counts.goods)
            ser.pushUnsignedInt(amount);
    }
    ser.pushUnsignedInt(static_cast<uint32_t>(course.steps.size()));
    unsigned lastGF = 0;
    for(const Step& step : course.steps)
    {
        ser.pushVarSize(step.gf - lastGF);
        lastGF = step.gf;
        serializeChanges(step.land, ser);
        serializeChanges(step.buildings, ser);
    }
}

Course deserialize(Serializer& ser)
{
    Course course;
    course.mapSize.x = ser.popUnsignedShort();
    course.mapSize.y = ser.popUnsignedShort();
    course.endGF = ser.popUnsignedInt();
    const unsigned numPlayers = ser.popUnsignedChar();
    if(numPlayers > MAX_PLAYERS)
        throw std::runtime_error("Too many players");
    course.counts.resize(numPlayers);
    for(Counts& counts : course.counts)
    {
        counts.built = ser.popUnsignedInt();
        counts.captured = ser.popUnsignedInt();
        counts.recruited = ser.popUnsignedInt();
        counts.lostSoldiers = ser.popUnsignedInt();
        for(unsigned& amount : counts.goods)
            amount = ser.popUnsignedInt();
    }
    unsigned gf = 0;
    for(uint32_t numSteps = ser.popUnsignedInt(); numSteps > 0; --numSteps)
    {
        Step step;
        gf += ser.popVarSize();
        step.gf = gf;
        step.land = deserializeChanges(ser, course.getNumNodes(), numPlayers);
        step.buildings = deserializeChanges(ser, course.getNumNodes(), numPlayers);
        course.steps.push_back(std::move(step));
    }
    if(gf > course.endGF)
        throw std::runtime_error("Step after the end");
    return course;
}

boost::filesystem::path getFilePath(const boost::filesystem::path& savegamePath)
{
    return boost::filesystem::path(savegamePath).replace_extension(".course");
}

bool saveFile(const Course& course, const boost::filesystem::path& filePath)
{
    Serializer ser;
    serialize(course, ser);
    const std::vector<char> data(ser.getData(), ser.getData() + ser.getLength());
    const std::vector<char> compressed = CompressedData::compress(data);
    BinaryFile file;
    if(!file.open(filePath, OpenFileMode::Write))
        return false;
    try
    {
        file.writeRawData(SIGNATURE.data(), SIGNATURE.size());
        file.writeUnsignedChar(VERSION);
        file.writeUnsignedInt(static_cast<uint32_t>(data.size()));
        file.writeUnsignedInt(static_cast<uint32_t>(compressed.size()));
        file.writeRawData(compressed.data(), compressed.size());
    } catch(const std::runtime_error&)
    {
        return false;
    }
    return true;
}

bool loadFile(Course& course, const boost::filesystem::path& filePath)
{
    BinaryFile file;
    if(!boost::filesystem::exists(filePath) || !file.open(filePath, OpenFileMode::Read))
        return false;
    try
    {
        std::string signature(SIGNATURE.size(), '\0');
        file.readRawData(signature.data(), signature.size());
        if(signature != SIGNATURE || file.readUnsignedChar() != VERSION)
            return false;
        const unsigned length = file.readUnsignedInt();
        const unsigned compressedLength = file.readUnsignedInt();
        if(length > MAX_FILE_LENGTH || compressedLength > boost::filesystem::file_size(filePath))
            return false;
        std::vector<char> compressed(compressedLength);
        file.readRawData(compressed.data(), compressed.size());
        const std::vector<char> data = CompressedData::decompress(compressed, length);
        Serializer ser(data.data(), data.size());
        course = deserialize(ser);
    } catch(const std::exception&)
    {
        return false;
    }
    return true;
}

} // namespace graphicsMod::gameCourse
