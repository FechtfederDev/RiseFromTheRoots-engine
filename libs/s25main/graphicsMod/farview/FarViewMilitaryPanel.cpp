// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitaryPanel.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "addons/const_addons.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitaryNotes.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewStatistics.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "ogl/ITexture.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorld.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include "gameData/SettingTypeConv.h"
#include <algorithm>
#include <string>

namespace graphicsMod::farView::militaryPanel {

namespace {
    namespace tok = uiTokens;
    /// The fields of the types and ranks: as those of the window of the goods (FarViewGoodsPanel), six side by side
    constexpr int COLUMNS = 6;
    constexpr Extent CELL_SIZE(38, 46);
    constexpr int PICTURE_SIZE = 26;
    constexpr int AMOUNT_HEIGHT = 16;
    constexpr int HEADING_HEIGHT = 22;
    constexpr int PAD = 10;
    /// A row of a setting: as high as its pictures of fewer and more, the steps of its bar a little apart
    constexpr int SETTING_HEIGHT = 22;
    constexpr int SETTING_GAP = 3;
    constexpr int STEP_GAP = 2;
    /// Space between the sections
    constexpr int SECTION_GAP = 6;
    /// The note under the bar of a setting: one line of small text
    constexpr int NOTE_HEIGHT = 14;
    constexpr float NOTE_TEXT_SIZE = 11.f;
    /// The text of the tabs, as that of the rows; the line under the chosen tab is thicker
    constexpr float TAB_TEXT_SIZE = 13.f;
    constexpr float CHOSEN_TAB_LINE_WIDTH = 2.f;
    /// Tooltips of the settings and the treaties break into lines this wide, in pixels of the interface
    constexpr int TOOLTIP_WIDTH = 320;
    /// The tab chosen, until the end of the game
    Tab chosenTab = Tab::Settings;
    /// The pictures of fewer and more of the settings in the window of the military settings (iwMilitary): numbers of
    /// "io", those from 1000 on of "io_new"
    constexpr std::array<std::array<unsigned, 2>, NUM_SETTINGS> SETTING_PICTURES = {
      {{119, 120}, {121, 122}, {123, 124}, {209, 210}, {129, 130}, {127, 128}, {1000, 1001}, {125, 126}}};
    constexpr unsigned NEW_PICTURES = 1000;
    /// The settings the game hides by its options (as iwMilitary does)
    constexpr unsigned DEFENDERS_SETTING = 2;
    /// The choices of the addon of the defenders (AddonDefenderBehavior): 1 hides their setting, 2 limits the soldiers
    /// a building under attack calls to it
    constexpr unsigned HIDING_DEFENDERS = 1;
    constexpr unsigned LIMITING_REOCCUPATION = 2;
    constexpr unsigned HARBOR_SETTING = 6;
    /// The button of the coins: the coin of the window of a military building in it with free space round it
    constexpr Extent COINS_BUTTON_SIZE(44, 32);
    constexpr int COINS_PICTURE_PAD = 4;
    /// The coin as the button of the window of a military building shows it while the building takes coins (number of
    /// "io"; the game shows another picture while it takes none, here the stroke over the coin tells that)
    constexpr unsigned COIN_PICTURE = 227;
    /// The stroke over the coin: its width and the width of the dark edge under it that lifts it from the coin
    constexpr float STROKE_WIDTH = 3.5f;
    constexpr float STROKE_EDGE_WIDTH = 5.5f;
    constexpr float STROKE_EDGE_ALPHA = 0.75f;
    /// The red of the cross the game draws over the coin while a military building takes none (io 226), so the
    /// stroke reads as "off" on the gold; the amber of some taking them is the warning colour of the theme
    constexpr uiTokens::Rgba STROKE_OFF(0xd7, 0x00, 0x00, 0xff);
    /// The first of the bitmaps of the ranks in the map textures (as the window of a military building draws them)
    constexpr unsigned RANK_TEXTURE = 2321;

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    Position getCentre(const Rect& rect)
    {
        return Position(rect.left + static_cast<int>(rect.getSize().x) / 2,
                        rect.top + static_cast<int>(rect.getSize().y) / 2);
    }

    ITexture* getSettingPicture(const unsigned picture)
    {
        return picture >= NEW_PICTURES ? LOADER.getImageN("io_new", picture - NEW_PICTURES) :
                                         LOADER.getImageN("io", picture);
    }

