#include "io/TextureModifiers.h"

#include "io/EditedTexture.h"
#include "io/JsonW3d.h"
#include "io/ProjectResources.h"
#include "io/W3dContainer.h"
#include "edit/BrushEngine.h"
#include "WhiskUI/io/Texture2D.h"
#include "ViewPorts/UVEditor.h"
#include "objects/Textures.h"
#include "undo/Undo.h"
#include "w3dGraphics.h"
#include "w3dTexture.h"
#include "base/W3dInteractionState.h"
#include "render/RenderOptions.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

namespace {
typedef std::map<std::string, TextureModifierStack> StackMap;
StackMap stacks;
const TextureModifierStack emptyStack;
const char* const typeNames[] = {"Grayscale", "Color Ramp", "RGB Curve", "Brightness / Contrast",
                                "Hue / Saturation / Value", "Height to Normal Map",
                                "Blur", "Gaussian Blur", "Sharpen", "Pixelate", "Mix", "Invert Colors"};
enum { MixOverlay = BrushBlendCount, MixDifference, MixSoftLight, MixHardLight, MixExclusion, MixCount };
const char* const extraBlends[] = {"Overlay", "Difference", "Soft Light", "Hard Light", "Exclusion"};

float Limit(float x, float lo, float hi) {
    return x >= lo ? (std::min)(x, hi) : lo;
}
float Unit(float x) { return Limit(x, 0.0f, 1.0f); }
unsigned char Byte(float x) { return (unsigned char)(Unit(x) * 255.0f + 0.5f); }
float Luminance(const unsigned char* p) {
    return (0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]) / 255.0f;
}
bool PointOrder(const TextureControlPoint& a, const TextureControlPoint& b) { return a.x < b.x; }

// Weighted sums of premultiplied RGB and alpha. Transparent texels don't tint their neighbors.
struct FilterSum {
    float rgba[4];
    FilterSum() { for (int c = 0; c < 4; ++c) rgba[c] = 0; }
    void Add(const unsigned char* pixel, float weight) {
        const float alpha = pixel[3] * weight;
        for (int c = 0; c < 3; ++c) rgba[c] += pixel[c] * alpha;
        rgba[3] += alpha;
    }
    void Write(unsigned char* pixel, float weights) const {
        for (int c = 0; c < 3; ++c)
            pixel[c] = rgba[3] > 0 ? (unsigned char)(Limit(rgba[c] / rgba[3], 0, 255) + 0.5f) : 0;
        pixel[3] = (unsigned char)(Limit(rgba[3] / weights, 0, 255) + 0.5f);
    }
};

int ClampTexel(int i, int size) { return (std::max)(0, (std::min)(i, size - 1)); }
int BorderTexel(int i, int size, bool repeat) {
    if (!repeat) return ClampTexel(i, size);
    const int wrapped = i % size;
    return wrapped < 0 ? wrapped + size : wrapped;
}

void BlurAxis(const unsigned char* source, unsigned char* destination, int w, int h,
              int radius, bool horizontal, bool gaussian, bool repeat) {
    const int length = horizontal ? w : h;
    const int lines = horizontal ? h : w;
    const int stride = horizontal ? 4 : 4 * w;
    const int lineStep = horizontal ? 4 * w : 4;
    std::vector<float> kernel;
    float total = (float)(2 * radius + 1);
    if (gaussian) {
        kernel.resize(radius + 1);
        total = 0.0f;
        const float sigma = (std::max)(0.5f, 0.5f * radius);
        for (int k = 0; k <= radius; ++k) {
            kernel[k] = expf(-(float)(k * k) / (2.0f * sigma * sigma));
            total += k ? 2.0f * kernel[k] : kernel[k];
        }
    }
    for (int line = 0; line < lines; ++line) {
        const unsigned char* in = source + (size_t)line * lineStep;
        unsigned char* out = destination + (size_t)line * lineStep;
        FilterSum window;
        if (!gaussian)
            for (int k = -radius; k <= radius; ++k)
                window.Add(in + BorderTexel(k, length, repeat) * stride, 1);
        for (int i = 0; i < length; ++i) {
            if (gaussian) {
                FilterSum weighted;
                for (int k = -radius; k <= radius; ++k)
                    weighted.Add(in + BorderTexel(i + k, length, repeat) * stride, kernel[k < 0 ? -k : k]);
                weighted.Write(out + i * stride, total);
            } else {
                window.Write(out + i * stride, total);
                window.Add(in + BorderTexel(i - radius, length, repeat) * stride, -1);
                window.Add(in + BorderTexel(i + radius + 1, length, repeat) * stride, 1);
            }
        }
    }
}

void Blur(const TextureModifier& m, unsigned char* pixels, int w, int h) {
    const int rx = w > 1 ? (int)(m.radiusX + 0.5f) : 0;
    const int ry = h > 1 ? (int)(m.radiusY + 0.5f) : 0;
    if (!rx && !ry) return;
    const bool gaussian = m.type == TextureGaussianBlur;
    const size_t bytes = (size_t)w * h * 4;
    std::vector<unsigned char> scratch(bytes);
    if (rx) {
        BlurAxis(pixels, &scratch[0], w, h, rx, true, gaussian, m.blurRepeat);
        if (ry) BlurAxis(&scratch[0], pixels, w, h, ry, false, gaussian, m.blurRepeat);
        else std::copy(scratch.begin(), scratch.end(), pixels);
    } else {
        BlurAxis(pixels, &scratch[0], w, h, ry, false, gaussian, m.blurRepeat);
        std::copy(scratch.begin(), scratch.end(), pixels);
    }
}

void Sharpen(const TextureModifier& m, unsigned char* pixels, int w, int h) {
    if (m.strength <= 0.0f) return;
    const std::vector<unsigned char> source(pixels, pixels + (size_t)w * h * 4);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x, pixels += 4) {
        const unsigned char* neighbors[] = {
            &source[((size_t)y * w + ClampTexel(x - 1, w)) * 4],
            &source[((size_t)y * w + ClampTexel(x + 1, w)) * 4],
            &source[((size_t)ClampTexel(y - 1, h) * w + x) * 4],
            &source[((size_t)ClampTexel(y + 1, h) * w + x) * 4]
        };
        for (int c = 0; c < 3; ++c) {
            float detail = 0;
            for (int k = 0; k < 4; ++k)
                detail += (pixels[c] - neighbors[k][c]) * (neighbors[k][3] / 255.0f);
            pixels[c] = (unsigned char)(Limit(pixels[c] + detail * (m.strength * 0.25f), 0, 255) + 0.5f);
        }
    }
}

