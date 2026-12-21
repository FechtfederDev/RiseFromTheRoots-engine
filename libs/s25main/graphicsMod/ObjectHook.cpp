// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/ObjectHook.h"
#include "EventManager.h"
#include "FoWObject.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "TerrainRenderer.h"
#include "buildings/noBuilding.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofWorkman.h"
#include "graphicsMod/EffectBatch.h"
#include "graphicsMod/FarViewHooks.h"
#include "graphicsMod/Fire.h"
#include "graphicsMod/FloatingAid.h"
#include "graphicsMod/GameTime.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ShipWake.h"
#include "graphicsMod/SignLayer.h"
#include "graphicsMod/Smoke.h"
#include "graphicsMod/SpriteBatch.h"
#include "graphicsMod/SpriteHook.h"
#include "graphicsMod/ViewVisibility.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/farview/FarViewGame.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/terrain/GroundPatches.h"
#include "hd/HdAssets.h"
#include "helpers/Range.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glSmartBitmap.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noBase.h"
#include "nodeObjs/noCoordBase.h"
#include "nodeObjs/noFire.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noShip.h"
#include "nodeObjs/noStaticObject.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/GO_Type.h"
#include "gameData/MapConsts.h"
#include "s25util/colors.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <typeinfo>

namespace graphicsMod::objectHook {

namespace {
    const frame::FrameContext& frameContext() { return frame::current(); }

    /// Steps of the animation of a fire per step of the original, for the fraction of its frame (fire::Renderer::draw)
    constexpr unsigned FIRE_FRAME_STEPS = 16;
    /// Fractions of a step of the work animation of the miller for the turn of the sails (millSails)
    constexpr unsigned MILL_STEP_FRACTIONS = 64;

    /// Nodes the strips of the G-buffer margin reach beyond the sprites: one for the remainder of the division, one
    /// for the shift of the nodes (odd rows by half a node, walking figures by up to a node)
    constexpr int MARGIN_EXTRA_NODES = 2;

    /// The effects of the mod that replace sprites of the original in the object drawn now (one node object at a
    /// time): the smoke sprites of working buildings and charcoal piles become rendered plumes, the fire sprites of a
    /// noFire the charred heap the rendered fire burns on (or the burning sprite without its dark smoke). Owns the
    /// renderers of smoke and fire, released with the GL context.
    class ObjectEffects final : public spriteHook::Replacement
    {
    public:
        /// Before the objects of an image (the sprites of the original are looked up again on first use)
        void beginObjects() { haveSprites_ = false; }
        /// The object at its node smokes: plume number n of it gets the seed smoke::getSeed(pt.x, pt.y, n)
        void beginSmoke(const MapPoint pt)
        {
            RTTR_Assert(!fire_); // after endObject of a fire
            lookUpSprites();
            fire_ = nullptr;
            pt_ = pt;
            numPlumes_ = 0;
        }
        /// The fire burns (fire::Renderer::isActive)
        void beginFire(const GameWorldBase& world, const noFire& fire, const DrawPoint& pos)
        {
            RTTR_Assert(!fire_); // fires do not nest
            lookUpSprites();
            world_ = &world;
            fire_ = &fire;
            pt_ = fire.getPos();
            pos_ = pos;
        }
        /// After the object (its sprites are not replaced anymore): the flames of the fire on its heap, if isDrawn
        void endObject(const bool isDrawn)
        {
            if(!fire_)
                return;
            if(!isDrawn)
            {
                fire_ = nullptr;
                return;
            }
            const unsigned duration = fire_->getAnimationDuration();
            const unsigned progress = GAMECLIENT.interpolate(duration, fire_->getDeadEvent());
            const float frame =
              static_cast<float>(GAMECLIENT.interpolate(duration * FIRE_FRAME_STEPS, fire_->getDeadEvent()))
              / static_cast<float>(FIRE_FRAME_STEPS);
            fireRenderer_.draw(frameContext(), smokeRenderer_, pos_, fire_->IsBig(), progress, duration, frame,
                               fire::getSeed(pt_.x, pt_.y), fire::countNeighbours(*world_, pt_));
            fire_ = nullptr;
        }

        bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned /*color*/) override
        {
            const ITexture* texture = &bmp;
            if(!fire_)
            {
                const auto it = std::find(smoke_.begin(), smoke_.end(), texture);
                if(it == smoke_.end())
                    return false;
                const auto type = static_cast<unsigned>(it - smoke_.begin()) / smoke::SMOKE_FRAMES + 1u;
                return smokeRenderer_.draw(frameContext(), origin, type, smoke::getSeed(pt_.x, pt_.y, numPlumes_++));
            }
            // The dark smoke of the fire is left out (the rendered fire has its plume)
            if(std::find(fireSmoke_.begin(), fireSmoke_.end(), texture) != fireSmoke_.end())
                return true;
            const auto it = std::find(flames_.begin(), flames_.end(), texture);
            if(it == flames_.end() || fireRenderer_.drawsSprites(frameContext()))
                return false;
            // The charred heap instead of the burning one
            const bool big = static_cast<unsigned>(it - flames_.begin()) >= fire::MASK_FRAMES;
            LOADER.getMapTexture(fire::RUBBLE_SPRITE + (big ? 1u : 0u))->drawFull(origin);
            return true;
        }

