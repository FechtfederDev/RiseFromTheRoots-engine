// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMenus.h"
#include "Loader.h"
#include "UiCharts.h"
#include "UiFont.h"
#include "UiFooter.h"
#include "UiLoadingScreen.h"
#include "UiMarks.h"
#include "UiOrnament.h"
#include "UiSplash.h"
#include "UiTheme.h"
#include "UiTheme.internal.h"
#include "WindowManager.h"
#include "desktops/Desktop.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/chronicle/ChronicleMenu.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/MathHelpers.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include "s25util/colors.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mygettext/mygettext.h>
#include <optional>

namespace graphicsMod::uiMenus {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;

    /// Height of the meander of the frieze, its distance to the status line or the bottom
    constexpr float FRIEZE_HEIGHT = 10.f;
    constexpr float FRIEZE_GAP = 4.f;
    /// Space around the version texts in the status line
    constexpr float STATUS_PADDING = 4.f;
    /// Opacity of the meander of the frieze: a quiet bronze below the controls
    constexpr float FRIEZE_ALPHA = 0.7f;
    /// Frame of the plan around the desktop: a bronze line and a fainter one inside it (the frame of the stage in the
    /// design), distances from the edge
    constexpr float FRAME_OUTER = 4.f;
    constexpr float FRAME_INNER = 7.f;

    /// Title page: size of the inscription and of the origin lines, the terracotta stroke under the title (72 x 3 of
    /// the design) and the spaces between them
    constexpr float TITLE_SIZE = 30.f;
    constexpr float ORIGIN_SIZE = 12.f;
    constexpr float STROKE_WIDTH = 72.f;
    constexpr float STROKE_HEIGHT = 3.f;
    constexpr float STROKE_GAP = 8.f;
    constexpr float ORIGIN_GAP = 10.f;
    /// Subtitle below the name on the title page and the splash screen
    constexpr const char* SUBTITLE = gettext_noop("An HD mod for Return to the Roots");
    /// Splash screen: height and top of the name in parts of the desktop, the origin line above the frame at the bottom
    constexpr float SPLASH_TITLE_HEIGHT = 0.1f;
    constexpr float SPLASH_TITLE_TOP = 0.36f;
    constexpr float SPLASH_ORIGIN_BOTTOM = 24.f;

    /// Room of the plan drawing in parts of the desktop: right of the buttons of the title pages, which end at 335
    /// of 800, and between the title and the status line
    constexpr float PLAN_LEFT = 0.47f;
    constexpr float PLAN_RIGHT = 0.96f;
    constexpr float PLAN_TOP = 0.25f;
    constexpr float PLAN_BOTTOM = 0.84f;
    /// Opacity of the kinds of lines: the outlines of the building strongest, the construction faintest
    constexpr float OUTLINE_ALPHA = 0.6f;
    constexpr float MEASURE_ALPHA = 0.35f;
    constexpr float CONSTRUCTION_ALPHA = 0.16f;
    /// Labels of the dimensions in Roman numerals, size in units of the drawing, shown at the end of the tracing
    constexpr float LABEL_SIZE = 3.4f;
    constexpr float LABEL_PROGRESS = 0.9f;

    // The front of a temple in units of the drawing: ground line, three steps, six columns, entablature, pediment
    constexpr float GROUND_Y = 78.f;
    constexpr unsigned NUM_COLUMNS = 6;
    constexpr float FIRST_COLUMN_X = 20.f;
    constexpr float COLUMN_STEP = 12.f;
    constexpr float COLUMN_BASE_TOP = 62.f;
    constexpr float COLUMN_TOP = 26.f;
    constexpr float CAPITAL_TOP = 22.f;
    constexpr float ENTABLATURE_TOP = 16.f;
    constexpr float CORNICE_TOP = 14.f;
    constexpr float APEX_Y = 2.f;
    constexpr float CENTRE_X = PLAN_WIDTH / 2.f;
    /// Dimension lines below and right of the building
    constexpr float WIDTH_DIMENSION_Y = 86.f;
    constexpr float HEIGHT_DIMENSION_X = 97.f;
    constexpr float TICK = 1.2f;
    /// Dashes of the centre line and the construction circle
    constexpr float DASH = 3.f;
    constexpr float DASH_GAP = 2.f;
    constexpr float CIRCLE_RADIUS = 44.f;
    constexpr float CIRCLE_CENTRE_Y = 46.f;
    constexpr unsigned CIRCLE_DASHES = 48;

