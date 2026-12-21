// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/overview/OverviewPicture.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/overview/OverviewScene.h"
#include "graphicsMod/ui/UiTokens.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "hd/HdPng.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <utility>

namespace graphicsMod::overview {

namespace {
    /// A little sharper than the mipmaps alone
    constexpr float LOD_BIAS = -0.5f;
} // namespace

struct Picture::Work
{
    Work(SceneSource source, const unsigned maxWidth, std::shared_ptr<GroundTextures> textures)
        : source(std::make_unique<SceneSource>(std::move(source))), maxWidth(maxWidth), textures(std::move(textures))
    {}

    /// The painter is made of it by the first painting
    std::unique_ptr<SceneSource> source;
    const unsigned maxWidth;
    const std::shared_ptr<GroundTextures> textures;
    std::unique_ptr<Painter> painter;
    /// Only read while a painting runs
    std::vector<Node> nodes;
    float landStrength = 0.f;
    std::atomic<bool> isCancelled{false};
};

std::string getGroundDir()
{
    const hdAssets::PackageInfo* const package = hdAssets::getGroundPackage();
    return package ? package->dir : std::string();
}

bool isShown()
{
    return reg::value(reg::Key::ui_minimap_picture) != 0 && hdAssets::isShown() && hdAssets::isPngSupported()
           && hdAssets::getGroundPackage();
}

void drawPlaceOfPicture(const uiPainter::RectF& rect)
{
    uiPainter::fillRect(rect, uiTokens::INK);
}

Picture::Picture(SceneSource source, const unsigned maxWidth)
    : groundDir_(overview::getGroundDir()),
      work_(std::make_shared<Work>(std::move(source), maxWidth, GroundTextures::getShared(groundDir_)))
{}

std::vector<std::future<Picture::Painting>>& Picture::getDropped()
{
    static std::vector<std::future<Painting>> dropped;
    return dropped;
}

Picture::~Picture()
{
    work_->isCancelled = true;
    if(!isPainting())
        return;
    std::vector<std::future<Painting>>& dropped = getDropped();
    dropped.erase(std::remove_if(dropped.begin(), dropped.end(),
                                 [](const std::future<Painting>& painting) {
                                     return painting.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
                                 }),
                  dropped.end());
    dropped.push_back(std::move(painting_));
}

Picture::Painting Picture::paint(Work& work)
{
    Painting result;
    if(work.source)
    {
        if(!work.textures->getPackageDir().empty())
        {
            work.textures->addTo(*work.source, work.isCancelled);
            result.messages = work.textures->takeMessages();
        }
        if(work.isCancelled)
            return result;
        work.painter = std::make_unique<Painter>(std::move(work.source->scene), work.maxWidth);
        work.source.reset();
    }
    result.parts = work.painter->paint(work.nodes, work.landStrength, &work.isCancelled);
    return result;
}

void Picture::startPainting(std::vector<Node> nodes, const float landStrength)
{
    RTTR_Assert(!isPainting());
    if(hasFailed_)
        return;
    RTTR_Assert(work_->source || work_->painter);
    work_->nodes = std::move(nodes);
    work_->landStrength = landStrength;
    painting_ = std::async(std::launch::async, [work = work_]() { return paint(*work); });
}

const std::vector<Node>& Picture::getNodes() const
{
    return work_->nodes;
}

unsigned Picture::getMaxWidth() const
{
    return work_->maxWidth;
}

float Picture::getLandStrength() const
{
    return work_->landStrength;
}

void Picture::finish()
{
    RTTR_Assert(!isPainting());
    work_->source.reset();
    work_->painter.reset();
    work_->nodes = std::vector<Node>();
}

void Picture::update(const bool isWaiting)
{
    if(!isPainting() || (!isWaiting && painting_.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
        return;
    try
    {
        const Painting result = painting_.get();
        for(const std::string& message : result.messages)
            LOG.write("Picture of the map: ground texture %1%\n") % message;
        upload(result.parts);
    } catch(const std::exception& e)
    {
        LOG.write("Picture of the map not painted: %1%\n") % e.what();
        hasFailed_ = true;
    }
}

void Picture::upload(const std::vector<PixelRect>& parts)
{
    if(parts.empty())
        return;
    const Painter& painter = *work_->painter;
    const bool isNew = !texture_.isValid();
    if(isNew)
        texture_.create();
    VIDEODRIVER.bindTexture(texture_.get());
    const auto width = static_cast<GLsizei>(painter.getWidth());
    const uint8_t* const pixels = painter.getPixels().data();
    if(isNew)
    {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, LOD_BIAS);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, static_cast<GLsizei>(painter.getHeight()), 0, GL_BGRA,
                     GL_UNSIGNED_BYTE, pixels);
        return;
    }
    GLint oldRowLength = 0;
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &oldRowLength);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, width);
    // The mipmaps are made once, with the last part
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_FALSE);
    for(const PixelRect& part : parts)
    {
        if(&part == &parts.back())
            glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
        glTexSubImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(part.x), static_cast<GLint>(part.y),
                        static_cast<GLsizei>(part.width), static_cast<GLsizei>(part.height), GL_BGRA, GL_UNSIGNED_BYTE,
                        pixels + (static_cast<size_t>(part.y) * painter.getWidth() + part.x) * 4u);
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, oldRowLength);
}

} // namespace graphicsMod::overview
