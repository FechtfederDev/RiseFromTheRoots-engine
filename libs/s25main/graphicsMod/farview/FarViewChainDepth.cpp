// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewChainDepth.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/chronicle/ChronicleGhosts.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "mygettext/mygettext.h"
#include "ogl/FontStyle.h"
#include "libsiedler2/ArchivItem_BitmapBase.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>

namespace graphicsMod::farView::chainDepth {

namespace {
    namespace tok = uiTokens;
    /// Width of the room of the building in the middle and the free space between it and the nearest stops
    constexpr int BUILDING_WIDTH = 60;
    constexpr int BUILDING_GAP = 6;
    /// A stop: a light disc with a bronze ring and its number, the triangle of the choice over it
    constexpr float STOP_SIZE = 18.f;
    constexpr float RING_WIDTH = 2.f;
    constexpr float NUMBER_TEXT_SIZE = 11.f;
    constexpr float TRIANGLE_WIDTH = 12.f;
    constexpr float TRIANGLE_HEIGHT = 8.f;
    /// Free space between the tip of the triangle and the ring
    constexpr float TRIANGLE_GAP = 2.f;
    constexpr float LINE_WIDTH = 2.f;
    /// The opacity of the shape of a picture (chronicleGhosts::makePicture: brighter parts more opaque) where its
    /// engraving begins and where it is full: the shadows and the dark windows stay free, the lit walls and roofs are
    /// bronze
    constexpr float ENGRAVING_DARK = 0.45f;
    constexpr float ENGRAVING_LIGHT = 0.65f;

    /// The centre of the stops from the top of the control: the triangle and its gap above them
    float getLineY(const Rect& area)
    {
        return static_cast<float>(area.top) + TRIANGLE_HEIGHT + TRIANGLE_GAP + (STOP_SIZE / 2.f);
    }

    PointF getCentre(const Rect& rect)
    {
        const uiPainter::RectF r = uiPainter::toRectF(rect);
        return PointF((r.left + r.right) / 2.f, (r.top + r.bottom) / 2.f);
    }

    /// Most times a shape is enlarged for its engraving: enough for the room of the building at the largest scale of
    /// the interface
    constexpr unsigned MAX_ENGRAVING_FACTOR = 8;

    /// The shapes of the pictures of the buildings, made on first use
    const chronicleGhosts::Picture* getShape(const Nation nation, const BuildingType type)
    {
        static std::map<std::pair<Nation, BuildingType>, chronicleGhosts::Picture> shapes;
        const auto key = std::make_pair(nation, type);
        if(const auto it = shapes.find(key); it != shapes.end())
            return &it->second;
        const auto* bitmap =
          dynamic_cast<const libsiedler2::ArchivItem_BitmapBase*>(LOADER.getBuildingTex(nation, type));
        if(!bitmap || bitmap->getWidth() == 0 || bitmap->getHeight() == 0)
            return nullptr;
        return &shapes.emplace(key, chronicleGhosts::makePicture(*bitmap)).first->second;
    }

    /// The engravings of the shapes for each factor, made on first use
    const chronicleGhosts::Picture& getEngraving(const chronicleGhosts::Picture& shape, const unsigned factor)
    {
        static std::map<std::pair<const chronicleGhosts::Picture*, unsigned>, chronicleGhosts::Picture> engravings;
        const auto key = std::make_pair(&shape, factor);
        if(const auto it = engravings.find(key); it != engravings.end())
            return it->second;
        return engravings.emplace(key, makeEngraving(shape, factor)).first->second;
    }

    /// The shape of the building in bronze, as large as fits the room, across the line; engraved at the size it has on
    /// the screen
    void drawBuilding(const Rect& room, const Nation nation, const BuildingType type, const float lineY)
    {
        const chronicleGhosts::Picture* shape = getShape(nation, type);
        if(!shape)
            return;
        const auto width = static_cast<float>(shape->width), height = static_cast<float>(shape->height);
        const uiPainter::RectF r = uiPainter::toRectF(room);
        const float scale = std::min((r.right - r.left) / width, (r.bottom - r.top) / height);
        const float drawnWidth = width * scale, drawnHeight = height * scale;
        const float left = (r.left + r.right - drawnWidth) / 2.f;
        // (its middle on the line, as far as the room lets it)
        const float top = std::clamp(lineY - (drawnHeight / 2.f), r.top, r.bottom - drawnHeight);
        const float screenScale = scale * VIDEODRIVER.getGuiScale().scaleFactor();
        const auto factor = std::clamp(static_cast<unsigned>(std::ceil(screenScale)), 1u, MAX_ENGRAVING_FACTOR);
        uiPainter::texturedRect(uiPainter::RectF(left, top, left + drawnWidth, top + drawnHeight),
                                uiPainter::RectF(0.f, 0.f, 1.f, 1.f),
                                chronicleGhosts::getTexture(getEngraving(*shape, factor)), tok::ORNAMENT);
    }

