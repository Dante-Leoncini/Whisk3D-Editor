// ============================================================================
//  Video2DCache.cpp — ver Video2DCache.h.
// ============================================================================
#include "io/Video2DCache.h"
#include "io/StripMedia.h"
#include "io/VideoProxy.h"
#include "io/W3dZip.h"
#include "io/ProjectChanges.h"
#include "ViewPorts/Notifications.h"
#include "W3dLang.h"
#include <set>
#include "io/ProjectResources.h"
#include "io/Thumbnails.h"
#include "io/W3dContainer.h"
#include "objects/Sound.h"
#include "objects/W3dStrip.h"
#include "objects/W3dVideoModifiers.h"
#include "objects/ShaderCPU.h"
#include "render/PostProcess.h"
#include "objects/Textures.h"
#include "io/TextureModifiers.h"
#include "animation/Animation.h"
#include "render/RenderOptions.h"
#include "WhiskUI/objects/Image2D.h"
#include "WhiskUI/objects/Video2D.h"
#include "WhiskUI/io/Texture2D.h"
#include "WhiskUI/render/UIOverlay.h"
#include "w3dTexture.h"
#include "w3dGraphics.h"
#include "w3dFilesystem.h"
#include "w3dlog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>

#if defined(__linux__) || defined(__ANDROID__) || defined(__APPLE__) || defined(_WIN32)
#define W3D_STRIP_FFMPEG 1
#include <SDL2/SDL.h>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#endif

#ifdef __ANDROID__
#include <dlfcn.h>
#endif
#if defined(__ANDROID__) && __ANDROID_API__ >= 21
#define W3D_MEDIACODEC_PREVIEW
#include <chrono>
#include "platform/android/jni/AndroidVideoPreview.h"
#endif

#ifdef _WIN32
#include "io/W3dFfmpegWindows.h"
#endif

#ifndef _WIN32
#include <time.h>
#include <unistd.h>
unsigned W3dMsNow() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}
#else
#include <windows.h>
unsigned W3dMsNow() { return (unsigned)GetTickCount(); }
#endif

int g_w3dProxyQuality = 0;
namespace gfx = w3dEngine;
void W3dSetEditorAudioReader(int (*reader)(const std::string&, std::vector<unsigned char>&));
bool W3dTimelineScrubbing();

namespace {

#ifdef W3D_SYMBIAN
const int kPreviewVideoSize = 256;
#else
const int kPreviewVideoSize = 640;
#endif
const int kRenderVideoSize = 8192;

int PreviewLongSide(double aspect) {
    if (g_w3dProxyQuality <= 0 || !(aspect > 0)) return kPreviewVideoSize;
    const int size = (int)((std::min)(4096.0, g_w3dProxyQuality * (std::max)(aspect, 1.0/aspect)) + 0.5);
#ifdef W3D_SYMBIAN
    return (std::min)(size, kPreviewVideoSize);
#else
    return size;
#endif
}

#ifdef W3D_STRIP_FFMPEG
std::atomic<unsigned> mediaGeneration(0);

// FFmpeg needs a seekable disk file. Keep archive assets staged in a private
// directory whose filenames are unique across projects and clean it up on exit.
class MediaScratch {
    std::string dir;
    std::vector<std::string> files;
    unsigned count;
public:
    MediaScratch() : count(0) {}
    ~MediaScratch() {
        for (size_t i = 0; i < files.size(); ++i) remove(files[i].c_str());
        if (!dir.empty()) {
#ifdef _WIN32
            RemoveDirectoryA(dir.c_str());
#else
            rmdir(dir.c_str());
#endif
        }
    }
    std::string File(const char* extension) {
        if (dir.empty()) {
#ifdef _WIN32
            char temp[MAX_PATH + 1];
            const DWORD len = GetTempPathA(MAX_PATH, temp);
            if (!len || len >= MAX_PATH) return "";
            for (unsigned i = 0; i < 100 && dir.empty(); ++i) {
                char suffix[64];
                snprintf(suffix, sizeof suffix, "whisk3d-video-%lu-%u-%u",
                         (unsigned long)GetCurrentProcessId(), W3dMsNow(), i);
                const std::string candidate = std::string(temp) + suffix;
                if (CreateDirectoryA(candidate.c_str(), NULL)) dir = candidate;
            }
#else
#ifdef __ANDROID__
            const char* temp = SDL_AndroidGetInternalStoragePath();
            if (!temp || !*temp) return "";
#else
            const char* temp = getenv("TMPDIR");
            if (!temp || !*temp) temp = "/tmp";
#endif
            std::string pattern = std::string(temp) + "/whisk3d-video-XXXXXX";
            std::vector<char> buffer(pattern.begin(), pattern.end());
            buffer.push_back(0);
            if (mkdtemp(&buffer[0])) dir = &buffer[0];
#endif
        }
        if (dir.empty()) return "";
        char name[48];
        snprintf(name, sizeof name, "/media-%u%s", ++count, extension);
        files.push_back(dir + name);
        return files.back();
    }
};

MediaScratch& Scratch() {
    static MediaScratch scratch;
    return scratch;
}

std::string MediaSource(const std::string& path, bool refresh = false) {
    if (!W3dContainerExists(path) && path.compare(0, 4, "lib:") != 0) return path;
    static unsigned scene = 0;
    static std::map<std::string, std::string> files;
    const unsigned current = SceneCollection ? SceneCollection->serial : 0;
    if (current != scene) { files.clear(); scene = current; }
    std::map<std::string, std::string>::const_iterator found = files.find(path);
    if (!refresh && found != files.end()) return found->second;
    const std::string file = Scratch().File(".media");
    if (file.empty() || !W3dContainerExtract(path, file)) return "";
    files[path] = file;
    return file;
}

std::string QuoteMediaArg(const std::string& path) {
    if (path.empty()) return "";
#ifdef _WIN32
    if (path.find_first_of("\"\r\n") != std::string::npos) return "";
    return "\"" + path + "\"";
#else
    std::string result = "'";
    for (size_t i = 0; i < path.size(); ++i) {
        if (path[i] == '\'') result += "'\\''";
        else result += path[i];
    }
    return result + "'";
#endif
}

std::string MediaArgument(const std::string& path) { return QuoteMediaArg(MediaSource(path)); }

class MediaPipe {
    FILE* file = NULL;
#ifdef _WIN32
    void* process = NULL;
#endif

public:
    MediaPipe() = default;
    explicit MediaPipe(const std::string& command) { Open(command); }
    MediaPipe(const MediaPipe&) = delete;
    MediaPipe& operator=(const MediaPipe&) = delete;
    ~MediaPipe() { Close(); }
    FILE* Get() const { return file; }
    int Close() {
        if (!file) return -1;
#ifdef _WIN32
        const int result = W3dFfmpegCloseWindows(file, process);
        process = NULL;
#else
        const int result = pclose(file);
#endif
        file = NULL;
        return result;
    }
    void Open(const std::string& command);
};

void MediaPipe::Open(const std::string& command) {
    Close();
    if (command.empty()) return;
#ifdef __ANDROID__
    // Android can execute binaries installed with the APK, under its native library directory.
    static const std::string nativeDir = [] {
        Dl_info info;
        if (!dladdr(reinterpret_cast<const void*>(&QuoteMediaArg), &info) || !info.dli_fname) return std::string();
        const std::string path(info.dli_fname);
        const size_t slash = path.find_last_of('/');
        return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
    }();
    const size_t split = command.find(' ');
    if (nativeDir.empty() || split == std::string::npos) return;
    const std::string tool = nativeDir + "libw3d_" + command.substr(0, split) + ".so";
    if (access(tool.c_str(), X_OK) != 0) return;
    file = popen(("exec " + QuoteMediaArg(tool) + command.substr(split) + " 2>/dev/null").c_str(), "r");
#elif defined(_WIN32)
    const size_t split = command.find(' ');
    if (split == std::string::npos) return;
    const std::string tool = command.substr(0, split);
    if (tool == "ffmpeg" || tool == "ffprobe")
        file = W3dFfmpegOpenWindows(command.substr(split + 1), false, process,
                                   tool == "ffmpeg" ? L"ffmpeg.exe" : L"ffprobe.exe");
#else
    file = popen((command + " 2>/dev/null").c_str(), "r");
#endif
}

bool ReadExact(FILE* pipe, unsigned char* pixels, size_t bytes) {
    size_t offset = 0;
    while (offset < bytes) {
        const size_t n = fread(pixels + offset, 1, bytes - offset, pipe);
        if (!n) return false;
        offset += n;
    }
    return true;
}

std::string Probe(const std::string& path, const char* options) {
    const std::string input = QuoteMediaArg(path);
    if (input.empty()) return "";
    std::string text;
    MediaPipe pipe(std::string("ffprobe -v error ") + options + " " + input);
    if (pipe.Get()) {
        char line[512];
        while (fgets(line, sizeof line, pipe.Get())) text += line;
    }
    return text;
}

bool DecodeAudioFile(const std::string& path, std::vector<unsigned char>& bytes) {
    const std::string input = QuoteMediaArg(path);
    if (input.empty()) return false;
    MediaPipe pipe("ffmpeg -nostdin -v error -i " + input + " -map 0:a:0 -vn -ar 48000 -ac 2 -f s16le pipe:1");
    if (!pipe.Get()) return false;
    const unsigned char wav[] = {
        'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,
        128,187,0,0,0,238,2,0,4,0,16,0,'d','a','t','a',0,0,0,0
    };
    bytes.assign(wav, wav + sizeof wav);
    unsigned char block[16384];
    size_t n;
    const size_t limit = 512u * 1024u * 1024u;
    while ((n = fread(block, 1, sizeof block, pipe.Get())) != 0 && bytes.size() + n <= limit)
        bytes.insert(bytes.end(), block, block + n);
    const bool ok = pipe.Close() == 0 && n == 0 && bytes.size() > sizeof wav;
    if (!ok) { bytes.clear(); return false; }
    const unsigned size = (unsigned)bytes.size();
    for (int i = 0; i < 4; ++i) {
        bytes[4 + i] = (unsigned char)((size - 8u) >> (8 * i));
        bytes[40 + i] = (unsigned char)((size - 44u) >> (8 * i));
    }
    return true;
}

bool PullAudio(const std::string& path, std::vector<unsigned char>& bytes) {
    return DecodeAudioFile(MediaSource(path), bytes);
}

struct AudioDecoderSetup {
    AudioDecoderSetup() { W3dStripReadAudio = PullAudio; }
} audioDecoderSetup;
#endif

struct Pixels {
    int w, h;
    unsigned revision;
    double aspect;
    bool opaque;
    std::vector<unsigned char> rgba;
    Pixels() : w(0), h(0), revision(0), aspect(0), opaque(false) {}
};

#include "VideoProxy.inl"

#ifdef W3D_STRIP_FFMPEG
W3dStripMediaInfo ReadMediaInfo(const std::string& path, bool firstFrame = false);

std::string FrameCommand(const std::string& path, const W3dStripMediaInfo& info,
                         double time, int width, int height, bool still) {
    const std::string input = QuoteMediaArg(path);
    if (input.empty()) return "";
    // Read from the beginning for library thumbnails, excluding embedded cover art.
    const bool firstFrame = time < 0.0;
    char seek[64] = {0}, scale[128];
    if (!firstFrame) snprintf(seek, sizeof seek, " -ss %.8f", time);
    snprintf(scale, sizeof scale, " -vf scale=%d:%d -pix_fmt rgba -threads 1 -f rawvideo pipe:1", width, height);
    return std::string("ffmpeg -nostdin -v error -threads 2") + seek +
           (info.alphaDecoder.empty() ? " " : " -c:v " + info.alphaDecoder + " ") +
           "-i " + input + " -map 0:V:0 -an -sn -dn -vsync 0" +
           (still ? " -frames:v 1" : "") + scale;
}

struct Decoder {
    Pixels pixels;
    MediaPipe pipe;
    int index;
    unsigned lastUse;
#ifdef W3D_MEDIACODEC_PREVIEW
    std::unique_ptr<AndroidVideoPreview> android;
    bool fallback = false;
#endif
    Decoder() : index(-1), lastUse(0) {}
    void Close() { pipe.Close(); }
};

using DecoderMap = std::map<std::string, Decoder>;
DecoderMap& VideoDecoders() {
    thread_local DecoderMap decoders;
    return decoders;
}

#ifdef W3D_MEDIACODEC_PREVIEW
bool DecodeAndroidPreview(Decoder& decoder, const std::string& path, const W3dStripMediaInfo& info,
                          int64_t ptsUs, int width, int height) {
    if (decoder.fallback) return false;
    if (!decoder.android) {
        // Keep room for a crossfade, but don't hold a hardware codec for every cut.
        Decoder* oldest = nullptr;
        int active = 0;
        for (auto& entry : VideoDecoders()) {
            Decoder& other = entry.second;
            if (!other.android) continue;
            ++active;
            if (!oldest || other.lastUse < oldest->lastUse) oldest = &other;
        }
        if (active >= 2) {
            // A third simultaneous track must not reopen all three codecs on
            // every frame. Let FFmpeg handle it if both slots are still busy.
            if (decoder.lastUse - oldest->lastUse <= 4) {
                decoder.fallback = true;
                return false;
            }
            oldest->android.reset();
        }
        decoder.android.reset(new AndroidVideoPreview());
        if (!decoder.android->Open(path.c_str(), info.width, info.height)) decoder.android.reset();
    }
    if (decoder.android && decoder.android->Read(ptsUs, width, height, decoder.pixels.rgba)) return true;
    decoder.android.reset();
    decoder.fallback = true;
    return false;
}
#endif

int MediaFrameIndex(const W3dStripMediaInfo& info, double time) {
    const int maxFrame = (std::max)(0, (int)ceil(info.duration * info.fps - 1e-5) - 1);
    return (std::min)(maxFrame, (std::max)(0, (int)floor(time * info.fps + 1e-5)));
}

struct VideoTiming {
    std::vector<double> pts;
    double origin, tolerance;
    VideoTiming() : origin(0), tolerance(0.000001) {}
};

VideoTiming ReadVideoTiming(const std::string& path) {
    VideoTiming timing;
    // Packet timestamps are available without decoding the video. Sorting them gives
    // presentation order, including sources with B-frames or variable frame rate.
    const std::string output = Probe(path, "-select_streams V:0 -show_packets -show_streams -show_format "
        "-show_entries packet=pts_time,flags:stream=time_base:format=start_time -of compact=p=1:nk=0");
    bool missingPts = false;
    for (size_t begin = 0; begin < output.size();) {
        const size_t end = output.find('\n', begin);
        const std::string line = output.substr(begin, end - begin);
        if (line.compare(0, 7, "packet|") == 0) {
            const size_t flags = line.find("|flags=");
            const size_t flagValue = flags == std::string::npos ? line.size() : flags + 7;
            const size_t flagEnd = line.find('|', flagValue);
            if (line.substr(flagValue, flagEnd - flagValue).find('D') == std::string::npos) {
                const size_t pos = line.find("|pts_time=");
                char* last = NULL;
                const char* value = pos == std::string::npos ? "" : line.c_str() + pos + 10;
                const double seconds = strtod(value, &last);
                if (last == value || !std::isfinite(seconds)) missingPts = true;
                else timing.pts.push_back(seconds);
            }
        } else if (line.compare(0, 18, "format|start_time=") == 0) {
            timing.origin = atof(line.c_str() + 18);
        } else if (line.compare(0, 17, "stream|time_base=") == 0) {
            int num = 0, den = 0;
            if (sscanf(line.c_str() + 17, "%d/%d", &num, &den) == 2 && num > 0 && den > 0)
                timing.tolerance += (std::min)(0.001, 0.5 * num / den);
        }
        if (end == std::string::npos) break;
        begin = end + 1;
    }
    if (missingPts) timing.pts.clear();
    std::sort(timing.pts.begin(), timing.pts.end());
    return timing;
}

const Pixels* DecodeVideoPixels(const std::string& path, const W3dStripMediaInfo& info, double time, int widthLimit,
                                unsigned clip) {
    if (info.width <= 0 || info.height <= 0 || info.duration <= 0.0) return NULL;
    DecoderMap& decoders = VideoDecoders();
    thread_local std::map<std::string, VideoTiming> timings;
    thread_local unsigned decoderGeneration = 0;
    const unsigned generation = mediaGeneration.load();
    if (decoderGeneration != generation) {
        decoders.clear();
        timings.clear();
        decoderGeneration = generation;
    }
    std::map<std::string, VideoTiming>::const_iterator timingIt = timings.find(path);
    if (timingIt == timings.end()) {
        if (timings.size() >= 16) timings.erase(timings.begin());
        timingIt = timings.insert(std::make_pair(path, ReadVideoTiming(path))).first;
    }
    const VideoTiming& timing = timingIt->second;
    int frame = MediaFrameIndex(info, time);
    if (!timing.pts.empty())
        frame = (std::max)(0, (int)(std::upper_bound(timing.pts.begin(), timing.pts.end(),
                                                   time + timing.origin + timing.tolerance) - timing.pts.begin()) - 1);
    // Rendering and scrubbing may use different resolutions.
    const double aspect = info.displayAspect > 0.0 ? info.displayAspect : (double)info.width / info.height;
    const int size = (std::min)(widthLimit, (std::max)(info.width, info.height));
    const int width = (std::max)(1, (int)floor(size * (std::min)(1.0, aspect) + 0.5));
    const int height = (std::max)(1, (int)floor(size * (std::min)(1.0, 1.0 / aspect) + 0.5));
    char suffix[64]; snprintf(suffix, sizeof suffix, ":%dx%d:%u", width, height, clip);
    const std::string key = path + suffix;
    if (decoders.size() >= 5 && decoders.find(key) == decoders.end()) {
        std::map<std::string, Decoder>::iterator least = decoders.begin();
        for (std::map<std::string, Decoder>::iterator d = least; d != decoders.end(); ++d)
            if (d->second.lastUse < least->second.lastUse) least = d;
        decoders.erase(least);
    }
    Decoder& decoder = decoders[key];
    thread_local unsigned serial = 0;
    decoder.lastUse = ++serial;
    if (decoder.index == frame && !decoder.pixels.rgba.empty()) return &decoder.pixels;
    decoder.pixels.w = width;
    decoder.pixels.h = height;
    decoder.pixels.aspect = aspect;
    decoder.pixels.opaque = info.avc420;
#ifdef W3D_MEDIACODEC_PREVIEW
    // Only previews use the phone decoder. Export always uses the original
    // FFmpeg pipeline, as do alpha clips and sources without reliable PTS.
    if (widthLimit < kRenderVideoSize && info.avc420 && !timing.pts.empty() &&
        DecodeAndroidPreview(decoder, path, info, llround(timing.pts[frame] * 1000000.0), width, height)) {
        decoder.index = frame;
        decoder.pixels.revision = ++serial;
        return &decoder.pixels;
    }
#endif
    if (!decoder.pipe.Get() || frame < decoder.index || frame - decoder.index > 8) {
        decoder.Close();
        int first = frame;
        double seek = (std::max)(0.0, (frame - 0.5) / info.fps);
        if (!timing.pts.empty()) {
            const double target = timing.pts[frame];
            first = (int)(std::lower_bound(timing.pts.begin(), timing.pts.end(), target) - timing.pts.begin());
            seek = first == 0 ? 0.0 : (std::max)(0.0, (timing.pts[first - 1] + target) * 0.5 - timing.origin);
        }
        const std::string command = FrameCommand(path, info, seek, width, height, false);
        if (command.empty()) return NULL;
        decoder.pipe.Open(command);
        decoder.index = first - 1;
        decoder.pixels.rgba.resize((size_t)width * height * 4);
    }
    if (!decoder.pipe.Get()) return NULL;
    while (decoder.index < frame) {
        if (!ReadExact(decoder.pipe.Get(), &decoder.pixels.rgba[0], decoder.pixels.rgba.size())) {
            decoder.Close();
            decoder.pixels.rgba.clear();
            return NULL;
        }
        ++decoder.index;
    }
    decoder.pixels.revision = ++serial;
    return &decoder.pixels;
}

const Pixels* VideoPixels(const std::string& requested, double time, int widthLimit, unsigned clip) {
    const std::string path = MediaSource(requested);
    const W3dStripMediaInfo& info = W3dStripMediaProbe(path);
    return DecodeVideoPixels(path, info, time, widthLimit, clip);
}

enum MediaWork { ReadMetadata, DecodePreview, DecodeThumbnail, DecodeEditorAudio, DecodeFirstFrame };

struct MediaJob {
    MediaWork work;
    Proxy::Frame proxy;
    std::string path;
    W3dStripMediaInfo info;
    int index, width, height;
    double time;
    unsigned ticket, generation, clip;
    bool prefetch, keep;
    MediaJob() : work(ReadMetadata), index(0), width(0), height(0), time(0), ticket(0), generation(0), clip(0), prefetch(false), keep(false) {}
};

bool EarlierJob(const MediaJob& a, const MediaJob& b) {
    if (a.prefetch != b.prefetch) return !a.prefetch;
    if (a.keep != b.keep) return !a.keep; // paused and scrub requests take priority over playback samples
    return a.ticket < b.ticket;
}

struct MediaResult {
    W3dStripMediaInfo info;
    Pixels pixels;
    std::vector<unsigned char> wav;
    int index;
    unsigned ticket;
};

// Workers receive only paths and values. Texture uploads and all scene access stay on the editor thread.
class MediaPreviewQueue {
    typedef std::map<std::string, MediaJob> Jobs;
    typedef std::map<std::string, std::shared_ptr<MediaResult> > Results;
    std::mutex mutex;
    std::condition_variable wake;
    Jobs jobs;
    Results results;
    std::string decoding;
    int decodingIndex;
    bool stopped;
    unsigned ticket, generation;
    std::thread worker;

