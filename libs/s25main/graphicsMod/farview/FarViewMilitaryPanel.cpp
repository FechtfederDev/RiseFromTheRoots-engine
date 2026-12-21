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
#include "graphicsMod/farview/FarViewMilitaryDrawings.h"
#include "graphicsMod/farview/FarViewMilitaryNotes.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewStatistics.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "ogl/ITexture.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorld.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/JobTypes.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include "gameData/SettingTypeConv.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace graphicsMod::farView::militaryPanel {

namespace {
    namespace tok = uiTokens;
    namespace drawings = militaryDrawings;
    using militaryNotes::getScale;
    using militaryNotes::Setting;
    using uiPainter::RectF;

    constexpr int WIDTH = 300;
    constexpr int PAD = 12;
    constexpr int INNER = WIDTH - 2 * PAD;
    constexpr int HEADING_HEIGHT = 22;
    /// Space between the sections
    constexpr int SECTION_GAP = 8;
    /// The fields of the types and the ranks: the picture over its number
    constexpr int CELL_HEIGHT = 46;
    constexpr int PICTURE_SIZE = 26;
    constexpr int AMOUNT_HEIGHT = 16;
    /// The soldiers by their ranks and beside them the coins
    constexpr int RANK_CELL_WIDTH = 40;
    constexpr int COINS_GAP = 12;
    constexpr Extent COINS_BUTTON_SIZE(44, 30);
    constexpr int COINS_PICTURE_PAD = 4;
    constexpr int COINS_STATE_HEIGHT = 14;
    /// A section of the settings: its heading without a line, at its right what the setting does now
    constexpr int SECTION_HEADING_HEIGHT = 20;
    constexpr float SUMMARY_TEXT_SIZE = 11.f;
    /// Small texts under a slider or a heading
    constexpr int NOTE_HEIGHT = 14;
    /// Every further line of a note that breaks into lines
    constexpr int NOTE_LINE_HEIGHT = 12;
    using panels::NOTE_TEXT_SIZE;
    /// A row of the occupation of a zone: the symbol, the name over its meaning, the places over the slider, the
    /// number of soldiers
    constexpr int ZONE_ROW_HEIGHT = 34;
    constexpr Extent ZONE_SYMBOL_SIZE(30, 26);
    constexpr int ZONE_NAME_WIDTH = 96;
    constexpr int ZONE_AMOUNT_WIDTH = 30;
    constexpr int ZONE_FIGURES_HEIGHT = 20;
    constexpr float ZONE_NAME_TEXT_SIZE = 13.f;
    /// The track of a slider, as high as its handle
    constexpr int TRACK_HEIGHT = 12;
    /// The soldiers of a fortress in the attack and the tiles of the active defence and of the primary defender
    constexpr int ATTACK_FIGURES_HEIGHT = 24;
    constexpr int TILE_HEIGHT = 34;
    constexpr int TILE_GAP = 4;
    constexpr float ATTACK_FIGURE_SCALE = 0.65f;
    constexpr float TILE_FIGURE_SCALE = 0.75f;
    constexpr float CHOSEN_TILE_LINE_WIDTH = 2.f;
    /// The button of the statistics at the bottom
    constexpr Extent STATISTICS_BUTTON_SIZE(132, 26);
    constexpr int CHART_SYMBOL_SIZE = 14;
    /// Tooltips of the settings and the treaties break into lines this wide, in pixels of the interface
    constexpr int TOOLTIP_WIDTH = 320;
    /// The notes of the active defence and of the primary defender
    constexpr const char* INTERCEPT_NOTE = gettext_noop("Soldiers of buildings nearby go out to meet attackers");
    constexpr const char* DEFENCE_NOTE = gettext_noop("fights first at the gate and goes out for the active defence");
    /// The tab chosen, until the end of the game
    Tab chosenTab = Tab::Settings;
    WindowPlace place_;
    /// The choices of the addon of the defenders (AddonDefenderBehavior): 1 hides their setting, 2 limits the soldiers
    /// a building under attack calls to it
    constexpr unsigned HIDING_DEFENDERS = 1;
    constexpr unsigned LIMITING_REOCCUPATION = 2;
    /// A zone of the occupation: its name, what it means and its symbol (the harbours have the picture of the window
    /// of the military settings instead)
    struct ZoneInfo
    {
        Setting setting;
        const char* name;
        const char* meaning;
        std::optional<militaryDrawings::Zone> symbol;
    };
    /// The zones from the border inwards, the harbours between the centre and the interior as the game ranks them
    constexpr std::array<ZoneInfo, 4> ZONES = {
      {{Setting::Border, gettext_noop("Border"), gettext_noop("touches enemy land"), militaryDrawings::Zone::Border},
       {Setting::Centre, gettext_noop("Center of country"), gettext_noop("in reach of attacks"),
        militaryDrawings::Zone::Centre},
       {Setting::Harbours, gettext_noop("Harbours"), gettext_noop("near harbour points"), std::nullopt},
       {Setting::Interior, gettext_noop("Inland"), gettext_noop("no enemy near"), militaryDrawings::Zone::Interior}}};
    const ZoneInfo& getZoneInfo(const Setting setting)
    {
        const auto* info = helpers::findIf(ZONES, [setting](const ZoneInfo& zone) { return zone.setting == setting; });
        RTTR_Assert(info != ZONES.end());
        return *info;
    }
    /// The coin as the button of the window of a military building shows it while the building takes coins (number of
    /// "io"; the game shows another picture while it takes none, here the stroke over the coin tells that)
    constexpr unsigned COIN_PICTURE = 227;
    /// The picture of the harbours in the window of the military settings (number of "io_new")
    constexpr unsigned HARBOUR_PICTURE = 1;
    /// The stroke over the coin: its width and the width of the dark edge under it that lifts it from the coin
    constexpr float STROKE_WIDTH = 3.5f;
    constexpr float STROKE_EDGE_WIDTH = 5.5f;
    constexpr float STROKE_EDGE_ALPHA = 0.75f;
    /// The red of the cross the game draws over the coin while a military building takes none (io 226), so the
    /// stroke reads as "off" on the gold; the amber of some taking them is the warning colour of the theme
    constexpr uiTokens::Rgba STROKE_OFF(0xd7, 0x00, 0x00, 0xff);
    /// The first of the bitmaps of the ranks in the map textures (as the window of a military building draws them)
    constexpr unsigned RANK_TEXTURE = 2321;

