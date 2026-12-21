// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <chrono>
#include <functional>
#include <iosfwd>
#include <optional>

/// Progress of loading a game for a loading screen. The loading runs in a few long steps without a frame in between.
/// The parts of the loading tell the tracker of the loading screen where they are, and while a Scope lives the screen
/// is drawn again now and then from inside a step. Each part has the share of the bar it had in time at the last
/// loading, so the bar moves at an even pace instead of jumping over short parts and standing on long ones.
namespace graphicsMod::loadProgress {

using Clock = std::chrono::steady_clock;

/// Parts of loading a game in the order they run
enum class Part
{
    /// Archives of the map, the nations and the textures of the terrain, the caches of the sprites
    Archives,
    /// HD graphics of the loaded sprites, counted texture by texture
    HdTextures,
    /// The rest of the caches after the HD graphics (shared textures)
    Packing,
    /// The game interface with the view of the world
    World
};
constexpr unsigned NUM_PARTS = 4;

/// How long the parts of one loading took
struct Durations
{
    /// Milliseconds of each part in the order of Part
    std::array<float, NUM_PARTS> ms{};
    /// Units of work done in the part HdTextures and the milliseconds one took, from the last loading that made any HD
    /// textures: the work changes with the nations and the landscape of a map, so that part is expected to take its
    /// time per unit once the work is known. A unit is a thousand pixels of HD images, textures differ in size a lot.
    unsigned numHdUnits = 0;
    float msPerHdUnit = 0.f;

    float& at(Part part) { return ms[static_cast<unsigned>(part)]; }
    float at(Part part) const { return ms[static_cast<unsigned>(part)]; }
};

/// Durations assumed before a game was loaded once
Durations getDefaultDurations();
/// No part of loading a game takes this long when nothing holds the game up
constexpr float MAX_PART_MS = 10.f * 60.f * 1000.f;
/// The durations can be expected again: none is negative or not finite and no part took longer than MAX_PART_MS.
/// Durations of a loading that was held up (a sleeping computer, a debugger) would let the bar stand still for most of
/// the next loading.
bool isPlausible(const Durations& durations);
/// Reads durations as write() puts them, nothing if the text is not such or the durations are not plausible
std::optional<Durations> read(std::istream& in);
void write(std::ostream& out, const Durations& durations);

/// Progress of one loading
class Tracker
{
public:
    /// expected: the durations of the last loading
    Tracker(const Durations& expected, Clock::time_point start);

    /// The part begins at the time, the parts before it are done
    void enter(Part part, Clock::time_point now);
    /// Of the units of work of the part HdTextures, done of total are done
    void count(unsigned done, unsigned total);
    /// All parts are done at the time
    void finish(Clock::time_point now);

    /// Part of the whole loading that is done (0 to 1), never less than before
    float getFraction() const { return fraction_; }
    bool isFinished() const { return isFinished_; }
    /// The part running now, nothing before the first and after the last
    std::optional<Part> getPart() const { return isFinished_ ? std::nullopt : current_; }
    /// Durations of this loading up to now: the parts done and the time of the running one so far
    const Durations& getMeasured() const { return measured_; }

private:
    /// Milliseconds the part is expected to take in this loading
    float getExpectedMs(Part part) const;
    void closePart(Clock::time_point now);
    void update();

    Durations expected_;
    Durations measured_;
    std::optional<Part> current_;
    Clock::time_point partStart_;
    unsigned hdDone_ = 0, hdTotal_ = 0;
    bool hasHdTotal_ = false;
    bool isFinished_ = false;
    float fraction_ = 0.f;
};

/// While a scope lives, the reports of the loading (enter, count) go to its tracker. After a report that moved the bar
/// it calls its function to draw the screen again: at most once in each REDRAW_INTERVAL, and so rarely that drawing
/// takes at most MAX_REDRAW_SHARE of the time, reckoned with the quickest drawing so far, but at least once in
/// MAX_REDRAW_PAUSE. Single drawings may be slow (the first ones wait for the textures made before them) and would
/// hold the bar still for seconds.
class Scope
{
public:
    Scope(Tracker& tracker, std::function<void()> redraw);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

    /// A report of the loading for this scope
    void onEnter(Part part);
    void onCount(unsigned done, unsigned total);

private:
    void redrawIfDue();

    Tracker& tracker_;
    std::function<void()> redraw_;
    Scope* outer_;
    /// The next drawing is due from this time on
    Clock::time_point nextRedraw_;
    float lastFraction_;
    std::optional<Clock::duration> quickestRedraw_;
};

/// The loading screen is drawn again from inside a step at most this often, often enough for an even bar
constexpr std::chrono::milliseconds REDRAW_INTERVAL(50);
/// Part of the time of the loading that drawing the screen in between may take at most: a slow computer draws less
/// often instead of loading longer
constexpr float MAX_REDRAW_SHARE = 0.04f;
/// The loading screen is drawn again from inside a step at least this often while the bar moves
constexpr std::chrono::milliseconds MAX_REDRAW_PAUSE(500);

/// Reports of the loading to the innermost scope, nothing outside of one: the part begins now (see Tracker::enter),
/// done of total units of work of the HD textures are done (see Tracker::count)
void enter(Part part);
void count(unsigned done, unsigned total);

} // namespace graphicsMod::loadProgress