    void drawCell(const Rect& cell, ITexture* picture, const unsigned amount, const bool isChosen)
    {
        const uiPainter::RectF r = toRect(cell).grown(-1.f);
        if(isChosen)
        {
            uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
            uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
        }
        const Rect box(Position(getCentre(cell).x - PICTURE_SIZE / 2, cell.top + 2),
                       Extent(PICTURE_SIZE, PICTURE_SIZE));
        if(picture)
            panels::drawFittedPicture(*picture, box);
        goodsPanel::drawText(uiFont::Face::Text, goodsPanel::AMOUNT_TEXT_SIZE,
                             DrawPoint(getCentre(cell).x, cell.top + 2 + PICTURE_SIZE + AMOUNT_HEIGHT / 2),
                             std::to_string(amount), FontStyle::CENTER | FontStyle::VCENTER,
                             amount == 0 ? tok::BAD : tok::TEXT);
    }

    void drawSetting(const Rect& row, const unsigned setting, const unsigned value)
    {
        const SettingRow parts = getSettingRow(row);
        for(const auto& [box, picture] :
            {std::pair(parts.fewer, SETTING_PICTURES[setting][0]), std::pair(parts.more, SETTING_PICTURES[setting][1])})
        {
            if(ITexture* texture = getSettingPicture(picture))
                panels::drawFittedPicture(*texture, box);
        }
        const unsigned scale = MILITARY_SETTINGS_SCALE[setting];
        const float stepWidth = (static_cast<float>(parts.bar.getSize().x) + STEP_GAP) / static_cast<float>(scale);
        const uiPainter::RectF bar = toRect(parts.bar);
        for(unsigned step = 0; step < scale; step++)
        {
            const float left = bar.left + (stepWidth * static_cast<float>(step));
            const uiPainter::RectF r{left, bar.top + 4.f, left + stepWidth - STEP_GAP, bar.bottom - 4.f};
            uiPainter::fillRoundRect(r, tok::RADIUS, step < value ? tok::ORNAMENT : tok::LINE);
        }
    }

    std::string getCoinsTooltip(const Coins coins)
    {
        switch(coins)
        {
            case Coins::None: return _("Coins for all military buildings: none built yet");
            case Coins::On: return _("Coins for all military buildings: on (click: off)");
            case Coins::Off: return _("Coins for all military buildings: off (click: on)");
            case Coins::Mixed: return _("Coins for all military buildings: some take them (click: all on)");
        }
        return {};
    }

    /// The button of the coins as the button of the standard values of the window at the right of the goods, with the
    /// coin in it: struck through in red while no military building takes coins, in amber while only some do
    void drawCoins(const Rect& button, const Coins coins, const bool isChangeable)
    {
        const uiPainter::RectF r = toRect(button);
        const bool isHovered = isChangeable && coins != Coins::None && isPointInRect(VIDEODRIVER.getMousePos(), button);
        uiPainter::fillRoundRect(r, tok::RADIUS, isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isHovered ? tok::ORNAMENT : tok::LINE);
        const uiPainter::RectF inner = r.grown(-static_cast<float>(COINS_PICTURE_PAD));
        const Rect pictureBox(button.getOrigin() + Position(COINS_PICTURE_PAD, COINS_PICTURE_PAD),
                              button.getSize() - Extent(2 * COINS_PICTURE_PAD, 2 * COINS_PICTURE_PAD));
        if(ITexture* coin = LOADER.getImageN("io", COIN_PICTURE))
            panels::drawFittedPicture(*coin, pictureBox);
        if(coins != Coins::Off && coins != Coins::Mixed)
            return;
        const float side = std::min(inner.getWidth(), inner.getHeight());
        const float cx = (inner.left + inner.right) / 2.f, cy = (inner.top + inner.bottom) / 2.f;
        const float half = side / 2.f;
        uiPainter::line(cx - half, cy + half, cx + half, cy - half, STROKE_EDGE_WIDTH,
                        tok::withAlpha(tok::INK, STROKE_EDGE_ALPHA));
        uiPainter::line(cx - half, cy + half, cx + half, cy - half, STROKE_WIDTH,
                        coins == Coins::Off ? STROKE_OFF : tok::WARN);
    }

