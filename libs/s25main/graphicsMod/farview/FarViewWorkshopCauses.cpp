// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWorkshopCauses.h"
#include "EventManager.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "WindowManager.h"
#include "buildings/nobUsual.h"
#include "drivers/VideoDriverWrapper.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofFarmhand.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewGauge.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/format.hpp"
#include "mygettext/mygettext.h"
#include "ogl/ITexture.h"
#include "world/GameWorldBase.h"
#include "gameTypes/MineResourceBehavior.h"
#include "gameTypes/Resource.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GameConsts.h"
#include "gameData/GoodConsts.h"
#include "gameData/JobConsts.h"
#include "libsiedler2/ArchivItem_BitmapBase.h"
#include "libsiedler2/ColorBGRA.h"
#include "s25util/colors.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace graphicsMod::farView::workshopCauses {

namespace {
    /// Game frames a cause read stays shown before it is read again (as often as the chains of the goods are sought)
    constexpr unsigned REREAD_GF = 20;
    /// Most workshops whose causes are kept between readings; more and all are read again
    constexpr size_t MAX_KEPT = 4096;
    /// Free space between two symbols and between the row and the gauge, and between the gauge and the roof, in pixels
    /// of the world
    constexpr float GAP = 1.5f;
    constexpr float LIFT = 2.f;
    /// Width of the ring of a symbol and of its stroke for a lack, as shares of its width
    constexpr float RING_SHARE = 0.08f;
    constexpr float STROKE_SHARE = 0.1f;
    /// Share of the width of a symbol its picture takes
    constexpr float PICTURE_SHARE = 0.72f;
    /// The colour of the stroke across a symbol: what lacks, in the red of rust
    constexpr uiTokens::Rgba LACK(0xb4, 0x4a, 0x32, 0xff);
    /// Most a symbol takes in pixels of the world: smaller than the workshops it stands over
    constexpr float MAX_SYMBOL_WIDTH = 14.f;

    struct Kept
    {
        unsigned gf;
        std::vector<Symbol> symbols;
    };
    std::unordered_map<unsigned, Kept>& kept()
    {
        static std::unordered_map<unsigned, Kept> instance;
        return instance;
    }

    struct Row
    {
        PointF top;
        unsigned productivity;
        std::vector<Symbol> symbols;
        BuildingType type;
        std::optional<Job> job;
    };
    std::vector<Row>& frameRows()
    {
        static std::vector<Row> rows;
        return rows;
    }
    /// The text of the symbol under the mouse in this frame, empty if there is none
    std::string& hoveredText()
    {
        static std::string text;
        return text;
    }

    /// What a worker finds no room for on the land round his workshop
    const char* getNoLandText(const BuildingType type)
    {
        switch(type)
        {
            case BuildingType::Forester: return gettext_noop("No free land to plant trees in reach");
            case BuildingType::Farm: return gettext_noop("No free land to sow grain in reach");
            case BuildingType::Charburner: return gettext_noop("No free land for a charcoal pile in reach");
            case BuildingType::Vineyard: return gettext_noop("No free land to plant vines in reach");
            default: return gettext_noop("No free land in reach");
        }
    }

    /// What a worker finds none of on the land round his workshop or under it
    const char* getNoResourcesText(const BuildingType type)
    {
        switch(type)
        {
            case BuildingType::Woodcutter: return gettext_noop("No trees in reach");
            case BuildingType::Quarry: return gettext_noop("No granite in reach");
            case BuildingType::Fishery: return gettext_noop("No fish in reach");
            case BuildingType::CoalMine: return gettext_noop("No coal left in the mountain");
            case BuildingType::IronMine: return gettext_noop("No iron ore left in the mountain");
            case BuildingType::GoldMine: return gettext_noop("No gold left in the mountain");
            case BuildingType::GraniteMine: return gettext_noop("No granite left in the mountain");
            case BuildingType::Well: return gettext_noop("No water in the ground");
            default: return gettext_noop("Nothing to work in reach");
        }
    }