int PixelatedSize(int input, int block) {
    const float target = (float)input / block;
    int lower = 1;
    while (lower <= input / 2 && 2 * lower <= target) lower *= 2;
    const int upper = lower * 2;
    return upper <= input && target - lower > upper - target ? upper : lower;
}

void Pixelate(TexPixels& image, int block) {
    if (block <= 1) return;
    const int w = image.w, h = image.h;
    const int width = PixelatedSize(w, block), height = PixelatedSize(h, block);
    if (width == w && height == h) return;
    std::vector<unsigned char> reduced((size_t)width * height * 4);
    // Average each output texel's footprint, including the partial input texels on its border.
    for (int y = 0; y < height; ++y) {
        const float top = (float)y * h / height, bottom = (float)(y + 1) * h / height;
        const int endY = (std::min)(h, (int)ceilf(bottom));
        for (int x = 0; x < width; ++x) {
            const float left = (float)x * w / width, right = (float)(x + 1) * w / width;
            const int endX = (std::min)(w, (int)ceilf(right));
            FilterSum sum;
            for (int py = (int)top; py < endY; ++py) {
                const float dy = (std::min)(bottom, (float)(py + 1)) - (std::max)(top, (float)py);
                for (int px = (int)left; px < endX; ++px) {
                    const float dx = (std::min)(right, (float)(px + 1)) - (std::max)(left, (float)px);
                    sum.Add(image.px + ((size_t)py * w + px) * 4, dx * dy);
                }
            }
            sum.Write(&reduced[((size_t)y * width + x) * 4], (right - left) * (bottom - top));
        }
    }
    if (image.own) { w3dEngine::FreeImage(image.own); image.own = NULL; }
    image.evaluated.swap(reduced);
    image.px = &image.evaluated[0];
    image.w = width;
    image.h = height;
}

void ShiftHSV(const TextureModifier& m, float rgb[4]) {
    const float hi = (std::max)(rgb[0], (std::max)(rgb[1], rgb[2]));
    const float lo = (std::min)(rgb[0], (std::min)(rgb[1], rgb[2]));
    const float delta = hi - lo;
    float hue = 0.0f;
    if (delta > 0.0f) {
        if (hi == rgb[0]) hue = (rgb[1] - rgb[2]) / delta;
        else if (hi == rgb[1]) hue = 2.0f + (rgb[2] - rgb[0]) / delta;
        else hue = 4.0f + (rgb[0] - rgb[1]) / delta;
    }
    hue = hue / 6.0f + m.hue - 0.5f;
    hue -= floorf(hue);
    const float s = hi > 0.0f ? Unit(delta / hi * m.saturation) : 0.0f;
    const float v = hi * m.value;
    for (int k = 0; k < 3; ++k) {
        const float shift = hue * 6.0f + (k == 0 ? 5.0f : k == 1 ? 3.0f : 1.0f);
        const float sector = shift - floorf(shift / 6.0f) * 6.0f;
        rgb[k] = v * (1.0f - s * (std::max)(0.0f, (std::min)(sector, (std::min)(4.0f - sector, 1.0f))));
    }
}

void HeightNormals(const TextureModifier& m, unsigned char* data, int w, int h) {
    std::vector<unsigned char> depth((size_t)w * h);
    for (size_t i = 0; i < depth.size(); ++i) depth[i] = Byte(Luminance(data + i * 4));
    const int rx = (std::min)(w, (std::max)(1, (int)(m.radiusX + 0.5f)));
    const int ry = (std::min)(h, (std::max)(1, (int)(m.radiusY + 0.5f)));
    const float middle = m.method == 0 ? 2.0f : 1.0f;
    const float scale = m.strength / (255.0f * (m.method == 2 ? 2.0f : 2.0f * (middle + 2.0f)));
    for (int y = 0; y < h; ++y) {
        const unsigned char* top = &depth[(size_t)(std::max)(0, y - ry) * w];
        const unsigned char* row = &depth[(size_t)y * w];
        const unsigned char* bottom = &depth[(size_t)(std::min)(h - 1, y + ry) * w];
        for (int x = 0; x < w; ++x, data += 4) {
            const int l = (std::max)(0, x - rx), r = (std::min)(w - 1, x + rx);
            float dx = row[r] - row[l], dy = bottom[x] - top[x];
            if (m.method != 2) {
                dx = dx * middle + top[r] - top[l] + bottom[r] - bottom[l];
                dy = dy * middle + bottom[l] - top[l] + bottom[r] - top[r];
            }
            // The tangent basis follows the stored UVs: U points right and V points down.
            dx *= m.invertX ? scale : -scale;
            dy *= m.invertY ? scale : -scale;
            const float n = 0.5f / sqrtf(dx * dx + dy * dy + 1.0f);
            data[0] = Byte(0.5f + dx * n);
            data[1] = Byte(0.5f + dy * n);
            data[2] = Byte(0.5f + (m.invertZ ? -n : n));
        }
    }
}

