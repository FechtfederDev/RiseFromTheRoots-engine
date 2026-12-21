// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiTheme.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "RttrConfig.h"
#include "UiFont.h"
#include "UiOrnament.h"
#include "UiPainter.h"
#include "UiTheme.internal.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "ogl/glFont.h"
#include "gameTypes/TextureColor.h"
#include "s25util/colors.h"
#include <glad/glad.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

namespace graphicsMod::uiTheme {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;
    using uiPainter::toRectF;

    /// Size of the TrueType fonts relative to the line height of the bitmap font they replace: the capitals of
    /// Inter come out about as high as those of the original, the inscription capitals of the titles a bit higher
    constexpr float TEXT_SIZE_FACTOR = 0.95f;
    constexpr float TITLE_SIZE_FACTOR = 1.1f;
    /// Smallest font size in screen pixels, smaller glyphs are not legible
    constexpr unsigned MIN_FONT_PIXELS = 6;
    /// Outline of a text drawn with outline in the original (texts over pictures and bars, also light ones): the
    /// glyphs in dark ink around the text, each copy with this opacity, as far as this part of a unit
    constexpr float TEXT_OUTLINE_ALPHA = 0.6f;
    constexpr float TEXT_OUTLINE_WIDTH = 0.75f;
    /// Grey of the texts of disabled buttons in RttR
    constexpr unsigned COLOR_DISABLED_TEXT = 0xFFBBBBBB;
    /// Text colours of ctrlTextButton: a pressed or checked yellow text, a disabled text
    constexpr unsigned COLOR_PRESSED_BUTTON_TEXT = 0xFFFFAA00;
    constexpr unsigned COLOR_DISABLED_BUTTON_TEXT = 0xFF818993;
    /// Text colour of the focused ctrlEdit
    constexpr unsigned COLOR_FOCUSED_EDIT_TEXT = 0xFFFFA000;
    /// Brown ink of the labels on the paper scroll of the statistics (iwStatistics, iwMerchandiseStatistics)
    constexpr unsigned COLOR_CHART_LABEL = 0xFF886034;
    /// Inset of the symbols in the buttons of the title bar
    constexpr float BUTTON_INSET = 3.f;
    constexpr float SYMBOL_WIDTH = 1.2f;
    /// Space between a button of the title bar and the title
    constexpr unsigned TITLE_MARGIN = 2;
    /// The highlight of a title button stays inside its bounds by this much
    constexpr float BUTTON_MARGIN = 1.f;
    /// Pin symbol: height of the head and inset of its sides, in parts of the symbol
    constexpr float PIN_HEAD_HEIGHT = 0.45f;
    constexpr float PIN_HEAD_INSET = 0.25f;
    /// Shadow under a raised field: moved down by one unit (0 1px 0 of the design)
    constexpr float FIELD_SHADOW_OFFSET = 1.f;
    /// Meander along the bottom bar of a window: its height in parts of the bar, its distance to the corners
    constexpr float MEANDER_HEIGHT = 0.6f;
    constexpr float MEANDER_INSET = 4.f;

    using Clock = std::chrono::steady_clock;
    using Seconds = std::chrono::duration<float>;
    /// Entrance of a desktop as in the design (260 ms, rising by 6 units)
    constexpr Seconds ENTRANCE_DURATION(0.26f);
    constexpr float ENTRANCE_RISE = 6.f;

    struct State
    {
        bool isShown = true;
        bool hasTriedFonts = false;
        /// Open instances of OriginalLookScope
        unsigned numOriginalScopes = 0;
        /// Start of the entrance of the current desktop; the default lies long ago (no entrance)
        Clock::time_point entranceStart;
        /// Opacity inside an EntranceScope
        float entranceAlpha = 1.f;
        /// Downward shift inside an EntranceScope
        float entranceRise = 0.f;
        /// The plan drawing of the main menu was first shown then
        std::optional<Clock::time_point> planStart;
    };
    State& state()
    {
        static State s;
        return s;
    }

