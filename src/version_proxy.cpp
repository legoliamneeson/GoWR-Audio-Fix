#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "audio_logger.h"

namespace {

INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
HMODULE g_realVersion = nullptr;

using Fn_GetFileVersionInfoA        = BOOL  (WINAPI*)(LPCSTR, DWORD, DWORD, LPVOID);
using Fn_GetFileVersionInfoByHandle = int   (WINAPI*)(int, LPCWSTR, int, int);
using Fn_GetFileVersionInfoExA      = BOOL  (WINAPI*)(DWORD, LPCSTR, DWORD, DWORD, LPVOID);
using Fn_GetFileVersionInfoExW      = BOOL  (WINAPI*)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);
using Fn_GetFileVersionInfoSizeA    = DWORD (WINAPI*)(LPCSTR, LPDWORD);
using Fn_GetFileVersionInfoSizeExA  = DWORD (WINAPI*)(DWORD, LPCSTR, LPDWORD);
using Fn_GetFileVersionInfoSizeExW  = DWORD (WINAPI*)(DWORD, LPCWSTR, LPDWORD);
using Fn_GetFileVersionInfoSizeW    = DWORD (WINAPI*)(LPCWSTR, LPDWORD);
using Fn_GetFileVersionInfoW        = BOOL  (WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID);
using Fn_VerFindFileA               = DWORD (WINAPI*)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT, LPSTR, PUINT);
using Fn_VerFindFileW               = DWORD (WINAPI*)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT, LPWSTR, PUINT);
using Fn_VerInstallFileA            = DWORD (WINAPI*)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT);
using Fn_VerInstallFileW            = DWORD (WINAPI*)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT);
using Fn_VerQueryValueA             = BOOL  (WINAPI*)(LPCVOID, LPCSTR, LPVOID*, PUINT);
using Fn_VerQueryValueW             = BOOL  (WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT);

Fn_GetFileVersionInfoA        pGetFileVersionInfoA;
Fn_GetFileVersionInfoByHandle pGetFileVersionInfoByHandle;
Fn_GetFileVersionInfoExA      pGetFileVersionInfoExA;
Fn_GetFileVersionInfoExW      pGetFileVersionInfoExW;
Fn_GetFileVersionInfoSizeA    pGetFileVersionInfoSizeA;
Fn_GetFileVersionInfoSizeExA  pGetFileVersionInfoSizeExA;
Fn_GetFileVersionInfoSizeExW  pGetFileVersionInfoSizeExW;
Fn_GetFileVersionInfoSizeW    pGetFileVersionInfoSizeW;
Fn_GetFileVersionInfoW        pGetFileVersionInfoW;
Fn_VerFindFileA               pVerFindFileA;
Fn_VerFindFileW               pVerFindFileW;
Fn_VerInstallFileA            pVerInstallFileA;
Fn_VerInstallFileW            pVerInstallFileW;
Fn_VerQueryValueA             pVerQueryValueA;
Fn_VerQueryValueW             pVerQueryValueW;

BOOL CALLBACK LoadRealVersion(PINIT_ONCE, PVOID, PVOID*)
{
    wchar_t sysDir[MAX_PATH]{};
    UINT n = GetSystemDirectoryW(sysDir, MAX_PATH - 16);
    if (n == 0 || n >= MAX_PATH - 16) return FALSE;
    lstrcatW(sysDir, L"\\version.dll");
    g_realVersion = LoadLibraryW(sysDir);
    if (!g_realVersion) return FALSE;

    pGetFileVersionInfoA        = reinterpret_cast<Fn_GetFileVersionInfoA>(GetProcAddress(g_realVersion, "GetFileVersionInfoA"));
    pGetFileVersionInfoByHandle = reinterpret_cast<Fn_GetFileVersionInfoByHandle>(GetProcAddress(g_realVersion, "GetFileVersionInfoByHandle"));
    pGetFileVersionInfoExA      = reinterpret_cast<Fn_GetFileVersionInfoExA>(GetProcAddress(g_realVersion, "GetFileVersionInfoExA"));
    pGetFileVersionInfoExW      = reinterpret_cast<Fn_GetFileVersionInfoExW>(GetProcAddress(g_realVersion, "GetFileVersionInfoExW"));
    pGetFileVersionInfoSizeA    = reinterpret_cast<Fn_GetFileVersionInfoSizeA>(GetProcAddress(g_realVersion, "GetFileVersionInfoSizeA"));
    pGetFileVersionInfoSizeExA  = reinterpret_cast<Fn_GetFileVersionInfoSizeExA>(GetProcAddress(g_realVersion, "GetFileVersionInfoSizeExA"));
    pGetFileVersionInfoSizeExW  = reinterpret_cast<Fn_GetFileVersionInfoSizeExW>(GetProcAddress(g_realVersion, "GetFileVersionInfoSizeExW"));
    pGetFileVersionInfoSizeW    = reinterpret_cast<Fn_GetFileVersionInfoSizeW>(GetProcAddress(g_realVersion, "GetFileVersionInfoSizeW"));
    pGetFileVersionInfoW        = reinterpret_cast<Fn_GetFileVersionInfoW>(GetProcAddress(g_realVersion, "GetFileVersionInfoW"));
    pVerFindFileA               = reinterpret_cast<Fn_VerFindFileA>(GetProcAddress(g_realVersion, "VerFindFileA"));
    pVerFindFileW               = reinterpret_cast<Fn_VerFindFileW>(GetProcAddress(g_realVersion, "VerFindFileW"));
    pVerInstallFileA            = reinterpret_cast<Fn_VerInstallFileA>(GetProcAddress(g_realVersion, "VerInstallFileA"));
    pVerInstallFileW            = reinterpret_cast<Fn_VerInstallFileW>(GetProcAddress(g_realVersion, "VerInstallFileW"));
    pVerQueryValueA             = reinterpret_cast<Fn_VerQueryValueA>(GetProcAddress(g_realVersion, "VerQueryValueA"));
    pVerQueryValueW             = reinterpret_cast<Fn_VerQueryValueW>(GetProcAddress(g_realVersion, "VerQueryValueW"));
    return TRUE;
}

