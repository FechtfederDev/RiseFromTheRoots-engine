// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/postcards/PostWindow.h"
#include "CollisionDetection.h"
#include "EventManager.h"
#include "Loader.h"
#include "WindowManager.h"
#include "controls/ctrlScrollBar.h"
#include "desktops/Desktop.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/postcards/PostCards.h"
#include "graphicsMod/postcards/PostDrawing.h"
#include "graphicsMod/postcards/PostParchment.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/format.hpp"
#include "ingameWindows/iwHelp.h"
#include "ingameWindows/iwMissionStatement.h"
#include "ingameWindows/iwPostWindow.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostMsg.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "gameData/GameConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <chrono>
#include <string>

namespace graphicsMod::postCards {

namespace {
    namespace tok = uiTokens;
    namespace panels = farView::panels;

    constexpr unsigned ID_SCROLL_BAR = 0;
    constexpr Extent WINDOW_SIZE(720, 580);
    /// Free space to the frame and between the list and the sheet
    constexpr int PAD = 10;
    constexpr int LIST_WIDTH = 290;
    constexpr int FILTER_HEIGHT = 42;
    constexpr int FILTER_GAP = 4;
    constexpr int FILTER_PICTURE_SIZE = 24;
    constexpr int ROW_HEIGHT = 52;
    constexpr int ROW_STEP = 55;
    constexpr int ROW_PICTURE_SIZE = 44;
    constexpr int ROW_PAD = 6;
    constexpr int ROW_TEXT_LEFT = ROW_PICTURE_SIZE + 2 * ROW_PAD + 4;
    constexpr float ROW_TEXT_SIZE = 14.f;
    /// The middle of the text and of its age in a row, for a text of one line and of two
    struct RowLines
    {
        int first, step, age;
    };
    constexpr RowLines ROW_ONE_LINE = {17, 0, 36};
    constexpr RowLines ROW_TWO_LINES = {11, 15, 42};
    constexpr float UNREAD_STRIPE_WIDTH = 3.f;
    constexpr int SCROLL_BAR_WIDTH = 20;
    constexpr int BUTTON_HEIGHT = 26;
    constexpr int SMALL_BUTTON_WIDTH = 120;

    /// On the sheet
    constexpr int SHEET_PAD = 20;
    constexpr int SHEET_HEAD_HEIGHT = 30;
    constexpr float SHEET_NOTE_SIZE = 13.f;
    constexpr float SHEET_TEXT_SIZE = 22.f;
    constexpr int SHEET_LINE_HEIGHT = 25;
    constexpr unsigned SHEET_MAX_LINES = 5;
    constexpr int SHEET_PICTURE_SIZE = 190;
    /// A symbol of a category is small: larger only as far as it stays clear
    constexpr int SHEET_SYMBOL_SIZE = 72;
    constexpr int SHEET_BUTTON_HEIGHT = 28;
    constexpr int SHEET_BUTTON_GAP = 8;
    constexpr int SHEET_STEP_WIDTH = 30;
    constexpr int SHEET_STEP_GAP = 4;
    constexpr int ARROW_SIZE = 4;
    constexpr int ARROW_STEP = 6;
    constexpr float ARROW_LINE_WIDTH = 1.5f;
    constexpr int SHEET_COUNT_WIDTH = 100;

    std::string getName(const Filter& filter)
    {
        if(!filter)
            return _("All");
        switch(*filter)
        {
            case PostCategory::Military: return _("Military");
            case PostCategory::Geologist: return _("Geologists");
            case PostCategory::Economy: return _("Economy");
            case PostCategory::Diplomacy: return _("Diplomacy");
            case PostCategory::General: break;
        }
        // (without "messages" it is the rank of the soldier)
        return _("General messages");
    }

    bool isHovered(const Rect& rect) { return isPointInRect(VIDEODRIVER.getMousePos(), rect); }

