// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/ShipWake.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <vector>

namespace graphicsMod::shipWake {

namespace {
    struct TrailPoint
    {
        PointF pos;
        double time;
    };

    struct Trail
    {
        /// Stored points, oldest first (at most POINTS_PER_SHIP - 2: the bow and the ship itself come on top)
        std::deque<TrailPoint> points;
        /// Where the ship was drawn when it last sailed, its course then (unit vector on the screen) and the time
        PointF head;
        PointF course;
        double headTime = -1.;
        double lastSeen = -1.;
    };

    struct View
    {
        bool set = false;
        PointF origin;
        PointF size;
    };

    struct State
    {
        unsigned shownPoints = 0;
        std::map<unsigned, Trail> trails;
        View view;
    };

    State& state()
    {
        static State s;
        return s;
    }

    /// Shortest difference b - a across the wrapping map
    float wrapDiff(const float d, const float period)
    {
        if(period <= 0.f)
            return d;
        return d - period * std::floor(d / period + 0.5f);
    }

    /// Whether [lo, hi] (relative to a ship) reaches into the view of half width half around d (the same, across the
    /// seam): a view (with the trail) as wide as the map always does
    bool overlaps(const float d, const float half, const float lo, const float hi, const float period)
    {
        if(period > 0.f && 2.f * half + hi - lo >= period)
            return true;
        return d + half >= lo && d - half <= hi;
    }

    /// Distance of the middle of the view from the ship of the trail (ground plane), or a negative value if the trail
    /// with its wake (VIEW_MARGIN_PX) lies outside the view
    float distanceToView(const Trail& trail, const View& view, const PointF& period, const float groundY)
    {
        if(!view.set)
            return 0.f;
        // (the trail relative to its ship on the ground plane, across the seam of the map)
        float minX = 0.f, maxX = 0.f, minY = 0.f, maxY = 0.f;
        for(const TrailPoint& pt : trail.points)
        {
            const float dx = wrapDiff(pt.pos.x - trail.head.x, period.x);
            const float dy = wrapDiff((pt.pos.y - trail.head.y) * groundY, period.y);
            minX = std::min(minX, dx);
            maxX = std::max(maxX, dx);
            minY = std::min(minY, dy);
            maxY = std::max(maxY, dy);
        }
        const float halfX = view.size.x / 2.f + VIEW_MARGIN_PX;
        const float halfY = view.size.y * groundY / 2.f + VIEW_MARGIN_PX;
        const float cx = wrapDiff(view.origin.x + view.size.x / 2.f - trail.head.x, period.x);
        const float cy = wrapDiff((view.origin.y + view.size.y / 2.f - trail.head.y) * groundY, period.y);
        if(!overlaps(cx, halfX, minX, maxX, period.x) || !overlaps(cy, halfY, minY, maxY, period.y))
            return -1.f;
        return std::sqrt(cx * cx + cy * cy);
    }
} // namespace

float bowDistance(const PointF& course)
{
    // (the screen steps of the diagonal directions have |dy| / length = 1 / sqrt(2) = 0.7071, as TR_W / 2 = TR_H)
    const float t = std::min(1.f, std::abs(course.y) / 0.7071f);
    const float diagonal = course.y < 0.f ? BOW_DIAGONAL_UP_PX : BOW_DIAGONAL_DOWN_PX;
    return BOW_PX + (diagonal - BOW_PX) * t;
}

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::water_wake).maxValue);
void setLevel(const unsigned level)
{
    reg::set(reg::Key::water_wake, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_wake));
}

void clear()
{
    state().trails.clear();
    state().shownPoints = 0;
    state().view = View();
}

void setView(const PointF& origin, const PointF& size)
{
    state().view = View{true, origin, size};
}

void observeShip(const unsigned id, const PointF& pos, const bool sailing, const PointF& course, const double now)
{
    if(static_cast<unsigned>(reg::value(reg::Key::water_wake)) == 0)
        return;
    Trail& trail = state().trails[id];
    // (the clock went back: another game or a loaded one)
    if(now < trail.lastSeen - 1.)
        trail = Trail();
    trail.lastSeen = now;
    if(!sailing)
        return;
    // (sailing on after its wake ran out: a new trail, not the old one from where it stopped)
    if(trail.headTime >= 0. && now - trail.headTime > STOP_GRACE_S + STOP_FADE_S)
        trail.points.clear();
    trail.head = pos;
    trail.course = course;
    trail.headTime = now;
    if(trail.points.empty() || now - trail.points.back().time >= TRAIL_STEP_S)
    {
        trail.points.push_back(TrailPoint{pos, now});
        while(trail.points.size() > POINTS_PER_SHIP - 2u)
            trail.points.pop_front();
    }
}