        /// The fire is drawn by the rendered fire instead of its sprites
        bool isFireActive() { return fireRenderer_.isActive(frameContext()); }
        /// Number of plumes drawn so far instead of smoke sprites (smoke::Renderer::getDrawCount)
        unsigned getPlumeCount() const { return smokeRenderer_.getDrawCount(); }
        smoke::Stats takeSmokeStats() { return smokeRenderer_.takeStats(); }
        fire::Stats takeFireStats() { return fireRenderer_.takeStats(); }
        /// The GL context goes away: the renderers delete their GL objects (if it is still current)
        void releaseGl() noexcept
        {
            smokeRenderer_.release();
            fireRenderer_.release();
        }

    private:
        void lookUpSprites()
        {
            if(haveSprites_)
                return;
            for(unsigned i = 0; i < smoke_.size(); i++)
                smoke_[i] = LOADER.getMapTexture(smoke::SMOKE_SPRITE + smoke::SMOKE_FRAMES + i);
            for(unsigned i = 0; i < flames_.size(); i++)
            {
                flames_[i] = LOADER.getMapTexture(fire::FIRE_SPRITE + i);
                fireSmoke_[i] = LOADER.getMapTexture(fire::FIRE_SMOKE_SPRITE + i);
            }
            haveSprites_ = true;
        }

        bool haveSprites_ = false;
        /// Smoke sprites of the types 1..NUM_SMOKE_TYPES, the burning heaps and their dark smoke (small, then big fire)
        std::array<const ITexture*, smoke::NUM_SMOKE_TYPES * smoke::SMOKE_FRAMES> smoke_{};
        std::array<const ITexture*, 2 * fire::MASK_FRAMES> flames_{}, fireSmoke_{};
        MapPoint pt_;
        unsigned numPlumes_ = 0;
        const GameWorldBase* world_ = nullptr;
        /// The fire drawn now, nullptr: smoke
        const noFire* fire_ = nullptr;
        DrawPoint pos_;
        smoke::Renderer smokeRenderer_;
        fire::Renderer fireRenderer_;
    };

    /// What the hook keeps from image to image: the effects that replace sprites, the cast shadows of the objects,
    /// their ground patches and the signs between them, released with the GL context
    struct HookState
    {
        ObjectEffects effects;
        castShadow::Renderer castShadows;
        groundPatches::Patches groundPatches;
        signLayer::Renderer signs;
        /// Hands the sprites drawn to the cast shadows and the signs from beginObjects to endObjects
        std::optional<spriteHook::RendererScope> spriteRenderers;
    };

    HookState& hookState()
    {
        static HookState s;
        static const bool registered = (glContext::addReleaser([](bool /*contextCurrent*/) noexcept {
                                            s.effects.releaseGl();
                                            s.castShadows.release();
                                            s.groundPatches.releaseGl();
                                            s.signs.releaseGl();
                                        }),
                                        true);
        (void)registered;
        return s;
    }
    ObjectEffects& objectEffects() { return hookState().effects; }
    castShadow::Renderer& castShadows() { return hookState().castShadows; }

    /// Number of HD variants of the trees in the image drawn now (set by beginObjects), 1: none or switched off
    unsigned numTreeVariants = 1;
    /// The decoration of the map shows the HD variants of its nodes in the image drawn now (set by beginObjects)
    bool decoVariants = false;

    /// The highest number of HD variants of a sprite of the trees (hdAssets::getNumVariants). The variant of a tree
    /// stays the same in all its states; a tree type with fewer variants than this shows variant 0 for the others.
    unsigned countTreeVariants()
    {
        if(!hdAssets::isActive() || !hdAssets::areVariantsShown())
            return 1;
        unsigned result = 1;
        for(unsigned type = 0; type < LOADER.tree_cache.size(); type++)
        {
            for(const glSmartBitmap& sprite : LOADER.tree_cache[type])
                result = std::max(result, hdAssets::getNumVariants(sprite));
        }
        return result;
    }

    /// The ground patches of the objects of the image drawn now are on the ground, the objects draw their bodies (set
    /// by beginObjects)
    bool patchesMerged = false;

    /// Node objects of a building (noBuilding)
    bool isBuilding(const GO_Type type)
    {
        switch(type)
        {
            case GO_Type::NobHq:
            case GO_Type::NobMilitary:
            case GO_Type::NobStorehouse:
            case GO_Type::NobUsual:
            case GO_Type::NobShipyard:
            case GO_Type::NobHarborbuilding: return true;
            default: return false;
        }
    }

    /// Node objects that may draw sprites with a ground patch (hdAssets::DirectTexture::patch,
    /// hdAssets::Texture::patch): those lying on the ground (charcoal piles, their ashes, the decoration of the map)
    /// and the buildings (the sand under a building in the desert style). The ground pass asks only them, not every
    /// tree or figure.
    bool mayHaveGroundPatch(const noBase& obj)
    {
        switch(obj.getGOT())
        {
            case GO_Type::Charburnerpile:
            case GO_Type::Staticobject:
            case GO_Type::Envobject: return true;
            default: return isBuilding(obj.getGOT());
        }
    }

    /// Draws what of the node object may have a ground patch: of a building its image only (not its smoke, signs and
    /// flags), of the others everything
    void drawForGroundPatch(noBase& obj, const DrawPoint& pos)
    {
        if(isBuilding(obj.getGOT()))
            static_cast<const noBuilding&>(obj).drawBaseBuilding(pos);
        else
            obj.draw(pos);
    }