    void Run() {
        for (;;) {
            MediaJob job;
            std::string key;
            {
                std::unique_lock<std::mutex> lock(mutex);
                const auto ready = [this] { return stopped || !jobs.empty(); };
#ifdef W3D_MEDIACODEC_PREVIEW
                // Release scarce decoder slots while paused. Stop/close outside
                // the queue lock, so scrubbing can still submit a new request.
                if (!VideoDecoders().empty() && !wake.wait_for(lock, std::chrono::seconds(10), ready)) {
                    lock.unlock();
                    VideoDecoders().clear();
                    continue;
                }
#endif
                wake.wait(lock, ready);
                if (stopped) return;
                Jobs::iterator next = jobs.begin();
                for (Jobs::iterator it = jobs.begin(); it != jobs.end(); ++it)
                    if (EarlierJob(it->second, next->second)) next = it;
                key = next->first;
                job = next->second;
                jobs.erase(next);
                if (job.generation != mediaGeneration.load()) continue;
                decoding = key;
                decodingIndex = job.index;
            }
            std::shared_ptr<MediaResult> result(new MediaResult());
            result->index = job.index;
            result->ticket = job.ticket;
            if (job.work == ReadMetadata) result->info = ReadMediaInfo(job.path);
            else if (job.work == DecodeEditorAudio) {
                if (!DecodeAudioFile(job.path, result->wav)) result->wav.clear();
            }
            else if (!job.proxy.file.empty()) {
                static std::atomic<unsigned> revision(0x40000000u);
                if (job.proxy.Read(result->pixels, job.info.displayAspect, job.width))
                    result->pixels.revision = ++revision;
            }
            else if (job.work == DecodePreview) {
                const Pixels* pixels = DecodeVideoPixels(job.path, job.info, job.time, job.width, job.clip);
                if (pixels) result->pixels = *pixels;
            } else {
                const bool first = job.work == DecodeFirstFrame;
                const W3dStripMediaInfo info = first ? ReadMediaInfo(job.path, true) : job.info;
                const double time = first ? -1.0 : (job.index + 0.5) * info.duration / W3dStripThumbnails::Count;
                int width = job.width, height = job.height;
                if (first && info.displayAspect > 0.0) {
                    width = (std::max)(1, (int)floor(job.width * (std::min)(1.0, info.displayAspect) + 0.5));
                    height = (std::max)(1, (int)floor(job.width * (std::min)(1.0, 1.0 / info.displayAspect) + 0.5));
                }
                const std::string command = width > 0 && height > 0 ? FrameCommand(job.path, info, time, width, height, true) : "";
                MediaPipe pipe(command);
                if (pipe.Get()) {
                    result->pixels.w = width;
                    result->pixels.h = height;
                    std::vector<unsigned char>& rgba = result->pixels.rgba;
                    rgba.resize((size_t)width * height * 4);
                    if (!ReadExact(pipe.Get(), &rgba[0], rgba.size())) rgba.clear();
                }
            }
            {
                std::lock_guard<std::mutex> lock(mutex);
                decoding.clear();
                if (job.generation != mediaGeneration.load()) continue;
                results[key] = result;
                // A forced 1080p frame can be 8 MiB. Bound the decoder's staging
                // area separately from the timeline cache.
                size_t pixelBytes = 0;
                for (Results::const_iterator it = results.begin(); it != results.end(); ++it)
                    pixelBytes += it->second->pixels.rgba.size();
                while (results.size() > 24 || (results.size() > 1 && pixelBytes > 48u*1024u*1024u)) {
                    Results::iterator oldest = results.begin();
                    for (Results::iterator it = results.begin(); it != results.end(); ++it)
                        if (it->second->ticket < oldest->second->ticket) oldest = it;
                    pixelBytes -= oldest->second->pixels.rgba.size();
                    results.erase(oldest);
                }
            }
            SDL_Event ready;
            memset(&ready, 0, sizeof ready);
            ready.type = SDL_USEREVENT;
            if (SDL_WasInit(SDL_INIT_EVENTS)) SDL_PushEvent(&ready);
        }
    }

public:
    MediaPreviewQueue() : decodingIndex(-1), stopped(false), ticket(0), generation(0), worker(&MediaPreviewQueue::Run, this) {}
    ~MediaPreviewQueue() {
        { std::lock_guard<std::mutex> lock(mutex); stopped = true; }
        wake.notify_one();
        worker.join();
    }