    /// A button on the sheet drawn with ink; the main one of the message filled
    void drawSheetButton(const Rect& rect, const std::string& name, const bool isMain, const bool isEnabled)
    {
        namespace sheet = parchment;
        const uiPainter::RectF r = uiPainter::toRectF(rect);
        const bool isLit = isEnabled && isHovered(rect);
        const float ground = isMain ? (isLit ? 1.f : 0.86f) : (isLit ? 0.18f : 0.06f);
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::withAlpha(sheet::INK, ground));
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH,
                                   tok::withAlpha(sheet::INK, isEnabled ? 0.6f : 0.25f));
        const tok::Rgba color = isMain ? sheet::ON_INK : tok::withAlpha(sheet::INK, isEnabled ? 1.f : 0.35f);
        panels::drawText(uiFont::Face::Text, panels::BUTTON_TEXT_SIZE, panels::getCentre(rect), name,
                         FontStyle::CENTER | FontStyle::VCENTER, color);
    }

    /// A button to step through the messages alike: arrows to the left or the right, two to the end
    void drawStepButton(const Rect& rect, const bool isLeft, const int numArrows, const bool isEnabled)
    {
        drawSheetButton(rect, "", false, isEnabled);
        const DrawPoint centre = panels::getCentre(rect);
        const int tip = isLeft ? -ARROW_SIZE / 2 : ARROW_SIZE / 2;
        for(int i = 0; i < numArrows; i++)
        {
            const int x = centre.x + (2 * i - numArrows + 1) * ARROW_STEP / 2;
            uiPainter::polyline({DrawPoint(x - tip, centre.y - ARROW_SIZE), DrawPoint(x + tip, centre.y),
                                 DrawPoint(x - tip, centre.y + ARROW_SIZE)},
                                ARROW_LINE_WIDTH, tok::withAlpha(parchment::INK, isEnabled ? 1.f : 0.35f),
                                uiPainter::getScale());
        }
    }

    /// The rectangles of buttons side by side that share the width of the sheet
    std::vector<Rect> getButtonRow(const Rect& sheet, const unsigned numButtons)
    {
        const int room = static_cast<int>(sheet.getSize().x) - 2 * SHEET_PAD;
        const auto count = static_cast<int>(numButtons);
        const int width = (room - (count - 1) * SHEET_BUTTON_GAP) / count;
        std::vector<Rect> rects;
        rects.reserve(numButtons);
        for(int i = 0; i < count; i++)
        {
            rects.push_back(Rect(Position(sheet.left + SHEET_PAD + i * (width + SHEET_BUTTON_GAP),
                                          sheet.bottom - SHEET_PAD - SHEET_BUTTON_HEIGHT),
                                 Extent(width, SHEET_BUTTON_HEIGHT)));
        }
        return rects;
    }

    /// Right of the cards of the new messages where the window has room there, else in the middle
    DrawPoint getFirstPos()
    {
        const Extent screenSize = VIDEODRIVER.getRenderSize();
        const Position centred = (Position(screenSize) - Position(WINDOW_SIZE)) / 2;
        const int besideCards = STACK_POS.x + static_cast<int>(CARD_SIZE.x) + STACK_GAP;
        const bool hasRoom = besideCards + static_cast<int>(WINDOW_SIZE.x) <= static_cast<int>(screenSize.x);
        if(!isShown() || centred.x >= besideCards || !hasRoom)
            return IngameWindow::posCenter;
        return DrawPoint(besideCards, centred.y);
    }
} // namespace

bool isWindowShown()
{
    return reg::value(reg::Key::ui_post_window) != 0 && uiTheme::isActive();
}

void syncWindow(GameWorldView& gwv, PostBox& postBox)
{
    IngameWindow* const window = WINDOWMANAGER.findNonModalWindow(CGI_POSTOFFICE);
    const bool isNew = dynamic_cast<PostWindow*>(window) != nullptr;
    if(!window || isNew == isWindowShown())
        return;
    Window* active = WINDOWMANAGER.getTopMostWindow();
    if(WINDOWMANAGER.isDesktopActive())
        active = WINDOWMANAGER.getCurrentDesktop();
    const DrawPoint centred = DrawPoint(VIDEODRIVER.getRenderSize() - window->getSize()) / 2;
    // (the original was never moved: the new window has another size and a place of its own)
    const DrawPoint pos = window->getPos() == centred ? getFirstPos() : IngameWindow::posLastOrCenter;
    // Closed before the other one is made: the settings keep the post office as open
    window->close();
    if(isNew)
        WINDOWMANAGER.show(std::make_unique<iwPostWindow>(gwv, postBox));
    else
        WINDOWMANAGER.show(std::make_unique<PostWindow>(gwv, postBox, pos));
    if(active && active != window)
        WINDOWMANAGER.setActiveWindow(*active);
}