    /// A tab as a heading in the text of the rows, the chosen one in the colour of the choice over a thicker line
    void drawTab(const Rect& tab, const std::string& name, const bool isChosen)
    {
        const bool isHovered = !isChosen && isPointInRect(VIDEODRIVER.getMousePos(), tab);
        const tok::Rgba color = isChosen ? tok::TEXT_SELECTED : (isHovered ? tok::TEXT : tok::TEXT_QUIET);
        goodsPanel::drawText(uiFont::Face::Text, TAB_TEXT_SIZE, getCentre(tab), name,
                             FontStyle::CENTER | FontStyle::VCENTER, color);
        const uiPainter::RectF r = toRect(tab);
        const float lineWidth = isChosen ? CHOSEN_TAB_LINE_WIDTH : tok::LINE_WIDTH;
        uiPainter::line(r.left, r.bottom - lineWidth / 2.f, r.right, r.bottom - lineWidth / 2.f, lineWidth,
                        isChosen ? tok::ORNAMENT : tok::LINE);
    }

    void drawNote(const Rect& note, const std::string& text)
    {
        goodsPanel::drawText(uiFont::Face::Text, NOTE_TEXT_SIZE, DrawPoint(note.left, goodsPanel::getCentreY(note)),
                             text, FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT_QUIET);
    }

    std::array<bool, NUM_SETTINGS> getShownSettings(const GamePlayer& player)
    {
        std::array<bool, NUM_SETTINGS> shown{};
        shown.fill(true);
        const GlobalGameSettings& settings = player.getGameWorld().getGGS();
        shown[DEFENDERS_SETTING] = settings.getSelection(AddonId::DEFENDER_BEHAVIOR) != HIDING_DEFENDERS;
        shown[HARBOR_SETTING] = settings.isEnabled(AddonId::SEA_ATTACK);
        return shown;
    }

    std::vector<bool> getAcceptsCoins(const GamePlayer& player)
    {
        std::vector<bool> accepts;
        for(const nobMilitary* building : player.getBuildingRegister().getMilitaryBuildings())
            accepts.push_back(!building->isGoldDisabledVirtual());
        return accepts;
    }