    std::shared_ptr<const MediaResult> Get(const std::string& key, const MediaJob& wanted, bool& exact, bool consume = false, bool request = true) {
        std::lock_guard<std::mutex> lock(mutex);
        const unsigned current = mediaGeneration.load();
        if (generation != current) {
            jobs.clear();
            results.clear();
            decoding.clear();
            generation = current;
        }
        Results::const_iterator found = results.find(key);
        exact = found != results.end() && found->second->index == wanted.index;
        if (!exact && request) {
            if (wanted.work == DecodePreview && !wanted.prefetch && !wanted.keep) {
                for (Jobs::iterator it = jobs.begin(); it != jobs.end();) {
                    const MediaJob& pending = it->second;
                    if (it->first != key && pending.clip == wanted.clip && pending.path == wanted.path &&
                        (!pending.prefetch || fabs(pending.time - wanted.time) > 0.2))
                        it = jobs.erase(it);
                    else ++it;
                }
            }
            const Jobs::iterator waiting = jobs.find(key);
            if (waiting != jobs.end() && !wanted.prefetch) {
                if (waiting->second.prefetch || !wanted.keep) waiting->second.keep = wanted.keep;
                waiting->second.prefetch = false;
            }
            if ((decoding != key || decodingIndex != wanted.index) && (waiting == jobs.end() || waiting->second.index != wanted.index)) {
                if (jobs.size() >= 24 && waiting == jobs.end()) {
                    Jobs::iterator oldest = jobs.end();
                    for (Jobs::iterator it = jobs.begin(); it != jobs.end(); ++it)
                        if ((!wanted.prefetch || it->second.prefetch) && (oldest == jobs.end() ||
                            (it->second.prefetch != oldest->second.prefetch ? it->second.prefetch :
                             it->second.ticket < oldest->second.ticket))) oldest = it;
                    if (oldest == jobs.end()) return std::shared_ptr<const MediaResult>();
                    jobs.erase(oldest);
                }
                const unsigned order = waiting == jobs.end() ? ++ticket : waiting->second.ticket;
                MediaJob& job = jobs[key];
                job = wanted;
                job.ticket = order;
                job.generation = current;
                wake.notify_one();
            }
        } else if (exact) jobs.erase(key);
        if (found == results.end()) return std::shared_ptr<const MediaResult>();
        const std::shared_ptr<const MediaResult> result = found->second;
        if (exact && consume) results.erase(found);
        return result;
    }
};

typedef std::map<std::string, W3dStripMediaInfo> MediaMetadata;
MediaMetadata& VideoMetadata() { static MediaMetadata metadata; return metadata; }

const W3dStripMediaInfo* TryMediaInfo(const std::string& path) {
    if (path.empty()) return NULL;
    MediaMetadata& cache = VideoMetadata();
    MediaMetadata::const_iterator known = cache.find(path);
    if (known != cache.end()) return &known->second;
    static MediaPreviewQueue probes;
    MediaJob probe;
    probe.path = path;
    bool exact;
    const std::shared_ptr<const MediaResult> result = probes.Get(path, probe, exact);
    return exact ? &cache.insert(std::make_pair(path, result->info)).first->second : NULL;
}

int TryEditorAudio(const std::string& requested, std::vector<unsigned char>& wav) {
    const std::string path = MediaSource(requested);
    if (path.empty()) return 0;
    static MediaPreviewQueue audio;
    MediaJob job;
    job.work = DecodeEditorAudio;
    job.path = path;
    bool exact;
    const std::shared_ptr<const MediaResult> result = audio.Get(path, job, exact, true);
    if (!exact) return 1;
    if (result->wav.empty()) return 0;
    wav = result->wav;
    return 2;
}

struct EditorAudioHook {
    EditorAudioHook() {
        W3dSetEditorAudioReader(TryEditorAudio);
    }
} editorAudioHook;

const W3dStripMediaInfo* PreviewInfo(const std::string& source) {
    if (!g_modRenderMode) {
        if (const Proxy::Clip* proxy = Proxy::Find(source)) return &proxy->info;
    }
    return TryMediaInfo(MediaSource(source));
}

enum PreviewDecode { PreviewExact, PreviewAhead, PreviewPlayback, PreviewLookup };

std::shared_ptr<const MediaResult> PreviewVideoPixels(const std::string& path, const W3dStripMediaInfo& info, double time,
                                                       unsigned object, bool& exact, PreviewDecode mode = PreviewExact) {
    if (info.width <= 0 || info.height <= 0 || info.duration <= 0.0) return std::shared_ptr<const MediaResult>();
    time = (std::min)(time, info.duration);
    static MediaPreviewQueue previews;
    MediaJob job;
    job.work = DecodePreview;
    const Proxy::Clip* proxy = g_modRenderMode ? NULL : Proxy::Find(path);
    if (proxy) job.proxy = proxy->At(time);
    job.path = proxy ? path : MediaSource(path);
    job.info = info;
    job.time = time;
    job.width = PreviewLongSide(info.displayAspect);
    job.clip = object;
    job.prefetch = mode == PreviewAhead;
    job.keep = mode == PreviewPlayback;
    char clip[64];
    snprintf(clip, sizeof clip, "\n%u\n%.9f", object, time);
    // Two instances of the same file can request different frames in one composite.
    const std::string key = (proxy ? "proxy:" : "video:") + job.path + clip;
    const std::shared_ptr<const MediaResult> result = previews.Get(key, job, exact, false, mode != PreviewLookup);
    if (proxy && exact && result->pixels.rgba.empty()) {
        Proxy::clips[path].first.file.clear();
        Notify(T("Damaged proxy. Using original video"),true);
        exact = false;
        g_redraw = true;
    }
    return exact ? result : std::shared_ptr<const MediaResult>();
}
#else
const Pixels* VideoPixels(const std::string& source, double time, int limit, unsigned) {
    const Proxy::Clip* proxy = Proxy::Find(source);
    static Pixels pixels;
    static Proxy::Frame previous;
    static int lastLimit = 0;
    static unsigned revision = 0, scene = 0;
    const unsigned current = SceneCollection ? SceneCollection->serial : 0;
    if (!proxy) return NULL;
    const Proxy::Frame frame = proxy->At(time);
    if (scene == current && lastLimit == limit && previous.file == frame.file &&
        previous.offset == frame.offset && previous.crc == frame.crc && !pixels.rgba.empty())
        return &pixels;
    if (!frame.Read(pixels, proxy->info.displayAspect, limit)) return NULL;
    previous = frame;
    lastLimit = limit;
    scene = current;
    pixels.revision = ++revision;
    return &pixels;
}
#endif

typedef std::map<std::string, Pixels> ImageCache;
ImageCache& StillImages() { static ImageCache cache; return cache; }
ImageCache& EvaluatedImages() { static ImageCache cache; return cache; }

const Pixels* StillPixels(const std::string& path) {
    if (path.empty()) return NULL;
    ImageCache& images = StillImages();
    static unsigned scene = 0;
    const unsigned current = SceneCollection ? SceneCollection->serial : 0;
    if (scene != current) {
        images.clear();
        EvaluatedImages().clear();
        scene = current;
    }
    std::map<std::string, Pixels>::iterator it = images.find(path);
    if (it == images.end()) {
        Pixels& image = images[path];
        static unsigned imageRevision = 0x80000000u;
        image.revision = ++imageRevision;
        unsigned char* rgba = NULL;
        if (gfx::DecodeImage(path.c_str(), &rgba, &image.w, &image.h) && rgba && image.w > 0 && image.h > 0)
            image.rgba.assign(rgba, rgba + (size_t)image.w * image.h * 4);
        if (rgba) gfx::FreeImage(rgba);
        return image.rgba.empty() ? NULL : &image;
    }
    return it->second.rgba.empty() ? NULL : &it->second;
}

double StripSourceTime(const W3dStrip& strip, int frame) {
    const int fps = AnimFPS > 0 ? AnimFPS : 24;
    return (std::max)(0.0, (frame - strip.start + strip.source) / (double)fps);
}

double VideoTime(double sourceTime, double duration, bool loop) {
    return loop && duration > 0.0 ? fmod(sourceTime, duration) : sourceTime;
}

unsigned char VideoByte(float value) {
    return (unsigned char)((std::max)(0.0f, (std::min)(255.0f, value)) + 0.5f);
}

struct VideoMaskSample {
    const Pixels* image;
    unsigned revision;
    float amount, x, y, ux, uy, vx, vy;
    VideoMaskSample(const Pixels* source, const W3dVideoModifier& mod, float aspect)
        : image(source), revision(source->revision), amount(mod.amount), x(0.5f + mod.maskX), y(0.5f + mod.maskY) {
        const float angle = mod.maskRotation * 0.01745329252f;
        const float cosine = cosf(angle), sine = sinf(angle);
        ux = cosine / mod.maskScaleX;
        uy = sine / (aspect * mod.maskScaleX);
        vx = -sine * aspect / mod.maskScaleY;
        vy = cosine / mod.maskScaleY;
    }
};

std::vector<VideoMaskSample> MaskSamples(const W3dVideoModifierStack& stack, bool canvas, float aspect = 1.0f) {
    std::vector<VideoMaskSample> masks;
    for (size_t i = 0; i < stack.size(); ++i) {
        const W3dVideoModifier& effect = stack[i];
        if (!effect.enabled || effect.type != VideoMask || effect.amount <= 0 || effect.maskCanvas != canvas) continue;
        if (const Pixels* mask = StillPixels(effect.maskPath))
            masks.push_back(VideoMaskSample(mask, effect, aspect));
    }
    return masks;
}

float MaskCoverage(const VideoMaskSample& mask, float u, float v) {
    const Pixels& image = *mask.image;
    const float dxMask = u - mask.x, dyMask = v - mask.y;
    u = 0.5f + dxMask * mask.ux + dyMask * mask.uy;
    v = 0.5f + dxMask * mask.vx + dyMask * mask.vy;
    if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f) return 1.0f - mask.amount;
    const float x = (std::max)(0.0f, (std::min)(image.w - 1.0f, u * image.w - 0.5f));
    const float y = (std::max)(0.0f, (std::min)(image.h - 1.0f, v * image.h - 0.5f));
    const int x0 = (int)x, y0 = (int)y;
    const int cornersX[] = {x0, (std::min)(image.w - 1, x0 + 1)};
    const int cornersY[] = {y0, (std::min)(image.h - 1, y0 + 1)};
    const float dx = x - x0, dy = y - y0;
    const float wx[] = {1.0f - dx, dx}, wy[] = {1.0f - dy, dy};
    float coverage = 0;
    for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
        const unsigned char* p = &image.rgba[((size_t)cornersY[j] * image.w + cornersX[i]) * 4];
        coverage += wx[i] * wy[j] * (0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]) * p[3];
    }
    return 1.0f + mask.amount * (coverage / (255.0f * 255.0f) - 1.0f);
}

#include "MediaEffects.inl"

int EffectFrame(const W3dVideoModifierStack& stack, int frame) {
    for (size_t i = 0; i < stack.size(); ++i) if (stack[i].Timed()) return frame;
    return 0;
}

struct AdjustedVideoFrame {
    Pixels pixels;
    W3dVideoModifierStack modifiers;
    unsigned texture, uploadedRevision;
    int uploadedW, uploadedH;
    std::string path;
    bool useAlpha, preview;
    int effectFrame;
    unsigned generation;
    AdjustedVideoFrame() : texture(0), uploadedRevision(0), uploadedW(0), uploadedH(0), useAlpha(false), preview(false), effectFrame(0), generation(0) {}
};

typedef std::map<unsigned, AdjustedVideoFrame> ClipPreviewCache;
ClipPreviewCache& ClipPreviews() { static ClipPreviewCache cache; return cache; }

bool HasClipFilters(const W3dVideoModifierStack& stack, bool adjustment) {
    for (size_t i = 0; i < stack.size(); ++i) {
        const W3dVideoModifier& m = stack[i];
        if (!m.enabled || (!adjustment && m.type == VideoMask && m.maskCanvas) || (m.type >= VideoMask && m.amount <= 0)) continue;
        if (m.type == VideoShader && (m.shader.empty() ||
            (m.shader == W3dGlitchSource() && !m.values.empty() && m.values[0] <= 0))) continue;
        return true;
    }
    return false;
}

const Pixels* AdjustVideoFrame(const Pixels* source, const W3dVideoModifierStack& stack,
                               bool useAlpha, AdjustedVideoFrame& frame, int time, bool preview) {
    if (!source) return NULL;
    if (!HasClipFilters(stack, false)) {
        if (!frame.modifiers.empty()) { frame.modifiers.clear(); frame.uploadedRevision = 0; }
        return source;
    }
    if (frame.pixels.revision != source->revision || frame.modifiers != stack || frame.useAlpha != useAlpha ||
        frame.generation != g_w3dTexturesGen || frame.effectFrame != time || frame.preview != preview) {
        frame.effectFrame = time;
        frame.generation = g_w3dTexturesGen;
        frame.preview = preview;
        frame.pixels = *source;
        frame.modifiers = stack;
        frame.uploadedRevision = 0;
        frame.useAlpha = useAlpha;
        ApplyVideoModifiers(&frame.pixels.rgba[0], source->w, source->h, stack, useAlpha, time, preview);
    }
    return &frame.pixels;
}

AdjustedVideoFrame& EditorCache(unsigned serial, const std::string& path) {
    ClipPreviewCache& preview = ClipPreviews();
#ifdef W3D_SYMBIAN
    const size_t limit = 2;
#else
    const size_t limit = 8;
#endif
    if (preview.size() >= limit && preview.find(serial) == preview.end()) {
        std::map<unsigned, AdjustedVideoFrame>::iterator i = preview.begin();
        if (i->second.texture) gfx::DeleteTexture(i->second.texture);
        preview.erase(i);
    }
    AdjustedVideoFrame& cache = preview[serial];
    if (cache.path != path) {
        if (cache.texture) gfx::DeleteTexture(cache.texture);
        cache = AdjustedVideoFrame();
        cache.path = path;
    }
    return cache;
}

void UploadClip(AdjustedVideoFrame& cache, const Pixels* pixels) {
    if (pixels && cache.texture && (cache.uploadedW != pixels->w || cache.uploadedH != pixels->h)) {
        gfx::DeleteTexture(cache.texture);
        cache.texture = 0;
    }
#ifdef W3D_SYMBIAN
    if (pixels && (!cache.texture || cache.uploadedRevision != pixels->revision)) {
        // Preserve normalized UVs for ordinary 2D elements by filling a POT
        // texture of the same aspect on both allocation and subsequent updates.
        int pw = 1, ph = 1;
        while (pw < pixels->w && pw < 1024) pw <<= 1;
        while (ph < pixels->h && ph < 1024) ph <<= 1;
        const unsigned char* rgba = &pixels->rgba[0];
        std::vector<unsigned char> scaled;
        if (pw != pixels->w || ph != pixels->h) {
            scaled.resize((size_t)pw * ph * 4);
            for (int y = 0; y < ph; ++y) {
                const unsigned char* row = rgba + (size_t)(y * pixels->h / ph) * pixels->w * 4;
                for (int x = 0; x < pw; ++x)
                    memcpy(&scaled[((size_t)y * pw + x) * 4], row + (x * pixels->w / pw) * 4, 4);
            }
            rgba = &scaled[0];
        }
        if (!cache.texture) cache.texture = gfx::UploadRGBA(rgba, pw, ph, true, false);
        else if (!gfx::UpdateRGBA(cache.texture, 0, 0, pw, ph, rgba, false)) return;
        if (cache.texture) {
            cache.uploadedRevision = pixels->revision;
            cache.uploadedW = pixels->w;
            cache.uploadedH = pixels->h;
        }
    }
#else
    if (pixels && !cache.texture) {
        cache.texture = gfx::UploadRGBA(&pixels->rgba[0], pixels->w, pixels->h, true, false);
        if (cache.texture) {
            cache.uploadedRevision = pixels->revision;
            cache.uploadedW = pixels->w;
            cache.uploadedH = pixels->h;
        }
    } else if (pixels && cache.uploadedRevision != pixels->revision &&
               gfx::UpdateRGBA(cache.texture, 0, 0, pixels->w, pixels->h, &pixels->rgba[0], false)) {
        cache.uploadedRevision = pixels->revision;
    }
#endif
}