void showInOpenWindow(const Click& click)
{
    auto* const window = dynamic_cast<PostWindow*>(WINDOWMANAGER.findNonModalWindow(CGI_POSTOFFICE));
    const Entry* const entry = getArchive().findLatest(click.text, click.pos);
    if(!window || !entry)
        return;
    window->show(*entry);
    // The click on the card made the desktop active: the keys of the window go on with the message shown
    WINDOWMANAGER.setActiveWindow(*window);
}

bool execute(const Click& click, GameWorldView& gwv, PostBox& postBox)
{
    const bool opensPostOffice = click.opensPostOffice();
    // (made anew if it is open, so it shows the latest message)
    if(opensPostOffice)
    {
        WINDOWMANAGER.replaceWindow(std::make_unique<iwPostWindow>(gwv, postBox));
        syncWindow(gwv, postBox);
    } else
        gwv.moveToMapPt(click.pos);
    showInOpenWindow(click);
    return opensPostOffice;
}

PostWindow::PostWindow(GameWorldView& gwv, PostBox& postBox, const DrawPoint& pos)
    : IngameWindow(CGI_POSTOFFICE, pos, WINDOW_SIZE, _("Messages"), LOADER.getImageN("resource", 41)), gwv_(gwv),
      postBox_(postBox), selection_(getArchive())
{
    takeOver();
    selection_ = PostSelection(getArchive());
    const Rect list = getLayout().list;
    const DrawPoint barPos = DrawPoint(list.right - SCROLL_BAR_WIDTH, list.top) - getDrawPos();
    scrollBar_ = addScrollBar(ID_SCROLL_BAR, barPos, Extent(SCROLL_BAR_WIDTH, list.getSize().y), SCROLL_BAR_WIDTH,
                              TextureColor::Grey, (list.getSize().y + ROW_STEP - ROW_HEIGHT) / ROW_STEP);
    updateScrollBar();
    scrollToShown();
}

void PostWindow::show(const Entry& entry)
{
    selection_.show(entry);
    updateScrollBar();
    scrollToShown();
}

void PostWindow::takeOver()
{
    for(unsigned i = 0; i < postBox_.getNumMsgs(); i++)
    {
        const PostMsg& msg = *postBox_.getMsg(i);
        if(!getArchive().hasMessage(msg))
            getArchive().add(msg, gwv_.getWorld());
    }
}

PostWindow::Layout PostWindow::getLayout() const
{
    const DrawPoint origin = getDrawPos() + DrawPoint(contentOffset) + DrawPoint(PAD, PAD);
    const DrawPoint end = getDrawPos() + DrawPoint(contentOffset) + DrawPoint(getIwSize()) - DrawPoint(PAD, PAD);
    const int buttonTop = end.y - BUTTON_HEIGHT;
    const int filterStep = (LIST_WIDTH + FILTER_GAP) / static_cast<int>(FILTERS.size());
    const int listTop = origin.y + FILTER_HEIGHT + PAD;
    const int sheetLeft = origin.x + LIST_WIDTH + PAD;
    const auto getFilter = [&](const int i) {
        return Rect(Position(origin.x + i * filterStep, origin.y), Extent(filterStep - FILTER_GAP, FILTER_HEIGHT));
    };
    return Layout{{getFilter(0), getFilter(1), getFilter(2), getFilter(3), getFilter(4), getFilter(5)},
                  Rect(Position(origin.x, listTop), Extent(LIST_WIDTH, buttonTop - PAD - listTop)),
                  Rect(Position(origin.x, buttonTop), Extent(LIST_WIDTH, BUTTON_HEIGHT)),
                  Rect(Position(sheetLeft, origin.y), Extent(end.x - sheetLeft, buttonTop - PAD - origin.y)),
                  Rect(Position(sheetLeft, buttonTop), Extent(SMALL_BUTTON_WIDTH, BUTTON_HEIGHT)),
                  Rect(Position(end.x - SMALL_BUTTON_WIDTH, buttonTop), Extent(SMALL_BUTTON_WIDTH, BUTTON_HEIGHT))};
}