    unsigned getIndex(const Setting setting) { return static_cast<unsigned>(setting); }

    Position getCentre(const Rect& rect) { return panels::getCentre(rect); }

    /// The rectangle from the top left of first to the bottom right of last
    Rect span(const Rect& first, const Rect& last)
    {
        return Rect(first.getOrigin(), Extent(static_cast<unsigned>(last.right - first.left),
                                              static_cast<unsigned>(last.bottom - first.top)));
    }

    void drawCell(const Rect& cell, ITexture* picture, const unsigned amount, const bool isChosen)
    {
        const RectF r = uiPainter::toRectF(cell).grown(-1.f);
        if(isChosen)
        {
            uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
            uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
        }
        const Rect box(Position(getCentre(cell).x - PICTURE_SIZE / 2, cell.top + 2),
                       Extent(PICTURE_SIZE, PICTURE_SIZE));
        if(picture)
            panels::drawFittedPicture(*picture, box);
        panels::drawText(uiFont::Face::Text, panels::AMOUNT_TEXT_SIZE,
                         DrawPoint(getCentre(cell).x, cell.top + 2 + PICTURE_SIZE + AMOUNT_HEIGHT / 2),
                         std::to_string(amount), FontStyle::CENTER | FontStyle::VCENTER,
                         amount == 0 ? tok::BAD : tok::TEXT);
    }

    /// A text at the right of rect, centred in its height
    void drawRightText(const Rect& rect, const std::string& text, const float size, const tok::Rgba color)
    {
        panels::drawText(uiFont::Face::Text, size, DrawPoint(rect.right, panels::getCentreY(rect)), text,
                         FontStyle::RIGHT | FontStyle::VCENTER, color);
    }

    void drawLeftText(const Rect& rect, const std::string& text, const float size, const tok::Rgba color)
    {
        panels::drawText(uiFont::Face::Text, size, DrawPoint(rect.left, panels::getCentreY(rect)), text,
                         FontStyle::LEFT | FontStyle::VCENTER, color);
    }

    /// The lines of a note as wide as the window allows
    std::vector<std::string> getNoteLines(const char* note) { return panels::getLines(_(note), NOTE_TEXT_SIZE, INNER); }

    /// The lines the notes take in the language of the game
    NoteLines countNoteLines()
    {
        return NoteLines{static_cast<unsigned>(getNoteLines(INTERCEPT_NOTE).size()),
                         static_cast<unsigned>(getNoteLines(DEFENCE_NOTE).size())};
    }

    int getNoteHeight(const unsigned numLines)
    {
        return NOTE_HEIGHT + (static_cast<int>(std::max(numLines, 1u)) - 1) * NOTE_LINE_HEIGHT;
    }

    /// A note from the top of rect down, line by line
    void drawNote(const Rect& rect, const char* note)
    {
        Rect row(rect.getOrigin(), Extent(rect.getSize().x, NOTE_HEIGHT));
        for(const std::string& line : getNoteLines(note))
        {
            drawLeftText(row, line, NOTE_TEXT_SIZE, tok::TEXT_QUIET);
            row.move(Position(0, NOTE_LINE_HEIGHT));
        }
    }