const Pixels* StripImagePixels(const std::string& path);

bool EditorImageFrame(Image2D* image, unsigned& texture, int& w, int& h) {
    if (AnimIsGame) return false;
    const W3dVideoModifierStack& stack = W3dVideoModifiers(image);
    if (stack.empty()) return false;
    const Pixels* src = StripImagePixels(image->texture);
    if (!src) return false;
    AdjustedVideoFrame& cache = EditorCache(image->serial, image->texture);
    const bool alpha = image->useAlpha || TexModsHasMask(image->texture);
    const Pixels* pixels = AdjustVideoFrame(src, stack, alpha, cache, EffectFrame(stack, CurrentFrame), !g_modRenderMode);
    if (pixels == src) return false;
    UploadClip(cache, pixels);
    texture = cache.texture; w = cache.uploadedW; h = cache.uploadedH;
    return texture != 0;
}

bool EditorVideoFrame(Video2D* video, unsigned& texture, int& width, int& height) {
    const W3dStrip* strip = W3dStripOf(video);
    if (AnimIsGame) return false;
#ifdef W3D_STRIP_FFMPEG
    const std::string& path = video->video;
    AdjustedVideoFrame& cache = EditorCache(video->serial, path);
    const W3dStripMediaInfo* info = PreviewInfo(path);
    bool exact = false;
    const int fps = AnimFPS > 0 ? AnimFPS : 24;
    const double sourceTime = strip ? StripSourceTime(*strip, CurrentFrame)
                                   : video->play ? (std::max)(0, CurrentFrame - 1) / (double)fps : 0.0;
    const std::shared_ptr<const MediaResult> result = info
        ? PreviewVideoPixels(path, *info, VideoTime(sourceTime, info->duration, video->loop), video->serial, exact)
        : std::shared_ptr<const MediaResult>();
    const W3dVideoModifierStack& stack = W3dVideoModifiers(video);
    const Pixels* pixels = result && !result->pixels.rgba.empty() ?
        AdjustVideoFrame(&result->pixels, stack, video->useAlpha, cache, EffectFrame(stack, CurrentFrame), !g_modRenderMode) : NULL;
    UploadClip(cache, pixels);
    if (exact && !pixels) return true;
    texture = cache.texture;
    width = cache.uploadedW;
    height = cache.uploadedH;
    return true;
#else
    const Proxy::Clip* proxy = Proxy::Find(video->video);
    if (!proxy) return false;
    AdjustedVideoFrame& cache = EditorCache(video->serial, video->video);
    const int fps = AnimFPS > 0 ? AnimFPS : 24;
    const double sourceTime = strip ? StripSourceTime(*strip, CurrentFrame)
                                   : video->play ? (std::max)(0, CurrentFrame - 1) / (double)fps : 0.0;
    const Pixels* source = VideoPixels(video->video, VideoTime(sourceTime, proxy->info.duration, video->loop),
                                      kPreviewVideoSize, video->serial);
    const W3dVideoModifierStack& stack = W3dVideoModifiers(video);
    const Pixels* pixels = AdjustVideoFrame(source, stack, video->useAlpha, cache,
                                           EffectFrame(stack, CurrentFrame), !g_modRenderMode);
    UploadClip(cache, pixels);
    texture = cache.texture;
    width = cache.uploadedW;
    height = cache.uploadedH;
    return true;
#endif
}

struct VideoFrameHook {
    VideoFrameHook() { W3dVideoFrameForEditor = EditorVideoFrame; W3dImageFrameForEditor = EditorImageFrame; }
} videoFrameHook;

bool ShowMedia(const W3dStripRow& row) {
    if (!row.strip.Contains((float)CurrentFrame) || !W3dStripIsImagePlane(row.object) ||
        !row.object->renderable || !W3dStripVisibleBranch(row.object)) return false;
    for (const Object* o = row.object; o; o = o->Parent)
        if (!o->visible) return false;
    return true;
}

// Preserve the tree order for explicit outliner-order strips.
bool CompositeRowLess(const W3dStripRow& a, const W3dStripRow& b) {
    if (a.strip.outlinerOrder != b.strip.outlinerOrder) return a.strip.outlinerOrder;
    if (a.strip.outlinerOrder) return false;
    if (a.strip.channel != b.strip.channel) return a.strip.channel < b.strip.channel;
    return W3dStripPrecedes(a.strip, b.strip);
}

std::vector<W3dStripRow> CompositeRows(bool currentFrameOnly = true) {
    std::vector<W3dStripRow> strips;
    if (AnimIsGame || !W3dStripAny()) return strips;
    W3dCollectStrips(SceneCollection, strips);
    size_t visible = 0;
    for (size_t i = 0; i < strips.size(); ++i) {
        const bool keep = currentFrameOnly ? ShowMedia(strips[i]) : W3dStripIsImagePlane(strips[i].object);
        if (!keep) continue;
        if (visible != i) strips[visible] = strips[i];
        ++visible;
    }
    strips.erase(strips.begin() + visible, strips.end());
    std::stable_sort(strips.begin(), strips.end(), CompositeRowLess);
    return strips;
}

float BlendStripColor(float src, float dst, int mix) {
    switch (mix) {
        case gfx::MixAdd:
        case gfx::MixAddAlpha: return (std::min)(255.0f, src + dst);
        case gfx::MixMultiply: return src * dst / 255.0f;
        case gfx::MixScreen: return src + dst - (src * dst / 255.0f);
        case gfx::MixSubtract: return (std::max)(0.0f, dst - src);
        default: return src;
    }
}

void OverPixel(unsigned char* dst, const unsigned char* src, float opacity,
               const float* color, bool sourceAlpha, bool alpha, int mix) {
    const float a = opacity * (sourceAlpha ? src[3] / 255.0f : 1.0f);
    if (a <= 0.0f) return;
    const float dstAlpha = alpha ? dst[3] / 255.0f : 1.0f;
    const float old = (1.0f - a) * dstAlpha;
    const float result = a + old;
    for (int c = 0; c < 3; ++c) {
        float v = color ? (std::min)(255.0f, src[c] * color[c]) : (float)src[c];
        if (mix == gfx::MixPremult && sourceAlpha && src[3] > 0)
            v = (std::min)(255.0f, v * 255.0f / src[3]);
        const float blended = BlendStripColor(v, dst[c], mix);
        dst[c] = VideoByte(((v + (blended - v) * dstAlpha) * a + dst[c] * old) / result);
    }
    dst[3] = (unsigned char)(result * 255.0f + 0.5f);
}

struct StripMediaRect {
    float cx, cy, width, height, uCrop, vCrop;
};

struct MediaPlacement {
    int anchor, sizeMode, mix;
    float x, y, scaleX, scaleY, width, height, rotation;

    explicit MediaPlacement(const Element2D& elem)
        : anchor(elem.anchor), sizeMode(elem.sizeMode), mix(elem.mix),
          x(elem.pos.x), y(elem.pos.y), scaleX(elem.scale.x), scaleY(elem.scale.y),
          width(elem.width), height(elem.height), rotation(elem.rot2d) {}

    bool operator==(const MediaPlacement& other) const {
        return anchor == other.anchor && sizeMode == other.sizeMode && mix == other.mix &&
               x == other.x && y == other.y && scaleX == other.scaleX && scaleY == other.scaleY &&
               width == other.width && height == other.height && rotation == other.rotation;
    }
};

StripMediaRect MediaRect(const MediaPlacement& elem, int mode, float aspect, float width, float height) {
    StripMediaRect rect;
    UI2D_PointAnchor(elem.anchor, 0, 0, width, height, &rect.cx, &rect.cy);
    rect.cx += elem.x * width;
    rect.cy += elem.y * height;
    rect.width = elem.width * fabsf(elem.scaleX);
    rect.height = elem.height * fabsf(elem.scaleY);
    rect.uCrop = rect.vCrop = 1;
    if (elem.sizeMode == TAM2D_FRACTION) { rect.width *= width; rect.height *= height; }
    else if (elem.sizeMode == TAM2D_SCALED) {
        const float scale = (std::min)(width, height) / 480.0f;
        rect.width *= scale;
        rect.height *= scale;
    }
    if (rect.width <= 0 || rect.height <= 0 || aspect <= 0.0f) return rect;
    if (mode == 1) {
        if (rect.width / rect.height > aspect) rect.width = rect.height * aspect;
        else rect.height = rect.width / aspect;
    } else if (mode == 2) {
        if (rect.width / rect.height > aspect) rect.vCrop = aspect * rect.height / rect.width;
        else rect.uCrop = rect.width / (rect.height * aspect);
    }
    return rect;
}

float ImageAspect(const Pixels& src, float uScale, float vScale) {
    return (float)src.w * fabsf(uScale) / (std::max)(0.01f, (float)src.h * fabsf(vScale));
}

#ifdef W3D_SYMBIAN
const float* PhoneCanvasMask(const std::vector<VideoMaskSample>* masks, int width, int height) {
    if (!masks || masks->empty()) return NULL;
    static std::vector<VideoMaskSample> previous;
    static std::vector<float> coverage;
    static int lastW = 0, lastH = 0;
    static unsigned scene = 0, generation = 0;
    const unsigned current = SceneCollection ? SceneCollection->serial : 0;
    bool same = lastW == width && lastH == height && scene == current &&
                generation == g_w3dTexturesGen && previous.size() == masks->size();
    for (size_t i = 0; same && i < masks->size(); ++i) {
        const VideoMaskSample& a = previous[i];
        const VideoMaskSample& b = (*masks)[i];
        same = a.image == b.image && a.revision == b.revision && a.amount == b.amount && a.x == b.x && a.y == b.y &&
               a.ux == b.ux && a.uy == b.uy && a.vx == b.vx && a.vy == b.vy;
    }
    if (!same) {
        coverage.resize((size_t)width * height);
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
            float value = 1.0f;
            for (size_t i = 0; i < masks->size(); ++i)
                value *= MaskCoverage((*masks)[i], (x + 0.5f) / width, (y + 0.5f) / height);
            coverage[(size_t)y * width + x] = value;
        }
        previous = *masks;
        lastW = width; lastH = height; scene = current; generation = g_w3dTexturesGen;
    }
    return &coverage[0];
}

void PhoneBlendPixel(unsigned char* dest, const unsigned char* pixel, float opacity,
                     const float* color, bool useAlpha, bool alpha, int mix) {
    if (mix == gfx::MixAlpha && !color && (!alpha || dest[3] == 255 || dest[3] == 0)) {
        const unsigned int a = VideoByte(opacity * (useAlpha ? pixel[3] : 255));
        if (!a) return;
        if (a == 255 || (alpha && !dest[3])) {
            dest[0] = pixel[0]; dest[1] = pixel[1]; dest[2] = pixel[2];
            dest[3] = (unsigned char)(alpha ? a : 255);
        } else {
            for (int c = 0; c < 3; ++c)
                dest[c] = (unsigned char)((pixel[c] * a + dest[c] * (255 - a) + 127) / 255);
            dest[3] = 255;
        }
        return;
    }
    OverPixel(dest, pixel, opacity, color, useAlpha, alpha, mix);
}
#endif

void CompositeMedia(unsigned char* rgba, int width, int height, const Pixels& src,
                    const MediaPlacement& elem, int mode, bool useAlpha, bool alpha, float opacity,
                    const float* color, const float* uv, const std::vector<VideoMaskSample>* canvasMasks,
                    bool preview) {
    if (opacity <= 0) return;
    const float u0 = uv ? uv[0] : 0.0f, v0 = uv ? uv[1] : 0.0f;
    const float uScale = uv ? uv[2] - uv[0] : 1.0f, vScale = uv ? uv[3] - uv[1] : 1.0f;
    const float aspect = src.aspect > 0 ? (float)src.aspect : ImageAspect(src, uScale, vScale);
    const float renderW = (std::max)(1.0f, g_render.w), renderH = (std::max)(1.0f, g_render.h);
    const StripMediaRect rect = MediaRect(elem, mode, aspect, renderW, renderH);
    if (rect.width <= 0 || rect.height <= 0) return;
    const float radians = elem.rotation * 0.01745329252f;
    const float cs = cosf(radians), sn = sinf(radians);
    const float rx = (fabsf(cs) * rect.width + fabsf(sn) * rect.height) * 0.5f;
    const float ry = (fabsf(sn) * rect.width + fabsf(cs) * rect.height) * 0.5f;
    const float scaleX = width / renderW, scaleY = height / renderH;
    const float invX = renderW / width, invY = renderH / height;
    const int x0 = (std::max)(0, (int)floorf((rect.cx - rx) * scaleX));
    const int x1 = (std::min)(width, (int)ceilf((rect.cx + rx) * scaleX));
    const int y0 = (std::max)(0, (int)floorf((rect.cy - ry) * scaleY));
    const int y1 = (std::min)(height, (int)ceilf((rect.cy + ry) * scaleY));
    const float ux = cs / rect.width, uy = sn / rect.width;
    const float vx = -sn / rect.height, vy = cs / rect.height;
#ifdef W3D_SYMBIAN
    // In the common unrotated case, determine source coordinates once per
    // column and row. Canvas masks are reused until their inputs change.
    if (preview && elem.rotation == 0 && x0 < x1 && y0 < y1) {
        const float* mask = PhoneCanvasMask(canvasMasks, width, height);
        std::vector<int> columns(x1 - x0, -1);
        for (int x = x0; x < x1; ++x) {
            float u = ((x + 0.5f) * invX - rect.cx) * ux;
            if (fabsf(u) >= 0.5f) continue;
            if (elem.scaleX < 0) u = -u;
            columns[x - x0] = (std::max)(0, (std::min)(src.w - 1, (int)((u0 + (0.5f + u * rect.uCrop) * uScale) * src.w))) * 4;
        }
        for (int y = y0; y < y1; ++y) {
            float v = ((y + 0.5f) * invY - rect.cy) * vy;
            if (fabsf(v) >= 0.5f) continue;
            if (elem.scaleY < 0) v = -v;
            const int sy = (std::max)(0, (std::min)(src.h - 1, (int)((v0 + (0.5f + v * rect.vCrop) * vScale) * src.h)));
            const unsigned char* row = &src.rgba[(size_t)sy * src.w * 4];
            unsigned char* dest = rgba + ((size_t)y * width + x0) * 4;
            for (int x = x0; x < x1; ++x, dest += 4) {
                if (columns[x - x0] < 0) continue;
                const unsigned char* pixel = row + columns[x - x0];
                if (useAlpha && !pixel[3]) continue;
                const float coverage = mask ? opacity * mask[(size_t)y * width + x] : opacity;
                PhoneBlendPixel(dest, pixel, coverage, color, useAlpha, alpha, elem.mix);
            }
        }
        return;
    }
#else
    (void)preview;
#endif
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        const float dx = (x + 0.5f) * invX - rect.cx, dy = (y + 0.5f) * invY - rect.cy;
        float u = dx * ux + dy * uy, v = dx * vx + dy * vy;
        if (fabsf(u) >= 0.5f || fabsf(v) >= 0.5f) continue;
        if (elem.scaleX < 0) u = -u;
        if (elem.scaleY < 0) v = -v;
        const int sx = (std::max)(0, (std::min)(src.w - 1, (int)((u0 + (0.5f + u * rect.uCrop) * uScale) * src.w)));
        const int sy = (std::max)(0, (std::min)(src.h - 1, (int)((v0 + (0.5f + v * rect.vCrop) * vScale) * src.h)));
        const unsigned char* pixel = &src.rgba[((size_t)sy * src.w + sx) * 4];
        if (useAlpha && !pixel[3]) continue;
        float coverage = opacity;
        if (canvasMasks) for (size_t i = 0; i < canvasMasks->size(); ++i)
            coverage *= MaskCoverage((*canvasMasks)[i], (x + 0.5f) / width, (y + 0.5f) / height);
        OverPixel(rgba + ((size_t)y * width + x) * 4, pixel, coverage, color, useAlpha, alpha, elem.mix);
    }
}