    using Kind = PlanLine::Kind;

    void addLine(std::vector<PlanLine>& lines, float x0, float y0, float x1, float y1, Kind kind = Kind::Outline)
    {
        lines.emplace_back(x0, y0, x1, y1, kind);
    }
    /// Top and sides of a block standing on the line below it
    void addBlock(std::vector<PlanLine>& lines, float left, float top, float right, float bottom)
    {
        addLine(lines, left, bottom, left, top);
        addLine(lines, left, top, right, top);
        addLine(lines, right, top, right, bottom);
    }
    void addDashed(std::vector<PlanLine>& lines, float x0, float y0, float x1, float y1, Kind kind)
    {
        const float length = std::hypot(x1 - x0, y1 - y0);
        const auto numDashes = static_cast<unsigned>(std::ceil(length / (DASH + DASH_GAP)));
        for(unsigned i = 0; i < numDashes; ++i)
        {
            const float pos = static_cast<float>(i) * (DASH + DASH_GAP);
            const float a = pos / length, b = std::min(pos + DASH, length) / length;
            addLine(lines, x0 + ((x1 - x0) * a), y0 + ((y1 - y0) * a), x0 + ((x1 - x0) * b), y0 + ((y1 - y0) * b),
                    kind);
        }
    }
    /// Dimension line with extension lines and the ticks of the plan at both ends
    void addDimension(std::vector<PlanLine>& lines, float x0, float y0, float x1, float y1)
    {
        addLine(lines, x0, y0, x1, y1, Kind::Measure);
        for(const auto& end : {std::make_pair(x0, y0), std::make_pair(x1, y1)})
            addLine(lines, end.first - TICK, end.second + TICK, end.first + TICK, end.second - TICK, Kind::Measure);
    }