    /// A text at the left of rect, smaller where it would be wider than rect
    void drawFittedText(const Rect& rect, const std::string& text, const float size, const tok::Rgba color)
    {
        const int width = panels::getTextWidth(text, size);
        const float fitted =
          width > 0 ? std::min(size, size * static_cast<float>(rect.getSize().x) / static_cast<float>(width)) : size;
        drawLeftText(rect, text, fitted, color);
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

    std::string getCoinsState(const Coins coins)
    {
        switch(coins)
        {
            case Coins::None: return _("no buildings");
            case Coins::On: return _("accepted");
            case Coins::Off: return _("refused");
            case Coins::Mixed: return _("partly");
        }
        return {};
    }

    /// The button of the coins with the coin in it: struck through in red while no military building takes coins, in
    /// amber while only some do
    void drawCoins(const Rect& button, const Coins coins, const bool isChangeable)
    {
        const RectF r = uiPainter::toRectF(button);
        const bool isHovered = isChangeable && coins != Coins::None && isPointInRect(VIDEODRIVER.getMousePos(), button);
        uiPainter::fillRoundRect(r, tok::RADIUS, isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isHovered ? tok::ORNAMENT : tok::LINE);
        const RectF inner = r.grown(-static_cast<float>(COINS_PICTURE_PAD));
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

    /// A tile of the active defence or of the primary defender
    void drawTile(const Rect& tile, const bool isLit, const bool isChosen)
    {
        const RectF r = uiPainter::toRectF(tile);
        if(isChosen)
        {
            uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
            uiPainter::strokeRoundRect(r, tok::RADIUS, CHOSEN_TILE_LINE_WIDTH, tok::ACCENT);
            return;
        }
        uiPainter::fillRoundRect(r, tok::RADIUS, isLit ? tok::BAR : tok::SURFACE);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::LINE);
    }

    std::array<Rect, NUM_RANKS> getTiles(const Rect& row)
    {
        std::array<Rect, NUM_RANKS> tiles;
        const int width = (static_cast<int>(row.getSize().x) - (static_cast<int>(NUM_RANKS) - 1) * TILE_GAP)
                          / static_cast<int>(NUM_RANKS);
        for(unsigned i = 0; i < NUM_RANKS; i++)
            tiles[i] = Rect(Position(row.left + static_cast<int>(i) * (width + TILE_GAP), row.top),
                            Extent(width, row.getSize().y));
        return tiles;
    }

    std::array<bool, NUM_SETTINGS> getShownSettings(const GamePlayer& player)
    {
        std::array<bool, NUM_SETTINGS> shown{};
        shown.fill(true);
        const GlobalGameSettings& settings = player.getGameWorld().getGGS();
        shown[getIndex(Setting::Defenders)] = settings.getSelection(AddonId::DEFENDER_BEHAVIOR) != HIDING_DEFENDERS;
        shown[getIndex(Setting::Harbours)] = settings.isEnabled(AddonId::SEA_ATTACK);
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

    /// Lays out the window from origin down; the height of its content is the bottom of the last part
    class Builder
    {
    public:
        explicit Builder(const Position& origin) : origin_(origin), y_(origin.y + PAD) {}

        Rect take(const int height, const int left = 0, const int width = INNER)
        {
            const Rect rect(Position(origin_.x + PAD + left, y_), Extent(width, height));
            y_ += height;
            return rect;
        }
        Rect peek(const int height, const int left = 0, const int width = INNER) const
        {
            return Rect(Position(origin_.x + PAD + left, y_), Extent(width, height));
        }
        void skip(const int height) { y_ += height; }
        int getY() const { return y_; }
        void setY(const int y) { y_ = y; }

    private:
        Position origin_;
        int y_;
    };

    Slider makeSlider(const Setting setting, const Rect& above, const Rect& track)
    {
        return Slider{getIndex(setting), span(above, track), track};
    }

    SettingsPart layOutSettings(Builder& b, const std::array<bool, NUM_SETTINGS>& isSettingShown,
                                const NoteLines& noteLines)
    {
        SettingsPart part;
        part.occupationHeading = b.take(SECTION_HEADING_HEIGHT);
        for(const ZoneInfo& info : ZONES)
        {
            const Setting zone = info.setting;
            if(!isSettingShown[getIndex(zone)])
                continue;
            const Rect row = b.take(ZONE_ROW_HEIGHT);
            ZoneRow zoneRow;
            zoneRow.symbol =
              Rect(Position(row.left, row.top + (ZONE_ROW_HEIGHT - ZONE_SYMBOL_SIZE.y) / 2), ZONE_SYMBOL_SIZE);
            zoneRow.name = Rect(Position(zoneRow.symbol.right + 6, row.top), Extent(ZONE_NAME_WIDTH, ZONE_ROW_HEIGHT));
            const int figuresLeft = zoneRow.name.right;
            const int figuresWidth = row.right - ZONE_AMOUNT_WIDTH - figuresLeft;
            zoneRow.figures = Rect(Position(figuresLeft, row.top), Extent(figuresWidth, ZONE_FIGURES_HEIGHT));
            const Rect track(Position(figuresLeft, zoneRow.figures.bottom), Extent(figuresWidth, TRACK_HEIGHT));
            zoneRow.amount =
              Rect(Position(row.right - ZONE_AMOUNT_WIDTH, row.top), Extent(ZONE_AMOUNT_WIDTH, ZONE_ROW_HEIGHT));
            zoneRow.slider = makeSlider(zone, zoneRow.figures, track);
            part.zones.push_back(zoneRow);
        }
        b.skip(SECTION_GAP);
        part.attackHeading = b.take(SECTION_HEADING_HEIGHT);
        part.attackFigures = b.take(ATTACK_FIGURES_HEIGHT);
        part.attack = makeSlider(Setting::Attackers, part.attackFigures, b.take(TRACK_HEIGHT));
        part.attackLabels = b.take(NOTE_HEIGHT);
        if(isSettingShown[getIndex(Setting::Defenders)])
        {
            b.skip(SECTION_GAP);
            InterceptPart intercept;
            intercept.heading = b.take(SECTION_HEADING_HEIGHT);
            intercept.note = b.take(getNoteHeight(noteLines.intercept));
            intercept.tiles = b.take(TILE_HEIGHT);
            intercept.slider = makeSlider(Setting::Defenders, intercept.tiles, b.take(TRACK_HEIGHT));
            intercept.labels = b.take(NOTE_HEIGHT);
            part.intercept = intercept;
        }
        b.skip(SECTION_GAP);
        part.defenceHeading = b.take(SECTION_HEADING_HEIGHT);
        part.defenceRanks = getTiles(b.take(TILE_HEIGHT));
        b.skip(2);
        part.defenceNote = b.take(getNoteHeight(noteLines.defence));
        return part;
    }

    Layout layOut(const Position& origin, const std::array<bool, NUM_SETTINGS>& isSettingShown, const Extras& extras)
    {
        Layout layout;
        Builder b(origin);
        layout.buildingsHeading = b.take(HEADING_HEIGHT);
        const int cellWidth = INNER / static_cast<int>(layout.buildings.size());
        const Rect buildingsRow = b.take(CELL_HEIGHT);
        for(size_t i = 0; i < layout.buildings.size(); i++)
            layout.buildings[i] = Rect(Position(buildingsRow.left + static_cast<int>(i) * cellWidth, buildingsRow.top),
                                       Extent(cellWidth, CELL_HEIGHT));
        b.skip(SECTION_GAP);
        const int ranksWidth = RANK_CELL_WIDTH * static_cast<int>(NUM_RANKS);
        const int coinsLeft = ranksWidth + COINS_GAP;
        const int coinsWidth = INNER - coinsLeft;
        layout.coinsHeading = b.peek(HEADING_HEIGHT, coinsLeft, coinsWidth);
        layout.soldiersHeading = b.take(HEADING_HEIGHT, 0, ranksWidth);
        const Rect ranksRow = b.take(CELL_HEIGHT, 0, ranksWidth);
        for(unsigned rank = 0; rank < NUM_RANKS; rank++)
            layout.ranks[rank] = Rect(Position(ranksRow.left + static_cast<int>(rank) * RANK_CELL_WIDTH, ranksRow.top),
                                      Extent(RANK_CELL_WIDTH, CELL_HEIGHT));
        layout.coinsButton =
          Rect(Position(layout.coinsHeading.left + (coinsWidth - static_cast<int>(COINS_BUTTON_SIZE.x)) / 2,
                        ranksRow.top + 2),
               COINS_BUTTON_SIZE);
        layout.coinsState = Rect(Position(layout.coinsHeading.left, layout.coinsButton.bottom + 1),
                                 Extent(coinsWidth, COINS_STATE_HEIGHT));
        b.skip(SECTION_GAP);
        layout.settingsTab = b.peek(panels::TAB_HEIGHT, 0, INNER / 2);
        layout.diplomacyTab = b.take(panels::TAB_HEIGHT, INNER / 2, INNER - INNER / 2);
        b.skip(SECTION_GAP);
        const int contentTop = b.getY();
        SettingsPart settings = layOutSettings(b, isSettingShown, extras.noteLines);
        const int settingsBottom = b.getY();
        b.setY(contentTop);
        for(const unsigned char partner : extras.partners)
        {
            layout.diplomacy.push_back(diplomacy::getRow(b.take(diplomacy::ROW_HEIGHT).getOrigin(), INNER, partner));
            b.skip(diplomacy::ROW_GAP);
        }
        b.setY(std::max(settingsBottom, b.getY()));
        if(extras.tab == Tab::Settings)
        {
            layout.settings = std::move(settings);
            layout.diplomacy.clear();
        }
        b.skip(SECTION_GAP + 2);
        layout.statisticsButton =
          b.take(static_cast<int>(STATISTICS_BUTTON_SIZE.y), (INNER - static_cast<int>(STATISTICS_BUTTON_SIZE.x)) / 2,
                 static_cast<int>(STATISTICS_BUTTON_SIZE.x));
        layout.frame = Rect(origin, Extent(WIDTH, b.getY() + PAD - origin.y));
        return layout;
    }
} // namespace

Layout getLayout(const Extent& screenSize, const std::array<bool, NUM_SETTINGS>& isSettingShown, const Extras& extras,
                 const WindowPlace& place)
{
    const Extent size = layOut(Position(0, 0), isSettingShown, extras).frame.getSize();
    return layOut(place.getFrame(screenSize, panels::getFrame(screenSize, size)).getOrigin(), isSettingShown, extras);
}

Rect getFrame(const Extent& screenSize)
{
    std::array<bool, NUM_SETTINGS> isSettingShown{};
    isSettingShown.fill(true);
    Extras extras;
    extras.noteLines = countNoteLines();
    return getLayout(screenSize, isSettingShown, extras, place_).frame;
}

unsigned getStepAt(const Rect& track, const int x, const unsigned scale)
{
    RTTR_Assert(scale > 0);
    const RectF r = uiPainter::toRectF(track);
    const float left = drawings::getHandleX(r, 0, scale);
    const float right = drawings::getHandleX(r, scale, scale);
    const float step = (static_cast<float>(x) - left) / std::max(right - left, 1.f) * static_cast<float>(scale);
    return static_cast<unsigned>(std::clamp(std::lround(step), 0l, static_cast<long>(scale)));
}

unsigned getDefenceValue(const unsigned rank)
{
    RTTR_Assert(rank < NUM_RANKS);
    // The smallest value that gives the rank, the weakest at 0 (1 gives it as well)
    for(unsigned value = 0; value <= getScale(Setting::Defence); value++)
    {
        if(militaryNotes::getDefenceRank(NUM_RANKS, value) == rank)
            return value;
    }
    return getScale(Setting::Defence);
}

Hit getHit(const Layout& layout, const Position& pos)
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
    const auto hitSlider = [&](const Slider& slider) {
        if(!isPointInRect(pos, slider.area))
            return;
        hit.setting = slider.setting;
        hit.value = getStepAt(slider.track, pos.x, MILITARY_SETTINGS_SCALE[slider.setting]);
    };
    if(layout.settings)
    {
        for(const ZoneRow& zone : layout.settings->zones)
            hitSlider(zone.slider);
        hitSlider(layout.settings->attack);
        if(layout.settings->intercept)
            hitSlider(layout.settings->intercept->slider);
        for(unsigned rank = 0; rank < NUM_RANKS; rank++)
        {
            if(!isPointInRect(pos, layout.settings->defenceRanks[rank]))
                continue;
            hit.setting = getIndex(Setting::Defence);
            hit.value = getDefenceValue(rank);
        }
    }
    hit.isCoins = isPointInRect(pos, layout.coinsButton);
    hit.isStatistics = isPointInRect(pos, layout.statisticsButton);
    if(isPointInRect(pos, layout.settingsTab))
        hit.tab = Tab::Settings;
    else if(isPointInRect(pos, layout.diplomacyTab))
        hit.tab = Tab::Diplomacy;
    for(const diplomacy::Row& row : layout.diplomacy)
    {
        if(const auto button = diplomacy::getButton(row, pos))
            hit.pact = button;
    }
    return hit;
}

bool changeSetting(const Hit& hit, MilitarySettings& settings, GameCommandFactory& factory)
{
    if(!hit.setting || settings[*hit.setting] == hit.value)
        return false;
    RTTR_Assert(hit.value <= MILITARY_SETTINGS_SCALE[*hit.setting]);
    MilitarySettings changed = settings;
    changed[*hit.setting] = static_cast<uint8_t>(hit.value);
    if(!factory.ChangeMilitary(changed))
        return false;
    settings = changed;
    return true;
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
    const size_t accepting = helpers::count(acceptsCoins, true);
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
    extras.partners = diplomacy::getPartners(diplomacy::getFacts(player.getGameWorld(), player.getPlayerId()));
    extras.tab = chosenTab;
    extras.noteLines = countNoteLines();
    return extras;
}

bool isShown()
{
    return isEnabled() && sitesShown() && showsMilitaryPlan();
}

namespace {
    /// What the settings do in the buildings of the player, read for the texts and the figures
    struct Now
    {
        const MilitarySettings& settings;
        const militaryNotes::Effects& effects;
        /// The places of a fortress of the nation, the largest military building
        unsigned fortressTroops;
    };

