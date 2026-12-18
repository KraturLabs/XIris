#include "look_watch.hpp"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <psapi.h>
#include <tlhelp32.h>

namespace xi12::look {
namespace {
using ull = unsigned long long;
uint64_t whole(const FILETIME &t) { return uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime; }   // 100 ns steps
uint64_t thread_cpu(HANDLE thread) {
    FILETIME made, ended, kernel{}, user{};
    return GetThreadTimes(thread, &made, &ended, &kernel, &user) ? whole(kernel) + whole(user) : 0;
}
uint64_t process_cpu() {
    FILETIME made, ended, kernel{}, user{};
    return GetProcessTimes(GetCurrentProcess(), &made, &ended, &kernel, &user) ? whole(kernel) + whole(user) : 0;
}
using Query = LONG(NTAPI *)(HANDLE, int, void *, ULONG, ULONG *);
Query query_thread() {
    static const auto query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
    return query;
}
uintptr_t stack_end(HANDLE thread) {
    struct { LONG status; void *teb; uintptr_t process, id, affinity; LONG priority, base; } basic{};
    if (!query_thread() || query_thread()(thread, 0 /* ThreadBasicInformation */, &basic, sizeof basic, nullptr) < 0 || !basic.teb)
        return 0;
    return uintptr_t(static_cast<const NT_TIB *>(basic.teb)->StackBase);
}
size_t copy_words(uintptr_t from, uintptr_t end, uintptr_t *to, size_t most) {
    size_t n = 0;
    __try {
        for (; n < most && from + sizeof(uintptr_t) <= end; from += sizeof(uintptr_t)) {
            to[n] = *reinterpret_cast<const uintptr_t *>(from);
            ++n;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}
// The word is an address just past a call in code: a place a function returns to (or a leftover of one).
bool after_call(uintptr_t at) {
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(reinterpret_cast<const void *>(at), &m, sizeof m) || m.State != MEM_COMMIT ||
        !(m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
        return false;
    __try {
        const auto *p = reinterpret_cast<const unsigned char *>(at);
        if (p[-5] == 0xE8)
            return true;
        for (int back = 2; back <= 7; ++back)   // a call through a register or memory: FF /2
            if (p[-back] == 0xFF && (p[1 - back] & 0x38) == 0x10)
                return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}
// The exported function nearest below `at` in the module at `base` (null: none).
const char *nearest_export(uintptr_t base, uintptr_t at, uint32_t &past) {
    __try {
        const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
        const DWORD where = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
        if (!where)
            return nullptr;
        const auto *table = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY *>(base + where);
        const auto *names = reinterpret_cast<const DWORD *>(base + table->AddressOfNames);
        const auto *order = reinterpret_cast<const WORD *>(base + table->AddressOfNameOrdinals);
        const auto *places = reinterpret_cast<const DWORD *>(base + table->AddressOfFunctions);
        const uint32_t rva = uint32_t(at - base);
        const char *best = nullptr;
        past = UINT32_MAX;
        for (DWORD i = 0; i < table->NumberOfNames; ++i) {
            const DWORD place = places[order[i]];
            if (place <= rva && rva - place < past) {
                past = rva - place;
                best = reinterpret_cast<const char *>(base + names[i]);
            }
        }
        return best;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
void add(char *out, size_t size, const char *format, ...) {
    const size_t used = strlen(out);
    va_list args;
    va_start(args, format);
    if (used + 1 < size)
        vsnprintf(out + used, size - used, format, args);
    va_end(args);
}
}

const char *const StallWatch::kAsks[12] = {"upscaler", "sun", "shadow-maps", "own-sun", "lamps", "shafts", "bounce", "path-tracing",
                                           "water", "frame-generation", "mist", "reset"};

StallWatch &watch() {
    static StallWatch one;
    return one;
}

void StallWatch::begin(unsigned list) {
    mark_run_[list] = ++runs_ & 0xFFFFFF;
    mark_count_[list] = 0;
}

void StallWatch::mark(ID3D12GraphicsCommandList *on, unsigned list, const char *what) {
    const uint32_t at = mark_count_[list];
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList2> writes;
    if (!marks_ || at >= kMarks || FAILED(on->QueryInterface(IID_PPV_ARGS(&writes))))
        return;
    mark_name_[list][at] = what;
    mark_count_[list] = at + 1;
    const D3D12_GPU_VIRTUAL_ADDRESS to = marks_->GetGPUVirtualAddress() + list * 8;
    const uint32_t value = mark_run_[list] << 8 | (at + 1);
    const D3D12_WRITEBUFFERIMMEDIATE_PARAMETER words[2]{{to, value}, {to + 4, value}};
    const D3D12_WRITEBUFFERIMMEDIATE_MODE modes[2]{D3D12_WRITEBUFFERIMMEDIATE_MODE_MARKER_IN, D3D12_WRITEBUFFERIMMEDIATE_MODE_MARKER_OUT};
    writes->WriteBufferImmediate(2, words, modes);
}

void StallWatch::start(ID3D12Device *dev, IDXGIAdapter1 *adapter, ID3D12Fence *own, ID3D12Fence *inputs, ID3D12Fence *done,
                       ID3D12Fence *between, DWORD game, const wchar_t *path) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    frequency_ = f.QuadPart;
    started_ = front_changed_ = now();
    dev_ = dev, own_ = own, inputs_ = inputs, done_ = done, between_ = between, game_ = game;
    main_id_ = GetCurrentThreadId();
    if (adapter)
        adapter->QueryInterface(IID_PPV_ARGS(&adapter_));
    const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = kLists * 8;
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    void *values = nullptr;
    if (FAILED(dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&marks_))) ||
        FAILED(marks_->Map(0, nullptr, &values)))
        marks_.Reset();   // (no marks: the notes do without them)
    mark_values_ = static_cast<const volatile uint32_t *>(values);
    WIN32_FILE_ATTRIBUTE_DATA old{};   // (a few kB a note: past 4 MB it starts over)
    const bool full = GetFileAttributesExW(path, GetFileExInfoStandard, &old) && (old.nFileSizeHigh || old.nFileSizeLow > (4u << 20));
    file_ = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, full ? CREATE_ALWAYS : OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
    stop_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &main_, 0, FALSE, DUPLICATE_SAME_ACCESS);
    SYSTEMTIME t;
    GetLocalTime(&t);
    say("");
    say("== helper pid %lu, %04u-%02u-%02u %02u:%02u:%02u: the stall watch is on (test build for issue 277; %s)", GetCurrentProcessId(), t.wYear,
        t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, marks_ ? "with marks on the card" : "no marks on the card");
    if (file_ == INVALID_HANDLE_VALUE || !stop_ || !main_)
        return;
    step("starting");
    thread_ = std::thread([this] { run(); });
    memory_thread_ = std::thread([this] { sample_memory(); });
}

void StallWatch::stop() {
    if (!stop_)
        return;
    SetEvent(stop_);
    for (std::thread *t : {&thread_, &memory_thread_})
        if (t->joinable())
            t->join();
    say("== helper pid %lu ended as asked after %.0f s, %u hand-offs, %u stalls", GetCurrentProcessId(), ms(now() - started_) / 1000.0,
        hand_offs_.load(), stalls_);
    if (file_ != INVALID_HANDLE_VALUE)
        CloseHandle(file_);
    if (main_)
        CloseHandle(main_);
    CloseHandle(stop_);
    file_ = INVALID_HANDLE_VALUE, main_ = stop_ = nullptr;
    marks_.Reset();
    adapter_.Reset();
}

// A line, written at once: the game may end this process at any moment.
void StallWatch::say(const char *format, ...) {
    if (file_ == INVALID_HANDLE_VALUE)
        return;
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(line_, sizeof line_ - 2, format, args);
    va_end(args);
    const size_t length = n < 0 ? 0 : (std::min)(size_t(n), sizeof line_ - 3);
    line_[length] = '\r', line_[length + 1] = '\n';
    DWORD wrote;
    WriteFile(file_, line_, DWORD(length + 2), &wrote, nullptr);
}

// Video memory, twice a second, on a thread of its own: the question goes to the driver, which may be what hangs.
void StallWatch::sample_memory() {
    while (adapter_ && WaitForSingleObject(stop_, 500) == WAIT_TIMEOUT) {
        const LONGLONG asked = now();
        memory_asked_.store(asked);
        DXGI_QUERY_VIDEO_MEMORY_INFO local{}, shared{};
        adapter_->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local);
        adapter_->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &shared);
        const uint32_t at = memories_.load();
        memory_[at % kMemory] = {asked, ms(now() - asked), local.CurrentUsage, local.Budget, shared.CurrentUsage};
        memories_.store(at + 1);
        memory_asked_.store(0);
    }
}

StallWatch::Tick StallWatch::tick() const {
    Tick t{};
    t.at = now();
    t.inputs = inputs_->GetCompletedValue();
    t.answered = (std::min)(done_->GetCompletedValue(), between_->GetCompletedValue());
    t.own = own_->GetCompletedValue();
    t.main_cpu = thread_cpu(main_);
    t.cpu = process_cpu();
    FILETIME idle{}, kernel{}, user{};
    GetSystemTimes(&idle, &kernel, &user);
    t.idle = whole(idle), t.busy = whole(kernel) + whole(user);   // (kernel holds idle)
    t.steps = steps_.load(std::memory_order_acquire);
    return t;
}

void StallWatch::run() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    uint64_t owed = 0;            // the hand-off that waits for its answer (0: none)
    LONGLONG since = 0, said = 0, last_at = 0;
    bool noted = false, looked = false;
    uint32_t slow_said = 0;       // the long step already written down
    Tick was{};
    while (WaitForSingleObject(stop_, 20) == WAIT_TIMEOUT) {
        const Tick t = tick();
        if (last_at && ms(t.at - last_at) > 150)   // this thread only sleeps 20 ms: the whole process, or the PC, stood still
            late_at_ = t.at, late_ms_ = ms(t.at - last_at);
        last_at = t.at;
        tick_[ticks_++ % kTicks] = t;
        DWORD front = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &front);
        if ((front == game_) != game_in_front_)
            game_in_front_ = front == game_, front_changed_ = t.at;
        if (t.inputs > t.answered) {
            if (owed != t.answered + 1) {
                if (noted)
                    say("  %+7.0f ms: OVER, hand-off %llu answered; now %llu is owed", ms(t.at - since), ull(owed), ull(t.answered + 1));
                owed = t.answered + 1, since = t.at, noted = looked = false;
            }
            const double quiet = ms(t.at - since);
            if (quiet < kQuietMs) {
                was = t;
                continue;
            }
            if (!noted) {
                noted = true, said = t.at;
                note_cpu_ = t.cpu, note_main_cpu_ = t.main_cpu;
                if (++stalls_ <= kWhole)
                    note(owed, quiet, t);
                else
                    say("STALL %u: hand-off %llu, no answer for %.0f ms (no whole note: %u are written already)", stalls_, ull(owed), quiet, kWhole);
                last_at = 0;   // (the note's own time is no standstill)
            } else if (stalls_ <= kWhole) {
                // (the first seconds closely; a first run may take a minute)
                if (quiet < 3000 ? t.own != was.own || t.steps != was.steps || ms(t.at - said) >= 100 : ms(t.at - said) >= 1000)
                    said = t.at, follow(t, quiet);
                if (!looked && ms(t.at - before_at_) >= 150)
                    looked = true, look_again(), last_at = 0;
            }
            was = t;
            continue;
        }
        if (noted)
            say("  %+7.0f ms: OVER, hand-off %llu answered", ms(t.at - since), ull(owed));
        owed = 0, noted = looked = false;
        was = t;
        // No hand-off waits, but the main thread is long at something: worth a line (it may be what a stall grows from).
        const Step s = step_[(t.steps - 1) % kSteps];
        if (t.steps && t.steps != slow_said && ms(t.at - s.at) > 400 && strcmp(s.what, "asleep")) {
            slow_said = t.steps;
            say("slow, nothing owed: \"%s\" (%llu) for %.0f ms so far", s.what, ull(s.n), ms(t.at - s.at));
        }
    }
}