    std::vector<PlanLine> makePlanLines()
    {
        std::vector<PlanLine> lines;
        addLine(lines, 0.f, GROUND_Y, PLAN_WIDTH, GROUND_Y);
        // Steps, from the lowest
        addBlock(lines, 8.f, 74.f, 92.f, GROUND_Y);
        addBlock(lines, 11.f, 70.f, 89.f, 74.f);
        addBlock(lines, 14.f, 66.f, 86.f, 70.f);
        for(unsigned i = 0; i < NUM_COLUMNS; ++i)
        {
            const float x = FIRST_COLUMN_X + (static_cast<float>(i) * COLUMN_STEP);
            addBlock(lines, x - 4.f, COLUMN_BASE_TOP, x + 4.f, 66.f);
            addLine(lines, x - 2.2f, COLUMN_BASE_TOP, x - 2.2f, COLUMN_TOP);
            addLine(lines, x + 2.2f, COLUMN_BASE_TOP, x + 2.2f, COLUMN_TOP);
            // Echinus and abacus of the capital
            addLine(lines, x - 2.2f, COLUMN_TOP, x - 3.6f, 24.f);
            addLine(lines, x + 2.2f, COLUMN_TOP, x + 3.6f, 24.f);
            addBlock(lines, x - 4.f, CAPITAL_TOP, x + 4.f, 24.f);
            addLine(lines, x - 3.6f, 24.f, x + 3.6f, 24.f);
        }
        // Architrave with its fascia, cornice
        addLine(lines, 14.f, CAPITAL_TOP, 86.f, CAPITAL_TOP);
        addBlock(lines, 14.f, ENTABLATURE_TOP, 86.f, CAPITAL_TOP);
        addLine(lines, 14.f, 19.f, 86.f, 19.f);
        addBlock(lines, 12.f, CORNICE_TOP, 88.f, ENTABLATURE_TOP);
        // Pediment and tympanum
        addLine(lines, 12.f, CORNICE_TOP, CENTRE_X, APEX_Y);
        addLine(lines, CENTRE_X, APEX_Y, 88.f, CORNICE_TOP);
        addLine(lines, 19.f, 12.8f, CENTRE_X, 5.f);
        addLine(lines, CENTRE_X, 5.f, 81.f, 12.8f);
        addLine(lines, 19.f, 12.8f, 81.f, 12.8f);
        // Centre line, dimensions of width and height
        addDashed(lines, CENTRE_X, -3.f, CENTRE_X, 84.f, Kind::Measure);
        addLine(lines, 8.f, 80.f, 8.f, WIDTH_DIMENSION_Y + 2.f, Kind::Measure);
        addLine(lines, 92.f, 80.f, 92.f, WIDTH_DIMENSION_Y + 2.f, Kind::Measure);
        addDimension(lines, 8.f, WIDTH_DIMENSION_Y, 92.f, WIDTH_DIMENSION_Y);
        addLine(lines, 54.f, APEX_Y, HEIGHT_DIMENSION_X + 2.f, APEX_Y, Kind::Measure);
        addLine(lines, 94.f, GROUND_Y, HEIGHT_DIMENSION_X + 2.f, GROUND_Y, Kind::Measure);
        addDimension(lines, HEIGHT_DIMENSION_X, APEX_Y, HEIGHT_DIMENSION_X, GROUND_Y);
        // Construction circle around the front
        for(unsigned i = 0; i < CIRCLE_DASHES; i += 2)
        {
            const float a0 = 2.f * math::PI * static_cast<float>(i) / CIRCLE_DASHES;
            const float a1 = 2.f * math::PI * static_cast<float>(i + 1) / CIRCLE_DASHES;
            addLine(lines, CENTRE_X + (CIRCLE_RADIUS * std::cos(a0)), CIRCLE_CENTRE_Y + (CIRCLE_RADIUS * std::sin(a0)),
                    CENTRE_X + (CIRCLE_RADIUS * std::cos(a1)), CIRCLE_CENTRE_Y + (CIRCLE_RADIUS * std::sin(a1)),
                    Kind::Construction);
        }
        return lines;
    }

    float getAlpha(Kind kind)
    {
        switch(kind)
        {
            case Kind::Outline: return OUTLINE_ALPHA;
            case Kind::Measure: return MEASURE_ALPHA;
            case Kind::Construction: return CONSTRUCTION_ALPHA;
        }
        return 1.f;
    }

    /// A line of the plan, as wide as the lines of the controls in whole screen pixels: straight lines on whole screen
    /// pixels, slanted ones as thin quads
    void drawPlanLine(float x0, float y0, float x1, float y1, tok::Rgba color, float scale)
    {
        const float pixel = std::max(1.f, std::round(tok::LINE_WIDTH * scale)) / scale;
        if(x0 == x1 || y0 == y1)
        {
            const float left = uiPainter::snap(std::min(x0, x1), scale);
            const float top = uiPainter::snap(std::min(y0, y1), scale);
            const float right = std::max(uiPainter::snap(std::max(x0, x1), scale), left + pixel);
            const float bottom = std::max(uiPainter::snap(std::max(y0, y1), scale), top + pixel);
            uiPainter::fillRect(RectF(left, top, x0 == x1 ? left + pixel : right, y0 == y1 ? top + pixel : bottom),
                                color);
        } else
        {
            uiPainter::line(x0, y0, x1, y1, pixel, color);
        }
    }

