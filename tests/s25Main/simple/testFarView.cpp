// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GameCommand.h"
#include "PointOutput.h"
#include "factories/GameCommandFactory.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/chronicle/ChronicleGhosts.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewChainDepth.h"
#include "graphicsMod/farview/FarViewDistribution.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "graphicsMod/farview/FarViewEconomyWindow.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewMilitaryNotes.h"
#include "graphicsMod/farview/FarViewMilitaryPanel.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSidePanel.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/farview/FarViewTransportOrder.h"
#include "graphicsMod/ui/UiTheme.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "ingameWindows/iwBuildingProductivities.h"
#include "gameData/SettingTypeConv.h"
#include "s25util/Serializer.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace reg = graphicsMod::reg;
namespace farView = graphicsMod::farView;
namespace blueprint = graphicsMod::farView::blueprint;
namespace goods = graphicsMod::farView::goods;
namespace chain = graphicsMod::farView::chain;
namespace chainDepth = graphicsMod::farView::chainDepth;
namespace goodsPanel = graphicsMod::farView::goodsPanel;
namespace economyPanel = graphicsMod::farView::economyPanel;
namespace economyWindow = graphicsMod::farView::economyWindow;
namespace transportOrder = graphicsMod::farView::transportOrder;
namespace militaryPlan = graphicsMod::farView::militaryPlan;
namespace militaryPanel = graphicsMod::farView::militaryPanel;
namespace militaryNotes = graphicsMod::farView::militaryNotes;
namespace sidePanel = graphicsMod::farView::sidePanel;
namespace panels = graphicsMod::farView::panels;
namespace distribution = graphicsMod::farView::distribution;
using graphicsMod::farView::ChainRole;

/// The views need the new interface: it is chosen for every test, drawn with the look and fonts of the original, which
/// are those loaded here
struct NewInterface
{
    graphicsMod::uiTheme::OriginalLookScope originalLook;
    NewInterface() { reg::set(reg::Key::ui_theme, 1); }
    ~NewInterface() { reg::set(reg::Key::ui_theme, reg::entry(reg::Key::ui_theme).defaultValue); }
};

BOOST_FIXTURE_TEST_SUITE(FarViewSuite, NewInterface)

namespace {
/// The goods the register far_view_goods chooses: its good, none for the whole network
std::vector<GoodType> getRegisterGood()
{
    if(const std::optional<GoodType> good = goods::getGood())
        return {*good};
    return {};
}

/// The views on, the building sites shown, a view chosen
/// The types of the window of the productivities of the game
std::vector<BuildingType> getAllTypes()
{
    const auto& all = iwBuildingProductivities::allIcons;
    return std::vector<BuildingType>(all.begin(), all.end());
}

/// The window of the economy view on a screen with the tab shown, all types and the buildings of the chain
economyWindow::Layout getWindow(const Extent& screen, const chain::Tab tab,
                                const std::vector<goods::ChainPlace>& chainTypes = {},
                                const graphicsMod::farView::WindowPlace& place = graphicsMod::farView::WindowPlace())
{
    return economyWindow::getLayout(screen, tab, getAllTypes(), chainTypes, place);
}

void choose(const farView::View view)
{
    reg::set(reg::Key::far_view_sites, 1);
    reg::set(reg::Key::far_view_mode, static_cast<int>(view));
}

void reset()
{
    reg::set(reg::Key::far_view, reg::entry(reg::Key::far_view).defaultValue);
    reg::set(reg::Key::far_view_sites, reg::entry(reg::Key::far_view_sites).defaultValue);
    reg::set(reg::Key::far_view_mode, reg::entry(reg::Key::far_view_mode).defaultValue);
}
} // namespace

BOOST_AUTO_TEST_CASE(WithoutTheBuildingSitesThereIsNoViewWhateverTheMode)
{
    // No view comes of the zoom, the views belong to the building sites
    reset();
    BOOST_TEST((farView::current() == farView::View::Off));
    BOOST_TEST(!farView::showsView());
    reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Military));
    BOOST_TEST((farView::current() == farView::View::Off));
    BOOST_TEST(!farView::showsView());
    choose(farView::View::Military);
    BOOST_TEST((farView::current() == farView::View::Military));
    BOOST_TEST(farView::showsView());
    reset();
}

BOOST_AUTO_TEST_CASE(HidingTheBuildingSitesStartsAgainWithThem)
{
    reset();
    farView::setSitesShown(true);
    BOOST_TEST(farView::sitesShown());
    BOOST_TEST((farView::current() == farView::View::Off));
    farView::next();
    BOOST_TEST((farView::current() == farView::View::Economy));
    farView::setSitesShown(false);
    BOOST_TEST(!farView::sitesShown());
    farView::setSitesShown(true);
    BOOST_TEST((farView::current() == farView::View::Off));
    reset();
}

BOOST_AUTO_TEST_CASE(OnlyTheViewOfTheBuildingSitesShowsTheirSymbols)
{
    // The building site button stays on in every view, its symbols would confuse the other views
    reset();
    BOOST_TEST(farView::showsConstructionAid());
    farView::setSitesShown(true);
    BOOST_TEST(farView::showsConstructionAid());
    for(const farView::View view : {farView::View::Military, farView::View::Economy})
    {
        choose(view);
        BOOST_TEST(!farView::showsConstructionAid());
    }
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(farView::showsConstructionAid());
    reset();
}

BOOST_AUTO_TEST_CASE(ViewsFollowEachOtherInTheOrderOfTheSwitcher)
{
    // Building sites, economy, military, round
    const std::array<farView::View, 3> order = {farView::View::Off, farView::View::Economy, farView::View::Military};
    BOOST_TEST((farView::ALL_VIEWS == order));
    farView::View view = farView::View::Off;
    for(unsigned i = 0; i < farView::NUM_VIEWS; i++)
    {
        BOOST_TEST((farView::before(farView::after(view)) == view));
        BOOST_TEST((farView::after(view) == order[(i + 1) % order.size()]));
        view = farView::after(view);
    }
    BOOST_TEST((view == farView::View::Off));
}

BOOST_AUTO_TEST_CASE(OnlyTheEconomyViewShowsTheRoadLight)
{
    for(const farView::View view : farView::ALL_VIEWS)
    {
        choose(view);
        BOOST_TEST((farView::current() == view));
        BOOST_TEST(farView::showsRoadLight() == (view == farView::View::Economy));
    }
    reset();
}

BOOST_AUTO_TEST_CASE(WithoutTheViewsTheFarMapIsAsBefore)
{
    choose(farView::View::Military);
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(!farView::isEnabled());
    BOOST_TEST((farView::current() == farView::View::Economy));
    BOOST_TEST(farView::showsRoadLight());
    BOOST_TEST(!farView::showsView());
    reset();
}

BOOST_AUTO_TEST_CASE(WithoutTheNewInterfaceThereAreNoViews)
{
    // Their windows and panels are drawn in the theme: with the original interface the far map is as before, as the
    // post cards and the victory screen are
    reg::set(reg::Key::far_view, 1);
    choose(farView::View::Military);
    reg::set(reg::Key::ui_theme, 0);
    BOOST_TEST(!farView::isEnabled());
    BOOST_TEST(!farView::showsView());
    BOOST_TEST(!farView::switcher::isShown());
    reg::set(reg::Key::ui_theme, 1);
    BOOST_TEST(farView::isEnabled());
    BOOST_TEST((farView::current() == farView::View::Military));
    reset();
}

BOOST_AUTO_TEST_CASE(OnlyTheOwnLandShowsInformation)
{
    // Nodes: owner is the player number plus one (0 nobody). Others, allies and nobody's land show nothing.
    BOOST_TEST(graphicsMod::farView::isOwnLand(2, 3));
    BOOST_TEST(!graphicsMod::farView::isOwnLand(2, 1));
    BOOST_TEST(!graphicsMod::farView::isOwnLand(2, 0));
    BOOST_TEST(graphicsMod::farView::isOwnLand(0, 1));
    BOOST_TEST(!graphicsMod::farView::isOwnLand(0, 2));
}

BOOST_AUTO_TEST_CASE(TheSavedViewsOfTheGoodsAndOfTheWorkshopsBothBecomeTheEconomyView)
{
    // A settings file of an older version holds 1 for the goods and roads and 3 for the workshops: both load as the
    // economy view that joins them, a number beyond them as the last view
    const reg::Entry& mode = reg::entry(reg::Key::far_view_mode);
    BOOST_TEST(mode.maxValue == farView::SAVED_WORKSHOPS_VIEW);
    BOOST_TEST(mode.fromSaved(farView::SAVED_WORKSHOPS_VIEW) == farView::SAVED_WORKSHOPS_VIEW);
    reg::set(reg::Key::far_view, 1);
    farView::setSitesShown(true);
    for(const int saved : {1, farView::SAVED_WORKSHOPS_VIEW})
    {
        reg::set(reg::Key::far_view_mode, saved);
        BOOST_TEST((farView::current() == farView::View::Economy));
    }
    BOOST_TEST(mode.fromSaved(farView::SAVED_WORKSHOPS_VIEW + 1) == farView::SAVED_WORKSHOPS_VIEW);
    reset();
}

BOOST_AUTO_TEST_CASE(OnlyTheEconomyViewWithItsPlanShowsTheEconomyPlan)
{
    for(const farView::View view : farView::ALL_VIEWS)
    {
        choose(view);
        BOOST_TEST(farView::showsEconomyPlan() == (view == farView::View::Economy));
        BOOST_TEST(farView::showsPlanLook() == (view == farView::View::Military || view == farView::View::Economy));
    }
    // Without its switch the economy view is the light of the roads, without the views there is no plan at all
    choose(farView::View::Economy);
    reg::set(reg::Key::far_view_goods_plan, 0);
    BOOST_TEST(!farView::showsEconomyPlan());
    BOOST_TEST(!farView::showsPlanLook());
    reg::set(reg::Key::far_view_goods_plan, 1);
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(!farView::showsEconomyPlan());
    reg::set(reg::Key::far_view_goods_plan, reg::entry(reg::Key::far_view_goods_plan).defaultValue);
    reset();
}

BOOST_AUTO_TEST_CASE(TheChainOfBreadAndOfIron)
{
    constexpr unsigned LINKS = 2;
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Bakery, {LINKS, 1}) == ChainRole::Producer));
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Mill, {LINKS, 1}) == ChainRole::Supplier));
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Farm, {LINKS, 1}) == ChainRole::Supplier));
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Well, {LINKS, 1}) == ChainRole::Supplier));
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::IronMine, {LINKS, 1}) == ChainRole::Consumer));
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Sawmill, {LINKS, 1}) == ChainRole::None));
    BOOST_TEST((goods::getRole(GoodType::Iron, BuildingType::Ironsmelter, {LINKS, 1}) == ChainRole::Producer));
    BOOST_TEST((goods::getRole(GoodType::Iron, BuildingType::IronMine, {LINKS, 1}) == ChainRole::Supplier));
    BOOST_TEST((goods::getRole(GoodType::Iron, BuildingType::CoalMine, {LINKS, 1}) == ChainRole::Supplier));
    BOOST_TEST((goods::getRole(GoodType::Iron, BuildingType::Armory, {LINKS, 1}) == ChainRole::Consumer));
    // The provisions of the miners are no material of the iron
    BOOST_TEST((goods::getRole(GoodType::Iron, BuildingType::Bakery, {LINKS, 1}) == ChainRole::None));
    BOOST_TEST((goods::getRole(GoodType::Iron, BuildingType::Fishery, {LINKS, 1}) == ChainRole::None));
    // Coins go to the military buildings
    BOOST_TEST((goods::getRole(GoodType::Coins, BuildingType::Fortress, {LINKS, 1}) == ChainRole::Consumer));
}

BOOST_AUTO_TEST_CASE(TheLinksOfSuppliersReachAsFarAsSet)
{
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Mill, {0, 1}) == ChainRole::None));
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Mill, {1, 1}) == ChainRole::Supplier));
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Farm, {1, 1}) == ChainRole::None));
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Farm, {2, 1}) == ChainRole::Supplier));
    // (producers and consumers do not depend on the links)
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Bakery, {0, 1}) == ChainRole::Producer));
}

BOOST_AUTO_TEST_CASE(EveryGoodToChooseHasAProducerAndTheChooserGoesRound)
{
    for(const GoodType good : goods::CHOICES)
    {
        bool hasProducer = false;
        for(const BuildingType type : helpers::EnumRange<BuildingType>{})
            hasProducer = hasProducer || goods::getRole(good, type, {0, 1}) == ChainRole::Producer;
        BOOST_TEST(hasProducer);
    }
    // After the goods the chooser stops at none, the whole network
    BOOST_TEST(reg::entry(reg::Key::far_view_goods).maxValue == static_cast<int>(goods::NO_GOOD));
    BOOST_TEST(reg::entry(reg::Key::far_view_goods).defaultValue == static_cast<int>(goods::NO_GOOD));
    reg::set(reg::Key::far_view_goods, 0);
    goods::choose(-1);
    BOOST_TEST(!goods::getGood());
    goods::choose(-1);
    BOOST_TEST((goods::getGood() == goods::CHOICES.back()));
    goods::choose(2);
    BOOST_TEST((goods::getGood() == goods::CHOICES.front()));
    reg::set(reg::Key::far_view_goods, reg::entry(reg::Key::far_view_goods).defaultValue);
}