    /// The player of the window may change its settings: the own player of the game, and not in a replay
    bool isChangeable(const GamePlayer& player)
    {
        return !GAMECLIENT.isReplayModeOn() && player.getPlayerId() == GAMECLIENT.getPlayerId();
    }
} // namespace

Layout getLayout(const Extent& screenSize, const std::array<bool, NUM_SETTINGS>& isSettingShown, const Extras& extras)
{
    Layout layout;
    const int width = 2 * PAD + COLUMNS * static_cast<int>(CELL_SIZE.x);
    // (laid out from the origin, then moved to its place)
    const int inner = width - 2 * PAD;
    int y = PAD;
    const auto heading = [&]() {
        const Rect rect(Position(PAD, y), Extent(inner, HEADING_HEIGHT));
        y += HEADING_HEIGHT;
        return rect;
    };
    const auto cell = [&](const size_t i) {
        return Rect(Position(PAD + static_cast<int>(i) * static_cast<int>(CELL_SIZE.x), y), CELL_SIZE);
    };
    const statistics::HeadingRow buildingsRow = statistics::getHeadingRow(heading());
    layout.buildingsHeading = buildingsRow.heading;
    layout.statisticsButton = buildingsRow.button;
    for(size_t i = 0; i < layout.buildings.size(); i++)
        layout.buildings[i] = cell(i);
    y += static_cast<int>(CELL_SIZE.y) + SECTION_GAP;
    layout.soldiersHeading = heading();
    for(size_t i = 0; i < layout.ranks.size(); i++)
        layout.ranks[i] = cell(i);
    y += static_cast<int>(CELL_SIZE.y) + SECTION_GAP;
    layout.settingsHeading = heading();
    const bool hasTabs = !extras.partners.empty();
    const bool showsDiplomacy = hasTabs && extras.tab == Tab::Diplomacy;
    if(hasTabs)
    {
        const Extent tabSize(static_cast<unsigned>(inner / 2), HEADING_HEIGHT);
        layout.settingsTab = Rect(layout.settingsHeading.getOrigin(), tabSize);
        layout.diplomacyTab = Rect(Position(layout.settingsTab->right, layout.settingsHeading.top), tabSize);
    }
    y += SETTING_GAP;
    const int contentTop = y;
    for(unsigned i = 0; i < NUM_SETTINGS; i++)
    {
        if(!isSettingShown[i])
            continue;
        layout.settings[i] = Rect(Position(PAD, y), Extent(inner, SETTING_HEIGHT));
        y += SETTING_HEIGHT;
        if(extras.hasNotes)
        {
            layout.notes[i] = Rect(Position(PAD, y), Extent(inner, NOTE_HEIGHT));
            y += NOTE_HEIGHT;
        }
        y += SETTING_GAP;
    }
    if(hasTabs)
    {
        const auto numRows = static_cast<int>(extras.partners.size());
        y = std::max(y, contentTop + (numRows * (diplomacy::ROW_HEIGHT + diplomacy::ROW_GAP)));
    }
    if(showsDiplomacy)
    {
        layout.settings = {};
        layout.notes = {};
    }
    y += SECTION_GAP;
    layout.coinsButton = Rect(Position((width - static_cast<int>(COINS_BUTTON_SIZE.x)) / 2, y), COINS_BUTTON_SIZE);
    y += static_cast<int>(COINS_BUTTON_SIZE.y);
    const int height = y + PAD;
    layout.frame = panels::getFrame(screenSize, Extent(width, height));
    const Position offset = layout.frame.getOrigin();
    for(Rect* rect : {&layout.buildingsHeading, &layout.statisticsButton, &layout.soldiersHeading,
                      &layout.settingsHeading, &layout.coinsButton})
        rect->move(offset);
    for(Rect& rect : layout.buildings)
        rect.move(offset);
    for(Rect& rect : layout.ranks)
        rect.move(offset);
    for(auto* rows : {&layout.settings, &layout.notes})
    {
        for(std::optional<Rect>& rect : *rows)
        {
            if(rect)
                rect->move(offset);
        }
    }
    for(std::optional<Rect>* tab : {&layout.settingsTab, &layout.diplomacyTab})
    {
        if(*tab)
            (*tab)->move(offset);
    }
    if(showsDiplomacy)
    {
        Position origin = offset + Position(PAD, contentTop);
        for(const unsigned char partner : extras.partners)
        {
            layout.diplomacy.push_back(diplomacy::getRow(origin, inner, partner));
            origin.y += diplomacy::ROW_HEIGHT + diplomacy::ROW_GAP;
        }
    }
    return layout;
}

SettingRow getSettingRow(const Rect& row)
{
    const unsigned side = row.getSize().y;
    const Extent pictureSize(side, side);
    const Rect fewer(row.getOrigin(), pictureSize);
    const Rect more(Position(row.right - static_cast<int>(side), row.top), pictureSize);
    const Rect bar(Position(fewer.right + STEP_GAP * 2, row.top),
                   Extent(static_cast<unsigned>(more.left - fewer.right - STEP_GAP * 4), side));
    return SettingRow{fewer, bar, more};
}

unsigned getValueAt(const Rect& bar, const int x, const unsigned scale)
{
    RTTR_Assert(scale > 0);
    const int width = std::max(static_cast<int>(bar.getSize().x), 1);
    const int step = std::clamp((x - bar.left) * static_cast<int>(scale) / width, 0, static_cast<int>(scale) - 1);
    return static_cast<unsigned>(step) + 1u;
}

Hit getHit(const Layout& layout, const Position& pos, const MilitarySettings& settings)
{
    if(!isPointInRect(pos, layout.frame))
        return Hit{};
    Hit hit;
    hit.isInside = true;
    for(size_t i = 0; i < layout.buildings.size(); i++)
    {
        if(isPointInRect(pos, layout.buildings[i]))
            hit.type = militaryPlan::MILITARY_TYPES[i];
    }
    for(unsigned rank = 0; rank < NUM_RANKS; rank++)
    {
        if(isPointInRect(pos, layout.ranks[rank]))
            hit.rank = rank;
    }
    for(unsigned i = 0; i < NUM_SETTINGS; i++)
    {
        if(!layout.settings[i] || !isPointInRect(pos, *layout.settings[i]))
            continue;
        const SettingRow row = getSettingRow(*layout.settings[i]);
        const unsigned scale = MILITARY_SETTINGS_SCALE[i];
        hit.setting = i;
        if(isPointInRect(pos, row.fewer))
            hit.value = settings[i] > 0 ? settings[i] - 1u : 0u;
        else if(isPointInRect(pos, row.more))
            hit.value = std::min<unsigned>(settings[i] + 1u, scale);
        else
            hit.value = getValueAt(row.bar, pos.x, scale);
    }
    hit.isCoins = isPointInRect(pos, layout.coinsButton);
    hit.isStatistics = isPointInRect(pos, layout.statisticsButton);
    if(layout.settingsTab && isPointInRect(pos, *layout.settingsTab))
        hit.tab = Tab::Settings;
    else if(layout.diplomacyTab && isPointInRect(pos, *layout.diplomacyTab))
        hit.tab = Tab::Diplomacy;
    for(const diplomacy::Row& row : layout.diplomacy)
    {
        if(const auto button = diplomacy::getButton(row, pos))
            hit.pact = button;
    }
    return hit;
}

Counts getCounts(const GamePlayer& player)
{
    Counts counts;
    const BuildingRegister& buildings = player.getBuildingRegister();
    for(const nobMilitary* building : buildings.getMilitaryBuildings())
    {
        for(size_t i = 0; i < militaryPlan::MILITARY_TYPES.size(); i++)
        {
            if(militaryPlan::MILITARY_TYPES[i] == building->getBuildingType())
                counts.buildings[i]++;
        }
        for(const nofPassiveSoldier& soldier : building->getTroops())
            counts.soldiers[std::min<unsigned>(soldier.getRank(), NUM_RANKS - 1)]++;
    }
    for(size_t i = 0; i < militaryPlan::MILITARY_TYPES.size(); i++)
    {
        if(!BuildingProperties::isMilitary(militaryPlan::MILITARY_TYPES[i]))
            counts.buildings[i] = static_cast<unsigned>(buildings.getBuildings(militaryPlan::MILITARY_TYPES[i]).size());
    }
    for(const nobBaseWarehouse* store : buildings.getStorehouses())
    {
        for(unsigned rank = 0; rank < NUM_RANKS; rank++)
            counts.soldiers[rank] += store->getInventory()[SOLDIER_JOBS[rank]];
    }
    return counts;
}

Coins getCoins(const std::vector<bool>& acceptsCoins)
{
    if(acceptsCoins.empty())
        return Coins::None;
    const auto accepting = static_cast<size_t>(std::ranges::count(acceptsCoins, true));
    if(accepting == acceptsCoins.size())
        return Coins::On;
    return accepting == 0 ? Coins::Off : Coins::Mixed;
}

unsigned setCoins(const std::vector<nobMilitary*>& buildings, const bool accepts, GameCommandFactory& factory)
{
    unsigned sent = 0;
    for(nobMilitary* building : buildings)
    {
        if(building->isGoldDisabledVirtual() != accepts)
            continue;
        if(!factory.SetCoinsAllowed(building->getPos(), accepts))
            continue;
        building->toggleCoinsVirtual();
        sent++;
    }
    return sent;
}

Extras getExtras(const GamePlayer& player)
{
    Extras extras;
    extras.hasNotes = mapTable::getParams().isShown;
    if(!extras.hasNotes)
        return extras;
    extras.partners = diplomacy::getPartners(diplomacy::getFacts(player.getGameWorld(), player.getPlayerId()));
    extras.tab = chosenTab;
    return extras;
}

bool isShown()
{
    return isEnabled() && sitesShown() && showsMilitaryPlan();
}

void draw(const GamePlayer& player)
{
    if(!isShown())
        return;
    const Extras extras = getExtras(player);
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize(), getShownSettings(player), extras);
    const Counts counts = getCounts(player);
    const militaryPlan::Choice& choice = militaryPlan::getChoice();
    goodsPanel::drawFrame(layout.frame);
    goodsPanel::drawHeadingLine(layout.buildingsHeading, _("Military buildings"), !choice.types.empty());
    statistics::drawButton(layout.statisticsButton);
    for(size_t i = 0; i < layout.buildings.size(); i++)
    {
        const BuildingType type = militaryPlan::MILITARY_TYPES[i];
        drawCell(layout.buildings[i], LOADER.getNationIcon(player.nation, type), counts.buildings[i],
                 choice.hasType(type));
    }
    goodsPanel::drawHeadingLine(layout.soldiersHeading, _("Soldiers"), !choice.ranks.empty());
    for(unsigned rank = 0; rank < NUM_RANKS; rank++)
        drawCell(layout.ranks[rank], LOADER.getMapImage(RANK_TEXTURE + rank), counts.soldiers[rank],
                 choice.hasRank(rank));
    if(layout.settingsTab && layout.diplomacyTab)
    {
        drawTab(*layout.settingsTab, _("Settings"), extras.tab == Tab::Settings);
        drawTab(*layout.diplomacyTab, _("Diplomacy"), extras.tab == Tab::Diplomacy);
    } else
        goodsPanel::drawHeadingLine(layout.settingsHeading, _("Military settings"), false);
    const MilitarySettings& settings = GAMECLIENT.visual_settings.military_settings;
    const Position mouse = VIDEODRIVER.getMousePos();
    std::string tooltip;
    const militaryNotes::Effects effects =
      extras.hasNotes ? militaryNotes::getEffects(player, settings) : militaryNotes::Effects{};
    const bool isLimitingReoccupation =
      player.getGameWorld().getGGS().getSelection(AddonId::DEFENDER_BEHAVIOR) == LIMITING_REOCCUPATION;
    for(unsigned i = 0; i < NUM_SETTINGS; i++)
    {
        if(!layout.settings[i])
            continue;
        drawSetting(*layout.settings[i], i, settings[i]);
        if(!layout.notes[i])
            continue;
        const auto setting = militaryNotes::Setting(i);
        drawNote(*layout.notes[i], militaryNotes::getNote(setting, settings, effects));
        if(isPointInRect(mouse, *layout.settings[i]) || isPointInRect(mouse, *layout.notes[i]))
            tooltip = militaryNotes::getTooltip(setting, settings, effects, isLimitingReoccupation);
    }
    const bool isPlayerChangeable = isChangeable(player);
    for(const diplomacy::Row& row : layout.diplomacy)
    {
        diplomacy::drawRow(row, player, isPlayerChangeable);
        if(const auto button = diplomacy::getButton(row, mouse))
            tooltip = diplomacy::getTooltip(*button, player);
    }
    const Coins coins = getCoins(getAcceptsCoins(player));
    drawCoins(layout.coinsButton, coins, isPlayerChangeable);
    if(isPointInRect(mouse, layout.coinsButton))
        panels::drawTooltip(getCoinsTooltip(coins));
    else
        panels::drawTooltip(tooltip, TOOLTIP_WIDTH);
}

