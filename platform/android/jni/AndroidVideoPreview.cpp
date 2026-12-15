#include "AndroidVideoPreview.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <unistd.h>

namespace {
using Format = std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)>;

int Integer(AMediaFormat* format, const char* key) {
    int32_t value = 0;
    return AMediaFormat_getInt32(format, key, &value) ? value : 0;
}

unsigned char Channel(int value) {
    return (unsigned char)std::clamp((value + 128) >> 8, 0, 255);
}
}

AndroidVideoPreview::~AndroidVideoPreview() {
    if (started) AMediaCodec_stop(codec);
    if (codec) AMediaCodec_delete(codec);
    if (extractor) AMediaExtractor_delete(extractor);
}

bool AndroidVideoPreview::Open(const char* path, int width, int height) {
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192 || (width | height) & 1) return false;
    extractor = AMediaExtractor_new();
    if (!extractor) return false;
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    const off64_t size = lseek64(fd, 0, SEEK_END);
    const bool opened = size > 0 && AMediaExtractor_setDataSourceFd(extractor, fd, 0, size) == AMEDIA_OK;
    close(fd);
    if (!opened) return false;

    const size_t count = AMediaExtractor_getTrackCount(extractor);
    for (size_t i = 0; i < count; ++i) {
        Format format(AMediaExtractor_getTrackFormat(extractor, i), AMediaFormat_delete);
        const char* mime = nullptr;
        if (!format || !AMediaFormat_getString(format.get(), "mime", &mime)) return false;
        if (strncmp(mime, "video/", 6) != 0) continue;
        if (strcmp(mime, "video/avc") || Integer(format.get(), "rotation-degrees") ||
            Integer(format.get(), "width") != width || Integer(format.get(), "height") != height ||
            AMediaExtractor_selectTrack(extractor, i) != AMEDIA_OK) return false;
        sourceW = width;
        sourceH = height;
        codec = AMediaCodec_createDecoderByType(mime);
        if (!codec || AMediaCodec_configure(codec, format.get(), nullptr, nullptr, 0) != AMEDIA_OK) return false;
        started = AMediaCodec_start(codec) == AMEDIA_OK;
        return started;
    }
    return false;
}

bool AndroidVideoPreview::Feed(bool& queued) {
    if (eos) return true;
    const ssize_t index = AMediaCodec_dequeueInputBuffer(codec, 0);
    if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER) return true;
    if (index < 0) return false;
    size_t capacity = 0;
    uint8_t* data = AMediaCodec_getInputBuffer(codec, index, &capacity);
    if (!data) return false;
    const ssize_t bytes = AMediaExtractor_readSampleData(extractor, data, capacity);
    if (bytes < 0) {
        eos = true;
        return AMediaCodec_queueInputBuffer(codec, index, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) == AMEDIA_OK;
    }
    const int64_t pts = AMediaExtractor_getSampleTime(extractor);
    if (pts < 0 || (size_t)bytes > capacity ||
        AMediaCodec_queueInputBuffer(codec, index, 0, bytes, pts, 0) != AMEDIA_OK) return false;
    AMediaExtractor_advance(extractor);
    queued = true;
    return true;
}

bool AndroidVideoPreview::OutputFormat() {
    Format format(AMediaCodec_getOutputFormat(codec), AMediaFormat_delete);
    if (!format) return false;
    // Only standard I420 and NV12 layouts. Vendor-specific tiled buffers,
    // HDR and unsupported color spaces are handled by FFmpeg instead.
    const int color = Integer(format.get(), "color-format");
    const int standard = Integer(format.get(), "color-standard");
    if ((color != 19 && color != 21) || Integer(format.get(), "color-range") == 1 ||
        (standard != 0 && standard != 1 && standard != 2 && standard != 4) ||
        Integer(format.get(), "width") != sourceW || Integer(format.get(), "height") != sourceH) return false;
    planar = color == 19;
    bt709 = standard == 1;
    stride = Integer(format.get(), "stride");
    rows = Integer(format.get(), "slice-height");
    return stride >= sourceW && rows >= sourceH && stride <= 16384 && rows <= 16384 && !((stride | rows) & 1);
}

