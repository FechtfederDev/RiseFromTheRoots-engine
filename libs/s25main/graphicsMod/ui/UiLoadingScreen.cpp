// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiLoadingScreen.h"
#include "Loader.h"
#include "RttrConfig.h"
#include "UiFont.h"
#include "UiMenuTree.h"
#include "UiMenuTreeControls.h"
#include "UiOrnament.h"
#include "UiSettingsPage.h"
#include "UiTheme.h"
#include "WindowManager.h"
#include "controls/ctrlText.h"
#include "desktops/dskGameLoader.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "hd/HdAssets.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include "s25util/Log.h"
#include <boost/nowide/fstream.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>

namespace graphicsMod::uiLoadingScreen {

namespace {
    namespace tok = uiTokens;
    using loadProgress::Clock;
    using uiPainter::RectF;

    /// The durations of the last loading, read at the next one
    constexpr const char* DURATIONS_FILE = "<RTTR_USERDATA>/LoadingTimes.txt";

    /// Measures on the canvas of the tree (pixels of its height of 2160): room around the picture for its frame, height
    /// of the bar, space between the picture and the bar for the number of the progress, and the size of that number
    constexpr float FRAME_ROOM = 40.f;
    constexpr float BAR_HEIGHT = 30.f;
    constexpr float BAR_GAP = 100.f;
    constexpr float PERCENT_SIZE = 40.f;
    constexpr float PERCENT_GAP = 16.f;
    /// Opacity of the meander of the bar where the loading has not come yet
    constexpr float BAR_TRACK_ALPHA = 0.3f;
    /// Light at the head of the bar in the colour of the sap of the tree, its radius in heights of the bar
    constexpr tok::Rgba HEAD_COLOR(0xf1, 0xc5, 0x84, 0x99);
    constexpr float HEAD_RADIUS = 1.5f;
    constexpr tok::Rgba BRONZE_LIGHT(0xd8, 0xb7, 0x80, 0xff);
    /// The steps of the loading are the rows of the column of the main menu, from its first button on, 30 units of the
    /// layout of RttR apart
    constexpr int FIRST_ROW_TOP = 180;
    constexpr int ROW_PITCH = 30;
    /// Symbols of the steps: the map pinned at the wall, the chiefs at the table, the crate spread out, the world glued
    /// together, off we go
    constexpr std::array<uiMenuTree::Symbol, 5> STEP_SYMBOLS{uiMenuTree::Symbol::Map, uiMenuTree::Symbol::People,
                                                             uiMenuTree::Symbol::Tiles, uiMenuTree::Symbol::Puzzle,
                                                             uiMenuTree::Symbol::Forward};
    /// The earlier steps are quieter than the latest one
    constexpr float EARLIER_ALPHA = 0.75f;
    /// Texts of dskGameLoader: the name of the map and after it the lines of its steps
    constexpr unsigned ID_MAP_TITLE = 10;
    constexpr unsigned ID_FIRST_LINE = 11;
    constexpr unsigned NUM_LINES = 5;
    /// Lines shown before the textures are loaded: the map loaded, the chiefs assembled
    constexpr unsigned LINES_BEFORE_TEXTURES = 2;

    loadProgress::Durations readDurations()
    {
        // Reproducible frames do not depend on an earlier loading
        if(devConfig::isReproducible())
            return loadProgress::getDefaultDurations();
        boost::nowide::ifstream file(RTTRCONFIG.expandPath(DURATIONS_FILE));
        if(file)
        {
            if(const std::optional<loadProgress::Durations> d = loadProgress::read(file))
                return *d;
        }
        return loadProgress::getDefaultDurations();
    }

    void writeDurations(const loadProgress::Durations& durations)
    {
        boost::nowide::ofstream file(RTTRCONFIG.expandPath(DURATIONS_FILE));
        if(file)
            loadProgress::write(file, durations);
    }

    float getAspect(const glArchivItem_Bitmap& picture)
    {
        return picture.getHeight() ? static_cast<float>(picture.getWidth()) / static_cast<float>(picture.getHeight()) :
                                     1.f;
    }

