// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "ogl/FontStyle.h"
#include <optional>
#include <string>

enum class TextureColor;
class glArchivItem_Bitmap;
class glFont;
class ITexture;
namespace graphicsMod::uiFont {
enum class Face;
} // namespace graphicsMod::uiFont

/// Theme of the user interface ("Roman plan"): menus, windows and controls drawn from design tokens (uiTokens) at the
/// resolution of the screen, the texts with TrueType fonts (uiFont). Chosen with the switch ui_theme of the developer
/// menu and shown with the new look (newLook, all key F5), independent of the HD graphics.
/// Display only: positions, sizes, order and ids of all windows and controls stay those of RttR, nothing in game
/// state, savegames, replays or network changes. Every draw function draws nothing and returns false while the theme
/// is not active: the caller draws the original then.
namespace graphicsMod::uiTheme {

/// Chosen in the menu (switch ui_theme), shown or not
bool isEnabled();
/// Shown with the new look: the all key hides the theme without changing the choice
bool isShown();
void setShown(bool shown);
/// Chosen and shown: the interface is drawn by the theme
bool isActive();

/// What of a 3D field of RttR is drawn (Window::Draw3D, Draw3DBorder, Draw3DContent)
enum class BoxPart
{
    Full,
    Border,
    Content
};
/// A field of a control: raised (button) or sunken (pressed button, list, edit, progress), with the state flags of
/// RttR. A content colour other than white is the tint of a disabled control.
struct Box
{
    Box(const Rect& boxRect, TextureColor textureColor, BoxPart boxPart, bool elevated, bool highlighted,
        bool illuminated, unsigned color)
        : rect(boxRect), color(textureColor), part(boxPart), isElevated(elevated), isHighlighted(highlighted),
          isIlluminated(illuminated), contentColor(color)
    {}
    Rect rect;
    TextureColor color;
    BoxPart part;
    bool isElevated;
    bool isHighlighted;
    bool isIlluminated;
    unsigned contentColor;
};
bool drawBox(const Box& box);

/// Background of a desktop of the menus (the original backgrounds of the main menu and its pages); others, like
/// the loading screens, stay
bool drawDesktopBackground(const Rect& rect, const glArchivItem_Bitmap& original);

/// Entrance of a desktop of the menus: its controls fade in and rise into place. Restarted when a desktop is made.
void restartEntrance();
/// Opacity of what the theme draws: below 1 while the controls of a desktop fade in, 1 outside of an EntranceScope
float getEntranceAlpha();
/// The controls of a desktop are drawn in this scope: moved and faded while the entrance lasts
class EntranceScope
{
public:
    EntranceScope();
    ~EntranceScope();
    EntranceScope(const EntranceScope&) = delete;
    EntranceScope& operator=(const EntranceScope&) = delete;

private:
    bool isMoved_;
};

/// Pictures of the menus the theme draws itself: the logo of RttR becomes the title page (inscription with the origin
/// of the game and a plan drawing). False for any other picture and without the theme.
bool drawMenuImage(const ITexture* image, const Rect& rect);

/// Background of the client area of an ingame window that has one
bool drawWindowBackground(const Rect& rect);

/// State of a button in the title bar of an ingame window
enum class ButtonState
{
    Up,
    Hover,
    Pressed
};
enum class TitleButton
{
    None,
    Close,
    Minimize,
    Pin,
    Unpin
};
/// The frame of an ingame window as IngameWindow lays it out: the borders are those of the original images
struct WindowFrame
{
    /// Whole window with title bar and borders
    Rect rect;
    /// Widths of the left border and the title bar, of the right border and the bottom bar
    Extent contentOffset;
    Extent contentOffsetEnd;
    std::string title;
    bool isActive = false;
    bool isMoving = false;
    bool isMinimized = false;
    Rect leftButton;
    TitleButton leftButtonKind = TitleButton::None;
    ButtonState leftButtonState = ButtonState::Up;
    Rect rightButton;
    TitleButton rightButtonKind = TitleButton::None;
    ButtonState rightButtonState = ButtonState::Up;
};
/// Title bar, borders, buttons and shadow of an ingame window (the client area is drawn by the window)
bool drawWindowFrame(const WindowFrame& frame);

/// A text of a bitmap font of RttR (glFont::Draw), same alignment and maximum width, with the TrueType font of
/// its size. False if the theme is off, no TrueType font is loaded, it lacks a glyph of the text or the text is
/// drawn into a zoomed view (the game world keeps its font).
bool drawText(const glFont& font, DrawPoint pos, const std::string& text, FontStyle format, unsigned color,
              unsigned short maxWidth, const std::string& end);

/// A text of the theme itself (title page of the menus) in the face at a size in units, aligned in a line of that
/// height like drawText. False if the theme is off or has no fonts.
bool drawLabel(uiFont::Face face, float size, DrawPoint pos, const std::string& text, FontStyle format, unsigned color);

/// Measures of a text as drawText draws it, in units of the interface, for the layout with glFont (cursor of an
/// edit, line breaks, shortened texts). Nothing if the bitmap font draws it: theme off, no TrueType font, a glyph
/// missing.
std::optional<unsigned> getTextWidth(const glFont& font, const std::string& text);
/// Width of a single character
std::optional<unsigned> getCharWidth(const glFont& font, char32_t c);
struct TextFit
{
    TextFit(unsigned fitWidth, unsigned fitChars) : width(fitWidth), numChars(fitChars) {}
    unsigned width;
    /// Bytes of the UTF-8 text that fit
    unsigned numChars;
};
/// The longest start of the text not wider than maxWidth, at least its first character (as glFont::getWidth)
std::optional<TextFit> fitText(const glFont& font, const std::string& text, unsigned maxWidth);

/// Colour of a text in the theme: the colours of the original texts (yellow, green, red ...) become those of the
/// tokens, any other colour (players, statistics) stays
unsigned mapTextColor(unsigned color);
/// Size of the TrueType font in units of the interface for a bitmap font with this line height
float getTextSize(unsigned lineHeight, bool isTitle);

} // namespace graphicsMod::uiTheme