    unsigned toColor(tok::Rgba c) { return makeColor(c.a, c.r, c.g, c.b); }
} // namespace

namespace {
    /// Top of the status line at the bottom of the desktop
    float getStatusTop(const RectF& desktop)
    {
        const float lineHeight = static_cast<float>(NormalFont->getHeight());
        float height = static_cast<float>(uiFooter::getLineCount()) * lineHeight + STATUS_PADDING;
        // The tree footer keeps its distance to the bottom edge below the lines
        if(uiFooter::isTreeFooter())
            height += static_cast<float>(uiFooter::getTreeFooterBottomGap(static_cast<int>(desktop.bottom)));
        return desktop.bottom - height;
    }

    /// Bottom of the frame: above the meander over the status line, else the bottom of the desktop
    float getFrameBottom(const RectF& desktop, const bool hasStatusLine)
    {
        return hasStatusLine ? getStatusTop(desktop) - FRIEZE_GAP - FRIEZE_HEIGHT : desktop.bottom;
    }
} // namespace

void drawDesktopFrame(const RectF& desktop, bool hasStatusLine, float scale)
{
    const float frameBottom = getFrameBottom(desktop, hasStatusLine);
    // The pages of the main menu have room for the meander above their status line, the others not
    if(hasStatusLine)
    {
        const float statusTop = getStatusTop(desktop);
        uiPainter::fillRect(RectF(desktop.left, statusTop, desktop.right, desktop.bottom), tok::BAR);
        drawPlanLine(desktop.left, statusTop, desktop.right, statusTop, tok::LINE, scale);
        const RectF band(desktop.left, frameBottom, desktop.right, statusTop - FRIEZE_GAP);
        uiOrnament::meander(band, tok::withAlpha(tok::ORNAMENT, FRIEZE_ALPHA));
    }
    const auto frame = [&](float inset, tok::Rgba color) {
        const RectF r(desktop.left + inset, desktop.top + inset, desktop.right - inset, frameBottom - inset);
        drawPlanLine(r.left, r.top, r.right, r.top, color, scale);
        drawPlanLine(r.left, r.bottom, r.right, r.bottom, color, scale);
        drawPlanLine(r.left, r.top, r.left, r.bottom, color, scale);
        drawPlanLine(r.right, r.top, r.right, r.bottom, color, scale);
    };
    frame(FRAME_OUTER, tok::ORNAMENT_FAINT);
    frame(FRAME_INNER, tok::LINE);
}

float getDesktopFrameBottom(const RectF& desktop, const bool hasStatusLine)
{
    return getFrameBottom(desktop, hasStatusLine) - FRAME_INNER;
}

void drawDesktopGround(const RectF& desktop, const RectF& onScreen, const bool hasStatusLine, const float scale)
{
    uiPainter::fillRect(desktop, tok::GROUND);
    uiPainter::grid(desktop, tok::GRID_FINE_STEP, tok::GRID_FINE, scale);
    uiPainter::grid(desktop, tok::GRID_MAJOR_STEP, tok::GRID_MAJOR, scale);
    drawDesktopFrame(onScreen, hasStatusLine, scale);
}

bool drawTitle(const RectF& logo)
{
    const float alpha = uiTheme::getEntranceAlpha();
    DrawPoint pos(static_cast<int>(logo.left), static_cast<int>(logo.top));
    if(!uiTheme::drawLabel(uiFont::Face::Title, TITLE_SIZE, pos, uiFooter::MOD_NAME, FontStyle::LEFT | FontStyle::TOP,
                           toColor(tok::TEXT)))
        return false;
    const float strokeTop = logo.top + TITLE_SIZE + STROKE_GAP;
    uiPainter::fillRect(
      uiPainter::snap(RectF(logo.left, strokeTop, logo.left + STROKE_WIDTH, strokeTop + STROKE_HEIGHT),
                      uiPainter::getScale()),
      tok::withAlpha(tok::ACCENT, alpha));
    pos.y = static_cast<int>(strokeTop + STROKE_HEIGHT + ORIGIN_GAP);
    uiTheme::drawLabel(uiFont::Face::Text, ORIGIN_SIZE, pos, _(SUBTITLE), FontStyle::LEFT | FontStyle::TOP,
                       toColor(tok::TEXT_QUIET));
    return true;
}