void Apply(const TextureModifier& m, unsigned char* pixels, int w, int h) {
    if (m.type == TextureBlur || m.type == TextureGaussianBlur) { Blur(m, pixels, w, h); return; }
    if (m.type == TextureSharpen) { Sharpen(m, pixels, w, h); return; }
    if (m.type == TextureHeightToNormal) {
        HeightNormals(m, pixels, w, h);
        return;
    }
    float table[256][4];
    const bool bezier = m.type == TextureRGBCurve;
    W3dFalloff curves[4];
    if (bezier)
        for (int channel = 0; channel < 4; ++channel) curves[channel] = TexModCurve(m, channel);
    if (m.type == TextureColorRamp || m.type == TextureRGBCurve) {
        for (int i = 0; i < 256; ++i) {
            const float x = i / 255.0f;
            if (bezier) {
                const float master = curves[0].Eval(x);
                for (int c = 0; c < 3; ++c) table[i][c] = curves[c + 1].Eval(master);
                continue;
            }
            TexModSamplePoints(m, 0, x, table[i]);
            if (m.type == TextureRGBCurve) {
                const float master = table[i][0];
                for (int c = 0; c < 3; ++c) {
                    float sample[4];
                    TexModSamplePoints(m, c + 1, master, sample);
                    table[i][c] = sample[0];
                }
            }
        }
    }
    const float slope = m.contrast >= 0.0f ? 1.0f / (std::max)(0.01f, 1.0f - m.contrast) : 1.0f + m.contrast;
    const size_t count = (size_t)w * h;
    for (size_t i = 0; i < count; ++i, pixels += 4) {
        float out[4] = {pixels[0] / 255.0f, pixels[1] / 255.0f, pixels[2] / 255.0f, pixels[3] / 255.0f};
        switch (m.type) {
            case TextureGrayscale: out[0] = out[1] = out[2] = Luminance(pixels); break;
            case TextureInvertColors:
                for (int c = 0; c < 3; ++c) out[c] = 1.0f - out[c];
                break;
            case TextureColorRamp: {
                const float* color = table[Byte(Luminance(pixels))];
                for (int c = 0; c < 3; ++c) out[c] = color[c];
                out[3] *= color[3];
                break;
            }
            case TextureRGBCurve:
                for (int c = 0; c < 3; ++c) out[c] = table[pixels[c]][c];
                break;
            case TextureBrightnessContrast:
                for (int c = 0; c < 3; ++c) out[c] = (out[c] - 0.5f) * slope + 0.5f + m.brightness;
                break;
            case TextureHueSaturationValue: ShiftHSV(m, out); break;
            default: break;
        }
        for (int c = 0; c < 4; ++c)
            pixels[c] = Byte(pixels[c] / 255.0f * (1.0f - m.factor) + Unit(out[c]) * m.factor);
    }
}

void MixRGB(float result[3], const float source[3], int mode) {
    if (mode < BrushBlendCount) { BrushBlendRGB(result, source, mode); return; }
    for (int c = 0; c < 3; ++c) {
        const float d = result[c], s = source[c];
        switch (mode) {
            case MixOverlay: result[c] = d <= 0.5f ? 2*d*s : 1 - 2*(1-d)*(1-s); break;
            case MixDifference: result[c] = fabsf(d-s); break;
            case MixSoftLight: {
                const float light = d <= 0.25f ? ((16*d - 12)*d + 4)*d : sqrtf(d);
                result[c] = s <= 0.5f ? d - (1-2*s)*d*(1-d) : d + (2*s-1)*(light-d);
                break;
            }
            case MixHardLight: result[c] = s <= 0.5f ? 2*d*s : 1 - 2*(1-d)*(1-s); break;
            case MixExclusion: result[c] = d+s-2*d*s; break;
            default: result[c] = s; break;
        }
    }
}

void BlendPixel(unsigned char* destination, const unsigned char* source, float factor, int mode) {
    const float sourceAlpha = factor * source[3] / 255.0f;
    if (sourceAlpha <= 0) return;
    const float destAlpha = destination[3] / 255.0f;
    const float alpha = sourceAlpha + destAlpha * (1.0f - sourceAlpha);
    float s[3], target[3];
    for (int c = 0; c < 3; ++c) {
        s[c] = source[c] / 255.0f;
        target[c] = destination[c] / 255.0f;
    }
    MixRGB(target, s, mode);
    for (int c = 0; c < 3; ++c) {
        const float blended = s[c] + (target[c] - s[c]) * destAlpha;
        destination[c] = Byte((sourceAlpha * blended +
                               destAlpha * (1.0f - sourceAlpha) * destination[c] / 255.0f) / alpha);
    }
    destination[3] = Byte(alpha);
}

bool ReadMixSource(const std::string& key, TexPixels& image) {
    Texture* loaded = W3dLoadedTextureOf(key);
    if (loaded && TexEditSourcePixels(loaded, image)) return true;
    if (!w3dEngine::DecodeImage(key.c_str(), &image.own, &image.w, &image.h) ||
        !image.own || image.w <= 0 || image.h <= 0) return false;
    image.px = image.own;
    return true;
}

void EvaluateStack(const std::string& key, const TextureModifierStack& stack, TexPixels& image,
                   std::set<std::string>& active, int only = -1);

void CopyEvaluatedPixels(TexPixels& image, std::vector<unsigned char>& out) {
    if (image.evaluated.empty()) out.assign(image.px, image.px + (size_t)image.w * image.h * 4);
    else out.swap(image.evaluated);
}

bool UsesPixelSampling(const TextureModifierStack& stack) {
    for (size_t i = 0; i < stack.size(); ++i) {
        if (stack[i].type == TexturePixelate && stack[i].enabled && stack[i].blockSize > 1) return true;
    }
    return false;
}

