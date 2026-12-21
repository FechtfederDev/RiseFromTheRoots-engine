// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TallGrass.h"
#include "GroundDecoration.h"
#include "Register.h"
#include "graphicsMod/core/ColorMatrix.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/core/StreamArrays.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace graphicsMod::tallGrass {
namespace reg = graphicsMod::reg;

namespace {
    constexpr math::GridHash gridHash(math::HASH_KEYS_A);

    using Vec3 = std::array<float, 3>;
    Vec3 mix(const Vec3& a, const Vec3& b, float t)
    {
        return {{a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}};
    }
    Vec3 scaled(const Vec3& a, float k) { return {{a[0] * k, a[1] * k, a[2] * k}}; }
    Vec3 normalized(const Vec3& a) noexcept
    {
        const float l = std::sqrt(math::dot(a, a));
        return l > 0.f ? scaled(a, 1.f / l) : a;
    }
    Vec3 cross(const Vec3& a, const Vec3& b)
    {
        return {{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}};
    }

    // BEGIN TALL GRASS PAINT (parsed by external tools)
    // Space of a clump: x to the right, y on the ground towards the viewer (drawn shortened by CLUMP_Y_SCALE, a little
    // more than the ground of the map), z up. The light is the sun of the frame: its shadow falls to (x, -y) * height
    // on the screen, i.e. (x, -CLUMP_Y_SCALE * y) on the ground per unit of height.
    constexpr float CLUMP_Y_SCALE = 2.f;
    const Vec3 VIEW = normalized({{0.f, 0.87f, 0.5f}});
    // Brightness: ambient, the lit side, light through a blade seen from its back (no gloss)
    constexpr float AMBIENT = 0.72f;
    constexpr float DIFFUSE = 0.5f;
    constexpr float TRANSLUCENT = 0.2f;
    // Inside the clump it is dark (gaps between the blades instead of sheen): brightness at the root, blades behind the
    // middle of the clump darker
    constexpr float OCCLUSION_ROOT = 0.6f;
    constexpr float OCCLUSION_BACK = 0.9f;
    // Shadow on the ground: opacity of the cast shadows of the blades, of the dark contact under the clump
    constexpr float SHADOW_ALPHA = 0.3f;
    constexpr float CONTACT_ALPHA = 0.22f;
    // Colors at neutral shading (as the colors of the ground decoration: matching groundDecoration::COLORS_GREENLAND,
    // a little darker, the gaps of a dense meadow)
    constexpr Vec3 BLADE_BASE = {{0.30f, 0.46f, 0.05f}};
    constexpr Vec3 BLADE_MID = {{0.46f, 0.69f, 0.09f}};
    constexpr Vec3 BLADE_TIP = {{0.66f, 0.80f, 0.22f}};
    constexpr Vec3 BLADE_BLUE = {{0.34f, 0.58f, 0.16f}};
    constexpr Vec3 BLADE_YELLOW = {{0.72f, 0.72f, 0.22f}};
    constexpr Vec3 BLADE_DEAD = {{0.62f, 0.55f, 0.34f}};
    constexpr Vec3 STALK = {{0.54f, 0.62f, 0.20f}};
    constexpr Vec3 SEED = {{0.60f, 0.53f, 0.33f}};
    constexpr Vec3 SEED_DARK = {{0.44f, 0.37f, 0.22f}};
    constexpr Vec3 LEAF = {{0.34f, 0.54f, 0.10f}};
    constexpr std::array<Vec3, 4> FLOWER = {{
      {{0.87f, 0.86f, 0.79f}}, // yarrow, white umbels
      {{0.85f, 0.73f, 0.22f}}, // buttercup
      {{0.60f, 0.42f, 0.60f}}, // clover, purple
      {{0.47f, 0.49f, 0.74f}}, // speedwell, blue violet
    }};
    // Tussocks: height of the longest blades in world pixels (at clump scale 1), number of blades, spread of the
    // roots, stalks with seed heads
    struct TussockShape
    {
        float height;
        unsigned blades;
        float spread;
        unsigned stalks;
    };
    constexpr std::array<TussockShape, 8> TUSSOCKS = {{
      {12.0f, 60, 2.2f, 0},
      {13.0f, 68, 2.5f, 0},
      {14.5f, 78, 2.8f, 0},
      {15.5f, 70, 2.4f, 0},
      {12.5f, 54, 2.0f, 0},
      {13.5f, 64, 2.6f, 2},
      {16.0f, 76, 2.9f, 0},
      {14.0f, 58, 2.3f, 1},
    }};
    // END TALL GRASS PAINT

    // BEGIN TALL GRASS WASTELAND PAINT (parsed by external tools)
    // Tussocks of dry bunch grass on volcanic land (profile Wasteland): straw yellow blades over a greyish ochre
    // base, some weathered grey, some ochre, a few with a trace of grey green at the root; lighter than the dark ash
    // they stand on (contrast without green). Looser and more arching than the meadow tussocks: fewer, finer blades
    // falling over as a fountain
    constexpr Vec3 WASTE_BASE = {{0.40f, 0.36f, 0.25f}};
    constexpr Vec3 WASTE_MID = {{0.74f, 0.64f, 0.41f}};
    constexpr Vec3 WASTE_TIP = {{0.88f, 0.80f, 0.60f}};
    constexpr Vec3 WASTE_GREY = {{0.60f, 0.57f, 0.47f}};
    constexpr Vec3 WASTE_OCHRE = {{0.76f, 0.56f, 0.31f}};
    constexpr Vec3 WASTE_GREEN = {{0.47f, 0.49f, 0.33f}};
    constexpr Vec3 WASTE_DEAD = {{0.42f, 0.36f, 0.27f}};
    constexpr Vec3 WASTE_STALK = {{0.78f, 0.70f, 0.50f}};
    constexpr Vec3 WASTE_SEED = {{0.86f, 0.78f, 0.58f}};
    constexpr Vec3 WASTE_SEED_DARK = {{0.62f, 0.52f, 0.35f}};
    // Tone the dry share of a clump turns to (the same luminance): ochre
    constexpr Vec3 WASTE_DRY_TONE = {{0.80f, 0.58f, 0.32f}};
    // Height, blades, spread of the roots, stalks with seed heads (the last WASTELAND_STALK_VARIANTS have stalks)
    constexpr std::array<TussockShape, NUM_VARIANTS> WASTE_TUSSOCKS = {{
      {12.0f, 46, 2.0f, 0},
      {13.0f, 52, 2.3f, 0},
      {14.0f, 58, 2.5f, 0},
      {12.5f, 40, 1.8f, 0},
      {13.5f, 50, 2.4f, 0},
      {14.5f, 56, 2.6f, 0},
      {11.5f, 38, 1.9f, 0},
      {13.0f, 44, 2.2f, 0},
      {14.0f, 50, 2.3f, 0},
      {12.0f, 42, 2.1f, 0},
      {13.5f, 54, 2.5f, 0},
      {12.5f, 48, 2.2f, 0},
      {12.5f, 40, 2.0f, 3},
      {13.5f, 46, 2.2f, 4},
      {12.0f, 38, 1.9f, 3},
      {14.0f, 44, 2.3f, 5},
    }};
    // Blades: width, droop towards the tip (more than on the meadow: arching over as a fountain), lean outwards
    constexpr std::array<float, 2> WASTE_WIDTH = {{0.32f, 0.5f}};
    constexpr std::array<float, 2> WASTE_DROOP = {{0.5f, 1.7f}};
    constexpr float WASTE_LEAN = 0.65f;
    // Room of a blade in the cell around the root (world pixels): to the left, to the right, up
    constexpr std::array<float, 3> WASTE_ROOM = {{5.4f, 10.5f, 16.5f}};
    // END TALL GRASS WASTELAND PAINT

    /// Dry share of a tussock of the wasteland at most (towards WASTE_DRY_TONE)
    constexpr float WASTELAND_DRY = 0.6f;
    /// Brightness of the tussocks of the wasteland and of the tint of their patches (dry straw stands out light on the
    /// dark ash; at 1 they come out as dark as the ground)
    constexpr float WASTELAND_BRIGHT = 1.25f;

    /// Tone the dry share of a clump turns to, divided by its luminance (the same luminance as the clump): straw of
    /// the ground decoration on the meadow, ochre in the wasteland
    Vec3 getDryTone(Profile profile)
    {
        const Vec3 dry = profile == Profile::Wasteland ? WASTE_DRY_TONE : groundDecoration::COLORS_GREENLAND.dry;
        const float l = 0.299f * dry[0] + 0.587f * dry[1] + 0.114f * dry[2];
        return {{dry[0] / l, dry[1] / l, dry[2] / l}};
    }