    /// The decoration of the map and granite show the variant of their node among their own variants
    bool takesNodeVariant(const noBase& obj)
    {
        return decoVariants
               && (obj.getGOT() == GO_Type::Envobject || obj.getGOT() == GO_Type::Staticobject
                   || obj.getGOT() == GO_Type::Granite);
    }

    /// The node object gets its ground patch drawn before the objects: switch on, it may have one and the far view
    /// does not leave it out
    bool drawsGroundPatch(const noBase& obj)
    {
        return mayHaveGroundPatch(obj)
               && !farView::hidesObject(frameContext(), captureMask::layerOf(obj), obj.getGOT());
    }

    /// Draws the ground patches of the visible objects of the view onto the ground drawn so far, as GameWorldView
    /// draws the objects. False if they are not drawn (switch off, no HD graphics with patches, no sprite batch):
    /// then the objects draw whole.
    bool drawGroundPatches(const GameWorldView& view)
    {
        if(reg::value(reg::Key::ground_patch_merge) == 0 || !hdAssets::isActive()
           || hdAssets::getNumGroundPatches() == 0)
            return false;
        groundPatches::Patches& patches = hookState().groundPatches;
        patches.clear();
        {
            const spriteHook::PatchScope collect(patches);
            const GameWorldViewer& viewer = view.getViewer();
            const GameWorldBase& world = view.getWorld();
            const TerrainRenderer& terrainRenderer = viewer.getTerrainRenderer();
            const Position firstPt = view.getFirstPt();
            const Position lastPt = view.getLastPt();
            for(const int y : helpers::range(firstPt.y, lastPt.y + 1))
            {
                for(const int x : helpers::range(firstPt.x, lastPt.x + 1))
                {
                    Position curOffset;
                    const MapPoint pt = terrainRenderer.convertCoords(Position(x, y), &curOffset);
                    noBase* obj = world.getNode(pt).obj;
                    if(!obj || !drawsGroundPatch(*obj) || viewVisibility::get(viewer, pt) != Visibility::Visible)
                        continue;
                    std::optional<hdAssets::NodeVariantScope> variant;
                    if(takesNodeVariant(*obj))
                        variant.emplace(pt);
                    patches.setShade(wallLight::groundShade(world.getNode(pt).shadow));
                    drawForGroundPatch(*obj, world.getNodePos(pt) - view.getOffset() + curOffset);
                }
            }
        }
        return patches.draw(frameContext(), PointF(view.getOffset()));
    }

    /// Trees counted by the image (noTree::queryDrawCounter, for the bird sounds) while the mask pass draws the objects
    /// again: they do not count twice
    std::optional<unsigned short> treesOfImage;

    /// dynamic_cast<const T*>(&obj), but whether the dynamic type derives from T is kept per type (its type_info): the
    /// cast compares type names across the libraries (strcmp) on every call, for each figure in every frame
    template<typename T>
    const T* castByType(const noBase& obj)
    {
        struct Slot
        {
            const std::type_info* type = nullptr;
            bool derived = false;
        };
        static std::array<Slot, 256> slots;
        const std::type_info* type = &typeid(obj);
        // (a slot taken by another type is asked again, the answer is always that of the cast)
        Slot& slot = slots[(reinterpret_cast<std::uintptr_t>(type) >> 4) % slots.size()];
        if(slot.type != type)
            slot = {type, dynamic_cast<const T*>(&obj) != nullptr};
        return slot.derived ? static_cast<const T*>(&obj) : nullptr;
    }

    /// Step to the neighbour in the direction dir on the screen (world pixels)
    PointF screenStep(const Direction dir)
    {
        switch(dir)
        {
            case Direction::West: return PointF(-TR_W, 0.f);
            case Direction::NorthWest: return PointF(-TR_W / 2.f, -TR_H);
            case Direction::NorthEast: return PointF(TR_W / 2.f, -TR_H);
            case Direction::East: return PointF(TR_W, 0.f);
            case Direction::SouthEast: return PointF(TR_W / 2.f, TR_H);
            case Direction::SouthWest: return PointF(-TR_W / 2.f, TR_H);
        }
        return PointF(TR_W, 0.f);
    }

    /// View, camera and game frame of the objects drawn now (the object list is drawn only for the same)
    objectList::Key keyOf(const GameWorldView& view)
    {
        objectList::Key key;
        key.view = &view;
        key.offset = view.getOffset();
        key.firstPt = view.getFirstPt();
        key.lastPt = view.getLastPt();
        key.size = view.getSize();
        key.zoom = view.getEffectiveZoomFactor();
        key.gf = view.getWorld().getEvMgr().getCurrentGF();
        return key;
    }

    /// The sprite of the catapult house of a nation: the catapult on its roof is an attachment on it
    const glSmartBitmap& getCatapultHouse(const Nation nation)
    {
        return LOADER.building_cache[nation][BuildingType::Catapult].building;
    }

    /// The image of the building on node pt (a figure standing there: the worker at work in it), nullptr if there is
    /// none
    const glSmartBitmap* getBuildingImageAt(const GameWorldBase& world, const MapPoint pt)
    {
        if(!pt.isValid())
            return nullptr;
        const noBase* obj = world.getNO(pt);
        if(!obj || obj->getType() != NodalObjectType::Building)
            return nullptr;
        return dynamic_cast<const glSmartBitmap*>(&checkedCast<const noBuilding*>(obj)->getBuildingImage());
    }

