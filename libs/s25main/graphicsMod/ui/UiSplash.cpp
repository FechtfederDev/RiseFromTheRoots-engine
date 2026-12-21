// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiSplash.h"
#include "RttrConfig.h"
#include "UiFont.h"
#include "UiTheme.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "hd/HdPng.h"
#include "ogl/FontStyle.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_BitmapBase.h"
#include "libsiedler2/libsiedler2.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <vector>

namespace graphicsMod::uiSplash {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;

    /// Heights of the logo and of the paw in parts of the height of the desktop: both smaller than the name of the mod
    /// (a tenth), the paw the quieter of the two
    constexpr float LOGO_HEIGHT = 0.1f;
    constexpr float PAW_HEIGHT = 0.075f;
    /// Distance of the pictures in the corners to the left and right edge, of the logo to the line of origin and to
    /// the subtitle, of the paw to its name (parts of the height of the desktop)
    constexpr float CORNER_MARGIN = 0.06f;
    constexpr float FOOT_GAP = 0.03f;
    constexpr float TITLE_GAP = 0.08f;
    constexpr float NAME_GAP = 0.012f;
    /// Size of the name below the paw (units of the interface), that of the line of origin
    constexpr float NAME_SIZE = 12.f;
    /// The paw print: white with the print in its alpha, tinted when drawn
    constexpr const char* PAW_FILE = "<RTTR_RTTR>/dedication/paw.png";
    /// The name of the dog of the paw print
    constexpr const char* NAME = "Attila";
    /// The logo is shown in its own colours
    constexpr tok::Rgba LOGO_COLOR(0xff, 0xff, 0xff, 0xff);
    /// Opacity of the paw in the bronze of the ornaments: a print, quieter than the lines of the frame
    constexpr float PAW_ALPHA = 0.8f;

    struct Picture
    {
        gl::Texture texture;
        float aspect = 0.f;
    };
    struct State
    {
        /// The pictures were read (or found missing) since the last release of the GL objects
        bool isLoaded = false;
        bool hasReleaser = false;
        Picture logo, paw;
    };
    /// The pictures of the splash screen, an object of the namespace so its textures outlive every desktop
    State splashState;

    void releaseGl(bool /*contextCurrent*/)
    {
        splashState.logo = Picture{};
        splashState.paw = Picture{};
        splashState.isLoaded = false;
    }

    void upload(Picture& picture, const libsiedler2::PixelBufferBGRA& pixels)
    {
        picture.texture.create();
        VIDEODRIVER.bindTexture(picture.texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pixels.getWidth(), pixels.getHeight(), 0, GL_BGRA, GL_UNSIGNED_BYTE,
                     pixels.getPixelPtr());
        picture.aspect = static_cast<float>(pixels.getWidth()) / static_cast<float>(pixels.getHeight());
    }

    bool isRowEmpty(const libsiedler2::ArchivItem_BitmapBase& bmp, uint16_t y)
    {
        for(uint16_t x = 0; x < bmp.getWidth(); ++x)
        {
            if(bmp.getPixel(x, y).getAlpha() != 0)
                return false;
        }
        return true;
    }

    /// The logo of RttR down to its first empty row: the wordmark without the line below it, which names the original
    /// game in German
    void loadLogo(Picture& logo)
    {
        const std::string path = RTTRCONFIG.expandPath(s25::folders::assetsBase).string() + "/logo.bmp";
        libsiedler2::Archiv archive;
        const auto* bmp = libsiedler2::load(path, archive) == 0 ?
                            dynamic_cast<const libsiedler2::ArchivItem_BitmapBase*>(archive[0]) :
                            nullptr;
        if(!bmp || bmp->getWidth() == 0 || bmp->getHeight() == 0)
        {
            LOG.write("Splash screen: the logo %1% cannot be read\n") % path;
            return;
        }
        uint16_t rows = bmp->getHeight();
        for(uint16_t y = 1; y < bmp->getHeight(); ++y)
        {
            if(isRowEmpty(*bmp, y) && !isRowEmpty(*bmp, y - 1))
            {
                rows = y;
                break;
            }
        }
        libsiedler2::PixelBufferBGRA pixels(bmp->getWidth(), rows);
        for(uint16_t y = 0; y < rows; ++y)
        {
            for(uint16_t x = 0; x < bmp->getWidth(); ++x)
                pixels.set(x, y, bmp->getPixel(x, y));
        }
        upload(logo, pixels);
    }