    /// The x of the foot of figure i of count spread over the places of the steps of a slider on the track
    float getFigureX(const Rect& track, const unsigned i, const unsigned count)
    {
        return drawings::getHandleX(uiPainter::toRectF(track), i, std::max(count, 2u) - 1u);
    }

    void drawZone(const ZoneRow& row, const Now& now)
    {
        const ZoneInfo& zone = getZoneInfo(Setting(row.slider.setting));
        if(zone.symbol)
            drawings::drawZoneSymbol(uiPainter::toRectF(row.symbol), *zone.symbol);
        else if(ITexture* picture = LOADER.getImageN("io_new", HARBOUR_PICTURE))
            panels::drawFittedPicture(*picture, row.symbol);
        // The name and its meaning keep clear of the figures
        const Rect upper(row.name.getOrigin(), Extent(row.name.getSize().x - 4, row.name.getSize().y / 2));
        const Rect lower(Position(row.name.left, upper.bottom), upper.getSize());
        drawFittedText(upper, _(zone.name), ZONE_NAME_TEXT_SIZE, tok::TEXT);
        drawFittedText(lower, _(zone.meaning), NOTE_TEXT_SIZE, tok::TEXT_QUIET);
        const unsigned value = now.settings[row.slider.setting];
        const unsigned occupation = militaryNotes::getOccupation(now.fortressTroops, value);
        for(unsigned i = 0; i < now.fortressTroops; i++)
            drawings::drawSoldier(
              PointF(getFigureX(row.slider.track, i, now.fortressTroops), static_cast<float>(row.figures.bottom - 1)),
              static_cast<float>(row.figures.getSize().y - 2) / drawings::FIGURE_HEIGHT, drawings::BRONZE_LIGHT,
              i < occupation);
        drawings::drawSlider(uiPainter::toRectF(row.slider.track), value, getScale(zone.setting));
        drawRightText(row.amount, helpers::format("%1%/%2%", occupation, now.fortressTroops), ZONE_NAME_TEXT_SIZE,
                      tok::TEXT);
    }

