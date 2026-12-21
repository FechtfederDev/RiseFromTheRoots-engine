// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "gameTypes/MapCoordinates.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

class glSmartBitmap;
class ResourceId;
namespace libsiedler2 {
class Archiv;
class ArchivItem_BitmapBase;
class PixelBufferBGRA;
} // namespace libsiedler2

/// HD replacement textures for single graphics (archive + index), loaded from an HD package (--hd <dir>).
///
/// Size and origin of every graphic stay those of the original bitmap, the HD texture only has more pixels.
/// Replacement happens per layer (image, player color, shadow) when a glSmartBitmap is drawn: a layer without
/// a valid HD version is taken from the original (upscaled without filtering). Original textures stay loaded,
/// so display can be switched between HD and original at any time (keys of graphicsMod::modKeys, capture command "hd").
/// Every entry belongs to an area: the game world (drawn by GameWorldView) or the user interface (everything else).
/// An entry is only used while its area is drawn, so a building in the world can get an HD texture while the same
/// graphic in the building window stays original. Without a package nothing changes.
namespace hdAssets {

enum class Area : unsigned
{
    World,
    Ui
};
constexpr unsigned NUM_AREAS = 2;
/// Name of the area in the package ("welt", "ui")
const char* getAreaName(Area area);
/// Area from its name in the package or nullopt
std::optional<Area> parseAreaName(const std::string& name);

/// An entry may be for one landscape (field "landschaft": "gruen", "oed" or "winter"): it replaces its graphic only on
/// maps of that landscape and there takes the place of the entries for every landscape at the same graphic.
/// Set the landscape of the map by the name of its description (LandscapeDesc::name: "greenland", "wasteland",
/// "winterworld"; any other name: only the entries for every landscape). A change maps the entries again.
void setLandscape(const std::string& landscapeName);

/// An entry may be one of several variants of its graphic (field "variante", 0 without it, at most MAX_VARIANT), so
/// that equal objects of the world do not all look the same. Variant 0 is the graphic as without variants. While a
/// VariantScope with variant v exists, a sprite takes the layers of the entries of variant v; if none of its layers has
/// one, it takes those of variant 0 (and the original where these have none either). Which variant an object shows is
/// up to the code that draws it (chooseVariant), it is display only.
constexpr unsigned MAX_VARIANT = 15;
/// Number of variants of the sprite in the current area: 1 + the highest variant of an entry bound to one of its
/// layers (1 if it has none)
unsigned getNumVariants(const glSmartBitmap& bmp);
/// The same for a single bitmap drawn directly (glArchivItem_Bitmap)
unsigned getNumVariants(const libsiedler2::ArchivItem_BitmapBase& bmp);
/// Variant of the object at the node pt if numVariants (> 0) are there: fixed by the position and well spread, so
/// neighbours differ without a pattern
unsigned chooseVariant(MapPoint pt, unsigned numVariants);

/// While an instance exists, the graphics drawn take the given variant
class VariantScope
{
public:
    explicit VariantScope(unsigned variant);
    ~VariantScope();
    VariantScope(const VariantScope&) = delete;
    VariantScope& operator=(const VariantScope&) = delete;

private:
    unsigned prevVariant_;
};

/// While an instance exists (and no VariantScope inside it), each graphic drawn takes the variant of the node pt among
/// its own variants (chooseVariant with the number of variants of that graphic), so objects whose graphics have
/// different numbers of variants each show all of theirs. A graphic without variants is drawn as without the scope.
class NodeVariantScope
{
public:
    explicit NodeVariantScope(MapPoint pt);
    ~NodeVariantScope();
    NodeVariantScope(const NodeVariantScope&) = delete;
    NodeVariantScope& operator=(const NodeVariantScope&) = delete;

private:
    std::optional<MapPoint> prevNode_;
};

/// An entry may be an in-between image of a frame of an animation (field "zwischen", 0 without it, at most
/// MAX_IN_BETWEEN): in-between image j of n of a frame shows the animation j / n of the way from that frame to the next
/// one, in the area of that frame. An in-between image belongs to the variant of its entry, in-between image 0 is the
/// frame itself. While an InBetweenScope with j exists, a sprite takes the layers of the entries of in-between image j
/// of the variant it is drawn in; if none of its layers has one, it is drawn as without the scope. Which in-between
/// image is drawn is up to the code that draws the animation, it is display only.
constexpr unsigned MAX_IN_BETWEEN = 7;
/// Number of in-between images of the sprite in the current area: 1 + the highest in-between image of an entry bound
/// to one of its layers in any variant (1 if it has none)
unsigned getNumInBetween(const glSmartBitmap& bmp);

/// While an instance exists, the graphics drawn take the given in-between image of their frame
class InBetweenScope
{
public:
    explicit InBetweenScope(unsigned inBetween);
    ~InBetweenScope();
    InBetweenScope(const InBetweenScope&) = delete;
    InBetweenScope& operator=(const InBetweenScope&) = delete;

private:
    unsigned prevInBetween_;
};

/// Display of the variants (default on): off, every graphic is drawn in variant 0 whatever the scopes say
bool areVariantsShown();
void setVariantsShown(bool shown);

/// Ground patch of a sprite (fields "bodenfleck" and "koerper" next to "ebenen", images of the size of the image; the
/// patch of a building may reach further, field "bodenfleck_rand"): the part of the sprite that lies flat on the ground
/// (the sand of a charcoal pile, of a building in the desert style) and the image without it. The patches of objects
/// close to each other merge into one area (graphicsMod::groundPatches), drawn before all objects; the object draws its
/// body then. Without "koerper" the sprite is all patch. A missing or broken
/// image leaves the sprite without a patch, drawn whole as without the fields.
struct GroundPatch
{
    /// The patch as it is, its core (the patch without its rim, see makeGroundPatchCore) and its cover (white, the
    /// alpha the share of the neighbourhood covered, see makeGroundPatchCover); 0 for all: no patch
    unsigned texture = 0;
    unsigned core = 0;
    unsigned cover = 0;
    /// The image without the patch, 0: nothing but the patch
    unsigned body = 0;
};
/// Rim of a ground patch: texels whose neighbourhood of this many pixels of the original is not mostly covered
constexpr float GROUND_PATCH_RIM = 4.f;
/// The core of a ground patch (patch: image of the patch, factor: its HD factor): the patch with the alpha of each
/// texel scaled down by how little its neighbourhood (GROUND_PATCH_RIM) is covered, from all where it is covered
/// almost fully to nothing where only about two thirds are. A frayed rim of grains or tufts drops out, the inside
/// stays as it is.
libsiedler2::PixelBufferBGRA makeGroundPatchCore(const libsiedler2::PixelBufferBGRA& patch, unsigned factor);
/// The cover of a ground patch: white, its alpha the share of the neighbourhood (GROUND_PATCH_RIM) of each texel
/// covered by the patch. About half at the edge of a solid patch, lower in a frayed rim, so an edge can be drawn
/// anywhere across the rim.
libsiedler2::PixelBufferBGRA makeGroundPatchCover(const libsiedler2::PixelBufferBGRA& patch, unsigned factor);
/// Number of entries of the loaded package with a ground patch
unsigned getNumGroundPatches();

struct Texture
{
    unsigned texture = 0;
    /// Same layout as glSmartBitmap::texCoords, 0-3 map to the area of the original sprite
    std::array<PointF, 8> texCoords;
    /// Soft edges (shadows) reach this many (logical) pixels beyond the original sprite on each side
    int margin = 0;
    /// Light map of the wall light (0: none, neutral) in the same layout at half the resolution, its texture
    /// coordinate = that of the texture * lightScale
    unsigned lightTexture = 0;
    PointF lightScale = PointF(1.f, 1.f);
    /// G-buffer maps in the layout of the light map (0: none, see GBUFFER_*): height above the foot (8 bit, nearest
    /// neighbour) and normal (2 x 8 bit, linear), texture coordinate = that of the texture * geometryScale
    unsigned heightTexture = 0;
    unsigned normalTexture = 0;
    /// Ground mask in the same layout (0: none, see GBUFFER_GROUND_MIN): parts of the sprite that are ground
    unsigned groundTexture = 0;
    PointF geometryScale = PointF(1.f, 1.f);
    /// Ground color (0: none, see getGroundColorTexel): the texture without the ground parts and the shade of the
    /// ground drawn under them, both in the layout of the texture
    unsigned groundBodyTexture = 0;
    unsigned groundShadeTexture = 0;
    /// Field "aufsatz_versatz" of the entry of the body (not the shadow): what the game draws on top of the sprite (the
    /// catapult on the roof of the catapult house) is moved by this many pixels of the original to sit on the HD body
    std::optional<PointF> attachmentOffset;
    /// Ground patch of the layer of an image with one (see GroundPatch, field "bodenfleck_rand"), in the layout of the
    /// texture; the margin reaches around it. Sprites with a player color have none.
    GroundPatch patch;
};

/// G-buffer (fields "hoehe" and "normale" next to "licht"): height of every texel
/// above the foot of the sprite, 8 bit gray, value * GBUFFER_HEIGHT_STEP world pixels at zoom 1 (0 outside the
/// silhouette); normal in image space (x right, y up), L = 127.5 + 127.5 * n_x, A = 127.5 + 127.5 * n_y, (128, 128)
/// outside. Both half the size of the image like the light map and independent of each other. A sprite gets a map
/// only if every image layer of it has a valid one (fallback per sprite): without a height map its height is that of
/// a billboard (max(0, ny - y)), without a normal map (0, 0, 1).
constexpr float GBUFFER_HEIGHT_STEP = 0.5f;
constexpr uint8_t GBUFFER_NORMAL_NEUTRAL = 128;
/// Ground mask (field "bodenmaske" next to "hoehe", 8 bit gray, half the size of the image like the light map): the
/// texels from GBUFFER_GROUND_MIN on are ground drawn with the sprite (the mound of a fortress, the yard of a farm).
/// The G-buffer takes them as ground instead of as a part of the object. Unlike the height map, the layers of a sprite
/// without a mask count as not ground.
constexpr uint8_t GBUFFER_GROUND_MIN = 128;
/// Number of entries of the loaded package with a height map, with a normal map and with a ground mask
unsigned getNumHeightMaps();
unsigned getNumNormalMaps();
unsigned getNumGroundMasks();

/// Ground color (field "bodenfarbe" next to "bodenmaske", 8 bit gray with alpha, half the size of the image like the
/// light map): parts of a sprite drawn in the color of the ground under them instead of their own (a mound of grass
/// on a map of ash). Alpha is the share of the ground color, gray the shading of the sprite there (128 = the ground
/// as it is). Only sprites of the sprite caches (glSmartBitmap) get it, the layers of the shadows do not.
/// A texel of the sprite drawn with it: first the ground under it is multiplied by twice the shade (shade 128 keeps
/// it), then the body is drawn with bodyAlpha over it. Together that is the body with its own alpha blended over the
/// ground color shaded where share is 1, and the original where share is 0.
constexpr uint8_t GROUND_SHADING_NEUTRAL = 128;
struct GroundColorTexel
{
    uint8_t bodyAlpha;
    uint8_t shade;
};
GroundColorTexel getGroundColorTexel(uint8_t alpha, uint8_t share, uint8_t shading);
/// Alpha of a texel of the shadow layer of an HD sprite in its texture (sprite caches): at most that of the shadow
/// bitmaps of the original, the soft edge below it as it is. A shadow image upscaled with overshoot (Lanczos) rises
/// above it along its outline, where the alpha test of the body under cast shadows (castShadow::BODY_MIN_ALPHA) would
/// keep it as dark dots.
uint8_t getShadowAlpha(uint8_t alpha);
/// Number of entries of the loaded package with a ground color
unsigned getNumGroundColors();
/// Bytes of the G-buffer maps uploaded by the last preload (without mipmaps)
size_t getGeometryBytes();

/// Wall light (graphicsMod::wallLight): an entry may have a light map (field "licht" next to "ebenen", 8 bit gray,
/// half the size of the image rounded up, texel (i, j) = block (2i..2i+1, 2j..2j+1), 128 = neutral). The head field
/// "licht_bereich" is its range in stops (MAX_LIGHT_RANGE at most, DEFAULT_LIGHT_RANGE without it). A missing, broken
/// or wrongly sized map leaves the graphic without light (neutral).
constexpr float DEFAULT_LIGHT_RANGE = 1.f;
constexpr float MAX_LIGHT_RANGE = 4.f;
constexpr uint8_t LIGHT_NEUTRAL = 128;
/// Range of the loaded package, DEFAULT_LIGHT_RANGE without one
float getLightRange();
/// Number of entries of the loaded package with a light map
unsigned getNumLightMaps();
/// Range from the text of "licht_bereich": DEFAULT_LIGHT_RANGE if missing or not a number in (0, MAX_LIGHT_RANGE]
float parseLightRange(const std::optional<std::string>& value);

/// Load the package description <dir>/hd.json and map its entries to the graphics loaded so far.
/// Returns false on errors.
bool load(const std::string& dir);
/// Load several packages as one, the first ones take precedence: all graphics of a unit come from the first package
/// with an entry for one of them, the entries of the later packages for that unit are left out. A unit is a building
/// of the archive of a nation with its shadow, construction site and door, else a single graphic with all its variants
/// and landscapes. The light maps take the range of the first package with light maps. Returns false on errors.
bool load(const std::vector<std::string>& dirs);
/// First index of the unit of the graphic (see load) in the archive, named like its resource (lower case, without
/// the extension)
unsigned getFirstOfUnit(const std::string& archive, unsigned index);
/// Drop the packages and all HD textures
void unload();
/// True if a package is loaded
bool isLoaded();
/// Folders of the loaded packages in the order of load (empty without one)
const std::vector<std::string>& getDirs();
/// Main switch (HD key, graphicsMod::modKeys): true if a package is loaded and HD display is switched on
bool isShown();
/// The main switch itself, also while setHeldBack hides the graphics
bool isSwitchedOn();
void setShown(bool shown);
/// While held back nothing of the HD graphics is shown or made, the main switch keeps its value and goes on to take
/// changes. Making the textures again is up to the next preload.
void setHeldBack(bool heldBack);
/// Switch HD display on or off. Returns false (and does nothing) if no package is loaded
bool toggle();
/// Softening of the player color mask of the HD graphics (setting "hd_player_smooth"): 0 the mask of the original
/// enlarged without filtering (blocks, stepped edges and shades, e.g. flags), 1 and 2 softened (about 0.35 and 0.6
/// blocks). A change makes the textures again on first use.
unsigned getPlayerSmooth();
void setPlayerSmooth(unsigned level);
/// Switch per area (default: on). HD is used in an area if the main switch and the switch of the area are on.
bool isAreaEnabled(Area area);
void setAreaEnabled(Area area, bool enabled);
/// True if HD graphics are used for what is drawn right now (main switch, switch of the current area)
bool isActive();
/// Number of layers (images, shadows) of the package that matched a loaded original graphic
unsigned getNumResolved();
/// Number of entries of the package
unsigned getNumEntries();

/// While an instance exists, drawing belongs to the game world (else: user interface)
class WorldScope
{
public:
    WorldScope();
    ~WorldScope();
    WorldScope(const WorldScope&) = delete;
    WorldScope& operator=(const WorldScope&) = delete;

private:
    Area prevArea_;
};

/// HD texture of a single bitmap drawn directly (glArchivItem_Bitmap, glArchivItem_Bitmap_Player)
struct DirectTexture
{
    unsigned texture = 0;
    /// Size of the whole texture in pixels of the original, i.e. texture coordinate = (position + margin) / texSize.
    /// The player color part starts at half the width like in the original texture.
    PointF texSize;
    /// Soft edges (shadows drawn on their own) reach this many (logical) pixels beyond the original bitmap on each
    /// side, the texture starts there
    int margin = 0;
    /// Light map of the wall light, see Texture
    unsigned lightTexture = 0;
    PointF lightScale = PointF(1.f, 1.f);
    /// G-buffer maps, see Texture
    unsigned heightTexture = 0;
    unsigned normalTexture = 0;
    unsigned groundTexture = 0;
    PointF geometryScale = PointF(1.f, 1.f);
    /// Ground patch (see GroundPatch), in the layout of the texture
    GroundPatch patch;
    /// The entry lies on the ground (field "schatten_flach"): under cast shadows it casts no silhouette, its shadow
    /// bitmap goes flat into the shadow buffer (castShadow::Renderer::onSprite)
    bool flatShadow = false;
    /// Field "aufsatz_versatz_je_koerper": the bitmap is an attachment (the catapult on the roof of the catapult house)
    /// whose offset depends on the original of the body it is drawn on, keyed by the content MD5 of that original
    /// (getContentMd5). A body not in the table moves it by (0, 0). See getAttachmentOffset.
    std::optional<std::map<std::string, PointF>> bodyOffsets;
};

/// The loader (re)loaded the archive with this resource id: map the package entries to its bitmaps.
/// Bitmaps of an archive loaded before under this id are forgotten.
void onArchiveLoaded(const ResourceId& id, const libsiedler2::Archiv& archive);
/// Create the HD textures of the given sprites and of the directly drawn bitmaps now instead of on first use
/// (called after filling the sprite caches at game start). The sprites are kept for repeatPreload.
void preload(const std::vector<glSmartBitmap*>& sprites);
/// Preload again with the sprites of the last preload that still exist (after loading another package)
void repeatPreload();
/// HD texture for the given bitmap in the current area or nullptr if it has no HD layer (draw the original then)
const Texture* getTexture(const glSmartBitmap& bmp);
/// HD texture for a single bitmap in the current area or nullptr (draw the original then)
const DirectTexture* getDirectTexture(const libsiedler2::ArchivItem_BitmapBase& bmp);
/// How far attachment (a bitmap drawn on top of body, like the catapult on the roof of the catapult house) moves in
/// pixels of the original to sit on the HD graphics: the value for the original of body in the field
/// "aufsatz_versatz_je_koerper" of the HD entry of attachment if it has that field, else the field "aufsatz_versatz"
/// of the HD entry of body. (0, 0) while no HD graphics are shown.
PointF getAttachmentOffset(const libsiedler2::ArchivItem_BitmapBase& attachment, const glSmartBitmap& body);
/// MD5 of the pixels of the bitmap as the field "inhalt_md5" of an entry names them (32 lower case hexadecimal digits):
/// the rows from top to bottom, each pixel as blue, green, red, alpha, a transparent one as 4 zeros
std::string getContentMd5(const libsiedler2::ArchivItem_BitmapBase& bmp);
/// The layer of the player color of an HD graphic (gray 64/128/192/255 for the shades of the player color) in the
/// colors that are drawn tinted with the player color, softened as in the game world for the scale factor
libsiedler2::PixelBufferBGRA getPlayerColors(const libsiedler2::PixelBufferBGRA& mask, unsigned factor);
/// The bitmap is reset or destroyed: drop its HD texture
void forget(const glSmartBitmap& bmp);
/// Extend the areas of a draw call by the margin of the texture at the edges of the sprite (size)
void extendToMargin(const Texture& texture, const Extent& size, Rect& dstArea, Rect& srcArea);
/// Same for a single bitmap drawn directly with an HD texture that has a margin (DirectTexture::margin)
void extendToMargin(int margin, const Extent& size, Rect& dstArea, Rect& srcArea);

} // namespace hdAssets
