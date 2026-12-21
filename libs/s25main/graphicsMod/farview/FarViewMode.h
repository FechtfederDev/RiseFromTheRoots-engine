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
    Off,       ///< the building sites as in the original: no view of the far map
    Transport, ///< the light of the roads (as the map look alone shows it)
    Military,  ///< strength of the own military buildings
    Economy,   ///< productivity of the own production buildings
    Blueprint  ///< the map as a slate blue plan: all objects toned, the own buildings of a group of goods and the roads
               ///< between them highlighted
};

constexpr unsigned NUM_VIEWS = 5;
/// The views in the order of the switcher (the values of View are those of the settings file and stay): the building
/// sites, military, goods and roads, workshops, blueprint
constexpr std::array<View, NUM_VIEWS> ALL_VIEWS = {View::Off, View::Military, View::Transport, View::Economy,
                                                   View::Blueprint};

/// The view after / before another one, in the order of ALL_VIEWS and round (after the last the first)
View after(View view);
View before(View view);

/// Name of a view in English (the language of the register, not translated)
const char* getKey(View view);

/// The views are on (register far_view, a game option) and shown: they belong to the new look, so the all key of the
/// mod hides them with it (uiTheme::isShown) and the chosen view and its choices come back with it. Off or hidden,
/// there is no switch, no window and no view but the transport view, the far map is as it is without the views
bool isEnabled();
/// The building sites are shown (register far_view_sites, set by the building site button): the switcher stands then,
/// and only then a view is shown. No view comes of the zoom.
bool sitesShown();
/// The building site button was pressed or the game starts: shows or hides the building sites. Hidden, the view is the
/// first again (the building sites), so the next time starts there.
void setSitesShown(bool shown);
/// The view shown now (register far_view_mode while the building sites are shown), the building sites (Off) else, the
/// transport view while the views are off
View current();
/// A view other than the building sites is shown (it takes the whole map at every zoom)
bool showsView();
/// The symbols of the building sites (construction aid) are drawn: only in the view of the building sites, the other
/// views hide them though the building site button stays on (they would confuse there)
bool showsConstructionAid();
/// Makes a view the current one and remembers it (settings file). False if the register refuses (nothing changes).
bool set(View view);
/// The light of the roads is part of the view (only the transport view shows it)
bool showsRoadLight();

/// The blueprint view is shown (it takes the whole map at every zoom)
bool showsBlueprint();
/// The goods and roads view is shown as a plan (register far_view_goods_plan): on the map of the blueprint view
bool showsGoodsPlan();
/// The military view is shown as a plan (register far_view_military_plan): on the map of the blueprint view
bool showsMilitaryPlan();
/// The workshops view is shown as a plan (register far_view_economy_plan): on the map of the blueprint view with the
/// own workshops highlighted
bool showsEconomyPlan();
/// The map is the slate blue plan of the blueprint view: in that view or in the goods and roads, the military or the
/// workshops view as a plan
bool showsPlanLook();

/// What a view shows is shown for the own land only, never for that of others (allies count as others for now): true
/// if the owner of a node or building (a player number, or one more than it for nodes: nodeOwner 0 is nobody's) is the
/// local player. Every view asks this, the strength, productivity and traffic of others stay unseen.
bool isOwnLand(unsigned viewerId, unsigned nodeOwnerPlusOne);

/// Switches to the next / previous view, returns the view shown after it
View next();
View previous();

} // namespace graphicsMod::farView