bool drawSplash(const RectF& desktop)
{
    if(!uiTheme::hasFonts())
        return false;
    const float scale = uiPainter::getScale();
    drawDesktopGround(desktop, desktop, false, scale);

    const float centreX = (desktop.left + desktop.right) / 2.f;
    const float titleSize = desktop.getHeight() * SPLASH_TITLE_HEIGHT;
    const float titleTop = desktop.top + (desktop.getHeight() * SPLASH_TITLE_TOP);
    const auto x = static_cast<int>(centreX);
    uiTheme::drawLabel(uiFont::Face::Title, titleSize, DrawPoint(x, static_cast<int>(titleTop)), uiFooter::MOD_NAME,
                       FontStyle::CENTER | FontStyle::TOP, toColor(tok::TEXT));
    const float sizeFactor = titleSize / TITLE_SIZE;
    const float strokeTop = titleTop + titleSize + (STROKE_GAP * sizeFactor);
    const float strokeWidth = STROKE_WIDTH * sizeFactor;
    const float strokeHeight = std::max(STROKE_HEIGHT, STROKE_HEIGHT * sizeFactor / 2.f);
    uiPainter::fillRect(uiPainter::snap(RectF(centreX - (strokeWidth / 2.f), strokeTop, centreX + (strokeWidth / 2.f),
                                              strokeTop + strokeHeight),
                                        scale),
                        tok::ACCENT);
    const float subtitleSize = ORIGIN_SIZE * sizeFactor;
    const float subtitleTop = strokeTop + strokeHeight + (ORIGIN_GAP * sizeFactor);
    uiTheme::drawLabel(uiFont::Face::Text, subtitleSize, DrawPoint(x, static_cast<int>(subtitleTop)), _(SUBTITLE),
                       FontStyle::CENTER | FontStyle::TOP, toColor(tok::TEXT_QUIET));
    const float originBottom = desktop.bottom - SPLASH_ORIGIN_BOTTOM;
    uiTheme::drawLabel(uiFont::Face::Text, ORIGIN_SIZE, DrawPoint(x, static_cast<int>(originBottom)),
                       "Return to the Roots \xC2\xB7 www.siedler25.org", FontStyle::CENTER | FontStyle::BOTTOM,
                       toColor(tok::TEXT_QUIET));
    uiSplash::draw(uiSplash::Room{desktop, subtitleTop + subtitleSize, originBottom - ORIGIN_SIZE, originBottom});
    return true;
}

const std::vector<PlanLine>& getPlanLines()
{
    static const std::vector<PlanLine> lines = makePlanLines();
    return lines;
}

RectF getPlanRoom(const RectF& desktop)
{
    return RectF(desktop.left + (desktop.getWidth() * PLAN_LEFT), desktop.top + (desktop.getHeight() * PLAN_TOP),
                 desktop.left + (desktop.getWidth() * PLAN_RIGHT), desktop.top + (desktop.getHeight() * PLAN_BOTTOM));
}

