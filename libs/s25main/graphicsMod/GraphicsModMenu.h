// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Register.h"
#include <functional>
#include <iosfwd>
#include <string>
#include <utility>
#include <vector>

struct GraphicsModSettings;

/// Menu of the graphics mod made from the register: one item per building block or group of them
/// instead of one row per key. The rows of the register with the same group and menu item form an item:
///  - an on/off item: its rows have art Switch. On, every row has its onValue. Off, the rows that do not depend on
///    another row of the item (its leads) are 0, the others keep their onValue (they act only with their lead).
///  - a stage item: one row has art Stages, its stages of the menu are those of the item (the colour world, the color
///    of the water). If the item has leads besides it (the shadows), it also has the stage 0: the leads off.
///  - a diagnosis: one row of art Diagnosis with its stages of the menu.
/// Internal and fixed rows and prototypes have no item: the former keep their value (not saved, set only by the
/// control channel), a prototype keeps its value of the settings file.
/// Display only: nothing here touches game state, savegames, replays or network.
namespace graphicsMod { namespace menu {

    enum class Kind
    {
        OnOff,
        Stages,
        Diagnosis
    };

    struct Item
    {
        const char* group;
        const char* subgroup;
        const char* name;
        Kind kind;
        /// Rows of the item in the order of the register
        std::vector<reg::Key> keys;
        /// Rows switched off with the item (on/off item, stage item with the stage 0)
        std::vector<reg::Key> leads;
        /// Row whose stages the item shows (stage item, diagnosis)
        reg::Key stageKey;
    };

    /// Groups of the menu in the order shown, in English as in the register: the first one ("Top level") holds the
    /// general settings
    const std::vector<std::string>& getGroups();
    /// Index of a group in getGroups()
    unsigned getGroupIndex(const std::string& group);
    /// All items, by group and within a group in the order of their first row in the register
    const std::vector<Item>& getItems();
    /// Item of a row of the register, nullptr for an internal or fixed row, a prototype and an accepted value in units
    /// (a slider of a page of values or a row with more values than the stages of the menu)
    const Item* findItem(reg::Key key);
    /// Item of this row alone, also of a prototype: on/off for a row with the stages 0 and 1, else its stages of the
    /// menu. The row may also be in an item of getItems().
    Item makeRowItem(reg::Key key);
    /// Items of the game options each player chooses, each on or off: the interface (ui_theme) and the extensions of
    /// the play beyond the original game (the zoom). The look itself is one switch for the players.
    const std::vector<Item>& getGameOptions();
    /// Items of the finer settings of the zoom, for development only. One item per row (makeRowItem).
    const std::vector<Item>& getZoomSettings();

    /// Items of the first page of the developer menu, in the order shown: the new look, the HD graphics and the few
    /// settings of taste. The graphics set and the ground textures stand there too (no items of the register).
    const std::vector<Item>& getOverview();
    /// Prototypes to check, the newest first: one item per prototype feature (its switch or its stages), so a new
    /// prototype shows up at the top of the menu by itself. A row of a page of values (getValuePages) and a row that
    /// only tunes the row it depends on (same menu item) are no feature.
    const std::vector<Item>& getPrototypesToCheck();
    /// Whether the developer menu shows the item on the page of its group: not if it is on the overview, nor if it
    /// acts no more (the start of the map look by the zoom, the views show the map by their switch instead)
    bool isShownInGroup(const Item& item);

    /// A page of the values in units of a prototype or a feature: its switch and a slider per value
    struct ValuePage
    {
        const char* title;
        reg::Key toggle;
        std::vector<reg::Key> values;
        std::vector<const char*> names;
        /// Also a slider for each further value of the register that needs the switch of the page (its dependsOn),
        /// named by its item of the menu, so a new value of the prototype needs no line here
        bool withDependents = false;
    };
    /// The pages of values, shown in the developer menu below "All settings"
    const std::vector<ValuePage>& getValuePages();
    /// Text of a value of a slider in the unit of its row of the register: the key of the row ends in the unit, the
    /// units read the same in every language but the nodes
    std::string getValueText(reg::Key key, int value);

    /// Stages of the item: 0 and 1 for an on/off item; the stages of its stage key (and 0 for "off" if it has leads)
    std::vector<unsigned> getStages(const Item& item);
    /// Value of the item from the values of its rows (get: the value of a row). An on/off item is on if any lead is on;
    /// a stage item is 0 if it has leads and all are off, else the value of its stage key (which may be a stage the
    /// menu does not show, set by the control channel).
    unsigned getValue(const Item& item, const std::function<int(reg::Key)>& get);
    /// Value of the item in the running game
    unsigned getCurrent(const Item& item);
    /// Values of the rows for a value of the item: (row, value)
    std::vector<std::pair<reg::Key, int>> getRowValues(const Item& item, unsigned value, int stageKeyValue);
    /// Sets the item in the settings and in the running game (rows with something loaded they act on)
    void set(const Item& item, GraphicsModSettings& settings, unsigned value);
    /// Whether something is loaded every row of the item acts on
    bool isAvailable(const Item& item);

    /// Every item of the settings to one of its stages after loading the settings file (an old file with
    /// single keys gets the values of the items, e.g. "shadows on" includes the shadows of the objects). A stage key
    /// with a value the menu does not show gets its onValue. Rows without item keep their value.
    void toItems(GraphicsModSettings& settings);
    /// Values a row can get from the menu: those of its item, for a row without item its default (a prototype and an
    /// accepted value in units: every stage). External tools set only these in the settings file
    /// (rttr/register.json "menuestufen").
    std::vector<int> getMenuValues(reg::Key key);

    /// Name of the item and of a group in the language of the game (the first group is "General" in the menu, its
    /// most used items stand on the overview)
    std::string getLabel(const Item& item);
    std::string getGroupName(const std::string& group);

    /// The register as JSON (s25client --list-switches), with the values of the menu, without values of the running
    /// game. otherKeys: the keys of [graphics_mod] that are no switches (packages, keys) with their default as in the
    /// settings file
    void writeJson(std::ostream& out, const std::vector<std::pair<std::string, std::string>>& otherKeys = {});

}} // namespace graphicsMod::menu