BOOST_AUTO_TEST_CASE(TheGoodGoesFromOneLinkOfTheChainToTheNext)
{
    const auto at = [](const GoodType good, const BuildingType type) { return goods::getPlace(good, type, {2, 1}); };
    BOOST_TEST(at(GoodType::Iron, BuildingType::Farm).stage == -2);
    BOOST_TEST(at(GoodType::Iron, BuildingType::Charburner).stage == -1);
    BOOST_TEST(at(GoodType::Iron, BuildingType::Ironsmelter).stage == 0);
    BOOST_TEST(at(GoodType::Iron, BuildingType::Armory).stage == 1);
    const auto isNext = [&at](const GoodType good, const BuildingType from, const BuildingType to) {
        return goods::isNextLink(good, at(good, from), at(good, to));
    };
    BOOST_TEST(isNext(GoodType::Iron, BuildingType::Farm, BuildingType::Charburner));
    BOOST_TEST(isNext(GoodType::Iron, BuildingType::IronMine, BuildingType::Ironsmelter));
    BOOST_TEST(isNext(GoodType::Iron, BuildingType::Ironsmelter, BuildingType::Armory));
    BOOST_TEST(isNext(GoodType::Iron, BuildingType::Armory, BuildingType::Ironsmelter));
    BOOST_TEST(isNext(GoodType::Bread, BuildingType::Bakery, BuildingType::IronMine));
    // Not past a link, not backwards and not between buildings of the same stage
    BOOST_TEST(!isNext(GoodType::Iron, BuildingType::Farm, BuildingType::Ironsmelter));
    BOOST_TEST(!isNext(GoodType::Iron, BuildingType::Farm, BuildingType::IronMine));
    BOOST_TEST(!isNext(GoodType::Iron, BuildingType::Ironsmelter, BuildingType::CoalMine));
    BOOST_TEST(!isNext(GoodType::Iron, BuildingType::CoalMine, BuildingType::IronMine));
    BOOST_TEST(!isNext(GoodType::Bread, BuildingType::Mill, BuildingType::IronMine));
    BOOST_TEST(goods::isNextLink(GoodType::Iron, at(GoodType::Iron, BuildingType::Ironsmelter),
                                 goods::getStorePlace(BuildingType::Storehouse)));
    BOOST_TEST(!goods::isNextLink(GoodType::Iron, goods::getStorePlace(BuildingType::Storehouse),
                                  at(GoodType::Iron, BuildingType::Armory)));
}

BOOST_AUTO_TEST_CASE(ASupplierShowsOnlyWhereThePlayerHasABuildingItDeliversTo)
{
    std::vector<BuildingType> owned = {BuildingType::Farm,        BuildingType::Woodcutter, BuildingType::IronMine,
                                       BuildingType::Ironsmelter, BuildingType::Armory,     BuildingType::Bakery};
    const auto has = [&owned](const BuildingType type) { return helpers::contains(owned, type); };
    const auto roleOf = [&has](const BuildingType type) {
        return goods::getChainPlaces(GoodType::Iron, {2, 1}, has)[type].role;
    };
    BOOST_TEST((roleOf(BuildingType::IronMine) == ChainRole::Supplier));
    BOOST_TEST((roleOf(BuildingType::Ironsmelter) == ChainRole::Producer));
    BOOST_TEST((roleOf(BuildingType::Armory) == ChainRole::Consumer));
    // Without a charburner the farms and woodcutters make nothing for the iron, what the player lacks is not shown
    BOOST_TEST((roleOf(BuildingType::Farm) == ChainRole::None));
    BOOST_TEST((roleOf(BuildingType::Woodcutter) == ChainRole::None));
    BOOST_TEST((roleOf(BuildingType::CoalMine) == ChainRole::None));
    BOOST_TEST((roleOf(BuildingType::Bakery) == ChainRole::None));
    owned.push_back(BuildingType::Charburner);
    BOOST_TEST((roleOf(BuildingType::Farm) == ChainRole::Supplier));
    BOOST_TEST((roleOf(BuildingType::Woodcutter) == ChainRole::Supplier));
    // Without a smelter there is no chain
    owned = {BuildingType::IronMine, BuildingType::Armory};
    BOOST_TEST((roleOf(BuildingType::IronMine) == ChainRole::None));
}

BOOST_AUTO_TEST_CASE(OnlyTheLinksToTheNearestPartnersAreGold)
{
    const auto at = [](const BuildingType type) { return goods::getPlace(GoodType::Iron, type, {2, 1}); };
    // Two iron mines, a smelter, an armory, metalworks and a store along a road, with their places on it
    const std::vector<goods::ChainPlace> places = {
      at(BuildingType::IronMine), at(BuildingType::IronMine),   at(BuildingType::Ironsmelter),
      at(BuildingType::Armory),   at(BuildingType::Metalworks), goods::getStorePlace(BuildingType::Storehouse)};
    const std::array<int, 6> onRoad = {0, 10, 3, 20, 5, 8};
    const auto distance = [&onRoad](const size_t from, const size_t to) -> std::optional<unsigned> {
        return static_cast<unsigned>(std::abs(onRoad[from] - onRoad[to]));
    };
    using Links = std::vector<std::pair<size_t, size_t>>;
    // The mines to the smelter, the smelter to the metalworks, the armory from the nearer store
    const Links expected = {{0, 2}, {1, 2}, {2, 4}, {3, 5}};
    BOOST_TEST((goods::getLinks(GoodType::Iron, places, distance) == expected));
    // Where no roads join them there is no link
    const auto apart = [](const size_t, const size_t) -> std::optional<unsigned> { return std::nullopt; };
    BOOST_TEST(goods::getLinks(GoodType::Iron, places, apart).empty());
}

BOOST_AUTO_TEST_CASE(TheRolesHaveTheirOwnLightAndOnlyChainBuildingsGetOne)
{
    const goods::GoodsRenderer renderer(1.f);
    graphicsMod::farView::BuildingFacts facts;
    facts.kind = graphicsMod::farView::BuildingFacts::Kind::Chain;
    BOOST_TEST(renderer.getSpots(facts).empty());
    const std::array<ChainRole, 4> roles = {ChainRole::Supplier, ChainRole::Producer, ChainRole::Consumer,
                                            ChainRole::Store};
    for(size_t i = 0; i < roles.size(); i++)
    {
        facts.role = roles[i];
        BOOST_TEST_REQUIRE(renderer.getSpots(facts).size() == 1u);
        for(size_t j = i + 1; j < roles.size(); j++)
            BOOST_TEST(goods::getRoleColor(roles[i]) != goods::getRoleColor(roles[j]));
    }
    // A store shines the more the more it holds
    facts.stored = 1;
    const float few = renderer.getSpots(facts).front().strength;
    facts.stored = 100;
    BOOST_TEST(renderer.getSpots(facts).front().strength > few);
    // Facts of the other views get nothing
    facts.kind = graphicsMod::farView::BuildingFacts::Kind::Production;
    BOOST_TEST(renderer.getSpots(facts).empty());
}

BOOST_AUTO_TEST_CASE(TheFartherLinksOfSuppliersAreFainter)
{
    BOOST_TEST(goods::getLinkShare(1) == 1.f);
    BOOST_TEST(goods::getLinkShare(0) == 1.f);
    BOOST_TEST(goods::getLinkShare(-1) == 1.f);
    BOOST_TEST(goods::getLinkShare(-2) < 1.f);
    BOOST_TEST(goods::getLinkShare(-3) < goods::getLinkShare(-2));
    const goods::GoodsRenderer renderer(1.f);
    graphicsMod::farView::BuildingFacts facts;
    facts.kind = graphicsMod::farView::BuildingFacts::Kind::Chain;
    facts.role = ChainRole::Supplier;
    facts.stage = -1;
    const float near = renderer.getSpots(facts).front().strength;
    facts.stage = -2;
    BOOST_TEST(renderer.getSpots(facts).front().strength < near);
}

BOOST_AUTO_TEST_CASE(ACategoryShowsAllItsGoodsAtOnce)
{
    unsigned numGoods = 0;
    for(unsigned i = 0; i < goods::NUM_CATEGORIES; i++)
    {
        const auto goodsOf = goods::getGoodsOf(static_cast<goods::Category>(i));
        BOOST_TEST(!goodsOf.empty());
        numGoods += static_cast<unsigned>(goodsOf.size());
    }
    BOOST_TEST(numGoods == goods::GOODS.size());
    goods::resetPicked();
    goods::toggleCategory(goods::Category::Food);
    BOOST_TEST(goods::isCategoryChosen(goods::Category::Food));
    BOOST_TEST(goods::isChosen(GoodType::Fish));
    BOOST_TEST(!goods::isChosen(GoodType::Iron));
    // A second click takes the category out again, and with it the good shown before
    goods::toggleCategory(goods::Category::Food);
    BOOST_TEST(goods::getGoods().empty());
    // The keys and the arrows choose from the register again
    goods::choose(0);
    BOOST_TEST((goods::getGoods() == getRegisterGood()));
}

BOOST_AUTO_TEST_CASE(ClicksInTheWindowAddGoodsAndTakeThemOutAgain)
{
    goods::resetPicked();
    reg::set(reg::Key::far_view_goods_category, 0);
    reg::set(reg::Key::far_view_goods, 5); // bread
    BOOST_TEST((goods::getGoods() == std::vector<GoodType>{GoodType::Bread}));
    goods::toggleGood(GoodType::Ham);
    BOOST_TEST((goods::getGoods() == std::vector<GoodType>{GoodType::Bread, GoodType::Ham}));
    goods::toggleGood(GoodType::Bread);
    BOOST_TEST((goods::getGoods() == std::vector<GoodType>{GoodType::Ham}));
    // A shield of any nation is the shield
    goods::toggleGood(GoodType::ShieldVikings);
    BOOST_TEST(goods::isChosen(GoodType::ShieldRomans));
    BOOST_TEST(!goods::isChosen(GoodType::Sword));
    // A category adds all its goods, and once all are shown takes them all out
    goods::toggleCategory(goods::Category::Weapons);
    BOOST_TEST(goods::isCategoryChosen(goods::Category::Weapons));
    BOOST_TEST(goods::isChosen(GoodType::Ham));
    goods::toggleCategory(goods::Category::Weapons);
    BOOST_TEST((goods::getGoods() == std::vector<GoodType>{GoodType::Ham}));
    // The category of the register is chosen as long as nothing is picked in the window
    goods::resetPicked();
    reg::set(reg::Key::far_view_goods_category, 3);
    BOOST_TEST(goods::isCategoryChosen(goods::Category::Metal));
    BOOST_TEST(goods::isChosen(GoodType::Coal));
    // The key W goes back to one good
    goods::toggleGood(GoodType::Bread);
    goods::choose(0);
    BOOST_TEST(reg::value(reg::Key::far_view_goods_category) == 0);
    BOOST_TEST((goods::getGoods() == getRegisterGood()));
}

BOOST_AUTO_TEST_CASE(WithNothingChosenTheWholeNetworkShowsAndAClickNarrowsItDown)
{
    goods::resetChoice();
    BOOST_TEST(goods::getGoods().empty());
    // A click on a good shows its chain, the same click again the whole network
    goods::toggleGood(GoodType::Bread);
    BOOST_TEST((goods::getGoods() == std::vector<GoodType>{GoodType::Bread}));
    goods::toggleGood(GoodType::Bread);
    BOOST_TEST(goods::getGoods().empty());
    // So does a category
    goods::toggleCategory(goods::Category::Metal);
    BOOST_TEST(goods::isCategoryChosen(goods::Category::Metal));
    goods::toggleCategory(goods::Category::Metal);
    BOOST_TEST(goods::getGoods().empty());
    BOOST_TEST(reg::value(reg::Key::far_view_goods) == static_cast<int>(goods::NO_GOOD));
    // A scene chooses a good or a category over the registers, after clicks too
    reg::set(reg::Key::far_view_goods, 5);
    BOOST_TEST((goods::getGoods() == std::vector<GoodType>{GoodType::Bread}));
    reg::set(reg::Key::far_view_goods_category, 1);
    BOOST_TEST(goods::isCategoryChosen(goods::Category::BuildingMaterials));
    goods::resetChoice();
    BOOST_TEST(goods::getGoods().empty());
}