    bool ensureFonts()
    {
        State& s = state();
        if(!s.hasTriedFonts)
        {
            s.hasTriedFonts = true;
            uiFont::load(RTTRCONFIG.expandPath(s25::folders::fonts).string());
        }
        return uiFont::isLoaded();
    }

    constexpr tok::Rgba toRgba(unsigned color)
    {
        return tok::Rgba(static_cast<uint8_t>(getRed(color)), static_cast<uint8_t>(getGreen(color)),
                         static_cast<uint8_t>(getBlue(color)), static_cast<uint8_t>(getAlpha(color)));
    }
    constexpr unsigned toColor(tok::Rgba c, unsigned alpha)
    {
        return makeColor(static_cast<unsigned char>(alpha), c.r, c.g, c.b);
    }

    bool isAccent(TextureColor color) { return color == TextureColor::Red1 || color == TextureColor::Red2; }

    struct BoxStyle
    {
        BoxStyle(tok::Rgba fillColor, tok::Rgba borderColor, bool checked)
            : fill(fillColor), border(borderColor), isChecked(checked)
        {}
        tok::Rgba fill;
        tok::Rgba border;
        /// Terracotta tint of a checked control
        bool isChecked;
    };

    BoxStyle getStyle(const Box& box)
    {
        if(isAccent(box.color))
        {
            if(!box.isElevated)
                return BoxStyle(tok::ACCENT_PRESSED, tok::ACCENT_PRESSED, false);
            return BoxStyle(box.isHighlighted ? tok::ACCENT_HOVER : tok::ACCENT, tok::ACCENT_PRESSED, false);
        }
        if(!box.isElevated)
            return BoxStyle(tok::BAR, box.isIlluminated ? tok::ACCENT : tok::LINE, box.isIlluminated);
        if(box.isHighlighted)
            return BoxStyle(tok::SURFACE_HOVER, tok::ORNAMENT, box.isIlluminated);
        return BoxStyle(box.color == TextureColor::Grey ? tok::SURFACE : tok::SURFACE_RAISED,
                        box.isIlluminated ? tok::ORNAMENT : tok::LINE, box.isIlluminated);
    }

    tok::Rgba fade(tok::Rgba color, bool isDisabled)
    {
        return tok::withAlpha(color, getEntranceAlpha() * (isDisabled ? tok::DISABLED_ALPHA : 1.f));
    }

    /// Size of the face in screen pixels for a size in units of the interface
    unsigned getPixels(float sizeView, float scale)
    {
        return std::max(MIN_FONT_PIXELS, static_cast<unsigned>(std::lround(sizeView * scale)));
    }
    /// Letter spacing of the face: the inscription capitals of titles are spaced
    float getSpacing(uiFont::Face face) { return face == uiFont::Face::Title ? tok::TITLE_TRACKING : 0.f; }
    /// Code points of the text as the face draws it: titles in capitals
    std::u32string prepareText(uiFont::Face face, const std::string& text)
    {
        return face == uiFont::Face::Title ? uiFont::toUpper(uiFont::decode(text)) : uiFont::decode(text);
    }

