// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewPanels.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "ogl/ITexture.h"
#include "ogl/glFont.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace graphicsMod::farView::panels {

namespace {
    /// The text of a tooltip as the texts of the windows, with free space round it
    constexpr float TOOLTIP_TEXT_SIZE = 13.f;
    constexpr int TOOLTIP_PAD = 6;
    /// From one line of a tooltip of several lines to the next
    constexpr int TOOLTIP_LINE_HEIGHT = 17;
    /// The tooltip stands this far right of the tip of the mouse, as those of the game clear the cursor
    constexpr int TOOLTIP_MOUSE_GAP = 24;
    /// Half the length of a stroke of the cross, from its centre
    constexpr float CROSS_HALF = 5.f;
    constexpr float CROSS_WIDTH = 2.f;
    /// Free space round the picture of a button with a picture
    constexpr int PICTURE_INSET = 3;
    constexpr float HEADING_TEXT_SIZE = 14.f;
    constexpr float TAB_TEXT_SIZE = 14.f;
    constexpr float CHOSEN_TAB_LINE_WIDTH = 2.f;
    constexpr float FRAME_RADIUS = 4.f;
    /// The picture of the button of the statistics of the game: bars rising unevenly from a common bottom like a
    /// chart, their heights from the left
    constexpr std::array<int, 4> STATISTICS_BAR_HEIGHTS = {5, 10, 7, 12};
    constexpr int STATISTICS_BAR_WIDTH = 3;
    /// From the left of one bar to the left of the next
    constexpr int STATISTICS_BAR_STEP = 4;
    /// Free space between the bars and the name of the button
    constexpr int STATISTICS_NAME_GAP = 8;
    /// Free space between the name of a button and its ends
    constexpr int BUTTON_TEXT_INSET = 6;

    /// The lowest point of the switch of the views at the top, where the frame reaches under it
    std::optional<int> getSwitchBottom(const Extent& screenSize, const Rect& frame)
    {
        const switcher::Layout layout = switcher::getLayout(screenSize.x);
        if(frame.right <= layout.previous.left || frame.left >= layout.next.right)
            return std::nullopt;
        return std::max({layout.previous.bottom, layout.label.bottom, layout.next.bottom});
    }
} // namespace

void drawText(const uiFont::Face face, const float size, const DrawPoint& pos, const std::string& text,
              const FontStyle style, const uiTokens::Rgba color)
{
    if(!uiTheme::drawLabel(face, size, pos, text, style, uiTokens::toArgb(color)))
        SmallFont->draw(pos, text, style, uiTokens::toArgb(color));
}

void drawPicture(ITexture& texture, const Rect& box)
{
    const Extent size = texture.getSize();
    if(size.x == 0 || size.y == 0)
        return;
    const unsigned factor = std::max(1u, std::min(box.getSize().x / size.x, box.getSize().y / size.y));
    const Extent drawn = size * factor;
    const Position pos = getCentre(box) - Position(drawn / 2u) + texture.getOrigin();
    texture.draw(Rect(pos, drawn), Rect(Position(0, 0), size));
}

void drawFrame(const Rect& frame)
{
    switcher::addWindowFrame(frame);
    namespace tok = uiTokens;
    const uiPainter::RectF r = uiPainter::toRectF(frame);
    uiPainter::dropShadow(r, FRAME_RADIUS, tok::SHADOW_OFFSET, tok::SHADOW_BLUR, tok::SHADOW);
    if(!uiTheme::drawWindowBackground(frame))
        uiPainter::fillRoundRect(r, FRAME_RADIUS, tok::withAlpha(tok::SURFACE, 0.94f));
    uiPainter::strokeRoundRect(r, FRAME_RADIUS, tok::LINE_WIDTH, tok::ORNAMENT_FAINT);
}

void drawHeading(const Rect& rect, const std::string& name, const uiTokens::Rgba color)
{
    const std::string caption = uiFont::encode(uiFont::toUpper(uiFont::decode(name)));
    drawText(uiFont::Face::Title, HEADING_TEXT_SIZE, DrawPoint(rect.left, getCentreY(rect)), caption,
             FontStyle::LEFT | FontStyle::VCENTER, color);
}

void drawHeadingLine(const Rect& rect, const std::string& name, const bool isChosen)
{
    namespace tok = uiTokens;
    drawHeading(rect, name, isChosen ? tok::TEXT_SELECTED : tok::TEXT_TITLE);
    const uiPainter::RectF r = uiPainter::toRectF(rect);
    uiPainter::line(r.left, r.bottom - 1.f, r.right, r.bottom - 1.f, tok::LINE_WIDTH,
                    isChosen ? tok::ORNAMENT : tok::LINE);
}

