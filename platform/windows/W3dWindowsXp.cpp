#include <windows.h>
#include <cstddef>
#include <cstring>

static DWORD WINAPI W3dDynamicTimeZone(PDYNAMIC_TIME_ZONE_INFORMATION result) {
    using Query = DWORD (WINAPI*)(PDYNAMIC_TIME_ZONE_INFORMATION);
    static const auto query = reinterpret_cast<Query>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetDynamicTimeZoneInformation"));
    if (query) return query(result);

    TIME_ZONE_INFORMATION zone = {};
    const DWORD status = GetTimeZoneInformation(&zone);
    if (status == TIME_ZONE_ID_INVALID) return status;
    static_assert(offsetof(DYNAMIC_TIME_ZONE_INFORMATION, TimeZoneKeyName) == sizeof(zone));
    *result = {};
    std::memcpy(result, &zone, sizeof(zone));
    std::memcpy(result->TimeZoneKeyName, zone.StandardName, sizeof(zone.StandardName));
    return status;
}

extern "C" {
// MinGW libstdc++ normally imports this entry directly from Kernel32.
decltype(&W3dDynamicTimeZone) w3dTimeZoneImport __asm__("__imp__GetDynamicTimeZoneInformation@4") = W3dDynamicTimeZone;
}