void StallWatch::card_state(char *out, size_t size, uint64_t own) const {
    out[0] = 0;
    const uint64_t last = last_sent_.load(std::memory_order_acquire);
    if (own >= last) {
        add(out, size, "the card has finished everything we gave it (%llu)", ull(last));
        return;
    }
    const Sent s = sent_[(own + 1) % kSent];
    add(out, size, "the card is at %llu of %llu: ", ull(own + 1), ull(last));
    if (s.value != own + 1) {
        add(out, size, "(no record of it)");
        return;
    }
    add(out, size, "%s %llu (size %llu), given %.0f ms ago", s.what, ull(s.n), ull(s.size), ms(now() - s.at));
    if (s.list < kLists && mark_values_) {
        const uint32_t reached = mark_values_[s.list * 2], finished = mark_values_[s.list * 2 + 1], run = mark_run_[s.list];
        const auto name = [&](uint32_t value) {
            const uint32_t i = value >> 8 == run ? value & 0xFF : 0;
            return i && i <= kMarks ? mark_name_[s.list][i - 1] : "nothing yet";
        };
        add(out, size, "; reached \"%s\", finished \"%s\"", name(reached), name(finished));
    }
}

void StallWatch::note(uint64_t n, double quiet, const Tick &at) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    say("");
    say("STALL %u at %02u:%02u:%02u.%03u: hand-off %llu, no answer for %.0f ms; this helper is %.1f s old", stalls_, t.wHour, t.wMinute, t.wSecond,
        t.wMilliseconds, ull(n), quiet, ms(at.at - started_) / 1000.0);
    const uint64_t last = last_sent_.load(std::memory_order_acquire);
    const uint32_t served = hand_offs_.load(std::memory_order_acquire);
    say(" fences: the game's inputs %llu, our answers %llu, made frames %llu; our own queue %llu of %llu; the last hand-off we took up and submitted: %llu",
        ull(at.inputs), ull(done_->GetCompletedValue()), ull(between_->GetCompletedValue()), ull(at.own), ull(last),
        ull(served ? hand_off_[(served - 1) % kHandOffs].n : 0));
    const uint32_t steps = steps_.load(std::memory_order_acquire);
    const Step s = step_[(steps - 1) % kSteps];
    say(" main thread: \"%s\" (%llu) for %.0f ms", s.what, ull(s.n), ms(now() - s.at));
    char text[3000];
    card_state(text, sizeof text, at.own);
    say(" card: %s", text);
    for (uint64_t v = at.own + 1; v <= last && v <= at.own + 12; ++v) {   // all it still has to do, the marks of each
        const Sent w = sent_[v % kSent];
        if (w.value != v)
            continue;
        snprintf(text, sizeof text, "  waiting on the card, %llu: %s %llu, size %llu, given %.0f ms ago", ull(v), w.what, ull(w.n), ull(w.size),
                 ms(now() - w.at));
        if (w.list < kLists && mark_values_) {
            const uint32_t run = mark_run_[w.list], reached = mark_values_[w.list * 2], finished = mark_values_[w.list * 2 + 1];
            const uint32_t r = reached >> 8 == run ? reached & 0xFF : 0, f = finished >> 8 == run ? finished & 0xFF : 0;
            add(text, sizeof text, "; marks (+ finished, ! reached, - not yet):");
            for (uint32_t i = 0; i < mark_count_[w.list]; ++i)
                add(text, sizeof text, "%s%s%s", i ? ", " : " ", mark_name_[w.list][i], i < f ? "+" : i < r ? "!" : "-");
        }
        say("%s", text);
    }
    // (the cheap and certain first: what follows asks Windows more, and the game ends us at a second)
    recent_steps();
    load_modules();
    stack(main_, "main thread");
    before_count_ = threads(before_);
    before_at_ = now();
    process_state();
    memory_state();
    last_hand_offs();
    lead_up();
    say(" the device says 0x%08X; this note took %.0f ms", unsigned(dev_->GetDeviceRemovedReason()), ms(now() - at.at));
}

