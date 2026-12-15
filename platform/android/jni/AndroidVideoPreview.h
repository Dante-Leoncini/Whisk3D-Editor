#pragma once

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <vector>

// Owned by the preview worker. The editor supplies presentation timestamps
// from the same index used by the export path, including reordered frames.
class AndroidVideoPreview {
public:
    AndroidVideoPreview() = default;
    AndroidVideoPreview(const AndroidVideoPreview&) = delete;
    AndroidVideoPreview& operator=(const AndroidVideoPreview&) = delete;
    ~AndroidVideoPreview();

    bool Open(const char* path, int width, int height);
    bool Read(int64_t ptsUs, int width, int height, std::vector<unsigned char>& rgba);

private:
    bool Feed(bool& queued);
    bool OutputFormat();
    bool Convert(size_t index, const AMediaCodecBufferInfo& info, int width, int height,
                 std::vector<unsigned char>& rgba);

    AMediaExtractor* extractor = nullptr;
    AMediaCodec* codec = nullptr;
    int sourceW = 0, sourceH = 0, stride = 0, rows = 0;
    bool started = false, eos = false, planar = false, bt709 = false;
    int64_t lastPts = -1;
    std::vector<int> columns;
};