std::vector<PostWindow::Button> PostWindow::getButtons() const
{
    const Layout layout = getLayout();
    std::vector<Button> buttons;
    buttons.reserve(FILTERS.size());
    for(unsigned i = 0; i < FILTERS.size(); i++)
        buttons.push_back(Button{Action::ShowFilter, layout.filters[i], true, i});

    const auto numRows = static_cast<unsigned>(selection_.getGroups().size());
    const unsigned firstRow = scrollBar_->getScrollPos();
    const bool canScroll = numRows > scrollBar_->getPageSize();
    const int rowWidth = LIST_WIDTH - (canScroll ? SCROLL_BAR_WIDTH + FILTER_GAP : 0);
    for(unsigned row = firstRow; row < std::min(numRows, firstRow + scrollBar_->getPageSize()); row++)
    {
        const Position pos(layout.list.left, layout.list.top + static_cast<int>(row - firstRow) * ROW_STEP);
        buttons.push_back(Button{Action::ShowRow, Rect(pos, Extent(rowWidth, ROW_HEIGHT)), true, row});
    }
    const bool canRemove = !getArchive().getRemovable(selection_.getFilter()).empty();
    buttons.push_back(Button{Action::RemoveAll, layout.removeAll, canRemove});
    if(!postBox_.getCurrentMissionGoal().empty())
        buttons.push_back(Button{Action::ShowGoal, layout.goal});
    buttons.push_back(Button{Action::ShowHelp, layout.help});
    addSheetButtons(buttons, layout.sheet);
    return buttons;
}

void PostWindow::addSheetButtons(std::vector<Button>& buttons, const Rect& sheet) const
{
    const std::vector<Group> groups = selection_.getGroups();
    const std::optional<PostSelection::Place> place = selection_.getPlace(groups);
    if(!place)
        return;
    const Entry& shown = *groups[place->row].entries[place->index];
    const auto numAlike = static_cast<unsigned>(groups[place->row].entries.size());

    std::vector<Action> actions;
    if(shown.question)
        actions = {Action::Accept, Action::Decline};
    else if(shown.message.pos.isValid())
        actions.push_back(Action::GoToPlace);
    actions.push_back(Action::Remove);
    if(numAlike > 1)
        actions.push_back(Action::RemoveAlike);
    const std::vector<Rect> rects = getButtonRow(sheet, static_cast<unsigned>(std::max<size_t>(actions.size(), 2)));
    // (a single button keeps the width of two and stands in the middle)
    const int shift = actions.size() == 1 ? (rects[1].left - rects[0].left) / 2 : 0;
    for(unsigned i = 0; i < actions.size(); i++)
        buttons.push_back(Button{actions[i], Rect::move(rects[i], Position(shift, 0))});

    if(numAlike > 1)
    {
        const int top = rects[0].top - SHEET_PAD / 2 - SHEET_BUTTON_HEIGHT;
        const int centre = panels::getCentre(sheet).x;
        const Extent size(SHEET_STEP_WIDTH, SHEET_BUTTON_HEIGHT);
        constexpr int STEP = SHEET_STEP_WIDTH + SHEET_STEP_GAP;
        const int left = centre - SHEET_COUNT_WIDTH / 2 - SHEET_STEP_WIDTH;
        const int right = centre + SHEET_COUNT_WIDTH / 2;
        const bool hasNewer = place->index > 0;
        const bool hasOlder = place->index + 1 < numAlike;
        buttons.push_back(Button{Action::ShowNewest, Rect(Position(left - STEP, top), size), hasNewer});
        buttons.push_back(Button{Action::ShowNewer, Rect(Position(left, top), size), hasNewer});
        buttons.push_back(Button{Action::ShowOlder, Rect(Position(right, top), size), hasOlder});
        buttons.push_back(Button{Action::ShowOldest, Rect(Position(right + STEP, top), size), hasOlder});
    }
}

