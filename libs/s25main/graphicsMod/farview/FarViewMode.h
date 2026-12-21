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
    Off,      ///< the building sites as in the original: no view of the far map
    Economy,  ///< the roads, the goods and the workshops (without the views the light of the roads alone)
    Military, ///< strength of the own military buildings
};

constexpr unsigned NUM_VIEWS = 3;
/// The views in the order of the switcher (the values of View are those of the settings file and stay): the building
/// sites, economy, military
constexpr std::array<View, NUM_VIEWS> ALL_VIEWS = {View::Off, View::Economy, View::Military};
/// The value of the settings file of the workshops view, which the economy view took in: it loads as the economy view
constexpr int SAVED_WORKSHOPS_VIEW = 3;

/// The view after / before another one, in the order of ALL_VIEWS and round (after the last the first)
View after(View view);
View before(View view);

/// Name of a view in English (the language of the register, not translated)
const char* getKey(View view);

/// The views are on (register far_view, a game option), the new interface is chosen (ui_theme) and shown: they belong
/// to the new look, so the all key of the mod hides them with it (uiTheme::isShown) and the chosen view and its choices
/// come back with it. Off or hidden, there is no switch, no window and no view but the transport view, the far map is
/// as it is without the views
bool isEnabled();
/// The building sites are shown (register far_view_sites, set by the building site button): the switcher stands then,
/// and only then a view is shown. No view comes of the zoom.
bool sitesShown();
/// The building site button was pressed or the game starts: shows or hides the building sites. Hidden, the view is the
/// first again (the building sites), so the next time starts there.
void setSitesShown(bool shown);
/// The view shown now (register far_view_mode while the building sites are shown), the building sites (Off) else, the
/// economy view (the light of the roads) while the views are off
View current();
/// A view other than the building sites is shown (it takes the whole map at every zoom)
bool showsView();
/// The symbols of the building sites (construction aid) are drawn: only in the view of the building sites, the other
/// views hide them though the building site button stays on (they would confuse there)
bool showsConstructionAid();
/// Makes a view the current one and remembers it (settings file). False if the register refuses (nothing changes).
bool set(View view);
/// The light of the roads is part of the view (only the economy view shows it)
bool showsRoadLight();

/// The economy view is shown as a plan (register far_view_goods_plan): on the slate blue plan the road network, the
/// chain of what its window chose and the productivity of its workshops
bool showsEconomyPlan();
/// The military view is shown as a plan (register far_view_military_plan): on the slate blue plan
bool showsMilitaryPlan();
/// The map is the slate blue plan (FarViewBlueprint): in the economy or the military view as a plan
bool showsPlanLook();

/// What a view shows is shown for the own land only, never for that of others (allies count as others for now): true
/// if the owner of a node or building (a player number, or one more than it for nodes: nodeOwner 0 is nobody's) is the
/// local player. Every view asks this, the strength, productivity and traffic of others stay unseen.
bool isOwnLand(unsigned viewerId, unsigned nodeOwnerPlusOne);

/// Switches to the next / previous view, returns the view shown after it
View next();
View previous();

} // namespace graphicsMod::farView