BOOST_AUTO_TEST_CASE(SwordAndShieldHaveTheSameChainWhateverIsInStock)
{
    BOOST_TEST((goods::getRole(GoodType::ShieldRomans, BuildingType::Armory, {1, 1}) == ChainRole::Producer));
    BOOST_TEST((goods::getRole(GoodType::ShieldJapanese, BuildingType::Armory, {1, 1}) == ChainRole::Producer));
    // (the chain asks which buildings the player has, never how many swords or shields he holds)
    const auto has = [](const BuildingType type) {
        return type == BuildingType::Armory || type == BuildingType::Ironsmelter || type == BuildingType::CoalMine;
    };
    const goods::PlaceTable swords = goods::getChainPlaces(GoodType::Sword, {2, 1}, has);
    const goods::PlaceTable shields = goods::getChainPlaces(GoodType::ShieldRomans, {2, 1}, has);
    for(const BuildingType type : helpers::EnumRange<BuildingType>{})
    {
        BOOST_TEST_INFO(static_cast<unsigned>(type));
        BOOST_TEST((swords[type].role == shields[type].role));
        BOOST_TEST(swords[type].stage == shields[type].stage);
    }
    BOOST_TEST((shields[BuildingType::Ironsmelter].role == ChainRole::Supplier));
}

BOOST_AUTO_TEST_CASE(TheDepthAfterTheProducersFollowsWhatTheConsumersMake)
{
    BOOST_TEST((goods::getRole(GoodType::Flour, BuildingType::Bakery, {0, 0}) == ChainRole::None));
    BOOST_TEST((goods::getPlace(GoodType::Flour, BuildingType::Bakery, {0, 1}).stage == 1));
    // The mines eat the bread baked of the flour: they are the second link after the mills
    BOOST_TEST((goods::getRole(GoodType::Flour, BuildingType::IronMine, {0, 1}) == ChainRole::None));
    const goods::ChainPlace mine = goods::getPlace(GoodType::Flour, BuildingType::IronMine, {0, 2});
    BOOST_TEST((mine.role == ChainRole::Consumer));
    BOOST_TEST(mine.stage == 2);
    BOOST_TEST((goods::getRole(GoodType::Bread, BuildingType::Ironsmelter, {0, 2}) == ChainRole::None));
    BOOST_TEST((goods::getRole(GoodType::Iron, BuildingType::Armory, {0, 1}) == ChainRole::Consumer));
    // Without a bakery no mine is fed by the flour
    const auto noBakery = [](const BuildingType type) { return type != BuildingType::Bakery; };
    BOOST_TEST(
      (goods::getChainPlaces(GoodType::Flour, {0, 2}, noBakery)[BuildingType::IronMine].role == ChainRole::None));
    const auto all = [](BuildingType) { return true; };
    BOOST_TEST(
      (goods::getChainPlaces(GoodType::Flour, {0, 2}, all)[BuildingType::IronMine].role == ChainRole::Consumer));
    // The second link after the producers is lit less, as the second before them
    BOOST_TEST(goods::getLinkShare(2) == goods::getLinkShare(-2));
    BOOST_TEST(goods::getLinkShare(2) < goods::getLinkShare(1));
}

BOOST_AUTO_TEST_CASE(TheBuildingsOfTheChainAreListedInTheOrderOfTheFlow)
{
    const std::vector<goods::ChainPlace> beer = chain::getTypes(chain::Choice{{GoodType::Beer}, {}, true}, {1, 1});
    std::vector<BuildingType> types;
    for(const goods::ChainPlace& place : beer)
        types.push_back(place.type);
    for(const BuildingType type : {BuildingType::Farm, BuildingType::Well, BuildingType::Brewery})
        BOOST_TEST(helpers::contains(types, type));
    BOOST_TEST((beer.back().type == BuildingType::Brewery));
    BOOST_TEST(std::is_sorted(beer.begin(), beer.end(), [](const goods::ChainPlace& lhs, const goods::ChainPlace& rhs) {
        return lhs.stage < rhs.stage;
    }));
    BOOST_TEST(chain::getTypes(chain::Choice{}, {1, 1}).empty());
}

BOOST_AUTO_TEST_CASE(TheBuildingsOfTheChainOfTheGoodsHaveTheStoresTheChainOfAWorkshopNone)
{
    // Boards one link before and after: the sawmill leads, the stores follow the producers in the tab of the goods
    goods::resetChoice();
    goods::toggleGood(GoodType::Boards);
    chain::setTab(chain::Tab::Goods);
    const std::vector<goods::ChainPlace>& boards = goodsPanel::getChainTypes();
    const auto isStore = [](const goods::ChainPlace& place) { return place.role == ChainRole::Store; };
    BOOST_TEST_REQUIRE(helpers::countIf(boards, isStore) == 1);
    const auto store = std::find_if(boards.begin(), boards.end(), isStore);
    BOOST_TEST((store->type == BuildingType::Storehouse));
    BOOST_TEST(std::all_of(boards.begin(), store, [](const goods::ChainPlace& place) { return place.stage <= 0; }));
    BOOST_TEST(std::all_of(store + 1, boards.end(), [](const goods::ChainPlace& place) { return place.stage > 0; }));
    BOOST_TEST(helpers::containsIf(boards, [](const goods::ChainPlace& place) {
        return place.type == BuildingType::Sawmill && place.role == ChainRole::Producer;
    }));
    // The chain of the chosen sawmill has no stores
    const std::vector<goods::ChainPlace> sawmill =
      chain::getTypes(chain::Choice{{GoodType::Boards}, {BuildingType::Sawmill}, false}, {1, 1});
    BOOST_TEST(!helpers::containsIf(sawmill, isStore));
    goods::resetChoice();
}

BOOST_AUTO_TEST_CASE(EachTabKeepsItsChoiceWhileTheOtherOneIsShown)
{
    chain::reset();
    goods::resetChoice();
    farView::clearChosenWorkshops();
    goods::toggleGood(GoodType::Boards);
    // The tab of the workshops starts without a choice: the whole road network
    chain::setTab(chain::Tab::Workshops);
    BOOST_TEST(chain::getChoice().isEmpty());
    farView::chooseWorkshop(BuildingType::Sawmill);
    BOOST_TEST((chain::getChoice().middle == std::vector<BuildingType>{BuildingType::Sawmill}));
    BOOST_TEST((chain::getChoice().goods == std::vector<GoodType>{GoodType::Boards}));
    BOOST_TEST(!chain::getChoice().hasStores);
    // Back to the goods: the boards again, with the stores
    chain::setTab(chain::Tab::Goods);
    BOOST_TEST((chain::getChoice().goods == std::vector<GoodType>{GoodType::Boards}));
    BOOST_TEST(chain::getChoice().middle.empty());
    BOOST_TEST(chain::getChoice().hasStores);
    // A new game forgets both and shows the goods
    chain::setTab(chain::Tab::Workshops);
    chain::reset();
    BOOST_TEST((chain::getTab() == chain::Tab::Goods));
    BOOST_TEST(chain::getChoice(chain::Tab::Goods).isEmpty());
    BOOST_TEST(chain::getChoice(chain::Tab::Workshops).isEmpty());
}

BOOST_AUTO_TEST_CASE(TheEconomyViewOpensWithTheProductivityOfAllInTheTabOfTheGoods)
{
    chain::reset();
    BOOST_TEST((chain::getTab() == chain::Tab::Goods));
    BOOST_TEST(farView::showsAllProductivity());
    // Turned off, it stays off in both tabs until the view is left
    farView::setAllProductivity(false);
    chain::setTab(chain::Tab::Workshops);
    BOOST_TEST(!farView::showsAllProductivity());
    chain::setTab(chain::Tab::Goods);
    BOOST_TEST(!farView::showsAllProductivity());
    // Left in the tab of the workshops without a choice: the goods again, with the productivity
    chain::setTab(chain::Tab::Workshops);
    chain::leave();
    BOOST_TEST(farView::showsAllProductivity());
    BOOST_TEST((chain::getTab() == chain::Tab::Goods));
    // A choice comes back with its tab
    farView::chooseWorkshop(BuildingType::Sawmill);
    chain::setTab(chain::Tab::Workshops);
    farView::setAllProductivity(false);
    chain::leave();
    BOOST_TEST(farView::showsAllProductivity());
    BOOST_TEST((chain::getTab() == chain::Tab::Workshops));
    BOOST_TEST(farView::isChosenWorkshop(BuildingType::Sawmill));
    chain::reset();
}

BOOST_AUTO_TEST_CASE(BothTabsHaveTheButtonOfTheProductivityOfAllWithoutMakingTheWindowHigher)
{
    const std::vector<goods::ChainPlace> few(2, goods::ChainPlace{});
    for(const Extent screen : {Extent(1280, 800), Extent(1828, 1028)})
    {
        const economyWindow::Layout window = getWindow(screen, chain::Tab::Goods);
        BOOST_TEST_REQUIRE(window.goods.allButton.has_value());
        BOOST_TEST_REQUIRE(window.goods.chainHint.has_value());
        const Rect& button = *window.goods.allButton;
        // Under the goods and the hint, over the foot
        BOOST_TEST(window.goods.cells.back().rect.bottom <= window.goods.chainHint->top);
        BOOST_TEST(window.goods.chainHint->bottom <= button.top);
        BOOST_TEST(button.bottom <= window.distributionButton.top);
        const economyWindow::Hit hit = economyWindow::getHit(window, panels::getCentre(button));
        BOOST_TEST(hit.goods.isAllButton);
        BOOST_TEST(!hit.goods.good);
        // The smallest chain needs more room, the other tab has the button as well
        const economyWindow::Layout chosen = getWindow(screen, chain::Tab::Goods, few);
        BOOST_TEST(!chosen.goods.allButton.has_value());
        BOOST_TEST(window.frame.getSize().y <= chosen.frame.getSize().y);
        BOOST_TEST(getWindow(screen, chain::Tab::Workshops).workshops.allButton.has_value());
    }
}

BOOST_AUTO_TEST_CASE(OnlyMilitaryBuildingsThatTakeCoinsConsumeThem)
{
    BOOST_TEST(goods::takesCoins(false, 0));
    BOOST_TEST(!goods::takesCoins(true, 0));
    BOOST_TEST(goods::takesCoins(true, 2));
}

BOOST_AUTO_TEST_CASE(TheDepthOfTheChainIsSetInTheTitleBarOfTheWindow)
{
    // The stops from the left: before the middle -2, -1, 0, the building, after it 0, 1, 2
    const std::vector<int> numbers = {-2, -1, 0, 0, 1, 2};
    for(const Extent screen : {Extent(1280, 800), Extent(1024, 600), Extent(1828, 1028)})
    {
        for(const chain::Tab tab : {chain::Tab::Goods, chain::Tab::Workshops})
        {
            const economyWindow::Layout layout = getWindow(screen, tab);
            BOOST_TEST_REQUIRE(layout.depth.stops.size() == 2 * (goods::MAX_DEPTH + 1));
            BOOST_TEST(layout.frame.bottom <= static_cast<int>(screen.y));
            // The depth stands under the heading, over the tabs
            BOOST_TEST(layout.heading.bottom <= layout.depth.building.top);
            BOOST_TEST(layout.depth.building.bottom <= layout.tabs[0].top);
            for(size_t i = 0; i < layout.depth.stops.size(); i++)
            {
                const chainDepth::Stop& stop = layout.depth.stops[i];
                BOOST_TEST(chainDepth::getNumber(stop) == numbers[i]);
                BOOST_TEST(stop.isUp == (i <= goods::MAX_DEPTH));
                // The building stands between the two sides
                if(stop.isUp)
                    BOOST_TEST(stop.rect.right <= layout.depth.building.left);
                else
                    BOOST_TEST(stop.rect.left >= layout.depth.building.right);
                BOOST_TEST(stop.rect.left >= layout.frame.left);
                BOOST_TEST(stop.rect.right <= layout.frame.right);
                const Position centre = stop.rect.getOrigin() + Position(stop.rect.getSize() / 2u);
                const economyWindow::Hit hit = economyWindow::getHit(layout, centre);
                BOOST_TEST_REQUIRE(hit.depth.has_value());
                BOOST_TEST(hit.depth->isUp == stop.isUp);
                BOOST_TEST(hit.depth->links == stop.links);
            }
        }
    }
    // At first only the middle is chosen, on both sides of the building
    BOOST_TEST(reg::entry(reg::Key::far_view_goods_up).defaultValue == 0);
    BOOST_TEST(reg::entry(reg::Key::far_view_goods_down).defaultValue == 0);
    const chainDepth::Layout depth = getWindow(Extent(1280, 800), chain::Tab::Goods).depth;
    std::vector<int> chosen;
    for(const chainDepth::Stop& stop : depth.stops)
    {
        if(chainDepth::isChosen(stop, goods::getParams().depth))
            chosen.push_back(chainDepth::getNumber(stop));
    }
    BOOST_TEST((chosen == std::vector<int>{0, 0}));
    // A click on a stop chooses its depth on its side only
    chainDepth::choose(depth.stops.front());
    chainDepth::choose(depth.stops[goods::MAX_DEPTH + 1]);
    BOOST_TEST((goods::getParams().depth == goods::Depth{2, 0}));
    reg::set(reg::Key::far_view_goods_up, 0);
    reg::set(reg::Key::far_view_goods_down, 0);
}

