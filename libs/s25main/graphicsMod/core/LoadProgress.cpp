// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LoadProgress.h"
#include <algorithm>
#include <istream>
#include <locale>
#include <ostream>
#include <sstream>
#include <string>
#include <utility>

namespace graphicsMod::loadProgress {

namespace {
    constexpr const char* FORMAT = "rttr-loading-times 1";
    /// Names of the parts in the text of write(), in the order of Part
    constexpr std::array<const char*, NUM_PARTS> PART_NAMES{"archives", "hd_textures", "packing", "world"};

    /// Loading a savegame of five nations with an HD package of about 3300 graphics on a desktop PC (Ryzen 7
    /// 5800X, Radeon RX 9070 XT, NVMe, 3840x2160): 893 HD textures to make. Only the shares count, a slower computer
    /// takes longer in each.
    constexpr std::array<float, NUM_PARTS> DEFAULT_MS{70.f, 7000.f, 850.f, 350.f};
    constexpr unsigned DEFAULT_HD_TEXTURES = 893;

    /// The innermost scope, the one the reports go to
    Scope* activeScope = nullptr;

    float toMs(Clock::duration d) { return std::chrono::duration<float, std::milli>(d).count(); }
} // namespace

Durations getDefaultDurations()
{
    Durations d;
    d.ms = DEFAULT_MS;
    d.numHdTextures = DEFAULT_HD_TEXTURES;
    d.msPerHdTexture = d.at(Part::HdTextures) / static_cast<float>(DEFAULT_HD_TEXTURES);
    return d;
}

std::optional<Durations> read(std::istream& in)
{
    std::string line;
    if(!std::getline(in, line) || line != FORMAT)
        return std::nullopt;
    Durations d;
    std::array<bool, NUM_PARTS> isRead{};
    while(std::getline(in, line))
    {
        // The numbers have a decimal point whatever the locale of the game
        std::istringstream words(line);
        words.imbue(std::locale::classic());
        std::string name;
        words >> name;
        const auto* it = std::find_if(PART_NAMES.begin(), PART_NAMES.end(),
                                      [&name](const char* partName) { return name == partName; });
        if(it == PART_NAMES.end())
            return std::nullopt;
        const auto index = static_cast<unsigned>(it - PART_NAMES.begin());
        words >> d.ms[index];
        if(index == static_cast<unsigned>(Part::HdTextures))
            words >> d.numHdTextures >> d.msPerHdTexture;
        if(words.fail() || d.ms[index] < 0.f || d.msPerHdTexture < 0.f)
            return std::nullopt;
        isRead[index] = true;
    }
    if(!std::all_of(isRead.begin(), isRead.end(), [](bool b) { return b; }))
        return std::nullopt;
    return d;
}

void write(std::ostream& out, const Durations& durations)
{
    out.imbue(std::locale::classic());
    out << FORMAT << '\n';
    for(unsigned i = 0; i < NUM_PARTS; ++i)
    {
        out << PART_NAMES[i] << ' ' << durations.ms[i];
        if(i == static_cast<unsigned>(Part::HdTextures))
            out << ' ' << durations.numHdTextures << ' ' << durations.msPerHdTexture;
        out << '\n';
    }
}

Tracker::Tracker(const Durations& expected, Clock::time_point start) : expected_(expected), partStart_(start)
{
    // A loading without HD textures keeps the time per texture of the last one that made any
    measured_.numHdTextures = expected.numHdTextures;
    measured_.msPerHdTexture = expected.msPerHdTexture;
}

float Tracker::getExpectedMs(const Part part) const
{
    if(part != Part::HdTextures || !hasHdTotal_)
        return expected_.at(part);
    const float perTexture =
      expected_.msPerHdTexture > 0.f ? expected_.msPerHdTexture : getDefaultDurations().msPerHdTexture;
    return perTexture * static_cast<float>(hdTotal_);
}

void Tracker::closePart(const Clock::time_point now)
{
    if(!current_)
        return;
    measured_.at(*current_) += toMs(now - partStart_);
    if(*current_ == Part::HdTextures && hdTotal_ > 0)
    {
        measured_.numHdTextures = hdTotal_;
        measured_.msPerHdTexture = measured_.at(Part::HdTextures) / static_cast<float>(hdTotal_);
    }
}

void Tracker::enter(const Part part, const Clock::time_point now)
{
    if(isFinished_ || (current_ && part < *current_))
        return;
    closePart(now);
    current_ = part;
    partStart_ = now;
    // Past the HD textures without a count there were none
    if(part > Part::HdTextures && !hasHdTotal_)
    {
        hasHdTotal_ = true;
        hdTotal_ = 0;
    }
    update();
}

void Tracker::count(const unsigned done, const unsigned total)
{
    if(isFinished_ || current_ != Part::HdTextures)
        return;
    hasHdTotal_ = true;
    hdTotal_ = total;
    hdDone_ = std::min(done, total);
    update();
}

void Tracker::finish(const Clock::time_point now)
{
    if(isFinished_)
        return;
    closePart(now);
    isFinished_ = true;
    fraction_ = 1.f;
}

void Tracker::update()
{
    float total = 0.f, done = 0.f;
    for(unsigned i = 0; i < NUM_PARTS; ++i)
    {
        const auto part = static_cast<Part>(i);
        const float expected = getExpectedMs(part);
        total += expected;
        if(!current_ || part > *current_)
            continue;
        if(part < *current_)
            done += expected;
        else if(part == Part::HdTextures && hdTotal_ > 0)
            done += expected * static_cast<float>(hdDone_) / static_cast<float>(hdTotal_);
    }
    // Nothing expected at all: each part as long as the others
    const float fraction =
      total > 0.f ? done / total : (current_ ? static_cast<float>(*current_) / static_cast<float>(NUM_PARTS) : 0.f);
    fraction_ = std::max(fraction_, std::min(fraction, 1.f));
}

Scope::Scope(Tracker& tracker, std::function<void()> redraw)
    : tracker_(tracker), redraw_(std::move(redraw)), outer_(activeScope), nextRedraw_(Clock::now() + REDRAW_INTERVAL),
      lastFraction_(tracker.getFraction())
{
    activeScope = this;
}

Scope::~Scope()
{
    activeScope = outer_;
}

void Scope::onEnter(const Part part)
{
    tracker_.enter(part, Clock::now());
    redrawIfDue();
}

void Scope::onCount(const unsigned done, const unsigned total)
{
    tracker_.count(done, total);
    redrawIfDue();
}

void Scope::redrawIfDue()
{
    if(!redraw_ || tracker_.getFraction() <= lastFraction_)
        return;
    const Clock::time_point start = Clock::now();
    if(start < nextRedraw_)
        return;
    lastFraction_ = tracker_.getFraction();
    redraw_();
    // The pause after a drawing is long enough that drawing takes at most its share of the time
    const Clock::time_point end = Clock::now();
    const auto pause =
      std::chrono::duration_cast<Clock::duration>((end - start) * (1.f - MAX_REDRAW_SHARE) / MAX_REDRAW_SHARE);
    nextRedraw_ = end + std::max<Clock::duration>(REDRAW_INTERVAL, pause);
}

void enter(const Part part)
{
    if(activeScope)
        activeScope->onEnter(part);
}

void count(const unsigned done, const unsigned total)
{
    if(activeScope)
        activeScope->onCount(done, total);
}

} // namespace graphicsMod::loadProgress
