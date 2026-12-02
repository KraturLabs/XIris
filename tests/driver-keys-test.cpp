// The graphics drivers' key checks (driver_keys.cpp), offline: this program's own import table stands in for a driver's.
// Its two user32 key checks are pointed elsewhere, its calls then land there, a second pass changes nothing, and
// win32u.dll's system calls (what the drivers get in the game) answer as user32 does.
#include "driver_keys.hpp"
#include <cstdarg>
#include <cstdio>

namespace xi12 {
void log(const char *fmt, ...) { va_list ap; va_start(ap, fmt); std::vprintf(fmt, ap); va_end(ap); std::printf("\n"); }
}

static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++failed; } } while (0)

static int async_calls = 0, key_calls = 0;
static SHORT WINAPI fake_async(int) { ++async_calls; return 0x1234; }
static SHORT WINAPI fake_key(int) { ++key_calls; return 0x0567; }

int main() {
    using xi12::native::driver_keys::redirect;
    using Check = SHORT(WINAPI *)(int);
    const HMODULE user32 = GetModuleHandleW(L"user32.dll"), win32u = LoadLibraryW(L"win32u.dll");
    const auto real_key = reinterpret_cast<Check>(GetProcAddress(user32, "GetKeyState"));
    const auto sys_key = win32u ? reinterpret_cast<Check>(GetProcAddress(win32u, "NtUserGetKeyState")) : nullptr;
    const auto sys_async = win32u ? reinterpret_cast<Check>(GetProcAddress(win32u, "NtUserGetAsyncKeyState")) : nullptr;
    CHECK(sys_key && sys_async);
    if (sys_key) CHECK((sys_key(VK_NUMLOCK) & 1) == (real_key(VK_NUMLOCK) & 1));   // the same toggle state

    const HMODULE self = GetModuleHandleW(nullptr);
    CHECK(redirect(self, reinterpret_cast<const void *>(&fake_async), reinterpret_cast<const void *>(&fake_key)) == 2);
    CHECK(GetAsyncKeyState(VK_SHIFT) == 0x1234 && async_calls == 1);   // (through this program's import table)
    CHECK(GetKeyState(VK_SHIFT) == 0x0567 && key_calls == 1);
    CHECK(redirect(self, reinterpret_cast<const void *>(&fake_async), reinterpret_cast<const void *>(&fake_key)) == 0);
    CHECK(redirect(nullptr, nullptr, nullptr) == 0);

    std::printf(failed ? "%d failed\n" : "driver keys: all passed\n", failed);
    return failed;
}
