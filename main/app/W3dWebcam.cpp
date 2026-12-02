#include "app/W3dWebcam.h"

#ifdef W3D_LINUX_WEBCAM
#include "app/W3dPhotoCamera.h"
#include "ar/W3dCameraPixels.h"
#include "stb/stb_image.h"
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <atomic>
#include <chrono>
#include <thread>

namespace {
using std::size_t;
std::thread worker;
std::atomic<bool> stop(false);

int CameraIoctl(int fd, unsigned long cmd, void* params) {
    int result;
    do { result = ioctl(fd, cmd, params); } while (result < 0 && errno == EINTR);
    return result;
}

class Stream {
public:
    Stream() : denied(false), fd(-1), started(false) {}
    ~Stream() { Close(); }

    bool Open() {
        for (int index = 0; index < 16 && !stop; ++index) {
            char path[32];
            snprintf(path, sizeof(path), "/dev/video%d", index);
            fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) { denied = denied || errno == EACCES || errno == EPERM; continue; }
            if (Start()) return true;
            Close();
        }
        return false;
    }

    bool Pump(int session, bool& published) {
        pollfd pending = {fd, POLLIN, 0};
        const int ready = poll(&pending, 1, 100);
        if (ready < 0) return errno == EINTR;
        if (!ready || stop) return true;
        if (!(pending.revents & POLLIN)) return false;
        v4l2_buffer buffer = {};
        buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buffer.memory = V4L2_MEMORY_MMAP;
        if (CameraIoctl(fd, VIDIOC_DQBUF, &buffer) < 0) return errno == EAGAIN;
        if (buffer.index >= maps.size()) return false;
        const Map& map = maps[buffer.index];
        const auto now = std::chrono::steady_clock::now();
        if (!(buffer.flags & V4L2_BUF_FLAG_ERROR) && buffer.bytesused <= map.length && now >= nextFrame) {
            W3dCameraEvent event;
            if (Convert((const unsigned char*)map.bytes, buffer.bytesused, event) && !stop) {
                W3dCameraSubmit(session, event);
                nextFrame = now + std::chrono::milliseconds(45);
                published = true;
            }
        }
        return CameraIoctl(fd, VIDIOC_QBUF, &buffer) == 0;
    }

    bool denied;

private:
    struct Map { void* bytes; size_t length; };
    int fd;
    bool started;
    v4l2_pix_format format;
    std::vector<Map> maps;
    std::chrono::steady_clock::time_point nextFrame;

    bool Start() {
        v4l2_capability caps = {};
        if (CameraIoctl(fd, VIDIOC_QUERYCAP, &caps) < 0) return false;
        const unsigned flags = caps.capabilities & V4L2_CAP_DEVICE_CAPS ? caps.device_caps : caps.capabilities;
        if (!(flags & V4L2_CAP_VIDEO_CAPTURE) || !(flags & V4L2_CAP_STREAMING)) return false;

        v4l2_format request = {};
        request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        request.fmt.pix.width = 640;
        request.fmt.pix.height = 480;
        request.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
        request.fmt.pix.field = V4L2_FIELD_ANY;
        if (CameraIoctl(fd, VIDIOC_S_FMT, &request) < 0) return false;
        format = request.fmt.pix;
        if (format.pixelformat != V4L2_PIX_FMT_YUYV && format.pixelformat != V4L2_PIX_FMT_MJPEG) {
            request.fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
            if (CameraIoctl(fd, VIDIOC_S_FMT, &request) < 0) return false;
            format = request.fmt.pix;
        }
        if (format.pixelformat != V4L2_PIX_FMT_YUYV && format.pixelformat != V4L2_PIX_FMT_MJPEG) return false;
        if (!format.width || !format.height || format.width > 1920 || format.height > 1080) return false;
        if (format.pixelformat == V4L2_PIX_FMT_YUYV && ((format.width & 1) || format.bytesperline < format.width * 2)) return false;

        v4l2_requestbuffers buffers = {};
        buffers.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buffers.memory = V4L2_MEMORY_MMAP;
        buffers.count = 3;
        if (CameraIoctl(fd, VIDIOC_REQBUFS, &buffers) < 0 || !buffers.count) return false;
        for (unsigned i = 0; i < buffers.count; ++i) {
            v4l2_buffer buffer = {};
            buffer.type = buffers.type;
            buffer.memory = buffers.memory;
            buffer.index = i;
            if (CameraIoctl(fd, VIDIOC_QUERYBUF, &buffer) < 0) return false;
            Map map = {mmap(NULL, buffer.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, buffer.m.offset), buffer.length};
            if (map.bytes == MAP_FAILED) return false;
            maps.push_back(map);
            if (CameraIoctl(fd, VIDIOC_QBUF, &buffer) < 0) return false;
        }
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        started = CameraIoctl(fd, VIDIOC_STREAMON, &type) == 0;
        return started;
    }

    void Close() {
        if (fd < 0) return;
        if (started) { int type = V4L2_BUF_TYPE_VIDEO_CAPTURE; CameraIoctl(fd, VIDIOC_STREAMOFF, &type); }
        for (size_t i = 0; i < maps.size(); ++i) munmap(maps[i].bytes, maps[i].length);
        maps.clear();
        close(fd);
        fd = -1;
        started = false;
    }

    bool Convert(const unsigned char* source, size_t size, W3dCameraEvent& out) const {
        int w = (int)format.width, h = (int)format.height;
        if (format.pixelformat == V4L2_PIX_FMT_MJPEG) {
            int channels, jw, jh;
            if (!size || !stbi_info_from_memory(source, (int)size, &jw, &jh, &channels) || jw != w || jh != h) return false;
            unsigned char* rgba = stbi_load_from_memory(source, (int)size, &w, &h, &channels, 4);
            if (!rgba) return false;
            out.bytes.assign(rgba, rgba + (size_t)w * h * 4);
            stbi_image_free(rgba);
        } else {
            const size_t stride = format.bytesperline;
            if (size < stride * (h - 1) + w * 2) return false;
            out.bytes.resize((size_t)w * h * 4);
            for (int y = 0; y < h; ++y) {
                const unsigned char* p = source + y * stride;
                unsigned char* dest = &out.bytes[(size_t)y * w * 4];
                for (int x = 0; x < w; x += 2, p += 4, dest += 8) {
                    W3dCameraYuvToRgba(dest, p[0], p[1], p[3]);
                    W3dCameraYuvToRgba(dest + 4, p[2], p[1], p[3]);
                }
            }
        }
        out.status = W3dCameraPreview;
        out.width = out.cameraWidth = w;
        out.height = out.cameraHeight = h;
        return true;
    }
};

void Run(int session) {
    Stream stream;
    if (stream.Open()) {
        bool frames = false;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!stop && stream.Pump(session, frames) && (frames || std::chrono::steady_clock::now() < deadline)) {}
    }
    if (!stop) {
        W3dCameraEvent event;
        event.status = stream.denied ? W3dCameraDenied : W3dCameraError;
        W3dCameraSubmit(session, event);
    }
}
}

void W3dWebcamOpen(int session) {
    W3dWebcamClose();
    stop = false;
    try { worker = std::thread(Run, session); }
    catch (...) { W3dCameraEvent event; W3dCameraSubmit(session, event); }
}
void W3dWebcamClose() {
    stop = true;
    if (worker.joinable()) worker.join();
}
#endif