void StallWatch::recent_steps() {
    const uint32_t count = steps_.load(std::memory_order_acquire);
    const uint32_t kept = (std::min)(count, kSteps - 8);
    say(" the main thread's steps with their ms, newest first (the last 24, then any of 5 ms or more among the last %u):", kept);
    char text[3000] = "";
    LONGLONG end = now();
    for (uint32_t i = 0; i < kept; ++i) {
        const Step s = step_[(count - 1 - i) % kSteps];
        const double long_ms = ms(end - s.at);
        end = s.at;
        if (s.what && (i < 24 || (long_ms >= 5 && strcmp(s.what, "asleep"))))
            add(text, sizeof text, "%s%s %llu: %.2f", text[0] ? " | " : "  ", s.what, ull(s.n), long_ms);
    }
    say("%s", text);
}

void StallWatch::last_hand_offs() {
    const uint32_t count = hand_offs_.load(std::memory_order_acquire);
    say(" the last hand-offs, newest first (ms since it began, ms to record and submit, ms on the card):");
    for (uint32_t i = 0; i < (std::min)(count, kHandOffs - 1); ++i) {
        const HandOff h = hand_off_[(count - 1 - i) % kHandOffs];
        char asks[200] = "", card[16] = "-";
        for (unsigned b = 0; b < 12; ++b)
            if (h.asks >> b & 1)
                add(asks, sizeof asks, " %s", kAsks[b]);
        if (h.gpu_ms >= 0)
            snprintf(card, sizeof card, "%.1f", h.gpu_ms);
        say("  %llu: %.0f, %.2f, %s; pictures %llu at %ux%u, scene frame %llu, %u casters, %u shapes, %u bodies, %u lamps;%s", ull(h.n), ms(now() - h.begun),
            ms(h.sent - h.begun), card, ull(h.generation), h.width, h.height, ull(h.scene_frame), h.casters, h.shapes, h.bodies, h.lamps, asks);
    }
}