    constexpr unsigned SS = 4;               // samples per texel and axis
    constexpr unsigned N = CELL_TEXELS * SS; // samples per cell and axis
    constexpr float SAMPLES_PER_PX = TEXELS_PER_PX * static_cast<float>(SS);

    /// A stroke: points (cell, world pixels), half widths, colors; heights above the ground (for its shadow) and the
    /// depth (towards the viewer: drawn later)
    struct Stroke
    {
        std::vector<std::array<float, 2>> pts;
        std::vector<float> halfWidth;
        std::vector<Vec3> color;
        std::vector<float> height;
        float depth = 0.f;
        bool castsShadow = true;
    };

    struct Painter
    {
        unsigned variant;
        std::vector<std::array<float, 4>> color = std::vector<std::array<float, 4>>(N * N, {{0.f, 0.f, 0.f, 0.f}});
        std::vector<float> shadow = std::vector<float>(N * N, 0.f);
        std::vector<Stroke> strokes;
        unsigned salt = 0;
        bool wasteland = false;

        float r() { return gridHash.unit(variant, salt++, 77u); }
        float r(float a, float b) { return a + (b - a) * r(); }

        /// Coverage of a stroke at the samples (from the signed distance to the outline of each segment, in world
        /// pixels; the caller keeps the largest per sample), with the segment and the parameter along it
        template<class T_Put>
        static void rasterize(const Stroke& s, const std::vector<std::array<float, 2>>& pts, const T_Put& put)
        {
            const unsigned segments = pts.size() == 1 ? 1u : static_cast<unsigned>(pts.size() - 1);
            for(unsigned i = 0; i < segments; i++)
            {
                const auto& a = pts[i];
                const auto& b = pts.size() == 1 ? pts[i] : pts[i + 1];
                const float wa = s.halfWidth[i], wb = pts.size() == 1 ? wa : s.halfWidth[i + 1];
                const float pad = std::max(wa, wb) + 1.f / SAMPLES_PER_PX;
                const int sx0 =
                  std::max(0, static_cast<int>(std::floor((std::min(a[0], b[0]) - pad) * SAMPLES_PER_PX)));
                const int sx1 = std::min(static_cast<int>(N) - 1,
                                         static_cast<int>(std::ceil((std::max(a[0], b[0]) + pad) * SAMPLES_PER_PX)));
                const int sy0 =
                  std::max(0, static_cast<int>(std::floor((std::min(a[1], b[1]) - pad) * SAMPLES_PER_PX)));
                const int sy1 = std::min(static_cast<int>(N) - 1,
                                         static_cast<int>(std::ceil((std::max(a[1], b[1]) + pad) * SAMPLES_PER_PX)));
                const float bx = b[0] - a[0], by = b[1] - a[1];
                const float len2 = bx * bx + by * by;
                for(int sy = sy0; sy <= sy1; sy++)
                {
                    for(int sx = sx0; sx <= sx1; sx++)
                    {
                        const float px = (static_cast<float>(sx) + 0.5f) / SAMPLES_PER_PX;
                        const float py = (static_cast<float>(sy) + 0.5f) / SAMPLES_PER_PX;
                        const float t =
                          len2 > 1e-8f ? std::clamp(((px - a[0]) * bx + (py - a[1]) * by) / len2, 0.f, 1.f) : 0.f;
                        const float dx = px - a[0] - bx * t, dy = py - a[1] - by * t;
                        const float d = std::sqrt(dx * dx + dy * dy) - (wa + (wb - wa) * t);
                        const float cov = std::clamp(0.5f - d * SAMPLES_PER_PX, 0.f, 1.f);
                        if(cov > 0.f)
                            put(static_cast<unsigned>(sy) * N + static_cast<unsigned>(sx), cov, i, t);
                    }
                }
            }
        }

        void paint()
        {
            std::stable_sort(strokes.begin(), strokes.end(),
                             [](const Stroke& a, const Stroke& b) { return a.depth < b.depth; });
            // Shadows first: each point of a stroke falls to its foot plus (x, -y) * height of the sun on the screen
            const graphicsMod::frame::Sun sun = graphicsMod::frame::getSun();
            for(const Stroke& s : strokes)
            {
                if(!s.castsShadow)
                    continue;
                std::vector<std::array<float, 2>> pts(s.pts.size());
                for(unsigned i = 0; i < pts.size(); i++)
                {
                    const float h = s.height[i];
                    pts[i] = {{s.pts[i][0] + sun.x * h, s.pts[i][1] + h - sun.y * h}};
                }
                rasterize(s, pts,
                          [&](unsigned idx, float cov, unsigned, float) { shadow[idx] = std::max(shadow[idx], cov); });
            }
            // Strokes back to front, each first into its own coverage (the segments overlap at the joints), then over
            std::vector<float> cov(N * N, 0.f);
            std::vector<Vec3> col(N * N);
            std::vector<unsigned> touched;
            for(const Stroke& s : strokes)
            {
                touched.clear();
                rasterize(s, s.pts, [&](unsigned idx, float c, unsigned seg, float t) {
                    if(cov[idx] == 0.f)
                        touched.push_back(idx);
                    if(c > cov[idx])
                    {
                        cov[idx] = c;
                        const unsigned next = std::min(seg + 1, static_cast<unsigned>(s.color.size() - 1));
                        col[idx] = mix(s.color[seg], s.color[next], t);
                    }
                });
                for(const unsigned idx : touched)
                {
                    auto& dst = color[idx];
                    const float a = cov[idx];
                    for(unsigned k = 0; k < 3; k++)
                        dst[k] = col[idx][k] * a + dst[k] * (1.f - a);
                    dst[3] = a + dst[3] * (1.f - a);
                    cov[idx] = 0.f;
                }
            }
        }

        /// Color of a point of a blade by its facing (two sided, the side the viewer sees), its height in the clump
        /// and whether it stands behind the middle
        static Vec3 shade(const Vec3& albedo, const Vec3& normal, float heightShare, bool behind)
        {
            Vec3 n = normal;
            if(math::dot(n, VIEW) < 0.f)
                n = scaled(n, -1.f);
            const float nl = math::dot(n, graphicsMod::frame::getSunLight(CLUMP_Y_SCALE));
            const float lit = AMBIENT + DIFFUSE * std::max(nl, 0.f) + TRANSLUCENT * std::max(-nl, 0.f);
            const float occ = (OCCLUSION_ROOT + (1.f - OCCLUSION_ROOT) * math::smoothstep(0.f, 0.75f, heightShare))
                              * (behind ? OCCLUSION_BACK : 1.f);
            // (clamped: the atlas is premultiplied, a color never exceeds its coverage)
            Vec3 c = scaled(albedo, lit * occ);
            for(float& k : c)
                k = std::min(k, 1.f);
            return c;
        }

        /// A blade from its root (on the ground, relative to the root of the clump) in the direction azimuth, leaning
        /// tilt from the vertical at the root and bending further over by droop towards the tip
        static float taper(float t) { return 1.f - 0.85f * t; }
        template<class T_Albedo, class T_Width = float (*)(float)>
        void blade(float gx, float gy, float azimuth, float tilt, float droop, float length, float width,
                   const T_Albedo& albedo, float clumpHeight, unsigned segments = 10, const T_Width& widthAt = taper)
        {
            Stroke s;
            const Vec3 side = {{-std::sin(azimuth), std::cos(azimuth), 0.f}};
            Vec3 p = {{gx, gy, 0.f}};
            const float ds = length / static_cast<float>(segments);
            for(unsigned i = 0; i <= segments; i++)
            {
                const float t = static_cast<float>(i) / static_cast<float>(segments);
                const float a = tilt + droop * t * t;
                const Vec3 dir = {{std::cos(azimuth) * std::sin(a), std::sin(azimuth) * std::sin(a), std::cos(a)}};
                const Vec3 normal = normalized(cross(dir, side));
                s.pts.push_back({{ROOT_PX[0] + p[0], ROOT_PX[1] + (p[1] / CLUMP_Y_SCALE) - p[2]}});
                s.height.push_back(std::max(p[2], 0.f));
                s.halfWidth.push_back(0.5f * width * widthAt(t));
                s.color.push_back(shade(albedo(t), normal, p[2] / std::max(clumpHeight, 1.f), gy < -0.2f));
                if(i < segments)
                    for(unsigned k = 0; k < 3; k++)
                        p[k] += dir[k] * ds;
            }
            s.depth = gy + 0.3f * p[1];
            strokes.push_back(std::move(s));
        }

