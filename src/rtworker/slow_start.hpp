#pragma once
// A start that usually takes 2 s and now and then 40 (NVIDIA's NGX, look_ngx.cpp), named in the log: once it has lasted
// `after_ms`, and every few seconds from then on, a line says where the starting thread stands (module+offset, the
// innermost call first), the processor time it used, what the helper read from files and how busy the PC is. The first
// line comes with the helper's other threads, as the start may be waiting for one of them. A start in time logs nothing.
// Module names only, never their folders: logs are posted on public pages.
//
// The starting thread may hold any lock, Windows' loader lock among them, for the whole wait. So the watcher is running
// before the start begins, a thread is stopped only while its stack is copied, and the names come from the kernel
// (GetMappedFileName), not from the loader.
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace xi12::look {
class SlowStart {
  public:
    SlowStart(const char *what, FILE *log, DWORD after_ms = 5000) : what_(what), log_(log), after_(after_ms ? after_ms : 1) {
        if (!log_ || !DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &thread_, 0, FALSE, DUPLICATE_SAME_ACCESS))
            return;
        id_ = GetCurrentThreadId();
        stop_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        ready_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        begin_ = now();
        if (stop_ && ready_)
            watcher_ = CreateThread(nullptr, 0, &SlowStart::entry, this, 0, nullptr);
        if (watcher_)
            WaitForSingleObject(ready_, 1000);
    }
    ~SlowStart() {
        if (watcher_) {
            SetEvent(stop_);
            WaitForSingleObject(watcher_, INFINITE);
        }
        for (HANDLE h : {watcher_, ready_, stop_, thread_})
            if (h)
                CloseHandle(h);
    }
    SlowStart(const SlowStart &) = delete;
    SlowStart &operator=(const SlowStart &) = delete;

  private:
    static constexpr size_t kStack = 128 * 1024;
    static constexpr unsigned kFrames = 24, kLooks = 30, kThreads = 32;
    struct Usage { ULONGLONG at = 0, cpu = 0, read = 0, idle = 0, total = 0; };

    static ULONGLONG ticks(const FILETIME &f) { return ULONGLONG(f.dwHighDateTime) << 32 | f.dwLowDateTime; }
    Usage now() const {
        Usage u;
        u.at = GetTickCount64();
        FILETIME a, b, kernel, user, idle;
        if (GetThreadTimes(thread_, &a, &b, &kernel, &user))
            u.cpu = (ticks(kernel) + ticks(user)) / 10000;
        IO_COUNTERS io{};
        if (GetProcessIoCounters(GetCurrentProcess(), &io))
            u.read = io.ReadTransferCount;
        if (GetSystemTimes(&idle, &kernel, &user))   // (kernel time counts the idle time too)
            u.idle = ticks(idle), u.total = ticks(kernel) + ticks(user);
        return u;
    }

    // Copies the thread's registers and the top of its stack while it is stopped. Nothing here takes a lock.
    size_t copy(HANDLE thread, CONTEXT &c) {
        c = {};
        c.ContextFlags = CONTEXT_FULL;
        if (SuspendThread(thread) == DWORD(-1))
            return 0;
        size_t size = 0;
        MEMORY_BASIC_INFORMATION m{};
        if (GetThreadContext(thread, &c) && VirtualQuery(reinterpret_cast<void *>(c.Rsp), &m, sizeof m)) {
            const size_t left = size_t(uintptr_t(m.BaseAddress) + m.RegionSize - c.Rsp);
            SIZE_T got = 0;
            if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(c.Rsp), stack_, left < kStack ? left : kStack, &got))
                size = got;
        }
        ResumeThread(thread);
        return size;
    }

    // Walks the copy. An address into the real stack is moved to the same place in the copy, so the walk never reads the
    // real one, which has gone on since.
    unsigned walk(CONTEXT &c, size_t size, uintptr_t (&frames)[kFrames]) {
        const uintptr_t from = c.Rsp, to = uintptr_t(stack_);
        unsigned count = 0;
        __try {
            while (count < kFrames && c.Rip) {
                for (DWORD64 *r : {&c.Rsp, &c.Rbp, &c.Rbx, &c.Rsi, &c.Rdi, &c.R12, &c.R13, &c.R14, &c.R15})
                    if (*r >= from && *r < from + size)
                        *r += to - from;
                frames[count++] = c.Rip;
                if (c.Rsp < to || c.Rsp + sizeof(DWORD64) > to + size)
                    break;
                DWORD64 base = 0, frame = 0;
                void *data = nullptr;
                // (a return address can be the first byte after its function)
                if (auto *f = RtlLookupFunctionEntry(c.Rip - (count > 1 ? 1 : 0), &base, nullptr)) {
                    RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
                } else {
                    c.Rip = *reinterpret_cast<const DWORD64 *>(c.Rsp);
                    c.Rsp += sizeof(DWORD64);
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        return count;
    }

    static void describe(const uintptr_t *frames, unsigned count, char *out, size_t size) {
        size_t used = 0;
        out[0] = 0;
        for (unsigned i = 0; i < count && used + 1 < size; ++i) {
            MEMORY_BASIC_INFORMATION m{};
            char path[MAX_PATH] = {};
            const bool named = VirtualQuery(reinterpret_cast<void *>(frames[i]), &m, sizeof m) &&
                               K32GetMappedFileNameA(GetCurrentProcess(), reinterpret_cast<void *>(frames[i]), path, MAX_PATH);
            const char *name = named && strrchr(path, '\\') ? strrchr(path, '\\') + 1 : "?";
            const int n = snprintf(out + used, size - used, "%s%s+0x%llX", i ? " < " : "", name,
                                   static_cast<unsigned long long>(frames[i] - (named ? uintptr_t(m.AllocationBase) : 0)));
            if (n < 0)
                break;
            used += size_t(n);
        }
        if (!count)
            snprintf(out, size, "not read");
    }

    void look(HANDLE thread, uintptr_t (&frames)[kFrames], unsigned &count) {
        CONTEXT c;
        const size_t size = copy(thread, c);
        count = size ? walk(c, size, frames) : 0;
        describe(frames, count, text_, sizeof text_);
    }

    void others() {
        const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (all == INVALID_HANDLE_VALUE)
            return;
        THREADENTRY32 t{sizeof t};
        unsigned shown = 0;
        for (BOOL more = Thread32First(all, &t); more && shown < kThreads; more = Thread32Next(all, &t)) {
            if (t.th32OwnerProcessID != GetCurrentProcessId() || t.th32ThreadID == id_ || t.th32ThreadID == GetCurrentThreadId())
                continue;
            const HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, t.th32ThreadID);
            if (!h)
                continue;
            uintptr_t frames[kFrames];
            unsigned count = 0;
            look(h, frames, count);
            CloseHandle(h);
            fprintf(log_, "%s slow start:   thread %lu: %s\n", what_, t.th32ThreadID, text_);
            ++shown;
        }
        CloseHandle(all);
    }

    void watch() {
        SetEvent(ready_);
        const DWORD every = after_ < 3000 ? after_ : 3000;
        uintptr_t last[kFrames] = {}, frames[kFrames] = {};
        unsigned last_count = 0, looks = 0;
        Usage before = begin_;
        for (DWORD wait = after_; WaitForSingleObject(stop_, wait) == WAIT_TIMEOUT; wait = every) {
            if (looks == kLooks)
                continue;
            unsigned count = 0;
            look(thread_, frames, count);
            const Usage u = now();
            const bool same = looks && count && count == last_count && !memcmp(frames, last, count * sizeof frames[0]);
            const double busy = u.total > before.total ? 100.0 - 100.0 * double(u.idle - before.idle) / double(u.total - before.total) : 0.0;
            fprintf(log_, "%s slow start: %.1f s so far; in the last %.1f s its thread used %.2f s of processor time, the helper read "
                    "%.1f MB, the PC was %.0f %% busy; it stands %s\n", what_, double(u.at - begin_.at) / 1000.0, double(u.at - before.at) / 1000.0,
                    double(u.cpu - before.cpu) / 1000.0, double(u.read - before.read) / 1048576.0, busy, same ? "at the same place" : text_);
            if (!looks++)
                others();
            fflush(log_);
            memcpy(last, frames, sizeof last);
            last_count = count;
            before = u;
        }
        if (looks)
            fprintf(log_, "%s slow start: over after %.1f s\n", what_, double(GetTickCount64() - begin_.at) / 1000.0), fflush(log_);
    }
    static DWORD WINAPI entry(void *self) {
        static_cast<SlowStart *>(self)->watch();
        return 0;
    }

    const char *what_;
    FILE *log_;
    DWORD after_, id_ = 0;
    HANDLE thread_ = nullptr, stop_ = nullptr, ready_ = nullptr, watcher_ = nullptr;
    Usage begin_;
    char text_[2048] = {};
    alignas(16) unsigned char stack_[kStack];
};
}