    void drawStop(const Stop& stop, const float lineY, const bool isChosen, const bool isHovered)
    {
        const float cx = getCentre(stop.rect).x;
        const uiPainter::RectF disc(cx - (STOP_SIZE / 2.f), lineY - (STOP_SIZE / 2.f), cx + (STOP_SIZE / 2.f),
                                    lineY + (STOP_SIZE / 2.f));
        uiPainter::fillRoundRect(disc, STOP_SIZE / 2.f, tok::TEXT);
        uiPainter::strokeRoundRect(disc, STOP_SIZE / 2.f, RING_WIDTH, isHovered ? tok::ACCENT : tok::ORNAMENT);
        goodsPanel::drawText(uiFont::Face::Text, NUMBER_TEXT_SIZE,
                             DrawPoint(static_cast<int>(std::lround(cx)), static_cast<int>(std::lround(lineY))),
                             std::to_string(getNumber(stop)), FontStyle::CENTER | FontStyle::VCENTER, tok::INK);
        if(!isChosen)
            return;
        const float tipY = disc.top - TRIANGLE_GAP;
        const float baseY = tipY - TRIANGLE_HEIGHT;
        const float half = TRIANGLE_WIDTH / 2.f;
        uiPainter::fillGradientQuad(
          {PointF(cx - half, baseY), PointF(cx, tipY), PointF(cx, tipY), PointF(cx + half, baseY)},
          {tok::ORNAMENT, tok::ORNAMENT, tok::ORNAMENT, tok::ORNAMENT});
    }