    void drawAttack(const SettingsPart& part, const Now& now)
    {
        const unsigned value = now.settings[part.attack.setting];
        const unsigned attackers = militaryNotes::getAttackers(now.fortressTroops, value);
        const unsigned staying = now.fortressTroops - attackers;
        panels::drawHeading(part.attackHeading, _("Attack"), tok::TEXT_TITLE);
        drawRightText(part.attackHeading, helpers::format(_("%1% attackers, %2% defenders remain"), attackers, staying),
                      SUMMARY_TEXT_SIZE, tok::TEXT);
        const float cellWidth =
          static_cast<float>(part.attackFigures.getSize().x) / static_cast<float>(std::max(now.fortressTroops, 1u));
        const auto foot = static_cast<float>(part.attackFigures.bottom - 1);
        for(unsigned i = 0; i < now.fortressTroops; i++)
        {
            const float centre =
              static_cast<float>(part.attackFigures.left) + cellWidth * (static_cast<float>(i) + 0.5f);
            if(i < staying)
                drawings::drawSoldier(PointF(centre, foot), ATTACK_FIGURE_SCALE, drawings::BRONZE_LIGHT, true);
            else
                drawings::drawFighter(PointF(centre - 6.f, foot), ATTACK_FIGURE_SCALE, drawings::ATTACKER, true);
        }
        drawings::drawSlider(uiPainter::toRectF(part.attack.track), value, getScale(Setting::Attackers));
        drawLeftText(part.attackLabels, _("always stays"), NOTE_TEXT_SIZE, tok::TEXT_QUIET);
        drawRightText(part.attackLabels,
                      helpers::format(_("the strongest attack, up to %1% in all"), now.effects.attackers),
                      NOTE_TEXT_SIZE, tok::TEXT_QUIET);
    }