    /// Text with the TrueType face in a box of the given height (the line height of the bitmap font), aligned and
    /// shortened like glFont::Draw
    bool drawFaceText(uiFont::Face face, unsigned boxHeight, float sizeView, DrawPoint pos, const std::string& text,
                      FontStyle format, unsigned color, unsigned short maxWidth, const std::string& end)
    {
        const float scale = uiPainter::getScale();
        const unsigned pixels = getPixels(sizeView, scale);
        const float spacing = getSpacing(face);
        const auto prepare = [face](const std::string& s) { return prepareText(face, s); };
        std::u32string glyphs = prepare(text);
        const auto width = uiFont::getWidth(face, pixels, glyphs, spacing);
        if(!width)
            return false;
        float widthView = *width / scale;
        if(maxWidth != 0xFFFF && widthView > maxWidth)
        {
            const std::u32string endGlyphs = prepare(end);
            const auto endWidth = uiFont::getWidth(face, pixels, endGlyphs, spacing);
            if(!endWidth)
                return false;
            // As the original: if the end does not fit, nothing is drawn
            if(*endWidth / scale > maxWidth)
                return true;
            while(!glyphs.empty())
            {
                glyphs.pop_back();
                const auto shortWidth = uiFont::getWidth(face, pixels, glyphs + endGlyphs, spacing);
                if(shortWidth && *shortWidth / scale <= maxWidth)
                    break;
            }
            if(glyphs.empty() && endGlyphs.empty())
                return true;
            glyphs += endGlyphs;
            widthView = uiFont::getWidth(face, pixels, glyphs, spacing).value_or(0.f) / scale;
        }

        // Alignment as glFont::Draw, the capitals centred in the line of the bitmap font
        if(format.is(FontStyle::BOTTOM))
            pos.y -= static_cast<int>(boxHeight);
        else if(format.is(FontStyle::VCENTER))
            pos.y -= static_cast<int>(boxHeight / 2);
        auto x = static_cast<float>(pos.x);
        if(format.is(FontStyle::RIGHT))
            x -= widthView;
        else if(format.is(FontStyle::CENTER))
            x -= widthView / 2.f;
        const float capView = uiFont::getCapHeight(face, pixels) / scale;
        const float baseline = static_cast<float>(pos.y) + ((static_cast<float>(boxHeight) + capView) / 2.f);

        // The glyphs are laid out in screen pixels from an origin on a whole screen pixel
        GLfloat modelview[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, modelview);
        const float devX = std::round((x + modelview[12]) * scale);
        const float devY = std::round((baseline + modelview[13]) * scale);
        glPushMatrix();
        glTranslatef((devX / scale) - modelview[12], (devY / scale) - modelview[13], 0.f);
        glScalef(1.f / scale, 1.f / scale, 1.f);
        const tok::Rgba rgba = tok::withAlpha(toRgba(mapTextColor(color)), getEntranceAlpha());
        bool isDrawn = true;
        if(!format.is(FontStyle::NO_OUTLINE))
        {
            // Eight copies around the text, whole screen pixels away
            const float d = std::max(1.f, std::round(TEXT_OUTLINE_WIDTH * scale));
            const tok::Rgba outline = tok::withAlpha(tok::INK, (rgba.a / 255.f) * TEXT_OUTLINE_ALPHA);
            for(const float dx : {-d, 0.f, d})
            {
                for(const float dy : {-d, 0.f, d})
                {
                    if(dx != 0.f || dy != 0.f)
                        isDrawn = isDrawn && uiFont::draw(face, pixels, dx, dy, glyphs, outline, spacing);
                }
            }
        }
        isDrawn = isDrawn && uiFont::draw(face, pixels, 0.f, 0.f, glyphs, rgba, spacing);
        glPopMatrix();
        return isDrawn;
    }

    /// True while the interface is drawn with its own projection: a zoomed view (the game world) keeps the bitmap
    /// font, the theme lays out for the GUI scale only
    bool isInterfaceProjection()
    {
        GLfloat projection[16];
        glGetFloatv(GL_PROJECTION_MATRIX, projection);
        const Extent renderSize = VIDEODRIVER.getRenderSize();
        return renderSize.x > 0 && std::abs((projection[0] * static_cast<float>(renderSize.x)) - 2.f) < 1e-3f;
    }