BOOST_AUTO_TEST_CASE(TheBuildingOfTheChainControlIsTheProducerOfOneGoodTheLeadOfOneCategoryElseTheHeadquarters)
{
    const auto all = [](BuildingType) { return true; };
    const auto base = [&all](const std::vector<GoodType>& goods) { return chainDepth::getBaseBuilding(goods, all); };
    // Nothing shown: the headquarters; one good: its first producer
    BOOST_TEST((base({}) == BuildingType::Headquarters));
    BOOST_TEST((base({GoodType::Bread}) == BuildingType::Bakery));
    BOOST_TEST((base({GoodType::Boards}) == BuildingType::Sawmill));
    // Several goods, even with a producer in common: the headquarters, where all chains meet
    BOOST_TEST((base({GoodType::Axe, GoodType::Saw}) == BuildingType::Headquarters));
    BOOST_TEST((base({GoodType::Flour, GoodType::Bread}) == BuildingType::Headquarters));
    // Just the goods of a category: its lead building, which makes one of them
    for(unsigned i = 0; i < goods::NUM_CATEGORIES; i++)
    {
        const auto category = static_cast<goods::Category>(i);
        const std::vector<GoodType> ofCategory = goods::getGoodsOf(category);
        const std::optional<BuildingType> lead = chainDepth::getLeadBuilding(category);
        if(!lead)
        {
            BOOST_TEST((base(ofCategory) == BuildingType::Headquarters));
            continue;
        }
        BOOST_TEST((base(ofCategory) == *lead));
        BOOST_TEST(helpers::containsIf(ofCategory, [&](const GoodType good) {
            return goods::getRole(good, *lead, goods::Depth{}) == ChainRole::Producer;
        }));
    }
    BOOST_TEST(!chainDepth::getLeadBuilding(goods::Category::Other));
    // Two categories: the headquarters
    std::vector<GoodType> twoCategories = goods::getGoodsOf(goods::Category::BuildingMaterials);
    for(const GoodType good : goods::getGoodsOf(goods::Category::Food))
        twoCategories.push_back(good);
    BOOST_TEST((base(twoCategories) == BuildingType::Headquarters));
    // Never a building without a picture: else the headquarters
    const auto withoutWine = [](const BuildingType type) {
        return type != BuildingType::Vineyard && type != BuildingType::Winery && type != BuildingType::Farm;
    };
    BOOST_TEST((chainDepth::getBaseBuilding({GoodType::Wine}, withoutWine) == BuildingType::Headquarters));
    BOOST_TEST((chainDepth::getBaseBuilding(goods::getGoodsOf(goods::Category::Food), withoutWine)
                == BuildingType::Headquarters));
    // Its engraving leaves the free and the dark parts of the picture out and takes its bright parts in full
    BOOST_TEST(chainDepth::getEngravingAlpha(0) == 0u);
    BOOST_TEST(chainDepth::getEngravingAlpha(100) == 0u);
    BOOST_TEST(chainDepth::getEngravingAlpha(255) == 255u);
    BOOST_TEST(chainDepth::getEngravingAlpha(150) < chainDepth::getEngravingAlpha(170));
    // Enlarged, the engraving keeps the pixels of the shape and turns the hard step between them into a smooth one
    graphicsMod::chronicleGhosts::Picture shape;
    shape.width = 2;
    shape.height = 1;
    shape.alpha = {0, 255};
    const graphicsMod::chronicleGhosts::Picture same = chainDepth::makeEngraving(shape, 1);
    BOOST_TEST((same.alpha == std::vector<uint8_t>{0, 255}));
    constexpr unsigned factor = 4;
    const graphicsMod::chronicleGhosts::Picture enlarged = chainDepth::makeEngraving(shape, factor);
    BOOST_TEST_REQUIRE(enlarged.width == shape.width * factor);
    BOOST_TEST_REQUIRE(enlarged.height == shape.height * factor);
    BOOST_TEST(enlarged.alpha.front() == 0u);
    BOOST_TEST(enlarged.alpha[factor * 2 - 1] == 255u);
    bool hasStepBetween = false;
    for(unsigned x = 1; x < enlarged.width; x++)
    {
        BOOST_TEST(enlarged.alpha[x - 1] <= enlarged.alpha[x]);
        hasStepBetween = hasStepBetween || (enlarged.alpha[x] > 0u && enlarged.alpha[x] < 255u);
    }
    BOOST_TEST(hasStepBetween);
}

BOOST_AUTO_TEST_CASE(EachGameStartsWithoutAView)
{
    reg::set(reg::Key::far_view, 1);
    choose(farView::View::Military);
    goods::toggleGood(GoodType::Ham);
    farView::chooseWorkshop(BuildingType::Farm);
    reg::set(reg::Key::far_view_goods, 5);
    reg::set(reg::Key::far_view_goods_category, 2);
    farView::switcher::startGame(true);
    BOOST_TEST((farView::current() == farView::View::Off));
    BOOST_TEST(farView::sitesShown());
    // Nothing is chosen: the goods and roads view shows the whole network
    BOOST_TEST(goods::getGoods().empty());
    BOOST_TEST(reg::value(reg::Key::far_view_goods) == static_cast<int>(goods::NO_GOOD));
    BOOST_TEST(reg::value(reg::Key::far_view_goods_category) == 0);
    BOOST_TEST(!farView::hasChosenWorkshops());
    reset();
}

BOOST_AUTO_TEST_CASE(TabSwitchesTheViewsOnlyOnTheGameScreen)
{
    reg::set(reg::Key::far_view, 1);
    choose(farView::View::Off);
    KeyEvent tab(KeyType::Tab);
    BOOST_TEST(farView::switcher::onKeyDown(tab, true));
    BOOST_TEST((farView::current() == farView::after(farView::View::Off)));
    tab.shift = true;
    BOOST_TEST(farView::switcher::onKeyDown(tab, true));
    BOOST_TEST((farView::current() == farView::View::Off));
    // A window has the keys (a chat, fields to move between), or the system switches windows with Alt+Tab
    BOOST_TEST(!farView::switcher::onKeyDown(tab, false));
    tab.shift = false;
    tab.alt = true;
    BOOST_TEST(!farView::switcher::onKeyDown(tab, true));
    BOOST_TEST((farView::current() == farView::View::Off));
    reset();
}

BOOST_AUTO_TEST_CASE(TheAllKeyHidesTheViewsWithTheNewLookAndBringsThemBack)
{
    reg::set(reg::Key::far_view, 1);
    choose(farView::View::Military);
    militaryPlan::chooseType(BuildingType::Fortress);
    // The all key (F5) hides the new look: no view, no switch and no window, the building sites as in the original
    graphicsMod::uiTheme::setShown(false);
    BOOST_TEST(!farView::isEnabled());
    BOOST_TEST(!farView::showsView());
    BOOST_TEST(!farView::showsPlanLook());
    BOOST_TEST(farView::showsConstructionAid());
    BOOST_TEST(!farView::switcher::isShown());
    for(const farView::View view : farView::ALL_VIEWS)
    {
        reg::set(reg::Key::far_view_mode, static_cast<int>(view));
        BOOST_TEST(!economyWindow::isShown());
        BOOST_TEST(!sidePanel::isShown());
        BOOST_TEST(!militaryPanel::isShown());
    }
    reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Military));
    KeyEvent key(KeyType::Char);
    key.c = farView::switcher::KEY;
    BOOST_TEST(!farView::switcher::onKeyDown(key, true));
    BOOST_TEST(!farView::switcher::onKeyDown(KeyEvent(KeyType::Tab), true));
    // Back with the new look: the same view with the same choice
    graphicsMod::uiTheme::setShown(true);
    BOOST_TEST((farView::current() == farView::View::Military));
    BOOST_TEST(militaryPanel::isShown());
    BOOST_TEST(militaryPlan::getChoice().hasType(BuildingType::Fortress));
    militaryPlan::clearChoice();
    reset();
}

BOOST_AUTO_TEST_CASE(TheWindowOfTheGoodsHoldsAllGoodsByTheirCategoriesOnTheScreen)
{
    for(const Extent screen : {Extent(1280, 800), Extent(1920, 1080), Extent(1024, 600)})
    {
        const economyWindow::Layout window = getWindow(screen, chain::Tab::Goods);
        const goodsPanel::Layout& layout = window.goods;
        BOOST_TEST(layout.cells.size() == goods::GOODS.size());
        BOOST_TEST(layout.headings.size() == goods::NUM_CATEGORIES);
        // Floating off every edge of the screen
        BOOST_TEST(window.frame.left > 0);
        BOOST_TEST(window.frame.top > 0);
        BOOST_TEST(window.frame.bottom <= static_cast<int>(screen.y));
        // At the left edge, so the map stays free in the middle
        BOOST_TEST(window.frame.right < static_cast<int>(screen.x) / 2);
        for(size_t i = 0; i < layout.cells.size(); i++)
        {
            const goodsPanel::Cell& cell = layout.cells[i];
            if(i > 0)
                BOOST_TEST((goods::getCategory(layout.cells[i - 1].good) <= goods::getCategory(cell.good)));
            const Position centre = cell.rect.getOrigin() + Position(cell.rect.getSize() / 2u);
            const economyWindow::Hit hit = economyWindow::getHit(window, centre);
            BOOST_TEST(hit.isInside);
            BOOST_TEST((hit.goods.good == cell.good));
        }
        for(const goodsPanel::Heading& heading : layout.headings)
        {
            const Position centre = heading.rect.getOrigin() + Position(heading.rect.getSize() / 2u);
            BOOST_TEST((economyWindow::getHit(window, centre).goods.category == heading.category));
        }
        // The weapons and the other goods, each of at most half a row, share one row
        const goodsPanel::Heading& weapons = layout.headings[static_cast<unsigned>(goods::Category::Weapons)];
        const goodsPanel::Heading& other = layout.headings[static_cast<unsigned>(goods::Category::Other)];
        BOOST_TEST(weapons.rect.top == other.rect.top);
        BOOST_TEST(weapons.rect.right <= other.rect.left);
        const economyWindow::Hit outside =
          economyWindow::getHit(window, Position(window.frame.left - 1, window.frame.top));
        BOOST_TEST(!outside.isInside);
        BOOST_TEST(!outside.goods.good);
        BOOST_TEST(!outside.goods.category);
    }
}

BOOST_AUTO_TEST_CASE(TheWindowOfTheEconomyFitsTheScreenWithTheTallestChain)
{
    // As many buildings of the chain as types: the tab of the goods reaches the bottom of what the screen allows
    const std::vector<goods::ChainPlace> longest(getAllTypes().size(), goods::ChainPlace{});
    for(const chain::Tab tab : {chain::Tab::Goods, chain::Tab::Workshops})
    {
        // 1280 x 800 keeps the margins of the screen, 1024 x 600 fits with the low foot
        BOOST_TEST(getWindow(Extent(1280, 800), tab, longest).frame.getSize().y
                   <= static_cast<unsigned>(800 - 2 * panels::SCREEN_MARGIN));
        const economyWindow::Layout low = getWindow(Extent(1024, 600), tab, longest);
        BOOST_TEST(low.frame.getSize().y <= 600u);
        BOOST_TEST(low.frame.top >= 0);
        // On the low screen the button of the statistics joins the row of the other two
        BOOST_TEST(low.statisticsButton.top == low.transportButton.top);
        BOOST_TEST(low.transportButton.right < low.statisticsButton.left);
        BOOST_TEST(low.statisticsButton.right <= low.frame.right);
    }
    // 1280 x 800 has room for the hint and the button of the productivity of all, and three rows of the chain
    const economyWindow::Layout workshops = getWindow(Extent(1280, 800), chain::Tab::Workshops);
    BOOST_TEST(workshops.workshops.hint.has_value());
    BOOST_TEST(workshops.workshops.allButton.has_value());
    BOOST_TEST(getWindow(Extent(1280, 800), chain::Tab::Goods, longest).goods.chainCells.size() >= 6u);
    // The depth of the chain keeps clear of the line under the heading, as far in both tabs and on a low screen
    for(const Extent screen : {Extent(1280, 800), Extent(1024, 600)})
    {
        for(const chain::Tab tab : {chain::Tab::Goods, chain::Tab::Workshops})
        {
            const economyWindow::Layout window = getWindow(screen, tab, longest);
            BOOST_TEST(window.depth.building.top - window.heading.bottom >= 8);
        }
    }
}