        /// A small round thing (a flower, a grain of a seed head) at a point of the clump
        void dot3(const Vec3& p, float radius, const Vec3& albedo, float clumpHeight, float depthBias)
        {
            Stroke s;
            // (small things high up: their shadows on the ground looked like floating blobs, so none)
            s.castsShadow = false;
            s.pts.push_back({{ROOT_PX[0] + p[0], ROOT_PX[1] + (p[1] / CLUMP_Y_SCALE) - p[2]}});
            s.height.push_back(std::max(p[2], 0.f));
            s.halfWidth.push_back(radius);
            const Vec3 up = {{-0.2f, 0.3f, 1.f}};
            s.color.push_back(shade(albedo, normalized(up), p[2] / std::max(clumpHeight, 1.f), false));
            s.depth = p[1] + depthBias;
            strokes.push_back(std::move(s));
        }

        /// Albedo of a grass blade along it: dark base, the green middle, a lighter tip; some bluer, some yellower,
        /// a few dead
        auto grassColor()
        {
            const float hue = r();
            const float tone = r(0.88f, 1.1f);
            const bool dead = r() < 0.08f;
            const float tipYellow = r(0.f, 0.55f);
            return [=](float t) {
                Vec3 c = t < 0.5f ? mix(BLADE_BASE, BLADE_MID, t * 2.f) : mix(BLADE_MID, BLADE_TIP, (t - 0.5f) * 2.f);
                if(hue < 0.25f)
                    c = mix(c, BLADE_BLUE, 0.45f);
                else if(hue > 0.8f)
                    c = mix(c, BLADE_YELLOW, 0.35f + 0.4f * t);
                c = mix(c, BLADE_YELLOW, tipYellow * math::smoothstep(0.6f, 1.f, t));
                if(dead)
                    c = mix(BLADE_BASE, BLADE_DEAD, math::smoothstep(0.f, 0.3f, t));
                return scaled(c, tone);
            };
        }

        /// Albedo of a blade of the dry bunch grass of the wasteland: greyish ochre base, straw, a pale tip; some
        /// weathered grey, some ochre, a few with grey green at the root, a few dead and dark
        auto wastelandColor()
        {
            const float hue = r();
            const float tone = r(0.86f, 1.08f);
            const bool dead = r() < 0.1f;
            const float green = r() < 0.25f ? r(0.3f, 0.7f) : 0.f;
            return [=](float t) {
                Vec3 c =
                  t < 0.45f ? mix(WASTE_BASE, WASTE_MID, t / 0.45f) : mix(WASTE_MID, WASTE_TIP, (t - 0.45f) / 0.55f);
                if(hue < 0.3f)
                    c = mix(c, WASTE_GREY, 0.5f);
                else if(hue > 0.75f)
                    c = mix(c, WASTE_OCHRE, 0.3f + 0.4f * t);
                c = mix(c, WASTE_GREEN, green * (1.f - math::smoothstep(0.f, 0.45f, t)));
                if(dead)
                    c = mix(WASTE_BASE, WASTE_DEAD, math::smoothstep(0.f, 0.3f, t));
                return scaled(c, tone);
            };
        }

        /// A tussock of the dry bunch grass of the wasteland: fewer and finer blades than on the meadow, the long
        /// ones arching over as a fountain, each kept inside the room of the cell (shorter where it would leave it)
        void wastelandTussock(const TussockShape& shape)
        {
            for(unsigned b = 0; b < shape.blades; b++)
            {
                const float ang = r(0.f, 2.f * math::PI);
                const float rad = shape.spread * std::sqrt(r());
                const float gx = std::cos(ang) * rad, gy = std::sin(ang) * rad * 0.8f;
                const float out = rad / std::max(shape.spread, 0.1f);
                const float azimuth = ang + r(-0.6f, 0.6f);
                float length = shape.height * r(0.5f, 1.f) * (1.05f - 0.2f * out);
                const float tilt = r(0.05f, 0.3f) + WASTE_LEAN * out;
                const float droop =
                  r(WASTE_DROOP[0], WASTE_DROOP[1]) * math::smoothstep(0.3f, 1.f, length / shape.height);
                // (the reach of the blade per unit of length on the screen, as blade() bends it: to the left, to the
                // right and up; the screen y of a point is its depth / CLUMP_Y_SCALE - its height)
                constexpr unsigned SEGMENTS = 10;
                float x = 0.f, y = 0.f, left = 0.f, right = 0.f, up = 0.f;
                for(unsigned i = 0; i < SEGMENTS; i++)
                {
                    const float t = static_cast<float>(i) / static_cast<float>(SEGMENTS);
                    const float a = tilt + droop * t * t;
                    x += std::cos(azimuth) * std::sin(a) / static_cast<float>(SEGMENTS);
                    y +=
                      (std::cos(a) - (std::sin(azimuth) * std::sin(a) / CLUMP_Y_SCALE)) / static_cast<float>(SEGMENTS);
                    left = std::max(left, -x);
                    right = std::max(right, x);
                    up = std::max(up, y);
                }
                if(left > 0.f)
                    length = std::min(length, (WASTE_ROOM[0] + gx) / left);
                if(right > 0.f)
                    length = std::min(length, (WASTE_ROOM[1] - gx) / right);
                if(up > 0.f)
                    length = std::min(length, WASTE_ROOM[2] / up);
                if(length < 1.f)
                    continue;
                blade(gx, gy, azimuth, tilt, droop, length, r(WASTE_WIDTH[0], WASTE_WIDTH[1]), wastelandColor(),
                      shape.height);
            }
            for(unsigned k = 0; k < shape.stalks; k++)
                seedStalk(std::min(shape.height * r(1.0f, 1.2f), WASTE_ROOM[2]), r(-0.6f, 0.6f), r(-0.4f, 0.4f),
                          shape.height);
        }

        void tussock(const TussockShape& shape)
        {
            for(unsigned b = 0; b < shape.blades; b++)
            {
                // (roots in a small ellipse, the blades lean outwards: the outer ones further, the long ones arch)
                const float ang = r(0.f, 2.f * math::PI);
                const float rad = shape.spread * std::sqrt(r());
                const float gx = std::cos(ang) * rad, gy = std::sin(ang) * rad * 0.8f;
                const float out = rad / std::max(shape.spread, 0.1f);
                const float azimuth = ang + r(-0.7f, 0.7f);
                const float length = shape.height * r(0.55f, 1.f) * (1.05f - 0.25f * out);
                const float tilt = r(0.04f, 0.3f) + 0.5f * out;
                const float droop = r(0.15f, 1.25f) * math::smoothstep(0.35f, 1.f, length / shape.height);
                blade(gx, gy, azimuth, tilt, droop, length, r(0.38f, 0.6f), grassColor(), shape.height);
            }
            for(unsigned k = 0; k < shape.stalks; k++)
                seedStalk(shape.height * r(1.05f, 1.2f), r(-0.6f, 0.6f), r(-0.4f, 0.4f), shape.height);
        }

        /// A tall stalk with a seed head on its upper part (grains alternating to both sides)
        void seedStalk(float length, float gx, float gy, float clumpHeight)
        {
            const float azimuth = r(0.f, 2.f * math::PI);
            const float tilt = r(0.03f, 0.22f), droop = r(0.1f, 0.35f);
            blade(
              gx, gy, azimuth, tilt, droop, length, 0.17f,
              [stalk = wasteland ? WASTE_STALK : STALK](float) { return stalk; }, clumpHeight, 10,
              [](float) { return 1.f; });
            // (thin: their shadows on the ground looked like floating blobs, so none)
            strokes.back().castsShadow = false;
            const Stroke stalk = strokes.back();
            const unsigned grains = 10 + static_cast<unsigned>(r() * 5.f);
            for(unsigned g = 0; g < grains; g++)
            {
                const float t = 1.f - 0.26f * static_cast<float>(g) / static_cast<float>(grains);
                const float fi = t * 10.f;
                const unsigned i = std::min(9u, static_cast<unsigned>(fi));
                const float f = fi - static_cast<float>(i);
                const auto& a = stalk.pts[i];
                const auto& b = stalk.pts[i + 1];
                const float side = (g % 2 == 0 ? 1.f : -1.f) * r(0.2f, 0.42f);
                const float x = a[0] + (b[0] - a[0]) * f + side - ROOT_PX[0];
                const float zy = a[1] + (b[1] - a[1]) * f;
                const float h = stalk.height[i] + (stalk.height[i + 1] - stalk.height[i]) * f;
                // (back to the space of the clump: the screen y is root + y / CLUMP_Y_SCALE - z)
                const float y = CLUMP_Y_SCALE * (zy - ROOT_PX[1] + h);
                dot3({{x, y, h}}, r(0.2f, 0.28f),
                     wasteland ? mix(WASTE_SEED_DARK, WASTE_SEED, r()) : mix(SEED_DARK, SEED, r()), clumpHeight, 0.05f);
            }
        }