    /// The land round a farmhand gives him something to do: a point of his work radius good for his work, as the
    /// game asks when he looks for one (without the way to it, which the game does not keep)
    bool hasWorkPoint(const GameWorldBase& world, const nofFarmhand& worker, const MapPoint pos, const Job job)
    {
        const auto isGood = [&worker](const MapPoint pt) {
            return worker.getPointQuality(pt, true) != nofFarmhand::PointQuality::NotPossible;
        };
        return !world.getMatchingPointsInRadius<1>(pos, nofFarmhand::getWorkRadius(world.getGGS(), job), isGood, false)
                  .empty();
    }

    /// A node the miner or the well digger may dig at: the nodes and the test nofWorkman::findPointWithResource uses
    bool hasResourceUnder(const GameWorldBase& world, const MapPoint pos, const ResourceType type)
    {
        const auto hasResource = [&world, type](const MapPoint pt) { return world.getNode(pt).resources.has(type); };
        return !world.getMatchingPointsInRadius<1>(pos, MINER_RADIUS, hasResource, true).empty();
    }

    /// Where the game tells whether the land gives the worker something to do: for a farmhand looking for work, for a
    /// miner or a well digger waiting (they wait for goods when they find nothing to dig)
    std::optional<bool> getHasWork(const GameWorldBase& world, const nobUsual& building,
                                   const nofBuildingWorker& worker)
    {
        const BuildingType type = building.getBuildingType();
        const auto state = worker.getState();
        if(state == nofBuildingWorker::State::Waiting1)
        {
            const auto* farmhand = dynamic_cast<const nofFarmhand*>(&worker);
            const helpers::OptionalEnum<Job> job = BLD_WORK_DESC[type].job;
            if(!farmhand || !job || getNeed(type) == Need::Nothing)
                return std::nullopt;
            return hasWorkPoint(world, *farmhand, building.getPos(), *job);
        }
        if(state != nofBuildingWorker::State::WaitingForWaresOrProductionStopped)
            return std::nullopt;
        if(type == BuildingType::Well)
            return hasResourceUnder(world, building.getPos(), ResourceType::Water);
        if(BuildingProperties::isMine(type))
        {
            if(getMineResourceBehavior(world.getGGS(), type) == MineResourceBehavior::WorkEverywhere)
                return true;
            return hasResourceUnder(world, building.getPos(), getMineResourceType(type));
        }
        return std::nullopt;
    }

    std::vector<GoodType> getMissingGoods(const nobUsual& building)
    {
        const BldWorkDescription& desc = BLD_WORK_DESC[building.getBuildingType()];
        std::vector<GoodType> missing;
        unsigned numHeld = 0;
        for(unsigned i = 0; i < desc.waresNeeded.size(); i++)
        {
            if(building.getNumWares(i) == 0)
                missing.push_back(desc.waresNeeded[i]);
            else
                numHeld++;
        }
        // (one taking any of its goods lacks none while it holds one)
        if(!desc.useOneWareEach && numHeld > 0)
            missing.clear();
        return missing;
    }

    /// The box of the pixels of a picture that are not transparent (all of it if it is no bitmap or has none)
    PictureBox getPictureBox(const ITexture& texture)
    {
        static std::unordered_map<const ITexture*, PictureBox> boxes;
        if(const auto it = boxes.find(&texture); it != boxes.end())
            return it->second;
        const Extent extent = texture.getSize();
        PictureBox box{PointF(extent) / 2.f, PointF(extent)};
        if(const auto* bitmap = dynamic_cast<const libsiedler2::ArchivItem_BitmapBase*>(&texture))
        {
            Position low(bitmap->getWidth(), bitmap->getHeight()), high(-1, -1);
            for(uint16_t y = 0; y < bitmap->getHeight(); y++)
            {
                for(uint16_t x = 0; x < bitmap->getWidth(); x++)
                {
                    if(bitmap->getPixel(x, y).getAlpha() == 0)
                        continue;
                    low = Position(std::min<int>(low.x, x), std::min<int>(low.y, y));
                    high = Position(std::max<int>(high.x, x), std::max<int>(high.y, y));
                }
            }
            if(high.x >= low.x)
            {
                const PointF size(static_cast<float>(high.x - low.x + 1), static_cast<float>(high.y - low.y + 1));
                box = PictureBox{PointF(low) + size / 2.f, size};
            }
        }
        boxes.emplace(&texture, box);
        return box;
    }