    void drawIntercept(const InterceptPart& part, const Now& now)
    {
        const unsigned value = now.settings[part.slider.setting];
        const unsigned scale = getScale(Setting::Defenders);
        panels::drawHeading(part.heading, _("Active defence"), tok::TEXT_TITLE);
        drawRightText(part.heading, helpers::format(_("%1% of %2% attackers"), value, scale), SUMMARY_TEXT_SIZE,
                      tok::TEXT);
        drawNote(part.note, INTERCEPT_NOTE);
        const auto tiles = getTiles(part.tiles);
        for(unsigned i = 0; i < tiles.size(); i++)
        {
            const bool isIntercepted = militaryNotes::isTileIntercepted(tiles.size(), value, i);
            drawTile(tiles[i], isIntercepted, false);
            const PointF centre(static_cast<float>(getCentre(tiles[i]).x), static_cast<float>(tiles[i].bottom - 4));
            if(isIntercepted)
            {
                drawings::drawFighter(centre - PointF(14.f, 0.f), TILE_FIGURE_SCALE, drawings::BRONZE_LIGHT, true);
                drawings::drawFighter(centre + PointF(14.f, 0.f), TILE_FIGURE_SCALE, drawings::ENEMY, false);
                drawings::drawSpark(centre - PointF(0.f, 16.f * TILE_FIGURE_SCALE), 5.f);
            } else
            {
                drawings::drawGate(centre - PointF(12.f, 0.f), TILE_FIGURE_SCALE, drawings::BRONZE_LIGHT);
                drawings::drawFighter(centre + PointF(16.f, 0.f), TILE_FIGURE_SCALE, drawings::ENEMY, false);
            }
        }
        drawings::drawSlider(uiPainter::toRectF(part.slider.track), value, scale);
        const Rect left(part.labels.getOrigin(), Extent(part.labels.getSize().x / 2, part.labels.getSize().y));
        const Rect right(Position(left.right, part.labels.top), left.getSize());
        panels::drawText(uiFont::Face::Text, NOTE_TEXT_SIZE, getCentre(left), _("fight at the gate"),
                         FontStyle::CENTER | FontStyle::VCENTER, tok::TEXT_QUIET);
        panels::drawText(uiFont::Face::Text, NOTE_TEXT_SIZE, getCentre(right), _("intercepted on the way"),
                         FontStyle::CENTER | FontStyle::VCENTER, tok::TEXT_QUIET);
    }

