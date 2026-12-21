// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewDiplomacy.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "WindowManager.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/EnumRange.h"
#include "helpers/format.hpp"
#include "ingameWindows/iwDiplomacy.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "ogl/ITexture.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorld.h"
#include "world/GameWorldBase.h"

namespace graphicsMod::farView::diplomacy {

namespace {
    namespace tok = uiTokens;
    /// The buttons of the treaties at the right of the name, as high as a row of a setting
    constexpr Extent BUTTON_SIZE(32, 24);
    constexpr int BUTTON_GAP = 4;
    constexpr int SWATCH_SIZE = 10;
    constexpr int SWATCH_GAP = 6;
    constexpr int LINE_HEIGHT = 24;
    constexpr int PICTURE_PAD = 2;
    /// The text of the state of the treaties under the name, smaller than that of the rows
    constexpr float STATUS_TEXT_SIZE = 11.f;
    /// The pictures of the treaties in the window of the diplomacy of the game (numbers of "io")
    constexpr helpers::EnumArray<unsigned, PactType> PACT_PICTURES = {61, 100};
    /// The colours of the buttons by the state of their treaty, as the window of the game tints them red, yellow and
    /// green, here in the colours of the theme
    constexpr helpers::EnumArray<tok::Rgba, PactState> STATE_COLORS = {tok::LINE, tok::WARN, tok::GOOD};

    /// The state of the treaty, as the other player sees it: a suggestion of the other waits for the answer of the own
    PactState getOtherState(const GamePlayer& own, const unsigned char other, const PactType pact)
    {
        return own.getGameWorld().getPlayer(other).getPactState(pact, own.getPlayerId());
    }

    std::string getPactStatus(const GamePlayer& own, const unsigned char other, const PactType pact)
    {
        const bool isAlliance = pact == PactType::TreatyOfAlliance;
        switch(own.getPactState(pact, other))
        {
            case PactState::Accepted:
            {
                const unsigned remaining = own.getRemainingPactTime(pact, other);
                if(remaining == DURATION_INFINITE)
                    return isAlliance ? _("allied for ever") : _("non-aggression for ever");
                return helpers::format(isAlliance ? _("allied, %1% left") : _("non-aggression, %1% left"),
                                       GAMECLIENT.formatGFTime(remaining));
            }
            case PactState::InProgress: return isAlliance ? _("alliance suggested") : _("non-aggression suggested");
            case PactState::None: break;
        }
        if(getOtherState(own, other, pact) == PactState::InProgress)
            return isAlliance ? _("offers an alliance: see the messages") :
                                _("offers non-aggression: see the messages");
        return {};
    }

