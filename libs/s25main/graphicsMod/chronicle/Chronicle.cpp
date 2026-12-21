// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/chronicle/Chronicle.h"
#include "enum_cast.hpp"
#include "helpers/MaxEnumValue.h"
#include "gameData/MapConsts.h"
#include "gameData/NationConsts.h"
#include <algorithm>
#include <istream>
#include <map>
#include <sstream>
#include <string>

namespace graphicsMod::chronicle {

namespace {
    constexpr const char* HEADER = "rttr-chronicle 1";
    /// A carrier moves at most this far between two samples (pixels of the world), else it is another one
    constexpr float MAX_CARRIER_STEP = 4.f * TR_W;

    class Parser
    {
    public:
        std::optional<Chronicle> run(std::istream& in)
        {
            std::string line;
            if(!std::getline(in, line) || line != HEADER)
                return std::nullopt;
            while(std::getline(in, line))
            {
                std::istringstream fields(line);
                std::string kind;
                if(!(fields >> kind))
                    continue;
                if(!readRecord(kind, fields))
                    return std::nullopt;
            }
            if(chronicle_.mapSize.x == 0)
                return std::nullopt;
            return std::move(chronicle_);
        }

    private:
        bool readRecord(const std::string& kind, std::istringstream& fields)
        {
            if(kind == "map")
                return static_cast<bool>(fields >> chronicle_.mapSize.x >> chronicle_.mapSize.y);
            if(chronicle_.mapSize.x == 0)
                return false;
            if(kind == "player")
                return readPlayer(fields);
            if(kind == "end")
                return static_cast<bool>(fields >> chronicle_.endGf);
            if(kind == "b")
                return readBuilding(fields);
            if(kind == "f")
                return readFlag(fields);
            if(kind == "r")
                return readRoad(fields);
            if(kind == "border")
                return readSample(fields, chronicle_.borders);
            if(kind == "carriers")
                return readSample(fields, chronicle_.carriers);
            return true;
        }

        unsigned getIndex(MapPoint pt) const { return (pt.y * chronicle_.mapSize.x) + pt.x; }

        bool readPoint(std::istringstream& fields, MapPoint& pt) const
        {
            unsigned x, y;
            if(!(fields >> x >> y) || x >= chronicle_.mapSize.x || y >= chronicle_.mapSize.y)
                return false;
            pt = MapPoint(x, y);
            return true;
        }
        /// The remaining fields as points; false if there is something else
        bool readPoints(std::istringstream& fields, std::vector<MapPoint>& points) const
        {
            MapPoint pt;
            while(readPoint(fields, pt))
                points.push_back(pt);
            return fields.eof();
        }

        bool readPlayer(std::istringstream& fields)
        {
            unsigned index;
            std::string nation;
            int hqX, hqY;
            if(!(fields >> index >> nation >> std::hex >> chronicle_.color >> std::dec >> hqX >> hqY))
                return false;
            const auto it = std::find_if(NationNames.begin(), NationNames.end(),
                                         [&nation](const char* name) { return nation == name; });
            if(it == NationNames.end())
                return false;
            chronicle_.nation = static_cast<Nation>(it - NationNames.begin());
            if(hqX >= 0 && hqY >= 0)
                chronicle_.hq = MapPoint(hqX, hqY);
            return true;
        }

        bool readBuilding(std::istringstream& fields)
        {
            unsigned gf, type;
            MapPoint pt;
            std::string state;
            if(!(fields >> gf) || !readPoint(fields, pt) || !(fields >> type >> state)
               || type >= helpers::NumEnumValues_v<BuildingType>)
                return false;
            const auto open = openBuildings_.find(getIndex(pt));
            Building* current = open == openBuildings_.end() ? nullptr : &chronicle_.buildings[open->second];
            if(state == "s" || state == "d")
            {
                const bool isDoneSite =
                  state == "d" && current && current->doneGf == NEVER && rttr::enumCast(current->type) == type;
                if(isDoneSite)
                {
                    current->doneGf = gf;
                    return true;
                }
                if(current)
                    current->goneGf = gf;
                Building building{pt, static_cast<BuildingType>(type), gf};
                if(state == "d")
                    building.doneGf = gf;
                openBuildings_[getIndex(pt)] = chronicle_.buildings.size();
                chronicle_.buildings.push_back(building);
                return true;
            }
            if(state != "g")
                return false;
            if(current)
            {
                current->goneGf = gf;
                openBuildings_.erase(open);
            }
            return true;
        }