#ifdef W3D_STRIP_FFMPEG
W3dStripMediaInfo ReadMediaInfo(const std::string& path, bool firstFrame) {
    W3dStripMediaInfo info;
    if (path.empty()) return info;
    const std::string options = "-select_streams V:0 "
        "-show_entries stream=codec_name,pix_fmt,width,height,avg_frame_rate,sample_aspect_ratio:stream_tags=alpha_mode,rotate:stream_side_data=rotation:format=duration -of default=nw=1";
    const std::string output = Probe(path, options.c_str());
    size_t begin = 0;
    bool alpha = false;
    double sampleAspect = 1.0;
    int rotation = 0;
    std::string codec, pixelFormat;
    while (begin < output.size()) {
        const size_t end = output.find('\n', begin);
        const std::string line = output.substr(begin, end - begin);
        const size_t eq = line.find('=');
        if (eq != std::string::npos) {
            const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
            if (key == "width") info.width = atoi(value.c_str());
            else if (key == "height") info.height = atoi(value.c_str());
            else if (key == "duration") info.duration = atof(value.c_str());
            else if (key == "codec_name") codec = value;
            else if (key == "pix_fmt") pixelFormat = value;
            else if (key == "TAG:alpha_mode" || key == "TAG:ALPHA_MODE") alpha = atoi(value.c_str()) != 0;
            else if (key == "rotation" || key == "TAG:rotate") rotation = atoi(value.c_str());
            else if (key == "sample_aspect_ratio") {
                int num = 0, den = 0;
                if (sscanf(value.c_str(), "%d:%d", &num, &den) == 2 && num > 0 && den > 0) sampleAspect = (double)num / den;
            }
            else if (key == "avg_frame_rate") {
                int num = 0, den = 0;
                if (sscanf(value.c_str(), "%d/%d", &num, &den) == 2 && num > 0 && den > 0) info.fps = (double)num / den;
            }
        }
        if (end == std::string::npos) break;
        begin = end + 1;
    }
    if (info.width > 0 && info.height > 0) {
        info.displayAspect = info.width * sampleAspect / info.height;
        if (abs(rotation % 180) == 90) info.displayAspect = 1.0 / info.displayAspect;
    }
    info.avc420 = codec == "h264" && pixelFormat == "yuv420p" && !alpha && !rotation;
    if (alpha && codec.compare(0, 3, "vp9") == 0) info.alphaDecoder = "libvpx-vp9";
    if (alpha && codec.compare(0, 3, "vp8") == 0) info.alphaDecoder = "libvpx";
    if (!firstFrame) info.audio = !Probe(path, "-select_streams a:0 -show_entries stream=index -of csv=p=0").empty();
    return info;
}
#endif
} // namespace

const W3dStripMediaInfo& W3dStripMediaProbe(const std::string& requested) {
#ifdef W3D_STRIP_FFMPEG
    const std::string path = MediaSource(requested);
    MediaMetadata& cache = VideoMetadata();
    MediaMetadata::const_iterator found = cache.find(path);
    if (found != cache.end()) return found->second;
    return cache.insert(std::make_pair(path, ReadMediaInfo(path))).first->second;
#else
    if (const Proxy::Clip* proxy = Proxy::Find(requested)) return proxy->info;
    static const W3dStripMediaInfo empty;
    return empty;
#endif
}

const W3dStripMediaInfo* W3dStripTryMediaProbe(const std::string& requested) {
#ifdef W3D_STRIP_FFMPEG
    return PreviewInfo(requested);
#else
    return &W3dStripMediaProbe(requested);
#endif
}

namespace {
typedef std::map<std::string, W3dStripThumbnails> StripThumbnails;
StripThumbnails& ClipThumbnails() {
    static StripThumbnails cache;
#ifdef W3D_SYMBIAN
    static unsigned scene = 0;
    const unsigned current = SceneCollection ? SceneCollection->serial : 0;
    if (scene != current) {
        for (StripThumbnails::iterator it = cache.begin(); it != cache.end(); ++it)
            for (int i = 0; i < it->second.loaded; ++i)
                if (it->second.textures[i]) gfx::DeleteTexture(it->second.textures[i]);
        cache.clear();
        scene = current;
    }
#endif
    return cache;
}
#ifdef W3D_STRIP_FFMPEG
typedef std::map<std::string, std::string> PosterCache;
typedef std::map<std::string, VideoPreview> VideoPreviews;
PosterCache& VideoPosters() { static PosterCache cache; return cache; }
VideoPreviews& LibraryVideoPreviews() { static VideoPreviews cache; return cache; }
#endif
}

std::string Video2DFramePng(const std::string& requested) {
#ifdef W3D_STRIP_FFMPEG
    const std::string source = MediaSource(requested);
    if (source.empty()) return "";
    PosterCache& posters = VideoPosters();
    std::map<std::string, std::string>::iterator found = posters.find(source);
    if (found != posters.end()) return found->second;
    const W3dStripMediaInfo& info = W3dStripMediaProbe(source);
    std::string& poster = posters[source];
    if (info.width <= 0 || info.height <= 0) return poster;
    const std::string output = Scratch().File(".png");
    std::string quotedOutput = QuoteMediaArg(output), input = QuoteMediaArg(source);
    if (quotedOutput.empty() || input.empty()) return poster;
    char seek[64];
    snprintf(seek, sizeof seek, "%.8f", info.duration * 0.5);
    const std::string decoder = info.alphaDecoder.empty() ? "" : " -c:v " + info.alphaDecoder;
    const std::string cmd = std::string("ffmpeg -nostdin -y -v error -threads 2 -ss ") + seek + decoder +
                            " -i " + input + " -map 0:v:0 -frames:v 1 -vf scale=160:160:force_original_aspect_ratio=decrease"
                            " -threads 1 " + quotedOutput;
    MediaPipe pipe(cmd);
    if (pipe.Get() && pipe.Close() == 0 && w3dFileSystem::FileExists(output)) poster = output;
    return poster;
#else
    (void)requested;
    return "";
#endif
}

W3dFirstFrameState W3dVideoFirstFrame(const std::string& path, int side,
                                     std::vector<unsigned char>& rgba, int& width, int& height) {
#ifdef W3D_STRIP_FFMPEG
    if (path.empty() || side < 1) return W3dFirstFrameUnavailable;
    static MediaPreviewQueue posters;
    MediaJob job;
    job.work = DecodeFirstFrame;
    job.path = path;
    job.width = side;
    job.index = side;
    bool ready;
    const std::shared_ptr<const MediaResult> result = posters.Get(path, job, ready);
    if (!ready) return W3dFirstFramePending;
    if (result->pixels.rgba.empty()) return W3dFirstFrameUnavailable;
    rgba = result->pixels.rgba;
    width = result->pixels.w;
    height = result->pixels.h;
    return W3dFirstFrameReady;
#else
    if (side < 1) return W3dFirstFrameUnavailable;
    const Proxy::Clip* proxy = Proxy::Find(path);
    Pixels pixels;
    if (!proxy || !proxy->At(0).Read(pixels, proxy->info.displayAspect, side))
        return W3dFirstFrameUnavailable;
    rgba.swap(pixels.rgba);
    width = pixels.w;
    height = pixels.h;
    return W3dFirstFrameReady;
#endif
}

const VideoPreview* Video2DPreview(const std::string& requested) {
#ifdef W3D_STRIP_FFMPEG
    const std::string source = MediaSource(requested);
    if (source.empty()) return NULL;
    VideoPreviews& previews = LibraryVideoPreviews();
    std::map<std::string, VideoPreview>::iterator found = previews.find(source);
    if (found != previews.end()) return &found->second;
    VideoPreview& preview = previews[source];
    const W3dStripMediaInfo& info = W3dStripMediaProbe(source);
    preview.widthReal = info.width; preview.heightReal = info.height;
    if (info.width <= 0 || info.height <= 0) return &preview;
    const int count = 180;
    double fps = (std::max)(6.0, (std::min)(30.0, info.fps));
    if (info.duration > 0) fps = (std::max)(1.0, (std::min)(fps, count / info.duration));
    preview.fps = (float)fps;
    const float scale = (std::min)(1.0f, 480.0f / (std::max)(info.width, info.height));
    preview.w = (std::max)(1, (int)(info.width * scale));
    preview.h = (std::max)(1, (int)(info.height * scale));
    const std::string input = QuoteMediaArg(source);
    if (input.empty()) return &preview;
    char format[148];
    snprintf(format, sizeof format, " -vf fps=%.6f,scale=%d:%d -frames:v %d -threads 1 -pix_fmt rgba -f rawvideo pipe:1",
             fps, preview.w, preview.h, count);
    const std::string decoder = info.alphaDecoder.empty() ? "" : " -c:v " + info.alphaDecoder;
    MediaPipe pipe("ffmpeg -nostdin -v error -threads 2" + decoder + " -i " + input + " -map 0:v:0 -an" + format);
    if (!pipe.Get()) return &preview;
    std::vector<unsigned> frames;
    std::vector<unsigned char> pixels((size_t)preview.w * preview.h * 4);
    while ((int)frames.size() < count && ReadExact(pipe.Get(), &pixels[0], pixels.size())) {
        const unsigned id = gfx::UploadRGBA(&pixels[0], preview.w, preview.h, true);
        if (!id) break;
        frames.push_back(id);
    }
    preview.numFrames = (int)frames.size();
    if (!frames.empty()) {
        preview.frames = new unsigned[frames.size()];
        std::copy(frames.begin(), frames.end(), preview.frames);
    }
    return &preview;
#else
    // Video2D uses the per-frame editor hook. This is only the metadata
    // fallback needed when creating an element on platforms without FFmpeg.
    static VideoPreview preview;
    const Proxy::Clip* proxy = Proxy::Find(requested);
    if (!proxy) return NULL;
    preview.widthReal = proxy->info.width;
    preview.heightReal = proxy->info.height;
    return &preview;
#endif
}

unsigned W3dStripThumbnails::At(double seconds) const {
    if (duration <= 0.0 || loaded == 0) return 0;
    const double fraction = (std::max)(0.0, (std::min)(1.0, seconds / duration));
    const int wanted = (std::min)(loaded - 1, (int)(fraction * Count));
    for (int i = wanted; i >= 0; --i) if (textures[i]) return textures[i];
    for (int i = wanted + 1; i < loaded; ++i) if (textures[i]) return textures[i];
    return 0;
}

const W3dStripThumbnails& W3dStripMediaThumbs(const std::string& requested) {
    static const W3dStripThumbnails empty;
    const std::string& path = requested;
    StripThumbnails& cache = ClipThumbnails();
    if (path.empty()) return empty;
    W3dStripThumbnails& thumbs = cache[path];
    if (thumbs.loaded == W3dStripThumbnails::Count) return thumbs;
    const W3dStripMediaInfo* info = W3dStripTryMediaProbe(path);
    if (!info) return thumbs;
    if (info->displayAspect <= 0 || info->duration <= 0) {
        thumbs.loaded = W3dStripThumbnails::Count;
        return thumbs;
    }
    thumbs.duration = info->duration;
    thumbs.aspect = info->displayAspect;
    thumbs.width = (std::max)(1, (int)floor((std::min)(96.0, 144.0 * thumbs.aspect) + 0.5));
    thumbs.height = (std::max)(1, (int)floor((std::min)(144.0, 96.0 / thumbs.aspect) + 0.5));
    const Proxy::Clip* proxy = Proxy::Find(path);
#ifdef W3D_STRIP_FFMPEG
    static MediaPreviewQueue thumbnails;
    MediaJob job;
    job.work = DecodeThumbnail;
    if (proxy) job.proxy = proxy->At((thumbs.loaded + 0.5)*info->duration/W3dStripThumbnails::Count);
    job.path = proxy ? path : MediaSource(path);
    job.info = *info;
    job.index = thumbs.loaded;
    job.width = proxy ? (std::max)(thumbs.width,thumbs.height) : thumbs.width;
    job.height = thumbs.height;
    bool exact;
    const std::shared_ptr<const MediaResult> result = thumbnails.Get(path, job, exact);
    if (exact) {
        const Pixels& image = result->pixels;
        if (!image.rgba.empty()) thumbs.textures[thumbs.loaded] = gfx::UploadRGBA(&image.rgba[0], image.w, image.h, true);
        if (++thumbs.loaded < W3dStripThumbnails::Count) g_redraw = true;
    }
#else
    // On a keypad phone, load only a small preview from the cached RGBA.
    if (proxy) {
#ifdef W3D_SYMBIAN
        // Avoid reading unrelated clips from the memory card during playback.
        // While stopped, spread visible thumbnail work across UI frames.
        static unsigned lastLoad = 0;
        extern unsigned int w3dGetTicks();
        const unsigned now = w3dGetTicks();
        if (PlayAnimation || W3dTimelineScrubbing()) return thumbs;
        if (lastLoad && now - lastLoad < 45) { g_redraw = true; return thumbs; }
        lastLoad = now;
#endif
        Pixels image;
        const double time = (thumbs.loaded + 0.5)*info->duration/W3dStripThumbnails::Count;
        if (proxy->At(time).Read(image,thumbs.aspect,48))
            thumbs.textures[thumbs.loaded] = gfx::UploadRGBA(&image.rgba[0], image.w, image.h, true, false, true);
        if (++thumbs.loaded < W3dStripThumbnails::Count) g_redraw = true;
    }
#endif
    return thumbs;
}