BOOST_AUTO_TEST_CASE(TheWindowOfTheEconomyOpensInTheMiddleAndKeepsItsTopWhileItIsOpen)
{
    const std::vector<goods::ChainPlace> longest(getAllTypes().size(), goods::ChainPlace{});
    const std::vector<goods::ChainPlace> few(4, goods::ChainPlace{});
    for(const Extent screen : {Extent(1280, 800), Extent(1828, 1028), Extent(1920, 1080)})
    {
        const int lowestBottom = static_cast<int>(screen.y) - panels::SCREEN_MARGIN;
        panels::OpenTop openTop;
        const auto getOpen = [&](const chain::Tab tab, const std::vector<goods::ChainPlace>& chainTypes) {
            return economyWindow::getLayout(screen, tab, getAllTypes(), chainTypes, graphicsMod::farView::WindowPlace(),
                                            openTop);
        };
        // It opens as the window of the military view: as much free over it as under it
        const economyWindow::Layout opened = getOpen(chain::Tab::Goods, few);
        BOOST_TEST(std::abs(opened.frame.top - (static_cast<int>(screen.y) - opened.frame.bottom)) <= 1);
        openTop.open(screen, opened.frame.getSize());
        // Less in it: the top and the tabs stay
        const economyWindow::Layout empty = getOpen(chain::Tab::Goods, {});
        BOOST_TEST(empty.frame.getSize().y < opened.frame.getSize().y);
        BOOST_TEST((empty.tabs == opened.tabs));
        openTop.open(screen, empty.frame.getSize());
        // More in it: up only as far as it needs room over the bottom margin
        const economyWindow::Layout higher = getOpen(chain::Tab::Goods, longest);
        BOOST_TEST(higher.frame.bottom <= lowestBottom);
        BOOST_TEST(higher.frame.top <= opened.frame.top);
        if(higher.frame.top < opened.frame.top)
            BOOST_TEST(higher.frame.bottom == lowestBottom);
        openTop.open(screen, higher.frame.getSize());
        // ...and there it stays when the tab or the choice changes back
        BOOST_TEST((getOpen(chain::Tab::Goods, few).tabs == higher.tabs));
        BOOST_TEST((getOpen(chain::Tab::Goods, {}).tabs == higher.tabs));
        // Opened anew it stands in the middle again
        openTop.close();
        BOOST_TEST((getOpen(chain::Tab::Goods, few).tabs == opened.tabs));
        // Another size of the screen: in the middle of that one
        openTop.open(Extent(1024, 600), Extent(economyWindow::WIDTH, 300));
        BOOST_TEST((getOpen(chain::Tab::Goods, few).tabs == opened.tabs));
    }
}

BOOST_AUTO_TEST_CASE(TheWindowOfTheTransportAndTheDistributionFoldsOutOfTheEconomyWindow)
{
    choose(farView::View::Economy);
    BOOST_TEST_REQUIRE(economyWindow::isShown());
    // Closed at first, it takes no room of the map
    BOOST_TEST(!sidePanel::isOpen());
    BOOST_TEST(!sidePanel::isShown());
    sidePanel::setOpen(true);
    BOOST_TEST(sidePanel::isShown());
    // Open, it is shown only with the economy window and keeps open while the view changes
    choose(farView::View::Military);
    BOOST_TEST(!sidePanel::isShown());
    choose(farView::View::Economy);
    BOOST_TEST(sidePanel::isShown());
    for(const Extent screen : {Extent(1280, 800), Extent(1828, 1028), Extent(1024, 600)})
    {
        const economyWindow::Layout window = getWindow(screen, chain::Tab::Goods);
        // The buttons of the distribution and of the transport order side by side under the tab
        const Rect& button = window.transportButton;
        const Rect& distributionButton = window.distributionButton;
        BOOST_TEST(distributionButton.left >= window.frame.left);
        BOOST_TEST(distributionButton.right < button.left);
        BOOST_TEST(distributionButton.top == button.top);
        BOOST_TEST(button.right <= window.frame.right);
        BOOST_TEST(button.top >= window.goods.cells.back().rect.bottom);
        const economyWindow::Hit hit =
          economyWindow::getHit(window, button.getOrigin() + Position(button.getSize() / 2u));
        BOOST_TEST(hit.isInside);
        BOOST_TEST(hit.isTransportButton);
        BOOST_TEST(!hit.isDistributionButton);
        BOOST_TEST(!hit.isStatisticsButton);
        BOOST_TEST(!hit.goods.good);
        BOOST_TEST(!hit.depth);
        const economyWindow::Hit distributionHit =
          economyWindow::getHit(window, distributionButton.getOrigin() + Position(distributionButton.getSize() / 2u));
        BOOST_TEST(distributionHit.isDistributionButton);
        BOOST_TEST(!distributionHit.isTransportButton);
        // Under them or beside them on a low screen the button of the statistics
        const Rect& statistics = window.statisticsButton;
        BOOST_TEST((statistics.top >= button.bottom || statistics.top == button.top));
        BOOST_TEST(statistics.bottom <= window.frame.bottom);
        if(statistics.top >= button.bottom)
            BOOST_TEST(statistics.left - window.frame.left == window.frame.right - statistics.right);
        const economyWindow::Hit statisticsHit =
          economyWindow::getHit(window, statistics.getOrigin() + Position(statistics.getSize() / 2u));
        BOOST_TEST(statisticsHit.isInside);
        BOOST_TEST(statisticsHit.isStatisticsButton);
        BOOST_TEST(!statisticsHit.isTransportButton);
        // The cross sits in the top left corner of the window beside it as in the windows of the game, clear of its
        // tabs
        const sidePanel::Layout side = sidePanel::getLayout(screen, transportOrder::getHeight(15));
        const Rect& cross = side.closeButton;
        BOOST_TEST(cross.left >= side.frame.left);
        BOOST_TEST(cross.left < side.content.left + static_cast<int>(cross.getSize().x));
        BOOST_TEST(cross.top >= side.frame.top);
        BOOST_TEST(cross.bottom <= side.content.top);
        BOOST_TEST(side.heading.left >= cross.right);
        BOOST_TEST(side.heading.right <= side.frame.right);
        BOOST_TEST(side.heading.bottom <= side.content.top);
    }
    sidePanel::setOpen(false);
    BOOST_TEST(!sidePanel::isShown());
    reset();
}

BOOST_AUTO_TEST_CASE(TheChainsOfACategoryKeepThePlaceNearestTheHeart)
{
    goods::PlaceTable into;
    goods::PlaceTable from;
    into[BuildingType::Mill] = goods::ChainPlace{ChainRole::Consumer, BuildingType::Mill, 1};
    from[BuildingType::Mill] = goods::ChainPlace{ChainRole::Producer, BuildingType::Mill, 0};
    into[BuildingType::Bakery] = goods::ChainPlace{ChainRole::Producer, BuildingType::Bakery, 0};
    from[BuildingType::Farm] = goods::ChainPlace{ChainRole::Supplier, BuildingType::Farm, -1};
    goods::mergePlaces(into, from);
    BOOST_TEST((into[BuildingType::Mill].role == ChainRole::Producer));
    BOOST_TEST((into[BuildingType::Bakery].role == ChainRole::Producer));
    BOOST_TEST((into[BuildingType::Farm].role == ChainRole::Supplier));
    BOOST_TEST((into[BuildingType::Well].role == ChainRole::None));
}

BOOST_AUTO_TEST_CASE(OnlyTheOwnWaresOfTheChosenGoodsAreLit)
{
    goods::resetPicked();
    chain::setTab(chain::Tab::Goods);
    reg::set(reg::Key::far_view_goods_category, 0);
    reg::set(reg::Key::far_view_goods, 5); // bread
    BOOST_TEST(chain::isLit(0, 0, GoodType::Bread));
    BOOST_TEST(!chain::isLit(0, 1, GoodType::Bread));
    BOOST_TEST(!chain::isLit(0, 0, GoodType::Fish));
    BOOST_TEST(!chain::isLit(0, 0, std::nullopt));
    goods::toggleCategory(goods::Category::Food);
    BOOST_TEST(chain::isLit(0, 0, GoodType::Fish));
    BOOST_TEST(!chain::isLit(0, 0, GoodType::Boards));
    goods::choose(0);
}

namespace {
/// Keeps the game commands instead of sending them
struct RecordingFactory : GameCommandFactory
{
    std::vector<gc::GameCommandPtr> commands;
    bool addGC(gc::GameCommandPtr gc) override
    {
        commands.push_back(std::move(gc));
        return true;
    }
};

/// The bytes of a command as the network and the replay take it
std::vector<uint8_t> serialize(const gc::GameCommand& gc)
{
    Serializer ser;
    gc.serialize(ser);
    return std::vector<uint8_t>(ser.getData(), ser.getData() + ser.getLength());
}

/// The order of the standard priorities: each group on the place of its own priority
TransportOrders getStandardOrder()
{
    TransportOrders order;
    for(unsigned i = 0; i < order.size(); i++)
        order[i] = static_cast<uint8_t>(i);
    return order;
}

/// The bytes of the command the transport window sends for this order
std::vector<uint8_t> getTransportCommand(const TransportOrders& order)
{
    RecordingFactory factory;
    factory.ChangeTransport(order);
    BOOST_TEST_REQUIRE(factory.commands.size() == 1u);
    return serialize(*factory.commands.front());
}
} // namespace

BOOST_AUTO_TEST_CASE(TheListOfTheTransportOrderLeavesOutTheLeatherOnlyWithoutItsAddon)
{
    const uint8_t leather = STD_TRANSPORT_PRIO[GoodType::Leather];
    const TransportOrders standard = getStandardOrder();
    const transportOrder::Order withLeather = transportOrder::getShownOrder(standard, true);
    BOOST_TEST(withLeather == transportOrder::Order(standard.begin(), standard.end()));
    BOOST_TEST((transportOrder::toTransmitted(withLeather, true) == standard));

    const transportOrder::Order withoutLeather = transportOrder::getShownOrder(standard, false);
    BOOST_TEST(withoutLeather.size() == standard.size() - 1u);
    BOOST_TEST((std::find(withoutLeather.begin(), withoutLeather.end(), leather) == withoutLeather.end()));
    // Sent with the leather last, as the transport window does
    const TransportOrders sent = transportOrder::toTransmitted(withoutLeather, false);
    BOOST_TEST(sent.back() == leather);
    BOOST_TEST((transportOrder::getShownOrder(sent, false) == withoutLeather));
}

BOOST_AUTO_TEST_CASE(AMovedEntryGoesIntoTheGapAndTheOthersKeepTheirOrder)
{
    const transportOrder::Order order = {0, 1, 2, 3, 4};
    BOOST_TEST((transportOrder::getMoved(order, 3, 0) == transportOrder::Order{3, 0, 1, 2, 4}));
    BOOST_TEST((transportOrder::getMoved(order, 3, 2) == transportOrder::Order{0, 1, 3, 2, 4}));
    BOOST_TEST((transportOrder::getMoved(order, 1, 4) == transportOrder::Order{0, 2, 3, 1, 4}));
    BOOST_TEST((transportOrder::getMoved(order, 1, 5) == transportOrder::Order{0, 2, 3, 4, 1}));
    // The gaps right before and after the entry leave it where it is
    BOOST_TEST(!transportOrder::getMoved(order, 2, 2));
    BOOST_TEST(!transportOrder::getMoved(order, 2, 3));
    // The list shows the dragged entry on the place it goes to
    for(unsigned from = 0; from < order.size(); from++)
    {
        for(unsigned slot = 0; slot <= order.size(); slot++)
        {
            const unsigned place = transportOrder::getDropPlace(from, slot);
            const transportOrder::Order moved = transportOrder::getMoved(order, from, slot).value_or(order);
            BOOST_TEST(moved[place] == order[from]);
        }
    }
}

BOOST_AUTO_TEST_CASE(TheListOfTheTransportOrderStandsInTheWindowBesideTheEconomyWindow)
{
    for(const Extent screen : {Extent(1280, 800), Extent(1920, 1080), Extent(1024, 600)})
    {
        const Rect panel = economyWindow::getFrame(screen);
        const farView::switcher::Layout switchLayout = farView::switcher::getLayout(screen.x);
        for(const unsigned numEntries : {14u, 15u})
        {
            const sidePanel::Layout side = sidePanel::getLayout(screen, transportOrder::getHeight(numEntries));
            // At the right of the economy window, both at the left of the screen, the tops in one line where the
            // switch of the views leaves the room, and off the bottom edge
            BOOST_TEST(side.frame.left == panel.right + panels::GAP);
            BOOST_TEST(side.frame.right < static_cast<int>(screen.x) / 2 + static_cast<int>(screen.x) / 4);
            BOOST_TEST(side.frame.top >= panel.top);
            // (beside the switch, not under it, the list may reach as high as the window at the left)
            BOOST_TEST((side.frame.top > switchLayout.label.bottom || side.frame.right < switchLayout.label.left));
            BOOST_TEST(side.frame.bottom <= static_cast<int>(screen.y) - panels::SCREEN_MARGIN);
            BOOST_TEST(side.heading.bottom <= side.content.top);
            BOOST_TEST(side.standardButton.top >= side.content.bottom);
            BOOST_TEST(side.standardButton.bottom < side.frame.bottom);

            const transportOrder::Layout layout = transportOrder::getLayout(side.content, numEntries);
            BOOST_TEST_REQUIRE(layout.rows.size() == numEntries);
            for(unsigned i = 0; i < numEntries; i++)
            {
                const Rect& row = layout.rows[i];
                BOOST_TEST(row.top >= side.content.top);
                BOOST_TEST(row.bottom <= side.content.bottom);
                BOOST_TEST(row.bottom < side.frame.bottom);
                const Position centre = row.getOrigin() + Position(row.getSize() / 2u);
                BOOST_TEST((transportOrder::getRowAt(layout, centre) == i));
                // The upper half of an entry points to the gap above it, the lower to the one below
                BOOST_TEST(transportOrder::getSlotAt(layout, Position(centre.x, row.top + 1)) == i);
                BOOST_TEST(transportOrder::getSlotAt(layout, Position(centre.x, row.bottom - 1)) == i + 1);
            }
            BOOST_TEST(!transportOrder::getRowAt(layout, side.frame.getOrigin()));
            BOOST_TEST(transportOrder::getSlotAt(layout, Position(0, -1000)) == 0u);
            BOOST_TEST(transportOrder::getSlotAt(layout, Position(0, 10000)) == numEntries);
        }
    }
}

