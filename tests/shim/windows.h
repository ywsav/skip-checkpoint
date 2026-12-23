#pragma once
// Just enough of Windows to run the real plugin on Linux against a fake game (tests/host_test.cpp).
#include <sys/uio.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
using SIZE_T = size_t;
using HMODULE = void*;
using HANDLE = void*;
using DWORD = uint32_t;
using BOOL = int;
using LPCWSTR = const wchar_t*;
#define FALSE 0
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 4
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 2
#define ERROR_ALREADY_EXISTS 183
extern uint64_t fake_now;
extern int mutexes, ini_confirm, ini_panel;
extern const wchar_t* ini_key;
void* vicehook_export(const char* name);  // null: ViceHook isn't there
extern bool vicehook_loaded;
inline uint64_t GetTickCount64() { return fake_now; }
inline int GetCurrentProcess() { return 0; }
inline DWORD GetCurrentProcessId() { return 1; }
inline bool ReadProcessMemory(int, const void* a, void* o, size_t n, SIZE_T* got) {
    iovec l{o, n}, r{const_cast<void*>(a), n};
    const auto k = process_vm_readv(getpid(), &l, 1, &r, 1, 0);
    *got = k < 0 ? 0 : static_cast<size_t>(k);
    return *got == n;
}
inline HANDLE CreateMutexA(void*, BOOL, const char*) { return mutexes++, &mutexes; }
inline DWORD GetLastError() { return mutexes > 1 ? ERROR_ALREADY_EXISTS : 0; }
inline void CloseHandle(HANDLE) { mutexes--; }
inline HMODULE GetModuleHandleW(const wchar_t*) { return vicehook_loaded ? &fake_now : nullptr; }
inline void* GetProcAddress(HMODULE, const char* name) { return vicehook_export(name); }
inline void GetModuleHandleExW(int, LPCWSTR, HMODULE*) {}
inline DWORD GetModuleFileNameW(HMODULE, wchar_t* p, int) { return wcscpy(p, L"/tmp/x.asi"), 10; }
inline int GetPrivateProfileIntW(LPCWSTR, LPCWSTR key, int, LPCWSTR) { return !wcscmp(key, L"Confirm") ? ini_confirm : ini_panel; }
inline void GetPrivateProfileStringW(LPCWSTR, LPCWSTR, LPCWSTR, wchar_t* out, int, LPCWSTR) { wcscpy(out, ini_key); }
inline FILE* _wfopen(const wchar_t*, const wchar_t*) { return fopen("/tmp/panel.txt", "a"); }
