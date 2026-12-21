// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/postcards/PostCards.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GameTime.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/course/CourseSession.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "ogl/FontStyle.h"
#include "ogl/ITexture.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace graphicsMod::postCards {

namespace {
    namespace tok = uiTokens;
    namespace panels = farView::panels;

    /// Free space inside a card
    constexpr int PAD = 10;
    constexpr int PICTURE_SIZE = 48;
    constexpr int PICTURE_LEFT = 10;
    /// The text begins right of the picture and leaves the column of the cross and the number of places free
    constexpr int TEXT_LEFT = PICTURE_LEFT + PICTURE_SIZE + PAD;
    constexpr int RIGHT_COLUMN_WIDTH = 30;
    constexpr float TEXT_SIZE = 14.f;
    constexpr int LINE_HEIGHT = 17;
    constexpr unsigned MAX_LINES = 3;
    constexpr float CARD_RADIUS = 4.f;
    constexpr float HOVER_LINE_WIDTH = 1.5f;
    /// The frame of an attack and the stripe at its left
    constexpr tok::Rgba ATTACK = tok::GAUGE_LOW;
    constexpr float ATTACK_STRIPE_WIDTH = 4.f;
    constexpr float ATTACK_LINE_WIDTH = 1.5f;
    constexpr float ATTACK_GROUND_ALPHA = 0.22f;

    struct State
    {
        CardStack stack;
        /// The messages since the last frame
        std::vector<Message> arrived;
        std::optional<unsigned> lastFrameGF;
        Position stackPos = STACK_POS;
        /// Where the cards stand in this frame
        std::array<std::optional<Rect>, MAX_CARDS> places;
        std::optional<unsigned> hoveredSlot;
    };
    State state;

    /// Real time: a card stays as long at every speed of the game and goes while it is paused, too. With reproducible
    /// frames the time of the game, so every capture shows the same.
    double getNowS()
    {
        return devConfig::isReproducible() ? gameTime::getSeconds() : VIDEODRIVER.getTickCount() / 1000.;
    }

    Durations getDurations()
    {
        return Durations{static_cast<double>(reg::value(reg::Key::ui_post_cards_s)),
                         static_cast<double>(reg::value(reg::Key::ui_post_cards_attack_s))};
    }

    std::optional<unsigned> getSlotAt(const Position& pos)
    {
        for(unsigned slot = 0; slot < MAX_CARDS; slot++)
        {
            if(state.places[slot] && isPointInRect(pos, *state.places[slot]))
                return slot;
        }
        return std::nullopt;
    }

    Rect getCloseButton(const Rect& card)
    {
        constexpr int INSET = (RIGHT_COLUMN_WIDTH - panels::CLOSE_SIZE) / 2;
        return Rect(Position(card.right - INSET - panels::CLOSE_SIZE, card.top + INSET),
                    Extent(panels::CLOSE_SIZE, panels::CLOSE_SIZE));
    }

    /// The picture of the button of the category in the post office
    unsigned getCategoryPicture(const PostCategory category)
    {
        switch(category)
        {
            case PostCategory::Military: return 30;
            case PostCategory::Geologist: return 20;
            case PostCategory::Economy: return 28;
            case PostCategory::General:
            case PostCategory::Diplomacy: break;
        }
        return 189;
    }

    ITexture* getSignTexture(const Resource resource)
    {
        // (the signs of a resource follow each other from little to much)
        unsigned index = 0;
        switch(resource.getType())
        {
            case ResourceType::Iron: index = 680; break;
            case ResourceType::Gold: index = 683; break;
            case ResourceType::Coal: index = 686; break;
            case ResourceType::Granite: index = 689; break;
            case ResourceType::Water: index = 692; break;
            case ResourceType::Fish:
            case ResourceType::Nothing: return nullptr;
        }
        return LOADER.getMapTexture(index + std::min(resource.getAmount() / 3u, 2u));
    }

    ITexture* getTexture(const Picture& picture)
    {
        switch(picture.kind)
        {
            case PictureKind::Building: return LOADER.getBuildingTex(picture.nation, picture.building);
            case PictureKind::Ship: return LOADER.getTextureN("boot_z", 12);
            case PictureKind::Sign: return getSignTexture(picture.resource);
            case PictureKind::Category: break;
        }
        return nullptr;
    }