bool onClick(const Position& pos, GameWorldViewer& viewer)
{
    if(!isShown())
        return false;
    const GamePlayer& player = viewer.getPlayer();
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize(), getShownSettings(player), getExtras(player));
    MilitarySettings& settings = GAMECLIENT.visual_settings.military_settings;
    const Hit hit = getHit(layout, pos, settings);
    if(hit.isStatistics)
        statistics::setOpen(!statistics::isOpen());
    else if(hit.tab)
        chosenTab = *hit.tab;
    else if(hit.pact)
    {
        if(isChangeable(player))
            diplomacy::press(*hit.pact, player, GAMECLIENT);
    } else if(hit.type)
        militaryPlan::chooseType(*hit.type);
    else if(hit.rank)
        militaryPlan::chooseRank(*hit.rank);
    else if(hit.setting && isChangeable(player) && settings[*hit.setting] != hit.value)
    {
        MilitarySettings changed = settings;
        changed[*hit.setting] = static_cast<uint8_t>(hit.value);
        if(GAMECLIENT.ChangeMilitary(changed))
            settings = changed;
    } else if(hit.isCoins && isChangeable(player))
    {
        // All on unless all are on already: a mixed state becomes on
        const bool accepts = getCoins(getAcceptsCoins(player)) != Coins::On;
        std::vector<nobMilitary*> buildings;
        GameWorldBase& world = viewer.getWorldNonConst();
        for(const nobMilitary* building : player.getBuildingRegister().getMilitaryBuildings())
        {
            if(auto* own = world.getSpecObj<nobMilitary>(building->getPos()))
                buildings.push_back(own);
        }
        setCoins(buildings, accepts, GAMECLIENT);
    }
    return hit.isInside;
}

} // namespace graphicsMod::farView::militaryPanel
