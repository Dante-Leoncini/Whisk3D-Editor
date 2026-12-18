// Included by Video2DCache.cpp. The reader also builds on C++03 platforms
// without FFmpeg. A proxy is a seekable sequence of straight-alpha RGBA frames.
// All integers are little endian. The index follows the last frame so generation
// can stream a variable-frame-rate clip without predicting its frame count.
namespace Proxy {
const unsigned HeaderSize = 64;
const unsigned MaxBytes = 0x7ffffff0u;
const char Magic[] = "W3DPRX01";

unsigned Get32(const unsigned char* p) {
    return p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

struct Signature {
    unsigned bytes, hash;
    Signature() : bytes(0), hash(0) {}
    bool operator==(const Signature& b) const { return bytes == b.bytes && hash == b.hash; }
};

// Relocating a project may change every modification time. Compare the size
// and samples from the file itself, without scanning an entire movie on open.
bool Fingerprint(const std::string& path, Signature& result) {
    FILE* file = fopen(path.c_str(), "rb");
    if (!file) return false;
    const long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    bool ok = size > 0;
    unsigned char sample[3072];
    const unsigned n = ok ? (unsigned)(std::min)(size, 1024L) : 0;
    for (int i = 0; ok && i < 3; ++i) {
        const long pos = i == 2 ? size - n : (i == 1 ? (size - n) / 2 : 0);
        ok = !fseek(file, pos, SEEK_SET) && fread(sample + n*i, 1, n, file) == n;
    }
    fclose(file);
    if (ok) {
        result.bytes = (unsigned)size;
        result.hash = W3dZipCrc32(sample, n*3);
    }
    return ok;
}

// Keep the old unsuffixed files readable. New resolutions coexist next to them.
std::string Name(const std::string& source, bool internal, int side) {
    char suffix[32] = ".w3proxy";
    if (side) sprintf(suffix, ".%dp.w3proxy", side);
    if (internal) return "extra/proxies/" + source + suffix;
    const size_t slash = source.find_last_of("/\\");
    return source.substr(0, slash + 1) + "proxies/" + source.substr(slash + 1) + suffix;
}

#ifdef W3D_SYMBIAN
// Keep a few readers open. Playback normally reads consecutive frames, while
// overlapping clips and timeline thumbnails need independent file positions.
struct ProxyReader {
    std::string path;
    FILE* file;
    unsigned age;
    ProxyReader() : file(NULL), age(0) {}
    ~ProxyReader() { Close(); }
    void Close() {
        if (file) fclose(file);
        file = NULL;
        path.clear();
    }
};
ProxyReader readers[3];
unsigned readerAge = 0;

void CloseReaders() {
    for (unsigned i = 0; i < 3; ++i) readers[i].Close();
}

bool ReadFrameBytes(const std::string& path, unsigned offset, unsigned char* bytes, size_t size) {
    ProxyReader* reader = &readers[0];
    for (unsigned i = 0; i < 3; ++i) {
        if (readers[i].file && readers[i].path == path) { reader = &readers[i]; break; }
        if (!readers[i].file || (reader->file && readers[i].age < reader->age)) reader = &readers[i];
    }
    if (!reader->file || reader->path != path) {
        reader->Close();
        reader->file = fopen(path.c_str(), "rb");
        if (!reader->file) return false;
        reader->path = path;
    }
    reader->age = ++readerAge;
    const bool ok = (ftell(reader->file) == (long)offset ||
                     !fseek(reader->file, (long)offset, SEEK_SET)) &&
                    fread(bytes, 1, size, reader->file) == size;
    if (!ok) reader->Close();
    return ok;
}
#endif

struct Frame {
    std::string file;
    unsigned offset, crc;
    int width, height;
    bool opaque;
    Frame() : offset(0), crc(0), width(0), height(0), opaque(false) {}

    bool Read(Pixels& out, double aspect, int limit) const {
        const size_t bytes = (size_t)width * height * 4;
        const bool resize = limit > 0 && (std::max)(width, height) > limit;
#ifdef W3D_SYMBIAN
        static std::vector<unsigned char> fullFrame;
#else
        std::vector<unsigned char> fullFrame;
#endif
        std::vector<unsigned char>& input = resize ? fullFrame : out.rgba;
        input.resize(bytes);
#ifdef W3D_SYMBIAN
        const bool ok = ReadFrameBytes(file, offset, &input[0], bytes);
#else
        FILE* f = fopen(file.c_str(), "rb");
        const bool ok = f && !fseek(f, (long)offset, SEEK_SET) && fread(&input[0], 1, bytes, f) == bytes;
        if (f) fclose(f);
#endif
        if (!ok || W3dZipCrc32(&input[0], bytes) != crc) {
            out.rgba.clear();
            return false;
        }
        out.w = width; out.h = height; out.aspect = aspect; out.opaque = opaque;
        if (resize) {
            const double ratio = (double)limit / (std::max)(width, height);
            out.w = (std::max)(1, (int)(width * ratio + 0.5));
            out.h = (std::max)(1, (int)(height * ratio + 0.5));
            out.rgba.resize((size_t)out.w * out.h * 4);
            // Compute the sampling columns once instead of dividing for each pixel.
            std::vector<int> columns(out.w);
            for (int x = 0; x < out.w; ++x)
                columns[x] = (2*x + 1) * width / (2*out.w);
            for (int y = 0; y < out.h; ++y) {
                const int sy = (2*y + 1) * height / (2*out.h);
                const unsigned char* row = &input[(size_t)sy * width * 4];
                for (int x = 0; x < out.w; ++x)
                    memcpy(&out.rgba[(y*out.w+x)*4], row + columns[x]*4, 4);
            }
        }
        return true;
    }
};

struct Clip {
    W3dStripMediaInfo info;
    Frame first;
    unsigned resolution, toleranceUs;
    std::vector<unsigned> pts, checksums;
    Clip() : resolution(0), toleranceUs(1) {}

    Frame At(double seconds) const {
        const unsigned us = (unsigned)((std::max)(0.0, (std::min)(seconds, info.duration)) * 1000000.0 + toleranceUs);
        size_t i = std::upper_bound(pts.begin(), pts.end(), us) - pts.begin();
        if (i) --i;
        Frame frame = first;
        frame.offset += (unsigned)i * first.width * first.height * 4;
        frame.crc = checksums[i];
        return frame;
    }

    bool Open(const std::string& path, unsigned offset, unsigned length, const Signature& source) {
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return false;
        unsigned char h[HeaderSize];
        if (!length && !fseek(f, 0, SEEK_END)) {
            const long end = ftell(f);
            if (end > 0 && end <= (long)MaxBytes) length = (unsigned)end;
        }
        if (length < HeaderSize || offset > MaxBytes || length > MaxBytes - offset ||
            fseek(f, (long)offset, SEEK_SET) || fread(h, 1, HeaderSize, f) != HeaderSize ||
            memcmp(h, Magic, 8) || Get32(h+60) != W3dZipCrc32(h,60)) {
            fclose(f); return false;
        }
        const unsigned w = Get32(h+8), height = Get32(h+12), count = Get32(h+16);
        const unsigned frameBytes = w * height * 4;
        resolution = Get32(h+20);
        // Match the original decoder's half-tick tolerance (notably 1/1000
        // WebM timestamps alternating between 41 and 42 ms at 24 fps).
        toleranceUs = (std::min)(1001u,Get32(h+56));
        if (!w || !height || w > 4096 || height > 4096 || w*height > 4096*1080 ||
            !count || count > 1000000 || count > (length-HeaderSize)/(frameBytes+8) ||
            HeaderSize + count*(frameBytes+8) != length || !Get32(h+24) || !Get32(h+28) || Get32(h+28) > 4294000000u || !Get32(h+32) ||
            (source.bytes && (source.bytes != Get32(h+36) || source.hash != Get32(h+40)))) {
            fclose(f); return false;
        }
#ifdef W3D_SYMBIAN
        if (frameBytes > 1024u*1024u) { fclose(f); return false; }
#endif
        std::vector<unsigned char> index(count * 8);
        const bool ok = !fseek(f, (long)(offset + HeaderSize + count*frameBytes), SEEK_SET) &&
                        fread(&index[0], 1, index.size(), f) == index.size();
        fclose(f);
        if (!ok || W3dZipCrc32(&index[0], index.size()) != Get32(h+52)) return false;
        info.fps = Get32(h+24) / 1000.0;
        info.duration = Get32(h+28) / 1000000.0;
        info.displayAspect = Get32(h+32) / 1000000.0;
        info.audio = Get32(h+44) != 0;
        info.width = first.width = (int)w;
        info.height = first.height = (int)height;
        first.opaque = Get32(h+48) != 0;
        first.offset = offset + HeaderSize;
        first.file = path;
        for (unsigned i = 0; i < count; ++i) {
            const unsigned us = Get32(&index[i*8]);
            if (i && us < pts.back()) return false;
            pts.push_back(us);
            checksums.push_back(Get32(&index[i*8+4]));
        }
        return true;
    }
};

typedef std::map<std::string, Clip> Clips;
typedef std::map<std::string, std::string> Pending;
Clips clips;
Pending pending;
std::string project;
unsigned scene = 0;

void SyncProject() {
    const unsigned current = SceneCollection ? SceneCollection->serial : 0;
    if (current == scene) return;
    scene = current;
#ifdef W3D_SYMBIAN
    CloseReaders();
#endif
    clips.clear();
    if (project.empty() || project != W3dContainerMountedPath()) pending.clear();
    project = W3dContainerMountedPath();
}

bool InternalSignature(const std::string& source, Signature& result) {
    if (W3dContainerEntryEdited(source)) {
        std::vector<unsigned char> bytes;
        if (!W3dContainerReadEdited(source,bytes) || bytes.empty()) return false;
        result.bytes = (unsigned)bytes.size();
        result.hash = W3dZipCrc32(&bytes[0],bytes.size());
        return true;
    }
    W3dZipReader* zip = W3dContainerReader();
    return zip && zip->Info(source,&result.hash,&result.bytes);
}

bool Exists(const std::string& path, bool internal) {
    return internal ? pending.count(path) || W3dContainerExists(path) : w3dFileSystem::DiskEntryExists(path);
}

bool OpenLevel(const std::string& source, bool internal, int side, Clip& clip) {
    std::string path = Name(source, internal, side);
    if (!Exists(path, internal)) return false;
    unsigned offset = 0, length = 0;
    Signature fingerprint;
    if (internal) {
        W3dZipReader* zip = W3dContainerReader();
        if (!InternalSignature(source,fingerprint)) return false;
        Pending::iterator it = pending.find(path);
        if (it != pending.end()) path = it->second;
        else {
            if (!zip || !zip->StoredRange(path, offset, length)) return false;
            path = zip->Path();
        }
    } else {
        // A proxy-only copy can travel to a phone without its original.
        if (w3dFileSystem::DiskEntryExists(source) && !Fingerprint(source, fingerprint)) return false;
    }
    return clip.Open(path, offset, length, fingerprint);
}

bool Locate(const std::string& source, Clip& clip) {
    if (source.empty() || source.compare(0,4,"lib:") == 0) return false;
    const bool internal = W3dContainerExists(source);
    Clip legacy;
    const bool haveLegacy = OpenLevel(source, internal, 0, legacy);
    // Automatic favours cheap decoding on small devices. An explicit
    // choice falls back to decoding the source at the requested resolution.
#ifdef W3D_SYMBIAN
    const int order[] = {144, 140, 240};
#else
    const int order[] = {240, 144, 140, 480, 720, 1080};
#endif
    for (unsigned i = 0; i < sizeof(order) / sizeof(order[0]); ++i) {
        const int side = order[i];
        if (g_w3dProxyQuality && g_w3dProxyQuality != side) continue;
        Clip candidate;
        if (OpenLevel(source, internal, side, candidate) && candidate.resolution == (unsigned)side) {
            clip = candidate;
            return true;
        }
        if (haveLegacy && legacy.resolution == (unsigned)side) {
            clip = legacy;
            return true;
        }
    }
    return false;
}

const Clip* Find(const std::string& source) {
    if (g_w3dProxyQuality < 0) return NULL;
    SyncProject();
    Clips::iterator it = clips.find(source);
    if (it == clips.end()) {
        Clip& clip = clips[source];
        if (!Locate(source, clip)) {
            clip.first.file.clear();
#ifdef W3D_SYMBIAN
            w3dLogfW("[video] proxy no disponible: %s", source.c_str());
#endif
        }
#ifdef W3D_SYMBIAN
        else w3dLogf("[video] proxy %dx%d: %s", clip.info.width, clip.info.height, clip.first.file.c_str());
#endif
        it = clips.find(source);
    }
    return it->second.first.file.empty() ? NULL : &it->second;
}
} // namespace Proxy