    void drawPicture(const Picture& picture, const Rect& box)
    {
        if(ITexture* texture = getTexture(picture))
        {
            // (a picture of the map, with its HD graphic)
            const uiTheme::WorldPictureScope worldPicture;
            panels::drawFittedPicture(*texture, box);
        } else if(ITexture* symbol = LOADER.getTextureN("io", getCategoryPicture(picture.category)))
            panels::drawFittedPicture(*symbol, box);
    }

    /// The lines of the text in this width, the last one ending in dots where there are more
    std::vector<std::string> getTextLines(const std::string& text, const int maxWidth)
    {
        std::vector<std::string> lines;
        size_t start = 0;
        while(start < text.size())
        {
            const size_t end = std::min(text.find('\n', start), text.size());
            for(std::string& line : panels::getLines(text.substr(start, end - start), TEXT_SIZE, maxWidth))
                lines.push_back(std::move(line));
            start = end + 1;
        }
        if(lines.size() > MAX_LINES)
        {
            lines.resize(MAX_LINES);
            lines.back() += "...";
        }
        return lines;
    }

    /// Nothing of a card is drawn left of it: the edge of the screen, or of the window the stack stands beside
    float getClipLeft()
    {
        return state.stackPos.x == STACK_POS.x ? 0.f : static_cast<float>(state.stackPos.x - STACK_GAP);
    }

    void drawAttackFrame(const uiPainter::RectF& r, const float clipLeft, const float scale)
    {
        uiPainter::fillSoftRoundRect(r, CARD_RADIUS, tok::withAlpha(ATTACK, ATTACK_GROUND_ALPHA), scale);
        {
            // (the stripe is the left of the card, so it takes its corners)
            const uiPainter::ScissorScope stripe(uiPainter::RectF(
              std::max(r.left, clipLeft), r.top, std::max(r.left + ATTACK_STRIPE_WIDTH, clipLeft), r.bottom));
            uiPainter::fillSoftRoundRect(r, CARD_RADIUS, ATTACK, scale);
        }
        uiPainter::strokeSoftRoundRect(r, CARD_RADIUS, ATTACK_LINE_WIDTH, ATTACK, scale);
    }

    /// The ground and the edge of a card, as the windows of the views have them, with round corners
    void drawCardFrame(const Card& card, const Rect& rect, const bool isHovered)
    {
        farView::switcher::addWindowFrame(rect);
        const float scale = uiPainter::getScale();
        const uiPainter::RectF r = uiPainter::snap(uiPainter::toRectF(rect), scale);
        uiPainter::dropShadow(r, CARD_RADIUS, tok::SHADOW_OFFSET, tok::SHADOW_BLUR, tok::SHADOW);
        uiPainter::fillSoftRoundRect(r, CARD_RADIUS, tok::SURFACE, scale);
        if(card.isAttack)
            drawAttackFrame(r, getClipLeft(), scale);
        else
            uiPainter::strokeSoftRoundRect(r, CARD_RADIUS, tok::LINE_WIDTH, tok::ORNAMENT_FAINT, scale);
        if(isHovered)
        {
            uiPainter::strokeSoftRoundRect(r, CARD_RADIUS, HOVER_LINE_WIDTH, card.isAttack ? tok::BAD : tok::ORNAMENT,
                                           scale);
        }
    }