BOOST_AUTO_TEST_CASE(DroppingADraggedEntrySendsTheNewOrderAsTheTransportWindowDoes)
{
    for(const bool hasLeather : {true, false})
    {
        RecordingFactory factory;
        TransportOrders current = getStandardOrder();
        transportOrder::Drag drag;
        // The fifth group to the top
        drag.begin(5, 5);
        drag.moveTo(1);
        drag.moveTo(0);
        BOOST_TEST(transportOrder::drop(drag, drag.getSlot(), factory, current, hasLeather));
        BOOST_TEST(!drag.isActive());
        transportOrder::Order expectedShown = {5, 0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14};
        if(!hasLeather)
        {
            expectedShown.erase(std::find(expectedShown.begin(), expectedShown.end(), 7));
            expectedShown.push_back(7);
        }
        TransportOrders expected;
        std::copy(expectedShown.begin(), expectedShown.end(), expected.begin());
        BOOST_TEST_REQUIRE(factory.commands.size() == 1u);
        BOOST_TEST((serialize(*factory.commands.front()) == getTransportCommand(expected)));
        // The list shows the new order at once
        BOOST_TEST((current == expected));
    }
}

BOOST_AUTO_TEST_CASE(WithoutADragThatMovesAnEntryNoCommandIsSent)
{
    RecordingFactory factory;
    const TransportOrders standard = getStandardOrder();
    TransportOrders current = standard;
    transportOrder::Drag drag;
    // A release without a press before
    BOOST_TEST(!transportOrder::drop(drag, 0, factory, current, true));
    // A press and a release on the same entry, in its upper and its lower half
    for(const unsigned slot : {3u, 4u})
    {
        drag.begin(3, 3);
        BOOST_TEST(!transportOrder::drop(drag, slot, factory, current, true));
        BOOST_TEST(!drag.isActive());
    }
    // Dragged away and back again
    drag.begin(3, 3);
    drag.moveTo(0);
    drag.moveTo(4);
    BOOST_TEST(!transportOrder::drop(drag, drag.getSlot(), factory, current, true));
    // A second release after the drop
    BOOST_TEST(!transportOrder::drop(drag, 0, factory, current, true));
    BOOST_TEST(factory.commands.empty());
    BOOST_TEST((current == standard));
}

BOOST_AUTO_TEST_CASE(TheHighlightedBuildingsHaveNoOutlineUntilSwitchedOn)
{
    BOOST_TEST(!blueprint::getParams().hasHighlightOutline);
    reg::set(reg::Key::far_view_blueprint_highlight_outline, 1);
    BOOST_TEST(blueprint::getParams().hasHighlightOutline);
    reg::set(reg::Key::far_view_blueprint_highlight_outline, 0);
}

BOOST_AUTO_TEST_CASE(OnlyTheMilitaryViewWithItsPlanShowsTheMilitaryPlan)
{
    reset();
    choose(farView::View::Military);
    BOOST_TEST(farView::showsMilitaryPlan());
    BOOST_TEST(farView::showsPlanLook());
    BOOST_TEST(!farView::showsEconomyPlan());
    reg::set(reg::Key::far_view_military_plan, 0);
    BOOST_TEST(!farView::showsMilitaryPlan());
    BOOST_TEST(!farView::showsPlanLook());
    reg::set(reg::Key::far_view_military_plan, 1);
    choose(farView::View::Economy);
    BOOST_TEST(!farView::showsMilitaryPlan());
    reg::set(reg::Key::far_view, 0);
    choose(farView::View::Military);
    BOOST_TEST(!farView::showsMilitaryPlan());
    reg::set(reg::Key::far_view_military_plan, reg::entry(reg::Key::far_view_military_plan).defaultValue);
    reset();
}

BOOST_AUTO_TEST_CASE(OnlyTheOwnMilitaryBuildingsAreHighlightedInTheMilitaryPlan)
{
    constexpr unsigned viewer = 1, other = 2;
    for(const BuildingType type : {BuildingType::Barracks, BuildingType::Guardhouse, BuildingType::Watchtower,
                                   BuildingType::Fortress, BuildingType::Catapult, BuildingType::LookoutTower})
    {
        BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, type, {}, {}));
        BOOST_TEST(!militaryPlan::isHighlighted(viewer, other, type, {}, {}));
    }
    for(const BuildingType type :
        {BuildingType::Headquarters, BuildingType::Storehouse, BuildingType::Woodcutter, BuildingType::Armory})
        BOOST_TEST(!militaryPlan::isHighlighted(viewer, viewer, type, {}, {}));
}

BOOST_AUTO_TEST_CASE(OnTheMapTableTheOwnHeadquartersIsHighlightedWhileNothingIsChosen)
{
    constexpr unsigned viewer = 1, other = 2;
    constexpr bool isMapTable = true;
    constexpr std::array<unsigned, farView::NUM_RANKS> generals = {0, 0, 0, 0, 2};
    const auto isShown = [&generals](const BuildingType type, const militaryPlan::Choice& choice,
                                     const unsigned owner) {
        return militaryPlan::isHighlighted(viewer, owner, type, generals, choice, isMapTable);
    };
    // Of the stores only the headquarters, and only the own one
    BOOST_TEST(isShown(BuildingType::Headquarters, {}, viewer));
    BOOST_TEST(!isShown(BuildingType::Headquarters, {}, other));
    BOOST_TEST(!isShown(BuildingType::HarborBuilding, {}, viewer));
    BOOST_TEST(!isShown(BuildingType::Storehouse, {}, viewer));
    BOOST_TEST(isShown(BuildingType::Fortress, {}, viewer));
    // No type of the window is the headquarters, a rank chosen finds its soldiers in it
    militaryPlan::Choice choice;
    choice.types = {BuildingType::Fortress};
    BOOST_TEST(!isShown(BuildingType::Headquarters, choice, viewer));
    choice.ranks = {4};
    BOOST_TEST(isShown(BuildingType::Headquarters, choice, viewer));
    choice = {};
    choice.ranks = {0};
    BOOST_TEST(!isShown(BuildingType::Headquarters, choice, viewer));
}

BOOST_AUTO_TEST_CASE(EachClickAddsATypeOrRankToTheChoiceOrTakesItOut)
{
    constexpr unsigned viewer = 1, other = 2;
    constexpr std::array<unsigned, farView::NUM_RANKS> generals = {0, 0, 0, 0, 2}, privates = {3, 0, 0, 0, 0};
    militaryPlan::clearChoice();
    militaryPlan::chooseType(BuildingType::Fortress);
    BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, BuildingType::Fortress, {}, militaryPlan::getChoice()));
    BOOST_TEST(!militaryPlan::isHighlighted(viewer, viewer, BuildingType::Barracks, {}, militaryPlan::getChoice()));
    // A second type adds its buildings
    militaryPlan::chooseType(BuildingType::Barracks);
    BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, BuildingType::Fortress, {}, militaryPlan::getChoice()));
    BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, BuildingType::Barracks, {}, militaryPlan::getChoice()));
    BOOST_TEST(!militaryPlan::isHighlighted(viewer, viewer, BuildingType::Guardhouse, {}, militaryPlan::getChoice()));
    // The same click again takes it out, the last one out lights all again
    militaryPlan::chooseType(BuildingType::Fortress);
    BOOST_TEST(!militaryPlan::getChoice().hasType(BuildingType::Fortress));
    BOOST_TEST(!militaryPlan::isHighlighted(viewer, viewer, BuildingType::Fortress, {}, militaryPlan::getChoice()));
    militaryPlan::chooseType(BuildingType::Barracks);
    BOOST_TEST(militaryPlan::getChoice().isEmpty());
    BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, BuildingType::Guardhouse, {}, militaryPlan::getChoice()));
    // A rank: the buildings where soldiers of it stand, the stores too, and only the own
    militaryPlan::chooseRank(4);
    const militaryPlan::Choice& choice = militaryPlan::getChoice();
    BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, BuildingType::Guardhouse, generals, choice));
    BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, BuildingType::Headquarters, generals, choice));
    BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, BuildingType::HarborBuilding, generals, choice));
    BOOST_TEST(!militaryPlan::isHighlighted(viewer, viewer, BuildingType::Guardhouse, privates, choice));
    BOOST_TEST(!militaryPlan::isHighlighted(viewer, viewer, BuildingType::Storehouse, privates, choice));
    BOOST_TEST(!militaryPlan::isHighlighted(viewer, other, BuildingType::Headquarters, generals, choice));
    BOOST_TEST(!militaryPlan::isHighlighted(viewer, viewer, BuildingType::Armory, generals, choice));
    // Types and ranks together: the union, a building of a type chosen or with soldiers of a rank chosen
    militaryPlan::chooseRank(0);
    militaryPlan::chooseType(BuildingType::Fortress);
    BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, BuildingType::Guardhouse, privates, choice));
    BOOST_TEST(militaryPlan::isHighlighted(viewer, viewer, BuildingType::Fortress, {}, choice));
    BOOST_TEST(!militaryPlan::isHighlighted(viewer, viewer, BuildingType::Guardhouse, {}, choice));
    BOOST_TEST(!militaryPlan::isHighlighted(viewer, other, BuildingType::Fortress, {}, choice));
    militaryPlan::chooseRank(4);
    militaryPlan::chooseRank(0);
    militaryPlan::chooseType(BuildingType::Fortress);
    BOOST_TEST(militaryPlan::getChoice().isEmpty());
}

BOOST_AUTO_TEST_CASE(TheWindowOfTheMilitaryViewFloatsAtTheLeftOfTheScreen)
{
    constexpr int margin = panels::SCREEN_MARGIN;
    std::array<bool, militaryPanel::NUM_SETTINGS> all{};
    all.fill(true);
    for(const Extent screen : {Extent(1280, 800), Extent(1920, 1080), Extent(1828, 1028)})
    {
        const militaryPanel::Layout layout = militaryPanel::getLayout(screen, all);
        BOOST_TEST(layout.frame.left == margin);
        BOOST_TEST(layout.frame.top >= margin);
        BOOST_TEST(layout.frame.bottom <= static_cast<int>(screen.y) - margin);
        for(const Rect& cell : layout.buildings)
            BOOST_TEST((cell.left >= layout.frame.left && cell.right <= layout.frame.right));
        BOOST_TEST_REQUIRE(layout.settings.has_value());
        BOOST_TEST(layout.settings->zones.size() == 4u);
        // The coins beside the soldiers, the statistics under the settings, all inside the window
        BOOST_TEST(layout.coinsButton.left > layout.ranks.back().right);
        BOOST_TEST(layout.coinsButton.top >= layout.ranks.back().top);
        BOOST_TEST(layout.statisticsButton.top > layout.settings->defenceNote.bottom);
        BOOST_TEST(layout.statisticsButton.bottom < layout.frame.bottom);
        BOOST_TEST((layout.coinsButton.right < layout.frame.right && layout.statisticsButton.left > layout.frame.left));
        const auto centre = [](const Rect& r) { return r.getOrigin() + Position(r.getSize() / 2u); };
        BOOST_TEST(militaryPanel::getHit(layout, centre(layout.coinsButton)).isCoins);
        BOOST_TEST(militaryPanel::getHit(layout, centre(layout.statisticsButton)).isStatistics);
        BOOST_TEST(!militaryPanel::getHit(layout, centre(layout.ranks.back())).isCoins);
    }
    // The settings the game hides have no part, the window gets shorter
    std::array<bool, militaryPanel::NUM_SETTINGS> some = all;
    some[2] = some[6] = false;
    const militaryPanel::Layout full = militaryPanel::getLayout(Extent(1280, 800), all);
    const militaryPanel::Layout less = militaryPanel::getLayout(Extent(1280, 800), some);
    BOOST_TEST_REQUIRE(less.settings.has_value());
    BOOST_TEST(!less.settings->intercept.has_value());
    BOOST_TEST(less.settings->zones.size() == 3u);
    for(const militaryPanel::ZoneRow& row : less.settings->zones)
        BOOST_TEST(row.slider.setting != 6u);
    BOOST_TEST(less.frame.getSize().y < full.frame.getSize().y);
}

