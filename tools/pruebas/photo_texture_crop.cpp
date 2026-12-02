// Desde la raíz del repositorio:
// c++ -std=c++03 -Imain -Ilibs/Whisk3DCore/thirdparty tools/pruebas/photo_texture_crop.cpp main/io/PhotoTexture.cpp -o /tmp/photo_texture_crop
#include "io/PhotoTexture.h"
#include <assert.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

int main() {
    W3dPhotoCrop crop;
    assert(W3dPhotoMakeCrop(640, 480, 0, 0, 4, 0, crop));
    assert(crop.x == 0 && crop.y == 0 && crop.outWidth == 640 && crop.outHeight == 480);
    assert(W3dPhotoMakeCrop(640, 480, 1, 1, 4, 256, crop));
    assert(crop.x == 80 && crop.y == 0 && crop.outWidth == 256 && crop.outHeight == 256);
    assert(W3dPhotoMakeCrop(640, 480, 16, 9, 8, 128, crop));
    assert(crop.x == 0 && crop.y == 120 && crop.outWidth == 128 && crop.outHeight == 72);
    assert(W3dPhotoMakeCrop(640, 480, 9, 16, 2, 0, crop));
    assert(crop.x == 370 && crop.y == 0 && crop.outWidth == 270 && crop.outHeight == 480);
    assert(!W3dPhotoMakeCrop(8, 8, 16, 9, 4, 0, crop));

    std::vector<unsigned char> image(4 * 2 * 4, 0);
    for (int i = 0; i < 8; ++i) image[i * 4] = (unsigned char)(i * 10);
    W3dPhotoImage photo;
    assert(photo.Load(image, 4, 2, 90));
    assert(photo.Width() == 2 && photo.Height() == 4);
    std::vector<unsigned char> pixels;
    assert(W3dPhotoMakeCrop(2, 4, 1, 1, 0, 0, crop));
    photo.Pixels(crop, pixels);
    assert(pixels.size() == 16 && pixels[0] == 40 && pixels[4] == 0 && pixels[8] == 50 && pixels[12] == 10);
    assert(W3dPhotoMakeCrop(2, 4, 1, 1, 8, 1, crop));
    photo.Pixels(crop, pixels);
    assert(pixels.size() == 4 && pixels[0] == 45 && pixels[3] == 255);
    return 0;
}