DrawPoint getCentre(const Rect& rect)
{
    return DrawPoint(rect.left + static_cast<int>(rect.getSize().x) / 2, getCentreY(rect));
}

int getCentreY(const Rect& rect)
{
    return rect.top + static_cast<int>(rect.getSize().y) / 2;
}

int getTextWidth(const std::string& text, const float size, const uiFont::Face face)
{
    if(const auto width = uiTheme::getLabelWidth(face, size, text))
        return static_cast<int>(std::ceil(*width));
    return static_cast<int>(SmallFont->getWidth(text));
}

Rect getFrame(const Extent& screenSize, const Extent& size)
{
    // (where the screen is too low for the margins it keeps to the middle, short of both margins alike rather than
    // leave the screen at the bottom)
    const int top = std::max(0, (static_cast<int>(screenSize.y) - static_cast<int>(size.y)) / 2);
    return Rect(Position(SCREEN_MARGIN, top), size);
}

Rect OpenTop::getFrame(const Extent& screenSize, const Extent& size) const
{
    const Rect middle = panels::getFrame(screenSize, size);
    const std::optional<Rect> drawn = getDrawn(screenSize);
    if(!drawn)
        return middle;
    // (a window too high for the margins keeps to the middle, short of both margins alike)
    const int lowest = static_cast<int>(screenSize.y) - SCREEN_MARGIN - static_cast<int>(size.y);
    return Rect(Position(middle.left, std::min(drawn->top, std::max(lowest, middle.top))), size);
}

std::optional<Rect> OpenTop::getDrawn(const Extent& screenSize) const
{
    return screenSize == screenSize_ ? drawn_ : std::nullopt;
}

void OpenTop::open(const Extent& screenSize, const Extent& size)
{
    drawn_ = getFrame(screenSize, size);
    screenSize_ = screenSize;
}

Rect getFrameBeside(const Extent& screenSize, const Rect& frame, const Extent& size)
{
    Rect beside(Position(frame.right + GAP, frame.top), size);
    if(const auto switchBottom = getSwitchBottom(screenSize, beside))
        beside.move(Position(0, std::max(0, *switchBottom + GAP - beside.top)));
    const int lowest = static_cast<int>(screenSize.y) - SCREEN_MARGIN;
    if(beside.bottom > lowest)
        beside.move(Position(0, std::max(SCREEN_MARGIN, lowest - static_cast<int>(size.y)) - beside.top));
    return beside;
}

std::optional<int> getLeftWindowRight(const Extent& screenSize)
{
    for(const switcher::Window& window : switcher::WINDOWS)
    {
        if(!window.getLeftFrame)
            continue;
        if(const std::optional<Rect> frame = window.getLeftFrame(screenSize))
            return frame->right;
    }
    return std::nullopt;
}

bool isOpen(const switcher::SideWindow window)
{
    return std::any_of(switcher::WINDOWS.begin(), switcher::WINDOWS.end(),
                       [window](const switcher::Window& entry) { return entry.side == window && entry.isOpen(); });
}

void setOpen(const switcher::SideWindow window, const bool open)
{
    for(const switcher::Window& entry : switcher::WINDOWS)
    {
        if(entry.side == window)
            entry.setOpen(open);
    }
}

void closeOthers(const switcher::SideWindow window)
{
    for(const switcher::Window& other : switcher::WINDOWS)
    {
        if(other.side && *other.side != window)
            other.setOpen(false);
    }
}

std::vector<std::string> getLines(const std::string& text, const float size, const int maxWidth,
                                  const uiFont::Face face)
{
    std::vector<std::string> lines;
    std::string line;
    size_t start = 0;
    while(start < text.size())
    {
        const size_t end = std::min(text.find(' ', start), text.size());
        const std::string word = text.substr(start, end - start);
        start = end + 1;
        if(word.empty())
            continue;
        const std::string longer = line.empty() ? word : line + " " + word;
        if(!line.empty() && getTextWidth(longer, size, face) > maxWidth)
        {
            lines.push_back(line);
            line = word;
        } else
            line = longer;
    }
    if(!line.empty())
        lines.push_back(line);
    return lines;
}