    std::string getTooltip(const Stop& stop)
    {
        return stop.isUp ? _("Links of the chain shown before the producers") :
                           _("Links of the chain shown after the producers");
    }
} // namespace

Layout getLayout(const Rect& area)
{
    Layout layout;
    const int width = static_cast<int>(area.getSize().x);
    const int height = static_cast<int>(area.getSize().y);
    const int middle = area.left + width / 2;
    layout.building = Rect(Position(middle - BUILDING_WIDTH / 2, area.top), Extent(BUILDING_WIDTH, height));
    // (each side holds its stops evenly, the one of no links next to the building)
    const int sideWidth = (width - BUILDING_WIDTH) / 2 - BUILDING_GAP;
    const int numStops = static_cast<int>(goods::MAX_DEPTH) + 1;
    const int stopWidth = sideWidth / numStops;
    for(int i = 0; i < numStops; ++i)
    {
        const auto links = static_cast<unsigned>(numStops - 1 - i);
        layout.stops.push_back(
          Stop{Rect(Position(area.left + i * stopWidth, area.top), Extent(stopWidth, height)), true, links});
    }
    const int rightStart = layout.building.right + BUILDING_GAP;
    for(int i = 0; i < numStops; ++i)
    {
        layout.stops.push_back(Stop{Rect(Position(rightStart + i * stopWidth, area.top), Extent(stopWidth, height)),
                                    false, static_cast<unsigned>(i)});
    }
    return layout;
}

uint8_t getEngravingAlpha(const uint8_t shapeAlpha)
{
    const float opacity = static_cast<float>(shapeAlpha) / 255.f;
    return static_cast<uint8_t>(std::lround(255.f * math::smoothstep(ENGRAVING_DARK, ENGRAVING_LIGHT, opacity)));
}

chronicleGhosts::Picture makeEngraving(const chronicleGhosts::Picture& shape, const unsigned factor)
{
    RTTR_Assert(factor >= 1u);
    RTTR_Assert(shape.alpha.size() == static_cast<size_t>(shape.width) * shape.height);
    chronicleGhosts::Picture engraving;
    engraving.width = shape.width * factor;
    engraving.height = shape.height * factor;
    engraving.origin = shape.origin * static_cast<float>(factor);
    engraving.alpha.resize(static_cast<size_t>(engraving.width) * engraving.height);
    if(shape.width == 0 || shape.height == 0)
        return engraving;
    const auto at = [&shape](const unsigned x, const unsigned y) {
        return static_cast<float>(shape.alpha[(static_cast<size_t>(y) * shape.width) + x]);
    };
    // (the centre of a pixel of the engraving in the pixels of the shape, held inside it at the edges)
    const auto toShape = [factor](const unsigned pos, const unsigned size) {
        const float p = ((static_cast<float>(pos) + 0.5f) / static_cast<float>(factor)) - 0.5f;
        return std::clamp(p, 0.f, static_cast<float>(size - 1));
    };
    for(unsigned y = 0; y < engraving.height; ++y)
    {
        const float sy = toShape(y, shape.height);
        const auto y0 = static_cast<unsigned>(sy);
        const unsigned y1 = std::min(y0 + 1, shape.height - 1);
        const float ty = sy - static_cast<float>(y0);
        for(unsigned x = 0; x < engraving.width; ++x)
        {
            const float sx = toShape(x, shape.width);
            const auto x0 = static_cast<unsigned>(sx);
            const unsigned x1 = std::min(x0 + 1, shape.width - 1);
            const float tx = sx - static_cast<float>(x0);
            const float top = std::lerp(at(x0, y0), at(x1, y0), tx);
            const float bottom = std::lerp(at(x0, y1), at(x1, y1), tx);
            engraving.alpha[(static_cast<size_t>(y) * engraving.width) + x] =
              getEngravingAlpha(static_cast<uint8_t>(std::lround(std::lerp(top, bottom, ty))));
        }
    }
    return engraving;
}

int getNumber(const Stop& stop)
{
    return stop.isUp ? -static_cast<int>(stop.links) : static_cast<int>(stop.links);
}

std::optional<Stop> getStopAt(const Layout& layout, const Position& pos)
{
    for(const Stop& stop : layout.stops)
    {
        if(isPointInRect(pos, stop.rect))
            return stop;
    }
    return std::nullopt;
}

bool isChosen(const Stop& stop, const goods::Depth depth)
{
    return (stop.isUp ? depth.up : depth.down) == stop.links;
}

std::optional<BuildingType> getLeadBuilding(const goods::Category category)
{
    switch(category)
    {
        case goods::Category::BuildingMaterials: return BuildingType::Sawmill;
        case goods::Category::Food: return BuildingType::Farm;
        case goods::Category::Metal: return BuildingType::Ironsmelter;
        case goods::Category::Tools: return BuildingType::Metalworks;
        case goods::Category::Weapons: return BuildingType::Armory;
        case goods::Category::Other: break;
    }
    return std::nullopt;
}

BuildingType getBaseBuilding(const Pick& pick, const std::function<bool(BuildingType)>& hasPicture)
{
    const std::vector<GoodType>& goods = pick.goods;
    const auto isProducerOf = [](const GoodType good, const BuildingType type) {
        return goods::getRole(good, type, goods::Depth{}) == ChainRole::Producer;
    };
    const auto getFirst = [&hasPicture](const auto& isWanted) -> std::optional<BuildingType> {
        for(const BuildingType type : helpers::EnumRange<BuildingType>{})
        {
            if(isWanted(type) && hasPicture(type))
                return type;
        }
        return std::nullopt;
    };
    const auto getLead = [&hasPicture](const goods::Category category) -> std::optional<BuildingType> {
        const std::optional<BuildingType> lead = getLeadBuilding(category);
        return lead && hasPicture(*lead) ? lead : std::nullopt;
    };
    if(goods.empty())
        return BuildingType::Headquarters;
    for(unsigned i = 0; i < goods::NUM_CATEGORIES; ++i)
    {
        const auto category = static_cast<goods::Category>(i);
        if(goods == goods::getGoodsOf(category))
        {
            if(const std::optional<BuildingType> lead = getLead(category))
                return *lead;
        }
    }
    if(const auto common = getFirst([&](const BuildingType type) {
           return std::ranges::all_of(goods, [&](const GoodType good) { return isProducerOf(good, type); });
       }))
        return *common;
    if(pick.lastCategory)
    {
        if(const std::optional<BuildingType> lead = getLead(*pick.lastCategory))
            return *lead;
    }
    std::vector<GoodType> byPick = goods;
    if(pick.lastGood && helpers::contains(goods, *pick.lastGood))
        byPick.insert(byPick.begin(), *pick.lastGood);
    for(const GoodType good : byPick)
    {
        if(const auto producer = getFirst([&](const BuildingType type) { return isProducerOf(good, type); }))
            return *producer;
    }
    return BuildingType::Headquarters;
}

bool hasPicture(const Nation nation, const BuildingType type)
{
    const auto* bitmap = dynamic_cast<const libsiedler2::ArchivItem_BitmapBase*>(LOADER.getBuildingTex(nation, type));
    return bitmap && bitmap->getWidth() > 0 && bitmap->getHeight() > 0;
}

void draw(const Layout& layout, const Nation nation, const BuildingType base)
{
    if(layout.stops.empty())
        return;
    const float lineY = getLineY(layout.building);
    // The line of each side from its outer stop to the building
    const float outerLeft = getCentre(layout.stops.front().rect).x;
    const float outerRight = getCentre(layout.stops.back().rect).x;
    const uiPainter::RectF building = uiPainter::toRectF(layout.building);
    uiPainter::line(outerLeft, lineY, building.left, lineY, LINE_WIDTH, tok::ORNAMENT);
    uiPainter::line(building.right, lineY, outerRight, lineY, LINE_WIDTH, tok::ORNAMENT);
    drawBuilding(layout.building, nation, base, lineY);
    const goods::Depth depth = goods::getParams().depth;
    const std::optional<Stop> hovered = getStopAt(layout, VIDEODRIVER.getMousePos());
    for(const Stop& stop : layout.stops)
    {
        const bool isHovered = hovered && hovered->isUp == stop.isUp && hovered->links == stop.links;
        drawStop(stop, lineY, isChosen(stop, depth), isHovered);
    }
}

void drawTooltip(const Layout& layout)
{
    if(const std::optional<Stop> stop = getStopAt(layout, VIDEODRIVER.getMousePos()))
        panels::drawTooltip(getTooltip(*stop));
}

void choose(const Stop& stop)
{
    const reg::Key key = stop.isUp ? reg::Key::far_view_goods_up : reg::Key::far_view_goods_down;
    switches::setByKey(reg::entry(key).key, static_cast<int>(stop.links));
}

} // namespace graphicsMod::farView::chainDepth
