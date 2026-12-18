#ifdef _WIN32
#include "io/W3dFfmpegWindows.h"

#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <vector>

static std::wstring FfmpegExecutable(const wchar_t* tool, bool& bundled) {
    bundled = false;
    std::vector<wchar_t> module(32768);
    // Conservar los códecs de una instalación de FFmpeg que el usuario agregó a PATH.
    const DWORD pathLength = GetEnvironmentVariableW(L"PATH", NULL, 0);
    if (pathLength) {
        std::vector<wchar_t> path(pathLength);
        if (GetEnvironmentVariableW(L"PATH", path.data(), pathLength) < pathLength) {
            const DWORD found = SearchPathW(path.data(), tool, NULL, (DWORD)module.size(), module.data(), NULL);
            if (found && found < module.size()) return std::wstring(module.data(), found);
        }
    }
    const DWORD len = GetModuleFileNameW(NULL, module.data(), (DWORD)module.size());
    if (len && len < module.size()) {
        std::wstring local(module.data(), len);
        local.resize(local.find_last_of(L"\\/") + 1);
        local += L"ffmpeg\\";
        local += tool;
        const DWORD attributes = GetFileAttributesW(local.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            bundled = true;
            return local;
        }
    }
    return std::wstring();
}

FILE* W3dFfmpegOpenWindows(const std::string& arguments, bool write, void*& process) {
    return W3dFfmpegOpenWindows(arguments, write, process, L"ffmpeg.exe");
}

FILE* W3dFfmpegOpenWindows(const std::string& arguments, bool write, void*& process, const wchar_t* tool) {
    process = NULL;
    bool bundled;
    const std::wstring executable = FfmpegExecutable(tool, bundled);
    if (executable.empty()) return NULL;
    const int length = MultiByteToWideChar(CP_UTF8, 0, arguments.c_str(), -1, NULL, 0);
    if (!length) return NULL;
    std::wstring command = L"\"" + executable + L"\" ";
    // La conversion RGBA -> YUV del FFmpeg incluido corrompe filas en el camino SIMD.
    if (write && bundled) command += L"-cpuflags 0 ";
    const size_t prefix = command.size();
    command.resize(prefix + length);
    MultiByteToWideChar(CP_UTF8, 0, arguments.c_str(), -1, &command[prefix], length);

    SECURITY_ATTRIBUTES inherit = { sizeof(inherit), NULL, TRUE };
    HANDLE reader, writer;
    if (!CreatePipe(&reader, &writer, &inherit, 0)) return NULL;
    const HANDLE parent = write ? writer : reader;
    const HANDLE child = write ? reader : writer;
    HANDLE nullFile = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (nullFile == INVALID_HANDLE_VALUE || !SetHandleInformation(parent, HANDLE_FLAG_INHERIT, 0)) {
        if (nullFile != INVALID_HANDLE_VALUE) CloseHandle(nullFile);
        CloseHandle(parent);
        CloseHandle(child);
        return NULL;
    }

    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = write ? child : nullFile;
    startup.hStdOutput = write ? nullFile : child;
    startup.hStdError = nullFile;
    PROCESS_INFORMATION spawned = {};
    const BOOL started = CreateProcessW(executable.c_str(),
        &command[0], NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup, &spawned);
    CloseHandle(child);
    CloseHandle(nullFile);
    if (!started) {
        CloseHandle(parent);
        return NULL;
    }
    CloseHandle(spawned.hThread);
    const int fd = _open_osfhandle((intptr_t)parent, _O_BINARY | (write ? _O_WRONLY : _O_RDONLY));
    FILE* file = fd >= 0 ? _fdopen(fd, write ? "wb" : "rb") : NULL;
    if (!file) {
        if (fd >= 0) _close(fd); else CloseHandle(parent);
        WaitForSingleObject(spawned.hProcess, INFINITE);
        CloseHandle(spawned.hProcess);
        return NULL;
    }
    process = spawned.hProcess;
    return file;
}

int W3dFfmpegCloseWindows(FILE* file, void* process) {
    const int closed = fclose(file);
    DWORD status = 1;
    if (WaitForSingleObject(process, INFINITE) == WAIT_OBJECT_0) GetExitCodeProcess(process, &status);
    CloseHandle(process);
    return closed == 0 ? (int)status : -1;
}
#endif