    /// A fire drawn by the rendered fire instead of its sprites
    bool isRenderedFire(const noBase& obj) { return obj.getGOT() == GO_Type::Fire && objectEffects().isFireActive(); }

    /// Node objects drawing other sprites in the image than in the mask (the features are off there): the rendered
    /// fire. Smoke instead of a sprite shows in the count of plumes (NodeScope).
    bool drawsOtherInMask(const noBase& obj) { return isRenderedFire(obj); }

    /// Node objects that can draw smoke from a shader instead of their smoke sprites
    bool canSmoke(const noBase& obj)
    {
        return (obj.getGOT() == GO_Type::NobUsual || obj.getGOT() == GO_Type::Charburnerpile)
               && smoke::isShown(frameContext());
    }

    /// Mask layer of a figure: workers inside a building drawing its animations (mill sails, catapult, ...) belong to
    /// the building
    captureMask::Layer figureLayer(const noBase& figure)
    {
        if(const auto* worker = castByType<nofBuildingWorker>(figure))
        {
            using State = nofBuildingWorker::State;
            const State state = worker->getState();
            if((state == State::Work && castByType<nofWorkman>(figure)) || state == State::CatapultTargetBuilding
               || state == State::CatapultBackoff)
                return captureMask::Layer::Building;
        }
        return captureMask::layerOf(figure);
    }

    /// The scope of a node object in the mask pass whose sprites all come from the object list: only what the listed
    /// sprites read (spriteHook::drawListed), the mask layer and the node of the wall light and of the G-buffer
    class ListedNodeScope
    {
    public:
        ListedNodeScope(const GameWorldBase& world, const MapPoint pt, const DrawPoint& pos, const noBase& obj)
            : maskLayer_(captureMask::layerOf(obj)), wallLight_(frameContext(), world, pt, static_cast<float>(pos.y)),
              gbuffer_(world, pt, static_cast<float>(pos.y))
        {}

    private:
        captureMask::ScopedLayer maskLayer_;
        wallLight::NodeScope wallLight_;
        gbuffer::NodeScope gbuffer_;
    };

    /// The scope of a figure in the mask pass whose sprites all come from the object list (as ListedNodeScope)
    class ListedFigureScope
    {
    public:
        ListedFigureScope(const GameWorldBase& world, const noBase& figure, const DrawPoint& pos, const MapPoint pt)
            : maskLayer_(figureLayer(figure)), gbuffer_(frameContext(), world, figure, pos, pt)
        {}

    private:
        captureMask::ScopedLayer maskLayer_;
        gbuffer::FigureScope gbuffer_;
    };

    /// The scope of the list entry needs nothing of the object hook but what its listed sprites read: nothing in it is
    /// drawn again, and the far view does not observe the objects (it does in the mask pass too)
    bool drawsOnlyListed(const objectList::Entry& scope)
    {
        return !scope.holdsRedraw && !mapLook::isGlowing(frameContext());
    }

    /// The object list is drawn in a batch of the mask pass (captureMask::beginBatch)
    bool listBatched = false;

    /// Draws the object list from entry i in the scopes it was recorded in, up to the end of the scope open at i
    size_t drawList(const std::vector<objectList::Entry>& list, size_t i)
    {
        using objectList::Kind;
        while(i < list.size())
        {
            const objectList::Entry& e = list[i++];
            switch(e.kind)
            {
                case Kind::End: return i;
                case Kind::Sprite: spriteHook::drawListed(e); break;
                case Kind::Redraw:
                {
                    // As GameWorldView draws the object (drawObject, drawFigures, the fog of war), from client arrays,
                    // after what the batch of the mask pass collected so far
                    captureMask::flushBatch();
                    objectList::unbindData();
                    RTTR_Assert(e.world && (e.scope == Kind::Fow ? e.fow != nullptr : e.object != nullptr));
                    if(e.scope == Kind::Fow)
                    {
                        const FowScope scope(*e.world, *e.fow, e.pt, e.pos);
                        e.fow->draw(e.pos);
                    } else if(e.scope == Kind::Node)
                    {
                        const NodeScope scope(*e.world, e.pt, e.pos, *e.object);
                        e.object->draw(e.pos);
                    } else
                    {
                        const FigureScope scope(*e.world, *e.object, e.pos, e.pt);
                        e.object->draw(e.pos);
                    }
                    // (a batch takes the CPU copy of the arrays)
                    if(!listBatched)
                        objectList::bindData();
                    break;
                }
                case Kind::Node:
                {
                    RTTR_Assert(e.world && e.object);
                    if(drawsOnlyListed(e))
                    {
                        const ListedNodeScope scope(*e.world, e.pt, e.pos, *e.object);
                        i = drawList(list, i);
                    } else
                    {
                        const NodeScope scope(*e.world, e.pt, e.pos, *e.object);
                        i = drawList(list, i);
                    }
                    break;
                }
                case Kind::Figure:
                {
                    RTTR_Assert(e.world && e.object);
                    if(drawsOnlyListed(e))
                    {
                        const ListedFigureScope scope(*e.world, *e.object, e.pos, e.pt);
                        i = drawList(list, i);
                    } else
                    {
                        const FigureScope scope(*e.world, *e.object, e.pos, e.pt);
                        i = drawList(list, i);
                    }
                    break;
                }
                case Kind::Fow:
                {
                    RTTR_Assert(e.world && e.fow);
                    const FowScope scope(*e.world, *e.fow, e.pt, e.pos);
                    i = drawList(list, i);
                    break;
                }
                case Kind::Stone:
                {
                    RTTR_Assert(e.world != nullptr);
                    const StoneScope scope(*e.world, e.pt, e.pos, e.altitude);
                    i = drawList(list, i);
                    break;
                }
            }
        }
        return i;
    }
} // namespace