void drawPlan(const RectF& room, float progress, float alpha)
{
    const float scale = uiPainter::getScale();
    const float size = std::min(room.getWidth() / PLAN_WIDTH, room.getHeight() / PLAN_HEIGHT);
    const float left = (room.left + room.right - (PLAN_WIDTH * size)) / 2.f;
    const float top = (room.top + room.bottom - (PLAN_HEIGHT * size)) / 2.f;

    const std::vector<PlanLine>& lines = getPlanLines();
    float totalLength = 0.f;
    for(const PlanLine& l : lines)
        totalLength += std::hypot(l.x1 - l.x0, l.y1 - l.y0);
    // The lines are traced one after the other: the last one drawn may be drawn in part
    float remaining = std::clamp(progress, 0.f, 1.f) * totalLength;
    for(const PlanLine& l : lines)
    {
        if(remaining <= 0.f)
            break;
        const float length = std::hypot(l.x1 - l.x0, l.y1 - l.y0);
        const float part = length > 0.f ? std::min(1.f, remaining / length) : 1.f;
        remaining -= length;
        const float x1 = l.x0 + ((l.x1 - l.x0) * part), y1 = l.y0 + ((l.y1 - l.y0) * part);
        drawPlanLine(left + (l.x0 * size), top + (l.y0 * size), left + (x1 * size), top + (y1 * size),
                     tok::withAlpha(tok::ORNAMENT, getAlpha(l.kind) * alpha), scale);
    }
    if(progress < LABEL_PROGRESS)
        return;
    // Width and height in Roman numerals, as the plan of a Roman builder would give them
    const float labelAlpha = alpha * (progress - LABEL_PROGRESS) / (1.f - LABEL_PROGRESS) * MEASURE_ALPHA * 2.f;
    const unsigned labelColor = toColor(tok::withAlpha(tok::ORNAMENT, std::min(1.f, labelAlpha)));
    uiTheme::drawLabel(uiFont::Face::Title, LABEL_SIZE * size,
                       DrawPoint(static_cast<int>(left + (CENTRE_X * size)),
                                 static_cast<int>(top + ((WIDTH_DIMENSION_Y + TICK) * size))),
                       "LXXXIV", FontStyle::CENTER | FontStyle::TOP, labelColor);
    uiTheme::drawLabel(uiFont::Face::Title, LABEL_SIZE * size,
                       DrawPoint(static_cast<int>(left + ((HEIGHT_DIMENSION_X - TICK) * size)),
                                 static_cast<int>(top + ((GROUND_Y + APEX_Y) / 2.f * size))),
                       "LXXVI", FontStyle::RIGHT | FontStyle::VCENTER, labelColor);
}

} // namespace graphicsMod::uiMenus

namespace graphicsMod::uiTheme {

namespace {
    using uiPainter::RectF;
    using uiPainter::toRectF;
    using Clock = std::chrono::steady_clock;
    using Seconds = std::chrono::duration<float>;
    /// The plan drawing is traced after the entrance of the desktop
    constexpr Seconds PLAN_DELAY(0.15f);
    constexpr Seconds PLAN_DURATION(2.4f);

    /// Part of the animation from start that has passed (0..1): all of it for reproducible frames
    float getPassed(Clock::time_point start, Seconds delay, Seconds duration)
    {
        if(devConfig::isReproducible())
            return 1.f;
        const Seconds passed = Clock::now() - start - delay;
        return std::clamp(passed / duration, 0.f, 1.f);
    }
    float easeInOut(float t) { return t * t * (3.f - (2.f * t)); }

    /// Only the backgrounds of the menus: the pictures of the loading screens and the splash stay
    bool isMenuBackground(const glArchivItem_Bitmap& original)
    {
        return &original == LOADER.getImageN("menu", 0) || &original == LOADER.getImageN("setup013", 0)
               || &original == LOADER.getImageN("setup015", 0);
    }

    /// The main menu and its pages show the version texts in a status line at the bottom of the part on the screen
    bool hasStatusLine(const glArchivItem_Bitmap& original) { return &original == LOADER.getImageN("menu", 0); }