    /// A picture of the game whose visible part fills size, centred on centre, in its colours times color
    void drawPicture(ITexture* texture, const PointF& centre, const float size, const unsigned color)
    {
        if(!texture || texture->getSize().x == 0 || texture->getSize().y == 0)
            return;
        const PicturePlace place = placePicture(getPictureBox(*texture), centre, size);
        glPushMatrix();
        glTranslatef(place.topLeft.x, place.topLeft.y, 0.f);
        glScalef(place.scale, place.scale, 1.f);
        // (a picture is drawn with its origin at the point given)
        texture->drawFull(texture->getOrigin(), color);
        glPopMatrix();
    }

    /// A patch of land engraved: a rhombus of a node with two furrows across it
    void drawLand(const PointF& centre, const float size, const float width)
    {
        const float hx = size / 2.f, hy = size / 3.f;
        const uiTokens::Rgba color = uiTokens::ORNAMENT;
        uiPainter::line(centre.x - hx, centre.y, centre.x, centre.y - hy, width, color);
        uiPainter::line(centre.x, centre.y - hy, centre.x + hx, centre.y, width, color);
        uiPainter::line(centre.x + hx, centre.y, centre.x, centre.y + hy, width, color);
        uiPainter::line(centre.x, centre.y + hy, centre.x - hx, centre.y, width, color);
        for(const float share : {-0.33f, 0.33f})
            uiPainter::line(centre.x - (hx / 2.f) + (share * hx), centre.y - (hy / 2.f) - (share * hy),
                            centre.x + (hx / 2.f) + (share * hx), centre.y + (hy / 2.f) - (share * hy), width, color);
    }

    void drawSymbol(const Symbol& symbol, const std::optional<Job>& job, const PointF& centre, const float width)
    {
        const float half = width / 2.f;
        const uiPainter::RectF disc(centre.x - half, centre.y - half, centre.x + half, centre.y + half);
        uiPainter::fillRoundRect(disc, half, uiTokens::INK);
        uiPainter::strokeRoundRect(disc, half, width * RING_SHARE, uiTokens::ORNAMENT);
        const float picture = width * PICTURE_SHARE;
        constexpr uiTokens::Rgba ornament = uiTokens::ORNAMENT;
        constexpr unsigned bronze = makeColor(ornament.a, ornament.r, ornament.g, ornament.b);
        switch(symbol.cause)
        {
            case Cause::MissingGood:
                if(symbol.good)
                    drawPicture(LOADER.getWareTex(*symbol.good), centre, picture, 0xFFFFFFFFu);
                break;
            case Cause::NoWorker:
                if(job)
                    drawPicture(LOADER.getJobTex(*job), centre, picture, bronze);
                break;
            case Cause::NoLand: drawLand(centre, picture, width * RING_SHARE); break;
            case Cause::NoResources:
                if(symbol.good)
                    drawPicture(LOADER.getWareTex(*symbol.good), centre, picture, bronze);
                break;
        }
        const float reach = half * std::sqrt(0.5f);
        uiPainter::line(centre.x - reach, centre.y + reach, centre.x + reach, centre.y - reach, width * STROKE_SHARE,
                        LACK);
    }
} // namespace

Need getNeed(const BuildingType type)
{
    switch(type)
    {
        case BuildingType::Forester:
        case BuildingType::Farm:
        case BuildingType::Charburner:
        case BuildingType::Vineyard: return Need::Land;
        case BuildingType::Woodcutter:
        case BuildingType::Quarry:
        case BuildingType::Fishery:
        case BuildingType::CoalMine:
        case BuildingType::IronMine:
        case BuildingType::GoldMine:
        case BuildingType::GraniteMine:
        case BuildingType::Well: return Need::Resources;
        default: return Need::Nothing;
    }
}

