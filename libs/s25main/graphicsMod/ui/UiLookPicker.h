// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiMenuTree.h"
#include "UiPainter.h"
#include "Window.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

class glArchivItem_Bitmap;

/// A window over a desktop with the choices for a field of a row (the portrait, colour, nation, team or state of a
/// player in the game lobby) instead of stepping through them with each click: pictures with their names, colour
/// swatches or a list of texts. A click on an entry chooses it and closes the window, Escape or a click beside it
/// closes it without a change.
namespace graphicsMod::uiLookPicker {

/// How the entries are shown
enum class Kind
{
    /// Pictures with their names below them (portraits)
    Pictures,
    /// Squares of the colours
    Swatches,
    /// Texts, with a symbol before them if there is one
    List
};

struct Entry
{
    std::string text;
    glArchivItem_Bitmap* picture = nullptr;
    unsigned color = 0;
    std::optional<uiMenuTree::Symbol> symbol = std::nullopt;
    /// Name of another player who has the entry, empty if no other player has it
    std::string owner = {};
    /// The entry belongs to another player and cannot be chosen (the colours are unique)
    bool isTaken = false;
};

struct Choices
{
    Kind kind;
    std::string title;
    /// Who chooses, shown beside the title
    std::string subject;
    std::vector<Entry> entries;
    /// Entry the player has now
    std::optional<unsigned> current;
    /// A line below the entries
    std::string note;
};

/// The entry can be chosen with a click: it exists and no other player has taken it
bool isChoosable(const Choices& choices, unsigned index);

/// Places of the parts of the window in units of the desktop
struct Layout
{
    uiPainter::RectF frame;
    uiPainter::RectF close;
    /// Top and size of the title, middle of the line of the note
    float titleTop, titleSize, noteMiddle;
    std::vector<uiPainter::RectF> cells;
};

/// The window below the field that opens it (anchor), above it if there is no room below, and always inside the
/// visible part of the desktop. lineHeight: height of the text of the entries, the cells grow if it does not fit.
/// titleWidth: width of the title and the subject beside it, the window is at least as wide with its close button.
Layout getLayout(const Choices& choices, const uiPainter::RectF& anchor, const uiPainter::RectF& visible,
                 float lineHeight, float titleWidth = 0.f);

class Picker : public Window
{
public:
    /// The choices are read anew for each frame and each click, so they follow changes of the other players
    using Source = std::function<Choices()>;
    using Choose = std::function<void(unsigned index)>;

    /// A control of the desktop above all others (the highest ID), hidden until it is opened
    Picker(Window* parent, unsigned id);

    /// Opens the window at the field (units of the screen)
    void open(const Rect& anchor, Source source, Choose choose);
    void close();
    bool isOpen() const { return isVisible(); }
    Choices getChoices() const;
    /// Places of the parts as they are drawn now
    Layout getCurrentLayout(const Choices& choices) const;

    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgRightDown(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    bool msgKeyDown(const KeyEvent& ke) override;

protected:
    void drawImpl() override;

private:
    /// Entry under the point (units of the screen)
    std::optional<unsigned> getEntryAt(const Layout& layout, const Position& pos) const;
    /// Puts the pointer on the middle of the first entry of a list (mouse only), close() puts it back
    void warpToFirstEntry();
    void drawEntry(const Choices& choices, const Layout& layout, unsigned index) const;

    Source source_;
    Choose choose_;
    Rect anchor_;
    std::optional<unsigned> hover_;
    /// Entry the button went down on
    std::optional<unsigned> pressed_;
    /// Position of the pointer before it was put on the first entry
    std::optional<Position> pointerBefore_;
};

} // namespace graphicsMod::uiLookPicker