// The last second or so, a line every 100 ms: did it build up, or stop at once?
void StallWatch::lead_up() {
    say(" the last second (ms ago: inputs, answers, our queue, steps; %% of a processor the main thread and the whole helper used; %% the PC was busy):");
    const unsigned kept = (std::min)(ticks_, kTicks);
    const LONGLONG end = now();
    const Tick *was = nullptr;
    for (unsigned i = kept; i-- > 0;) {
        const Tick &t = tick_[(ticks_ - 1 - i) % kTicks];
        if (was && ms(t.at - was->at) < 95 && i)
            continue;
        if (was && t.at > was->at) {
            const double wall = ms(t.at - was->at) * 10000.0, all = double(t.busy - was->busy);
            say("  %5.0f: %llu, %llu, %llu, %u; %.0f%%, %.0f%%; %.0f%%", ms(end - t.at), ull(t.inputs), ull(t.answered), ull(t.own), t.steps,
                100.0 * double(t.main_cpu - was->main_cpu) / wall, 100.0 * double(t.cpu - was->cpu) / wall,
                all > 0 ? 100.0 - 100.0 * double(t.idle - was->idle) / all : 0.0);
        }
        was = &t;
    }
}

void StallWatch::process_state() {
    PROCESS_MEMORY_COUNTERS_EX m{};
    m.cb = sizeof m;
    K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&m), sizeof m);
    IO_COUNTERS io{};
    GetProcessIoCounters(GetCurrentProcess(), &io);
    MEMORYSTATUSEX pc{sizeof pc};
    GlobalMemoryStatusEx(&pc);
    DWORD handles = 0;
    GetProcessHandleCount(GetCurrentProcess(), &handles);
    const double mb = 1048576;
    say(" helper: %.0f MB private, %.0f MB in memory, %lu page faults, %lu handles, %.1f MB read, %.1f MB written; PC: %.0f of %.0f MB memory free",
        double(m.PrivateUsage) / mb, double(m.WorkingSetSize) / mb, m.PageFaultCount, handles, double(io.ReadTransferCount) / mb,
        double(io.WriteTransferCount) / mb, double(pc.ullAvailPhys) / mb, double(pc.ullTotalPhys) / mb);
    say(" the game's window is %s front, for %.1f s", game_in_front_ ? "in" : "NOT in", ms(now() - front_changed_) / 1000.0);
    if (late_at_)
        say(" a standstill of the whole helper or PC: this watch, which sleeps 20 ms, was last held up for %.0f ms, %.1f s ago", late_ms_,
            ms(now() - late_at_) / 1000.0);
    else
        say(" no standstill of the whole helper or PC so far (this watch was never held up)");
}