    /// The frame stands around the part of the desktop on the screen
    RectF getFrameRect(const Rect& rect)
    {
        const RectF r = toRectF(rect);
        const Extent visible = uiFooter::getVisibleSize(rect.getSize());
        return RectF(r.left, r.top, r.left + static_cast<float>(visible.x), r.top + static_cast<float>(visible.y));
    }
} // namespace

bool drawDesktopBackground(const Rect& rect, const glArchivItem_Bitmap& original)
{
    // The loading screen of a game follows the loading also when the screen of RttR is shown
    if(Desktop* desktop = WINDOWMANAGER.getCurrentDesktop(); desktop && uiLoadingScreen::follow(*desktop, original))
    {
        uiMenus::drawDesktopGround(toRectF(rect), getFrameRect(rect), false, uiPainter::getScale());
        uiLoadingScreen::draw(*desktop, original);
        return true;
    }
    if(!isActive() || !isMenuBackground(original))
        return false;
    uiMenus::drawDesktopGround(toRectF(rect), getFrameRect(rect), hasStatusLine(original), uiPainter::getScale());
    return true;
}

std::optional<float> getDesktopFrameBottom(const Rect& rect, const glArchivItem_Bitmap& original)
{
    if(!isActive() || !isMenuBackground(original))
        return std::nullopt;
    return uiMenus::getDesktopFrameBottom(getFrameRect(rect), hasStatusLine(original));
}

bool drawMenuImage(const ITexture* image, const Rect& rect)
{
    if(!isActive() || !image)
        return false;
    if(uiCharts::isChartPaper(*image))
    {
        // In the place of the picture, which is drawn less its origin
        uiCharts::drawSheet(uiPainter::toRectF(Rect::move(rect, -image->getOrigin())), uiPainter::getScale());
        return true;
    }
    if(image != LOADER.getImageN("logo", 0))
        return false;
    if(!uiMenus::drawTitle(uiPainter::toRectF(rect)))
        return false;
    const Clock::time_point planStart = detail::getPlanStart();
    const uiPainter::RectF desktop = uiPainter::toRectF(Rect(Position(0, 0), VIDEODRIVER.getRenderSize()));
    if(!chronicleMenu::draw(chronicleMenu::getRoom(desktop), getEntranceAlpha()))
        uiMenus::drawPlan(uiMenus::getPlanRoom(desktop), easeInOut(getPassed(planStart, PLAN_DELAY, PLAN_DURATION)),
                          getEntranceAlpha());
    return true;
}

bool drawSpriteInstead(const glArchivItem_Bitmap& bmp, const DrawPoint& origin)
{
    // The arrows up and down in io.lst and the width of the angle drawn instead as a part of their larger side
    constexpr unsigned ARROW_UP = 33;
    constexpr unsigned ARROW_DOWN = 34;
    constexpr float ARROW_ANGLE_PART = 0.9f;
    // The spriteHook asks for every sprite drawn, also in the world: the size sorts out nearly all before the loader
    static std::optional<Extent> arrowSize;
    if(!isActive())
        return false;
    if(!arrowSize)
    {
        const glArchivItem_Bitmap* arrow = LOADER.getImageN("io", ARROW_DOWN);
        if(!arrow)
            return false;
        arrowSize = arrow->getSize();
    }
    if(bmp.getSize() != *arrowSize)
        return false;
    const bool pointsUp = &bmp == LOADER.getImageN("io", ARROW_UP);
    if(!pointsUp && &bmp != LOADER.getImageN("io", ARROW_DOWN))
        return false;
    // The sprite is drawn less its origin (offset of the picture)
    const DrawPoint topLeft = origin - bmp.getOrigin();
    const auto size = static_cast<float>(std::max(arrowSize->x, arrowSize->y));
    uiMarks::drawAngle(static_cast<float>(topLeft.x) + static_cast<float>(arrowSize->x) / 2.f,
                       static_cast<float>(topLeft.y) + static_cast<float>(arrowSize->y) / 2.f, ARROW_ANGLE_PART * size,
                       uiMarks::COLOR, pointsUp);
    return true;
}

} // namespace graphicsMod::uiTheme
