// Clip filters operate on straight RGBA, in stack order. Both preview and final
// render use the time captured with the layer, even if decoding completes later.
float Fraction(float v) { return v - floorf(v); }
float BlockHash(float v) { return Fraction(sinf(v) * 4375.5f); }
int WrappedPixel(float u, int w) { return (std::min)(w - 1, (int)(Fraction(u) * w)); }

// Specialization of the bundled GLSL. Cache the hash per block, skip clean
// regions and read just one scanline of scratch on low-memory devices.
void Glitch(unsigned char* pixels, int w, int h, const W3dVideoModifier& m, float seconds) {
    if (m.values.size() < 8 || m.values[0] <= 0) return;
    const float a = (std::min)(1.0f, m.values[0] * 0.01f);
    const float tick = floorf(seconds * m.values[4]);
    const float mix = m.amount * (std::min)(a * 4, 1.0f);
    const float t = (std::max)(0.0f, (a - 0.8f) * 5);
    const float damage = t * t * (3 - 2 * t);
    std::vector<unsigned char> row(w * 4);
    const float du = 1.0f / w, dv = 1.0f / h;
    for (int y = 0; y < h; ++y, pixels += w * 4) {
        const float line = floorf((y + 0.5f) * dv * 96);
        const float band = BlockHash(line + tick * 113);
        const float noise = 1 - (1 - a * (0.65f + 0.35f * band)) * (1 - damage);
        memcpy(&row[0], pixels, w * 4);
        int last = -1;
        float shift = 0, error[3] = {0, 0, 0};
        bool clean = false;
        for (int x = 0; x < w; ++x) {
            const float u = (x + 0.5f) * du;
            const int cell = (int)(u * 18 + band * 4);
            if (cell != last) {
                last = cell;
                const float block = cell + floorf(line / 3) * 29 + tick * 997;
                const float seed = BlockHash(block);
                clean = (std::min)(band, seed) > a * 0.72f && a < 0.95f;
                shift = (band - 0.5f) * a * 0.5f + (seed - 0.5f) * a * 0.22f;
                error[0] = BlockHash(block + 2) * 255;
                error[1] = BlockHash(line + block) * 255;
                error[2] = BlockHash(block + 8) * 255;
            }
            if (clean) continue;
            const float at = Fraction(u + shift);
            const int sample[] = {WrappedPixel(at + a * 0.025f, w), WrappedPixel(at, w), WrappedPixel(at - a * 0.018f, w)};
            for (int c = 0; c < 3; ++c) {
                const float split = row[4 * sample[c] + c];
                unsigned char& old = pixels[x * 4 + c];
                old = VideoByte(old + mix * (split + noise * (error[c] - split) - old));
            }
        }
    }
}

struct ClipPrograms {
    typedef std::map<std::string, W3dVertCPU*> Programs;
    Programs programs;
    void Remove() {
        W3dVertCPUDelete(programs.begin()->second);
        programs.erase(programs.begin());
    }
    ~ClipPrograms() { while (!programs.empty()) Remove(); }
    W3dVertCPU* Get(const std::string& source) {
        Programs::iterator it = programs.find(source);
        if (it != programs.end()) return it->second;
        if (programs.size() >= 8) Remove();
        std::string vs, fs, error;
        std::vector<W3dShaderInput> inputs;
        if (!W3dShaderSplit(source, vs, fs, inputs, error, false)) return NULL;
        return programs[source] = W3dFragmentCompile(fs, inputs, error);
    }
};

void ApplyClipShader(unsigned char* pixels, int w, int h, const W3dVideoModifier& m, float seconds) {
    if (m.shader.empty()) return;
    if (m.shader == W3dGlitchSource()) { Glitch(pixels, w, h, m, seconds); return; }
    static ClipPrograms cache;
    const W3dVertCPU* program = cache.Get(m.shader);
    if (!program) return;
    std::vector<unsigned char> result((size_t)w * h * 4);
    if (W3dFragmentApply(program, seconds, m.values, pixels, &result[0], w, h, m.amount))
        memcpy(pixels, &result[0], result.size());
}

void KeyPixels(unsigned char* p, size_t count, const W3dVideoModifier& m) {
    // Chroma distance ignores luminance. Neutral keys also need a luma test.
    const float* k = m.color;
    const float y = 0.2126f*k[0] + 0.7152f*k[1] + 0.0722f*k[2];
    const float cb = (k[2] - y) * 0.539f, cr = (k[0] - y) * 0.635f;
    const bool neutral = cb*cb + cr*cr < 0.0025f;
    const float low = m.params[0], high = low + (std::max)(0.0001f, m.params[1]);
    const int dominant = k[1] > k[0] ? (k[1] > k[2] ? 1 : 2) : (k[0] > k[2] ? 0 : 2);
    for (size_t i = 0; i < count; ++i, p += 4) {
        const float luma = (0.2126f*p[0] + 0.7152f*p[1] + 0.0722f*p[2]) / 255;
        const float u = (p[2]/255.0f - luma)*0.539f - cb, v = (p[0]/255.0f - luma)*0.635f - cr;
        const float d2 = u*u + v*v + (neutral ? (luma-y)*(luma-y) : 0);
        if (d2 >= high*high) continue;
        const float t = d2 <= low*low ? 0 : (sqrtf(d2) - low) / (high - low);
        const float remove = m.amount * (1 - t*t*(3 - 2*t));
        p[3] = VideoByte(p[3] * (1 - remove));
        const int other = (std::max)(p[(dominant+1)%3], p[(dominant+2)%3]);
        if (!neutral && p[dominant] > other)
            p[dominant] = VideoByte(p[dominant] - (p[dominant] - other) * remove * m.params[2]);
    }
}