void StallWatch::memory_state() {
    if (const LONGLONG asked = memory_asked_.load())
        say(" video memory: a question to the driver has had NO answer for %.0f ms", ms(now() - asked));
    const uint32_t count = memories_.load();
    char text[1600] = "";
    const double mb = 1048576;
    for (uint32_t i = 0; i < (std::min)(count, kMemory - 1); ++i) {
        const Memory m = memory_[(count - 1 - i) % kMemory];
        add(text, sizeof text, "%s%.1f s ago %.0f of %.0f (shared %.0f, asked %.1f ms)", i ? " | " : "", ms(now() - m.at) / 1000.0, double(m.used) / mb,
            double(m.budget) / mb, double(m.shared) / mb, m.took_ms);
    }
    say(" video memory, MB the helper uses of what Windows grants it: %s", text);
}

void StallWatch::follow(const Tick &t, double quiet) {
    char text[700];
    card_state(text, sizeof text, t.own);
    const Step s = step_[(t.steps - 1) % kSteps];
    say("  %+7.0f ms: \"%s\" (%llu) for %.0f ms; processor time since the note: main thread %.0f ms, helper %.0f ms; %s", quiet, s.what, ull(s.n),
        ms(now() - s.at), double(t.main_cpu - note_main_cpu_) / 10000.0, double(t.cpu - note_cpu_) / 10000.0, text);
}