    void drawDefence(const SettingsPart& part, const Now& now)
    {
        const unsigned chosen = militaryNotes::getDefenceRank(NUM_RANKS, now.settings[getIndex(Setting::Defence)]);
        panels::drawHeading(part.defenceHeading, _("Primary defender"), tok::TEXT_TITLE);
        drawRightText(part.defenceHeading, _(JOB_NAMES[SOLDIER_JOBS[chosen]]), SUMMARY_TEXT_SIZE + 2.f,
                      tok::TEXT_SELECTED);
        for(unsigned rank = 0; rank < NUM_RANKS; rank++)
        {
            const Rect& tile = part.defenceRanks[rank];
            drawTile(tile, true, rank == chosen);
            if(ITexture* picture = LOADER.getMapImage(RANK_TEXTURE + rank))
                panels::drawPicture(*picture, tile);
        }
        drawNote(part.defenceNote, DEFENCE_NOTE);
    }

    void drawStatisticsButton(const Rect& button)
    {
        const RectF r = uiPainter::toRectF(button);
        const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
        const bool isOpen = statistics::isOpen();
        uiPainter::fillRoundRect(r, tok::RADIUS, isHovered || isOpen ? tok::SURFACE_HOVER : tok::SURFACE_RAISED);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isHovered || isOpen ? tok::ORNAMENT : tok::LINE);
        const std::string name = _("Statistics");
        const int textWidth = panels::getTextWidth(name, panels::BUTTON_TEXT_SIZE);
        const int left = getCentre(button).x - (textWidth + CHART_SYMBOL_SIZE + 8) / 2;
        const float top = static_cast<float>(panels::getCentreY(button)) - static_cast<float>(CHART_SYMBOL_SIZE) / 2.f;
        drawings::drawChartSymbol(
          RectF(static_cast<float>(left), top, static_cast<float>(left + CHART_SYMBOL_SIZE), top + CHART_SYMBOL_SIZE),
          drawings::BRONZE_LIGHT);
        panels::drawText(uiFont::Face::Text, panels::BUTTON_TEXT_SIZE,
                         DrawPoint(left + CHART_SYMBOL_SIZE + 8, panels::getCentreY(button)), name,
                         FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
    }