void drawTooltip(const std::string& text, const std::optional<int> maxWidth)
{
    if(text.empty())
        return;
    const std::vector<std::string> lines = maxWidth ? getLines(text, TOOLTIP_TEXT_SIZE, *maxWidth) : std::vector{text};
    int width = 0;
    for(const std::string& line : lines)
        width = std::max(width, getTextWidth(line, TOOLTIP_TEXT_SIZE));
    const Position mouse = VIDEODRIVER.getMousePos();
    const auto numLines = static_cast<int>(lines.size());
    const auto textHeight = static_cast<int>(TOOLTIP_TEXT_SIZE);
    const Extent size(static_cast<unsigned>(width + 2 * TOOLTIP_PAD),
                      static_cast<unsigned>(((numLines - 1) * TOOLTIP_LINE_HEIGHT) + textHeight + (2 * TOOLTIP_PAD)));
    const Extent screen = VIDEODRIVER.getRenderSize();
    Position pos(mouse.x + TOOLTIP_MOUSE_GAP, mouse.y);
    // (at the left of the mouse where it would leave the screen, and higher where it would leave it at the bottom)
    if(pos.x + static_cast<int>(size.x) > static_cast<int>(screen.x))
        pos.x = mouse.x - static_cast<int>(size.x);
    pos.y = std::max(0, std::min(pos.y, static_cast<int>(screen.y) - static_cast<int>(size.y)));
    const Rect frame(pos, size);
    drawFrame(frame);
    const int firstCentre = frame.top + TOOLTIP_PAD + textHeight / 2;
    for(int i = 0; i < numLines; i++)
    {
        drawText(uiFont::Face::Text, TOOLTIP_TEXT_SIZE,
                 DrawPoint(frame.left + TOOLTIP_PAD, firstCentre + i * TOOLTIP_LINE_HEIGHT),
                 lines[static_cast<size_t>(i)], FontStyle::LEFT | FontStyle::VCENTER, uiTokens::TEXT);
    }
}

void drawCloseButton(const Rect& button)
{
    namespace tok = uiTokens;
    const uiPainter::RectF r = uiPainter::toRectF(button);
    const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
    if(isHovered)
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::SURFACE_HOVER);
    const float cx = (r.left + r.right) / 2.f, cy = (r.top + r.bottom) / 2.f;
    const tok::Rgba color = isHovered ? tok::TEXT : tok::ORNAMENT;
    uiPainter::line(cx - CROSS_HALF, cy - CROSS_HALF, cx + CROSS_HALF, cy + CROSS_HALF, CROSS_WIDTH, color);
    uiPainter::line(cx - CROSS_HALF, cy + CROSS_HALF, cx + CROSS_HALF, cy - CROSS_HALF, CROSS_WIDTH, color);
}

void drawStandardButton(const Rect& button, const bool isEnabled)
{
    namespace tok = uiTokens;
    const uiPainter::RectF r = uiPainter::toRectF(button);
    const bool isHovered = isEnabled && isPointInRect(VIDEODRIVER.getMousePos(), button);
    uiPainter::fillRoundRect(r, tok::RADIUS, isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED);
    uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isHovered ? tok::ORNAMENT : tok::LINE);
    const DrawPoint centre(button.left + static_cast<int>(button.getSize().x) / 2, getCentreY(button));
    drawText(uiFont::Face::Text, BUTTON_TEXT_SIZE, centre, _("Default"), FontStyle::CENTER | FontStyle::VCENTER,
             isEnabled ? tok::TEXT : tok::TEXT_QUIET);
}

void drawToggleButton(const Rect& button, const std::string& name, const bool isOn, const bool isEnabled)
{
    namespace tok = uiTokens;
    const bool isHovered = isEnabled && isPointInRect(VIDEODRIVER.getMousePos(), button);
    const uiPainter::RectF r = uiPainter::toRectF(button);
    uiPainter::fillRoundRect(r, tok::RADIUS,
                             isOn ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
    uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isOn || isHovered ? tok::ORNAMENT : tok::LINE);
    const auto room = static_cast<float>(static_cast<int>(button.getSize().x) - 2 * BUTTON_TEXT_INSET);
    float size = BUTTON_TEXT_SIZE;
    if(const auto width = uiTheme::getLabelWidth(uiFont::Face::Text, size, name); width && *width > room)
        size *= room / *width;
    const tok::Rgba color = !isEnabled ? tok::TEXT_QUIET : (isOn ? tok::TEXT_SELECTED : tok::TEXT);
    drawText(uiFont::Face::Text, size, getCentre(button), name, FontStyle::CENTER | FontStyle::VCENTER, color);
}