// Windows' own list of what is loaded, read without the loader's lock (the main thread may hold it).
void StallWatch::load_modules() {
    HMODULE found[kModules];
    DWORD bytes = 0;
    modules_ = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), found, sizeof found, &bytes))
        return;
    for (DWORD i = 0; i < bytes / sizeof *found && i < kModules; ++i) {
        Module &m = module_[modules_];
        MODULEINFO info{};
        if (!K32GetModuleInformation(GetCurrentProcess(), found[i], &info, sizeof info) ||
            !K32GetModuleBaseNameA(GetCurrentProcess(), found[i], m.name, sizeof m.name))
            continue;
        m.base = uintptr_t(info.lpBaseOfDll), m.size = info.SizeOfImage, m.seen = false;
        ++modules_;
    }
}

void StallWatch::place(uintptr_t at, char *out, size_t size) {
    for (unsigned i = 0; i < modules_; ++i) {
        Module &m = module_[i];
        if (at < m.base || at - m.base >= m.size)
            continue;
        m.seen = true;
        uint32_t past = 0;
        const char *name = nearest_export(m.base, at, past);
        if (name && past < 0x1000)
            snprintf(out, size, "%s+%llx(%.60s+%x)", m.name, ull(at - m.base), name, past);
        else
            snprintf(out, size, "%s+%llx", m.name, ull(at - m.base));
        return;
    }
    snprintf(out, size, "%llx", ull(at));
}

