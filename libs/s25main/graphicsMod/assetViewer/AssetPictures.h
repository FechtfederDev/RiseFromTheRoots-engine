// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "graphicsMod/assetViewer/AssetIndex.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include <map>
#include <memory>
#include <string>

class glArchivItem_Bitmap;
class glArchivItem_BitmapBase;
namespace libsiedler2 {
class Archiv;
}

/// Pictures of the asset viewer: the originals from the archives of the game (from the files, the game need not have
/// loaded them) and the HD graphics from the files of a package, both drawn fitted into a rectangle with a player
/// color. Display only.
namespace graphicsMod::assetViewer {

/// An HD graphic with its layer of the player color (nullptr without)
struct HdPicture
{
    std::unique_ptr<glArchivItem_Bitmap> image;
    std::unique_ptr<glArchivItem_Bitmap> player;
};

class Pictures
{
public:
    Pictures();
    ~Pictures();
    Pictures(const Pictures&) = delete;
    Pictures& operator=(const Pictures&) = delete;

    /// The original image, nullptr if its archive cannot be loaded or has no picture at the index. An archive stays
    /// loaded while this object exists.
    glArchivItem_BitmapBase* getOriginal(const ImageId& id);
    /// An image of a file that is no resource of the game (a texture pack): read as it is, its name may be any. As
    /// getOriginal otherwise.
    glArchivItem_BitmapBase* getFromFile(const ImageId& id);
    /// Number of entries of such a file, 0 if it cannot be read
    unsigned getNumImagesInFile(const std::string& file);
    /// The groups show the same original pictures: each image the same one or one with the same pixels. False if one
    /// cannot be loaded.
    bool isSameOriginal(const Group& group, const Group& other);

private:
    /// The archive loaded once, nullptr if it cannot be loaded; a resource of the game through the loader
    libsiedler2::Archiv* getArchive(const std::string& archive, bool isResource);
    glArchivItem_BitmapBase* getImage(const ImageId& id, bool isResource);

    std::map<std::string, std::unique_ptr<libsiedler2::Archiv>> archives_;
};

/// The HD graphic from its files, nothing (and a log line) if they cannot be read
HdPicture loadHdPicture(const PackageImage& image);
/// Edge of the picture of an HD ground texture (loadGroundPicture) in pixels at most
constexpr unsigned GROUND_PICTURE_SIZE = 64;
/// Node distances of the ground such a picture shows
constexpr float GROUND_PICTURE_NODES = 2.f;
/// Pixels of the picture of an HD ground texture, read without the interface (also in a thread): empty and the reason
/// if the file cannot be read
struct GroundPixels
{
    libsiedler2::PixelBufferBGRA pixels;
    std::string error;
};
/// The part of an HD ground texture (graphicsMod::hdGround) over GROUND_PICTURE_NODES node distances from its top left
/// corner, at pxPerNode texture pixels per node distance, shrunk to at most GROUND_PICTURE_SIZE pixels by the mean
/// of its pixels
GroundPixels loadGroundPixels(const std::string& file, float pxPerNode);
/// The picture of such pixels of the file; nothing (and a log line with the reason) if they could not be read
HdPicture toGroundPicture(const GroundPixels& ground, const std::string& file);

/// Draw the original into the bounds (scaled up without filtering, centred, aspect kept), its player color in the
/// given one
void drawOriginal(glArchivItem_BitmapBase& original, const Rect& bounds, unsigned playerColor);
/// Draw a part of the image (a texture of an atlas) into the bounds (scaled up without filtering, centred, aspect kept)
void drawPart(glArchivItem_BitmapBase& image, const Rect& part, const Rect& bounds);
/// Draw a part of the image (a texture of an atlas) as tiles x tiles squares side by side filling the bounds, scaled
/// without filtering and without the outermost pixels of the part, which may show its neighbours in the atlas
void drawTiled(glArchivItem_BitmapBase& image, const Rect& part, const Rect& bounds, unsigned tiles);
/// Draw the diamond between the middles of the edges of a part of the image (a texture of water or lava in an atlas)
/// into the bounds (scaled, centred, aspect kept), the corners of the bounds left as they are
void drawDiamond(glArchivItem_BitmapBase& image, const Rect& part, const Rect& bounds);
/// Draw the HD graphic into the bounds (scaled with filtering, centred, aspect kept), its player color in the given one
void drawHdPicture(const HdPicture& picture, const Rect& bounds, unsigned playerColor);
/// Cross out the bounds in the color, the middle left free for a text
void drawMissingMark(const Rect& bounds, unsigned color);

} // namespace graphicsMod::assetViewer