        bool readFlag(std::istringstream& fields)
        {
            unsigned gf;
            MapPoint pt;
            std::string state;
            if(!(fields >> gf) || !readPoint(fields, pt) || !(fields >> state))
                return false;
            const auto open = openFlags_.find(getIndex(pt));
            if(open != openFlags_.end())
            {
                chronicle_.flags[open->second].goneGf = gf;
                openFlags_.erase(open);
            }
            if(state == "+")
            {
                openFlags_[getIndex(pt)] = chronicle_.flags.size();
                chronicle_.flags.push_back({pt, gf});
                return true;
            }
            return state == "-";
        }

        bool readRoad(std::istringstream& fields)
        {
            unsigned gf, id;
            std::string state;
            if(!(fields >> gf >> state >> id))
                return false;
            if(state == "-")
            {
                const auto it = openRoads_.find(id);
                if(it != openRoads_.end())
                {
                    chronicle_.roads[it->second].goneGf = gf;
                    openRoads_.erase(it);
                }
                return true;
            }
            Road road;
            road.builtGf = gf;
            if(state != "+" || !readPoints(fields, road.points) || road.points.size() < 2)
                return false;
            openRoads_[id] = chronicle_.roads.size();
            chronicle_.roads.push_back(std::move(road));
            return true;
        }

        bool readSample(std::istringstream& fields, std::vector<Sample>& samples) const
        {
            Sample sample;
            if(!(fields >> sample.gf) || (!samples.empty() && sample.gf < samples.back().gf)
               || !readPoints(fields, sample.points))
                return false;
            samples.push_back(std::move(sample));
            return true;
        }

        Chronicle chronicle_;
        /// Index of what stands at a point or has an id now
        std::map<unsigned, size_t> openBuildings_, openFlags_;
        std::map<unsigned, size_t> openRoads_;
    };

    float getDistanceSq(const PointF& a, const PointF& b)
    {
        const float dx = a.x - b.x, dy = a.y - b.y;
        return (dx * dx) + (dy * dy);
    }
} // namespace

std::optional<Chronicle> parse(std::istream& in)
{
    return Parser().run(in);
}

const Sample* findSample(const std::vector<Sample>& samples, unsigned gf)
{
    const auto after =
      std::upper_bound(samples.begin(), samples.end(), gf, [](unsigned g, const Sample& s) { return g < s.gf; });
    return after == samples.begin() ? nullptr : &*std::prev(after);
}

PointF getWorldPos(MapPoint pt)
{
    const float rowShift = (pt.y & 1) ? TR_W / 2.f : 0.f;
    return PointF(static_cast<float>(pt.x * TR_W) + rowShift, static_cast<float>(pt.y * TR_H));
}

std::vector<PointF> getCarriers(const Chronicle& chronicle, float gf)
{
    const auto frame = static_cast<unsigned>(std::max(gf, 0.f));
    const Sample* before = findSample(chronicle.carriers, frame);
    if(!before)
        return {};
    std::vector<PointF> result;
    result.reserve(before->points.size());
    const Sample* after = before + 1;
    const bool hasAfter = after != chronicle.carriers.data() + chronicle.carriers.size() && after->gf > before->gf;
    const float t =
      hasAfter ?
        std::clamp((gf - static_cast<float>(before->gf)) / static_cast<float>(after->gf - before->gf), 0.f, 1.f) :
        0.f;
    for(const MapPoint pt : before->points)
    {
        const PointF from = getWorldPos(pt);
        PointF to = from;
        if(hasAfter)
        {
            float best = MAX_CARRIER_STEP * MAX_CARRIER_STEP;
            for(const MapPoint next : after->points)
            {
                const PointF pos = getWorldPos(next);
                const float distance = getDistanceSq(from, pos);
                if(distance < best)
                {
                    best = distance;
                    to = pos;
                }
            }
        }
        result.emplace_back(from.x + ((to.x - from.x) * t), from.y + ((to.y - from.y) * t));
    }
    return result;
}

} // namespace graphicsMod::chronicle