    void drawTitleButton(const Rect& bounds, TitleButton kind, ButtonState buttonState)
    {
        if(kind == TitleButton::None)
            return;
        const float scale = uiPainter::getScale();
        const RectF r = uiPainter::snap(toRectF(bounds).grown(-BUTTON_MARGIN), scale);
        if(buttonState == ButtonState::Hover)
            uiPainter::fillRoundRect(r, tok::RADIUS_SMALL, tok::SURFACE_HOVER);
        else if(buttonState == ButtonState::Pressed)
            uiPainter::fillRoundRect(r, tok::RADIUS_SMALL, tok::ACCENT_PRESSED);
        const tok::Rgba color = buttonState == ButtonState::Up ? tok::TEXT_QUIET : tok::TEXT;
        const RectF s = r.grown(-BUTTON_INSET);
        const float cx = (s.left + s.right) / 2.f;
        switch(kind)
        {
            case TitleButton::None: break;
            case TitleButton::Close:
                uiPainter::line(s.left, s.top, s.right, s.bottom, SYMBOL_WIDTH, color);
                uiPainter::line(s.left, s.bottom, s.right, s.top, SYMBOL_WIDTH, color);
                break;
            case TitleButton::Minimize:
                uiPainter::line(s.left, s.bottom - SYMBOL_WIDTH, s.right, s.bottom - SYMBOL_WIDTH, SYMBOL_WIDTH, color);
                break;
            case TitleButton::Pin:
            case TitleButton::Unpin:
            {
                const tok::Rgba pinColor = kind == TitleButton::Unpin ? tok::ACCENT : color;
                const float head = s.top + (s.getHeight() * PIN_HEAD_HEIGHT);
                const float inset = s.getWidth() * PIN_HEAD_INSET;
                uiPainter::fillRect(RectF(s.left + inset, s.top, s.right - inset, head), pinColor);
                uiPainter::line(s.left, head, s.right, head, SYMBOL_WIDTH, pinColor);
                uiPainter::line(cx, head, cx, s.bottom, SYMBOL_WIDTH, pinColor);
                break;
            }
        }
    }
} // namespace

bool isEnabled()
{
    // The switch is looked up by its key: without it in the register the theme is never chosen
    static const reg::Entry* const entry = reg::find("ui_theme");
    return entry && reg::value(reg::keyOf(*entry)) != 0;
}

bool isShown()
{
    return state().isShown;
}

void setShown(bool shown)
{
    state().isShown = shown;
}

bool isActive()
{
    return state().numOriginalScopes == 0 && isShown() && isEnabled();
}

OriginalLookScope::OriginalLookScope()
{
    ++state().numOriginalScopes;
}

OriginalLookScope::~OriginalLookScope()
{
    RTTR_Assert(state().numOriginalScopes > 0);
    --state().numOriginalScopes;
}

void restartEntrance()
{
    state().entranceStart = Clock::now();
}

namespace detail {
    Clock::time_point getPlanStart()
    {
        std::optional<Clock::time_point>& start = state().planStart;
        if(!start)
            start = Clock::now();
        return *start;
    }
} // namespace detail

float getEntranceAlpha()
{
    return state().entranceAlpha;
}

EntranceScope::EntranceScope() : isMoved_(isActive())
{
    if(!isMoved_)
        return;
    State& s = state();
    // All of the entrance has passed for reproducible frames
    const Seconds passed = Clock::now() - s.entranceStart;
    const float progress = devConfig::isReproducible() ? 1.f : std::clamp(passed / ENTRANCE_DURATION, 0.f, 1.f);
    const float rest = 1.f - progress;
    const float shown = 1.f - (rest * rest * rest);
    s.entranceAlpha = shown;
    s.entranceRise = (1.f - shown) * ENTRANCE_RISE;
    glPushMatrix();
    glTranslatef(0.f, s.entranceRise, 0.f);
}

EntranceScope::~EntranceScope()
{
    if(!isMoved_)
        return;
    glPopMatrix();
    state().entranceAlpha = 1.f;
    state().entranceRise = 0.f;
}

SteadyScope::SteadyScope() : isMoved_(state().entranceRise != 0.f), alpha_(state().entranceAlpha)
{
    if(isMoved_)
    {
        glPushMatrix();
        glTranslatef(0.f, -state().entranceRise, 0.f);
    }
    state().entranceAlpha = 1.f;
}

