// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "UiPainter.h"
#include "ogl/FontStyle.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

enum class BuildingType : uint8_t;
enum class Nation : uint8_t;
enum class TextureColor;
class glArchivItem_Bitmap;
class glFont;
class ITexture;
namespace graphicsMod::uiFont {
enum class Face;
} // namespace graphicsMod::uiFont
namespace hdAssets {
class WorldScope;
} // namespace hdAssets

/// Theme of the user interface ("Roman plan"): menus, windows and controls drawn from design tokens (uiTokens) at the
/// resolution of the screen, the texts with TrueType fonts (uiFont). Chosen with the switch ui_theme of the developer
/// menu and shown with the new look (newLook, all key F5), independent of the HD graphics.
/// Display only: positions, sizes, order and ids of all windows and controls stay those of RttR (except the column of
/// buttons of the main menu beside the settlement chronicle, chronicleMenu), nothing in game state, savegames,
/// replays or network changes. Every draw function draws nothing and returns false while the theme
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
/// The inner, lower line of the frame drawDesktopBackground draws on the desktop, none where it draws none
std::optional<float> getDesktopFrameBottom(const Rect& rect, const glArchivItem_Bitmap& original);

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

/// Inside an EntranceScope: draws what stays in place while the other controls enter (full opacity, not moved)
class SteadyScope
{
public:
    SteadyScope();
    ~SteadyScope();
    SteadyScope(const SteadyScope&) = delete;
    SteadyScope& operator=(const SteadyScope&) = delete;

private:
    bool isMoved_;
    float alpha_;
};

/// Pictures the theme draws itself: the logo of RttR becomes the title page (inscription with the origin of the game
/// and a plan drawing), the paper scroll under the charts of the statistics a sheet of the plan. False for any other
/// picture and without the theme.
bool drawMenuImage(const ITexture* image, const Rect& rect);

/// The arrows up and down of RttR (drop-down lists, scroll bars, order buttons) become the bronze angle of the fields
/// of the game lobby, drawn at origin, the place of the sprite. False for any other sprite and without the theme.
bool drawSpriteInstead(const glArchivItem_Bitmap& bmp, const DrawPoint& origin);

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
/// Shadow under an ingame window (whole window), drawn before its client area
bool drawWindowShadow(const Rect& rect);
/// Title bar, borders and buttons of an ingame window (the client area is drawn by the window)
bool drawWindowFrame(const WindowFrame& frame);

/// A text of a bitmap font of RttR (glFont::Draw), same alignment and maximum width, with the TrueType font of
/// its size. False if the theme is off, no TrueType font is loaded, it lacks a glyph of the text or the text is
/// drawn into a zoomed view (the game world keeps its font).
bool drawText(const glFont& font, DrawPoint pos, const std::string& text, FontStyle format, unsigned color,
              unsigned short maxWidth, const std::string& end);

/// The theme is on and its TrueType fonts are loaded (texts of the theme itself can be drawn)
bool hasFonts();

/// A text of the theme itself (title page of the menus) in the face at a size in units, aligned in a line of that
/// height like drawText. False if the theme is off or has no fonts.
bool drawLabel(uiFont::Face face, float size, DrawPoint pos, const std::string& text, FontStyle format, unsigned color);
/// Width of a text of the theme as drawLabel draws it, in units. Nothing if the theme is off, has no fonts or the face
/// lacks a glyph of the text.
std::optional<float> getLabelWidth(uiFont::Face face, float size, const std::string& text);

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

/// A button with the picture of a building (the build tabs of the action window)
struct BuildingButton
{
    Rect rect;
    bool isHighlighted = false;
    bool isPressed = false;
    /// The graphic of the building in the game world, its HD graphic is the picture if the HD package has one
    const glArchivItem_Bitmap* building = nullptr;
    /// The icon of the original, the picture without an HD graphic
    glArchivItem_Bitmap* icon = nullptr;
};
/// The field of the theme under the mouse and pressed, the HD graphic of the building filtered down into the button
/// (the HD graphics as they are shown in the game world: package loaded and HD shown), else the original icon
bool drawBuildingButton(const BuildingButton& button);
/// Rectangle (units of the interface) of a picture of the given size fitted into the bounds, centred
uiPainter::RectF fitPicture(const Extent& pictureSize, const uiPainter::RectF& bounds);

/// While an instance exists and the theme is active, the pictures drawn take the HD graphics of the game world (the
/// building in its window, the wares in a store): the window shows what the game world shows
class WorldPictureScope
{
public:
    WorldPictureScope();
    ~WorldPictureScope();
    WorldPictureScope(const WorldPictureScope&) = delete;
    WorldPictureScope& operator=(const WorldPictureScope&) = delete;

private:
    std::unique_ptr<hdAssets::WorldScope> world_;
};

/// While an instance exists the theme is not active: what is drawn keeps the look of the original (the bar at the
/// bottom of the game interface, which belongs with the frame of the screen)
class OriginalLookScope
{
public:
    OriginalLookScope();
    ~OriginalLookScope();
    OriginalLookScope(const OriginalLookScope&) = delete;
    OriginalLookScope& operator=(const OriginalLookScope&) = delete;
};

/// Strip behind the tabs of a tab control
bool drawTabBackground(const Rect& rect);

/// The axes of a line chart of the statistics, drawn instead of those of the original. The values run from the bottom
/// (minimum) to the top (maximum) of the area, the time from its left (oldest value) to its right (now).
struct ChartFrame
{
    ChartFrame(const Rect& chartArea, std::vector<int> marksX) : area(chartArea), timeMarksX(std::move(marksX)) {}
    Rect area;
    /// Positions of the labelled marks on the time axis
    std::vector<int> timeMarksX;
};
bool drawChartFrame(const ChartFrame& frame);
/// A curve of a line chart through the points of its values in the colour of its player or ware, with a halo that
/// sets it apart from the sheet and from the other curves
bool drawChartCurve(const std::vector<DrawPoint>& points, unsigned color);
/// A box in the colour of a player with a short text in the font (the state of a player in the statistics)
bool drawPlayerBox(const glFont& font, const Rect& rect, unsigned playerColor, const std::string& text);
/// Colour of a text on a ground of the given colour: dark ink on a light ground, the light text of the tokens on a
/// dark one
unsigned getTextColorOn(unsigned ground);

/// The icon of a building as a picture for the windows of the statistics: while the theme is active the HD graphic of
/// the building in the game world fitted into the place of the icon, the icon itself without one. For the nations of
/// the running game.
ITexture* getBuildingPicture(Nation nation, BuildingType type);

} // namespace graphicsMod::uiTheme