    void drawButton(const Rect& button, const PactType pact, const PactState state, const bool isChangeable)
    {
        const uiPainter::RectF r = uiPainter::toRectF(button);
        const bool isHovered = isChangeable && isPointInRect(VIDEODRIVER.getMousePos(), button);
        uiPainter::fillRoundRect(r, tok::RADIUS, isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH,
                                   state == PactState::None && isHovered ? tok::ORNAMENT : STATE_COLORS[state]);
        const Rect pictureBox(button.getOrigin() + Position(PICTURE_PAD, PICTURE_PAD),
                              button.getSize() - Extent(2 * PICTURE_PAD, 2 * PICTURE_PAD));
        if(ITexture* picture = LOADER.getImageN("io", PACT_PICTURES[pact]))
            panels::drawFittedPicture(*picture, pictureBox);
    }
} // namespace

Facts getFacts(const GameWorldBase& world, const unsigned char ownId)
{
    Facts facts;
    facts.isLocked = world.getGGS().lockedTeams;
    facts.hasScript = world.hasLua();
    const GamePlayer& own = world.getPlayer(ownId);
    for(unsigned i = 0; i < world.getNumPlayers(); i++)
    {
        const GamePlayer& player = world.getPlayer(i);
        if(i == ownId || !player.isUsed())
            continue;
        const auto id = static_cast<unsigned char>(i);
        bool hasPact = false;
        for(const PactType pact : helpers::enumRange<PactType>())
        {
            hasPact |=
              own.getPactState(pact, id) != PactState::None || player.getPactState(pact, ownId) != PactState::None;
        }
        facts.others.push_back(Other{id, player.isHuman(), hasPact});
    }
    return facts;
}

std::vector<unsigned char> getPartners(const Facts& facts)
{
    std::vector<unsigned char> partners;
    if(facts.isLocked)
        return partners;
    for(const Other& other : facts.others)
    {
        if(other.isHuman || facts.hasScript || other.hasPact)
            partners.push_back(other.id);
    }
    return partners;
}

Row getRow(const Position& origin, const int width, const unsigned char player)
{
    Row row;
    row.player = player;
    const int buttonsLeft = origin.x + width - 2 * static_cast<int>(BUTTON_SIZE.x) - BUTTON_GAP;
    row.alliance = Rect(Position(buttonsLeft, origin.y), BUTTON_SIZE);
    row.nonAggression = Rect(Position(row.alliance.right + BUTTON_GAP, origin.y), BUTTON_SIZE);
    row.swatch = Rect(Position(origin.x, origin.y + (LINE_HEIGHT - SWATCH_SIZE) / 2), Extent(SWATCH_SIZE, SWATCH_SIZE));
    const int nameLeft = row.swatch.right + SWATCH_GAP;
    row.name = Rect(Position(nameLeft, origin.y),
                    Extent(static_cast<unsigned>(std::max(buttonsLeft - BUTTON_GAP - nameLeft, 0)), LINE_HEIGHT));
    row.status = Rect(Position(origin.x, origin.y + LINE_HEIGHT),
                      Extent(static_cast<unsigned>(width), static_cast<unsigned>(ROW_HEIGHT - LINE_HEIGHT)));
    return row;
}

std::optional<Button> getButton(const Row& row, const Position& pos)
{
    if(isPointInRect(pos, row.alliance))
        return Button{row.player, PactType::TreatyOfAlliance};
    if(isPointInRect(pos, row.nonAggression))
        return Button{row.player, PactType::NonAgressionPact};
    return std::nullopt;
}

Action getAction(const PactState state)
{
    return state == PactState::None ? Action::Suggest : Action::Cancel;
}

void press(const Button& button, const GamePlayer& own, GameCommandFactory& factory)
{
    switch(getAction(own.getPactState(button.pact, button.player)))
    {
        case Action::Suggest:
            WINDOWMANAGER.replaceWindow(
              std::make_unique<iwSuggestPact>(button.pact, own.getGameWorld().getPlayer(button.player), factory));
            break;
        case Action::Cancel: factory.CancelPact(button.pact, button.player); break;
    }
}

std::string getStatus(const GamePlayer& own, const unsigned char other)
{
    // (an alliance forbids attacks anyway, so it hides the non-aggression pact)
    const std::string alliance = getPactStatus(own, other, PactType::TreatyOfAlliance);
    if(own.getPactState(PactType::TreatyOfAlliance, other) == PactState::Accepted)
        return alliance;
    const std::string nonAggression = getPactStatus(own, other, PactType::NonAgressionPact);
    if(alliance.empty() && nonAggression.empty())
        return _("no treaty");
    if(alliance.empty() || nonAggression.empty())
        return alliance + nonAggression;
    return alliance + ", " + nonAggression;
}

std::string getTooltip(const Button& button, const GamePlayer& own)
{
    const bool isAlliance = button.pact == PactType::TreatyOfAlliance;
    switch(own.getPactState(button.pact, button.player))
    {
        case PactState::None:
            return isAlliance ? _("Suggest a treaty of alliance: allies do not attack each other and help to "
                                  "defend each other") :
                                _("Suggest a non-aggression pact: neither attacks the other");
        case PactState::InProgress:
            return isAlliance ? _("Treaty of alliance suggested, waiting for the answer") :
                                _("Non-aggression pact suggested, waiting for the answer");
        case PactState::Accepted:
            return isAlliance ? _("Cancel the treaty of alliance: it ends when the other cancels it too") :
                                _("Cancel the non-aggression pact: it ends when the other cancels it too");
    }
    return {};
}

void drawRow(const Row& row, const GamePlayer& own, const bool isChangeable)
{
    const GamePlayer& other = own.getGameWorld().getPlayer(row.player);
    uiPainter::fillRoundRect(uiPainter::toRectF(row.swatch), tok::RADIUS_SMALL, tok::fromArgb(other.color));
    goodsPanel::drawText(uiFont::Face::Text, goodsPanel::ROW_TEXT_SIZE,
                         DrawPoint(row.name.left, goodsPanel::getCentreY(row.name)), other.name,
                         FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
    goodsPanel::drawText(uiFont::Face::Text, STATUS_TEXT_SIZE,
                         DrawPoint(row.status.left, goodsPanel::getCentreY(row.status)), getStatus(own, row.player),
                         FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT_QUIET);
    drawButton(row.alliance, PactType::TreatyOfAlliance, own.getPactState(PactType::TreatyOfAlliance, row.player),
               isChangeable);
    drawButton(row.nonAggression, PactType::NonAgressionPact, own.getPactState(PactType::NonAgressionPact, row.player),
               isChangeable);
}

} // namespace graphicsMod::farView::diplomacy