SteadyScope::~SteadyScope()
{
    if(isMoved_)
        glPopMatrix();
    state().entranceAlpha = alpha_;
}

unsigned mapTextColor(unsigned color)
{
    const unsigned alpha = getAlpha(color);
    switch(color | 0xFF000000u)
    {
        case COLOR_YELLOW:
        case COLOR_FOCUSED_EDIT_TEXT:
        case COLOR_WHITE: return toColor(tok::TEXT, alpha);
        case COLOR_ORANGE: return toColor(tok::TEXT_TITLE, alpha);
        case COLOR_GREEN: return toColor(tok::GOOD, alpha);
        case COLOR_RED: return toColor(tok::BAD, alpha);
        case COLOR_PRESSED_BUTTON_TEXT: return toColor(tok::TEXT_SELECTED, alpha);
        case COLOR_GREY:
        case COLOR_DISABLED_BUTTON_TEXT:
        case COLOR_DISABLED_TEXT:
        case COLOR_CHART_LABEL: return toColor(tok::TEXT_QUIET, alpha);
        default: return color;
    }
}

float getTextSize(unsigned lineHeight, bool isTitle)
{
    return static_cast<float>(lineHeight) * (isTitle ? TITLE_SIZE_FACTOR : TEXT_SIZE_FACTOR);
}

bool drawBox(const Box& box)
{
    if(!isActive())
        return false;
    const float scale = uiPainter::getScale();
    const RectF r = uiPainter::snap(toRectF(box.rect), scale);
    const BoxStyle style = getStyle(box);
    const bool isDisabled = (box.contentColor | 0xFF000000u) != COLOR_WHITE;
    if(box.part != BoxPart::Border)
    {
        // A small shadow under raised fields lifts them from the surface
        if(box.isElevated && box.part == BoxPart::Full)
            uiPainter::fillRoundRect(
              RectF(r.left, r.top + FIELD_SHADOW_OFFSET, r.right, r.bottom + FIELD_SHADOW_OFFSET), tok::RADIUS,
              fade(tok::SHADOW_SMALL, isDisabled));
        uiPainter::fillRoundRect(r, tok::RADIUS, fade(style.fill, isDisabled));
        if(style.isChecked)
            uiPainter::fillRoundRect(r, tok::RADIUS, fade(tok::ACCENT_SOFT, isDisabled));
    }
    if(box.part != BoxPart::Content)
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, fade(style.border, isDisabled));
    return true;
}

bool drawWindowBackground(const Rect& rect)
{
    if(!isActive())
        return false;
    uiPainter::fillRect(uiPainter::snap(toRectF(rect), uiPainter::getScale()), tok::SURFACE);
    return true;
}

bool drawWindowShadow(const Rect& rect)
{
    if(!isActive())
        return false;
    const RectF r = uiPainter::snap(toRectF(rect), uiPainter::getScale());
    uiPainter::dropShadow(r, tok::RADIUS, tok::SHADOW_OFFSET, tok::SHADOW_BLUR, tok::SHADOW);
    return true;
}