void EnsureRealVersion()
{
    InitOnceExecuteOnce(&g_once, LoadRealVersion, nullptr, nullptr);
}

} // namespace

extern "C" {

BOOL WINAPI Proxy_GetFileVersionInfoA(LPCSTR a, DWORD b, DWORD c, LPVOID d) {
    EnsureRealVersion();
    return pGetFileVersionInfoA ? pGetFileVersionInfoA(a, b, c, d) : FALSE;
}
int WINAPI Proxy_GetFileVersionInfoByHandle(int a, LPCWSTR b, int c, int d) {
    EnsureRealVersion();
    return pGetFileVersionInfoByHandle ? pGetFileVersionInfoByHandle(a, b, c, d) : 0;
}
BOOL WINAPI Proxy_GetFileVersionInfoExA(DWORD a, LPCSTR b, DWORD c, DWORD d, LPVOID e) {
    EnsureRealVersion();
    return pGetFileVersionInfoExA ? pGetFileVersionInfoExA(a, b, c, d, e) : FALSE;
}
BOOL WINAPI Proxy_GetFileVersionInfoExW(DWORD a, LPCWSTR b, DWORD c, DWORD d, LPVOID e) {
    EnsureRealVersion();
    return pGetFileVersionInfoExW ? pGetFileVersionInfoExW(a, b, c, d, e) : FALSE;
}
DWORD WINAPI Proxy_GetFileVersionInfoSizeA(LPCSTR a, LPDWORD b) {
    EnsureRealVersion();
    return pGetFileVersionInfoSizeA ? pGetFileVersionInfoSizeA(a, b) : 0;
}
DWORD WINAPI Proxy_GetFileVersionInfoSizeExA(DWORD a, LPCSTR b, LPDWORD c) {
    EnsureRealVersion();
    return pGetFileVersionInfoSizeExA ? pGetFileVersionInfoSizeExA(a, b, c) : 0;
}
DWORD WINAPI Proxy_GetFileVersionInfoSizeExW(DWORD a, LPCWSTR b, LPDWORD c) {
    EnsureRealVersion();
    return pGetFileVersionInfoSizeExW ? pGetFileVersionInfoSizeExW(a, b, c) : 0;
}
DWORD WINAPI Proxy_GetFileVersionInfoSizeW(LPCWSTR a, LPDWORD b) {
    EnsureRealVersion();
    return pGetFileVersionInfoSizeW ? pGetFileVersionInfoSizeW(a, b) : 0;
}
BOOL WINAPI Proxy_GetFileVersionInfoW(LPCWSTR a, DWORD b, DWORD c, LPVOID d) {
    EnsureRealVersion();
    return pGetFileVersionInfoW ? pGetFileVersionInfoW(a, b, c, d) : FALSE;
}
DWORD WINAPI Proxy_VerFindFileA(DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPSTR e, PUINT f, LPSTR g, PUINT h) {
    EnsureRealVersion();
    return pVerFindFileA ? pVerFindFileA(a, b, c, d, e, f, g, h) : 0;
}
DWORD WINAPI Proxy_VerFindFileW(DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPWSTR e, PUINT f, LPWSTR g, PUINT h) {
    EnsureRealVersion();
    return pVerFindFileW ? pVerFindFileW(a, b, c, d, e, f, g, h) : 0;
}
DWORD WINAPI Proxy_VerInstallFileA(DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPCSTR e, LPCSTR f, LPSTR g, PUINT h) {
    EnsureRealVersion();
    return pVerInstallFileA ? pVerInstallFileA(a, b, c, d, e, f, g, h) : 0;
}
DWORD WINAPI Proxy_VerInstallFileW(DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPCWSTR e, LPCWSTR f, LPWSTR g, PUINT h) {
    EnsureRealVersion();
    return pVerInstallFileW ? pVerInstallFileW(a, b, c, d, e, f, g, h) : 0;
}
BOOL WINAPI Proxy_VerQueryValueA(LPCVOID a, LPCSTR b, LPVOID* c, PUINT d) {
    EnsureRealVersion();
    return pVerQueryValueA ? pVerQueryValueA(a, b, c, d) : FALSE;
}
BOOL WINAPI Proxy_VerQueryValueW(LPCVOID a, LPCWSTR b, LPVOID* c, PUINT d) {
    EnsureRealVersion();
    return pVerQueryValueW ? pVerQueryValueW(a, b, c, d) : FALSE;
}

} // extern "C"

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        AudioLogger_Init(hinst);
    } else if (reason == DLL_PROCESS_DETACH) {
        AudioLogger_Shutdown();
        if (g_realVersion) {
            FreeLibrary(g_realVersion);
            g_realVersion = nullptr;
        }
    }
    return TRUE;
}