void ApplyMix(const TextureModifier& m, unsigned char* pixels, int w, int h,
              std::set<std::string>& active) {
    if (m.mixSource.empty() || m.factor <= 0) return;
    const std::string sourceKey = W3dTextureKey(m.mixSource);
    if (active.count(sourceKey)) return;
    TexPixels image;
    if (!ReadMixSource(sourceKey, image)) return;
    const TextureModifierStack& stack = TexModsGet(sourceKey);
    EvaluateStack(sourceKey, stack, image, active);
    const bool nearest = UsesPixelSampling(stack);
    if (image.w == w && image.h == h && m.mixScaleX == 1 && m.mixScaleY == 1 &&
        m.mixRotation == 0 && m.mixX == 0 && m.mixY == 0) {
        for (size_t i = 0, n = (size_t)w * h * 4; i < n; i += 4)
            BlendPixel(pixels + i, image.px + i, m.factor, m.blend);
        return;
    }
    float fitX = (float)w / image.w, fitY = (float)h / image.h;
    if (m.mixFit != TextureStretch) {
        const float contain = (std::min)(fitX, fitY);
        float fit = contain;
        if (m.mixFit == TextureCover) fit = (std::max)(fitX, fitY);
        if (m.mixFit == TextureOriginal) fit = 1.0f;
        if (m.mixFit == TextureScaleDown) fit = (std::min)(1.0f, contain);
        fitX = fitY = fit;
    }
    const float radians = m.mixRotation * 0.01745329252f;
    const float cosA = cosf(radians), sinA = sinf(radians);
    const float sx = 1.0f / (fitX * (std::max)(0.001f, m.mixScaleX));
    const float sy = 1.0f / (fitY * (std::max)(0.001f, m.mixScaleY));
    const float cx = (0.5f + m.mixX) * w, cy = (0.5f + m.mixY) * h;
    for (int y = 0; y < h; ++y) {
        const float dy = y + 0.5f - cy;
        for (int x = 0; x < w; ++x, pixels += 4) {
            const float dx = x + 0.5f - cx;
            const float u = (cosA * dx + sinA * dy) * sx + 0.5f * image.w - 0.5f;
            const float v = (-sinA * dx + cosA * dy) * sy + 0.5f * image.h - 0.5f;
            if (!m.mixRepeat && (u < -0.5f || v < -0.5f || u >= image.w - 0.5f || v >= image.h - 0.5f))
                continue;
            if (nearest) {
                const int px = BorderTexel((int)floorf(u + 0.5f), image.w, m.mixRepeat);
                const int py = BorderTexel((int)floorf(v + 0.5f), image.h, m.mixRepeat);
                BlendPixel(pixels, image.px + ((size_t)py * image.w + px) * 4, m.factor, m.blend);
                continue;
            }
            const int iu = (int)floorf(u), iv = (int)floorf(v);
            const int x0 = BorderTexel(iu, image.w, m.mixRepeat), x1 = BorderTexel(iu + 1, image.w, m.mixRepeat);
            const int y0 = BorderTexel(iv, image.h, m.mixRepeat), y1 = BorderTexel(iv + 1, image.h, m.mixRepeat);
            const float fx = u - iu, fy = v - iv;
            FilterSum rgba;
            rgba.Add(image.px + ((size_t)y0 * image.w + x0) * 4, (1-fx)*(1-fy));
            rgba.Add(image.px + ((size_t)y0 * image.w + x1) * 4, fx*(1-fy));
            rgba.Add(image.px + ((size_t)y1 * image.w + x0) * 4, (1-fx)*fy);
            rgba.Add(image.px + ((size_t)y1 * image.w + x1) * 4, fx*fy);
            unsigned char pixel[4];
            rgba.Write(pixel, 1);
            BlendPixel(pixels, pixel, m.factor, m.blend);
        }
    }
}

void EvaluateStack(const std::string& key, const TextureModifierStack& stack, TexPixels& image,
                   std::set<std::string>& active, int only) {
    if (!active.insert(key).second) return;
    const size_t first = only < 0 ? 0 : (size_t)only;
    const size_t end = only < 0 ? stack.size() : first + 1;
    for (size_t i = first; i < end; ++i) {
        const TextureModifier& mod = stack[i];
        if (!mod.enabled) continue;
        if (mod.type == TexturePixelate) {
            Pixelate(image, mod.blockSize);
            continue;
        }
        if (!image.own && image.evaluated.empty()) {
            image.evaluated.assign(image.px, image.px + (size_t)image.w * image.h * 4);
            image.px = &image.evaluated[0];
        }
        unsigned char* pixels = image.own ? image.own : &image.evaluated[0];
        if (mod.type == TextureMix) ApplyMix(mod, pixels, image.w, image.h, active);
        else Apply(mod, pixels, image.w, image.h);
    }
    active.erase(key);
}

unsigned Upload(const unsigned char* px, int w, int h, bool nearest) {
    const bool linear = !nearest && !w3dEngine::PixelatedGlobal();
    unsigned id;
#ifdef W3D_SYMBIAN
    const int half = w3dEngine::TexturesHalfFrom();
    if (half > 0 && (w > half || h > half)) {
        int sw = 0, sh = 0;
        unsigned char* reduced = w3dEngine::ReduceHalfRGBA(px, w, h, sw, sh);
        if (reduced) {
            id = w3dEngine::UploadRGBA(reduced, sw, sh, linear, true, true);
            w3dEngine::FreeImage(reduced);
            w3dEngine::TexSetNearest(id, nearest);
            return id;
        }
    }
    id = w3dEngine::UploadRGBA(px, w, h, linear, true, true);
#else
    id = w3dEngine::UploadRGBA(px, w, h, linear, true);
#endif
    w3dEngine::TexSetNearest(id, nearest);
    return id;
}

unsigned LoadEvaluated(const char* path, int* width, int* height) {
    if (!path || !TexModsActive(path)) return 0;
    TexPixels image;
    if (!w3dEngine::DecodeImage(path, &image.own, &image.w, &image.h) ||
        !image.own || image.w <= 0 || image.h <= 0) return 0;
    image.px = image.own;
    const TextureModifierStack& stack = TexModsGet(path);
    std::set<std::string> active;
    EvaluateStack(W3dTextureKey(path), stack, image, active);
    const unsigned id = Upload(image.px, image.w, image.h, UsesPixelSampling(stack));
    if (width) *width = image.w;
    if (height) *height = image.h;
    return id;
}

bool Refresh(Texture* texture) {
    TexPixels pixels;
    if (!TexEditPixels(texture, pixels)) return false;
    const unsigned id = Upload(pixels.px, pixels.w, pixels.h, UsesPixelSampling(TexModsGet(texture->path)));
    if (!id) return false;
    w3dEngine::DrawPending();
    Texture2DInvalidate(texture->path);
    w3dEngine::DeleteTexture(texture->iID);
    texture->iID = id;
    texture->width = pixels.w;
    texture->height = pixels.h;
    texture->withMipmaps = w3dEngine::TexHasMips(id);
    ++g_w3dTexturesGen;
    W3dTextureGeometryChanged(W3dTextureKey(texture));
    g_redraw = true;
    return true;
}