bool drawWindowFrame(const WindowFrame& frame)
{
    if(!isActive())
        return false;
    const float scale = uiPainter::getScale();
    const RectF r = uiPainter::snap(toRectF(frame.rect), scale);
    const auto left = static_cast<float>(frame.contentOffset.x);
    const auto top = static_cast<float>(frame.contentOffset.y);
    const auto right = static_cast<float>(frame.contentOffsetEnd.x);
    const auto bottom = static_cast<float>(frame.contentOffsetEnd.y);

    // Title bar, side borders and bottom bar around the client area, which the window draws itself; the bars take
    // the rounded corners of the window, the borders reach under them
    const RectF bottomBar(r.left, r.bottom - bottom, r.right, r.bottom);
    if(frame.isMinimized)
    {
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::BAR);
    } else
    {
        uiPainter::fillRoundRect(RectF(r.left, r.top, r.right, r.top + top), tok::RADIUS, tok::BAR);
        uiPainter::fillRoundRect(bottomBar, tok::RADIUS, tok::BAR);
        uiPainter::fillRect(RectF(r.left, r.top + tok::RADIUS, r.left + left, r.bottom - tok::RADIUS), tok::BAR);
        uiPainter::fillRect(RectF(r.right - right, r.top + tok::RADIUS, r.right, r.bottom - tok::RADIUS), tok::BAR);
        const RectF client(r.left + left, r.top + top, r.right - right, r.bottom - bottom);
        uiPainter::strokeRoundRect(client.grown(tok::LINE_WIDTH), 0.f, tok::LINE_WIDTH, tok::LINE);
    }
    // The meander of the plan along the bottom bar, between the corners
    const float bandHeight = std::round(bottom * MEANDER_HEIGHT * scale) / scale;
    const float bandTop = bottomBar.top + ((bottom - bandHeight) / 2.f);
    uiOrnament::meander(
      RectF(r.left + left + MEANDER_INSET, bandTop, r.right - right - MEANDER_INSET, bandTop + bandHeight),
      tok::ORNAMENT_FAINT);
    uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, frame.isActive ? tok::ORNAMENT : tok::ORNAMENT_FAINT);

    drawTitleButton(frame.leftButton, frame.leftButtonKind, frame.leftButtonState);
    drawTitleButton(frame.rightButton, frame.rightButtonKind, frame.rightButtonState);

    // Title in inscription capitals between the buttons, falls back to the bitmap font without TrueType
    const tok::Rgba titleColor = frame.isMoving ? tok::ORNAMENT : (frame.isActive ? tok::TEXT_TITLE : tok::TEXT_QUIET);
    const DrawPoint titleCenter(frame.rect.left + static_cast<int>(frame.rect.getSize().x / 2),
                                frame.rect.top + static_cast<int>(frame.contentOffset.y / 2));
    // Between the buttons, with a margin of a button on both sides
    const int buttonsWidth = 2 * static_cast<int>(frame.leftButton.getSize().x + TITLE_MARGIN);
    const auto titleWidth =
      static_cast<unsigned short>(std::max(0, static_cast<int>(frame.rect.getSize().x) - buttonsWidth));
    const unsigned color = toColor(titleColor, 0xFF);
    const unsigned lineHeight = NormalFont->getHeight() - 1;
    if(!ensureFonts()
       || !drawFaceText(uiFont::Face::Title, lineHeight, getTextSize(lineHeight, true), titleCenter, frame.title,
                        FontStyle::CENTER | FontStyle::VCENTER | FontStyle::NO_OUTLINE, color, titleWidth, "..."))
        NormalFont->draw(titleCenter, frame.title, FontStyle::CENTER | FontStyle::VCENTER, color, titleWidth);
    return true;
}

bool drawText(const glFont& font, DrawPoint pos, const std::string& text, FontStyle format, unsigned color,
              unsigned short maxWidth, const std::string& end)
{
    if(!isActive() || text.empty() || !ensureFonts() || !isInterfaceProjection())
        return false;
    const bool isTitle = &font == LOADER.getFont(FontSize::Large);
    const unsigned lineHeight = font.getHeight() - 1;
    return drawFaceText(isTitle ? uiFont::Face::Title : uiFont::Face::Text, lineHeight,
                        getTextSize(lineHeight, isTitle), pos, text, format, color, maxWidth, end);
}

bool hasFonts()
{
    return isActive() && ensureFonts();
}

bool drawLabel(uiFont::Face face, float size, DrawPoint pos, const std::string& text, FontStyle format, unsigned color)
{
    if(!isActive() || text.empty() || !ensureFonts())
        return false;
    return drawFaceText(face, static_cast<unsigned>(std::lround(size)), size, pos, text, format | FontStyle::NO_OUTLINE,
                        color, 0xFFFF, "");
}