std::optional<GoodType> getResourceGood(const BuildingType type)
{
    switch(type)
    {
        case BuildingType::Woodcutter: return GoodType::Wood;
        case BuildingType::Quarry:
        case BuildingType::GraniteMine: return GoodType::Stones;
        case BuildingType::Fishery: return GoodType::Fish;
        case BuildingType::CoalMine: return GoodType::Coal;
        case BuildingType::IronMine: return GoodType::IronOre;
        case BuildingType::GoldMine: return GoodType::Gold;
        case BuildingType::Well: return GoodType::Water;
        default: return std::nullopt;
    }
}

std::string getText(const Symbol& symbol, const BuildingType type)
{
    switch(symbol.cause)
    {
        case Cause::MissingGood:
            RTTR_Assert(symbol.good);
            return helpers::format(_("Missing: %1%"), _(WARE_NAMES[*symbol.good]));
        case Cause::NoWorker:
        {
            const helpers::OptionalEnum<Job> job = BLD_WORK_DESC[type].job;
            if(!job)
                return _("No worker");
            return helpers::format(_("No worker (%1%)"), _(JOB_NAMES[*job]));
        }
        case Cause::NoLand: return _(getNoLandText(type));
        case Cause::NoResources: return _(getNoResourcesText(type));
    }
    RTTR_Assert(false);
    return {};
}

std::optional<size_t> getSymbolAt(const std::vector<PointF>& places, const float width, const PointF& pos)
{
    const float half = width / 2.f;
    for(size_t i = 0; i < places.size(); i++)
    {
        const PointF d = pos - places[i];
        if(d.x * d.x + d.y * d.y <= half * half)
            return i;
    }
    return std::nullopt;
}

std::vector<Symbol> getSymbols(const Facts& facts, const unsigned belowPercent)
{
    if(facts.productivity >= belowPercent || facts.isProductionStopped)
        return {};
    if(!facts.hasWorker)
        return {Symbol{Cause::NoWorker, std::nullopt}};
    if(!facts.isWorkerHome)
        return {};
    if(facts.hasWork && !*facts.hasWork)
    {
        if(getNeed(facts.type) == Need::Land)
            return {Symbol{Cause::NoLand, std::nullopt}};
        return {Symbol{Cause::NoResources, getResourceGood(facts.type)}};
    }
    std::vector<Symbol> symbols;
    if(facts.isWaitingForGoods)
    {
        for(const GoodType good : facts.missingGoods)
            symbols.push_back(Symbol{Cause::MissingGood, good});
    }
    return symbols;
}

Facts getFacts(const GameWorldBase& world, const nobUsual& building)
{
    Facts facts;
    facts.type = building.getBuildingType();
    facts.productivity = building.getProductivity();
    facts.isProductionStopped = building.isProductionDisabled();
    const nofBuildingWorker* worker = building.getWorker();
    facts.hasWorker = worker != nullptr;
    facts.isWorkerHome = building.hasWorker();
    if(!worker || !facts.isWorkerHome)
        return facts;
    facts.isWaitingForGoods = worker->getState() == nofBuildingWorker::State::WaitingForWaresOrProductionStopped;
    if(facts.isWaitingForGoods)
        facts.missingGoods = getMissingGoods(building);
    facts.hasWork = getHasWork(world, building, *worker);
    return facts;
}

unsigned getBelowPercent()
{
    return static_cast<unsigned>(reg::value(reg::Key::far_view_workshop_cause_below_percent));
}

void beginFrame()
{
    frameRows().clear();
    hoveredText().clear();
}

