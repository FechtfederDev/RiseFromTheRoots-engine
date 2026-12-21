// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CaptureMask.h"
#include "DrawPoint.h"
#include "Point.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include "gameTypes/MapCoordinates.h"
#include <glad/glad.h>
#include <cstdint>
#include <vector>

class FOWObject;
class GameWorldBase;
class noBase;

/// Object list of the mask pass (adapter): the image of the world records the objects it draws,
/// sprite by sprite, and the mask pass that follows in the same frame draws this list with flat ids instead of going
/// through the objects of the world a second time.
///
/// - Recorded: the scopes of the object hook (graphicsMod::objectHook, node objects, figures, objects in the fog of
///   war, boundary stones) and every sprite drawn in them through the sprite hook, with its texture, vertex arrays,
///   player color and mask layer, before the cast shadows leave out the shadow bitmaps of the original.
/// - Drawn again instead: objects that draw differently in the mask pass (smoke and fire from a shader in the image,
///   their sprites in the mask) and objects that draw something other than sprites (text). The mask pass draws them
///   as before, in their scope at their place in the list.
/// - Not usable (the mask pass goes through the objects as before): something other than sprites drawn outside of an
///   object or in a boundary stone, a sprite without vertex arrays, or another view, offset, zoom or game frame than
///   recorded.
///
/// Recorded only on request (request(), by the world look before its image and by the capture mode before an image
/// with mask): without a mask pass nothing is recorded. Display only, nothing of the game changes.
namespace graphicsMod::objectList {

enum class Kind : uint8_t
{
    Node,   ///< scope of a node object (objectHook::NodeScope), up to its End
    Figure, ///< scope of a figure (objectHook::FigureScope), up to its End
    Fow,    ///< scope of an object in the fog of war (objectHook::FowScope), up to its End
    Stone,  ///< scope of one boundary stone (objectHook::StoneScope), up to its End
    End,    ///< end of the innermost open scope
    Sprite, ///< a sprite (spriteHook::draw)
    Redraw  ///< a node object, figure or fog object drawn again in its scope (no End)
};

/// View, camera and game frame of a list: it is drawn only for the same
struct Key
{
    const void* view = nullptr;
    DrawPoint offset;
    Position firstPt, lastPt;
    Extent size;
    float zoom = 0.f;
    unsigned gf = 0;
    bool operator==(const Key& other) const
    {
        return view == other.view && offset == other.offset && firstPt == other.firstPt && lastPt == other.lastPt
               && size == other.size && zoom == other.zoom && gf == other.gf; //-V550
    }
};

/// One entry of the list. Scopes and redraws use the object fields, sprites the sprite fields.
struct Entry
{
    Kind kind;
    /// Scope and redraw: the kind of scope (a redraw keeps it)
    Kind scope = Kind::Node;
    // Scope: what the scope was opened with
    const GameWorldBase* world = nullptr;
    noBase* object = nullptr;
    const FOWObject* fow = nullptr;
    MapPoint pt;
    DrawPoint pos;
    float altitude = 0.f;
    /// Scope: an object drawn again lies in it (at any depth)
    bool holdsRedraw = false;
    // Sprite: as the sprite hook draws it in the mask pass
    unsigned texture = 0;
    bool hd = false;
    bool shadow = false;
    captureMask::Layer layer = captureMask::Layer::Other;
    GLsizei numVertices = 0;
    unsigned playerColor = 0;
    unsigned light = 0;
    PointF lightScale = PointF(1.f, 1.f);
    unsigned height = 0;
    unsigned ground = 0;
    PointF geometryScale = PointF(1.f, 1.f);
    /// Index of the vertices (2 floats per vertex) in data(), the texture coordinates follow
    uint32_t data = 0;
};

/// The next image of the world (objects drawn outside of a mask) records its objects
void request();
/// Begin of the objects of an image of the world (objectHook::beginObjects outside of a mask): records if requested,
/// else the list is no longer valid
void beginImage(const Key& key);
/// End of the objects (objectHook::endObjects)
void endImage();
/// True while the objects of an image are recorded (and not inside an object drawn again)
bool isRecording();
/// The list is complete and recorded for key
bool isUsable(const Key& key);
const std::vector<Entry>& entries();
/// Vertex arrays of a sprite: vertices (2 floats per vertex), then the texture coordinates
const GLfloat* data(const Entry& sprite);
/// Mask pass: binds the vertex arrays of the list to GL_ARRAY_BUFFER (a buffer object, uploaded once per list; without
/// buffer objects nothing, they are drawn from client arrays). With a threaded GL driver client arrays cost a copy per
/// pointer and draw. Unbind before anything else draws (unbindData).
void bindData();
void unbindData();
/// The vertex arrays of a sprite for gl*Pointer while bound (bindData), else as data()
const GLfloat* glData(const Entry& sprite);

/// Records a sprite drawn now (spriteHook::draw). Without vertex arrays the list is not usable.
void addSprite(const frame::SpriteTexture& texture, GLsizei numVertices, unsigned playerColor, bool shadow,
               const frame::SpriteArrays* arrays);
/// Something other than a sprite is drawn now (text, captureMask::restoreState): the object drawn now is drawn again
/// in the mask pass; outside of an object or in a boundary stone the list is not usable
void addOtherDraw();

/// Scope of the object hook in the list: begins it (or a redraw, if the object draws differently in the mask pass) and
/// ends it. Does nothing while not recording.
class Scope
{
public:
    Scope(Kind kind, const GameWorldBase* world, noBase* object, const FOWObject* fow, MapPoint pt,
          const DrawPoint& pos, float altitude = 0.f, bool redraw = false);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    bool open_;
};

/// While an instance exists, the sprites drawn are not recorded: what is drawn over the world as a help to the player
/// stays out of the mask pass
class Unrecorded
{
public:
    Unrecorded();
    ~Unrecorded();
    Unrecorded(const Unrecorded&) = delete;
    Unrecorded& operator=(const Unrecorded&) = delete;
};

} // namespace graphicsMod::objectList