std::optional<float> getLabelWidth(uiFont::Face face, float size, const std::string& text)
{
    if(!isActive() || !ensureFonts())
        return std::nullopt;
    const float scale = uiPainter::getScale();
    const auto width = uiFont::getWidth(face, getPixels(size, scale), prepareText(face, text), getSpacing(face));
    return width ? std::optional<float>(*width / scale) : std::nullopt;
}

namespace {
    /// The TrueType face that draws the texts of a bitmap font, with its size
    struct FontMeasure
    {
        FontMeasure(uiFont::Face fontFace, unsigned fontPixels, float uiScale)
            : face(fontFace), pixels(fontPixels), scale(uiScale)
        {}
        uiFont::Face face;
        unsigned pixels;
        float scale;

        /// Width of the code points in units of the interface
        std::optional<float> getWidth(const std::u32string& glyphs) const
        {
            const auto width = uiFont::getWidth(face, pixels, glyphs, getSpacing(face));
            return width ? std::optional<float>(*width / scale) : std::nullopt;
        }
    };

    std::optional<FontMeasure> getMeasure(const glFont& font)
    {
        if(!isActive() || !ensureFonts())
            return std::nullopt;
        const bool isTitle = &font == LOADER.getFont(FontSize::Large);
        const float scale = uiPainter::getScale();
        return FontMeasure(isTitle ? uiFont::Face::Title : uiFont::Face::Text,
                           getPixels(getTextSize(font.getHeight() - 1, isTitle), scale), scale);
    }

    unsigned toUnits(float width) { return static_cast<unsigned>(std::lround(width)); }

    /// Bytes of the code point in UTF-8
    unsigned getUtf8Length(char32_t c)
    {
        if(c < 0x80)
            return 1;
        if(c < 0x800)
            return 2;
        return c < 0x10000 ? 3 : 4;
    }
} // namespace

std::optional<unsigned> getTextWidth(const glFont& font, const std::string& text)
{
    const auto measure = getMeasure(font);
    if(!measure)
        return std::nullopt;
    const auto width = measure->getWidth(prepareText(measure->face, text));
    return width ? std::optional<unsigned>(toUnits(*width)) : std::nullopt;
}

std::optional<unsigned> getCharWidth(const glFont& font, char32_t c)
{
    const auto measure = getMeasure(font);
    if(!measure)
        return std::nullopt;
    const auto width = measure->getWidth(prepareText(measure->face, uiFont::encode(std::u32string(1, c))));
    return width ? std::optional<unsigned>(toUnits(*width)) : std::nullopt;
}

std::optional<TextFit> fitText(const glFont& font, const std::string& text, unsigned maxWidth)
{
    const auto measure = getMeasure(font);
    if(!measure)
        return std::nullopt;
    const std::u32string glyphs = prepareText(measure->face, text);
    const auto fullWidth = measure->getWidth(glyphs);
    if(!fullWidth)
        return std::nullopt;
    size_t numFitting = glyphs.size();
    float width = *fullWidth;
    if(width > static_cast<float>(maxWidth) && glyphs.size() > 1)
    {
        // The width grows with every letter: search the longest start that fits, the first letter always counts
        size_t lo = 1, hi = glyphs.size() - 1;
        numFitting = 1;
        while(lo <= hi)
        {
            const size_t mid = (lo + hi) / 2;
            const float midWidth = measure->getWidth(glyphs.substr(0, mid)).value_or(0.f);
            if(midWidth <= static_cast<float>(maxWidth))
            {
                numFitting = mid;
                lo = mid + 1;
            } else
            {
                hi = mid - 1;
            }
        }
        width = measure->getWidth(glyphs.substr(0, numFitting)).value_or(0.f);
    }
    // Bytes of the text as given (the capitals of titles may have other code points)
    const std::u32string codePoints = uiFont::decode(text);
    unsigned numBytes = 0;
    for(size_t i = 0; i < numFitting; ++i)
        numBytes += getUtf8Length(codePoints[i]);
    return TextFit(toUnits(width), numBytes);
}

} // namespace graphicsMod::uiTheme
