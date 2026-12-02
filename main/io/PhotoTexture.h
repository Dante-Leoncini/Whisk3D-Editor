#ifndef W3D_PHOTO_TEXTURE_H
#define W3D_PHOTO_TEXTURE_H

#include <vector>

struct W3dPhotoCrop {
    int x, y, width, height, outWidth, outHeight;
};

// Aspect ratio 0:0 keeps the original. Anchor is a row-major 3x3 grid.
bool W3dPhotoMakeCrop(int width, int height, int aspectW, int aspectH, int anchor, int maxEdge, W3dPhotoCrop& crop);

class W3dPhotoImage {
public:
    W3dPhotoImage();
    ~W3dPhotoImage();
    bool Load(std::vector<unsigned char>& bytes, int width, int height, int rotation);
    void Clear();
    int Width() const;
    int Height() const;
    void Pixels(const W3dPhotoCrop& crop, std::vector<unsigned char>& out) const;

private:
    W3dPhotoImage(const W3dPhotoImage&);
    W3dPhotoImage& operator=(const W3dPhotoImage&);
    const unsigned char* Pixel(int x, int y) const;
    unsigned char* decoded;
    std::vector<unsigned char> raw;
    int width, height, orientation;
};
#endif
