// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/course/CourseStatistics.h"
#include "GamePlayer.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "world/GameWorldBase.h"
#include "gameTypes/JobTypes.h"
#include <algorithm>
#include <functional>
#include <numeric>

namespace graphicsMod::gameCourse {

namespace {
    /// The categories of the statistics of goods shown in rows of their own (GamePlayer::increaseMerchandiseStatistic)
    enum class GoodsCategory : unsigned
    {
        Food = 3,
        GoldOre = 8,
        Iron = 9,
        Coins = 10,
        Tools = 11,
        Weapons = 12
    };

    Row makeHeading(const std::string& name)
    {
        Row row;
        row.name = name;
        return row;
    }

    Row makeRow(const std::string& name, const std::vector<unsigned>& numbers)
    {
        Row row;
        row.name = name;
        const unsigned best = numbers.empty() ? 0u : *std::max_element(numbers.begin(), numbers.end());
        for(const unsigned number : numbers)
        {
            row.values.push_back(formatNumber(number));
            row.isBest.push_back(best > 0 && number == best);
        }
        return row;
    }
} // namespace

std::string formatNumber(const unsigned number)
{
    std::string text = std::to_string(number);
    for(int pos = static_cast<int>(text.size()) - 3; pos > 0; pos -= 3)
        text.insert(static_cast<size_t>(pos), " ");
    return text;
}

std::vector<unsigned> getPlayers(const GameWorldBase& world)
{
    std::vector<unsigned> players;
    for(unsigned i = 0; i < world.getNumPlayers(); ++i)
    {
        if(world.getPlayer(i).isUsed())
            players.push_back(i);
    }
    return players;
}

std::vector<std::optional<unsigned>> getFallTimes(const Course& course)
{
    std::vector<std::optional<unsigned>> times(course.counts.size());
    Playback playback(course);
    std::vector<unsigned> oldSizes = playback.getLandSizes();
    for(const Step& step : course.steps)
    {
        playback.seek(step.gf);
        const std::vector<unsigned>& sizes = playback.getLandSizes();
        for(size_t i = 0; i < times.size(); ++i)
        {
            if(sizes[i] > 0)
                times[i].reset();
            else if(oldSizes[i] > 0)
                times[i] = step.gf;
        }
        oldSizes = sizes;
    }
    return times;
}

std::vector<Row> getRows(const GameWorldBase& world, const Course& course, const std::vector<unsigned>& players,
                         const std::vector<unsigned>& winners)
{
    const auto makeNumbers = [&players](const std::function<unsigned(unsigned)>& getNumber) {
        std::vector<unsigned> numbers;
        numbers.reserve(players.size());
        for(const unsigned player : players)
            numbers.push_back(getNumber(player));
        return numbers;
    };
    std::vector<Row> rows;
    const auto add = [&](const std::string& name, const std::function<unsigned(unsigned)>& getNumber) {
        rows.push_back(makeRow(name, makeNumbers(getNumber)));
    };
    const auto addRecorded = [&](const std::string& name, const std::function<unsigned(unsigned)>& getNumber) {
        add(name, getNumber);
        rows.back().isRecorded = true;
    };
    const auto addGoods = [&](const std::string& name, const GoodsCategory category) {
        addRecorded(name, [&course, category](const unsigned player) {
            return course.counts[player].goods[static_cast<unsigned>(category)];
        });
    };
    const auto addStatistic = [&](const std::string& name, const StatisticType type) {
        add(name,
            [&world, type](const unsigned player) { return world.getPlayer(player).getStatisticCurrentValue(type); });
    };

    rows.push_back(makeHeading(_("Realm")));
    Row result;
    result.name = _("Result");
    Row falls;
    falls.name = _("Defeated after");
    falls.isBest.resize(players.size(), false);
    falls.isRecorded = true;
    bool hasFalls = false;
    const auto fallTimes = getFallTimes(course);
    for(const unsigned player : players)
    {
        const bool isWinner = helpers::contains(winners, player);
        result.isBest.push_back(isWinner);
        const bool isDefeated = world.getPlayer(player).isDefeated();
        if(isWinner)
            result.values.push_back(_("Victory"));
        else
            result.values.push_back(isDefeated ? _("Defeated") : _("Still in the game"));
        falls.values.push_back(isDefeated && fallTimes[player] ? GAMECLIENT.formatGFTime(*fallTimes[player]) : "-");
        hasFalls |= isDefeated && fallTimes[player];
    }
    rows.push_back(std::move(result));
    if(hasFalls)
        rows.push_back(std::move(falls));
    addStatistic(_("Land at the end"), StatisticType::Country);
    const std::vector<Peak> peaks = getLargestLands(course);
    addRecorded(_("Largest land"), [&peaks](const unsigned player) { return peaks[player].size; });
    for(size_t i = 0; i < players.size(); ++i)
    {
        if(peaks[players[i]].size)
            rows.back().values[i] += " (" + GAMECLIENT.formatGFTime(peaks[players[i]].gf) + ")";
    }
    addStatistic(_("Buildings at the end"), StatisticType::Buildings);
    addRecorded(_("Buildings built"), [&course](const unsigned player) { return course.counts[player].built; });
    add(_("Inhabitants at the end"), [&world](const unsigned player) {
        const auto& people = world.getPlayer(player).getInventory().people;
        return std::accumulate(people.begin(), people.end(), 0u);
    });

    rows.push_back(makeHeading(_("Economy")));
    addRecorded(_("Goods produced"), [&course](const unsigned player) {
        const auto& goods = course.counts[player].goods;
        return std::accumulate(goods.begin(), goods.end(), 0u);
    });
    addGoods(_("Food"), GoodsCategory::Food);
    addGoods(_("Iron"), GoodsCategory::Iron);
    addGoods(_("Gold ore"), GoodsCategory::GoldOre);
    addGoods(_("Coins minted"), GoodsCategory::Coins);
    addGoods(_("Tools"), GoodsCategory::Tools);
    addGoods(_("Swords and shields"), GoodsCategory::Weapons);

    rows.push_back(makeHeading(_("Army")));
    addRecorded(_("Soldiers recruited"), [&course](const unsigned player) { return course.counts[player].recruited; });
    add(_("Soldiers at the end"), [&world](const unsigned player) {
        unsigned number = 0;
        for(const Job job : SOLDIER_JOBS)
            number += world.getPlayer(player).getInventory()[job];
        return number;
    });
    addRecorded(_("Soldiers lost"), [&course](const unsigned player) { return course.counts[player].lostSoldiers; });
    // (the highest number of losses is no distinction)
    rows.back().isBest.assign(players.size(), false);
    addStatistic(_("Vanquished enemies"), StatisticType::Vanquished);
    addRecorded(_("Military buildings captured"),
                [&course](const unsigned player) { return course.counts[player].captured; });
    return rows;
}

} // namespace graphicsMod::gameCourse