namespace {
const Pixels* StripImagePixels(const std::string& path) {
    const Pixels* source = StillPixels(path);
    if (!source || !TexModsActive(path)) return source;
    static unsigned generation = 0;
    ImageCache& evaluated = EvaluatedImages();
    if (generation != g_w3dTexturesGen) {
        evaluated.clear();
        generation = g_w3dTexturesGen;
    }
    std::map<std::string, Pixels>::iterator found = evaluated.find(path);
    if (found == evaluated.end()) {
        if (evaluated.size() >= 8) evaluated.erase(evaluated.begin());
        Pixels& result = evaluated[path];
        result.revision = source->revision;
        result.w = source->w;
        result.h = source->h;
        if (TexModsEvaluate(path, &source->rgba[0], result.w, result.h, result.rgba)) return &result;
        return source;
    }
    return found->second.rgba.empty() ? source : &found->second;
}

} // namespace

bool W3dStripHasComposite() { return !CompositeRows().empty(); }

namespace {

float StripOpacity(const std::vector<W3dStripRow>& strips, size_t index) {
    const W3dStripRow& row = strips[index];
    const Element2D* element = static_cast<const Element2D*>(row.object);
    float opacity = element->opacity;
    if (row.strip.fadeIn > 0) {
        const float t = (std::min)(1.0f, (CurrentFrame - row.strip.start) / (float)row.strip.fadeIn);
        opacity *= t * t * (3.0f - 2.0f * t);
    }
    if (row.object->getType() == ObjectType::video2d) {
        while (index > 0) {
            --index;
            if (strips[index].object->getType() != ObjectType::video2d) continue;
            const float fade = W3dStripFade(strips[index].strip, row.strip, (float)CurrentFrame);
            if (fade < 1.0f) return opacity * fade;
        }
    }
    return opacity;
}

// A layer captures the evaluated properties of one frame. Playback can finish the same
// composition after the playhead has moved, and the final render uses the same layer data.
struct StripLayer {
    unsigned object, textureGeneration;
    MediaPlacement placement;
    int mode;
    bool video, alpha, loop, adjustment;
    int effectFrame;
    double time;
    float opacity, tint[4], uv[4];
    std::string source;
    W3dVideoModifierStack modifiers;

    StripLayer(const W3dStripRow& row, float layerOpacity, bool sampleTime = true)
        : object(row.object->serial), textureGeneration(0),
          placement(*static_cast<const Element2D*>(row.object)), loop(false), time(0), opacity(layerOpacity) {
        adjustment = row.strip.adjustment;
        modifiers = W3dVideoModifiers(row.object);
        effectFrame = sampleTime ? EffectFrame(modifiers, CurrentFrame) : 0;
        video = row.object->getType() == ObjectType::video2d;
        std::fill(tint, tint + 4, 0.0f);
        std::fill(uv, uv + 4, 0.0f);
        if (video) {
            const Video2D& clip = *static_cast<const Video2D*>(row.object);
            mode = clip.mode;
            alpha = clip.useAlpha;
            source = clip.video;
            loop = clip.loop;
            if (sampleTime) time = StripSourceTime(row.strip, CurrentFrame);
            for (size_t i = 0; i < modifiers.size(); ++i)
                if (modifiers[i].type == VideoMask && modifiers[i].enabled)
                    textureGeneration = g_w3dTexturesGen;
        } else {
            const Image2D& clip = *static_cast<const Image2D*>(row.object);
            mode = clip.mode;
            alpha = clip.useAlpha;
            source = clip.texture;
            textureGeneration = g_w3dTexturesGen;
            std::copy(clip.color, clip.color + 4, tint);
            std::copy(clip.uvRect, clip.uvRect + 4, uv);
        }
    }

    bool operator==(const StripLayer& layer) const {
        return object == layer.object && video == layer.video && opacity == layer.opacity &&
               placement == layer.placement && mode == layer.mode && alpha == layer.alpha && source == layer.source &&
               textureGeneration == layer.textureGeneration && adjustment == layer.adjustment &&
               modifiers == layer.modifiers && effectFrame == layer.effectFrame &&
               (video ? loop == layer.loop && time == layer.time
                      : std::equal(tint, tint + 4, layer.tint) && std::equal(uv, uv + 4, layer.uv));
    }
};

std::vector<StripLayer> CollectStripLayers(const std::vector<W3dStripRow>& strips) {
    std::vector<StripLayer> layers;
    layers.reserve(strips.size());
    for (size_t i = 0; i < strips.size(); ++i) {
        const float opacity = StripOpacity(strips, i);
        if (opacity > 0) layers.push_back(StripLayer(strips[i], opacity));
    }
    return layers;
}

// A clip filling the canvas needs no per-pixel inverse transform. For an
// opaque video the common case is just one copy on the UI thread.
bool CompositeFullPreview(unsigned char* rgba, int width, int height, const Pixels& src, const StripLayer& layer) {
    const MediaPlacement& p = layer.placement;
    if (layer.opacity != 1 || p.mix != gfx::MixAlpha || p.rotation != 0 ||
        p.scaleX <= 0 || p.scaleY <= 0 || (!src.opaque && !layer.alpha)) return false;
    const float w = g_render.w, h = g_render.h;
    const StripMediaRect rect = MediaRect(p, layer.mode, (float)src.aspect, w, h);
    if (w <= 0 || h <= 0 || rect.cx != w * 0.5f || rect.cy != h * 0.5f ||
        rect.width != w || rect.height != h || rect.uCrop != 1 || rect.vCrop != 1) return false;
    if (src.opaque && width == src.w && height == src.h) {
        memcpy(rgba, &src.rgba[0], (size_t)width * height * 4);
        return true;
    }
    std::vector<int> columns(width);
    for (int x = 0; x < width; ++x) columns[x] = ((2*x + 1) * src.w / (2*width)) * 4;
    for (int y = 0; y < height; ++y) {
        const int sy = (2*y + 1) * src.h / (2*height);
        const unsigned char* row = &src.rgba[0] + sy * src.w * 4;
        for (int x = 0; x < width; ++x, rgba += 4) {
            const unsigned char* pixel = row + columns[x];
            const int a = pixel[3];
            if (!a) continue;
            if (a == 255) memcpy(rgba, pixel, 4);
            else if (rgba[3] == 255) {
                // Straight alpha over an opaque background, rounded to the
                // nearest byte, including very low alpha from VP9 overlays.
                for (int c = 0; c < 3; ++c)
                    rgba[c] = (pixel[c] * a + rgba[c] * (255 - a) + 127) / 255;
            } else OverPixel(rgba, pixel, 1, NULL, true, true, gfx::MixAlpha);
        }
    }
    return true;
}

bool CompositeLayer(unsigned char* rgba, int width, int height, bool alpha, const StripLayer& layer,
                    const Pixels* video, AdjustedVideoFrame& adjusted, bool preview) {
    const W3dVideoModifierStack& stack = layer.modifiers;
    if (layer.adjustment) {
        if (!HasClipFilters(stack, true)) return true;
        const size_t bytes = (size_t)width * height * 4;
        std::vector<unsigned char> before;
        if (layer.opacity < 1) before.assign(rgba, rgba + bytes);
        ApplyVideoModifiers(rgba, width, height, stack, alpha, layer.effectFrame, preview, true);
        if (!before.empty()) for (size_t i = 0; i < bytes; ++i)
            rgba[i] = VideoByte(before[i] + layer.opacity * (rgba[i] - before[i]));
        return true;
    }
    const Pixels* source = layer.video ? video : StripImagePixels(layer.source);
    const bool useAlpha = layer.alpha || (!layer.video && TexModsHasMask(layer.source));
    // Keep small stills across frames. Moving footage and large files reuse
    // the compositor's scratch buffer instead of retaining one copy per strip.
    const bool cacheStill = source && !layer.video && !stack.empty() && layer.effectFrame == 0 &&
                            source->rgba.size() <= 4u * 1024u * 1024u;
    AdjustedVideoFrame& work = cacheStill ? EditorCache(layer.object, layer.source) : adjusted;
    const Pixels* pixels = AdjustVideoFrame(source, stack, useAlpha, work, layer.effectFrame, preview);
    if (!pixels) return false;
    const std::vector<VideoMaskSample> masks = MaskSamples(stack, true, (float)width / height);
    if (preview && alpha && video && pixels == video && masks.empty() &&
        CompositeFullPreview(rgba, width, height, *pixels, layer)) return true;
    CompositeMedia(rgba, width, height, *pixels, layer.placement, layer.mode, useAlpha || pixels != source,
                   alpha, layer.opacity * (layer.video ? 1 : layer.tint[3]), layer.video ? NULL : layer.tint,
                   layer.video ? NULL : layer.uv, masks.empty() ? NULL : &masks, preview);
    return true;
}

bool CompositeStripRows(unsigned char* rgba, int width, int height, bool alpha,
                        const std::vector<W3dStripRow>& strips, int videoSize) {
    const std::vector<StripLayer> layers = CollectStripLayers(strips);
    AdjustedVideoFrame adjusted;
    bool ok = true;
    for (size_t i = 0; i < layers.size(); ++i) {
        const StripLayer& layer = layers[i];
        const Pixels* video = NULL;
        if (layer.video) {
            const W3dStripMediaInfo& info = W3dStripMediaProbe(layer.source);
            const double time = VideoTime(layer.time, info.duration, layer.loop);
            video = VideoPixels(layer.source, time, videoSize, layer.object);
        }
        if (!CompositeLayer(rgba, width, height, alpha, layer, video, adjusted, videoSize == kPreviewVideoSize)) ok = false;
    }
    return ok;
}

#ifdef W3D_SYMBIAN
// GLES 1.1 needs power-of-two storage, whereas the video and canvas retain
// their real dimensions. Update only the occupied rectangle of a reusable
// texture instead of resizing and allocating a texture on every UI draw.
struct PhoneComposite {
    unsigned texture, scene;
    int width, height, texWidth, texHeight;
    float renderWidth, renderHeight;
    std::vector<StripLayer> layers;
    std::vector<unsigned char> rgba;
    AdjustedVideoFrame adjusted;

    PhoneComposite() : texture(0), scene(0), width(0), height(0), texWidth(0), texHeight(0),
                       renderWidth(0), renderHeight(0) {}
    void Clear() {
        if (texture) gfx::DeleteTexture(texture);
        texture = 0;
        layers.clear();
        std::vector<unsigned char>().swap(rgba);
        adjusted = AdjustedVideoFrame();
    }
};

PhoneComposite& PhonePreview() {
    static PhoneComposite cache;
    return cache;
}

unsigned PresentPhoneFrame(int width, int height, const std::vector<W3dStripRow>& strips,
                           float& u0, float& v0, float& u1, float& v1) {
    PhoneComposite& cache = PhonePreview();
    const unsigned scene = SceneCollection ? SceneCollection->serial : 0;
    if (cache.scene != scene) {
        cache.Clear();
        cache.scene = scene;
    }
    const std::vector<StripLayer> layers = CollectStripLayers(strips);
    int pw = 1, ph = 1;
    while (pw < width) pw <<= 1;
    while (ph < height) ph <<= 1;
    if (cache.texture && (cache.texWidth != pw || cache.texHeight != ph)) {
        gfx::DeleteTexture(cache.texture);
        cache.texture = 0;
    }
    const bool changed = !cache.texture || cache.width != width || cache.height != height ||
                         cache.renderWidth != g_render.w || cache.renderHeight != g_render.h ||
                         cache.layers != layers;
    if (changed) {
        cache.rgba.assign((size_t)width * height * 4, 0);
        const int limit = (std::max)(width, height);
        for (size_t i = 0; i < layers.size(); ++i) {
            const StripLayer& layer = layers[i];
            const Pixels* video = NULL;
            if (layer.video) {
                const W3dStripMediaInfo& info = W3dStripMediaProbe(layer.source);
                video = VideoPixels(layer.source, VideoTime(layer.time, info.duration, layer.loop),
                                    limit, layer.object);
            }
            CompositeLayer(&cache.rgba[0], width, height, true, layer, video, cache.adjusted, true);
        }
        if (!cache.texture) {
            const std::vector<unsigned char> blank((size_t)pw * ph * 4, 0);
            cache.texture = gfx::UploadRGBA(&blank[0], pw, ph, true, false);
            if (!cache.texture) return 0;
        }
        if (!gfx::UpdateRGBA(cache.texture, 0, 0, width, height, &cache.rgba[0], false)) return 0;
        cache.layers = layers;
        cache.width = width; cache.height = height;
        cache.texWidth = pw; cache.texHeight = ph;
        cache.renderWidth = g_render.w; cache.renderHeight = g_render.h;
    }
    // Sample valid texel centres to avoid blending with the unused padding.
    u0 = 0.5f / pw; v0 = 0.5f / ph;
    u1 = (width - 0.5f) / pw; v1 = (height - 0.5f) / ph;
    return cache.texture;
}
#endif

#ifdef W3D_STRIP_FFMPEG

struct PreviewKey {
    int frame, width, height;
    bool operator<(const PreviewKey& other) const {
        if (frame != other.frame) return frame < other.frame;
        if (width != other.width) return width < other.width;
        return height < other.height;
    }
};

struct PreviewEntry {
    std::vector<StripLayer> layers;
    std::vector<unsigned char> rgba;
    unsigned long lastUse, revision;
    PreviewEntry() : lastUse(0), revision(0) {}
};

int PlaybackDirection() {
    return AnimPlayDir < 0 ? -1 : 1;
}

int PlaybackFrameAhead(int steps) {
    const int range = EndFrame - StartFrame + 1;
    const int offset = (CurrentFrame - StartFrame + PlaybackDirection() * steps) % range;
    return StartFrame + (offset < 0 ? offset + range : offset);
}

struct PreviewDisplay {
    enum TargetState { NoTarget, Prefetching, Captured };

