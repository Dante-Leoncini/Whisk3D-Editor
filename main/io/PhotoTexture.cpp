#include "io/PhotoTexture.h"
#ifdef W3D_SYMBIAN
// ECam entrega JPEG/Exif en memoria y Symbian no enlaza el stb_image del editor de PC.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_LINEAR
#endif
#include "stb/stb_image.h"
#include <algorithm>
#include <string.h>

namespace {
unsigned Read16(const unsigned char* p, bool little) {
    return little ? p[0] | (unsigned)p[1] << 8 : (unsigned)p[0] << 8 | p[1];
}
unsigned Read32(const unsigned char* p, bool little) {
    return little ? Read16(p, true) | Read16(p + 2, true) << 16 : Read16(p, false) << 16 | Read16(p + 2, false);
}
int TiffOrientation(const unsigned char* tiff, size_t size) {
    if (size < 8) return 1;
    const bool little = tiff[0] == 'I' && tiff[1] == 'I';
    if (!little && (tiff[0] != 'M' || tiff[1] != 'M')) return 1;
    if (Read16(tiff + 2, little) != 42) return 1;
    const unsigned offset = Read32(tiff + 4, little);
    if (offset > size - 2) return 1;
    const unsigned entries = Read16(tiff + offset, little);
    const unsigned char* node = tiff + offset + 2;
    if (entries > (size - offset - 2) / 12) return 1;
    for (unsigned i = 0; i < entries; ++i, node += 12) {
        if (Read16(node, little) != 0x112 || Read16(node + 2, little) != 3 || Read32(node + 4, little) != 1) continue;
        const unsigned value = Read16(node + 8, little);
        return value >= 1 && value <= 8 ? (int)value : 1;
    }
    return 1;
}
int JpegOrientation(const std::vector<unsigned char>& bytes) {
    if (bytes.size() < 4 || bytes[0] != 0xff || bytes[1] != 0xd8) return 1;
    size_t at = 2;
    while (at + 4 <= bytes.size() && bytes[at] == 0xff) {
        if (bytes[at + 1] == 0xff) { ++at; continue; }
        const unsigned marker = bytes[at + 1];
        if (marker == 0xda || marker == 0xd9) break;
        const unsigned length = Read16(&bytes[at + 2], false);
        if (length < 2 || length > bytes.size() - at - 2) break;
        if (marker == 0xe1 && length >= 16 && memcmp(&bytes[at + 4], "Exif\0\0", 6) == 0)
            return TiffOrientation(&bytes[at + 10], length - 8);
        at += 2 + length;
    }
    return 1;
}
}

bool W3dPhotoMakeCrop(int width, int height, int aspectW, int aspectH, int anchor, int maxEdge, W3dPhotoCrop& c) {
    if (width < 1 || height < 1 || anchor < 0 || anchor >= 9 || maxEdge < 0) return false;
    c.width = width;
    c.height = height;
    int aspectUnits = 0;
    if (aspectW > 0 && aspectH > 0) {
        aspectUnits = std::min(width / aspectW, height / aspectH);
        if (!aspectUnits) return false;
        c.width = aspectW * aspectUnits;
        c.height = aspectH * aspectUnits;
    }
    c.x = (width - c.width) * (anchor % 3) / 2;
    c.y = (height - c.height) * (anchor / 3) / 2;
    c.outWidth = c.width;
    c.outHeight = c.height;
    const int longest = std::max(c.width, c.height);
    if (!maxEdge || maxEdge >= longest) return true;
    if (aspectUnits && maxEdge >= std::max(aspectW, aspectH)) {
        const int smallerUnits = maxEdge / std::max(aspectW, aspectH);
        c.outWidth = aspectW * smallerUnits;
        c.outHeight = aspectH * smallerUnits;
    } else {
        c.outWidth = std::max(1, (int)((double)c.width * maxEdge / longest + 0.5));
        c.outHeight = std::max(1, (int)((double)c.height * maxEdge / longest + 0.5));
    }
    return true;
}

W3dPhotoImage::W3dPhotoImage() : decoded(NULL), width(0), height(0), orientation(1) {}
W3dPhotoImage::~W3dPhotoImage() { Clear(); }
void W3dPhotoImage::Clear() {
    stbi_image_free(decoded);
    decoded = NULL;
    std::vector<unsigned char>().swap(raw);
    width = height = 0;
    orientation = 1;
}
bool W3dPhotoImage::Load(std::vector<unsigned char>& bytes, int w, int h, int degrees) {
    Clear();
    if (bytes.empty() || bytes.size() > 96u * 1024u * 1024u) return false;
    const bool encoded = w == 0 && h == 0;
    int components = 0;
    if (encoded && !stbi_info_from_memory(&bytes[0], (int)bytes.size(), &w, &h, &components)) return false;
    if (w < 1 || h < 1 || w > 8192 || h > 8192) return false;
    if (encoded) {
        orientation = JpegOrientation(bytes);
        decoded = stbi_load_from_memory(&bytes[0], (int)bytes.size(), &w, &h, &components, 4);
        if (!decoded) return false;
    } else {
        if (bytes.size() != (size_t)w * h * 4) return false;
        raw.swap(bytes);
    }
    width = w;
    height = h;
    if (orientation == 1) {
        if (degrees == 90) orientation = 6;
        else if (degrees == 180) orientation = 3;
        else if (degrees == 270) orientation = 8;
    }
    return true;
}
int W3dPhotoImage::Width() const { return orientation >= 5 ? height : width; }
int W3dPhotoImage::Height() const { return orientation >= 5 ? width : height; }

const unsigned char* W3dPhotoImage::Pixel(int x, int y) const {
    int sx = x, sy = y;
    switch (orientation) {
        case 2: sx = width - 1 - x; break;
        case 3: sx = width - 1 - x; sy = height - 1 - y; break;
        case 4: sy = height - 1 - y; break;
        case 5: sx = y; sy = x; break;
        case 6: sx = y; sy = height - 1 - x; break;
        case 7: sx = width - 1 - y; sy = height - 1 - x; break;
        case 8: sx = width - 1 - y; sy = x; break;
    }
    return (decoded ? decoded : &raw[0]) + ((size_t)sy * width + sx) * 4;
}
void W3dPhotoImage::Pixels(const W3dPhotoCrop& c, std::vector<unsigned char>& out) const {
    out.resize((size_t)c.outWidth * c.outHeight * 4);
    // Average source pixels when shrinking. The same crop drives the preview and the saved texture.
    for (int y = 0; y < c.outHeight; ++y) {
        const int y0 = c.y + y * c.height / c.outHeight;
        const int y1 = c.y + (y + 1) * c.height / c.outHeight;
        for (int x = 0; x < c.outWidth; ++x) {
            const int x0 = c.x + x * c.width / c.outWidth;
            const int x1 = c.x + (x + 1) * c.width / c.outWidth;
            unsigned int sum[3] = {0, 0, 0};
            for (int sy = y0; sy < y1; ++sy) for (int sx = x0; sx < x1; ++sx) {
                const unsigned char* pixel = Pixel(sx, sy);
                for (int k = 0; k < 3; ++k) sum[k] += pixel[k];
            }
            const unsigned int count = (x1 - x0) * (y1 - y0);
            unsigned char* pixel = &out[((size_t)y * c.outWidth + x) * 4];
            for (int k = 0; k < 3; ++k) pixel[k] = (unsigned char)((sum[k] + count / 2) / count);
            pixel[3] = 255;
        }
    }
}
