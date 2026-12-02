#include "driver_keys.hpp"
#include <psapi.h>
#include <cstdint>
#include <cstring>
#include <cwchar>

namespace xi12 {
void log(const char *fmt, ...);
}

namespace xi12::native::driver_keys {
unsigned redirect(HMODULE module, const void *async, const void *key) {
    auto *const base = reinterpret_cast<BYTE *>(module);
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY &imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imports.VirtualAddress) return 0;
    unsigned changed = 0;
    for (auto *d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + imports.VirtualAddress); d->Name; ++d) {
        // By name (the entry may already point at an add-on's hook); a file without its name table is left alone.
        if (_stricmp(reinterpret_cast<const char *>(base + d->Name), "user32.dll") || !d->OriginalFirstThunk) continue;
        const auto *names = reinterpret_cast<const IMAGE_THUNK_DATA *>(base + d->OriginalFirstThunk);
        auto *slots = reinterpret_cast<IMAGE_THUNK_DATA *>(base + d->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            const char *name = reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(base + names->u1.AddressOfData)->Name;
            const void *to = !strcmp(name, "GetAsyncKeyState") ? async : !strcmp(name, "GetKeyState") ? key : nullptr;
            if (!to || uintptr_t(slots->u1.Function) == uintptr_t(to)) continue;
            DWORD was = 0;
            if (!VirtualProtect(&slots->u1.Function, sizeof slots->u1.Function, PAGE_READWRITE, &was)) continue;
            InterlockedExchangePointer(reinterpret_cast<void **>(&slots->u1.Function), const_cast<void *>(to));
            VirtualProtect(&slots->u1.Function, sizeof slots->u1.Function, was, &was);
            ++changed;
        }
    }
    return changed;
}

void direct() {
    const HMODULE win32u = GetModuleHandleW(L"win32u.dll");   // (Windows 10 and later; before it, nothing changes)
    const auto *async = win32u ? reinterpret_cast<const void *>(GetProcAddress(win32u, "NtUserGetAsyncKeyState")) : nullptr;
    const auto *key = win32u ? reinterpret_cast<const void *>(GetProcAddress(win32u, "NtUserGetKeyState")) : nullptr;
    if (!async || !key) return;
    HMODULE modules[1024];
    DWORD bytes = 0;
    if (!EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes)) return;
    for (DWORD i = 0; i < bytes / sizeof *modules && i < 1024; ++i) {
        wchar_t path[MAX_PATH];
        if (!GetModuleFileNameW(modules[i], path, MAX_PATH)) continue;
        _wcslwr_s(path);
        if (!wcsstr(path, L"\\driverstore\\")) continue;
        if (const unsigned n = redirect(modules[i], async, key)) {
            const wchar_t *file = wcsrchr(path, L'\\');
            log("native: %ls: its key checks (%u) go straight to Windows, not through an add-on's hook", file ? file + 1 : path, n);
        }
    }
}
}
