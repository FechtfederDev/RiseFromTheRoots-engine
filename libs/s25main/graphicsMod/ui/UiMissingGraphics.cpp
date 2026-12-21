// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMissingGraphics.h"
#include "Loader.h"
#include "Msgbox.h"
#include "UiFooter.h"
#include "WindowManager.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlTimer.h"
#include "enum_cast.hpp"
#include "graphicsMod/core/DevConfig.h"
#include "hd/HdAssets.h"
#include "helpers/format.hpp"
#include "ingameWindows/IngameWindow.h"
#include "mygettext/mygettext.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include "gameData/const_gui_ids.h"
#include "s25util/colors.h"
#include "s25util/utf8.h"
#include <boost/filesystem/directory.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/filesystem/path.hpp>
#include <chrono>
#include <memory>
#include <utility>
#include <vector>

namespace bfs = boost::filesystem;

namespace graphicsMod::uiMissingGraphics {

namespace {
    using namespace std::chrono_literals;

    /// Id among the controls of the main menu
    constexpr unsigned CONTROL_ID = 101;

/// Program of the release that converts the graphics
#ifdef _WIN32
    constexpr const char* SETUP_NAME = "RiseFromTheRootsSetup.exe";
#else
    constexpr const char* SETUP_NAME = "setup.sh";
#endif

    /// Absolute, empty without a notice
    bfs::path missingFolder;

    bool isMissingOrEmpty(const bfs::path& folder)
    {
        boost::system::error_code ec;
        const bfs::directory_iterator it(folder, ec);
        return ec || it == bfs::directory_iterator();
    }

    std::string getDisplayName(const bfs::path& folder)
    {
        const std::string& name = folder.string();
        // The fonts take only UTF-8, a file system may have other names
        return s25util::isValidUTF8(name) ? name : s25util::ansiToUTF8(name);
    }

    /// The path in lines of at most maxWidth, broken after a separator. A longer name of a folder keeps its line.
    std::vector<std::string> breakPath(const std::string& path, const glFont& font, const unsigned maxWidth)
    {
        std::vector<std::string> lines(1);
        for(std::string::size_type start = 0; start < path.size();)
        {
            const auto separator = path.find_first_of("/\\", start);
            const auto end = separator == std::string::npos ? path.size() : separator + 1;
            const std::string part = path.substr(start, end - start);
            if(!lines.back().empty() && font.getWidth(lines.back() + part) > maxWidth)
                lines.emplace_back();
            lines.back() += part;
            start = end;
        }
        return lines;
    }

    /// Wider than a message box and as high as its text, so a long path can be read at once
    class NoticeWindow : public IngameWindow
    {
        enum
        {
            ID_icon,
            ID_text,
            ID_btOk
        };
        /// Fits the smallest screen (800x600)
        static constexpr Extent SIZE{560, 140};
        static constexpr unsigned MAX_TEXT_HEIGHT = 440;
        static constexpr Extent BUTTON_SIZE{90, 20};
        static constexpr unsigned PADDING = 15;

        Window& msgHandler_;

        void msgButtonClick(unsigned) override
        {
            msgHandler_.msgMsgBoxResult(getID(), MsgboxResult::Ok);
            close();
        }

    public:
        NoticeWindow(const bfs::path& folder, Window& msgHandler)
            : IngameWindow(CGI_MSGBOX, IngameWindow::posCenter, SIZE, _("Graphics not found"),
                           LOADER.getImageN("resource", 41), true, CloseBehavior::Custom),
              msgHandler_(msgHandler)
        {
            DrawPoint textPos = DrawPoint(contentOffset) + DrawPoint::all(PADDING);
            if(glArchivItem_Bitmap* icon = LOADER.getImageN("io", rttr::enumCast(MsgboxIcon::ExclamationRed)))
            {
                addImage(ID_icon, textPos + icon->getOrigin(), icon);
                textPos.x += icon->getWidth() + PADDING;
            }
            const unsigned textWidth = getRightBottomBoundary().x - textPos.x - PADDING;
            ctrlMultiline* text =
              addMultiline(ID_text, textPos, Extent(textWidth, MAX_TEXT_HEIGHT), TextureColor::Green2, NormalFont);
            text->showBackground(false);
            text->addString(
              helpers::format(isMissingOrEmpty(folder) ?
                                _("The new graphics of %1% were not found. %1% needs them: without them the game "
                                  "runs as Return to the Roots, without the functions of the mod.") :
                                _("The new graphics of %1% are missing or incomplete. %1% needs them: without them the "
                                  "game runs as Return to the Roots, without the functions of the mod."),
                              uiFooter::MOD_NAME),
              COLOR_YELLOW);
            text->addString("", COLOR_YELLOW);
            text->addString(_("They belong in this folder:"), COLOR_YELLOW);
            for(const std::string& line :
                breakPath(getDisplayName(folder), *NormalFont, textWidth - 2 * ctrlMultiline::PADDING))
                text->addString(line, COLOR_WHITE);
            text->addString("", COLOR_YELLOW);
            text->addString(helpers::format(_("Please run the setup (%1%). It converts the graphics and puts them "
                                              "there. Then start the game again."),
                                            SETUP_NAME),
                            COLOR_YELLOW);
            text->resize(text->getContentSize());

            const int buttonY = textPos.y + static_cast<int>(text->getSize().y + PADDING);
            setIwSize(Extent(getIwSize().x, buttonY + BUTTON_SIZE.y + PADDING - contentOffset.y));
            addTextButton(ID_btOk, DrawPoint((getSize().x - BUTTON_SIZE.x) / 2, buttonY), BUTTON_SIZE,
                          TextureColor::Green2, _("OK"), NormalFont);
            moveToCenter(); // Again, with the final height
        }
    };

    /// Control of the main menu that shows the notice a moment after the menu. The timers of the menu wait until the
    /// notice is closed, so the question of RttR for debug data follows it.
    class NoticeStarter : public Window
    {
        std::vector<ctrlTimer*> waitingTimers_;

        void drawImpl() override {}

    public:
        explicit NoticeStarter(Window& mainMenu)
            : Window(&mainMenu, CONTROL_ID, DrawPoint(0, 0)), waitingTimers_(mainMenu.getCtrls<ctrlTimer>())
        {
            for(ctrlTimer* timer : waitingTimers_)
                timer->stop();
            addTimer(0, 250ms);
        }

        void msgTimer(const unsigned ctrlId) override
        {
            getCtrl<ctrlTimer>(ctrlId)->stop();
            WINDOWMANAGER.show(std::make_unique<NoticeWindow>(std::exchange(missingFolder, bfs::path()), *this));
        }

        void msgMsgBoxResult(unsigned, MsgboxResult) override
        {
            for(ctrlTimer* timer : waitingTimers_)
                timer->start();
        }
    };
} // namespace

void setFolder(const std::string& folder)
{
    missingFolder = folder.empty() ? bfs::path() : bfs::absolute(folder).lexically_normal().make_preferred();
}

void addTo(Window& mainMenu)
{
    if(!missingFolder.empty() && !hdAssets::isLoaded() && !devConfig::isReproducible())
        mainMenu.addCtrl(std::make_unique<NoticeStarter>(mainMenu));
}

} // namespace graphicsMod::uiMissingGraphics
