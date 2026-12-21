// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Fallback.h"
#include <array>
#include <map>
#include <stdexcept>

namespace graphicsMod::fallback {

namespace {
    struct State
    {
        std::map<std::string, std::string> errors;
        std::vector<std::pair<std::string, std::string>> unreported;
        std::array<std::string, 4> forced;
    };
    /// Constructed before main, so it outlives the features, which may still ask while the objects of the game are
    /// destroyed during exit
    State failures;
    State& state() { return failures; }
} // namespace

void fail(const std::string& feature, const std::string& error)
{
    State& s = state();
    if(s.errors.emplace(feature, error).second)
        s.unreported.emplace_back(feature, error);
}

bool isFailed(const std::string& feature)
{
    const State& s = state();
    return !s.errors.empty() && s.errors.count(feature) != 0;
}

bool anyFailed()
{
    return !state().errors.empty();
}

std::string getError(const std::string& feature)
{
    const State& s = state();
    const auto it = s.errors.find(feature);
    return it == s.errors.end() ? std::string() : it->second;
}

std::vector<std::pair<std::string, std::string>> takeUnreported()
{
    std::vector<std::pair<std::string, std::string>> result;
    result.swap(state().unreported);
    return result;
}

void clear(const std::string& feature)
{
    state().errors.erase(feature);
}

void reset()
{
    State& s = state();
    s.errors.clear();
    s.unreported.clear();
}

void require(bool available, const std::string& error)
{
    if(!available || isForced(Step::Capability, error))
        throw std::runtime_error(error);
}

void forceFailure(Step step, const std::string& pattern)
{
    state().forced.at(static_cast<unsigned>(step)) = pattern;
}

bool isForced(Step step, const std::string& what)
{
    const std::string& pattern = state().forced.at(static_cast<unsigned>(step));
    return !pattern.empty() && what.find(pattern) != std::string::npos;
}

} // namespace graphicsMod::fallback
