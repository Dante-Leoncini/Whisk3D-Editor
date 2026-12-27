#ifndef W3D_STRIP_MEDIA_H
#define W3D_STRIP_MEDIA_H

#include <string>
#include <vector>

struct UI2DPos;

struct W3dStripMediaInfo {
    int width, height;
    double duration, fps;
    bool audio;
    bool avc420; // Opaque 8-bit H.264 without a display rotation.
    std::string alphaDecoder;
    double displayAspect;
    W3dStripMediaInfo() : width(0), height(0), duration(0), fps(24), audio(false), avc420(false), displayAspect(0) {}
};

const W3dStripMediaInfo& W3dStripMediaProbe(const std::string& path);
const W3dStripMediaInfo* W3dStripTryMediaProbe(const std::string& path);
struct W3dStripThumbnails {
    enum { Count = 5 };
    unsigned textures[Count];
    int loaded, width, height;
    double duration, aspect;
    W3dStripThumbnails() : loaded(0), width(0), height(0), duration(0), aspect(0) {
        for (int i = 0; i < Count; ++i) textures[i] = 0;
    }
    unsigned At(double seconds) const;
};

const W3dStripThumbnails& W3dStripMediaThumbs(const std::string& path);
bool W3dStripHasComposite();
bool W3dStripComposite(unsigned char* rgba, int width, int height, bool alpha);
void W3dStripDrawComposite(float x, float y, float width, float height, std::vector<UI2DPos>* positions = NULL);
void W3dClearStripPreviewFrames();
void W3dStripPreviewCachedFrames(std::vector<int>& frames);
void W3dRefreshExternalMedia();

#endif