void observeShips(const GameWorldViewer& viewer, const Position& firstPt, const Position& lastPt)
{
    observeShips(viewer, firstPt, lastPt, gameTime::getSeconds());
}

void observeShips(const GameWorldViewer& viewer, const Position& firstPt, const Position& lastPt, const double now)
{
    if(static_cast<unsigned>(reg::value(reg::Key::water_wake)) == 0)
        return;
    shipWake::setView(PointF(static_cast<float>(firstPt.x * TR_W), static_cast<float>(firstPt.y * TR_H)),
                      PointF(static_cast<float>((lastPt.x - firstPt.x + 1) * TR_W),
                             static_cast<float>((lastPt.y - firstPt.y + 1) * TR_H)));
    const GameWorldBase& world = viewer.getWorld();
    for(unsigned player = 0; player < world.getNumPlayers(); player++)
    {
        for(const noShip* ship : world.getPlayer(player).getShips())
        {
            const bool sailing = ship->isMoving();
            const Direction dir = ship->getCurMoveDir();
            // (the node the ship is drawn with: the one it sails to when it sails up, else its own, see
            // GameWorldView::drawMovingFiguresFromBelow)
            const MapPoint drawnWith = sailing && (dir == Direction::NorthEast || dir == Direction::NorthWest) ?
                                         world.getNeighbour(ship->getPos(), dir) :
                                         ship->getPos();
            if(viewer.getVisibility(drawnWith) != Visibility::Visible)
                continue;
            PointF at(world.getNodePos(ship->getPos()));
            if(sailing)
                at += PointF(ship->calcWalkingRelative());
            const PointF step = screenStep(dir);
            shipWake::observeShip(ship->getObjId(), at, sailing, step / std::sqrt(step.x * step.x + step.y * step.y),
                                  now);
        }
    }
}

bool beginObjects(const GameWorldView& view)
{
    hdAssets::setVariantsShown(reg::value(reg::Key::hd_variants) != 0);
    numTreeVariants = countTreeVariants();
    decoVariants = hdAssets::isActive() && hdAssets::areVariantsShown();
    // The ground patches onto the ground, before the objects cast their shadows onto it
    patchesMerged = !captureMask::isActive() && drawGroundPatches(view);
    {
        // The objects cast their own shadows onto the ground drawn so far
        const frameProfile::Scope profileShadow(frameProfile::Shadow);
        castShadows().beginObjects(frameContext());
    }
    hookState().spriteRenderers.emplace(castShadows(), captureMask::isActive() ? nullptr : &hookState().signs);
    objectEffects().beginObjects();
    mapLook::beginObjects(frameContext(), view.getOffset());
    const GameWorldBase& world = view.getWorld();
    forestWind::beginImage(hdAssets::isActive(), world.getWidth(), world.getHeight());
    const objectList::Key key = keyOf(view);
    if(captureMask::isActive())
        treesOfImage = noTree::queryDrawCounter();
    else
    {
        objectList::beginImage(key);
        hookState().signs.begin();
        effectBatch::begin();
        // (fire and smoke stay out of the shadows of other objects)
        effectBatch::setCover(castShadows().getEffectCover());
        // The sprites from one buffer object, with HD graphics or the look shown (the original draws them one by one)
        if(hdAssets::isActive() || frameContext().isLookShown())
            spriteBatch::begin();
        return true;
    }
    // (the ground only: neither the list nor the objects of the world)
    if(frameContext().maskGroundOnly)
        return false;
    if(!objectList::isUsable(key))
        return true;
    // In a batch the sprites are collected from the CPU copy of the list, else drawn from its buffer object
    RTTR_Assert(!listBatched);
    listBatched = captureMask::beginBatch();
    if(!listBatched)
        objectList::bindData();
    drawList(objectList::entries(), 0);
    if(listBatched)
        captureMask::endBatch();
    objectList::unbindData();
    listBatched = false;
    return false;
}

void endObjects()
{
    patchesMerged = false;
    // (the sprites, the rendered fire and smoke before anything reads the image)
    spriteBatch::end();
    effectBatch::end();
    effectBatch::setCover(nullptr);
    objectList::endImage();
    {
        const frameProfile::Scope profileShadow(frameProfile::Shadow);
        castShadows().endObjects();
    }
    hookState().spriteRenderers.reset();
    // G-buffer: the bodies of the objects (in the mask pass with the G-buffer, else nothing)
    gbuffer::flushBodies();
    if(treesOfImage)
    {
        noTree::RestoreDrawCounter(*treesOfImage);
        treesOfImage.reset();
    }
}

