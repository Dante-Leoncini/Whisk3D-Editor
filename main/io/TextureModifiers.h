#ifndef W3D_TEXTURE_MODIFIERS_H
#define W3D_TEXTURE_MODIFIERS_H

#include <string>
#include <vector>
#include "edit/W3dFalloff.h"

class Texture;
class W3dContainerWriter;
struct JVal;

enum TextureModifierType {
    TextureGrayscale, TextureColorRamp, TextureRGBCurve, TextureBrightnessContrast,
    TextureHueSaturationValue, TextureHeightToNormal,
    TextureBlur, TextureGaussianBlur, TextureSharpen, TexturePixelate, TextureMix, TextureInvertColors,
    TextureModifierCount
};
enum TextureInterpolation {
    TextureLinear, TextureConstant, TextureEase, TextureCardinal, TextureBSpline, TextureInterpolationCount
};

enum TextureFit { TextureStretch, TextureContain, TextureCover, TextureOriginal, TextureScaleDown, TextureFitCount };

struct TextureControlPoint {
    float x, rgba[4];
    W3dCurveHandle handles[2];
    int segment, handleMode;
    TextureControlPoint(float position = 0.0f, float value = 0.0f);
};

struct TextureModifier {
    TextureModifierType type;
    bool enabled;
    float factor, brightness, contrast, hue, saturation, value, strength;
    float radiusX, radiusY;
    int method, interpolation;
    int blockSize, blend;
    std::string mixSource;
    float mixX, mixY, mixScaleX, mixScaleY, mixRotation;
    int mixFit;
    bool mixRepeat, blurRepeat;
    bool invertX, invertY, invertZ;
    std::vector<TextureControlPoint> points[4];

    explicit TextureModifier(TextureModifierType kind = TextureGrayscale);
};

typedef std::vector<TextureModifier> TextureModifierStack;
const char* TexModName(TextureModifierType type);
int TexModBlendCount();
const char* TexModBlendName(int blend);
bool TexModsCanMix(const std::string& owner, const std::string& source);
void TexModsListInputs(std::vector<std::string>& paths);
void TexModsSourceChanged(const std::string& path);
const TextureModifierStack& TexModsGet(const std::string& path);
void TexModsListPaths(std::vector<std::string>& paths);
bool TexModsActive(const std::string& path);
bool TexModsSet(Texture* texture, const TextureModifierStack& stack, bool undo = true);
void TexModsRecordUndo(const std::string& path, const TextureModifierStack& before);
bool TexModsBake(Texture* texture, int index); // -1 applies the whole stack
void TexModsRename(const std::string& before, const std::string& after);
void TexModsErase(const std::string& path);
void TexModsClear();

void TexModSamplePoints(const TextureModifier& modifier, int channel, float x, float rgba[4]);
W3dFalloff TexModCurve(const TextureModifier& modifier, int channel);
bool TexModsEvaluate(const std::string& path, const unsigned char* source, int& w, int& h,
                     std::vector<unsigned char>& result);
bool TexModsUpdatePaint(Texture* texture, const unsigned char* source, int w, int h, bool stroke);
void TexModsWriteJson(std::string& json, W3dContainerWriter& writer,
                      bool (*discarded)(const std::string&));
void TexModsReadJson(JVal* root, const std::string& base,
                     std::string (*resolve)(const std::string&, const std::string&));

#endif
