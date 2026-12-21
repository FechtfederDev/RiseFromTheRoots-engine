// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/colourbalance/ColourBalance.h"
#include <boost/filesystem/path.hpp>
#include <array>
#include <optional>
#include <string>

struct GraphicsModSettings;

/// Slots of the colour balance (graphicsMod::colourBalance): sets of all its values to come back to after trying
/// something. They are kept in a file of their own next to the settings file, one section per slot ([slot_1] ...) with
/// the keys of the settings file and the time the slot was stored ("saved"). Nothing in it is read by the game itself:
/// a slot acts only when it is loaded, and then like the sliders do. Keys and sections it does not know are kept when
/// the file is written, so that more values can be added to a slot later.
///
/// Every landscape has its own values in a slot (getLandscape): those of the greenland under the keys of the settings
/// file without a suffix and "saved", those of the wasteland and the winter world under the keys with their suffix
/// (..._wasteland, saved_wasteland). Storing and recalling acts on the landscape of the slots only.
namespace graphicsMod::colourBalance {

constexpr unsigned NUM_SLOTS = 3;
constexpr unsigned NUM_VALUES = NUM_CLASSES * NUM_PARAMS;
/// File of the slots, next to the settings file
constexpr const char* SLOTS_FILE = "<RTTR_USERDATA>/ColourBalanceSlots.ini";

/// All values of the colour balance, the four parameters of a class after each other in the order of Class and Param
using Values = std::array<int, NUM_VALUES>;

/// Values in the running game, in the landscape whose values apply
Values getValues();
/// Sets all values of the landscape whose values apply in the settings and in the running game, as the sliders do
void setValues(GraphicsModSettings& settings, const Values& values);

struct Slot
{
    bool isSet = false;
    Values values{};
    /// Time the slot was stored, as written in the file
    std::string savedAt;
};

class Slots
{
public:
    /// Slots of the values of a landscape
    Slots(boost::filesystem::path file, Landscape landscape);

    Landscape getLandscape() const { return landscape_; }

    /// Reads the file. A missing file has no slot set, a slot is set for the landscape if it has its time or one of its
    /// values; a missing value of a slot is 0, values are clamped to their range
    void load();
    /// Writes the slots set into the file, keeping its other sections and keys; false if that failed
    bool save() const;

    const Slot& get(unsigned index) const;
    void store(unsigned index, const Values& values, const std::string& savedAt);

private:
    boost::filesystem::path file_;
    Landscape landscape_;
    std::array<Slot, NUM_SLOTS> slots_;
};

/// Shows other values in the running game only, the settings keep the current ones until the comparison ends
class Comparison
{
public:
    bool isActive() const { return kept_.has_value(); }
    /// Starts showing the values, or ends a comparison in progress
    void toggle(const Values& values);
    /// The kept values back in the running game, if a comparison is in progress
    void end();

private:
    std::optional<Values> kept_;
};

} // namespace graphicsMod::colourBalance
