// A slow start named in the log (src/rtworker/slow_start.hpp), offline: a start in time says nothing; a slow one says
// where it stands, also while it holds Windows' loader lock; the walk goes through this program's own calls.
#include "../src/rtworker/slow_start.hpp"
#include <cstdlib>
#include <memory>
#include <string>

using xi12::look::SlowStart;
static int failed = 0;
static void check(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    failed += !ok;
}
static unsigned times(const std::string &s, const char *what) {
    unsigned n = 0;
    for (size_t at = 0; (at = s.find(what, at)) != std::string::npos; ++at)
        ++n;
    return n;
}
__declspec(noinline) static void inner(DWORD ms) { Sleep(ms); }
__declspec(noinline) static void outer(DWORD ms) { inner(ms); volatile int after = 1; (void)after; }

template <class Work> static std::string logged(DWORD after, Work &&work) {
    FILE *f = nullptr;
    if (tmpfile_s(&f) || !f)
        exit(99);
    {
        auto watch = std::make_unique<SlowStart>("test", f, after);
        work();
    }
    std::string text(size_t(ftell(f)), 0);
    rewind(f);
    text.resize(fread(text.data(), 1, text.size(), f));
    fclose(f);
    return text;
}

int main() {
    check(logged(2000, [] { outer(50); }).empty(), "a start in time logs nothing");

    const std::string slow = logged(200, [] { outer(1100); });
    printf("%s", slow.c_str());
    check(times(slow, "so far") >= 2, "a slow start is looked at again and again");
    check(times(slow, "at the same place") >= 1, "a wait shows as the same place");
    check(times(slow, "over after") == 1, "its end is logged once");
    check(times(slow.substr(0, slow.find('\n')), "slow-start-tests.exe+0x") >= 3, "the walk goes through this program's own calls");
    check(slow.find(":\\") == std::string::npos && slow.find("\\Device") == std::string::npos, "no folders in the log");

    using Lock = LONG(NTAPI *)(ULONG, ULONG *, ULONG_PTR *);
    using Unlock = LONG(NTAPI *)(ULONG, ULONG_PTR);
    const HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    const auto lock = reinterpret_cast<Lock>(GetProcAddress(nt, "LdrLockLoaderLock"));
    const auto unlock = reinterpret_cast<Unlock>(GetProcAddress(nt, "LdrUnlockLoaderLock"));
    const std::string held = logged(200, [&] {
        ULONG_PTR cookie = 0;
        lock(0, nullptr, &cookie);
        outer(1100);
        unlock(0, cookie);
    });
    check(times(held, "so far") >= 2, "it is looked at while it holds the loader lock");

    bool sound = true;   // stopped and walked thousands of times while it works, its results stay right
    const std::string busy = logged(1, [&] {
        const ULONGLONG until = GetTickCount64() + 3000;
        while (GetTickCount64() < until) {
            std::string s;
            for (int i = 0; i < 2000; ++i)
                s += char('a' + i % 26);
            sound &= s.size() == 2000 && s[1999] == char('a' + 1999 % 26);
        }
    });
    check(sound && times(busy, "so far") >= 10, "a working thread is unharmed by the looks");
    return failed;
}
