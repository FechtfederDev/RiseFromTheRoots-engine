// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiTokens.h"
#include "ogl/FontStyle.h"
#include <optional>
#include <string>
#include <vector>

class GamePlayer;
class ITexture;

/// The place of the windows of the views of the far view (goods, transport, distribution, military, workshops):
/// all of them float at the left edge of the game screen, the first in the middle of the height, a second one beside
/// it at its right with the tops in one line. They keep clear of the switch of the views at the top and of the edges
/// of the screen, so the bar of the game at the bottom in the middle and the windows of the game keep their places.
/// Display only.
namespace graphicsMod::farView::panels {

/// At least between a window and each edge of the screen: the border of the game screen (12 pixels) and 16 free of
/// it, so the window floats
constexpr int SCREEN_MARGIN = 28;
/// Free space between two windows side by side
constexpr int GAP = 8;

/// The frame of a window of the size at the left edge of the screen, in the middle of its height
Rect getFrame(const Extent& screenSize, const Extent& size);
/// The top of a window at the left edge while it is open: it opens in the middle of the height of the screen (getFrame)
/// and stays there while its content gets higher or lower, so what stands at its top does not move under the mouse.
class OpenTop
{
public:
    /// The frame of the window of the size: at its top, moved up only as far as a higher content needs room over the
    /// bottom margin of the screen; as getFrame while it is not open or after the screen got another size
    Rect getFrame(const Extent& screenSize, const Extent& size) const;
    /// The frame the window was drawn at last, none while it is not open or after the screen got another size
    std::optional<Rect> getDrawn(const Extent& screenSize) const;
    /// The window of the size is drawn: it is open with this top from now on
    void open(const Extent& screenSize, const Extent& size);
    void close() { drawn_.reset(); }

private:
    Extent screenSize_{0, 0};
    std::optional<Rect> drawn_;
};
/// The frame of a window of the size at the right of the window at frame, its top in line with that one where the
/// switch of the views and the bottom edge of the screen leave the room
Rect getFrameBeside(const Extent& screenSize, const Rect& frame, const Extent& size);
/// The right edge of the window of the view shown at the left (goods, military or workshops), if one is shown: the
/// windows of the distribution and of the statistics stand beside it
std::optional<int> getLeftWindowRight(const Extent& screenSize);

/// The size of the text of the amounts in the windows of the views
constexpr float AMOUNT_TEXT_SIZE = 13.f;
/// The size of the text of the rows in the lists of the windows beside
constexpr float ROW_TEXT_SIZE = 13.f;
/// The size of the text of the buttons of the windows of the views
constexpr float BUTTON_TEXT_SIZE = 13.f;
/// The size of the small notes in the windows of the views (under a name, a slider or a heading)
constexpr float NOTE_TEXT_SIZE = 10.f;
/// Size of the hints and legends in the windows
constexpr float HINT_TEXT_SIZE = 12.f;

/// A text of the windows in the face of the theme, in the font of the game where the theme has no fonts
void drawText(uiFont::Face face, float size, const DrawPoint& pos, const std::string& text, FontStyle style,
              uiTokens::Rgba color);
/// The picture centred in the box, enlarged by a whole factor as far as it fits (the texture draws itself shifted by
/// its origin)
void drawPicture(ITexture& texture, const Rect& box);
/// The frame of a floating window with its shadow; it covers the map until the windows are drawn anew
/// (switcher::isOverWindow)
void drawFrame(const Rect& frame);
/// A heading in capitals at the left of rect, centred in its height
void drawHeading(const Rect& rect, const std::string& name, uiTokens::Rgba color);
/// A heading in capitals over a line, in the colour of the choice if chosen
void drawHeadingLine(const Rect& rect, const std::string& name, bool isChosen);
/// The middle of rect, where a field centres its picture and its text
DrawPoint getCentre(const Rect& rect);
/// The middle of rect from top to bottom, where a row centres its picture and its text
int getCentreY(const Rect& rect);

/// The window beside is open (switcher::WINDOWS)
bool isOpen(switcher::SideWindow window);
/// Opens or closes the window beside
void setOpen(switcher::SideWindow window, bool open);
/// Closes the windows beside but this one, as this one opens
void closeOthers(switcher::SideWindow window);

/// The width of a text of the face in this size, in pixels of the interface
int getTextWidth(const std::string& text, float size, uiFont::Face face = uiFont::Face::Text);
/// The text of a control drawn as a picture in a small window beside the mouse, as the tooltips of the game; a text
/// wider than maxWidth pixels of the interface breaks into lines between its words
void drawTooltip(const std::string& text, std::optional<int> maxWidth = std::nullopt);
/// The lines of text, broken between its words so that each is at most maxWidth wide in this size; a word wider than
/// that stands alone in its line
std::vector<std::string> getLines(const std::string& text, float size, int maxWidth,
                                  uiFont::Face face = uiFont::Face::Text);

/// The cross that closes a window: in its top left corner as in the windows of the game, as high as a heading
constexpr int CLOSE_SIZE = 22;
/// The button that sets the standard values of a window, under its content as in the windows of the game
constexpr Extent STANDARD_BUTTON_SIZE(120, 24);
/// Draws the cross, lighter under the mouse
void drawCloseButton(const Rect& button);
/// Draws the button of the standard values, lighter under the mouse; quiet where the settings cannot change
void drawStandardButton(const Rect& button, bool isEnabled);
/// A button with its name, made smaller where it is too long for the button: lighter under the mouse, marked while
/// it is on (a tab shown, a window open), quiet while it does nothing
void drawToggleButton(const Rect& button, const std::string& name, bool isOn, bool isEnabled = true);
/// The tabs of a window, side by side without a gap
constexpr int TAB_HEIGHT = 26;
/// A tab: its name centred, the chosen one in the colour of the choice over a thicker line
void drawTab(const Rect& tab, const std::string& name, bool isChosen);
/// The picture centred in the box, made smaller to fit if it is larger (drawPicture only enlarges)
void drawFittedPicture(ITexture& texture, const Rect& box);
/// A button with a picture of the menu of the game in a frame like the buttons of the windows, lighter under the
/// mouse and marked while the window it opens is open
void drawPictureButton(const Rect& button, bool isOpen, unsigned pictureIndex);
/// The button at the bottom of a window of a view that opens and closes the window of the statistics beside it
/// (FarViewStatistics): as wide as the button of the standard values and a little higher for its picture of bars
constexpr Extent STATISTICS_BUTTON_SIZE(120, 26);
/// The button of the statistics centred in the row of width beginning at left, its top at top
Rect getStatisticsButton(int left, int width, int top);
/// Draws the button of the statistics with its picture of bars and its name, lighter under the mouse and marked while
/// the window of the statistics is open
void drawStatisticsButton(const Rect& button, bool isOpen);
/// The settings of the economy can change for the own player outside a replay, as in the windows of the game
bool canChangeSettings(const GamePlayer& player);

} // namespace graphicsMod::farView::panels