void drawGBufferMargin(const GameWorldView& view)
{
    // (the trees of the strips are not counted for the bird sounds)
    const unsigned short trees = noTree::queryDrawCounter();
    // As GameWorldView::Draw: the same matrices, so the margin pass moves the projection only
    const hdAssets::WorldScope hdWorldScope;
    const float zoom = view.getEffectiveZoomFactor();
    const Extent size = view.getSize();
    PointF diff(0.f, 0.f);
    if(zoom != 1.f) //-V550
    {
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glScalef(zoom, zoom, 1);
        diff = PointF(size.x - size.x / zoom, size.y - size.y / zoom) / 2.f;
        glTranslatef(-diff.x, -diff.y, 0.f);
        glMatrixMode(GL_MODELVIEW);
    }
    glPushMatrix();
    const Position origin = view.getPos();
    glTranslatef(static_cast<GLfloat>(origin.x) / zoom, static_cast<GLfloat>(origin.y) / zoom, 0.0f);

    using gbuffer::Strip;
    using gbuffer::StripScope;
    const GameWorldViewer& gwv = view.getViewer();
    const GameWorldBase& world = view.getWorld();
    const TerrainRenderer& terrainRenderer = gwv.getTerrainRenderer();
    const Position firstPt = view.getFirstPt();
    const Position lastPt = view.getLastPt();
    const DrawPoint offset = view.getOffset();
    const auto nodes = gbuffer::getMarginNodes();
    const int columns = nodes[0], rows = nodes[1];
    RTTR_Assert(columns >= 0 && rows >= 0);
    // Nodes of the rows below the top can be raised into it by their altitude, sprites reach up and sideways
    const int maxRaise = static_cast<int>(gwv.getMaxNodeAltitude()) * HEIGHT_FACTOR;
    const int raisedRows = (gbuffer::SPRITE_UP + maxRaise) / TR_H + MARGIN_EXTRA_NODES;
    const int sideColumns = gbuffer::SPRITE_SIDE / TR_W + MARGIN_EXTRA_NODES;
    const int topLastRow = std::min(lastPt.y, firstPt.y + raisedRows);
    const int leftLastColumn = std::min(lastPt.x, firstPt.x + sideColumns);

    glPushMatrix();
    glTranslatef(static_cast<GLfloat>(-offset.x), static_cast<GLfloat>(-offset.y), 0.0f);
    {
        const StripScope left(Strip::Left);
        terrainRenderer.DrawGBufferHeights(firstPt, Position(leftLastColumn, lastPt.y));
    }
    {
        const StripScope top(Strip::Top);
        terrainRenderer.DrawGBufferHeights(firstPt, Position(lastPt.x, topLastRow));
    }
    glPopMatrix();

    // Objects of the visible nodes whose sprites can reach into the strip, row by row as Draw (each as
    // GameWorldView::drawObject: in a NodeScope)
    const auto drawNodes = [&](int lastRow, int lastColumn, auto&& reaches) {
        for(int y = firstPt.y - rows; y <= lastRow; ++y)
        {
            for(int x = firstPt.x - columns; x <= lastColumn; ++x)
            {
                Position curOffset;
                const MapPoint curPt = terrainRenderer.convertCoords(Position(x, y), &curOffset);
                const DrawPoint curPos = world.getNodePos(curPt) - offset + curOffset;
                if(!reaches(curPos) || gwv.getVisibility(curPt) != Visibility::Visible)
                    continue;
                noBase* obj = world.getNode(curPt).obj;
                if(!obj)
                    continue;
                const NodeScope objectScope(world, curPt, curPos, *obj);
                obj->draw(curPos);
            }
        }
    };
    {
        const StripScope top(Strip::Top);
        drawNodes(topLastRow, lastPt.x,
                  [&](const DrawPoint& pos) { return static_cast<float>(pos.y - gbuffer::SPRITE_UP) < diff.y; });
    }
    {
        const StripScope left(Strip::Left);
        drawNodes(lastPt.y, leftLastColumn,
                  [&](const DrawPoint& pos) { return static_cast<float>(pos.x - gbuffer::SPRITE_SIDE) < diff.x; });
    }

    glPopMatrix();
    if(zoom != 1.f) //-V550
    {
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
    }
    noTree::RestoreDrawCounter(trees);
}

smoke::Stats takeSmokeStats()
{
    return objectEffects().takeSmokeStats();
}

fire::Stats takeFireStats()
{
    return objectEffects().takeFireStats();
}

const castShadow::Renderer& getCastShadows()
{
    return castShadows();
}

void drawSigns()
{
    hookState().signs.draw();
}