    /// The meaning of the setting under the mouse as a tooltip
    std::string getSettingTooltip(const SettingsPart& part, const Position& mouse, const GamePlayer& player,
                                  const Now& now)
    {
        const bool isLimitingReoccupation =
          player.getGameWorld().getGGS().getSelection(AddonId::DEFENDER_BEHAVIOR) == LIMITING_REOCCUPATION;
        const auto tooltip = [&](const Setting setting) {
            return militaryNotes::getTooltip(setting, now.settings, now.effects, isLimitingReoccupation);
        };
        for(const ZoneRow& row : part.zones)
        {
            if(isPointInRect(mouse, span(row.symbol, row.amount)))
                return tooltip(Setting(row.slider.setting));
        }
        if(isPointInRect(mouse, span(part.attackHeading, part.attackLabels)))
            return tooltip(Setting::Attackers);
        if(part.intercept && isPointInRect(mouse, span(part.intercept->heading, part.intercept->labels)))
            return tooltip(Setting::Defenders);
        if(isPointInRect(mouse, span(part.defenceHeading, part.defenceNote)))
            return tooltip(Setting::Defence);
        return {};
    }
} // namespace

void draw(const GamePlayer& player)
{
    if(!isShown())
        return;
    const Extras extras = getExtras(player);
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize(), getShownSettings(player), extras, place_);
    const Counts counts = getCounts(player);
    const militaryPlan::Choice& choice = militaryPlan::getChoice();
    panels::drawFrame(layout.frame);
    panels::drawHeadingLine(layout.buildingsHeading, _("Military buildings"), !choice.types.empty());
    for(size_t i = 0; i < layout.buildings.size(); i++)
    {
        const BuildingType type = militaryPlan::MILITARY_TYPES[i];
        drawCell(layout.buildings[i], LOADER.getNationIcon(player.nation, type), counts.buildings[i],
                 choice.hasType(type));
    }
    panels::drawHeadingLine(layout.soldiersHeading, _("Soldiers"), !choice.ranks.empty());
    for(unsigned rank = 0; rank < NUM_RANKS; rank++)
        drawCell(layout.ranks[rank], LOADER.getMapImage(RANK_TEXTURE + rank), counts.soldiers[rank],
                 choice.hasRank(rank));
    const bool isPlayerChangeable = isChangeable(player);
    const Coins coins = getCoins(getAcceptsCoins(player));
    panels::drawHeadingLine(layout.coinsHeading, _("Coins"), false);
    drawCoins(layout.coinsButton, coins, isPlayerChangeable);
    panels::drawText(uiFont::Face::Text, NOTE_TEXT_SIZE, getCentre(layout.coinsState), getCoinsState(coins),
                     FontStyle::CENTER | FontStyle::VCENTER, tok::TEXT_QUIET);
    panels::drawTab(layout.settingsTab, _("Settings"), extras.tab == Tab::Settings);
    panels::drawTab(layout.diplomacyTab, _("Diplomacy"), extras.tab == Tab::Diplomacy);
    const Position mouse = VIDEODRIVER.getMousePos();
    std::string tooltip;
    if(layout.settings)
    {
        const MilitarySettings& settings = GAMECLIENT.visual_settings.military_settings;
        const militaryNotes::Effects effects = militaryNotes::getEffects(player, settings);
        const Now now{settings, effects, effects.maxTroops.back()};
        panels::drawHeading(layout.settings->occupationHeading, _("Occupation"), tok::TEXT_TITLE);
        drawRightText(layout.settings->occupationHeading, _("per fortress"), SUMMARY_TEXT_SIZE, tok::TEXT);
        for(const ZoneRow& row : layout.settings->zones)
            drawZone(row, now);
        drawAttack(*layout.settings, now);
        if(layout.settings->intercept)
            drawIntercept(*layout.settings->intercept, now);
        drawDefence(*layout.settings, now);
        tooltip = getSettingTooltip(*layout.settings, mouse, player, now);
    } else if(layout.diplomacy.empty())
    {
        const Rect note(Position(layout.settingsTab.left, layout.settingsTab.bottom + SECTION_GAP),
                        Extent(INNER, NOTE_HEIGHT));
        drawLeftText(note, _("No treaties are possible in this game"), SUMMARY_TEXT_SIZE, tok::TEXT_QUIET);
    }
    for(const diplomacy::Row& row : layout.diplomacy)
    {
        diplomacy::drawRow(row, player, isPlayerChangeable);
        if(const auto button = diplomacy::getButton(row, mouse))
            tooltip = diplomacy::getTooltip(*button, player);
    }
    drawStatisticsButton(layout.statisticsButton);
    if(isPointInRect(mouse, layout.coinsButton))
        panels::drawTooltip(getCoinsTooltip(coins));
    else
        panels::drawTooltip(tooltip, TOOLTIP_WIDTH);
}

bool onLeftDown(const Position& pos, GameWorldViewer& viewer)
{
    if(!isShown())
        return false;
    const GamePlayer& player = viewer.getPlayer();
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize(), getShownSettings(player), getExtras(player), place_);
    const Hit hit = getHit(layout, pos);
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
    else if(hit.setting)
    {
        if(isChangeable(player))
            changeSetting(hit, GAMECLIENT.visual_settings.military_settings, GAMECLIENT);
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
    } else if(hit.isInside)
        place_.startDrag(layout.frame, getTitleBar(layout.frame, layout.buildingsHeading), pos);
    return hit.isInside;
}

bool onMouseMove(const Position& pos)
{
    return followMouse(place_, pos, isShown());
}

bool onLeftUp()
{
    return place_.stopDrag();
}

} // namespace graphicsMod::farView::militaryPanel
