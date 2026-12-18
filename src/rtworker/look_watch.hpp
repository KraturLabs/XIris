// The stall watch (issue 277: the helper goes quiet for over a second in the middle of play, on an AMD card we do not
// have). A thread of its own follows the helper's main thread and our queue, and when a hand-off the game waits for has
// had no answer for kQuietMs it writes what both were doing to xiris-helper-stalls.log, again and again until the answer
// comes or the game ends the helper (a second in). The main thread only ever stores numbers and names here: it takes no
// lock, writes no file and waits for nothing. The rows are read while they may be written: a torn one is a wrong line in
// a note, nothing more.
#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <thread>
#include <wrl/client.h>

namespace xi12::look {
class StallWatch {
  public:
    // One served hand-off, as the notes list the last ones.
    struct HandOff {
        uint64_t n, generation, scene_frame;
        LONGLONG begun, sent;                       // the counter as its work began, and once everything was submitted
        uint32_t width, height, casters, shapes, bodies, lamps, asks;   // asks: kAsks' bits
        float gpu_ms;                               // its time on the card, once read back (below 0: not yet)
    };
    static constexpr unsigned kLists = 8;           // the command lists with marks: a job's and frame generation's, a ring slot each
    static const char *const kAsks[12];

    static LONGLONG now() {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return t.QuadPart;
    }
    // From the main thread, before its first hand-off; every fence outlives stop().
    void start(ID3D12Device *dev, IDXGIAdapter1 *adapter, ID3D12Fence *own, ID3D12Fence *inputs, ID3D12Fence *done,
               ID3D12Fence *between, DWORD game, const wchar_t *path);
    void stop();

    // What the main thread does from now on: a literal, and a number that goes with it.
    void step(const char *what, uint64_t n = 0) {
        const uint32_t at = steps_.load(std::memory_order_relaxed);
        step_[at % kSteps] = {what, n, now()};
        steps_.store(at + 1, std::memory_order_release);
    }
    // A list submitted on our queue, and the value of our fence behind it. `list`: its marks (kLists: it has none).
    void sent(uint64_t value, const char *what, uint64_t n = 0, uint64_t size = 0, unsigned list = kLists) {
        sent_[value % kSent] = {value, what, n, size, now(), list};
        last_sent_.store(value, std::memory_order_release);
    }
    void served(const HandOff &h) {
        const uint32_t at = hand_offs_.load(std::memory_order_relaxed);
        hand_off_[at % kHandOffs] = h;
        hand_offs_.store(at + 1, std::memory_order_release);
    }
    void timed(uint64_t n, float gpu_ms) {
        for (HandOff &h : hand_off_)
            if (h.n == n)
                h.gpu_ms = gpu_ms;
    }
    // Marks in a command list: the card writes one as it reaches it and again once everything before it is finished.
    void begin(unsigned list);
    void mark(ID3D12GraphicsCommandList *on, unsigned list, const char *what);

  private:
    static constexpr unsigned kSteps = 256, kSent = 256, kHandOffs = 32, kMarks = 64, kTicks = 64, kMemory = 16, kThreads = 160,
                              kModules = 160;
    static constexpr double kQuietMs = 300;   // (the game gives up at 1000)
    static constexpr unsigned kWhole = 8;     // whole notes a helper writes; a line each after that
    struct Step { const char *what; uint64_t n; LONGLONG at; };
    struct Sent { uint64_t value; const char *what; uint64_t n, size; LONGLONG at; unsigned list; };
    struct Tick { LONGLONG at; uint64_t inputs, answered, own, main_cpu, cpu, idle, busy; uint32_t steps; };
    struct Memory { LONGLONG at; double took_ms; uint64_t used, budget, shared; };
    struct Thread { DWORD id; uint64_t cpu; };
    struct Module { uintptr_t base; size_t size; char name[48]; bool seen; };

    double ms(LONGLONG ticks) const { return double(ticks) * 1000.0 / double(frequency_); }
    void say(const char *format, ...);
    void run();
    void sample_memory();
    Tick tick() const;
    void card_state(char *out, size_t size, uint64_t own) const;   // the submission our queue stands at, and its marks
    void note(uint64_t n, double quiet, const Tick &t);            // the whole note
    void follow(const Tick &t, double quiet);                      // a line while it lasts
    void look_again();                                             // the threads that worked since the note, and where they stand
    void recent_steps();
    void last_hand_offs();
    void lead_up();
    void process_state();
    void memory_state();
    void load_modules();
    void place(uintptr_t at, char *out, size_t size);
    void stack(HANDLE thread, const char *who);
    unsigned threads(Thread (&out)[kThreads]) const;

    std::atomic<uint32_t> steps_{0}, hand_offs_{0}, memories_{0};
    std::atomic<uint64_t> last_sent_{0};
    Step step_[kSteps]{};
    Sent sent_[kSent]{};
    HandOff hand_off_[kHandOffs]{};
    Memory memory_[kMemory]{};
    std::atomic<LONGLONG> memory_asked_{0};   // a question about video memory not answered yet, since then (0: none)

    Microsoft::WRL::ComPtr<ID3D12Resource> marks_;   // two words a list: the last mark reached, and finished
    const volatile uint32_t *mark_values_ = nullptr;
    uint32_t mark_run_[kLists]{}, mark_count_[kLists]{}, runs_ = 0;
    const char *mark_name_[kLists][kMarks]{};

    ID3D12Device *dev_ = nullptr;
    Microsoft::WRL::ComPtr<IDXGIAdapter3> adapter_;
    ID3D12Fence *own_ = nullptr, *inputs_ = nullptr, *done_ = nullptr, *between_ = nullptr;
    DWORD game_ = 0, main_id_ = 0;
    HANDLE main_ = nullptr, file_ = INVALID_HANDLE_VALUE, stop_ = nullptr;
    LONGLONG frequency_ = 1, started_ = 0, front_changed_ = 0, late_at_ = 0, before_at_ = 0;
    double late_ms_ = 0;
    bool game_in_front_ = false;
    Tick tick_[kTicks]{};
    unsigned ticks_ = 0, stalls_ = 0, before_count_ = 0, modules_ = 0;
    uint64_t note_cpu_ = 0, note_main_cpu_ = 0;
    Thread before_[kThreads]{}, after_[kThreads]{};
    Module module_[kModules]{};
    uintptr_t words_[8192]{};   // a stopped thread's stack, copied
    char line_[4096]{};
    std::thread thread_, memory_thread_;
};
// The helper's one watch.
StallWatch &watch();
}
