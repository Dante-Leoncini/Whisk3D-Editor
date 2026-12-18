#ifndef W3D_FFMPEG_WINDOWS_H
#define W3D_FFMPEG_WINDOWS_H

#ifdef _WIN32
#include <cstdio>
#include <string>

FILE* W3dFfmpegOpenWindows(const std::string& arguments, bool write, void*& process);
FILE* W3dFfmpegOpenWindows(const std::string& arguments, bool write, void*& process, const wchar_t* tool);
int W3dFfmpegCloseWindows(FILE* file, void* process);
#endif

#endif