void PostWindow::updateScrollBar()
{
    const auto numRows = static_cast<unsigned>(selection_.getGroups().size());
    scrollBar_->setRange(static_cast<unsigned short>(numRows));
    // (the bar keeps its position when the list gets shorter: no empty rows under the last one)
    const unsigned pageSize = scrollBar_->getPageSize();
    const unsigned lastPos = numRows > pageSize ? numRows - pageSize : 0u;
    if(scrollBar_->getScrollPos() > lastPos)
        scrollBar_->setScrollPos(static_cast<unsigned short>(lastPos));
}

void PostWindow::scrollToShown()
{
    const std::optional<PostSelection::Place> place = selection_.getPlace(selection_.getGroups());
    if(!place)
        return;
    const auto row = static_cast<int>(place->row);
    const int first = scrollBar_->getScrollPos();
    const int last = first + scrollBar_->getPageSize() - 1;
    scrollBar_->scroll(row < first ? row - first : std::max(0, row - last));
}

void PostWindow::drawContent()
{
    updateScrollBar();
    selection_.showAny();
    selection_.setShownRead();
    const Layout layout = getLayout();
    const std::vector<Group> groups = selection_.getGroups();
    const std::optional<PostSelection::Place> place = selection_.getPlace(groups);
    const unsigned numAlike = place ? static_cast<unsigned>(groups[place->row].entries.size()) : 0u;
    if(groups.empty())
    {
        panels::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, panels::getCentre(layout.list), _("No letters!"),
                         FontStyle::CENTER | FontStyle::VCENTER, tok::TEXT_QUIET);
    }
    drawSheet(layout.sheet);
    std::optional<Filter> hoveredFilter;
    for(const Button& button : getButtons())
    {
        if(button.action == Action::ShowFilter)
        {
            drawFilter(button);
            if(isHovered(button.rect))
                hoveredFilter = FILTERS[button.index];
        } else if(button.action == Action::ShowRow)
            drawRow(button, groups[button.index], place && place->row == button.index);
        else
            drawButton(button, place ? place->index : 0u, numAlike);
    }
    if(hoveredFilter)
        panels::drawTooltip(getName(*hoveredFilter));
}

void PostWindow::drawFilter(const Button& button) const
{
    const Filter& filter = FILTERS[button.index];
    const bool isChosen = filter == selection_.getFilter();
    const uiPainter::RectF r = uiPainter::toRectF(button.rect);
    if(isChosen || isHovered(button.rect))
        uiPainter::fillRoundRect(r, tok::RADIUS, isChosen ? tok::ACCENT_SOFT : tok::SURFACE_HOVER);
    uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isChosen ? tok::ORNAMENT : tok::LINE);

    const DrawPoint centre = panels::getCentre(button.rect);
    const int pictureY = button.rect.top + 2 + FILTER_PICTURE_SIZE / 2;
    if(filter)
    {
        drawCategory(*filter, Rect(Position(centre.x - FILTER_PICTURE_SIZE / 2, pictureY - FILTER_PICTURE_SIZE / 2),
                                   Extent(FILTER_PICTURE_SIZE, FILTER_PICTURE_SIZE)));
    } else
    {
        panels::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, DrawPoint(centre.x, pictureY), getName(filter),
                         FontStyle::CENTER | FontStyle::VCENTER, isChosen ? tok::TEXT_SELECTED : tok::TEXT);
    }
    const bool hasUnread = getArchive().getNumUnread(filter) > 0;
    panels::drawText(uiFont::Face::Text, panels::HINT_TEXT_SIZE, DrawPoint(centre.x, button.rect.bottom - 9),
                     std::to_string(getArchive().getNumMessages(filter)), FontStyle::CENTER | FontStyle::VCENTER,
                     hasUnread ? tok::TEXT_SELECTED : tok::TEXT_QUIET);
}