struct UndoStack {
    std::string path;
    TextureModifierStack other;
};
std::set<UndoStack*> undoEntries;
void Store(const std::string& path, const TextureModifierStack& value) {
    if (value.empty()) stacks.erase(path);
    else stacks[path] = value;
}
void SwapStack(void* data) {
    UndoStack& edit = *static_cast<UndoStack*>(data);
    TextureModifierStack current = TexModsGet(edit.path);
    Store(edit.path, edit.other);
    edit.other.swap(current);
    Texture* texture = W3dLoadedTextureOf(edit.path);
    if (texture) Refresh(texture);
    TexModsSourceChanged(edit.path);
    g_redraw = true;
}
void FreeStack(void* data) {
    UndoStack* edit = static_cast<UndoStack*>(data);
    undoEntries.erase(edit);
    delete edit;
}

struct BakedTexture {
    Texture* texture;
    TextureModifierStack stack;
    std::vector<unsigned char> rgba, indices;
    std::string palette;
    int w, h;
    bool alpha;
};
std::set<BakedTexture*> bakeEntries;
void SwapBakedPixels(BakedTexture& before, TextureEditable& edit) {
    before.rgba.swap(edit.rgba);
    before.indices.swap(edit.index);
    before.palette.swap(edit.palette);
    std::swap(before.w, edit.w);
    std::swap(before.h, edit.h);
    std::swap(before.alpha, edit.alpha);
}

bool SwapBakedTexture(BakedTexture& before) {
    TextureEditable* edit = TexEditGet(before.texture);
    if (!edit || edit->rec || edit->mipsPending) return false;
    const std::string path = W3dTextureKey(before.texture);
    TextureModifierStack current = TexModsGet(path);
    Store(path, before.stack);
    before.stack.swap(current);
    SwapBakedPixels(before, *edit);
    if (Refresh(before.texture)) {
        edit->modified = true;
        TexModsSourceChanged(path);
        return true;
    }
    Store(path, before.stack);
    before.stack.swap(current);
    SwapBakedPixels(before, *edit);
    return false;
}
void UndoBake(void* data) { SwapBakedTexture(*static_cast<BakedTexture*>(data)); }
void FreeBake(void* data) {
    BakedTexture* baked = static_cast<BakedTexture*>(data);
    bakeEntries.erase(baked);
    delete baked;
}

void RenameMixSources(TextureModifierStack& stack, const std::string& before, const std::string& after) {
    for (size_t i = 0; i < stack.size(); ++i)
        if (stack[i].type == TextureMix && W3dTextureKey(stack[i].mixSource) == before)
            stack[i].mixSource = after;
}

void WriteNumber(std::string& json, float number) {
    char buf[48];
    snprintf(buf, sizeof(buf), "%.8g", number);
    std::string ascii(buf);
    std::replace(ascii.begin(), ascii.end(), ',', '.');
    json += ascii;
}
void WriteString(std::string& json, const std::string& value) {
    json += '"';
    for (size_t i = 0; i < value.size(); ++i) {
        const unsigned char c = value[i];
        if (c < 32) { char buf[8]; snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)c); json += buf; }
        else { if (c == '\\' || c == '"') json += '\\'; json += (char)c; }
    }
    json += '"';
}

std::string SaveTextureRef(W3dContainerWriter& writer, std::string path,
                           std::map<std::string, std::string>& moved) {
    const std::string old = path;
    const std::string ref = writer.Has(path) ? path : writer.Ingest(path, "textures", "Texture modifiers");
    if (path != old) moved[old] = path;
    return ref;
}
}