bool AndroidVideoPreview::Convert(size_t index, const AMediaCodecBufferInfo& info, int width, int height,
                                  std::vector<unsigned char>& rgba) {
    size_t capacity = 0;
    const uint8_t* data = AMediaCodec_getOutputBuffer(codec, index, &capacity);
    const size_t plane = (size_t)stride * rows;
    const size_t bytes = plane + plane / 2;
    if (!data || !plane || info.offset < 0 || (size_t)info.size < bytes ||
        (size_t)info.offset > capacity || bytes > capacity - info.offset) return false;
    const uint8_t* yPlane = data + info.offset;
    const uint8_t* uPlane = yPlane + plane;
    const uint8_t* vPlane = uPlane + (planar ? plane / 4 : 1);
    const int step = planar ? 1 : 2;
    if ((int)columns.size() != width) {
        columns.resize(width);
        for (int x = 0; x < width; ++x) columns[x] = (2*x + 1) * sourceW / (2*width);
    }
    // Downsample before expanding to RGBA. At half resolution each pixel
    // uses its 2x2 luma block and the corresponding chroma sample.
    const bool half = sourceW == 2*width && sourceH == 2*height;
    rgba.resize((size_t)width * height * 4);
    uint8_t* dst = rgba.data();
    for (int y = 0; y < height; ++y) {
        const int sy = (2*y + 1) * sourceH / (2*height);
        const uint8_t* row = yPlane + sy * stride;
        const int chroma = (sy / 2) * (stride / 2) * step;
        for (int x = 0; x < width; ++x) {
            const int sx = columns[x];
            const int uv = chroma + (sx / 2) * step;
            const int luma = half ? (row[sx] + row[sx-1] + row[sx-stride] + row[sx-stride-1] + 2) / 4 : row[sx];
            const int yy = 298 * (luma - 16);
            const int u = uPlane[uv] - 128, v = vPlane[uv] - 128;
            *dst++ = Channel(yy + (bt709 ? 459 : 409) * v);
            *dst++ = Channel(yy - (bt709 ? 55 : 100) * u - (bt709 ? 136 : 208) * v);
            *dst++ = Channel(yy + (bt709 ? 541 : 516) * u);
            *dst++ = 255;
        }
    }
    return true;
}

bool AndroidVideoPreview::Read(int64_t ptsUs, int width, int height, std::vector<unsigned char>& rgba) {
    if (!started || ptsUs < 0 || width <= 0 || height <= 0) return false;
    if (ptsUs <= lastPts || ptsUs - lastPts > 500000) {
        if (AMediaExtractor_seekTo(extractor, ptsUs, AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC) != AMEDIA_OK ||
            (lastPts >= 0 && AMediaCodec_flush(codec) != AMEDIA_OK)) return false;
        eos = false;
    }
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds(1);
    while (Clock::now() < deadline) {
        bool queued = false;
        if (!Feed(queued)) return false;
        AMediaCodecBufferInfo info = {};
        const ssize_t out = AMediaCodec_dequeueOutputBuffer(codec, &info, queued ? 0 : 2000);
        if (out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            if (!OutputFormat()) return false;
            continue;
        }
        if (out == AMEDIACODEC_INFO_TRY_AGAIN_LATER || out == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
        if (out < 0) return false;
        // FFprobe rounds to microseconds, MediaExtractor may truncate. Never
        // associate a different presentation timestamp with the requested key.
        const bool picture = info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG);
        const bool reached = picture && info.presentationTimeUs >= ptsUs - 2;
        const bool ok = reached && info.presentationTimeUs <= ptsUs + 2 && Convert(out, info, width, height, rgba);
        if (AMediaCodec_releaseOutputBuffer(codec, out, false) != AMEDIA_OK) return false;
        if (reached) {
            lastPts = ptsUs;
            return ok;
        }
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) return false;
    }
    return false;
}