        void seedGrass()
        {
            const float height = r(12.f, 15.f);
            TussockShape leaves = {height * 0.7f, 24 + static_cast<unsigned>(r() * 10.f), r(1.3f, 1.8f), 0};
            tussock(leaves);
            const unsigned stalks = 3 + static_cast<unsigned>(r() * 3.f);
            for(unsigned k = 0; k < stalks; k++)
                seedStalk(height * r(0.95f, 1.15f), r(-0.9f, 0.9f), r(-0.6f, 0.6f), height);
        }

        void herb(unsigned kind)
        {
            const float height = r(8.f, 10.5f);
            // A few grass blades around it, then the rosette of broad leaves
            TussockShape grass = {height * 0.9f, 8 + static_cast<unsigned>(r() * 5.f), 1.6f, 0};
            tussock(grass);
            const unsigned leaves = 6 + static_cast<unsigned>(r() * 4.f);
            for(unsigned k = 0; k < leaves; k++)
            {
                const float az = (static_cast<float>(k) + r(-0.3f, 0.3f)) * 2.f * math::PI / static_cast<float>(leaves);
                const float tone = r(0.9f, 1.1f);
                blade(
                  r(-0.3f, 0.3f), r(-0.3f, 0.3f), az, r(0.9f, 1.25f), r(0.1f, 0.4f), r(2.4f, 4.0f), r(0.8f, 1.1f),
                  [tone](float t) { return scaled(mix(LEAF, BLADE_MID, 0.4f * t), tone); }, height, 6,
                  [](float t) { return std::pow(std::sin(math::PI * std::min(0.97f, 0.12f + t)), 0.6f); });
            }
            const unsigned stems = 2 + static_cast<unsigned>(r() * 3.f);
            for(unsigned k = 0; k < stems; k++)
            {
                const float az = r(0.f, 2.f * math::PI), tilt = r(0.08f, 0.4f), len = height * r(0.7f, 1.f);
                blade(
                  r(-0.5f, 0.5f), r(-0.4f, 0.4f), az, tilt, r(0.f, 0.25f), len, 0.16f, [](float) { return STALK; },
                  height, 8, [](float) { return 1.f; });
                const Stroke stem = strokes.back();
                const auto& tip = stem.pts.back();
                const float h = stem.height.back();
                const Vec3 p = {{tip[0] - ROOT_PX[0], CLUMP_Y_SCALE * (tip[1] - ROOT_PX[1] + h), h}};
                const unsigned flower = kind == 3 ? (k % 2 == 0 ? 0u : 3u) : kind;
                const Vec3 c = scaled(FLOWER[flower], r(0.92f, 1.04f));
                if(flower == 0)
                {
                    // (yarrow: a flat umbel of tiny white flowers)
                    for(unsigned u = 0; u < 7; u++)
                    {
                        const float ua = static_cast<float>(u) * 2.4f;
                        const float ur = u == 0 ? 0.f : r(0.35f, 0.75f);
                        dot3({{p[0] + std::cos(ua) * ur, p[1] + std::sin(ua) * ur, p[2] + r(-0.1f, 0.15f)}}, 0.28f, c,
                             height, 0.1f);
                    }
                } else if(flower == 2)
                {
                    // (clover: a round head of small florets, darker at the bottom)
                    dot3(p, 0.62f, scaled(c, 0.82f), height, 0.1f);
                    dot3({{p[0] - 0.1f, p[1], p[2] + 0.15f}}, 0.45f, c, height, 0.12f);
                } else
                {
                    // (buttercup, speedwell: a small open flower with a darker middle)
                    dot3(p, r(0.48f, 0.62f), c, height, 0.1f);
                    dot3({{p[0] + 0.05f, p[1], p[2]}}, 0.16f, scaled(c, 0.6f), height, 0.12f);
                }
            }
        }
    };

    /// Paints one cell of the atlas into rgba (CELL_TEXELS^2, premultiplied, 0..1)
    std::vector<std::array<float, 4>> paintCell(unsigned variant, Profile profile)
    {
        Painter p;
        p.variant = variant;
        if(profile == Profile::Wasteland)
        {
            // (other random numbers than the meadow)
            p.variant = variant + NUM_VARIANTS;
            p.wasteland = true;
            p.wastelandTussock(WASTE_TUSSOCKS[variant % WASTE_TUSSOCKS.size()]);
        } else
        {
            switch(getVariantKind(variant))
            {
                case Kind::Tussock: p.tussock(TUSSOCKS[variant % TUSSOCKS.size()]); break;
                case Kind::Seed: p.seedGrass(); break;
                case Kind::Herb: p.herb(variant % 4u); break;
            }
        }
        // The dark contact under the clump (in the shadow layer)
        for(unsigned sy = 0; sy < N; sy++)
        {
            for(unsigned sx = 0; sx < N; sx++)
            {
                const float px = (static_cast<float>(sx) + 0.5f) / SAMPLES_PER_PX - ROOT_PX[0] - 0.4f;
                const float py = (static_cast<float>(sy) + 0.5f) / SAMPLES_PER_PX - ROOT_PX[1] + 0.1f;
                const float e = std::sqrt((px * px) / (2.6f * 2.6f) + (py * py) / (0.9f * 0.9f));
                float& s = p.shadow[sy * N + sx];
                s = std::max(s, (CONTACT_ALPHA / SHADOW_ALPHA) * (1.f - math::smoothstep(0.3f, 1.f, e)));
            }
        }
        p.paint();
        // Down to texels: the mean of the samples (premultiplied), the shadow a little softer (3 x 3 texels)
        std::vector<std::array<float, 4>> out(CELL_TEXELS * CELL_TEXELS, {{0.f, 0.f, 0.f, 0.f}});
        std::vector<float> sh(CELL_TEXELS * CELL_TEXELS, 0.f);
        for(unsigned ty = 0; ty < CELL_TEXELS; ty++)
        {
            for(unsigned tx = 0; tx < CELL_TEXELS; tx++)
            {
                std::array<float, 4> sum{};
                float s = 0.f;
                for(unsigned j = 0; j < SS; j++)
                {
                    for(unsigned i = 0; i < SS; i++)
                    {
                        const unsigned idx = (ty * SS + j) * N + tx * SS + i;
                        for(unsigned k = 0; k < 4; k++)
                            sum[k] += p.color[idx][k];
                        s += p.shadow[idx];
                    }
                }
                for(unsigned k = 0; k < 4; k++)
                    out[ty * CELL_TEXELS + tx][k] = sum[k] / static_cast<float>(SS * SS);
                sh[ty * CELL_TEXELS + tx] = s / static_cast<float>(SS * SS);
            }
        }
        for(unsigned ty = 0; ty < CELL_TEXELS; ty++)
        {
            for(unsigned tx = 0; tx < CELL_TEXELS; tx++)
            {
                float s = 0.f;
                for(int j = -1; j <= 1; j++)
                    for(int i = -1; i <= 1; i++)
                    {
                        const int x = std::clamp(static_cast<int>(tx) + i, 0, static_cast<int>(CELL_TEXELS) - 1);
                        const int y = std::clamp(static_cast<int>(ty) + j, 0, static_cast<int>(CELL_TEXELS) - 1);
                        s += sh[static_cast<unsigned>(y) * CELL_TEXELS + static_cast<unsigned>(x)];
                    }
                const float shadowA = SHADOW_ALPHA * std::min(1.f, s / 9.f);
                // (fades out at the border of the cell: nothing bleeds into the neighbours, also not in the mipmaps)
                const float edge = std::min(std::min(static_cast<float>(tx), static_cast<float>(CELL_TEXELS - 1 - tx)),
                                            std::min(static_cast<float>(ty), static_cast<float>(CELL_TEXELS - 1 - ty)));
                const float keep = math::smoothstep(0.5f, 4.f, edge);
                auto& o = out[ty * CELL_TEXELS + tx];
                o[3] = o[3] + (1.f - o[3]) * shadowA;
                for(unsigned k = 0; k < 4; k++)
                    o[k] *= keep;
            }
        }
        return out;
    }