unsigned getPoints(std::array<float, 4 * MAX_POINTS>& out, const PointF& period, const float groundY, const double now)
{
    auto& trails = state().trails;
    // Forget ships out of view for long and trails that ran out
    for(auto it = trails.begin(); it != trails.end();)
    {
        if(now - it->second.lastSeen > FORGET_S || now < it->second.lastSeen - 1.
           || (it->second.headTime >= 0. && now - it->second.headTime > FORGET_S))
            it = trails.erase(it);
        else
            ++it;
    }
    // Extra age of a trail whose ship stopped or left the view: its wake runs out within STOP_FADE_S
    const auto stopAge = [now](const Trail& trail) {
        return std::max(0., now - trail.headTime - STOP_GRACE_S) * (LIFE_S / STOP_FADE_S);
    };
    struct Shown
    {
        const Trail* trail;
        float distance;
    };
    std::vector<Shown> shown;
    for(const auto& entry : trails)
    {
        if(entry.second.headTime < 0. || now - entry.second.headTime + stopAge(entry.second) >= LIFE_S)
            continue;
        const float distance = distanceToView(entry.second, state().view, period, groundY);
        if(distance >= 0.f)
            shown.push_back(Shown{&entry.second, distance});
    }
    // (the ships seen last first, then the ones nearest to the middle of the view; the id breaks ties, so the order is
    // the same in every session)
    std::stable_sort(shown.begin(), shown.end(), [](const Shown& a, const Shown& b) {
        if(a.trail->lastSeen != b.trail->lastSeen) //-V550
            return a.trail->lastSeen > b.trail->lastSeen;
        return a.distance < b.distance;
    });
    if(shown.size() > MAX_SHIPS)
        shown.resize(MAX_SHIPS);

    unsigned count = 0;
    for(const Shown& entry : shown)
    {
        const Trail* trail = entry.trail;
        // Bow, the ship, then the stored points from the newest on (not the ship again)
        std::vector<TrailPoint> pts;
        pts.push_back(TrailPoint{trail->head, trail->headTime});
        pts.push_back(TrailPoint{trail->head, trail->headTime});
        for(auto it = trail->points.rbegin(); it != trail->points.rend(); ++it)
        {
            if(it->time < trail->headTime)
                pts.push_back(*it);
        }
        const double extraAge = stopAge(*trail);
        float along = 0.f;
        PointF last, bow;
        for(unsigned i = 0; i < pts.size() && count < MAX_POINTS; i++)
        {
            PointF g(pts[i].pos.x, pts[i].pos.y * groundY);
            if(i == 0)
            {
                // (the bow: bowDistance ahead of the ship along its course on the screen, then onto the ground plane)
                const float d = bowDistance(trail->course);
                bow = PointF(trail->course.x * d, trail->course.y * d * groundY);
                g += bow;
            } else if(i == 1)
                along = std::sqrt(bow.x * bow.x + bow.y * bow.y);
            else
            {
                const float dx = wrapDiff(g.x - last.x, period.x);
                const float dy = wrapDiff(g.y - last.y, period.y);
                // (a point where the trail already is: the ship stood on the same pixel when it was stored, e.g. a
                // frame later at a high frame rate; a segment of length 0 has no direction, see MIN_SEGMENT_PX)
                if(dx * dx + dy * dy < MIN_SEGMENT_PX * MIN_SEGMENT_PX)
                    continue;
                along += std::sqrt(dx * dx + dy * dy);
            }
            last = g;
            const float age = static_cast<float>(now - pts[i].time + extraAge);
            out[4 * count] = period.x > 0.f ? math::wrapPeriod(g.x, period.x) : g.x;
            out[4 * count + 1] = period.y > 0.f ? math::wrapPeriod(g.y, period.y) : g.y;
            // (a trail continues from the previous point where this is above 0; the bow starts a trail)
            out[4 * count + 2] = i == 0 ? 0.f : std::max(along, 1e-3f);
            out[4 * count + 3] = age;
            count++;
            if(age > LIFE_S)
                break;
        }
    }
    state().shownPoints = count;
    return count;
}

unsigned getShownPoints()
{
    return state().shownPoints;
}

} // namespace graphicsMod::shipWake