void PostWindow::drawRow(const Button& button, const Group& group, const bool isChosen) const
{
    const Rect& rect = button.rect;
    const Entry& latest = group.getLatest();
    const bool isAttack = latest.message.isAttack;
    const bool isUnread = group.hasUnread();
    const uiPainter::RectF r = uiPainter::toRectF(rect);
    if(isAttack)
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::withAlpha(tok::GAUGE_LOW, ATTACK_GROUND_ALPHA));
    if(isChosen || isHovered(rect))
        uiPainter::fillRoundRect(r, tok::RADIUS, isChosen ? tok::ACCENT_SOFT : tok::SURFACE_HOVER);
    if(isAttack || isChosen)
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isChosen ? tok::ORNAMENT : tok::GAUGE_LOW);
    if(isUnread)
    {
        uiPainter::fillRect(
          uiPainter::RectF(r.left, r.top + tok::RADIUS, r.left + UNREAD_STRIPE_WIDTH, r.bottom - tok::RADIUS),
          isAttack ? tok::GAUGE_LOW : tok::TEXT_SELECTED);
    }
    drawPicture(latest.message.picture,
                Rect(Position(rect.left + ROW_PAD, panels::getCentreY(rect) - ROW_PICTURE_SIZE / 2),
                     Extent(ROW_PICTURE_SIZE, ROW_PICTURE_SIZE)));

    const int textWidth = static_cast<int>(rect.getSize().x) - ROW_TEXT_LEFT - ROW_PAD;
    const std::vector<std::string> lines =
      getTextLines(latest.message.text, uiFont::Face::Text, ROW_TEXT_SIZE, textWidth, 2);
    const RowLines& rowLines = lines.size() > 1 ? ROW_TWO_LINES : ROW_ONE_LINE;
    const int ageY = rect.top + rowLines.age;
    int lineY = rect.top + rowLines.first;
    for(const std::string& line : lines)
    {
        panels::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, DrawPoint(rect.left + ROW_TEXT_LEFT, lineY), line,
                         FontStyle::LEFT | FontStyle::VCENTER, isUnread || isChosen ? tok::TEXT : tok::TEXT_QUIET);
        lineY += rowLines.step;
    }
    const unsigned currentGF = gwv_.getWorld().getEvMgr().getCurrentGF();
    panels::drawText(uiFont::Face::Text, panels::HINT_TEXT_SIZE, DrawPoint(rect.left + ROW_TEXT_LEFT, ageY),
                     getAgeText(getAgeS(latest.gf, currentGF)), FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT_QUIET);
    if(group.entries.size() > 1)
    {
        panels::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, DrawPoint(rect.right - ROW_PAD, ageY),
                         "\u00D7" + std::to_string(group.entries.size()), FontStyle::RIGHT | FontStyle::VCENTER,
                         tok::TEXT_TITLE);
    }
}

