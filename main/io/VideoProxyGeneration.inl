// Generation runs on one worker, never the UI or decoder thread. Only the
// editor thread accesses the mounted project and publishes completed files.
#ifdef W3D_STRIP_FFMPEG
namespace { namespace Proxy {

void Put32(unsigned char* p, unsigned v) {
    for (int i = 0; i < 4; ++i) p[i] = (unsigned char)(v >> (8*i));
}

struct Task {
    std::string input, output, temp;
    Signature source;
    int side = 0;
    unsigned budget = MaxBytes, replaced = 0;
    bool internal = false, success = false;
};

bool Encode(const Task& task, FILE* out, const std::atomic<bool>& cancel) {
    const W3dStripMediaInfo info = ReadMediaInfo(task.input);
    if (info.width < 1 || info.height < 1 || !(info.duration > 0 && info.duration < 4294) ||
        !(info.fps > 0 && info.fps <= 1000) || !(info.displayAspect > 0 && info.displayAspect < 100)) return false;
    const int side = (std::min)(task.side, (std::min)(info.width, info.height));
    const int w = (int)(side * (std::max)(1.0, info.displayAspect) + 0.5);
    const int h = (int)(side * (std::max)(1.0, 1.0 / info.displayAspect) + 0.5);
    if (w < 1 || h < 1 || w > 4096 || h > 4096) return false;
    const unsigned bytes = w*h*4;
    if (task.budget <= HeaderSize) return false;
    const unsigned maxFrames = (std::min)(1000000u, (task.budget - HeaderSize)/(bytes + 8));
    const VideoTiming timing = ReadVideoTiming(task.input);
    if (timing.pts.size() > maxFrames || cancel.load()) return false;
    unsigned char header[HeaderSize] = {};
    if (fwrite(header, 1, HeaderSize, out) != HeaderSize) return false;
    std::vector<unsigned char> frame(bytes), index;
    MediaPipe pipe(FrameCommand(task.input, info, -1, w, h, false));
    if (!pipe.Get()) return false;
    unsigned count = 0;
    bool ok = true;
    while (!cancel.load()) {
        const size_t n = fread(frame.data(), 1, bytes, pipe.Get());
        if (!n && feof(pipe.Get())) break;
        if (n != bytes || count >= maxFrames || fwrite(frame.data(), 1, bytes, out) != bytes) {
            ok = false; break;
        }
        const double time = count < timing.pts.size() ? timing.pts[count] - timing.origin : count / info.fps;
        if (!(time < 4294.0)) { ok = false; break; }
        index.resize((count+1)*8);
        Put32(&index[count*8], (unsigned)((std::max)(0.0, time)*1000000.0 + 0.5));
        Put32(&index[count*8+4], W3dZipCrc32(frame.data(), bytes));
        ++count;
    }
    if (pipe.Close() || !ok || !count || cancel.load() ||
        (!timing.pts.empty() && timing.pts.size() != count)) return false;
    memcpy(header, Magic, 8);
    Put32(header+8,w); Put32(header+12,h); Put32(header+16,count); Put32(header+20,task.side);
    Put32(header+24,(unsigned)(info.fps*1000.0+0.5));
    Put32(header+28,(unsigned)(info.duration*1000000.0+0.5));
    Put32(header+32,(unsigned)(info.displayAspect*1000000.0+0.5));
    Put32(header+36,task.source.bytes); Put32(header+40,task.source.hash);
    Put32(header+44,info.audio); Put32(header+48,info.avc420);
    Put32(header+52,W3dZipCrc32(index.data(), index.size()));
    Put32(header+56,(unsigned)(timing.tolerance*1000000.0 + 0.5));
    Put32(header+60,W3dZipCrc32(header,60));
    return fwrite(index.data(), 1, index.size(), out) == index.size() && !fseek(out, 0, SEEK_SET) &&
           fwrite(header, 1, HeaderSize, out) == HeaderSize && !ferror(out);
}

bool Generate(Task& task, const std::atomic<bool>& cancel) {
    if (!task.internal) {
        const std::string dir = task.output.substr(0,task.output.find_last_of('/'));
        if (!w3dFileSystem::DiskEnsureDirectory(dir) || !Fingerprint(task.input, task.source)) return false;
    }
    if (task.input.empty() || task.temp.empty() || !task.source.bytes) return false;
    FILE* out = fopen(task.temp.c_str(), "wb");
    if (!out) return false;
    bool ok = Encode(task, out, cancel);
    if (fclose(out) != 0 || cancel.load()) ok = false;
    if (ok && !task.internal) {
        Signature now;
        ok = Fingerprint(task.input, now) && now == task.source;
#ifdef _WIN32
        if (ok) ok = MoveFileExA(task.temp.c_str(), task.output.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
        if (ok) ok = rename(task.temp.c_str(), task.output.c_str()) == 0;
#endif
    }
    if (!ok) remove(task.temp.c_str());
    return ok;
}

struct Batch {
    std::vector<Task> tasks;
    std::atomic<bool> cancel{false}, done{false};
    std::atomic<unsigned> completed{0};
    unsigned displayed = 0;
    unsigned owner = 0, available = 0;
    std::thread worker;
    ~Batch() {
        cancel = true;
        if (worker.joinable()) worker.join();
    }
    void Run() {
        SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
        for (Task& task : tasks) {
            if (cancel.load()) break;
            if (task.internal) task.budget = (std::min)(MaxBytes, available + task.replaced);
            task.success = Generate(task, cancel);
            if (task.success && task.internal) {
                FILE* file = fopen(task.temp.c_str(), "rb");
                const long size = file && !fseek(file,0,SEEK_END) ? ftell(file) : -1;
                if (file) fclose(file);
                if (size < 0 || (unsigned)size > task.budget) task.success = false;
                else available = task.budget - (unsigned)size;
            }
            ++completed;
            if (!task.success && !cancel.load()) w3dLogfE("Video proxy failed: %s",task.input.c_str());
            WakeEditor();
        }
        done = true;
        WakeEditor();
    }
    static void WakeEditor() {
        SDL_Event ready = {};
        ready.type = SDL_USEREVENT;
        if (SDL_WasInit(SDL_INIT_EVENTS)) SDL_PushEvent(&ready);
    }
};
void ShowProgress(Batch& batch) {
    batch.displayed = batch.completed.load();
    NotifyProgress(std::string(T("Generating video proxies")) + " (" +
                   std::to_string(batch.displayed) + "/" + std::to_string(batch.tasks.size()) + ")");
}
// Constructed after the scratch directory, so shutdown joins before cleanup.
Batch& Generator() {
    Scratch();
    static Batch batch;
    return batch;
}
} } // namespace Proxy
#endif

bool W3dCanGenerateVideoProxies() {
#ifdef W3D_STRIP_FFMPEG
    return true;
#else
    return false;
#endif
}

bool W3dVideoProxiesBusy() {
#ifdef W3D_STRIP_FFMPEG
    return Proxy::Generator().worker.joinable();
#else
    return false;
#endif
}

void W3dCancelVideoProxies() {
#ifdef W3D_STRIP_FFMPEG
    Proxy::Generator().cancel = true;
#endif
}

void W3dGenerateVideoProxies(int shortSide) {
#ifdef W3D_STRIP_FFMPEG
    if (W3dVideoProxiesBusy() || !SceneCollection) return;
    Proxy::SyncProject();
    Proxy::Batch& batch = Proxy::Generator();
    batch.tasks.clear();
    batch.owner = SceneCollection->serial;
    batch.cancel = batch.done = false;
    // Keep the result mountable by the signed 32-bit ZIP reader. Account
    // for replacements, including proxies still awaiting a project save.
    W3dZipReader* zip = W3dContainerReader();
    batch.available = Proxy::MaxBytes - 1024*1024;
    if (zip) {
        FILE* file = fopen(zip->Path().c_str(),"rb");
        const long size = file && !fseek(file,0,SEEK_END) ? ftell(file) : -1;
        if (file) fclose(file);
        batch.available = size < 0 || (unsigned)size >= batch.available ? 0 : batch.available - (unsigned)size;
    }
    std::map<std::string,unsigned> staged;
    for (const auto& item : Proxy::pending) {
        Proxy::Signature file;
        if (!Proxy::Fingerprint(item.second,file)) continue;
        const unsigned old = zip ? zip->Size(item.first) : 0;
        staged[item.first] = file.bytes;
        batch.available = batch.available + old > file.bytes ? batch.available + old - file.bytes : 0;
    }
    std::set<std::string> seen;
    const std::vector<W3dStripRow> strips = CompositeRows(false);
    for (const W3dStripRow& row : strips) {
        if (row.object->getType() != ObjectType::video2d) continue;
        const std::string& source = static_cast<Video2D*>(row.object)->video;
        if (source.empty() || !seen.insert(source).second) continue;
        Proxy::Task task;
        task.input = MediaSource(source, true);
        task.internal = W3dContainerExists(source);
        if (task.internal) Proxy::InternalSignature(source, task.source);
        // Refresh all existing levels, including damaged files. Keep earlier
        // projects using the unsuffixed name, whose preset is in its header.
        std::vector<int> levels;
        if (shortSide) levels.push_back(shortSide);
        else {
            if (Proxy::Exists(Proxy::Name(source, task.internal, 0), task.internal)) levels.push_back(0);
            for (int i = 0; i < W3dProxySizeCount; ++i)
                if (Proxy::Exists(Proxy::Name(source, task.internal, W3dProxySizes[i]), task.internal))
                    levels.push_back(W3dProxySizes[i]);
            if (levels.empty()) levels.push_back(g_w3dProxyQuality > 0 ? g_w3dProxyQuality : 240);
        }
        for (int level : levels) {
            task.output = Proxy::Name(source, task.internal, level);
            task.side = level;
            if (!level) {
                Proxy::Clip previous;
                Proxy::OpenLevel(source, task.internal, 0, previous);
                task.side = previous.resolution >= 140 && previous.resolution <= 1080 ? previous.resolution : 240;
            }
            if (task.internal) {
                task.replaced = staged.count(task.output) ? staged[task.output] : (zip ? zip->Size(task.output) : 0);
                task.temp = Scratch().File(".w3proxy");
            } else task.temp = task.output + "." + std::to_string(W3dMsNow()) + ".tmp";
            batch.tasks.push_back(task);
        }
    }
    if (batch.tasks.empty()) { Notify(T("No video strips"),true); return; }
    batch.completed = 0;
    Proxy::ShowProgress(batch);
    batch.worker = std::thread(&Proxy::Batch::Run,&batch);
#else
    (void)shortSide;
    Notify(T("Generate proxies on a computer or Android"),true);
#endif
}

void W3dVideoProxyTick() {
#ifdef W3D_STRIP_FFMPEG
    if (!W3dVideoProxiesBusy()) return;
    Proxy::Batch& batch = Proxy::Generator();
    const bool same = SceneCollection && SceneCollection->serial == batch.owner;
    if (!same) batch.cancel = true;
    if (!batch.done.load()) {
        if (batch.displayed != batch.completed.load()) Proxy::ShowProgress(batch);
        return;
    }
    batch.worker.join();
    NotifyProgress("");
    if (!same) return;
    unsigned ready = 0;
    bool internal = false;
    for (const Proxy::Task& task : batch.tasks) {
        if (!task.success) continue;
        ++ready;
        if (task.internal) {
            const std::string old = Proxy::pending[task.output];
            if (!old.empty()) remove(old.c_str());
            Proxy::pending[task.output] = task.temp;
            internal = true;
        }
    }
    if (ready) W3dResetVideoPreview();
    if (internal) {
        W3dTouchedChanges();
        Notify(T("Save the project to embed the proxies"),false);
    }
    const bool error = !batch.cancel.load() && ready != batch.tasks.size();
    const char* label = batch.cancel.load() ? T("Proxy generation canceled") :
                        error ? T("Some proxies failed") : T("Proxies ready");
    Notify(std::string(label) + " (" + std::to_string(ready) + "/" + std::to_string(batch.tasks.size()) + ")", error);
    batch.tasks.clear();
    g_redraw = true;
#endif
}

bool W3dSaveVideoProxies(W3dContainerWriter& writer) {
#ifdef W3D_SYMBIAN
    Proxy::CloseReaders();
#endif
    Proxy::SyncProject();
    for (Proxy::Pending::const_iterator i = Proxy::pending.begin(); i != Proxy::pending.end(); ++i)
        if (!writer.AddStoredFile(i->first,i->second)) return false;
    return true;
}

void W3dVideoProxiesSaved() {
    // Only embedded proxies refer to offsets in the archive being replaced.
    // Decoded frames, thumbnails and external proxy files survive an ordinary save.
    bool readersMoved = false;
    for (Proxy::Clips::iterator it = Proxy::clips.begin(); it != Proxy::clips.end();) {
        if (W3dContainerExists(it->first)) {
            if (!it->second.first.file.empty()) readersMoved = true;
            Proxy::clips.erase(it++);
        } else ++it;
    }
#ifdef W3D_STRIP_FFMPEG
    if (readersMoved) ++mediaGeneration; // discard asynchronous reads at the old offsets
#else
    (void)readersMoved;
#endif
    for (Proxy::Pending::const_iterator i = Proxy::pending.begin(); i != Proxy::pending.end(); ++i)
        remove(i->second.c_str());
    Proxy::pending.clear();
    Proxy::project = W3dContainerMountedPath();
}