void BalancePixels(unsigned char* p, size_t count, const W3dVideoModifier& m) {
    unsigned char lut[3][256];
    const float white = 0.2126f*m.color[0] + 0.7152f*m.color[1] + 0.0722f*m.color[2];
    if (white < 0.001f) return;
    for (int c = 0; c < 3; ++c) {
        const float gain = 1 + m.amount * (white / (std::max)(0.001f, m.color[c]) - 1);
        for (int i = 0; i < 256; ++i) lut[c][i] = VideoByte(i * gain);
    }
    for (size_t i = 0; i < count; ++i, p += 4)
        for (int c = 0; c < 3; ++c) p[c] = lut[c][p[c]];
}

void ApplyVideoModifiers(unsigned char* pixels, int w, int h, const W3dVideoModifierStack& stack,
                         bool useAlpha, int frame, bool preview, bool adjustment = false) {
    const size_t count = (size_t)w * h;
    if (!useAlpha) for (size_t i = 3; i < count * 4; i += 4) pixels[i] = 255;
    for (size_t i = 0; i < stack.size(); ++i) {
        const W3dVideoModifier& m = stack[i];
        if (!m.enabled || (m.type >= VideoMask && m.amount <= 0)) continue;
        if (m.type == VideoFlipX) {
            for (int y = 0; y < h; ++y) for (int x = 0; x < w / 2; ++x) {
                unsigned char* a = pixels + ((size_t)y * w + x) * 4;
                std::swap_ranges(a, a + 4, pixels + ((size_t)y * w + w - 1 - x) * 4);
            }
        } else if (m.type == VideoFlipY) {
            const size_t stride = (size_t)w * 4;
            for (int y = 0; y < h / 2; ++y)
                std::swap_ranges(pixels + y * stride, pixels + (y+1) * stride, pixels + (h-1-y) * stride);
        } else if (m.type == VideoMask) {
            if (m.maskCanvas && !adjustment) continue;
            const Pixels* source = StillPixels(m.maskPath);
            if (!source) continue;
            VideoMaskSample mask(source, m, (float)w / h);
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
                unsigned char& a = pixels[((size_t)y * w + x) * 4 + 3];
                a = VideoByte(a * MaskCoverage(mask, (x + 0.5f) / w, (y + 0.5f) / h));
            }
        } else if (m.type == VideoChroma) KeyPixels(pixels, count, m);
        else if (m.type == VideoWhiteBalance) BalancePixels(pixels, count, m);
        else if (m.type == VideoShader) ApplyClipShader(pixels, w, h, m, frame / (float)(AnimFPS > 0 ? AnimFPS : 24));
        else if (m.type >= VideoGrain) {
            const int types[] = {W3dPostGrain, W3dPostBloom, W3dPostColorCurve, W3dPostColorRamp};
            W3dPostEffect e;
            e.type = types[m.type - VideoGrain]; e.active = true; e.opt = m.option;
            e.v[0] = m.amount;
            std::copy(m.params, m.params + 5, e.v + 1);
            std::copy(m.color, m.color + 4, e.col);
            e.mapping = m.mapping;
            W3dPostFilterCPU(pixels, w, h, e, (unsigned)frame + 131u * m.id, preview);
        } else {
            const float amount = m.amount;
            const float exposure = m.type == VideoExposure ? powf(2.0f, amount) : 1.0f;
            for (size_t j = 0; j < count; ++j) {
                unsigned char* rgb = pixels + j * 4;
                const float luma = 0.2126f * rgb[0] + 0.7152f * rgb[1] + 0.0722f * rgb[2];
                for (int c = 0; c < 3; ++c) {
                    const float v = rgb[c];
                    switch (m.type) {
                        case VideoExposure: rgb[c] = VideoByte(v * exposure); break;
                        case VideoContrast: rgb[c] = VideoByte((v - 127.5f) * amount + 127.5f); break;
                        case VideoSaturation: rgb[c] = VideoByte(luma + (v - luma) * amount); break;
                        case VideoGrayscale: rgb[c] = VideoByte(v + (luma - v) * amount); break;
                        case VideoInvert: rgb[c] = VideoByte(v + (255.0f - 2.0f * v) * amount); break;
                    }
                }
            }
        }
    }
}