// Where a thread stands. It is stopped only while its registers and the top of its stack are copied, and nothing that
// could take a lock it holds runs meanwhile; everything is worked out from the copy.
void StallWatch::stack(HANDLE thread, const char *who) {
    const uintptr_t end = stack_end(thread);
    CONTEXT c{};
    c.ContextFlags = CONTEXT_CONTROL;
    size_t count = 0;
    if (!end || SuspendThread(thread) == DWORD(-1)) {
        say(" %s: could not be looked at (%lu)", who, GetLastError());
        return;
    }
    const bool got = GetThreadContext(thread, &c) != 0;
    if (got)
        count = copy_words(c.Rsp, end, words_, _countof(words_));
    ResumeThread(thread);
    if (!got)
        return;
    char text[3600], where[160];
    place(c.Rip, where, sizeof where);
    snprintf(text, sizeof text, " %s stands in %s; called from (a scan of its stack: some may be left over):", who, where);
    unsigned found = 0;
    for (size_t i = 0; i < count && found < 40; ++i) {
        bool code = false;
        for (unsigned m = 0; m < modules_ && !code; ++m)
            code = words_[i] >= module_[m].base && words_[i] - module_[m].base < module_[m].size;
        if (!code || !after_call(words_[i]))
            continue;
        place(words_[i], where, sizeof where);
        add(text, sizeof text, "%s %s", found++ ? "," : "", where);
    }
    say("%s", text);
}

unsigned StallWatch::threads(Thread (&out)[kThreads]) const {
    unsigned count = 0;
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (all == INVALID_HANDLE_VALUE)
        return 0;
    THREADENTRY32 e{sizeof e};
    for (BOOL more = Thread32First(all, &e); more && count < kThreads; more = Thread32Next(all, &e)) {
        if (e.th32OwnerProcessID != GetCurrentProcessId() || e.th32ThreadID == GetCurrentThreadId())
            continue;
        if (const HANDLE t = OpenThread(THREAD_QUERY_INFORMATION, FALSE, e.th32ThreadID)) {
            out[count++] = {e.th32ThreadID, thread_cpu(t)};
            CloseHandle(t);
        }
    }
    CloseHandle(all);
    return count;
}

void StallWatch::look_again() {
    const unsigned count = threads(after_);
    const double wall = ms(now() - before_at_);
    for (unsigned i = 0; i < count; ++i) {   // each one's work since the note, the most first
        uint64_t was = 0;
        for (unsigned b = 0; b < before_count_; ++b)
            if (before_[b].id == after_[i].id)
                was = before_[b].cpu;
        after_[i].cpu = after_[i].cpu > was ? after_[i].cpu - was : 0;
    }
    std::sort(after_, after_ + count, [](const Thread &a, const Thread &b) { return a.cpu > b.cpu; });
    say(" a second look, %.0f ms after the note, at the helper's %u threads:", wall, count);
    load_modules();
    stack(main_, "main thread");
    unsigned shown = 0;
    for (unsigned i = 0; i < count && shown < 5; ++i) {
        if (after_[i].cpu < 50000 || after_[i].id == main_id_)   // (5 ms)
            continue;
        ++shown;
        const HANDLE t = OpenThread(THREAD_QUERY_INFORMATION | THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, after_[i].id);
        if (!t)
            continue;
        uintptr_t start = 0;
        if (query_thread())
            query_thread()(t, 9 /* ThreadQuerySetWin32StartAddress */, &start, sizeof start, nullptr);
        char from[160], who[260];
        place(start, from, sizeof from);
        snprintf(who, sizeof who, "thread %lu (began in %s), %.0f ms of work since the note,", after_[i].id, from, double(after_[i].cpu) / 10000.0);
        stack(t, who);
        CloseHandle(t);
    }
    if (!shown)
        say("  no other thread worked");
    char text[2000] = "";
    for (unsigned i = 0; i < modules_; ++i)   // (which build of each file the places are in)
        if (module_[i].seen)
            add(text, sizeof text, " %s %zx", module_[i].name, module_[i].size);
    say(" those files' sizes in memory:%s", text);
}
}