    bool isSwitchedOn() { return reg::value(reg::Key::ui_loading_screen) != 0 && uiMenuTree::isShown(); }
} // namespace

bool isShown(const libsiedler2::ArchivItem_BitmapBase& picture)
{
    return isSwitchedOn() && hdAssets::getDirectTexture(picture);
}

int getPercent(const loadProgress::Tracker& tracker)
{
    if(tracker.isFinished())
        return 100;
    return std::min(99, static_cast<int>(tracker.getFraction() * 100.f));
}

Layout getLayout(const RectF& room, const float columnLeft, const float canvasScale, const float pictureAspect)
{
    const float frame = FRAME_ROOM * canvasScale;
    const float barTop = room.bottom - (BAR_HEIGHT * canvasScale);
    // The picture as large as it fits above the bar, in the middle of the room
    const RectF space(room.left + frame, room.top + frame, room.right - frame, barTop - (BAR_GAP * canvasScale));
    const float height = std::min(space.getHeight(), space.getWidth() / pictureAspect);
    const float width = height * pictureAspect;
    const float left = (space.left + space.right - width) / 2.f;
    const RectF picture(left, space.top, left + width, space.top + height);
    return Layout{picture, RectF(columnLeft, barTop, picture.right, room.bottom)};
}

std::optional<loadProgress::Part> getRunningPart(const unsigned numLinesDone)
{
    if(numLinesDone == LINES_BEFORE_TEXTURES)
        return loadProgress::Part::Archives;
    if(numLinesDone == LINES_BEFORE_TEXTURES + 1)
        return loadProgress::Part::World;
    return std::nullopt;
}

bool isLoaded(const unsigned numLinesDone)
{
    return numLinesDone >= LINES_BEFORE_TEXTURES + 2;
}

namespace {
    /// The loading followed on the loading screen now
    struct Session
    {
        Session(const Desktop& loader, const bool isNew)
            : loader(&loader), isNew(isNew), tracker(readDurations(), Clock::now())
        {}

        /// Only to know the desktop again, never used through
        const Desktop* loader;
        /// The new screen was chosen when the loading began
        bool isNew;
        loadProgress::Tracker tracker;
        /// Takes the reports of the HD textures and draws the screen in between while the loading runs
        std::optional<loadProgress::Scope> scope;
        /// Lines of the steps shown when the screen was followed last
        unsigned numLinesSeen = 0;
        loadProgress::Clock::duration drawTime{};
        unsigned numDrawn = 0;
        /// Part of the loading the bar showed when it was drawn last, and the largest step it made from one drawing to
        /// the next
        float lastShown = 0.f;
        float largestStep = 0.f;
    };

    std::unique_ptr<Session>& session()
    {
        static std::unique_ptr<Session> s;
        return s;
    }

    bool isDrawingInBetween = false;

    /// The new screen is shown as long as its switch stays on
    bool isShownNow(const Session& s) { return s.isNew && isSwitchedOn(); }

    /// Lines of the steps the loading screen of RttR shows now
    unsigned getNumLinesDone(const Desktop& loader)
    {
        unsigned numDone = 0;
        for(unsigned i = 0; i < NUM_LINES; ++i)
        {
            const auto* line = loader.getCtrl<ctrlText>(ID_FIRST_LINE + i);
            if(line && !line->getText().empty())
                numDone = i + 1;
        }
        return numDone;
    }

    /// Draws the current desktop and shows it at once, from inside a step of the loading
    void drawInBetween(Session& s)
    {
        // Reproducible frames come from the main loop only
        if(isDrawingInBetween || !isShownNow(s) || devConfig::isReproducible())
            return;
        Desktop* desktop = WINDOWMANAGER.getCurrentDesktop();
        if(!desktop || desktop != s.loader)
            return;
        isDrawingInBetween = true;
        const Clock::time_point start = Clock::now();
        VIDEODRIVER.clearScreen();
        desktop->draw();
        VIDEODRIVER.swapBuffers();
        s.drawTime += Clock::now() - start;
        ++s.numDrawn;
        isDrawingInBetween = false;
    }