    struct State
    {
        std::string error;
        gl::Program program;
        GLint shadeScale = -1, atlasUnit = -1, dryTone = -1, tone = -1;
        /// The tint of the patches (far out the clumps fade into it)
        gl::Program tintProgram;
        GLint tintShadeScale = -1, tintColor = -1, tintShare = -1;
        gl::Texture texture;
        /// The atlas of the tussocks of the wasteland (made on first use)
        gl::Texture wastelandTexture;
        std::vector<unsigned> indices;
        unsigned clumps = 0;
        double cpuMs = 0.;
        float scale = 0.f;
        std::array<unsigned, MAX_STAGE + 1> mapClumps{};
    };
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }
    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.program.reset();
        s.tintProgram.reset();
        s.texture.reset();
        s.wastelandTexture.reset();
    }

    const graphicsMod::glsl::Source VERTEX_SHADER("terrain/TallGrass.vert.glsl");

    // The atlas holds the clump in its colors at neutral shading (premultiplied); the clump takes the shading of the
    // terrain at its root, its brightness, and turns towards straw by its dry share (the same luminance). Its shadow
    // (black in the atlas) darkens the ground. Premultiplied out as the grass (GL_ONE, GL_SRC_ALPHA).
    const graphicsMod::glsl::Source FRAGMENT_SHADER("terrain/TallGrass.frag.glsl");

    // The tint of the patches: the mean color of the clumps (uTintColor, neutral shading) in the shading of the terrain
    // (vColor.r), with the coverage of the clumps (texture coordinate 0) times the share of the level of detail
    // (uShare), faded near what the game shows as the clumps (vColor.g: free share of the corners, getFreeFade with
    // FREE_LOW/HIGH).
    // Premultiplied out as the clumps.
    const graphicsMod::glsl::Source TINT_FRAGMENT_SHADER("terrain/TallGrass.tint.frag.glsl");

    gl::Program link(const char* fragmentSource, const char* name)
    {
        return graphicsMod::glProgram::build(VERTEX_SHADER, fragmentSource, "tall grass shader (vertex)",
                                             std::string("tall grass shader (") + name + ")",
                                             std::string("tall grass shader (link ") + name + ")");
    }

    /// Texture of an atlas with all its mip levels (painted on the CPU)
    gl::Texture upload(const Atlas& atlas)
    {
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        gl::Texture texture;
        texture.create();
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(atlas.levels.size() - 1));
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        unsigned w = ATLAS_WIDTH, h = ATLAS_HEIGHT;
        for(unsigned level = 0; level < atlas.levels.size(); level++)
        {
            glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(level), GL_RGBA8, static_cast<GLsizei>(w),
                         static_cast<GLsizei>(h), 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.levels[level].data());
            w = std::max(1u, w / 2);
            h = std::max(1u, h / 2);
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        return texture;
    }

    bool prepare();
    /// The same and the atlas of a profile; false if the driver lacks something
    bool prepare(Profile profile)
    {
        if(!prepare())
            return false;
        State& s = state();
        if(profile == Profile::Wasteland && !s.wastelandTexture.isValid())
            s.wastelandTexture = upload(getAtlas(Profile::Wasteland));
        return true;
    }

    /// Programs and atlas texture for the current GL context, created on first use. false if the driver lacks something
    bool prepare()
    {
        State& s = state();
        if(s.program.isValid() && s.tintProgram.isValid() && s.texture.isValid())
            return true;
        if(reg::isFailed(reg::Key::deco_grass))
            return false;
        try
        {
            graphicsMod::fallback::require(glCreateShader && glUseProgram && glClientActiveTexture
                                             && glBlendFuncSeparate && glActiveTexture,
                                           "OpenGL shaders (2.0) are not available");
            s.program = link(FRAGMENT_SHADER, "fragment");
            const GLuint program = s.program.get();
            s.tintProgram = link(TINT_FRAGMENT_SHADER, "tint");
            s.tintShadeScale = glGetUniformLocation(s.tintProgram.get(), "uShadeScale");
            s.tintColor = glGetUniformLocation(s.tintProgram.get(), "uTintColor");
            s.tintShare = glGetUniformLocation(s.tintProgram.get(), "uShare");
            s.shadeScale = glGetUniformLocation(program, "uShadeScale");
            s.atlasUnit = glGetUniformLocation(program, "uAtlas");
            s.dryTone = glGetUniformLocation(program, "uDryTone");
            s.tone = glGetUniformLocation(program, "uTone");
            // The atlas with all its mip levels (painted on the CPU)
            s.texture = upload(getAtlas());
            LOG.write("Tall grass shader ready\n");
        } catch(const std::exception& e)
        {
            releaseGl(true);
            // (one program for the grass of both landscapes)
            reg::fail(reg::Key::deco_grass, e.what());
            reg::fail(reg::Key::deco_wasteland_grass, e.what());
            s.error = e.what();
            LOG.write("Tall grass shader is not available, drawing no tall grass: %1%\n") % s.error;
            return false;
        }
        return true;
    }
} // namespace

static_assert(static_cast<int>(MAX_STAGE) == reg::entry(reg::Key::deco_grass).maxValue);
static_assert(static_cast<int>(DEFAULT_STAGE) == reg::entry(reg::Key::deco_grass).defaultValue);
void setStage(unsigned stage)
{
    reg::set(reg::Key::deco_grass, static_cast<int>(std::min(stage, MAX_STAGE)));
}

unsigned getStage()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_grass));
}

float getStageFactor(unsigned stage)
{
    static constexpr std::array<float, MAX_STAGE + 1> FACTOR = {{0.f, 0.35f, 0.65f, 1.f}};
    return FACTOR[std::min(stage, MAX_STAGE)];
}

bool isShown(const graphicsMod::frame::FrameContext& context)
{
    return getStage() > 0 && !reg::isFailed(reg::Key::deco_grass) && groundDecoration::isShown(context)
           && groundDecoration::isLandscapeEnabled(groundDecoration::Landscape::Greenland);
}

bool isShown(const graphicsMod::frame::FrameContext& context, Profile profile)
{
    if(profile == Profile::Meadow)
        return isShown(context);
    return wastelandGrass::getStage() > 0 && !reg::isFailed(reg::Key::deco_wasteland_grass)
           && groundDecoration::isShown(context)
           && groundDecoration::isLandscapeEnabled(groundDecoration::Landscape::Wasteland);
}

unsigned getStage(Profile profile)
{
    return profile == Profile::Wasteland ? wastelandGrass::getStage() : getStage();
}

float getClumpFade(float scale)
{
    // (far out a clump is a few pixels and there are tens of thousands of them on the screen: the tint shows the same)
    return math::smoothstep(LOD_LOW, LOD_HIGH, scale);
}

float getTintShare(float scale)
{
    return TINT_BASE + (TINT_FAR - TINT_BASE) * (1.f - getClumpFade(scale));
}

float getMeadowShare(bool greenland, unsigned s2Id)
{
    if(!greenland)
        return 0.f;
    switch(s2Id)
    {
        case 0x08:
        case 0x09:
        case 0x0A:
        case 0x0F: return 1.f;
        default: return 0.f;
    }
}

NodeGrass getNodeGrass(float grass, float flowers, const std::array<float, 4>& field)
{
    return getNodeGrass(grass, flowers, field, field[0]);
}

NodeGrass getNodeGrass(float grass, float flowers, const std::array<float, 4>& field, float patch)
{
    NodeGrass out;
    if(grass <= 0.f)
        return out;
    // Patches where the grass is long (denser in their cores), gaps on bare patches
    const float tall = math::smoothstep(PATCH_HIGH, 0.8f, patch);
    const float bare = math::smoothstep(0.4f, 0.7f, field[2]);
    out.density = std::clamp(grass * (0.85f + 0.5f * tall) * (1.f + 0.3f * field[1]) * (1.f - bare), 0.f, 1.6f);
    out.herbs = std::clamp(flowers * (0.3f + 1.6f * math::smoothstep(0.25f, 0.65f, field[3])), 0.f, 1.f);
    out.patch = patch;
    return out;
}

static_assert(static_cast<int>(MAX_FILL) == reg::entry(reg::Key::deco_grass_fill).maxValue);
void setFill(unsigned level)
{
    reg::set(reg::Key::deco_grass_fill, static_cast<int>(std::min(level, MAX_FILL)));
}

unsigned getFill()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_grass_fill));
}

float getPatch(float field0, float fine, unsigned fill)
{
    switch(std::min(fill, MAX_FILL))
    {
        case 0: return field0;
        case 1:
        case 2: return std::max(field0, fine - FILL_OFFSET);
        default: return std::max(field0, fine - FILL_OFFSET_MORE) + FILL_SHIFT_MORE;
    }
}

bool isLawnFilled(unsigned fill)
{
    return fill >= 2;
}

static_assert(static_cast<int>(MAX_FREE) == reg::entry(reg::Key::deco_grass_free).maxValue);
void setFree(unsigned level)
{
    reg::set(reg::Key::deco_grass_free, static_cast<int>(std::min(level, MAX_FREE)));
}