    unsigned texture;
    unsigned long revision;
    int frame;
    bool valid;

    int direction, start, end, playhead, target;
    unsigned playheadTime;
    bool playing;
    TargetState targetState;
    std::vector<StripLayer> layers;

    PreviewDisplay() : texture(0), revision(0), frame(0), valid(false),
                       direction(1), start(0), end(0), playhead(0), target(0), playheadTime(0),
                       playing(false), targetState(NoTarget) {}

    void ClearTarget() {
        targetState = NoTarget;
        layers.clear();
    }

    int Advance(int from, int to) const {
        const int delta = (to - from) * direction;
        return delta >= 0 ? delta : delta + end - start + 1;
    }

    void SyncPlayback(bool play) {
        const unsigned now = SDL_GetTicks();
        const int dir = PlaybackDirection();
        const double elapsedFrames = (now - playheadTime) * (double)(AnimFPS > 0 ? AnimFPS : 24) / 1000.0;
        if (!play || !playing || start != StartFrame || end != EndFrame || direction != dir ||
            (playhead != CurrentFrame && Advance(playhead, CurrentFrame) > elapsedFrames + 2.0)) {
            ClearTarget();
        } else if (targetState == Prefetching && Advance(playhead, CurrentFrame) > Advance(playhead, target)) {
            ClearTarget(); // A slow viewport can pass a prefetched frame before it can sample the scene.
        }
        if (!playing || playhead != CurrentFrame) playheadTime = now;
        start = StartFrame;
        end = EndFrame;
        direction = dir;
        playhead = CurrentFrame;
        playing = play;
    }
};

// Track edits separately from the per-frame pose. Scrubbing animated clips must not
// evict the rest of their cached frames just because their evaluated values changed.
bool SamePreviewCurve(const AnimProperty& a, const AnimProperty& b) {
    return a.Property == b.Property && a.component == b.component &&
           a.cyclePrev == b.cyclePrev && a.cycleAfter == b.cycleAfter &&
           a.mods == b.mods && a.keyframes.SameBits(b.keyframes);
}

typedef std::vector<AnimProperty> PreviewCurves;
typedef std::map<unsigned, std::shared_ptr<const PreviewCurves> > PreviewCurvesByObject;

std::shared_ptr<const AnimProperty> PreviewVisibility(const std::shared_ptr<const PreviewCurves>& keys, int property) {
    if (keys) for (const AnimProperty& curve : *keys)
        if (curve.Property == property && curve.component == AnimX)
            return std::shared_ptr<const AnimProperty>(keys, &curve);
    return std::shared_ptr<const AnimProperty>();
}

void ApplyPreviewChannel(StripLayer& layer, const AnimProperty& curve, float value) {
    const int component = curve.component;
    if (curve.Property == AnimPosition) {
        if (component == AnimX) layer.placement.x = value;
        if (component == AnimY) layer.placement.y = value;
    } else if (curve.Property == AnimScale) {
        if (component == AnimX) layer.placement.scaleX = value;
        if (component == AnimY) layer.placement.scaleY = value;
    } else if (curve.Property == AnimElement2D) {
        switch (component) {
            case ElementWidth: layer.placement.width = (std::max)(0.0f, value); break;
            case ElementHeight: layer.placement.height = (std::max)(0.0f, value); break;
            case ElementRotation: layer.placement.rotation = value; break;
            case ElementOpacity: layer.opacity = (std::max)(0.0f, (std::min)(1.0f, value)); break;
            case ElementBlend:
                layer.placement.mix = (std::max)(0, (std::min)((int)gfx::MixCount_ - 1, (int)(value + 0.5f)));
                break;
            default:
                if (component >= MediaStride) for (W3dVideoModifier& modifier : layer.modifiers) {
                    if (modifier.id != component / MediaStride) continue;
                    modifier.Set(component % MediaStride, value);
                    break;
                }
                break;
        }
    }
}

struct PreviewTrack {
    W3dStrip strip;
    StripLayer layer;
    int first, end, animationOrigin;
    std::shared_ptr<const PreviewCurves> clipCurves;
    std::vector<std::pair<std::shared_ptr<const AnimProperty>, int> > visibility;

    PreviewTrack(const W3dStripRow& row, const PreviewCurvesByObject& curves)
        : strip(row.strip), layer(row, static_cast<Element2D*>(row.object)->opacity, false),
          first(strip.start), end(strip.end), animationOrigin(W3dStripAnimationFrame(row.object, 0)) {
        // A mask's enabled channel can be animated. The track keeps the resource
        // generation independent of the playhead; the sampled layer checks the channel.
        if (layer.video) for (const W3dVideoModifier& modifier : layer.modifiers)
            if (modifier.type == VideoMask) layer.textureGeneration = g_w3dTexturesGen;
        for (const Object* owner = row.object; owner; owner = owner->Parent) {
            PreviewCurvesByObject::const_iterator found = curves.find(owner->serial);
            const std::shared_ptr<const PreviewCurves> keys = found != curves.end() ? found->second : nullptr;
            const std::shared_ptr<const AnimProperty> visible = PreviewVisibility(keys, AnimVisible);
            const bool own = owner == row.object;
            const std::shared_ptr<const AnimProperty> renderable = own ? PreviewVisibility(keys, AnimRender) : nullptr;
            if ((!owner->visible && !visible) || (own && !owner->renderable && !renderable)) {
                end = first;
                break;
            }
            if (const W3dStrip* bounds = W3dStripOf(owner)) {
                if (bounds->hidden) { end = first; break; }
                first = (std::max)(first, bounds->start);
                end = (std::min)(end, bounds->end);
            }
            if (visible) visibility.emplace_back(visible, W3dStripAnimationFrame(owner, 0));
            if (renderable) visibility.emplace_back(renderable, animationOrigin);
            if (own && keys) {
                clipCurves = keys;
                // Normalize channels written by animation so a seek keeps the same snapshot.
                for (const AnimProperty& curve : *keys) ApplyPreviewChannel(layer, curve, 0.0f);
            }
        }
    }

    bool Contains(int frame) const { return frame >= first && frame < end; }

    bool VisibleAt(int frame) const {
        if (!Contains(frame)) return false;
        for (const auto& channel : visibility)
            if (!(channel.first->Eval(frame + channel.second, 0.0f) >= 0.5f)) return false;
        return true;
    }

    StripLayer Sample(int frame) const {
        StripLayer sampled = layer;
        if (clipCurves) for (const AnimProperty& curve : *clipCurves) {
            if (curve.Property == AnimVisible || curve.Property == AnimRender) continue;
            ApplyPreviewChannel(sampled, curve, curve.Eval(frame + animationOrigin, 0.0f));
        }
        if (sampled.video && std::none_of(sampled.modifiers.begin(), sampled.modifiers.end(),
                [](const W3dVideoModifier& m) { return m.type == VideoMask && m.enabled; }))
            sampled.textureGeneration = 0;
        return sampled;
    }

    bool SameStrip(const PreviewTrack& other) const {
        const W3dStrip& b = other.strip;
        return strip.start == b.start && strip.end == b.end && strip.source == b.source &&
               strip.channel == b.channel && strip.fade == b.fade && strip.fadeIn == b.fadeIn &&
               strip.outlinerOrder == b.outlinerOrder;
    }

    bool SameLayers(const PreviewTrack& other) const {
        return clipCurves == other.clipCurves && animationOrigin == other.animationOrigin && layer == other.layer;
    }

    bool SameClipAtFrame(const PreviewTrack& other, int frame) const {
        return SameStrip(other) && (SameLayers(other) || Sample(frame) == other.Sample(frame));
    }

    bool operator==(const PreviewTrack& other) const {
        return first == other.first && end == other.end && SameStrip(other) && SameLayers(other) &&
               visibility == other.visibility;
    }
};

bool SamePreviewAtFrame(const std::vector<PreviewTrack>& a, const std::vector<PreviewTrack>& b, int frame) {
    size_t i = 0, j = 0;
    for (;;) {
        while (i < a.size() && !a[i].VisibleAt(frame)) ++i;
        while (j < b.size() && !b[j].VisibleAt(frame)) ++j;
        if (i == a.size() || j == b.size()) return i == a.size() && j == b.size();
        if (!a[i++].SameClipAtFrame(b[j++], frame)) return false;
    }
}

struct PreviewCache {
    typedef std::map<PreviewKey, PreviewEntry> Frames;
    typedef std::map<std::pair<int, int>, PreviewDisplay> Displays;
    Frames frames;
    Displays displays;
    std::vector<PreviewTrack> tracks;
    PreviewCurvesByObject objectCurves;
    unsigned scene, curvesGen;
    int fps, animation, kind;
    float width, height;
    unsigned long clock;
    size_t bytes;

    PreviewCache() : scene(0), curvesGen(0), fps(0), animation(-1), kind(-1),
                     width(0), height(0), clock(0), bytes(0) {}

    Frames::iterator Remove(Frames::iterator it) {
        bytes -= it->second.rgba.size();
        Frames::iterator old = it++;
        frames.erase(old);
        return it;
    }

    void Clear() {
        frames.clear();
        bytes = 0;
        for (Displays::iterator it = displays.begin(); it != displays.end(); ++it)
            if (it->second.texture) gfx::DeleteTexture(it->second.texture);
        displays.clear();
    }

    void HideDisplays() {
        for (Displays::iterator it = displays.begin(); it != displays.end(); ++it) {
            it->second.valid = false;
            it->second.ClearTarget();
        }
    }

    void SyncCurves() {
        PreviewCurvesByObject updated;
        if (ActiveAnimKind == 0) for (size_t i = 0; i < AnimationObjects.size(); ++i) {
            const AnimationObject& track = AnimationObjects[i];
            if (!track.obj) continue;
            const unsigned id = track.obj->serial;
            PreviewCurves properties;
            for (size_t p = 0; p < track.Properties.size(); ++p) {
                const AnimProperty& curve = track.Properties[p];
                const int channel = curve.Property;
                if (!curve.keyframes.empty() && (channel == AnimVisible ||
                    (W3dStripIsImagePlane(track.obj) && (channel == AnimRender || channel == AnimPosition ||
                                                         channel == AnimScale || channel == AnimElement2D))))
                    properties.push_back(curve);
            }
            if (properties.empty()) continue;
            PreviewCurvesByObject::const_iterator previous = objectCurves.find(id);
            const bool same = previous != objectCurves.end() && previous->second->size() == properties.size() &&
                              std::equal(properties.begin(), properties.end(), previous->second->begin(), SamePreviewCurve);
            updated[id] = same ? previous->second : std::make_shared<PreviewCurves>(std::move(properties));
        }
        objectCurves.swap(updated);
        curvesGen = g_animCurvesGen;
    }