    void drawCard(const Card& card, const Rect& rect, const bool isHovered)
    {
        drawCardFrame(card, rect, isHovered);

        const int centreY = panels::getCentreY(rect);
        drawPicture(card.picture, Rect(Position(rect.left + PICTURE_LEFT, centreY - PICTURE_SIZE / 2),
                                       Extent(PICTURE_SIZE, PICTURE_SIZE)));

        const int textWidth = static_cast<int>(rect.getSize().x) - TEXT_LEFT - RIGHT_COLUMN_WIDTH;
        const std::vector<std::string> lines = getTextLines(card.text, textWidth);
        int lineY = centreY - LINE_HEIGHT * static_cast<int>(lines.size() - 1) / 2;
        for(const std::string& line : lines)
        {
            panels::drawText(uiFont::Face::Text, TEXT_SIZE, DrawPoint(rect.left + TEXT_LEFT, lineY), line,
                             FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
            lineY += LINE_HEIGHT;
        }

        const int columnCentre = rect.right - RIGHT_COLUMN_WIDTH / 2;
        if(card.places.size() > 1)
        {
            const int countY = rect.bottom - PAD - static_cast<int>(TEXT_SIZE) / 2;
            panels::drawText(uiFont::Face::Text, TEXT_SIZE, DrawPoint(columnCentre, countY),
                             "\u00D7" + std::to_string(card.places.size()), FontStyle::CENTER | FontStyle::VCENTER,
                             tok::TEXT_TITLE);
        }
        if(isHovered)
            panels::drawCloseButton(getCloseButton(rect));
    }

    /// The rectangle of a card on its way in from the left or out again
    Rect getSlidRect(const Rect& place, const float share)
    {
        const int way = -(static_cast<int>(CARD_SIZE.x) + STACK_POS.x);
        return Rect::move(place, Position(static_cast<int>(std::lround(static_cast<float>(way) * (1.f - share))), 0));
    }

    /// Forgets the cards and the messages of a part of the game the player skipped
    void dropSkipped(const unsigned currentGF)
    {
        if(isSkipped(state.lastFrameGF.value_or(currentGF), currentGF))
        {
            state.stack.clear();
            state.arrived.clear();
        }
        state.lastFrameGF = currentGF;
    }

    void takeArrived(const double nowS)
    {
        for(const Message& message : state.arrived)
            state.stack.add(message, nowS, getDurations());
        state.arrived.clear();
    }
} // namespace

bool isShown()
{
    return reg::value(reg::Key::ui_post_cards) != 0 && uiTheme::isActive();
}

void clear()
{
    state = State();
}

void onMessage(const PostMsg& msg, const GameWorldBase& world)
{
    if(isShown())
        state.arrived.push_back(read(msg, world));
}

void update(const unsigned currentGF, const Rect& chat)
{
    state.places.fill(std::nullopt);
    state.hoveredSlot.reset();
    if(!isShown())
    {
        clear();
        return;
    }
    dropSkipped(currentGF);
    // (the messages wait, so none passes unseen behind the window)
    if(gameCourse::isReviewOpen())
        return;
    const double nowS = getNowS();
    takeArrived(nowS);
    const Position mouse = VIDEODRIVER.getMousePos();
    std::vector<Rect> covered = farView::switcher::getWindowFrames();
    if(chat.getSize().y > 0)
        covered.push_back(chat);
    state.stackPos = getStackPos(VIDEODRIVER.getRenderSize(), covered);
    for(unsigned slot = 0; slot < MAX_CARDS; slot++)
    {
        if(state.stack.getCard(slot) && isPointInRect(mouse, getCardRect(state.stackPos, slot)))
            state.hoveredSlot = slot;
    }
    state.stack.update(nowS, state.hoveredSlot);
    for(unsigned slot = 0; slot < MAX_CARDS; slot++)
    {
        if(const std::optional<Card>& card = state.stack.getCard(slot))
        {
            state.places[slot] = getSlidRect(getCardRect(state.stackPos, slot), getSlideShare(*card, nowS));
        }
    }
}

void draw()
{
    const Extent screenSize = VIDEODRIVER.getRenderSize();
    const uiPainter::ScissorScope clip(
      uiPainter::RectF(getClipLeft(), 0.f, static_cast<float>(screenSize.x), static_cast<float>(screenSize.y)));
    for(unsigned slot = 0; slot < MAX_CARDS; slot++)
    {
        const std::optional<Card>& card = state.stack.getCard(slot);
        if(card && state.places[slot])
            drawCard(*card, *state.places[slot], slot == state.hoveredSlot);
    }
}

MouseResult onLeftDown(const Position& pos)
{
    MouseResult result;
    const std::optional<unsigned> slot = getSlotAt(pos);
    if(!slot)
        return result;
    result.isUsed = true;
    if(isPointInRect(pos, getCloseButton(*state.places[*slot])))
        state.stack.dismiss(*slot);
    else
        result.click = state.stack.click(*slot, getNowS(), getDurations());
    return result;
}

bool onRightDown(const Position& pos)
{
    const std::optional<unsigned> slot = getSlotAt(pos);
    if(slot)
        state.stack.dismiss(*slot);
    return slot.has_value();
}

} // namespace graphicsMod::postCards