unsigned getFree()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_grass_free));
}

bool isLeftOutAtStones(unsigned level)
{
    return level != 1 && level != 3;
}

float getFreeShift(unsigned level)
{
    return level >= 2 ? FREE_LOW - FREE_LOW_OPEN : 0.f;
}

float getFreeFade(float free)
{
    return math::smoothstep(FREE_LOW, FREE_HIGH, free);
}

float getPatchFill(float patch)
{
    return math::smoothstep(PATCH_LOW, PATCH_HIGH, patch);
}

namespace {
    /// Mean square of the scale of a clump at density 1 inside a patch: E[(0.8 + 0.3 u)^2] (0.9 + 0.12)^2
    constexpr float MEAN_SIZE_SQ = (0.64f + 0.24f + 0.03f) * 1.02f * 1.02f;
} // namespace

float getNodeAmount(const NodeGrass& node, Profile profile)
{
    if(node.density <= 0.f)
        return 0.f;
    const float fill = getPatchFill(node.patch);
    // (in mean clumps: the clumps are larger where the grass is denser and smaller at the rim, see addClumps)
    const float size = (0.9f + 0.12f * std::min(node.density, 1.5f)) * (0.7f + 0.3f * fill);
    // (the tussocks of the wasteland: fewer per place, in mean clumps of their own larger size, getMeanClump)
    return static_cast<float>(SLOTS_SIDE * SLOTS_SIDE) * MAX_SHARE * node.density
           * (GAP_SHARE + (1.f - GAP_SHARE) * fill) * size * size / MEAN_SIZE_SQ
           * (profile == Profile::Wasteland ? WASTELAND_SHARE : 1.f);
}

float getCoverage(float amount, float stageFactor, Profile profile)
{
    // (the area of a triangle of the map: TR_W * TR_H / 2 world pixels; clumps at random places overlap)
    constexpr float TRIANGLE_PX = 56.f * 28.f / 2.f;
    return 1.f - std::exp(-amount * stageFactor * getMeanClump(profile).area / TRIANGLE_PX);
}

const MeanClump& getMeanClump(Profile profile)
{
    const auto make = [](Profile profile) {
        const bool wasteland = profile == Profile::Wasteland;
        const std::vector<uint8_t>& px = getAtlas(profile).levels[0];
        double area = 0., weights = 0.;
        std::array<double, 3> color{};
        for(unsigned v = 0; v < NUM_VARIANTS; v++)
        {
            // (as addClumps picks them: mostly tussocks, a fifth seed grasses, a few herbs)
            // (the wasteland: all variants alike)
            const Kind kind = getVariantKind(v);
            const double w =
              wasteland ? 1. : kind == Kind::Tussock ? 0.75 / 8. : kind == Kind::Seed ? 0.2 / 4. : 0.05 / 4.;
            const unsigned cx = (v % ATLAS_COLS) * CELL_TEXELS, cy = (v / ATLAS_COLS) * CELL_TEXELS;
            double a = 0.;
            std::array<double, 3> c{};
            for(unsigned y = 0; y < CELL_TEXELS; y++)
                for(unsigned x = 0; x < CELL_TEXELS; x++)
                {
                    const uint8_t* t = &px[((cy + y) * ATLAS_WIDTH + cx + x) * 4];
                    for(unsigned k = 0; k < 3; k++)
                        c[k] += t[k] / 255.;
                    a += t[3] / 255.;
                }
            area += w * a;
            for(unsigned k = 0; k < 3; k++)
                color[k] += w * c[k];
            weights += w;
        }
        MeanClump m;
        // (at the mean scale of a clump, (0.8 + 0.3 u) (0.9 + 0.12 density) at density 1; getNodeAmount counts in it)
        m.area = static_cast<float>(area / weights / (TEXELS_PER_PX * TEXELS_PER_PX) * MEAN_SIZE_SQ
                                    * (wasteland ? WASTELAND_SCALE * WASTELAND_SCALE : MEADOW_SCALE * MEADOW_SCALE));
        for(unsigned k = 0; k < 3; k++)
            m.color[k] = area > 0. ? static_cast<float>(color[k] / area) : 0.f;
        // (the mean dry share of the clumps, 0.25 u v: towards straw of the same luminance as the fragment shader;
        // the wasteland 0.6 u: towards ochre)
        const float l = 0.299f * m.color[0] + 0.587f * m.color[1] + 0.114f * m.color[2];
        if(wasteland)
        {
            const auto dry = getDryTone(profile);
            for(unsigned k = 0; k < 3; k++)
                m.color[k] += (l * dry[k] - m.color[k]) * (WASTELAND_DRY / 2.f);
        } else
        {
            const auto& dry = groundDecoration::COLORS_GREENLAND.dry;
            const float dl = 0.299f * dry[0] + 0.587f * dry[1] + 0.114f * dry[2];
            for(unsigned k = 0; k < 3; k++)
                m.color[k] += (l * dry[k] / dl - m.color[k]) / 16.f;
        }
        return m;
    };
    static const MeanClump meadow = make(Profile::Meadow);
    if(profile == Profile::Meadow)
        return meadow;
    static const MeanClump wasteland = make(Profile::Wasteland);
    return wasteland;
}

Kind getVariantKind(unsigned variant)
{
    if(variant < 8)
        return Kind::Tussock;
    return variant < 12 ? Kind::Seed : Kind::Herb;
}

const Atlas& getAtlas(Profile profile)
{
    const auto make = [](Profile profile) {
        Atlas a;
        std::vector<uint8_t> base(static_cast<size_t>(ATLAS_WIDTH) * ATLAS_HEIGHT * 4, 0);
        for(unsigned v = 0; v < NUM_VARIANTS; v++)
        {
            const auto cell = paintCell(v, profile);
            const unsigned cx = (v % ATLAS_COLS) * CELL_TEXELS, cy = (v / ATLAS_COLS) * CELL_TEXELS;
            for(unsigned y = 0; y < CELL_TEXELS; y++)
                for(unsigned x = 0; x < CELL_TEXELS; x++)
                    for(unsigned k = 0; k < 4; k++)
                        base[((cy + y) * ATLAS_WIDTH + cx + x) * 4 + k] =
                          static_cast<uint8_t>(std::lround(std::clamp(cell[y * CELL_TEXELS + x][k], 0.f, 1.f) * 255.f));
        }
        a.levels.push_back(std::move(base));
        // Mip levels: the mean of 2 x 2 (premultiplied)
        unsigned w = ATLAS_WIDTH, h = ATLAS_HEIGHT;
        while(w > 1 || h > 1)
        {
            const unsigned nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
            const std::vector<uint8_t>& src = a.levels.back();
            std::vector<uint8_t> dst(static_cast<size_t>(nw) * nh * 4);
            for(unsigned y = 0; y < nh; y++)
                for(unsigned x = 0; x < nw; x++)
                    for(unsigned k = 0; k < 4; k++)
                    {
                        unsigned sum = 0;
                        for(unsigned j = 0; j < 2; j++)
                            for(unsigned i = 0; i < 2; i++)
                                sum += src[((std::min(y * 2 + j, h - 1)) * w + std::min(x * 2 + i, w - 1)) * 4 + k];
                        dst[(y * nw + x) * 4 + k] = static_cast<uint8_t>((sum + 2) / 4);
                    }
            a.levels.push_back(std::move(dst));
            w = nw;
            h = nh;
        }
        return a;
    };
    static const Atlas meadow = make(Profile::Meadow);
    if(profile == Profile::Meadow)
        return meadow;
    // (painted only where the wasteland needs it)
    static const Atlas wasteland = make(Profile::Wasteland);
    return wasteland;
}