void PostWindow::drawSheet(const Rect& sheet) const
{
    parchment::draw(sheet);
    const DrawPoint centre = panels::getCentre(sheet);
    const Entry* shown = selection_.getShown();
    if(!shown)
        return;
    const Message& message = shown->message;

    const int headY = sheet.top + SHEET_PAD;
    panels::drawHeading(Rect(Position(sheet.left + SHEET_PAD, headY - 8), Extent(150, 16)),
                        getName(message.picture.category), parchment::INK_QUIET);
    const unsigned currentGF = gwv_.getWorld().getEvMgr().getCurrentGF();
    panels::drawText(uiFont::Face::Text, SHEET_NOTE_SIZE, DrawPoint(sheet.right - SHEET_PAD, headY),
                     getAgeText(getAgeS(shown->gf, currentGF)), FontStyle::RIGHT | FontStyle::VCENTER,
                     parchment::INK_QUIET);
    const auto lineY = static_cast<float>(sheet.top + SHEET_HEAD_HEIGHT + 4);
    uiPainter::line(static_cast<float>(sheet.left + SHEET_PAD), lineY, static_cast<float>(sheet.right - SHEET_PAD),
                    lineY, tok::LINE_WIDTH, tok::withAlpha(parchment::INK_QUIET, 0.5f));

    const bool isSymbol = message.picture.kind == PictureKind::Category;
    const int size = isSymbol ? SHEET_SYMBOL_SIZE : SHEET_PICTURE_SIZE;
    const int pictureY = sheet.top + SHEET_HEAD_HEIGHT + SHEET_PAD + SHEET_PICTURE_SIZE / 2;
    drawLargePicture(message.picture, Rect(Position(centre.x - size / 2, pictureY - size / 2), Extent(size, size)));

    int textY = pictureY + SHEET_PICTURE_SIZE / 2 + SHEET_PAD;
    const int textWidth = static_cast<int>(sheet.getSize().x) - 2 * SHEET_PAD;
    for(const std::string& line :
        getTextLines(message.text, uiFont::Face::Letter, SHEET_TEXT_SIZE, textWidth, SHEET_MAX_LINES))
    {
        panels::drawText(uiFont::Face::Letter, SHEET_TEXT_SIZE, DrawPoint(centre.x, textY), line,
                         FontStyle::CENTER | FontStyle::VCENTER, parchment::INK);
        textY += SHEET_LINE_HEIGHT;
    }
    panels::drawText(uiFont::Face::Text, SHEET_NOTE_SIZE, DrawPoint(centre.x, textY + 4),
                     helpers::format(_("Game time %1%"), GAMECLIENT.formatGFTime(shown->gf)),
                     FontStyle::CENTER | FontStyle::VCENTER, parchment::INK_QUIET);
}

void PostWindow::drawButton(const Button& button, const unsigned shownIndex, const unsigned numAlike) const
{
    switch(button.action)
    {
        case Action::ShowFilter:
        case Action::ShowRow: break;
        case Action::ShowNewest: drawStepButton(button.rect, true, 2, button.isEnabled); break;
        case Action::ShowOldest: drawStepButton(button.rect, false, 2, button.isEnabled); break;
        case Action::ShowNewer:
        {
            drawStepButton(button.rect, true, 1, button.isEnabled);
            const DrawPoint countPos(button.rect.right + SHEET_COUNT_WIDTH / 2, panels::getCentreY(button.rect));
            panels::drawText(uiFont::Face::Text, ROW_TEXT_SIZE, countPos,
                             helpers::format(_("%1% of %2%"), shownIndex + 1, numAlike),
                             FontStyle::CENTER | FontStyle::VCENTER, parchment::INK);
            break;
        }
        case Action::ShowOlder: drawStepButton(button.rect, false, 1, button.isEnabled); break;
        case Action::GoToPlace: drawSheetButton(button.rect, _("Go to place"), true, true); break;
        case Action::Accept: drawSheetButton(button.rect, _("Accept"), true, true); break;
        case Action::Decline: drawSheetButton(button.rect, _("Decline"), false, true); break;
        case Action::Remove: drawSheetButton(button.rect, _("Delete this"), false, true); break;
        case Action::RemoveAlike:
            drawSheetButton(button.rect, helpers::format(_("Delete all %1%"), numAlike), false, true);
            break;
        case Action::RemoveAll:
        {
            const Filter& filter = selection_.getFilter();
            panels::drawToggleButton(button.rect,
                                     filter ? helpers::format(_("Delete all: %1%"), getName(filter)) :
                                              std::string(_("Delete all messages")),
                                     false, button.isEnabled);
            break;
        }
        case Action::ShowGoal: panels::drawToggleButton(button.rect, _("Mission goal"), false); break;
        case Action::ShowHelp: panels::drawToggleButton(button.rect, _("Help"), false); break;
    }
}

bool PostWindow::msgLeftDown(const MouseCoords& mc)
{
    if(!isMinimized())
    {
        for(const Button& button : getButtons())
        {
            if(isPointInRect(mc.pos, button.rect))
            {
                if(button.isEnabled)
                    execute(button.action, button.index);
                return true;
            }
        }
    }
    return IngameWindow::msgLeftDown(mc);
}

bool PostWindow::msgWheelUp(const MouseCoords& mc)
{
    if(!isMinimized() && isPointInRect(mc.pos, getLayout().list))
        scrollBar_->scroll(-1);
    return true;
}