NodeScope::NodeScope(const GameWorldBase& world, const MapPoint pt, const DrawPoint& pos, noBase& obj)
    : list_(objectList::Kind::Node, &world, &obj, nullptr, pt, pos, 0.f,
            objectList::isRecording() && drawsOtherInMask(obj)),
      maskLayer_(captureMask::layerOf(obj)), wallLight_(frameContext(), world, pt, static_cast<float>(pos.y)),
      gbuffer_(world, pt, static_cast<float>(pos.y)),
      highlight_(frameContext(), obj, pt, farViewHooks::getViewsState().workshops), flagWares_(frameContext(), obj),
      plumes_(objectList::isRecording() && canSmoke(obj) ? std::optional<unsigned>(objectEffects().getPlumeCount()) :
                                                           std::nullopt),
      isObjectDrawn_(!farView::hidesObject(frameContext(), captureMask::layerOf(obj), obj.getGOT())
                     || highlight_.isHighlighted())
{
    if(flagWares_.isActive())
        flagWaresLight_.emplace();
    // A tree shows the HD variant of its node in every state (swaying, growing, falling)
    if(numTreeVariants > 1 && obj.getGOT() == GO_Type::Tree)
        variant_.emplace(hdAssets::chooseVariant(pt, numTreeVariants));
    // The graphics of the decoration do not change with a state: each takes the variant of the node among its own.
    // Granite draws one graphic per stage: with as many variants in each, the node keeps its variant while it is hewn.
    else if(takesNodeVariant(obj))
        decoVariant_.emplace(pt);
    if(patchesMerged && isObjectDrawn_ && drawsGroundPatch(obj))
        patchBody_.emplace();
    if(obj.getGOT() == GO_Type::Tree)
        wind_.emplace(pt.x, pt.y);
    if(obj.getGOT() == GO_Type::Tree && treePace::isOn())
        pace_.emplace(pt);
    if(captureMask::layerOf(obj) == captureMask::Layer::Nature)
        lavaFoot_.emplace(world, pt);
    if(obj.getGOT() == GO_Type::NobUsual)
    {
        const auto& building = *checkedCast<const noBuilding*>(&obj);
        if(building.getBuildingType() == BuildingType::Catapult)
            attachment_.emplace(getCatapultHouse(building.getNation()));
    }
    if(canSmoke(obj))
    {
        objectEffects().beginSmoke(checkedCast<const noCoordBase*>(&obj)->getPos());
        effects_.emplace(objectEffects());
    } else if(isRenderedFire(obj))
    {
        objectEffects().beginFire(world, *checkedCast<const noFire*>(&obj), pos);
        effects_.emplace(objectEffects());
    }
    // The flags glow in the colour of their player in the map of the far view
    if(obj.getGOT() == GO_Type::Flag && farView::glowsFlags() && mapLook::isGlowing(frameContext()))
    {
        const unsigned color = world.getPlayer(checkedCast<const noFlag*>(&obj)->getPlayer()).color;
        mapLook::addFlag(frameContext(), static_cast<float>(pos.x), static_cast<float>(pos.y), color);
    }
    // The views of the far view add their spots for the own buildings of the viewer
    if(mapLook::isGlowing(frameContext()))
        farView::observeObject(frameContext(), farViewHooks::getViewsState().threads, world, obj, pos);
    if(!castShadows().isActive())
        return;
    if(captureMask::layerOf(obj) == captureMask::Layer::Nature)
        edge_.emplace(castShadows());
    // Cast shadows of the objects whose whole drawing casts with the foot of the node (their shadow bitmaps are left
    // out); fields lie on the ground and receive the shadows around
    switch(obj.getGOT())
    {
        case GO_Type::Buildingsite:
            // (sign, stone and wares too; the building stands on the lower edge of its body)
            caster_.emplace(castShadows(), pos, castShadow::Foot::Body);
            return;
        case GO_Type::Staticobject:
        case GO_Type::Envobject:
        {
            caster_.emplace(castShadows(), pos);
            const auto& deco = *checkedCast<const noStaticObject*>(&obj);
            if(castShadow::isDecoRock(deco.getItemFile(), deco.getItemID()))
            {
                rock_.emplace(castShadows());
            } else if(castShadow::getDecoLength() > 1.f)
                deco_.emplace(castShadows());
            return;
        }
        case GO_Type::Sign:
        case GO_Type::Disappearingmapenvobject:
        case GO_Type::Shipbuildingsite: caster_.emplace(castShadows(), pos); return;
        case GO_Type::Grainfield:
        case GO_Type::Grapefield: receiver_.emplace(castShadows()); return;
        case GO_Type::Granite: rock_.emplace(castShadows()); return;
        default: break;
    }
    // Buildings: their image stands on the lower edge of its body (also without a shadow bitmap of the original, the
    // Japanese bakery in winter); what else they draw keeps its own shadows
    // (only buildings are of this type: getType instead of a dynamic_cast for each object)
    if(obj.getType() == NodalObjectType::Building)
    {
        const auto* building = checkedCast<const noBuilding*>(&obj);
        if(const auto* image = dynamic_cast<const glSmartBitmap*>(&building->getBuildingImage()))
        {
            body_.emplace(castShadows(), *image, pos);
            facade_.emplace(castShadows(), *image, pos);
        }
        // (the sails of a mill, the pigs of a pig farm)
        ownShadow_.emplace(castShadows());
    }
}

NodeScope::~NodeScope()
{
    if(effects_)
    {
        effects_.reset();
        objectEffects().endObject(!unwind_.isUnwinding());
    }
    // Smoke from a shader instead of its sprite: the mask pass draws the object again (with the sprite)
    if(plumes_ && objectEffects().getPlumeCount() != *plumes_)
        objectList::addOtherDraw();
}

NodeScope::FlagWaresLight::FlagWaresLight() : scope_(*this) {}

bool NodeScope::FlagWaresLight::replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned /*color*/)
{
    farView::FlagWaresScope::lightWare(bmp, origin);
    return false;
}

FigureScope::FightSprites::FightSprites(farView::FightLight& fight) : fight_(fight), scope_(*this) {}

void FigureScope::FightSprites::onSprite(const unsigned playerColor, const spriteHook::Arrays* arrays,
                                         const GLsizei numVertices)
{
    fight_.onSprite(playerColor, arrays, numVertices);
}

