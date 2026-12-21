// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <string>

namespace graphicsMod::farView {

/// The views of the far view (the map look), like the lenses of other strategy games. Display only: they change what
/// is drawn over the map, nothing in game state, savegames, replays or network.
enum class View : unsigned
{
    Off,       ///< only the map, no light of the roads
    Transport, ///< the light of the roads (as the map look alone shows it)
    Military,  ///< strength of the own military buildings
    Economy,   ///< productivity of the own production buildings
    Blueprint  ///< the map as a slate blue plan: all objects toned, the own buildings of a group of goods and the roads
               ///< between them highlighted
};

constexpr unsigned NUM_VIEWS = 5;
constexpr std::array<View, NUM_VIEWS> ALL_VIEWS = {View::Off, View::Transport, View::Military, View::Economy,
                                                   View::Blueprint};

/// The view after / before another one, in the order of ALL_VIEWS and round (after the last the first)
View after(View view);
View before(View view);

/// Name of a view in English (the language of the register, not translated)
const char* getKey(View view);

/// The views are on (register far_view, a game option): off, there is no switch and no view but the transport view,
/// the far map is as it is without the views
bool isEnabled();
/// The view shown now (register far_view_mode), the transport view while the views are off
View current();
/// Makes a view the current one and remembers it (settings file). False if the register refuses (nothing changes).
bool set(View view);
/// The light of the roads is part of the view (only the transport view shows it)
bool showsRoadLight();

/// The blueprint view is shown (it takes the whole map at every zoom)
bool showsBlueprint();

/// What a view shows is shown for the own land only, never for that of others (allies count as others for now): true
/// if the owner of a node or building (a player number, or one more than it for nodes: nodeOwner 0 is nobody's) is the
/// local player. Every view asks this, the strength, productivity and traffic of others stay unseen.
bool isOwnLand(unsigned viewerId, unsigned nodeOwnerPlusOne);

/// Switches to the next / previous view, returns the view shown after it
View next();
View previous();

} // namespace graphicsMod::farView