void addClumps(std::vector<Clump>& clumps, unsigned triangle, const std::array<NodeGrass, 3>& corners, Profile profile)
{
    const bool wasteland = profile == Profile::Wasteland;
    if(corners[0].density <= 0.f && corners[1].density <= 0.f && corners[2].density <= 0.f)
        return;
    for(unsigned j = 0; j < SLOTS_SIDE; j++)
    {
        for(unsigned i = 0; i < SLOTS_SIDE; i++)
        {
            const unsigned slot = j * SLOTS_SIDE + i;
            // (stratified in the unit square, folded into the triangle)
            float u = (static_cast<float>(i) + gridHash.unit(triangle, slot, 1)) / SLOTS_SIDE;
            float v = (static_cast<float>(j) + gridHash.unit(triangle, slot, 2)) / SLOTS_SIDE;
            if(u + v > 1.f)
            {
                u = 1.f - u;
                v = 1.f - v;
            }
            const std::array<float, 3> b = {{u, v, 1.f - u - v}};
            float density = 0.f, herbs = 0.f, patch = 0.f;
            for(unsigned k = 0; k < 3; k++)
            {
                density += b[k] * corners[k].density;
                herbs += b[k] * corners[k].herbs;
                patch += b[k] * corners[k].patch;
            }
            // (inside a patch, at its ragged rim or in a gap)
            const float jittered = patch + PATCH_JITTER * (gridHash.unit(triangle, slot, 12) - 0.5f);
            const float fill = getPatchFill(jittered);
            const float share =
              MAX_SHARE * density * (GAP_SHARE + (1.f - GAP_SHARE) * fill) * (wasteland ? WASTELAND_SHARE : 1.f);
            const float pick = gridHash.unit(triangle, slot, 3);
            if(share <= 0.f || pick >= share)
                continue;
            Clump c;
            c.triangle = triangle;
            c.b0 = b[0];
            c.b1 = b[1];
            const float kind = gridHash.unit(triangle, slot, 4);
            const float which = gridHash.unit(triangle, slot, 5);
            if(wasteland)
                c.variant = std::min(NUM_VARIANTS - 1, static_cast<unsigned>(which * NUM_VARIANTS));
            else if(kind < 0.28f * herbs)
                c.variant = 12 + std::min(3u, static_cast<unsigned>(which * 4.f));
            else if(kind > 0.8f)
                c.variant = 8 + std::min(3u, static_cast<unsigned>(which * 4.f));
            else
                c.variant = std::min(7u, static_cast<unsigned>(which * 8.f));
            // (larger where the grass is denser, smaller at the rim of a patch)
            c.scale = (0.8f + 0.3f * gridHash.unit(triangle, slot, 6)) * (0.9f + 0.12f * std::min(density, 1.5f))
                      * (0.7f + 0.3f * fill) * (wasteland ? WASTELAND_SCALE : MEADOW_SCALE);
            // (the wasteland: the patches grow outwards with the stage)
            c.presence = wasteland ? wastelandGrass::getPresence(jittered, pick / share) : pick / share;
            c.sway = 0.7f + 0.6f * gridHash.unit(triangle, slot, 8);
            c.dry = wasteland ? WASTELAND_DRY * gridHash.unit(triangle, slot, 9) :
                                0.25f * gridHash.unit(triangle, slot, 9) * gridHash.unit(triangle, slot, 10);
            c.bright = 0.9f + 0.18f * gridHash.unit(triangle, slot, 11);
            c.corner = b[0] >= b[1] && b[0] >= b[2] ? 0u : (b[1] >= b[2] ? 1u : 2u);
            clumps.push_back(c);
        }
    }
}

Footprint getFootprint(Obstacle obstacle)
{
    // (measured on the masks of captured frames: the trunk of a tree is 4 to 9 world pixels wide at
    // the foot, its crown starts 9 to 12 above it; a single granite 22 to 25 wide, pebbles and stumps 9 to 12; fields
    // are flat, 46 to 62 x 24)
    switch(obstacle)
    {
        case Obstacle::None: break;
        case Obstacle::Tree: return {4.5f, 2.f, 14.f, 10.f};
        case Obstacle::Small: return {6.f, 3.f, 0.f, 0.f};
        case Obstacle::Medium: return {10.f, 5.f, 0.f, 0.f};
        case Obstacle::Large: return {18.f, 9.f, 0.f, 0.f};
        case Obstacle::Stone: return {14.f, 7.f, 0.f, 0.f};
        case Obstacle::Field: return {25.f, 12.f, 0.f, 0.f};
        // (the yard of a small building is 40 to 56 wide in front of its walls, with the widest strip around it)
        case Obstacle::Building: return {.rx = 34.f, .ry = 17.f, .bodyHalfWidth = 0.f, .bodyHeight = 0.f};
    }
    return {0.f, 0.f, 0.f, 0.f};
}

const std::array<float, CELL_COLUMNS>& getVariantHeights(unsigned variant, Profile profile)
{
    const auto make = [](Profile profile) {
        std::array<std::array<float, CELL_COLUMNS>, NUM_VARIANTS> h{};
        const std::vector<uint8_t>& texels = getAtlas(profile).levels.front();
        const float rootTexel = ROOT_PX[1] * TEXELS_PER_PX;
        for(unsigned v = 0; v < NUM_VARIANTS; v++)
        {
            const unsigned cx = (v % ATLAS_COLS) * CELL_TEXELS, cy = (v / ATLAS_COLS) * CELL_TEXELS;
            for(unsigned x = 0; x < CELL_TEXELS; x++)
            {
                const unsigned column = std::min(CELL_COLUMNS - 1, static_cast<unsigned>(x / TEXELS_PER_PX));
                for(unsigned y = 0; y < CELL_TEXELS; y++)
                {
                    // (a blade: opaque enough and not black; the shadow on the ground is black)
                    const uint8_t* t = &texels[((cy + y) * ATLAS_WIDTH + cx + x) * 4];
                    if(t[3] < 64 || t[1] < 16)
                        continue;
                    h[v][column] = std::max(h[v][column], (rootTexel - static_cast<float>(y)) / TEXELS_PER_PX);
                    break;
                }
            }
        }
        return h;
    };
    static const auto meadow = make(Profile::Meadow);
    if(profile == Profile::Meadow)
        return meadow[std::min(variant, NUM_VARIANTS - 1)];
    static const auto wasteland = make(Profile::Wasteland);
    return wasteland[std::min(variant, NUM_VARIANTS - 1)];
}

float getScaleAtObstacle(const Clump& clump, Obstacle obstacle, float dx, float dy, Profile profile)
{
    if(obstacle == Obstacle::None)
        return clump.scale;
    const Footprint f = getFootprint(obstacle);
    // (a building: none on its yard and the strip around it; in front the strip is calm ground, the clumps that grow
    // beyond it stay as they are)
    if(obstacle == Obstacle::Building)
    {
        const float bx = dx / f.rx, by = (dy + BUILDING_BACK) / f.ry;
        return (bx * bx) + (by * by) < 1.f ? 0.f : clump.scale;
    }
    const float ex = dx / f.rx, ey = dy / f.ry;
    // (on the foot of the object)
    if(ex * ex + ey * ey < 1.f)
        return 0.f;
    // (behind the foot: the object covers the clump; in front of it but too far away to reach up to it)
    constexpr float MAX_HEIGHT = CELL_PX;
    if(dy <= 0.f || dy - clump.scale * MAX_HEIGHT >= f.ry
       || std::abs(dx) >= std::max(f.rx, f.bodyHalfWidth) + clump.scale * CELL_PX)
        return clump.scale;
    // Per column of the clump: the top of its blades stays below the bottom of the object above that column, the front
    // edge of the foot or the bottom of the body (where the root lies in front of it; beside the foot it is behind).
    // A smaller clump has its columns closer to its root, so whether a scale fits is checked anew for each one
    const auto& heights = getVariantHeights(clump.variant, profile);
    const auto fits = [&](float scale) {
        for(unsigned c = 0; c < CELL_COLUMNS; c++)
        {
            if(heights[c] <= 0.f)
                continue;
            const float x = dx + scale * (static_cast<float>(c) + 0.5f - ROOT_PX[0]);
            float bottom;
            if(std::abs(x) < f.rx)
                bottom = f.ry * std::sqrt(1.f - (x / f.rx) * (x / f.rx));
            else if(std::abs(x) < f.bodyHalfWidth)
                bottom = -f.bodyHeight;
            else
                continue;
            if(dy > bottom && dy - scale * heights[c] < bottom + OBSTACLE_MARGIN)
                return false;
        }
        return true;
    };
    // The largest of fixed steps between the full scale and the smallest share that fits: further in front a clump
    // fits at every step it fits closer to the object, so it never shrinks with the distance
    constexpr float STEP = (1.f - OBSTACLE_MIN_SHARE) / static_cast<float>(OBSTACLE_STEPS);
    for(unsigned step = OBSTACLE_STEPS + 1; step-- > 0;)
    {
        const float scale =
          step == OBSTACLE_STEPS ? clump.scale : clump.scale * (OBSTACLE_MIN_SHARE + STEP * static_cast<float>(step));
        if(fits(scale))
            return scale;
    }
    return 0.f;
}

bool CornerObstacles::isSame(const CornerObstacles& other) const
{
    return obstacles == other.obstacles && math::isSameBits(dx.data(), other.dx.data(), dx.size())
           && math::isSameBits(dy.data(), other.dy.data(), dy.size());
}