    void Sync() {
        const unsigned currentScene = SceneCollection ? SceneCollection->serial : 0;
        if (scene != currentScene || fps != AnimFPS || animation != ActiveSceneAnim || kind != ActiveAnimKind ||
            width != g_render.w || height != g_render.h) {
            Clear();
            tracks.clear();
            scene = currentScene; fps = AnimFPS;
            animation = ActiveSceneAnim; kind = ActiveAnimKind;
            width = g_render.w; height = g_render.h;
            SyncCurves();
        } else if (curvesGen != g_animCurvesGen) SyncCurves();
        const std::vector<W3dStripRow> rows = CompositeRows(false);
        std::vector<PreviewTrack> updated;
        updated.reserve(rows.size());
        for (size_t i = 0; i < rows.size(); ++i) {
            const PreviewTrack track(rows[i], objectCurves);
            if (track.first < track.end) updated.push_back(track);
        }
        if (tracks == updated) return;
        for (Frames::iterator it = frames.begin(); it != frames.end();)
            if (SamePreviewAtFrame(tracks, updated, it->first.frame)) ++it;
            else it = Remove(it);
        for (Displays::iterator it = displays.begin(); it != displays.end(); ++it) {
            PreviewDisplay& display = it->second;
            if (display.valid && !SamePreviewAtFrame(tracks, updated, display.frame)) display.valid = false;
            if (display.targetState != PreviewDisplay::NoTarget && !SamePreviewAtFrame(tracks, updated, display.target)) display.ClearTarget();
        }
        tracks.swap(updated);
    }
};

PreviewCache& StripPreviewCache() {
    static PreviewCache cache;
    return cache;
}

const PreviewEntry* PreviewStripFrame(PreviewCache& cache, const PreviewKey& key,
                                      const std::vector<StripLayer>& layers, PreviewDecode mode, bool& waiting) {
    waiting = false;
    PreviewCache::Frames& frames = cache.frames;
    const size_t limit = 128u * 1024u * 1024u;
    PreviewCache::Frames::iterator found = frames.find(key);
    if (found != frames.end()) {
        PreviewEntry& entry = found->second;
        if (entry.layers == layers) {
            entry.lastUse = ++cache.clock;
            return &entry;
        }
        cache.Remove(found);
    }

    std::vector<std::shared_ptr<const MediaResult> > decoded(layers.size());
    bool readable = true;
    for (size_t i = 0; i < layers.size(); ++i) {
        const StripLayer& layer = layers[i];
        if (!layer.video) continue;
        const std::string& path = layer.source;
        if (path.empty()) { readable = false; continue; }
        const W3dStripMediaInfo* info = PreviewInfo(path);
        if (!info) { waiting = true; continue; }
        if (info->width <= 0 || info->height <= 0 || info->duration <= 0) { readable = false; continue; }
        const double time = VideoTime(layer.time, info->duration, layer.loop);
        bool exact = false;
        decoded[i] = PreviewVideoPixels(path, *info, time, layer.object, exact, mode);
        if (!exact) waiting = true;
        else if (decoded[i]->pixels.rgba.empty()) readable = false;
    }
    if (waiting || !readable) return NULL;

    const int width = key.width, height = key.height;
    std::vector<unsigned char> scratch((size_t)width * height * 4, 0);
    AdjustedVideoFrame adjusted;
    for (size_t i = 0; i < layers.size(); ++i) {
        const Pixels* video = decoded[i] ? &decoded[i]->pixels : NULL;
        if (!CompositeLayer(&scratch[0], width, height, true, layers[i], video, adjusted, true)) return NULL;
    }

    while (!frames.empty() && cache.bytes + scratch.size() > limit) {
        PreviewCache::Frames::iterator oldest = frames.begin();
        for (PreviewCache::Frames::iterator it = frames.begin(); it != frames.end(); ++it)
            if (it->second.lastUse < oldest->second.lastUse) oldest = it;
        cache.Remove(oldest);
    }
    PreviewEntry& entry = frames[key];
    entry.layers = layers;
    entry.rgba.swap(scratch);
    entry.lastUse = ++cache.clock;
    entry.revision = entry.lastUse;
    cache.bytes += entry.rgba.size();
    g_redraw = true; // the timeline may have drawn its cache indicator before this viewport
    return &entry;
}

void PrefetchStripFrame(const PreviewCache& cache, int frame, int width, int height) {
    const PreviewKey key = {frame, width, height};
    if (cache.frames.find(key) != cache.frames.end()) return;
    for (size_t i = 0; i < cache.tracks.size(); ++i) {
        const PreviewTrack& track = cache.tracks[i];
        if (!track.layer.video || !track.Contains(frame)) continue;
        const std::string& path = track.layer.source;
        const W3dStripMediaInfo* info = PreviewInfo(path);
        if (!info || info->width <= 0 || info->height <= 0 || info->duration <= 0.0) continue;
        const double time = VideoTime(StripSourceTime(track.strip, frame), info->duration, track.layer.loop);
        bool exact = false;
        PreviewVideoPixels(path, *info, time, track.layer.object, exact, PreviewAhead);
    }
}

const PreviewEntry* PlaybackStripFrame(PreviewCache& cache, PreviewDisplay& display, PreviewKey& key,
                                        const std::vector<StripLayer>& layers, bool& waiting) {
    const PreviewEntry* frame = PreviewStripFrame(cache, key, layers, PreviewLookup, waiting);
    if (frame) {
        display.ClearTarget();
        int ahead = 2;
#ifdef W3D_MEDIACODEC_PREVIEW
        // Cover MediaCodec startup at a cut while the previous clip is still
        // playing. Reverse playback would require a seek for each request.
        if (display.direction > 0 && layers.size() <= 2) ahead = std::clamp(AnimFPS / 4, 2, 8);
#endif
        for (int i = 1; i <= ahead && i <= display.end - display.start; ++i)
            PrefetchStripFrame(cache, PlaybackFrameAhead(i), key.width, key.height);
        return frame;
    }
    if (display.targetState != PreviewDisplay::Captured) {
        if (!waiting) return NULL;
        if (display.targetState == PreviewDisplay::Prefetching && display.target != CurrentFrame) {
            PrefetchStripFrame(cache, display.target, key.width, key.height);
            return NULL;
        }
        // Sample the complete composition while the playhead is on this frame.
        // The decoder can finish it even after the playhead moves on.
        display.target = CurrentFrame;
        display.layers = layers;
        display.targetState = PreviewDisplay::Captured;
    }
    key.frame = display.target;
    frame = PreviewStripFrame(cache, key, display.layers, PreviewPlayback, waiting);
    if (waiting) return NULL;

    const int delay = display.Advance(key.frame, CurrentFrame);
    const int fps = AnimFPS > 0 ? AnimFPS : 24;
    const int lead = (std::min)(display.end - display.start,
                               (std::max)(1, (std::min)((delay + 1) / 2, fps / 3)));
    display.ClearTarget();
    display.target = PlaybackFrameAhead(lead);
    display.targetState = PreviewDisplay::Prefetching;
    PrefetchStripFrame(cache, display.target, key.width, key.height);
    return frame;
}

unsigned PresentStripFrame(PreviewCache& cache, int width, int height, const std::vector<W3dStripRow>& strips) {
    const std::pair<int, int> size(width, height);
    if (cache.displays.find(size) == cache.displays.end() && cache.displays.size() >= 4) {
        PreviewCache::Displays::iterator old = cache.displays.begin();
        if (old->second.texture) gfx::DeleteTexture(old->second.texture);
        cache.displays.erase(old);
    }
    PreviewDisplay& display = cache.displays[size];
    const bool playing = PlayAnimation && !W3dTimelineScrubbing() && EndFrame > StartFrame &&
                         CurrentFrame >= StartFrame && CurrentFrame <= EndFrame;
    display.SyncPlayback(playing);

    PreviewKey key = {CurrentFrame, width, height};
    const std::vector<StripLayer> layers = CollectStripLayers(strips);
    bool waiting = false;
    const PreviewEntry* frame = playing ? PlaybackStripFrame(cache, display, key, layers, waiting)
                                       : PreviewStripFrame(cache, key, layers, PreviewExact, waiting);
    if (!frame) {
        if (!waiting) display.valid = false;
        return display.valid ? display.texture : 0;
    }
    if (display.texture && display.revision == frame->revision) {
        display.valid = true;
        return display.texture;
    }
    if (!display.texture) display.texture = gfx::UploadRGBA(&frame->rgba[0], width, height, true, false);
    else if (!gfx::UpdateRGBA(display.texture, 0, 0, width, height, &frame->rgba[0], false)) {
        display.valid = false;
        return 0;
    }
    display.frame = key.frame;
    display.revision = frame->revision;
    display.valid = display.texture != 0;
    return display.texture;
}
#endif

} // namespace

void W3dClearStripPreviewFrames() {
#ifdef W3D_STRIP_FFMPEG
    StripPreviewCache().Clear();
#endif
}

void W3dStripPreviewCachedFrames(std::vector<int>& frames) {
    frames.clear();
#ifdef W3D_STRIP_FFMPEG
    PreviewCache& cache = StripPreviewCache();
    if (cache.frames.empty()) return;
    cache.Sync();
    for (PreviewCache::Frames::const_iterator it = cache.frames.begin(); it != cache.frames.end(); ++it)
        if (frames.empty() || frames.back() != it->first.frame) frames.push_back(it->first.frame);
#endif
}

#include "VideoProxyGeneration.inl"

void W3dResetVideoPreview() {
#ifdef W3D_SYMBIAN
    PhonePreview().Clear();
    Proxy::CloseReaders();
#endif
    Proxy::clips.clear();
    ClipPreviewCache& clips = ClipPreviews();
    for (ClipPreviewCache::iterator it = clips.begin(); it != clips.end(); ++it)
        if (it->second.texture) gfx::DeleteTexture(it->second.texture);
    clips.clear();
    StripThumbnails& thumbnails = ClipThumbnails();
    for (StripThumbnails::iterator it = thumbnails.begin(); it != thumbnails.end(); ++it)
        for (int i = 0; i < it->second.loaded; ++i)
            if (it->second.textures[i]) gfx::DeleteTexture(it->second.textures[i]);
    thumbnails.clear();
#ifdef W3D_STRIP_FFMPEG
    ++mediaGeneration;
    VideoMetadata().clear();
    VideoPreviews& videos = LibraryVideoPreviews();
    for (VideoPreviews::iterator it = videos.begin(); it != videos.end(); ++it) {
        for (int i = 0; i < it->second.numFrames; ++i) gfx::DeleteTexture(it->second.frames[i]);
        delete[] it->second.frames;
    }
    videos.clear();
    VideoPosters().clear();
    StripPreviewCache().Clear();
#endif
    g_redraw = true;
}

void W3dRefreshExternalMedia() {
    W3dResetVideoPreview();
    StillImages().clear();
    EvaluatedImages().clear();
    std::vector<W3dResourceItem> resources;
    W3dLibraryList(-1, resources);
    for (size_t i = 0; i < resources.size(); ++i) {
        const W3dResourceItem& item = resources[i];
        if (item.type != W3D_VIEW_TEXTURES && item.type != W3D_VIEW_SOUNDS && item.type != W3D_VIEW_VIDEOS) continue;
        if (W3dViewRecLocation(item.type, item.id) != 1) continue;
        if (item.type == W3D_VIEW_TEXTURES) {
            W3dTextureUpdate(item.id, NULL);
            Texture2DInvalidate(item.id);
        } else {
            W3dSoundInvalidate(item.id);
        }
    }
    W3dThumbnailsForget();
    W3dResourcesViewInvalidate();
    g_redraw = true;
}

bool W3dStripComposite(unsigned char* rgba, int width, int height, bool alpha) {
    if (!rgba || width <= 0 || height <= 0) return false;
    return CompositeStripRows(rgba, width, height, alpha, CompositeRows(), kRenderVideoSize);
}

void W3dStripDrawComposite(float x, float y, float width, float height, std::vector<UI2DPos>* positions) {
    W3dVideoProxyTick();
    if (width < 1 || height < 1) return;
    const std::vector<W3dStripRow> strips = CompositeRows();
#ifdef W3D_STRIP_FFMPEG
    PreviewCache& cache = StripPreviewCache();
    cache.Sync();
    if (strips.empty()) {
        cache.HideDisplays();
        if (PlayAnimation && EndFrame > StartFrame) {
            PrefetchStripFrame(cache, PlaybackFrameAhead(1), 0, 0);
            PrefetchStripFrame(cache, PlaybackFrameAhead(2), 0, 0);
        }
        return;
    }
#else
    if (strips.empty()) return;
#endif
    const float renderW = (std::max)(1.0f, g_render.w), renderH = (std::max)(1.0f, g_render.h);
    const float canvasScale = (std::min)(width / renderW, height / renderH);
    x += (width - renderW * canvasScale) * 0.5f;
    y += (height - renderH * canvasScale) * 0.5f;
    width = renderW * canvasScale;
    height = renderH * canvasScale;
    if (positions) for (size_t i = 0; i < strips.size(); ++i) {
        if (strips[i].strip.adjustment) continue;
        Object* object = strips[i].object;
        const Element2D& element = *static_cast<const Element2D*>(object);
        int mode;
        float aspect = 0.0f;
        if (object->getType() == ObjectType::video2d) {
            const Video2D& video = *static_cast<const Video2D*>(object);
            mode = video.mode;
            if (const W3dStripMediaInfo* info = W3dStripTryMediaProbe(video.video)) aspect = (float)info->displayAspect;
        } else {
            const Image2D& image = *static_cast<const Image2D*>(object);
            mode = image.mode;
            if (const Pixels* pixels = StillPixels(image.texture))
                aspect = ImageAspect(*pixels, image.uvRect[2] - image.uvRect[0], image.uvRect[3] - image.uvRect[1]);
        }
        const StripMediaRect rect = MediaRect(MediaPlacement(element), mode, aspect, renderW, renderH);
        const float cx = x + rect.cx * canvasScale, cy = y + rect.cy * canvasScale;
        const float rx = rect.width * canvasScale * 0.5f, ry = rect.height * canvasScale * 0.5f;
        const UI2DPos pos = {object, cx, cy, cx-rx, cy-ry, cx+rx, cy+ry, width, height, x, y, x+width, y+height};
        positions->push_back(pos);
    }
    // Compose at proxy resolution. The final textured quad scales to the
    // viewport, keeping transforms and the canvas in project coordinates.
    int proxyLimit = 0;
    if (!g_modRenderMode && g_w3dProxyQuality >= 0) {
        for (size_t i = 0; i < strips.size(); ++i) {
            if (strips[i].object->getType() != ObjectType::video2d) continue;
            const Video2D* video = static_cast<const Video2D*>(strips[i].object);
            const Proxy::Clip* clip = Proxy::Find(video->video);
            if (!clip) { proxyLimit = 0; break; }
            proxyLimit = (std::max)(proxyLimit, (std::max)(clip->info.width, clip->info.height));
        }
    }
    const int requested = PreviewLongSide(height > 0 ? (double)width / height : 1.0);
    const int limit = proxyLimit ? (std::min)(requested, proxyLimit) : requested;
    const float scale = (std::min)(1.0f, limit / (std::max)(width, height));
    const float rounding = proxyLimit ? 0.5f : 0;
    const int w = (std::max)(1, (int)(width * scale + rounding)), h = (std::max)(1, (int)(height * scale + rounding));
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
#ifdef W3D_STRIP_FFMPEG
    const unsigned tex = PresentStripFrame(cache, w, h, strips);
#elif defined(W3D_SYMBIAN)
    const unsigned tex = PresentPhoneFrame(w, h, strips, u0, v0, u1, v1);
#else
    std::vector<unsigned char> rgba((size_t)w * h * 4, 0);
    CompositeStripRows(&rgba[0], w, h, true, strips, kPreviewVideoSize);
    const unsigned tex = gfx::UploadRGBA(&rgba[0], w, h, true, false);
#endif
    if (!tex) return;
    const float vertices[] = { x,y, x+width,y, x+width,y+height, x,y, x+width,y+height, x,y+height };
    const float uv[] = { u0,v0, u1,v0, u1,v1, u0,v0, u1,v1, u0,v1 };
    gfx::Disable(gfx::DepthTest);
    gfx::Enable(gfx::Texture2D); gfx::Enable(gfx::Blend); gfx::BlendAlpha();
    gfx::EnableArray(gfx::VertexArray); gfx::EnableArray(gfx::TexCoordArray);
    gfx::DisableArray(gfx::ColorArray); gfx::DisableArray(gfx::NormalArray);
    gfx::BindTexture(tex); gfx::Color4f(1,1,1,1);
    gfx::VertexPointer2f(0, vertices);
    gfx::TexCoordPointer2f(0, uv);
    gfx::DrawTrianglesArray(6);
#if !defined(W3D_STRIP_FFMPEG) && !defined(W3D_SYMBIAN)
    gfx::DeleteTexture(tex);
#endif
}