void add(const GameWorldBase& world, const unsigned viewerId, const nobUsual& building, const PointF& top)
{
    // (what others own is no business of the viewer)
    if(building.getPlayer() != viewerId)
        return;
    const unsigned belowPercent = getBelowPercent();
    const unsigned productivity = building.getProductivity();
    std::vector<Symbol> symbols;
    if(belowPercent > 0 && productivity < belowPercent)
    {
        const unsigned gf = world.getEvMgr().getCurrentGF();
        auto& cache = kept();
        auto it = cache.find(building.getObjId());
        if(it == cache.end() || gf < it->second.gf || gf - it->second.gf >= REREAD_GF)
        {
            if(cache.size() >= MAX_KEPT)
                cache.clear();
            it =
              cache.insert_or_assign(building.getObjId(), Kept{gf, getSymbols(getFacts(world, building), belowPercent)})
                .first;
        }
        symbols = it->second.symbols;
    }
    const helpers::OptionalEnum<Job> job = BLD_WORK_DESC[building.getBuildingType()].job;
    frameRows().push_back(
      Row{top, productivity, symbols, building.getBuildingType(), job ? std::optional<Job>(*job) : std::nullopt});
}

unsigned getNumShown()
{
    return static_cast<unsigned>(frameRows().size());
}

std::vector<PointF> getPlaces(const PointF& top, const unsigned count, const float width, const float step)
{
    std::vector<PointF> places;
    if(count == 0)
        return places;
    const float rowWidth = width + step * static_cast<float>(count - 1);
    float x = top.x - (rowWidth / 2.f) + (width / 2.f);
    for(unsigned i = 0; i < count; i++, x += step)
        places.emplace_back(x, top.y);
    return places;
}

PicturePlace placePicture(const PictureBox& box, const PointF& centre, const float size)
{
    RTTR_Assert(box.size.x > 0.f && box.size.y > 0.f);
    const float scale = size / std::max(box.size.x, box.size.y);
    return PicturePlace{scale, centre - box.middle * scale};
}

PointF getRoof(const noBaseBuilding& building, const PointF& pos)
{
    const ITexture* texture = LOADER.getBuildingTex(building.getNation(), building.getBuildingType());
    if(!texture || texture->getSize().x == 0 || texture->getSize().y == 0)
        return pos;
    const PictureBox box = getPictureBox(*texture);
    return pos - PointF(texture->getOrigin()) + box.middle - PointF(0.f, box.size.y / 2.f);
}

float getSymbolWidth(const float perPixel)
{
    return std::min(static_cast<float>(reg::value(reg::Key::far_view_workshop_cause_px)) * perPixel, MAX_SYMBOL_WIDTH);
}

void draw(const frame::FrameContext& context, const PointF& mouse)
{
    if(!showsEconomyPlan() || frameRows().empty() || !mapLook::isGlowing(context))
        return;
    const float width = getSymbolWidth(workshops::getWorldPxPerInterfacePx(context));
    const float screenPerWorld = context.world.zoom * context.world.screenPerView;
    for(const Row& row : frameRows())
    {
        const PointF foot(row.top.x, row.top.y - LIFT);
        gauge::draw(row.productivity, foot, screenPerWorld);
        const PointF middle(foot.x, foot.y - gauge::HEIGHT - GAP - (width / 2.f));
        const std::vector<PointF> places =
          getPlaces(middle, static_cast<unsigned>(row.symbols.size()), width, width + GAP);
        for(unsigned i = 0; i < places.size(); i++)
            drawSymbol(row.symbols[i], row.job, places[i], width);
        if(const std::optional<size_t> hovered = getSymbolAt(places, width, mouse))
            hoveredText() = getText(row.symbols[*hovered], row.type);
    }
}

void drawTooltip()
{
    const Position mouse = VIDEODRIVER.getMousePos();
    // (the windows of the views and those of the game cover the map)
    if(hoveredText().empty() || switcher::isOverWindow(mouse) || WINDOWMANAGER.findWindowAtPos(mouse))
        return;
    panels::drawTooltip(hoveredText());
}

} // namespace graphicsMod::farView::workshopCauses