FigureScope::TurningSails::TurningSails(const millSails::SailImages& images, const float workStep)
    : sails_(images, workStep), scope_(*this)
{}

bool FigureScope::TurningSails::replace(const glArchivItem_Bitmap& bmp, const Position& origin, const unsigned color)
{
    return sails_.replace(bmp, origin, color);
}

FigureScope::FigureScope(const GameWorldBase& world, noBase& figure, const DrawPoint& pos, const MapPoint pt)
    : list_(objectList::Kind::Figure, &world, &figure, nullptr, pt, pos), maskLayer_(figureLayer(figure)),
      gbuffer_(frameContext(), world, figure, pos, pt), carrier_(frameContext(), figure, pos),
      soldier_(frameContext(), figure, pos, pt),
      highlight_(frameContext(), figure, pt, farViewHooks::getViewsState().workshops)
{
    if(farView::FightLight* fight = soldier_.getFight())
        fightSprites_.emplace(*fight);
    if(castShadows().isActive())
    {
        ownShadow_.emplace(castShadows(),
                           figure.getGOT() == GO_Type::Ship ? castShadow::Foot::Hull : castShadow::Foot::Origin);
        if(const glSmartBitmap* image = getBuildingImageAt(world, pt))
            facade_.emplace(castShadows(), *image, pos);
    }
    if(figure.getGOT() == GO_Type::NofCatapultman)
    {
        using State = nofBuildingWorker::State;
        const auto& catapultMan = *checkedCast<const nofBuildingWorker*>(&figure);
        const State state = catapultMan.getState();
        if(state == State::CatapultTargetBuilding || state == State::CatapultBackoff)
            attachment_.emplace(getCatapultHouse(world.getPlayer(catapultMan.getPlayer()).nation));
    }
    if(figure.getGOT() != GO_Type::NofMiller || millSails::getStage() == 0 || !hdAssets::isActive())
        return;
    const auto& miller = *checkedCast<const nofBuildingWorker*>(&figure);
    if(miller.getState() == nofBuildingWorker::State::Work && miller.getCurrentEvent())
    {
        const unsigned step =
          GAMECLIENT.interpolate(millSails::WORK_STEPS * MILL_STEP_FRACTIONS, miller.getCurrentEvent());
        sails_.emplace(millSails::SailImages::of(world.getPlayer(miller.getPlayer()).nation),
                       static_cast<float>(step) / static_cast<float>(MILL_STEP_FRACTIONS));
    }
}

FowScope::FowScope(const GameWorldBase& world, const FOWObject& obj, const MapPoint pt, const DrawPoint& pos)
    : list_(objectList::Kind::Fow, &world, nullptr, &obj, pt, pos), maskLayer_(captureMask::layerOf(obj.getType())),
      wallLight_(frameContext(), world, pt, static_cast<float>(pos.y)), gbuffer_(world, pt, static_cast<float>(pos.y)),
      isObjectDrawn_(!farView::hidesObject(frameContext(), captureMask::layerOf(obj.getType())))
{
    if(numTreeVariants > 1 && obj.getType() == FoW_Type::Tree)
        variant_.emplace(hdAssets::chooseVariant(pt, numTreeVariants));
    // Granite keeps the variant of its node in the fog, as NodeScope gives it while it is visible
    else if(decoVariants && obj.getType() == FoW_Type::Granite)
        decoVariant_.emplace(pt);
    if(!castShadows().isActive())
        return;
    switch(obj.getType())
    {
        case FoW_Type::Building:
        case FoW_Type::Buildingsite:
            // (the building stands on the lower edge of its body; sign and stone of a site cast with it)
            caster_.emplace(castShadows(), pos, castShadow::Foot::Body);
            break;
        case FoW_Type::Tree: caster_.emplace(castShadows(), pos); break;
        case FoW_Type::Granite: rock_.emplace(castShadows()); break;
        default: break;
    }
}

BorderScope::BorderScope() : maskLayer_(captureMask::Layer::Border) {}

ConstructionAidScope::ConstructionAidScope(const MapPoint pt) : shadow_(castShadows()), floating_(pt) {}

ConstructionAidScope::FloatingSymbols::FloatingSymbols(const MapPoint pt) : pt_(pt), scope_(*this) {}

bool ConstructionAidScope::FloatingSymbols::replace(const glArchivItem_Bitmap& bmp, const Position& origin,
                                                    const unsigned color)
{
    const std::optional<floatingAid::Symbol> symbol = floatingAid::getSymbol(bmp, pt_, origin, color);
    if(!symbol)
        return false;
    // In an image of the world the symbol waits until the look is applied (signLayer); a mask leaves it out, it is
    // drawn over the image after the look, the world below it is the ground
    if(!captureMask::isActive())
    {
        for(const floatingAid::Layer* layer : {&symbol->shadow, &symbol->body})
            hookState().signs.add(layer->texture, floatingAid::getArrays(*layer));
    }
    return true;
}

StoneScope::StoneScope(const GameWorldBase& world, const MapPoint pt, const DrawPoint& foot, const float altitude)
    : list_(objectList::Kind::Stone, &world, nullptr, nullptr, pt, foot, altitude),
      gbuffer_(frameContext(), world, pt, foot, altitude)
{}

CatapultScope::CatapultScope() : maskLayer_(captureMask::Layer::Other) {}

} // namespace graphicsMod::objectHook