float getScaleAtCorners(const Clump& clump, const CornerObstacles& corners, Profile profile)
{
    float scale = clump.scale;
    for(unsigned i = 0; i < 3 && scale > 0.f; i++)
    {
        if(corners.obstacles[i] != Obstacle::None)
            scale =
              std::min(scale, getScaleAtObstacle(clump, corners.obstacles[i], corners.dx[i], corners.dy[i], profile));
    }
    return scale;
}

std::array<unsigned, 3> getTreeRhythm(unsigned x, unsigned y)
{
    return {{7u - x % 2u, 3u + y % 3u, (x * y * 10u) % 8u}};
}

namespace {
    /// The bend of the trees at a phase of the cycle: the fundamental and the first harmonic of the
    /// bend of the 3D trees, normalised to 1
    float getBend(const std::array<float, 6>& phases, unsigned phase, unsigned offset)
    {
        const float cycle = phases[phase] + (static_cast<float>(offset) / 8.f);
        const float phi = 2.f * math::PI * cycle;
        return (std::sin(phi) + (0.35f * std::sin((2.f * phi) + 1.1f))) / 1.334f;
    }
    unsigned getBendIndex(unsigned x, unsigned y)
    {
        return ((((x % 2u) * 3u) + (y % 3u)) * 8u) + getTreeRhythm(x, y)[2];
    }
} // namespace

float getSway(const std::array<float, 6>& phases, unsigned x, unsigned y, float strength)
{
    const unsigned index = getBendIndex(x, y);
    return WIND_SWAY * strength * getBend(phases, index / 8u, index % 8u);
}

Bends getBends(const std::array<float, 6>& phases)
{
    Bends bends{};
    for(unsigned i = 0; i < NUM_BENDS; i++)
        bends[i] = getBend(phases, i / 8u, i % 8u);
    return bends;
}

float getSway(const Bends& bends, unsigned x, unsigned y, float strength)
{
    return WIND_SWAY * strength * bends[getBendIndex(x, y)];
}

void appendQuad(std::vector<Vertex>& out, const Clump& clump, float x, float y, float sway, float shade, float opacity)
{
    const float s = clump.scale;
    const float x0 = x - ROOT_PX[0] * s, x1 = x0 + CELL_PX * s;
    const float y0 = y - ROOT_PX[1] * s, y1 = y0 + CELL_PX * s;
    // (the cell in the atlas, half a texel inside)
    const unsigned column = clump.variant % ATLAS_COLS, row = clump.variant / ATLAS_COLS;
    const float cu = static_cast<float>(column) * CELL_TEXELS;
    const float cv = static_cast<float>(row) * CELL_TEXELS;
    const float u0 = (cu + 0.5f) / ATLAS_WIDTH, u1 = (cu + CELL_TEXELS - 0.5f) / ATLAS_WIDTH;
    const float v0 = (cv + 0.5f) / ATLAS_HEIGHT, v1 = (cv + CELL_TEXELS - 0.5f) / ATLAS_HEIGHT;
    // (the wind shears the clump: the top by its height above the root, the bottom stays)
    const float top = sway * ROOT_PX[1] * s;
    const std::array<Vertex, 4> quad = {{{x0 + top, y0, u0, v0, shade, opacity, clump.dry, clump.bright},
                                         {x1 + top, y0, u1, v0, shade, opacity, clump.dry, clump.bright},
                                         {x0, y1, u0, v1, shade, opacity, clump.dry, clump.bright},
                                         {x1, y1, u1, v1, shade, opacity, clump.dry, clump.bright}}};
    out.insert(out.end(), quad.begin(), quad.end());
}

void draw(const graphicsMod::frame::FrameContext& context, const std::vector<Vertex>& vertices, float shadeScale,
          const std::array<float, 9>& tone, Profile profile)
{
    if(vertices.size() < 4 || !isShown(context, profile) || !prepare(profile))
        return;
    State& s = state();
    const size_t quads = vertices.size() / 4;
    if(s.indices.size() < quads * 6)
    {
        const size_t have = s.indices.size() / 6;
        s.indices.resize(quads * 6);
        for(size_t q = have; q < quads; q++)
        {
            const auto v = static_cast<unsigned>(q * 4);
            // (counter clockwise on the screen: RttR culls back faces)
            const std::array<unsigned, 6> tri = {{v, v + 2, v + 1, v + 1, v + 2, v + 3}};
            std::copy(tri.begin(), tri.end(), s.indices.begin() + static_cast<std::ptrdiff_t>(q * 6));
        }
    }
    glUseProgram(s.program.get());
    glUniform1f(s.shadeScale, profile == Profile::Wasteland ? shadeScale * WASTELAND_BRIGHT : shadeScale);
    glUniform1i(s.atlasUnit, 3);
    // (straw of the same luminance: the dry grass of the ground decoration; ochre in the wasteland)
    const auto dry = getDryTone(profile);
    glUniform3f(s.dryTone, dry[0], dry[1], dry[2]);
    glUniformMatrix3fv(s.tone, 1, GL_TRUE, tone.data());
    GLint active = GL_TEXTURE0, prevTexture = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE3);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
    glBindTexture(GL_TEXTURE_2D, profile == Profile::Wasteland ? s.wastelandTexture.get() : s.texture.get());
    glActiveTexture(static_cast<GLenum>(active));
    GLint prevBuffer = 0, prevElements = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &prevElements);
    // (the vertices in one copy in a buffer object, see streamArrays)
    const graphicsMod::streamArrays::Upload stream(vertices.data(), vertices.size() * sizeof(Vertex));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    constexpr GLsizei stride = sizeof(Vertex);
    const Vertex& v0 = vertices.front();
    glVertexPointer(2, GL_FLOAT, stride, stream.at(&v0.x));
    glColorPointer(4, GL_FLOAT, stride, stream.at(&v0.r));
    glTexCoordPointer(2, GL_FLOAT, stride, stream.at(&v0.u));
    const GLboolean alphaTest = glIsEnabled(GL_ALPHA_TEST);
    if(alphaTest)
        glDisable(GL_ALPHA_TEST);
    glBlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(quads * 6), GL_UNSIGNED_INT, s.indices.data());
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if(alphaTest)
        glEnable(GL_ALPHA_TEST);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture));
    glActiveTexture(static_cast<GLenum>(active));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(prevElements));
    glUseProgram(0);
}

void drawTint(const graphicsMod::frame::FrameContext& context, const float* positions, const float* colors,
              unsigned stride, const std::vector<float>& cover, const std::vector<unsigned>& indices, float share,
              float shadeScale, const std::array<float, 9>& tone, Profile profile)
{
    if(indices.empty() || cover.empty() || share <= 0.f || !isShown(context, profile) || !prepare())
        return;
    const State& s = state();
    glUseProgram(s.tintProgram.get());
    glUniform1f(s.tintShadeScale, profile == Profile::Wasteland ? shadeScale * WASTELAND_BRIGHT : shadeScale);
    glUniform1f(s.tintShare, share);
    const MeanClump& mean = getMeanClump(profile);
    const auto color = colorMatrix::apply(tone, mean.color);
    glUniform3f(s.tintColor, color[0], color[1], color[2]);
    GLint prevBuffer = 0, prevElements = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &prevElements);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glVertexPointer(2, GL_FLOAT, static_cast<GLsizei>(stride), positions);
    glColorPointer(3, GL_FLOAT, static_cast<GLsizei>(stride), colors);
    glTexCoordPointer(1, GL_FLOAT, 0, cover.data());
    const GLboolean alphaTest = glIsEnabled(GL_ALPHA_TEST);
    if(alphaTest)
        glDisable(GL_ALPHA_TEST);
    glBlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indices.size()), GL_UNSIGNED_INT, indices.data());
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if(alphaTest)
        glEnable(GL_ALPHA_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(prevElements));
    glUseProgram(0);
}

const char* getVertexShader()
{
    return VERTEX_SHADER;
}

const char* getFragmentShader()
{
    return FRAGMENT_SHADER;
}

const char* getTintFragmentShader()
{
    return TINT_FRAGMENT_SHADER;
}

Info getInfo()
{
    const State& s = state();
    Info info;
    info.stage = getStage();
    info.failed = reg::isFailed(reg::Key::deco_grass);
    info.error = s.error;
    info.clumps = s.clumps;
    info.cpuMs = s.cpuMs;
    info.scale = s.scale;
    info.mapClumps = s.mapClumps;
    return info;
}

void reportFrame(unsigned clumps, double cpuMs, float scale)
{
    State& s = state();
    s.clumps = clumps;
    s.cpuMs = cpuMs;
    s.scale = scale;
}

void reportMap(const std::array<unsigned, MAX_STAGE + 1>& clumps)
{
    state().mapClumps = clumps;
}

} // namespace graphicsMod::tallGrass