BOOST_AUTO_TEST_CASE(NotesOfMoreLinesMoveTheRestOfTheWindowDownAndItStillFitsTheSmallestScreen)
{
    std::array<bool, militaryPanel::NUM_SETTINGS> all{};
    all.fill(true);
    const Extent smallest(1280, 800);
    militaryPanel::Extras extras;
    const militaryPanel::Layout single = militaryPanel::getLayout(smallest, all, extras);
    extras.noteLines = militaryPanel::NoteLines{2, 2};
    const militaryPanel::Layout broken = militaryPanel::getLayout(smallest, all, extras);
    const militaryPanel::InterceptPart& intercept = broken.settings->intercept.value();
    const auto getHeight = [](const Rect& r) { return r.getSize().y; };
    BOOST_TEST(getHeight(intercept.note) > getHeight(single.settings->intercept->note));
    BOOST_TEST(getHeight(broken.settings->defenceNote) > getHeight(single.settings->defenceNote));
    BOOST_TEST(intercept.note.bottom <= intercept.tiles.top);
    BOOST_TEST(broken.settings->defenceNote.bottom < broken.statisticsButton.top);
    BOOST_TEST(broken.statisticsButton.bottom < broken.frame.bottom);
    BOOST_TEST(broken.frame.top >= panels::SCREEN_MARGIN);
    BOOST_TEST(broken.frame.bottom <= static_cast<int>(smallest.y) - panels::SCREEN_MARGIN);
}

BOOST_AUTO_TEST_CASE(AClickOnASliderGivesTheStepUnderItAndARankMakesItTheDefender)
{
    std::array<bool, militaryPanel::NUM_SETTINGS> all{};
    all.fill(true);
    const militaryPanel::Layout layout = militaryPanel::getLayout(Extent(1280, 800), all);
    BOOST_TEST_REQUIRE(layout.settings.has_value());
    const militaryPanel::SettingsPart& part = *layout.settings;
    // The zones from the border inwards: border, centre, harbours, interior
    std::vector<unsigned> zones;
    for(const militaryPanel::ZoneRow& row : part.zones)
        zones.push_back(row.slider.setting);
    BOOST_TEST(zones == (std::vector<unsigned>{7, 5, 6, 4}), boost::test_tools::per_element());
    const militaryPanel::Slider& border = part.zones.front().slider;
    const auto at = [&](const Rect& r, const int x) { return militaryPanel::getHit(layout, Position(x, r.top + 1)); };
    // The ends of the track are 0 and the scale, a click above the track on the figures counts as on it
    BOOST_TEST(militaryPanel::getStepAt(border.track, border.track.left, 8) == 0u);
    BOOST_TEST(militaryPanel::getStepAt(border.track, border.track.right, 8) == 8u);
    BOOST_TEST(militaryPanel::getStepAt(border.track, border.track.left - 50, 8) == 0u);
    const militaryPanel::Hit right = at(border.area, border.track.right - 1);
    BOOST_TEST_REQUIRE(right.setting.has_value());
    BOOST_TEST(*right.setting == 7u);
    BOOST_TEST(right.value == 8u);
    const militaryPanel::Hit attack = at(part.attack.track, part.attack.track.left + 1);
    BOOST_TEST_REQUIRE(attack.setting.has_value());
    BOOST_TEST(*attack.setting == 3u);
    BOOST_TEST(attack.value == 0u);
    BOOST_TEST_REQUIRE(part.intercept.has_value());
    const Rect& lastTile = part.intercept->tiles;
    const militaryPanel::Hit intercept = at(lastTile, lastTile.right - 2);
    BOOST_TEST_REQUIRE(intercept.setting.has_value());
    BOOST_TEST(*intercept.setting == 2u);
    BOOST_TEST(intercept.value == 5u);
    // A rank of the primary defender sets the defence that makes it the first defender among all ranks
    for(unsigned rank = 0; rank < farView::NUM_RANKS; rank++)
    {
        const Rect& tile = part.defenceRanks[rank];
        const militaryPanel::Hit hit = at(tile, tile.left + 2);
        BOOST_TEST_REQUIRE(hit.setting.has_value());
        BOOST_TEST(*hit.setting == 1u);
        BOOST_TEST(hit.value == militaryPanel::getDefenceValue(rank));
        BOOST_TEST(militaryNotes::getDefenceRank(farView::NUM_RANKS, hit.value) == rank);
    }
    BOOST_TEST(militaryPanel::getDefenceValue(0) == 0u);
    BOOST_TEST(militaryPanel::getDefenceValue(farView::NUM_RANKS - 1) == 5u);
    BOOST_TEST(!militaryPanel::getHit(layout, Position(0, 0)).isInside);
}

BOOST_AUTO_TEST_CASE(TheCoinsOfAllAreMixedUntilAllAreAlike)
{
    BOOST_TEST((militaryPanel::getCoins({}) == militaryPanel::Coins::None));
    BOOST_TEST((militaryPanel::getCoins({true, true}) == militaryPanel::Coins::On));
    BOOST_TEST((militaryPanel::getCoins({false, false, false}) == militaryPanel::Coins::Off));
    BOOST_TEST((militaryPanel::getCoins({true, false, true}) == militaryPanel::Coins::Mixed));
}

BOOST_AUTO_TEST_CASE(TheSymbolsOfTheTroopsStandInARowOverTheBuildingTheHighestRanksFirst)
{
    constexpr float width = 10.f, step = 11.f;
    const PointF top(100.f, 50.f);
    BOOST_TEST(militaryPlan::getSymbolPlaces(top, {}, width, step).empty());
    const auto generals = militaryPlan::getSymbolPlaces(top, {0, 0, 0, 0, 9}, width, step);
    BOOST_TEST_REQUIRE(generals.size() == 9u);
    // Centred over the building, the middle one right over it, all at its top
    BOOST_TEST(generals[4].centre.x == top.x);
    BOOST_TEST(generals.front().centre.x + generals.back().centre.x == 2.f * top.x);
    for(size_t i = 0; i < generals.size(); i++)
    {
        BOOST_TEST(generals[i].rank == 4u);
        BOOST_TEST(generals[i].centre.y == top.y);
        if(i > 0)
            BOOST_TEST(generals[i].centre.x - generals[i - 1].centre.x == step);
    }
    const auto mixed = militaryPlan::getSymbolPlaces(top, {2, 0, 1, 0, 1}, width, step);
    BOOST_TEST_REQUIRE(mixed.size() == 4u);
    const std::array<unsigned, 4> ranks = {4, 2, 0, 0};
    for(size_t i = 0; i < ranks.size(); i++)
        BOOST_TEST(mixed[i].rank == ranks[i]);
}

BOOST_AUTO_TEST_CASE(OnlyTheWorkshopsViewWithItsPlanShowsTheWorkshopsPlan)
{
    for(const farView::View view : farView::ALL_VIEWS)
    {
        choose(view);
        BOOST_TEST(farView::showsEconomyPlan() == (view == farView::View::Economy));
        BOOST_TEST(economyWindow::isShown() == (view == farView::View::Economy));
    }
    choose(farView::View::Economy);
    BOOST_TEST(farView::showsPlanLook());
    // Without its plan the view shows its spots on the map only, without the views nothing of it
    reg::set(reg::Key::far_view_goods_plan, 0);
    BOOST_TEST(!farView::showsEconomyPlan());
    BOOST_TEST(!farView::showsPlanLook());
    BOOST_TEST(!economyWindow::isShown());
    reg::set(reg::Key::far_view_goods_plan, reg::entry(reg::Key::far_view_goods_plan).defaultValue);
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(!farView::showsEconomyPlan());
    BOOST_TEST(!economyWindow::isShown());
    reset();
}

BOOST_AUTO_TEST_CASE(TheWindowOfTheWorkshopsHoldsAllTypesAtTheLeftOfTheScreen)
{
    const auto& listed = iwBuildingProductivities::allIcons;
    const std::vector<BuildingType> all(listed.begin(), listed.end());
    // (without the addons of wine and leather)
    const std::vector<BuildingType> fewer(listed.begin(), listed.end() - 4);
    for(const Extent screen : {Extent(1280, 800), Extent(1920, 1080), Extent(1024, 600)})
    {
        for(const std::vector<BuildingType>& types : {all, fewer})
        {
            const economyWindow::Layout window = economyWindow::getLayout(screen, chain::Tab::Workshops, types, {});
            const economyPanel::Layout& layout = window.workshops;
            BOOST_TEST(layout.cells.size() == types.size());
            // Floating off every edge of the screen
            BOOST_TEST(window.frame.top >= 0);
            BOOST_TEST(window.frame.bottom <= static_cast<int>(screen.y));
            // At the left edge as all windows of the views, so the map stays free in the middle
            BOOST_TEST(window.frame.left == panels::SCREEN_MARGIN);
            BOOST_TEST(window.frame.right < static_cast<int>(screen.x) / 2);
            for(size_t i = 0; i < layout.cells.size(); i++)
            {
                const economyPanel::Cell& cell = layout.cells[i];
                BOOST_TEST((cell.type == types[i]));
                const Position centre = cell.rect.getOrigin() + Position(cell.rect.getSize() / 2u);
                const economyWindow::Hit hit = economyWindow::getHit(window, centre);
                BOOST_TEST(hit.isInside);
                BOOST_TEST((hit.workshops.type == cell.type));
                BOOST_TEST(!hit.workshops.isHeading);
                BOOST_TEST(cell.rect.bottom <= window.distributionButton.top);
            }
            // Two side by side in the order of the window of the productivities
            BOOST_TEST(layout.cells[1].rect.top == layout.cells[0].rect.top);
            BOOST_TEST(layout.cells[2].rect.top > layout.cells[0].rect.top);
            const Position headingCentre = layout.heading.getOrigin() + Position(layout.heading.getSize() / 2u);
            const economyWindow::Hit heading = economyWindow::getHit(window, headingCentre);
            BOOST_TEST(heading.workshops.isHeading);
            BOOST_TEST(!heading.workshops.type);
            const economyWindow::Hit outside =
              economyWindow::getHit(window, Position(window.frame.left - 1, window.frame.top));
            BOOST_TEST(!outside.isInside);
            BOOST_TEST(!outside.workshops.type);
        }
    }
}

BOOST_AUTO_TEST_CASE(TheTitleBarAndTheTabsStandOverTheTabShownAndTheFootUnderIt)
{
    for(const Extent screen : {Extent(1280, 800), Extent(1828, 1028), Extent(1024, 600)})
    {
        for(const chain::Tab tab : {chain::Tab::Goods, chain::Tab::Workshops})
        {
            const economyWindow::Layout layout = getWindow(screen, tab);
            // From the top: the heading of the chain, its depth, the tabs, the tab shown, the foot
            BOOST_TEST(layout.heading.top > layout.frame.top);
            BOOST_TEST(layout.heading.bottom <= layout.depth.building.top);
            BOOST_TEST(layout.depth.building.bottom <= layout.tabs[0].top);
            BOOST_TEST(layout.tabs[0].top == layout.tabs[1].top);
            BOOST_TEST(layout.tabs[0].right <= layout.tabs[1].left);
            const int top =
              tab == chain::Tab::Goods ? layout.goods.headings.front().rect.top : layout.workshops.heading.top;
            BOOST_TEST(layout.tabs[0].bottom <= top);
            BOOST_TEST(layout.statisticsButton.bottom <= layout.frame.bottom);
            // A click on the heading or on a tab
            BOOST_TEST(economyWindow::getHit(layout, panels::getCentre(layout.heading)).isHeading);
            for(const chain::Tab other : {chain::Tab::Goods, chain::Tab::Workshops})
            {
                const Rect& tabRect = layout.tabs[static_cast<size_t>(other)];
                const economyWindow::Hit hit = economyWindow::getHit(layout, panels::getCentre(tabRect));
                BOOST_TEST_REQUIRE(hit.tab.has_value());
                BOOST_TEST((*hit.tab == other));
            }
        }
    }
}

namespace {
/// The distribution of distributionMap: the standard value of each building
Distributions getStandardDistribution()
{
    Distributions result;
    for(unsigned i = 0; i < result.size(); i++)
        result[i] = std::get<2>(distributionMap[i]);
    return result;
}

/// The bytes of the command the distribution window sends for this distribution
std::vector<uint8_t> getDistributionCommand(const Distributions& value)
{
    RecordingFactory factory;
    factory.ChangeDistribution(value);
    BOOST_TEST_REQUIRE(factory.commands.size() == 1u);
    return serialize(*factory.commands.front());
}
} // namespace