    void finish(Session& s)
    {
        s.scope.reset();
        s.tracker.finish(Clock::now());
        const loadProgress::Durations& d = s.tracker.getMeasured();
        LOG.write("Loading screen: archives %1% ms, HD textures %2% ms, packing %3% ms, world %4% ms; drawn %5% times "
                  "in between in %6% ms, largest step of the bar %7% per cent\n")
          % std::lround(d.at(loadProgress::Part::Archives)) % std::lround(d.at(loadProgress::Part::HdTextures))
          % std::lround(d.at(loadProgress::Part::Packing)) % std::lround(d.at(loadProgress::Part::World)) % s.numDrawn
          % std::lround(std::chrono::duration<float, std::milli>(s.drawTime).count())
          % std::lround(s.largestStep * 100.f);
        // Reproducible frames do not depend on an earlier loading, the screen of RttR keeps no file
        if(s.isNew && !devConfig::isReproducible() && loadProgress::isPlausible(d))
            writeDurations(d);
    }

    /// Follows the loading shown by the desktop, a new loading begins a new session
    void followLoading(const Desktop& loader, const glArchivItem_Bitmap& picture)
    {
        const unsigned numDone = getNumLinesDone(loader);
        std::unique_ptr<Session>& s = session();
        // The lines of one loading only come: fewer than before are another loading on a desktop at the same place
        if(!s || s->loader != &loader || numDone < s->numLinesSeen)
            s = std::make_unique<Session>(loader, isShown(picture));
        s->numLinesSeen = numDone;
        const std::optional<loadProgress::Part> current = s->tracker.getPart();
        if(isLoaded(numDone))
        {
            if(!s->tracker.isFinished())
                finish(*s);
        } else if(const std::optional<loadProgress::Part> part = getRunningPart(numDone);
                  part && (!current || *current < *part))
        {
            s->tracker.enter(*part, Clock::now());
            if(!s->scope)
            {
                Session* followed = s.get();
                s->scope.emplace(s->tracker, [followed]() { drawInBetween(*followed); });
            }
        }
    }

    void drawSteps(const Desktop& loader, const RectF& visible, const float alpha)
    {
        if(!NormalFont)
            return;
        // The lines tell the steps done, the latest one stands out
        const unsigned numShown = std::min<unsigned>(getNumLinesDone(loader), STEP_SYMBOLS.size());
        for(unsigned i = 0; i < numShown; ++i)
        {
            const auto* line = loader.getCtrl<ctrlText>(ID_FIRST_LINE + i);
            if(!line)
                continue;
            const bool isLatest = i + 1 == numShown;
            const float lineAlpha = (isLatest ? 1.f : EARLIER_ALPHA) * alpha;
            const RectF row = uiMenuTree::getColumnButtonRect(visible, FIRST_ROW_TOP + static_cast<int>(i) * ROW_PITCH);
            const int middle = static_cast<int>(std::lround((row.top + row.bottom) / 2.f));
            uiMenuTree::drawSymbolAndText(
              visible, DrawPoint(static_cast<int>(row.left), middle), STEP_SYMBOLS[i],
              tok::withAlpha(BRONZE_LIGHT, lineAlpha), *NormalFont, line->getText(),
              tok::toArgb(tok::withAlpha(isLatest ? tok::TEXT : tok::TEXT_QUIET, lineAlpha)));
        }
    }

    void drawBar(const loadProgress::Tracker& tracker, const RectF& bar, const float alpha)
    {
        const float scale = uiPainter::getScale();
        uiPainter::strokeRoundRect(bar.grown(tok::LINE_WIDTH), 0.f, tok::LINE_WIDTH, tok::withAlpha(tok::LINE, alpha));
        uiOrnament::meander(bar, tok::withAlpha(tok::ORNAMENT, BAR_TRACK_ALPHA * alpha));
        const float head = uiPainter::snap(bar.left + (bar.getWidth() * tracker.getFraction()), scale);
        if(head <= bar.left)
            return;
        {
            const uiPainter::ScissorScope done(RectF(bar.left, bar.top, head, bar.bottom));
            uiOrnament::meander(bar, tok::withAlpha(BRONZE_LIGHT, alpha));
        }
        if(!tracker.isFinished())
            uiPainter::glow(PointF(head, (bar.top + bar.bottom) / 2.f), HEAD_RADIUS * bar.getHeight(),
                            tok::withAlpha(HEAD_COLOR, alpha));
    }