TextureControlPoint::TextureControlPoint(float position, float value) : x(position), segment(-1), handleMode(CurveHandleAuto) {
    rgba[0] = rgba[1] = rgba[2] = value;
    rgba[3] = 1.0f;
}
TextureModifier::TextureModifier(TextureModifierType kind)
    : type(kind), enabled(true), factor(1), brightness(0), contrast(0), hue(0.5f), saturation(1), value(1),
      strength(1), radiusX(kind == TextureBlur || kind == TextureGaussianBlur ? 5 : 1),
      radiusY(radiusX), method(0), interpolation(kind == TextureRGBCurve ? 2 : 0),
      blockSize(8), blend(BrushBlendNormal), mixX(0), mixY(0), mixScaleX(1), mixScaleY(1),
      mixRotation(0), mixFit(TextureStretch), mixRepeat(false), blurRepeat(false),
      invertX(false), invertY(false), invertZ(false) {
    const int channels = kind == TextureRGBCurve ? 4 : kind == TextureColorRamp ? 1 : 0;
    for (int i = 0; i < channels; ++i) {
        points[i].push_back(TextureControlPoint(0, 0));
        points[i].push_back(TextureControlPoint(1, 1));
    }
}
const char* TexModName(TextureModifierType type) { return typeNames[type]; }
int TexModBlendCount() { return MixCount; }
const char* TexModBlendName(int blend) {
    return blend >= BrushBlendCount && blend < MixCount
        ? extraBlends[blend - BrushBlendCount] : BrushBlendName(blend);
}
const TextureModifierStack& TexModsGet(const std::string& path) {
    const StackMap::const_iterator i = stacks.find(W3dTextureKey(path));
    return i == stacks.end() ? emptyStack : i->second;
}
void TexModsListPaths(std::vector<std::string>& paths) {
    for (StackMap::const_iterator it = stacks.begin(); it != stacks.end(); ++it)
        paths.push_back(it->first);
}
void TexModsListInputs(std::vector<std::string>& paths) {
    for (StackMap::const_iterator p = stacks.begin(); p != stacks.end(); ++p)
        for (size_t i = 0; i < p->second.size(); ++i) {
            const TextureModifier& m = p->second[i];
            if (m.type == TextureMix && !m.mixSource.empty()) paths.push_back(m.mixSource);
        }
}
bool TexModsCanMix(const std::string& owner, const std::string& source) {
    if (source.empty()) return true;
    const std::string target = W3dTextureKey(owner);
    std::vector<std::string> pending(1, W3dTextureKey(source));
    std::set<std::string> seen;
    for (size_t i = 0; i < pending.size(); ++i) {
        const std::string path = pending[i];
        if (path == target) return false;
        if (!seen.insert(path).second) continue;
        const TextureModifierStack& stack = TexModsGet(path);
        for (size_t j = 0; j < stack.size(); ++j)
            if (stack[j].type == TextureMix && !stack[j].mixSource.empty())
                pending.push_back(W3dTextureKey(stack[j].mixSource));
    }
    return true;
}
void TexModsSourceChanged(const std::string& path) {
    const std::string key = W3dTextureKey(path);
    std::map<std::string, std::vector<std::string> > dependents;
    for (StackMap::const_iterator p = stacks.begin(); p != stacks.end(); ++p)
        for (size_t i = 0; i < p->second.size(); ++i) {
            const TextureModifier& m = p->second[i];
            if (m.type == TextureMix && m.enabled && m.factor > 0 && !m.mixSource.empty())
                dependents[W3dTextureKey(m.mixSource)].push_back(p->first);
        }
    if (!dependents.count(key)) return;
    std::vector<std::string> pending(1, key);
    std::set<std::string> seen;
    for (size_t i = 0; i < pending.size(); ++i) {
        const std::string target = pending[i];
        if (!seen.insert(target).second) continue;
        if (i) {
            Texture* texture = W3dLoadedTextureOf(target);
            if (texture) Refresh(texture);
        }
        const std::vector<std::string>& next = dependents[target];
        pending.insert(pending.end(), next.begin(), next.end());
    }
}
bool TexModsActive(const std::string& path) {
    if (stacks.empty()) return false;
    const TextureModifierStack& stack = TexModsGet(path);
    for (size_t i = 0; i < stack.size(); ++i) if (stack[i].enabled) return true;
    return false;
}
bool TexModsSet(Texture* texture, const TextureModifierStack& stack, bool undo) {
    if (!texture || !texture->iID) return false;
    const std::string key = W3dTextureKey(texture->path);
    if (key.empty()) return false;
    for (size_t i = 0; i < stack.size(); ++i)
        if (stack[i].type == TextureMix && !TexModsCanMix(key, stack[i].mixSource)) return false;
    TextureModifierStack before = TexModsGet(key);
    Store(key, stack);
    if (!Refresh(texture)) { Store(key, before); return false; }
    TexModsSourceChanged(key);
    if (undo) TexModsRecordUndo(key, before);
    return true;
}
void TexModsRecordUndo(const std::string& path, const TextureModifierStack& before) {
    UndoStack* entry = new UndoStack();
    entry->path = W3dTextureKey(path);
    entry->other = before;
    undoEntries.insert(entry);
    UndoExternal record;
    record.apply = SwapStack;
    record.free = FreeStack;
    UndoPushExternal(record, entry);
}
bool TexModsBake(Texture* texture, int index) {
    if (!texture) return false;
    const TextureModifierStack stack = TexModsGet(texture->path);
    if (stack.empty() || index < -1 || index >= (int)stack.size()) return false;
    TextureEditable* edit = TexEditGet(texture);
    if (!edit || edit->rgba.empty()) return false;
    BakedTexture* baked = new BakedTexture();
    baked->texture = texture;
    TexPixels image;
    image.px = &edit->rgba[0]; image.w = edit->w; image.h = edit->h;
    std::set<std::string> active;
    EvaluateStack(W3dTextureKey(texture), stack, image, active, index);
    baked->w = image.w;
    baked->h = image.h;
    baked->alpha = edit->alpha;
    CopyEvaluatedPixels(image, baked->rgba);
    if (index >= 0) {
        baked->stack = stack;
        baked->stack.erase(baked->stack.begin() + index);
    }
    for (size_t i = 3; i < baked->rgba.size() && !baked->alpha; i += 4) baked->alpha = baked->rgba[i] != 255;
    if (!SwapBakedTexture(*baked)) { delete baked; return false; }
    bakeEntries.insert(baked);
    UndoExternal record;
    record.apply = UndoBake;
    record.free = FreeBake;
    UndoPushExternal(record, baked);
    return true;
}
void TexModsRename(const std::string& before, const std::string& after) {
    const std::string previous = W3dTextureKey(before), next = W3dTextureKey(after);
    if (previous == next || next.empty()) return;
    for (std::set<UndoStack*>::iterator i = undoEntries.begin(); i != undoEntries.end(); ++i) {
        if ((*i)->path == previous) (*i)->path = next;
        RenameMixSources((*i)->other, previous, next);
    }
    for (std::set<BakedTexture*>::iterator i = bakeEntries.begin(); i != bakeEntries.end(); ++i)
        RenameMixSources((*i)->stack, previous, next);
    for (StackMap::iterator i = stacks.begin(); i != stacks.end(); ++i)
        RenameMixSources(i->second, previous, next);
    if (W3dTextureKey(UVTexProjectPath()) == previous) UVSetTexProject(next);
    W3dActiveRenamedResource(W3D_VIEW_TEXTURES, previous, next);
    StackMap::iterator entry = stacks.find(previous);
    if (entry == stacks.end()) return;
    stacks[next].swap(entry->second);
    stacks.erase(entry);
}
void TexModsErase(const std::string& path) { stacks.erase(W3dTextureKey(path)); }
void TexModsClear() { stacks.clear(); }

W3dFalloff TexModCurve(const TextureModifier& m, int channel) {
    W3dFalloff curve;
    curve.type = FoCustom;
    curve.bezier = true;
    static const int formats[] = {CurveSegmentLinear, CurveSegmentConstant, CurveSegmentBezier,
                                  CurveSegmentCardinal, CurveSegmentBSpline};
    curve.defaultSegment = formats[m.interpolation];
    curve.points.clear();
    for (size_t i = 0; i < m.points[channel].size(); ++i) {
        const TextureControlPoint& src = m.points[channel][i];
        W3dFalloffPoint point(src.x, src.rgba[0]);
        point.segment = src.segment;
        point.handleMode = src.handleMode;
        point.handles[0] = src.handles[0];
        point.handles[1] = src.handles[1];
        curve.points.push_back(point);
    }
    return curve;
}