BOOST_AUTO_TEST_CASE(TheGroupsOfTheDistributionAreThoseOfTheDistributionWindow)
{
    const std::vector<distribution::Group> all = distribution::getGroups([](BuildingType) { return false; });
    std::vector<GoodType> goods;
    unsigned lastEntry = 0;
    bool isFirst = true;
    for(const distribution::Group& group : all)
    {
        goods.push_back(group.good);
        BOOST_TEST(group.entries.size() >= 2u);
        for(const unsigned entry : group.entries)
        {
            BOOST_TEST_REQUIRE(entry < distributionMap.size());
            BOOST_TEST((std::get<0>(distributionMap[entry]) == group.good));
            BOOST_TEST((isFirst || entry > lastEntry));
            lastEntry = entry;
            isFirst = false;
        }
    }
    const std::vector<GoodType> expected = {GoodType::Fish, GoodType::Grain,  GoodType::Iron, GoodType::Coal,
                                            GoodType::Wood, GoodType::Boards, GoodType::Water};
    BOOST_TEST_REQUIRE(goods.size() >= expected.size());
    BOOST_TEST((std::vector<GoodType>(goods.begin(), goods.begin() + expected.size()) == expected));

    // Buildings not used in the game are left out, and so are groups left with a single building
    const auto isUnused = [](const BuildingType type) {
        return type == BuildingType::Charburner || type == BuildingType::Vineyard || type == BuildingType::Sawmill;
    };
    for(const distribution::Group& group : distribution::getGroups(isUnused))
    {
        BOOST_TEST((group.good != GoodType::Wood));
        BOOST_TEST(group.entries.size() >= 2u);
        for(const unsigned entry : group.entries)
            BOOST_TEST(!isUnused(std::get<1>(distributionMap[entry])));
    }
}

BOOST_AUTO_TEST_CASE(TheColumnsOfTheDistributionKeepTheOrderAndAreAsLowAsTheyCanBe)
{
    BOOST_TEST(distribution::getColumnStarts({}, 3).empty());
    BOOST_TEST((distribution::getColumnStarts({5, 5}, 3) == std::vector<unsigned>{0, 1}));
    BOOST_TEST((distribution::getColumnStarts({1, 1, 1, 1, 1, 1}, 3) == std::vector<unsigned>{0, 2, 4}));
    // A high group stands alone, the low ones share the other columns
    BOOST_TEST((distribution::getColumnStarts({9, 2, 2, 2, 2}, 2) == std::vector<unsigned>{0, 1}));
    BOOST_TEST((distribution::getColumnStarts({2, 2, 9, 2, 2}, 3) == std::vector<unsigned>{0, 2, 3}));
}

BOOST_AUTO_TEST_CASE(TheWindowOfTheDistributionShowsAllGroupsAtOnce)
{
    const std::vector<distribution::Group> all = distribution::getGroups([](BuildingType) { return false; });
    size_t numEntries = 0;
    for(const distribution::Group& group : all)
        numEntries += group.entries.size();
    // From the small screen to 4K with the interface at 210 percent, with and without a window of a view at the left
    for(const Extent screen : {Extent(1280, 800), Extent(1828, 1028)})
    {
        const int goodsRight = economyWindow::getFrame(screen).right;
        const farView::switcher::Layout switchLayout = farView::switcher::getLayout(screen.x);
        for(const std::optional<int> leftRight : {std::optional<int>(), std::optional<int>(goodsRight)})
        {
            const distribution::Layout layout = distribution::getLayout(screen, all, leftRight);
            const Rect& frame = layout.frame;
            BOOST_TEST(frame.left >= panels::SCREEN_MARGIN);
            BOOST_TEST(frame.right <= static_cast<int>(screen.x) - panels::SCREEN_MARGIN);
            BOOST_TEST(frame.top > switchLayout.label.bottom);
            BOOST_TEST(frame.bottom <= static_cast<int>(screen.y) - panels::SCREEN_MARGIN);
            if(leftRight)
                BOOST_TEST(frame.left == *leftRight + panels::GAP);
            // The cross in the top left corner, the name at its right, the button under the groups
            BOOST_TEST(layout.closeButton.left < frame.left + panels::CLOSE_SIZE);
            BOOST_TEST(layout.closeButton.top >= frame.top);
            BOOST_TEST(layout.heading.left >= layout.closeButton.right);
            BOOST_TEST(layout.heading.right <= frame.right);
            BOOST_TEST(layout.standardButton.bottom < frame.bottom);
            BOOST_TEST_REQUIRE(layout.blocks.size() == all.size());
            size_t numBars = 0;
            for(size_t g = 0; g < all.size(); g++)
            {
                const distribution::Block& block = layout.blocks[g];
                BOOST_TEST((block.good == all[g].good));
                BOOST_TEST((block.entries == all[g].entries));
                BOOST_TEST(block.heading.top > layout.heading.bottom);
                BOOST_TEST_REQUIRE(block.bars.size() == block.entries.size());
                BOOST_TEST_REQUIRE(block.percents.size() == block.entries.size());
                for(size_t i = 0; i < block.bars.size(); i++)
                {
                    const Rect& bar = block.bars[i];
                    BOOST_TEST(bar.right <= frame.right);
                    BOOST_TEST(bar.bottom <= layout.standardButton.top);
                    const Position centre = bar.getOrigin() + Position(bar.getSize() / 2u);
                    const std::optional<distribution::BarHit> hit = distribution::getBarAt(layout, centre);
                    BOOST_TEST_REQUIRE(hit.has_value());
                    BOOST_TEST(hit->entry == block.entries[i]);
                    BOOST_TEST(distribution::getValueAt(hit->bar, bar.left) == 0u);
                    BOOST_TEST(distribution::getValueAt(hit->bar, bar.right) == distribution::MAX_VALUE);
                    BOOST_TEST(distribution::getValueAt(hit->bar, centre.x) == distribution::MAX_VALUE / 2u);
                    BOOST_TEST(distribution::getValueAt(bar, bar.left - 100) == 0u);
                    BOOST_TEST(distribution::getValueAt(bar, bar.right + 100) == distribution::MAX_VALUE);
                    // The value in percent between the name and the bar
                    const Rect& percent = block.percents[i];
                    BOOST_TEST(percent.left > block.rows[i].left);
                    BOOST_TEST(percent.right < bar.left);
                    // The name at the left of a bar does not set it
                    BOOST_TEST(!distribution::getBarAt(layout, block.rows[i].getOrigin()));
                    numBars++;
                }
                // No two groups overlap
                for(size_t o = 0; o < g; o++)
                {
                    const distribution::Block& other = layout.blocks[o];
                    const bool isApart = other.rows.back().bottom <= block.heading.top
                                         || other.rows.back().right <= block.heading.left
                                         || block.rows.back().right <= other.heading.left;
                    BOOST_TEST(isApart);
                }
            }
            BOOST_TEST(numBars == numEntries);
        }
    }
}

BOOST_AUTO_TEST_CASE(TheWindowOfTheDistributionBelongsToTheGoodsAndRoadsAndClosesTheTransportOrder)
{
    BOOST_TEST(!distribution::isOpen());
    sidePanel::setOpen(true);
    distribution::setOpen(true);
    BOOST_TEST(!sidePanel::isOpen());
    sidePanel::setOpen(true);
    BOOST_TEST(!distribution::isOpen());
    sidePanel::setOpen(false);
    // Shown only in the goods and roads view, with the window of the goods that opens it
    distribution::setOpen(true);
    reg::set(reg::Key::far_view, 1);
    for(const farView::View view : farView::ALL_VIEWS)
    {
        choose(view);
        BOOST_TEST(farView::switcher::isShown());
        BOOST_TEST(distribution::isShown() == (view == farView::View::Economy));
        BOOST_TEST(distribution::isShown() == economyWindow::isShown());
    }
    choose(farView::View::Economy);
    reg::set(reg::Key::far_view_sites, 0);
    BOOST_TEST(!distribution::isShown());
    distribution::setOpen(false);
    BOOST_TEST(!distribution::isShown());
    reset();
}

BOOST_AUTO_TEST_CASE(EachBarShowsItsValueInPercentAsTheDistributionWindow)
{
    // The bars of the distribution window write position * 100 / maximum on themselves (ctrlProgress)
    BOOST_TEST(distribution::getPercent(0) == 0u);
    BOOST_TEST(distribution::getPercent(3) == 30u);
    BOOST_TEST(distribution::getPercent(distribution::MAX_VALUE) == 100u);
}

BOOST_AUTO_TEST_CASE(SettingABarSendsTheDistributionAsTheDistributionWindowDoes)
{
    RecordingFactory factory;
    const Distributions standard = getStandardDistribution();
    Distributions current = standard;
    // The same value sends nothing
    BOOST_TEST(!distribution::change(factory, current, 3, current[3]));
    BOOST_TEST(factory.commands.empty());

    const uint8_t value = current[3] == 7 ? 2 : 7;
    BOOST_TEST(distribution::change(factory, current, 3, value));
    Distributions expected = standard;
    expected[3] = value;
    BOOST_TEST_REQUIRE(factory.commands.size() == 1u);
    BOOST_TEST((serialize(*factory.commands.front()) == getDistributionCommand(expected)));
    BOOST_TEST((current == expected));
}

BOOST_AUTO_TEST_CASE(TheButtonOfTheStandardValuesSendsThemAsTheWindowsOfTheGameDo)
{
    {
        RecordingFactory factory;
        const Distributions standard = getStandardDistribution();
        Distributions current = standard;
        BOOST_TEST(!distribution::setStandard(factory, current, standard));
        current[0] = static_cast<uint8_t>(standard[0] == 0 ? 1 : 0);
        BOOST_TEST(distribution::setStandard(factory, current, standard));
        BOOST_TEST_REQUIRE(factory.commands.size() == 1u);
        BOOST_TEST((serialize(*factory.commands.front()) == getDistributionCommand(standard)));
        BOOST_TEST((current == standard));
    }
    for(const bool hasLeather : {true, false})
    {
        RecordingFactory factory;
        const TransportOrders standard = getStandardOrder();
        const TransportOrders sent =
          transportOrder::toTransmitted(transportOrder::getShownOrder(standard, hasLeather), hasLeather);
        TransportOrders current = sent;
        BOOST_TEST(!transportOrder::setStandard(factory, current, standard, hasLeather));
        std::swap(current[0], current[1]);
        BOOST_TEST(transportOrder::setStandard(factory, current, standard, hasLeather));
        BOOST_TEST_REQUIRE(factory.commands.size() == 1u);
        BOOST_TEST((serialize(*factory.commands.front()) == getTransportCommand(sent)));
        BOOST_TEST((current == sent));
    }
}

BOOST_AUTO_TEST_CASE(TheWindowsAtTheLeftMoveWithAllTheirPartsByTheirTitleBars)
{
    using graphicsMod::farView::getTitleBar;
    using graphicsMod::farView::WindowPlace;
    const Extent screen(1828, 1028);
    const Position move(400, -30);
    std::array<bool, militaryPanel::NUM_SETTINGS> all{};
    all.fill(true);
    const auto& listed = iwBuildingProductivities::allIcons;
    const std::vector<BuildingType> types(listed.begin(), listed.end());
    // Each window: its title bar from its first heading, its frame and a part under the title bar standing where the
    // window does, with the place given
    struct Window
    {
        Rect titleBar;
        Rect frame;
        Rect part;
    };
    const auto getMilitary = [&screen, &all](const WindowPlace& place) {
        const militaryPanel::Layout layout = militaryPanel::getLayout(screen, all, {}, place);
        return Window{getTitleBar(layout.frame, layout.buildingsHeading), layout.frame, layout.buildings.front()};
    };
    const auto getEconomy = [&screen, &types](const WindowPlace& place) {
        const economyWindow::Layout layout = economyWindow::getLayout(screen, chain::Tab::Workshops, types, {}, place);
        return Window{getTitleBar(layout.frame, layout.heading), layout.frame, layout.workshops.cells.front().rect};
    };
    for(const auto& getWindow :
        {std::function<Window(const WindowPlace&)>(getMilitary), std::function<Window(const WindowPlace&)>(getEconomy)})
    {
        WindowPlace place;
        const Window standard = getWindow(place);
        // Where nothing moved it the window stands at the left edge as before
        BOOST_TEST(standard.frame.left == panels::SCREEN_MARGIN);
        BOOST_TEST(standard.titleBar.top == standard.frame.top);
        BOOST_TEST(standard.titleBar.bottom <= standard.part.top);
        // A press on a part under the title bar does not move the window
        const Position onPart = standard.part.getOrigin() + Position(standard.part.getSize() / 2u);
        BOOST_TEST(!place.startDrag(standard.frame, standard.titleBar, onPart));
        const Position onTitleBar(standard.frame.left + 40, standard.frame.top + 5);
        BOOST_TEST_REQUIRE(place.startDrag(standard.frame, standard.titleBar, onTitleBar));
        BOOST_TEST(place.drag(onTitleBar + move, screen));
        BOOST_TEST(place.stopDrag());
        const Window moved = getWindow(place);
        BOOST_TEST(moved.frame.getOrigin() == standard.frame.getOrigin() + move);
        BOOST_TEST(moved.frame.getSize() == standard.frame.getSize());
        BOOST_TEST(moved.part.getOrigin() == standard.part.getOrigin() + move);
        // Not off the screen
        BOOST_TEST_REQUIRE(place.startDrag(moved.frame, moved.titleBar, onTitleBar + move));
        BOOST_TEST(place.drag(Position(-500, -500), screen));
        BOOST_TEST(getWindow(place).frame.getOrigin() == Position(0, 0));
    }
}

BOOST_AUTO_TEST_SUITE_END()
