// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ChronicleGhosts.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "libsiedler2/ArchivItem_BitmapBase.h"
#include "libsiedler2/ColorBGRA.h"
#include <glad/glad.h>
#include <algorithm>
#include <map>

namespace graphicsMod::chronicleGhosts {

namespace tok = uiTokens;

namespace {
    /// Opacity of a shape where the picture is dark and how much more where it is bright, so the shape keeps a hint
    /// of the drawing of the building
    constexpr float BASE_ALPHA = 0.35f;
    constexpr float BRIGHT_ALPHA = 0.65f;
    /// Opacity of the shapes of sites and of finished buildings
    constexpr float SITE_ALPHA = 0.18f;
    constexpr float BUILDING_ALPHA = 0.4f;

    /// One texture per picture, made on first use
    std::map<const Picture*, gl::Texture>& textures()
    {
        static std::map<const Picture*, gl::Texture> map;
        static const bool registered =
          (glContext::addReleaser([](bool /*contextCurrent*/) { map.clear(); }, glContext::Objects::FromData), true);
        (void)registered;
        return map;
    }

    unsigned getTexture(const Picture& picture)
    {
        gl::Texture& texture = textures()[&picture];
        if(texture.get() != 0)
            return texture.get();
        std::vector<uint8_t> rgba(picture.alpha.size() * 4u, 0xff);
        for(size_t i = 0; i < picture.alpha.size(); ++i)
            rgba[(i * 4u) + 3u] = picture.alpha[i];
        texture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(picture.width),
                     static_cast<GLsizei>(picture.height), 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        return texture.get();
    }
} // namespace

bool isOn()
{
    static const reg::Entry* const entry = reg::find("ui_menu_chronicle_ghost");
    return entry && reg::value(reg::keyOf(*entry)) != 0;
}

Picture makePicture(const libsiedler2::ArchivItem_BitmapBase& bitmap)
{
    Picture picture;
    picture.width = bitmap.getWidth();
    picture.height = bitmap.getHeight();
    picture.origin = PointF(static_cast<float>(bitmap.getNx()), static_cast<float>(bitmap.getNy()));
    picture.alpha.resize(static_cast<size_t>(picture.width) * picture.height);
    for(unsigned y = 0; y < picture.height; ++y)
    {
        for(unsigned x = 0; x < picture.width; ++x)
        {
            const libsiedler2::ColorBGRA c = bitmap.getPixel(x, y);
            if(c.getAlpha() == 0)
                continue;
            const float brightness = ((0.299f * c.getRed()) + (0.587f * c.getGreen()) + (0.114f * c.getBlue())) / 255.f;
            picture.alpha[(y * picture.width) + x] =
              static_cast<uint8_t>(std::lround(255.f * (BASE_ALPHA + (BRIGHT_ALPHA * brightness))));
        }
    }
    return picture;
}

void draw(const chronicle::Chronicle& c, float gf, const std::function<const Picture*(BuildingType)>& pictureOf,
          const chronicleEffects::Transform& toDesktop, float alpha)
{
    for(const chronicle::Building& b : c.buildings)
    {
        if(gf < static_cast<float>(b.siteGf) || (b.goneGf != chronicle::NEVER && gf >= static_cast<float>(b.goneGf)))
            continue;
        const Picture* picture = pictureOf(b.type);
        if(!picture || picture->width == 0 || picture->height == 0)
            continue;
        const bool isDone = b.doneGf != chronicle::NEVER && gf >= static_cast<float>(b.doneGf);
        const PointF topLeft = chronicle::getWorldPos(b.pos) - picture->origin;
        const PointF a = toDesktop(topLeft);
        const PointF z =
          toDesktop(topLeft + PointF(static_cast<float>(picture->width), static_cast<float>(picture->height)));
        uiPainter::texturedRect(uiPainter::RectF(a.x, a.y, z.x, z.y), uiPainter::RectF(0.f, 0.f, 1.f, 1.f),
                                getTexture(*picture),
                                tok::withAlpha(tok::ORNAMENT, (isDone ? BUILDING_ALPHA : SITE_ALPHA) * alpha));
    }
}

} // namespace graphicsMod::chronicleGhosts