void TexModSamplePoints(const TextureModifier& m, int channel, float x, float rgba[4]) {
    if (m.type == TextureRGBCurve) {
        rgba[0] = rgba[1] = rgba[2] = TexModCurve(m, channel).Eval(x);
        rgba[3] = 1.0f;
        return;
    }
    const std::vector<TextureControlPoint>& points = m.points[channel];
    size_t right = 0;
    while (right < points.size() && points[right].x <= x) ++right;
    if (points.empty() || right == 0 || right == points.size()) {
        for (int c = 0; c < 4; ++c)
            rgba[c] = points.empty() ? (c < 3 ? x : 1.0f) : points[right ? right - 1 : 0].rgba[c];
        return;
    }
    const size_t left = right - 1;
    const float dx = points[right].x - points[left].x;
    const float t = (x - points[left].x) / dx;
    const float t2 = t * t, t3 = t2 * t;
    for (int c = 0; c < 4; ++c) {
        const float a = points[left].rgba[c], b = points[right].rgba[c];
        const float p = points[left ? left - 1 : left].rgba[c];
        const float q = points[right + 1 < points.size() ? right + 1 : right].rgba[c];
        switch (m.interpolation) {
            case TextureConstant: rgba[c] = a; break;
            case TextureEase: rgba[c] = a + (b - a) * t2 * (3.0f - 2.0f * t); break;
            case TextureCardinal:
                rgba[c] = Unit(a + (b - a) * (3*t2 - 2*t3) +
                               0.5f * ((b-p) * (t3-2*t2+t) + (q-a) * (t3-t2)));
                break;
            case TextureBSpline:
                rgba[c] = Unit(((left ? p : 2*a-b)*(1-3*t+3*t2-t3) + a*(4-6*t2+3*t3) +
                                b*(1+3*t+3*t2-3*t3) + (right + 1 < points.size() ? q : 2*b-a)*t3) / 6.0f);
                break;
            default: rgba[c] = a + (b - a) * t; break;
        }
    }
}
bool TexModsEvaluate(const std::string& path, const unsigned char* source, int& w, int& h,
                     std::vector<unsigned char>& result) {
    if (!source || w <= 0 || h <= 0 || !TexModsActive(path)) return false;
    TexPixels image;
    image.px = source; image.w = w; image.h = h;
    std::set<std::string> active;
    EvaluateStack(W3dTextureKey(path), TexModsGet(path), image, active);
    CopyEvaluatedPixels(image, result);
    w = image.w; h = image.h;
    return true;
}
bool TexModsUpdatePaint(Texture* texture, const unsigned char* source, int w, int h, bool stroke) {
    std::vector<unsigned char> rgba;
    if (!TexModsEvaluate(texture->path, source, w, h, rgba)) return false;
    int ww = w, hh = h;
    w3dEngine::TextureSize(texture->iID, ww, hh);
    if (ww != w || hh != h) {
        std::vector<unsigned char> scaled((size_t)ww * hh * 4);
        for (int y = 0; y < hh; ++y) for (int x = 0; x < ww; ++x) {
            const size_t from = ((size_t)(y * h / hh) * w + x * w / ww) * 4;
            std::copy(&rgba[from], &rgba[from + 4], &scaled[((size_t)y * ww + x) * 4]);
        }
        rgba.swap(scaled);
    }
    w3dEngine::UpdateRGBA(texture->iID, 0, 0, ww, hh, &rgba[0], !stroke);
    return true;
}