    void loadPaw(Picture& paw)
    {
        const std::string path = RTTRCONFIG.expandPath(PAW_FILE).string();
        if(!hdAssets::isPngSupported())
            return;
        try
        {
            upload(paw, hdAssets::loadPng(path));
        } catch(const std::exception& e)
        {
            LOG.write("Splash screen: %1%\n") % e.what();
            paw.texture.reset();
        }
    }

    const State& getLoaded()
    {
        State& s = splashState;
        if(!s.hasReleaser)
        {
            glContext::addReleaser(releaseGl, glContext::Objects::FromData);
            s.hasReleaser = true;
        }
        if(!s.isLoaded)
        {
            s.isLoaded = true;
            loadLogo(s.logo);
            loadPaw(s.paw);
        }
        return s;
    }

    RectF getRect(float left, float bottom, float height, float aspect)
    {
        return RectF(left, bottom - height, left + (height * aspect), bottom);
    }
    RectF getCentred(float centreX, float top, float height, float aspect)
    {
        const float halfWidth = height * aspect / 2.f;
        return RectF(centreX - halfWidth, top, centreX + halfWidth, top + height);
    }
} // namespace

Layout getLayout()
{
    switch(reg::value(reg::Key::ui_splash_tributes))
    {
        case 1: return Layout::Foot;
        case 2: return Layout::BelowTitle;
        case 3: return Layout::Corners;
        default: return Layout::None;
    }
}

Places getPlaces(const Room& room, const Layout layout, const float logoAspect, const float pawAspect)
{
    Places places;
    if(layout == Layout::None)
        return places;
    const RectF& desktop = room.desktop;
    const float height = desktop.getHeight();
    const float centreX = (desktop.left + desktop.right) / 2.f;
    const float logoHeight = LOGO_HEIGHT * height, pawHeight = PAW_HEIGHT * height;
    const float margin = CORNER_MARGIN * height;

    // The paw stands in the lower right corner above its name, which stands on the line of origin
    const float pawWidth = pawHeight * pawAspect;
    const float pawLeft = desktop.right - margin - pawWidth;
    places.paw = getRect(pawLeft, room.originBottom - NAME_SIZE - (NAME_GAP * height), pawHeight, pawAspect);
    places.name = PointF(pawLeft + (pawWidth / 2.f), room.originBottom);

    switch(layout)
    {
        case Layout::None: break;
        case Layout::Foot:
            places.logo =
              getCentred(centreX, room.originTop - (FOOT_GAP * height) - logoHeight, logoHeight, logoAspect);
            break;
        case Layout::BelowTitle:
            places.logo = getCentred(centreX, room.subtitleBottom + (TITLE_GAP * height), logoHeight, logoAspect);
            break;
        case Layout::Corners:
            places.logo = getRect(desktop.left + margin, room.originBottom, logoHeight, logoAspect);
            break;
    }
    return places;
}

void draw(const Room& room)
{
    const Layout layout = getLayout();
    if(layout == Layout::None)
        return;
    const State& s = getLoaded();
    const Places places = getPlaces(room, layout, s.logo.aspect, s.paw.aspect);
    const RectF whole(0.f, 0.f, 1.f, 1.f);
    if(places.logo && s.logo.texture.isValid())
        uiPainter::texturedRect(*places.logo, whole, s.logo.texture.get(), LOGO_COLOR);
    if(places.paw && s.paw.texture.isValid())
    {
        uiPainter::texturedRect(*places.paw, whole, s.paw.texture.get(), tok::withAlpha(tok::ORNAMENT, PAW_ALPHA));
        uiTheme::drawLabel(
          uiFont::Face::Title, NAME_SIZE, DrawPoint(static_cast<int>(places.name.x), static_cast<int>(places.name.y)),
          NAME, FontStyle::CENTER | FontStyle::BOTTOM, tok::toArgb(tok::withAlpha(tok::ORNAMENT, PAW_ALPHA)));
    }
}

} // namespace graphicsMod::uiSplash
