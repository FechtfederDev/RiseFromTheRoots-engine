// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "graphicsMod/postcards/PostArchive.h"
#include "graphicsMod/postcards/PostSelection.h"
#include "ingameWindows/IngameWindow.h"
#include <array>
#include <memory>
#include <optional>
#include <vector>

class ctrlScrollBar;
class GameWorldView;
class PostBox;

/// The window of the messages in the new interface in place of the post office of the original: a list of all messages
/// with their categories at the left, the one chosen large on a sheet of parchment at the right. Display only: the post
/// office of the game stays as it is.
namespace graphicsMod::postCards {

/// The window is switched on and the new interface is shown
bool isWindowShown();
/// dskGameInterface::msgPaintAfter, before the windows are drawn: the post office of the original that was opened gives
/// its place to the new window while that is switched on, and the other way round
void syncWindow(GameWorldView& gwv, PostBox& postBox);
/// A card was clicked: the window, if it is open, shows its message
void showInOpenWindow(const Click& click);
/// dskGameInterface: a card was clicked, the map moves to its place or the window of the messages opens (true)
bool execute(const Click& click, GameWorldView& gwv, PostBox& postBox);

/// What the list can be narrowed to, from the left
constexpr std::array<Filter, 6> FILTERS = {Filter{},
                                           Filter{PostCategory::General},
                                           Filter{PostCategory::Military},
                                           Filter{PostCategory::Geologist},
                                           Filter{PostCategory::Economy},
                                           Filter{PostCategory::Diplomacy}};

class PostWindow final : public IngameWindow
{
public:
    PostWindow(GameWorldView& gwv, PostBox& postBox, const DrawPoint& pos = IngameWindow::posLastOrCenter);

    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgWheelUp(const MouseCoords& mc) override;
    bool msgWheelDown(const MouseCoords& mc) override;
    bool msgKeyDown(const KeyEvent& ke) override;

    /// What a click does
    enum class Action
    {
        ShowFilter,
        ShowRow,
        ShowNewest,
        ShowNewer,
        ShowOlder,
        ShowOldest,
        GoToPlace,
        Remove,
        RemoveAlike,
        RemoveAll,
        Accept,
        Decline,
        ShowGoal,
        ShowHelp
    };
    struct Button
    {
        Action action;
        Rect rect;
        bool isEnabled = true;
        /// The filter or the row
        unsigned index = 0;
    };
    /// Everything that can be clicked now
    std::vector<Button> getButtons() const;
    const PostSelection& getSelection() const { return selection_; }
    void show(const Entry& entry);

protected:
    void drawContent() override;

private:
    struct Layout
    {
        std::array<Rect, FILTERS.size()> filters;
        Rect list, removeAll, sheet, goal, help;
    };
    Layout getLayout() const;
    void addSheetButtons(std::vector<Button>& buttons, const Rect& sheet) const;

    void drawFilter(const Button& button) const;
    void drawRow(const Button& button, const Group& group, bool isChosen) const;
    void drawSheet(const Rect& sheet) const;
    /// With the place of the message shown among the messages alike
    void drawButton(const Button& button, unsigned shownIndex, unsigned numAlike) const;

    void execute(Action action, unsigned index);
    void answer(bool isAccepted);
    /// Removes the messages here and from the post office
    void remove(const std::vector<unsigned>& ids);
    /// Takes over the messages of the post office that came while the window was switched off
    void takeOver();
    void updateScrollBar();
    void scrollToShown();

    GameWorldView& gwv_;
    PostBox& postBox_;
    PostSelection selection_;
    ctrlScrollBar* scrollBar_;
};

} // namespace graphicsMod::postCards
