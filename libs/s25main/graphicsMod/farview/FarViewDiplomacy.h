// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "gameTypes/PactTypes.h"
#include <optional>
#include <string>
#include <vector>

class GameCommandFactory;
class GamePlayer;
class GameWorldBase;
enum class PactState;

/// The diplomacy of the window of the military view: a row for each other player with whom the own player can make
/// or cancel treaties, with the state of the treaty of alliance and of the non-aggression pact and a button for each.
/// The buttons do what those of the window of the diplomacy of the game do (iwDiplomacy): without a treaty they open
/// the window of the game that suggests one, with one they cancel it.
namespace graphicsMod::farView::diplomacy {

/// What decides whether the own player can make treaties with another one
struct Other
{
    unsigned char id;
    /// A human answers a suggestion; an AI never does, unless the script of the map answers for it
    bool isHuman;
    /// A treaty between them is suggested or made
    bool hasPact;
};
struct Facts
{
    /// The teams are locked: the game allows no treaties (as iwDiplomacy)
    bool isLocked = false;
    /// The map has a script, which may answer suggestions in place of an AI
    bool hasScript = false;
    /// The other players in the game
    std::vector<Other> others;
};
Facts getFacts(const GameWorldBase& world, unsigned char ownId);
/// The players the diplomacy lists: none while the teams are locked, else those who can answer a suggestion and
/// those with a treaty already. Without any the window shows no diplomacy.
std::vector<unsigned char> getPartners(const Facts& facts);

/// A row of a player: its colour and name, the state of the treaties under them and at the right the buttons of
/// the treaty of alliance and of the non-aggression pact
struct Row
{
    unsigned char player;
    Rect swatch, name, status;
    Rect alliance, nonAggression;
};
/// The height of a row and the gap between two rows, in pixels of the interface
constexpr int ROW_HEIGHT = 40;
constexpr int ROW_GAP = 4;
/// The row of the player with its top left corner at origin, as wide as width
Row getRow(const Position& origin, int width, unsigned char player);

/// A button of a row
struct Button
{
    unsigned char player;
    PactType pact;
};
std::optional<Button> getButton(const Row& row, const Position& pos);

/// What a click on the button of a treaty in the state does, as in the window of the diplomacy of the game
enum class Action
{
    Suggest, ///< open the window of the game that suggests the treaty
    Cancel   ///< send the cancellation; the treaty ends when the other cancels too
};
Action getAction(PactState state);
/// Does what a click on the button does for the own player: sends the cancellation to factory or opens the window
/// of the suggestion, which sends it
void press(const Button& button, const GamePlayer& own, GameCommandFactory& factory);

/// The state of the treaties with the other player in words
std::string getStatus(const GamePlayer& own, unsigned char other);
/// The tooltip of a button
std::string getTooltip(const Button& button, const GamePlayer& own);
/// Draws the row; the buttons quiet where the own player cannot change the treaties
void drawRow(const Row& row, const GamePlayer& own, bool isChangeable);

} // namespace graphicsMod::farView::diplomacy