void drawTab(const Rect& tab, const std::string& name, const bool isChosen)
{
    namespace tok = uiTokens;
    const bool isHovered = !isChosen && isPointInRect(VIDEODRIVER.getMousePos(), tab);
    const tok::Rgba color = isChosen ? tok::TEXT_SELECTED : (isHovered ? tok::TEXT : tok::TEXT_QUIET);
    drawText(uiFont::Face::Text, TAB_TEXT_SIZE, getCentre(tab), name, FontStyle::CENTER | FontStyle::VCENTER, color);
    const uiPainter::RectF r = uiPainter::toRectF(tab);
    const float lineWidth = isChosen ? CHOSEN_TAB_LINE_WIDTH : tok::LINE_WIDTH;
    uiPainter::line(r.left, r.bottom - lineWidth / 2.f, r.right, r.bottom - lineWidth / 2.f, lineWidth,
                    isChosen ? tok::ACCENT : tok::LINE);
}

void drawFittedPicture(ITexture& texture, const Rect& box)
{
    const Extent size = texture.getSize();
    if(size.x == 0 || size.y == 0)
        return;
    if(size.x <= box.getSize().x && size.y <= box.getSize().y)
    {
        drawPicture(texture, box);
        return;
    }
    const float scale = std::min(static_cast<float>(box.getSize().x) / static_cast<float>(size.x),
                                 static_cast<float>(box.getSize().y) / static_cast<float>(size.y));
    const Extent drawn(static_cast<unsigned>(static_cast<float>(size.x) * scale),
                       static_cast<unsigned>(static_cast<float>(size.y) * scale));
    // (ITexture::Draw moves the picture back by its whole origin, whatever the size it draws it in)
    const Position centre = box.getOrigin() + Position(box.getSize() / 2u);
    texture.draw(Rect(centre - Position(drawn / 2u) + texture.getOrigin(), drawn), Rect(Position(0, 0), size));
}

void drawPictureButton(const Rect& button, const bool isOpen, const unsigned pictureIndex)
{
    namespace tok = uiTokens;
    const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
    const uiPainter::RectF r = uiPainter::toRectF(button);
    uiPainter::fillRoundRect(r, tok::RADIUS,
                             isOpen ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
    uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isOpen || isHovered ? tok::ORNAMENT : tok::LINE);
    if(ITexture* picture = LOADER.getTextureN("io", pictureIndex))
    {
        drawFittedPicture(*picture, Rect(button.getOrigin() + Position(PICTURE_INSET, PICTURE_INSET),
                                         button.getSize() - Extent(2 * PICTURE_INSET, 2 * PICTURE_INSET)));
    }
}

Rect getStatisticsButton(const int left, const int width, const int top)
{
    const int buttonWidth = static_cast<int>(STATISTICS_BUTTON_SIZE.x);
    return Rect(Position(left + (width - buttonWidth) / 2, top), STATISTICS_BUTTON_SIZE);
}

void drawStatisticsButton(const Rect& button, const bool isOpen)
{
    namespace tok = uiTokens;
    const uiPainter::RectF r = uiPainter::toRectF(button);
    const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
    uiPainter::fillRoundRect(r, tok::RADIUS,
                             isOpen ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
    uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isOpen || isHovered ? tok::ORNAMENT : tok::LINE);
    // (the bars and the name side by side, centred together in the button)
    const std::string name = _("Statistics");
    const int barsWidth =
      static_cast<int>(STATISTICS_BAR_HEIGHTS.size() - 1) * STATISTICS_BAR_STEP + STATISTICS_BAR_WIDTH;
    const int left = getCentre(button).x - (barsWidth + STATISTICS_NAME_GAP + getTextWidth(name, BUTTON_TEXT_SIZE)) / 2;
    const int barsBottom =
      getCentreY(button) + *std::max_element(STATISTICS_BAR_HEIGHTS.begin(), STATISTICS_BAR_HEIGHTS.end()) / 2;
    for(size_t i = 0; i < STATISTICS_BAR_HEIGHTS.size(); ++i)
    {
        const auto barLeft = static_cast<float>(left + static_cast<int>(i) * STATISTICS_BAR_STEP);
        uiPainter::fillRect(uiPainter::RectF(barLeft, static_cast<float>(barsBottom - STATISTICS_BAR_HEIGHTS[i]),
                                             barLeft + STATISTICS_BAR_WIDTH, static_cast<float>(barsBottom)),
                            tok::ORNAMENT);
    }
    const DrawPoint namePos(left + barsWidth + STATISTICS_NAME_GAP, getCentreY(button));
    drawText(uiFont::Face::Text, BUTTON_TEXT_SIZE, namePos, name, FontStyle::LEFT | FontStyle::VCENTER,
             isOpen ? tok::TEXT_SELECTED : tok::TEXT);
}

bool canChangeSettings(const GamePlayer& player)
{
    return !GAMECLIENT.isReplayModeOn() && player.getPlayerId() == GAMECLIENT.getPlayerId();
}

} // namespace graphicsMod::farView::panels