void TexModsWriteJson(std::string& json, W3dContainerWriter& writer, bool (*discarded)(const std::string&)) {
    std::string rows;
    std::map<std::string, std::string> moved;
    for (StackMap::const_iterator i = stacks.begin(); i != stacks.end(); ++i) {
        if (discarded(i->first)) continue;
        const std::string ref = SaveTextureRef(writer, i->first, moved);
        if (ref.empty()) continue;
        if (!rows.empty()) rows += ",\n";
        rows += "    {\"texture\": ";
        WriteString(rows, ref);
        rows += ", \"stack\": [";
        for (size_t j = 0; j < i->second.size(); ++j) {
            const TextureModifier& m = i->second[j];
            if (j) rows += ", ";
            rows += "{\"type\": ";
            WriteNumber(rows, m.type);
            rows += m.enabled ? ", \"enabled\": true" : ", \"enabled\": false";
            rows += ", \"parameters\": [";
            const float values[] = {m.factor, m.brightness, m.contrast, m.hue, m.saturation, m.value,
                                    m.strength, m.radiusX, m.radiusY, (float)m.method, (float)m.interpolation,
                                    m.invertX ? 1.0f : 0.0f, m.invertY ? 1.0f : 0.0f, m.invertZ ? 1.0f : 0.0f,
                                    (float)m.blockSize, (float)m.blend, m.mixX, m.mixY, m.mixScaleX, m.mixScaleY,
                                    m.mixRotation, (float)m.mixFit, (float)m.mixRepeat, (float)m.blurRepeat};
            for (size_t v = 0; v < sizeof(values) / sizeof(values[0]); ++v) {
                if (v) rows += ", ";
                WriteNumber(rows, values[v]);
            }
            rows += ']';
            if (m.type == TextureMix && !m.mixSource.empty()) {
                rows += ", \"mixSource\": ";
                WriteString(rows, SaveTextureRef(writer, m.mixSource, moved));
            }
            rows += ", \"points\": [";
            for (int c = 0; c < 4; ++c) {
                if (c) rows += ", ";
                rows += '[';
                for (size_t p = 0; p < m.points[c].size(); ++p) {
                    if (p) rows += ", ";
                    rows += '[';
                    WriteNumber(rows, m.points[c][p].x);
                    for (int k = 0; k < 4; ++k) { rows += ", "; WriteNumber(rows, m.points[c][p].rgba[k]); }
                    if (m.type == TextureRGBCurve) {
                        for (int side = 0; side < 2; ++side) {
                            const W3dCurveHandle& h = m.points[c][p].handles[side];
                            rows += ", "; WriteNumber(rows, h.manual ? 1 : 0);
                            rows += ", "; WriteNumber(rows, h.dx);
                            rows += ", "; WriteNumber(rows, h.dy);
                        }
                        rows += ", "; WriteNumber(rows, m.points[c][p].segment);
                        rows += ", "; WriteNumber(rows, m.points[c][p].handleMode);
                    }
                    rows += ']';
                }
                rows += ']';
            }
            rows += "]}";
        }
        rows += "]}";
    }
    for (std::map<std::string, std::string>::const_iterator i = moved.begin(); i != moved.end(); ++i) {
        Texture* live = W3dLoadedTextureOf(i->first);
        if (live) TextureRename(live, i->second);
        TexModsRename(i->first, i->second);
    }
    if (!rows.empty()) json += "  \"textureModifiers\": [\n" + rows + "\n  ],\n";
}
void TexModsReadJson(JVal* root, const std::string& base,
                     std::string (*resolve)(const std::string&, const std::string&)) {
    JVal* rows = JChild(root, "textureModifiers", 5);
    if (!rows) return;
    for (size_t i = 0; i < rows->list.size(); ++i) {
        JVal* row = rows->list[i];
        const std::string ref = JS(row, "texture", "");
        JVal* list = JChild(row, "stack", 5);
        if (ref.empty() || ref == "ext:" || !list) continue;
        const std::string path = resolve(ref, base);
        if (path.empty()) continue;
        TextureModifierStack stack;
        for (size_t j = 0; j < list->list.size(); ++j) {
            JVal* item = list->list[j];
            const int type = (int)Limit(JF(item, "type", -1), -1, TextureModifierCount);
            if (type < 0 || type >= TextureModifierCount) continue;
            TextureModifier m((TextureModifierType)type);
            m.enabled = JB(item, "enabled", true);
            JVal* v = JChild(item, "parameters", 5);
            if (v) {
                m.factor = Unit(JRowNum(v, 0, m.factor));
                m.brightness = Limit(JRowNum(v, 1, m.brightness), -1, 1);
                m.contrast = Limit(JRowNum(v, 2, m.contrast), -1, 1);
                m.hue = Unit(JRowNum(v, 3, m.hue));
                m.saturation = Limit(JRowNum(v, 4, m.saturation), 0, 2);
                m.value = Limit(JRowNum(v, 5, m.value), 0, 2);
                m.strength = Limit(JRowNum(v, 6, m.strength), 0, 32);
                const bool blur = m.type == TextureBlur || m.type == TextureGaussianBlur;
                m.radiusX = Limit(JRowNum(v, 7, m.radiusX), blur ? 0 : 1, blur ? 64 : 32);
                m.radiusY = Limit(JRowNum(v, 8, m.radiusY), blur ? 0 : 1, blur ? 64 : 32);
                m.method = (int)Limit(JRowNum(v, 9, (float)m.method), 0, 2);
                m.interpolation = (int)Limit(JRowNum(v, 10, (float)m.interpolation), 0, TextureInterpolationCount - 1);
                m.invertX = JRowNum(v, 11, 0) != 0;
                m.invertY = JRowNum(v, 12, 0) != 0;
                m.invertZ = JRowNum(v, 13, 0) != 0;
                m.blockSize = (int)Limit(JRowNum(v, 14, (float)m.blockSize), 1, 256);
                m.blend = (int)Limit(JRowNum(v, 15, (float)m.blend), 0, MixCount - 1);
                m.mixX = Limit(JRowNum(v, 16, 0), -10, 10);
                m.mixY = Limit(JRowNum(v, 17, 0), -10, 10);
                m.mixScaleX = Limit(JRowNum(v, 18, 1), 0.01f, 20);
                m.mixScaleY = Limit(JRowNum(v, 19, 1), 0.01f, 20);
                m.mixRotation = Limit(JRowNum(v, 20, 0), -360, 360);
                m.mixFit = (int)Limit(JRowNum(v, 21, 0), 0, TextureFitCount - 1);
                m.mixRepeat = JRowNum(v, 22, 0) != 0;
                m.blurRepeat = JRowNum(v, 23, 0) != 0;
            }
            if (m.type == TextureMix) {
                const std::string source = JS(item, "mixSource", "");
                if (!source.empty() && source != "ext:") m.mixSource = W3dTextureKey(resolve(source, base));
            }
            JVal* channels = JChild(item, "points", 5);
            for (size_t c = 0; channels && c < channels->list.size() && c < 4; ++c) {
                JVal* channel = channels->list[c];
                if (!channel || channel->type != 5 || m.points[c].empty()) continue;
                std::vector<TextureControlPoint> points;
                for (size_t p = 0; p < channel->list.size() && p < 128; ++p) {
                    JVal* point = channel->list[p];
                    if (!point || point->type != 5 || JRowLen(point) < 5) continue;
                    TextureControlPoint value(Unit(JRowNum(point, 0, 0)));
                    for (int k = 0; k < 4; ++k) value.rgba[k] = Unit(JRowNum(point, k + 1, k == 3 ? 1.0f : 0.0f));
                    if (m.type == TextureRGBCurve && JRowLen(point) >= 11)
                        for (int side = 0; side < 2; ++side) {
                            W3dCurveHandle& h = value.handles[side];
                            const int k = 5 + 3 * side;
                            h.manual = JRowNum(point, k, 0) != 0;
                            h.dx = Limit(JRowNum(point, k + 1, 0), -1, 1);
                            h.dy = Limit(JRowNum(point, k + 2, 0), -1, 1);
                        }
                    if (m.type == TextureRGBCurve) {
                        value.segment = (int)Limit(JRowNum(point, 11, -1), -1, CurveSegmentConstant);
                        value.handleMode = (int)Limit(JRowNum(point, 12,
                            value.handles[0].manual || value.handles[1].manual ? CurveHandleFree : CurveHandleAuto),
                            CurveHandleAuto, CurveHandleVector);
                    }
                    points.push_back(value);
                }
                if (points.size() < 2) continue;
                std::stable_sort(points.begin(), points.end(), PointOrder);
                m.points[c].swap(points);
            }
            stack.push_back(m);
        }
        Store(W3dTextureKey(path), stack);
    }
    // Repair files authored with invalid links before a preview can evaluate them.
    for (StackMap::iterator i = stacks.begin(); i != stacks.end(); ++i)
        for (size_t j = 0; j < i->second.size(); ++j) {
            TextureModifier& mod = i->second[j];
            if (mod.type == TextureMix && !TexModsCanMix(i->first, mod.mixSource)) mod.mixSource.clear();
        }
}

namespace {
struct RegisterTextureModifiers {
    RegisterTextureModifiers() { w3dEngine::TextureDerivedLoader = LoadEvaluated; }
} registerModifiers;
}