    void draw(const Desktop& loader, const glArchivItem_Bitmap& picture, Session& s)
    {
        const loadProgress::Tracker& tracker = s.tracker;
        s.largestStep = std::max(s.largestStep, tracker.getFraction() - s.lastShown);
        s.lastShown = tracker.getFraction();
        const RectF visible = uiMenuTree::getVisible(loader.getSize());
        const float scale = uiPainter::getScale();
        {
            // The tree stands still while the rest enters, and without sap, mist and wave: the loading blocks the
            // thread, so the screen is drawn only a few times per second and any motion would stutter
            const uiTheme::SteadyScope steady;
            uiMenuTree::draw(visible, 1.f, true);
            uiSettingsPage::drawTreeFooter(loader);
        }
        const uiTheme::EntranceScope entrance;
        const float alpha = uiTheme::getEntranceAlpha();
        if(const auto* title = loader.getCtrl<ctrlText>(ID_MAP_TITLE); title && !title->getText().empty())
            uiMenuTree::drawColumnHeading(visible, title->getText(), alpha);
        drawSteps(loader, visible, alpha);

        const RectF column = uiMenuTree::getColumnButtonRect(visible, FIRST_ROW_TOP);
        const float canvasScale = visible.getHeight() / uiSettingsPage::design::CANVAS_HEIGHT;
        const Layout layout =
          getLayout(uiMenuTree::getChronicleRoom(visible), column.left, canvasScale, getAspect(picture));
        const RectF place = uiPainter::snap(layout.picture, scale);
        // Transparent pixels of the picture are black like on the loading screen of RttR
        uiPainter::fillRect(place, tok::withAlpha(tok::Rgba(0, 0, 0, 0xff), alpha));
        // The picture is the background of the desktop, which draws it unchanged
        const_cast<glArchivItem_Bitmap&>(picture).drawFull( // NOLINT(cppcoreguidelines-pro-type-const-cast)
          Rect(DrawPoint(static_cast<int>(std::lround(place.left)), static_cast<int>(std::lround(place.top))),
               Extent(static_cast<unsigned>(std::lround(place.getWidth())),
                      static_cast<unsigned>(std::lround(place.getHeight())))),
          tok::toArgb(tok::withAlpha(tok::Rgba(0xff, 0xff, 0xff, 0xff), alpha)));
        uiSettingsPage::drawPlateFrame(uiSettingsPage::Geometry(visible, uiSettingsPage::getControlLineHeight()),
                                       place);
        drawBar(tracker, uiPainter::snap(layout.bar, scale), alpha);

        const float size = PERCENT_SIZE * canvasScale;
        uiTheme::drawLabel(uiFont::Face::Text, size,
                           DrawPoint(static_cast<int>(layout.bar.right),
                                     static_cast<int>(layout.bar.top - (PERCENT_GAP * canvasScale) - size)),
                           std::to_string(getPercent(tracker)) + " %", FontStyle::RIGHT | FontStyle::TOP,
                           tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)));
    }

    /// The texts of RttR only on its loading screen
    void showTextsOfRttr(Desktop& loader, const bool show)
    {
        if(auto* title = loader.getCtrl<Window>(ID_MAP_TITLE))
            title->setVisible(show);
        for(unsigned i = 0; i < NUM_LINES; ++i)
        {
            if(auto* line = loader.getCtrl<Window>(ID_FIRST_LINE + i))
                line->setVisible(show);
        }
    }
} // namespace

bool follow(Desktop& desktop, const glArchivItem_Bitmap& picture)
{
    if(!dynamic_cast<const dskGameLoader*>(&desktop))
    {
        // Another desktop: the loading is over or was given up
        session().reset();
        return false;
    }
    // Drawing from inside a step only draws, the loading did not move on
    if(!isDrawingInBetween)
        followLoading(desktop, picture);
    const std::unique_ptr<Session>& s = session();
    const bool isNew = s && isShownNow(*s);
    showTextsOfRttr(desktop, !isNew);
    return isNew;
}

void draw(const Desktop& loader, const glArchivItem_Bitmap& picture)
{
    if(const std::unique_ptr<Session>& s = session(); s && s->loader == &loader)
        draw(loader, picture, *s);
}

} // namespace graphicsMod::uiLoadingScreen