bool PostWindow::msgWheelDown(const MouseCoords& mc)
{
    if(!isMinimized() && isPointInRect(mc.pos, getLayout().list))
        scrollBar_->scroll(1);
    return true;
}

bool PostWindow::msgKeyDown(const KeyEvent& ke)
{
    switch(ke.kt)
    {
        default: break;
        case KeyType::Delete:
#ifdef __APPLE__
        case KeyType::Backspace: // Macs usually have no delete key on small keyboards
#endif
            execute(Action::Remove, 0);
            return true;
    }
    // (the keys of the post office)
    switch(ke.c)
    {
        case '+': execute(Action::ShowNewer, 0); return true;
        case '-': execute(Action::ShowOlder, 0); return true;
        case 'g': execute(Action::GoToPlace, 0); return true;
        default: return false;
    }
}

void PostWindow::execute(const Action action, const unsigned index)
{
    const Entry* shown = selection_.getShown();
    switch(action)
    {
        case Action::ShowFilter: selection_.setFilter(FILTERS[index]); break;
        case Action::ShowRow: selection_.showRow(index); break;
        case Action::ShowNewest: selection_.showNewestAlike(); break;
        case Action::ShowNewer: selection_.showNewer(); break;
        case Action::ShowOlder: selection_.showOlder(); break;
        case Action::ShowOldest: selection_.showOldestAlike(); break;
        case Action::GoToPlace:
            if(shown && shown->message.pos.isValid())
                gwv_.moveToMapPt(shown->message.pos);
            break;
        case Action::Remove:
            if(shown)
                remove({shown->id});
            break;
        case Action::RemoveAlike:
        {
            const std::vector<Group> groups = selection_.getGroups();
            std::vector<unsigned> ids;
            if(const auto place = selection_.getPlace(groups))
            {
                for(const Entry* entry : groups[place->row].entries)
                    ids.push_back(entry->id);
            }
            remove(ids);
            break;
        }
        case Action::RemoveAll: remove(getArchive().getRemovable(selection_.getFilter())); break;
        case Action::Accept: answer(true); break;
        case Action::Decline: answer(false); break;
        case Action::ShowGoal:
            WINDOWMANAGER.show(std::make_unique<iwMissionStatement>(_("Diary"), postBox_.getCurrentMissionGoal(), false,
                                                                    iwMissionStatement::IM_AVATAR9));
            break;
        case Action::ShowHelp:
            WINDOWMANAGER.replaceWindow(std::make_unique<iwHelp>(
              _("All messages of the game stand in this window, the latest at the top, messages alike in one row. The "
                "symbols above the list show one category only. The message chosen stands at the right with its age "
                "and its time of the game. With the key Delete it goes, with + and - the newer or older one is shown, "
                "with g the map moves to its place.")));
            break;
    }
    updateScrollBar();
    if(action != Action::GoToPlace)
        scrollToShown();
}

void PostWindow::answer(const bool isAccepted)
{
    const Entry* shown = selection_.getShown();
    if(!shown || !shown->question)
        return;
    const Question& question = *shown->question;
    const auto player = static_cast<unsigned char>(question.playerId);
    // To end a treaty is to cancel it, as it is to decline a new one. To keep one needs no answer.
    bool isAnswered = true;
    if(question.isOffer && isAccepted)
        isAnswered = GAMECLIENT.AcceptPact(question.pactId, question.pact, player);
    else if(question.isOffer || isAccepted)
        isAnswered = GAMECLIENT.CancelPact(question.pact, player);
    if(isAnswered)
        remove({shown->id});
}

void PostWindow::remove(const std::vector<unsigned>& ids)
{
    for(const unsigned id : ids)
    {
        const Entry* entry = getArchive().find(id);
        if(!entry)
            continue;
        for(unsigned i = 0; i < postBox_.getNumMsgs(); i++)
        {
            if(isOf(*entry, *postBox_.getMsg(i)))
            {
                postBox_.deleteMsg(i);
                break;
            }
        }
        onMessageDeleted(entry->message);
    }
    selection_.remove(ids);
}

} // namespace graphicsMod::postCards
