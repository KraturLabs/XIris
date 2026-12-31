// Expanded Texture Memory (src/front/texture_memory.cpp): the game's routine found by what its code does, and its four
// numbers changed so that a block of 320 MB is asked for first and the game's own 192 MB second. Offline, on a made-up
// piece of code, and on the game's own (FFXiMain.dll as unpacked images) where any are given.
#include "../src/front/texture_memory.cpp"
#include "game-copy.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

#define CHECK(x) do { if (!(x)) { printf("FAIL %u: %s\n", __LINE__, #x); return 1; } ++checks; } while (0)

namespace xi12 {
int cfg_int(const char *, int def) { return def; }
void log(const char *, ...) {}
}
using namespace xi12::texture_memory;

static void put(uintptr_t at, uint32_t v) { memcpy(reinterpret_cast<void *>(at), &v, 4); }
static uint32_t jump_to(uintptr_t call, uintptr_t to) { return uint32_t(to - (call + 5)); }
// The routine at `at` with the game's numbers, its block taken by `take` and laid out by `lay`, which keeps the bounds.
static void make(uintptr_t at, uintptr_t take, uintptr_t lay, uintptr_t bounds) {
    std::istringstream is(kRoutine);
    std::string tok;
    auto p = reinterpret_cast<uint8_t *>(at);
    while (is >> tok) *p++ = tok == "??" ? 0 : uint8_t(std::stoul(tok, nullptr, 16));
    for (int n : { 5, 60, 81 }) put(at + n, 0x05A02000);
    for (int n : { 21, 54, 86 }) put(at + n, 64 * MB);
    for (int n : { 28, 37 }) put(at + n, 256);
    for (int n : { 65, 90 }) put(at + n + 1, jump_to(at + n, take));
    put(at + 147, jump_to(at + 146, lay));
    const uint8_t code[] = { 0x8B, 0x44, 0x24, 0x08, 0x8B, 0x4C, 0x24, 0x04, 0x68, 0, 0, 0, 0, 0x68, 0, 0, 0, 0, 0x50 };
    memcpy(reinterpret_cast<void *>(lay), code, sizeof code);
    put(lay + 9, uint32_t(bounds + 4));
    put(lay + 14, uint32_t(bounds));
}

// The game's own allocator, run on a block of ours: laid out, filled, emptied and filled again, with everything it hands
// out checked. `whole`: pieces of exactly the size asked for are to be used again.
struct GamePool {
    using Lay = void(__cdecl *)(uint32_t, uint32_t, uint32_t *, uint32_t *);
    using Take = uint32_t(__cdecl *)(uint32_t, uint32_t, uint32_t, uint32_t);
    using Give = void(__cdecl *)(uint32_t);
    Lay lay; Take take[2]; Give give;
    uint32_t head = 0, end = 0;
    explicit GamePool(uintptr_t backward)   // (one stretch of code, the same in every build seen)
        : lay(Lay(backward - 0x1F0)), take{ Take(backward - 0xE0), Take(backward) }, give(Give(backward + 0x190)) {}
    static uint32_t at(uint32_t p, int field) { return reinterpret_cast<const uint32_t *>(p)[field]; }
    // Every piece from the first to the last, and the free ones both ways: linked as they lie, none beside another.
    bool sound(size_t used) const {
        std::vector<uint32_t> empty;
        size_t taken = 0;
        uint32_t before = 0;
        for (uint32_t p = head; p != end; before = p, p = at(p, 2)) {
            if (p < head || p > end || (p & 15) || at(p, 3) != before || at(p, 2) < p + 32) return false;
            if (at(p, 1)) ++taken;
            else if (before && !at(before, 1)) return false;
            else empty.push_back(p);
        }
        if (taken != used || at(end, 3) != before) return false;
        uint32_t next = end;
        for (size_t i = empty.size(); i--; next = empty[i])
            if (at(next, 5) != empty[i] || at(empty[i], 4) != next) return false;
        return at(next, 5) == 0 || (at(next, 5) == head && at(head, 1));
    }
};
static int run_pool(uintptr_t backward, bool whole, unsigned &checks) {
    GamePool g(backward);
    constexpr uint32_t room = 8 * MB;
    const auto memory = static_cast<uint8_t *>(VirtualAlloc(nullptr, room, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    CHECK(memory);
    const auto saved = g_bounds;
    uint32_t bounds[] = { uint32_t(uintptr_t(memory)), uint32_t(uintptr_t(memory)) + room };
    // Put the other pool just above or below the allowed range, one case per search direction.
    g_bounds = uintptr_t(bounds);
    for (int way = 0; way < 2; ++way) {
        if (!whole) {
            bounds[0] = uint32_t(uintptr_t(memory)) + (way ? room : -room);
            bounds[1] = bounds[0] + room;
        }
        const auto fresh = [&] { memset(memory, 0, room), g.lay(uint32_t(uintptr_t(memory)), room - 128, &g.head, &g.end); };   // (128 less, as the game: the last header ends past the size told)
        fresh();
        const auto take = [&](uint32_t n) { return g.take[way](n, g.head, g.end, 0); };
        // A gap of one size between two pieces, the rest too small: 0, 16 and 32 bytes over what is asked for.
        for (uint32_t over : { 0u, 16u, 32u }) {
            fresh();
            const uint32_t a = take(4096), b = take(MB), c = take(4096);
            CHECK(a && b && c);
            size_t used = 3;
            while (take(MB / 2)) ++used;   // (nothing as large left but the gap)
            g.give(b), --used;
            CHECK(g.sound(used));
            const uint32_t again = take(MB - over);
            CHECK(over == 32 ? again != 0 : again == (over == 0 && whole ? b : 0));   // (16 over: no room for a header)
            CHECK(g.sound(used + (again != 0)));
            if (again) g.give(again);
            CHECK(g.sound(used));
        }
        // Long use at random, mostly of a few sizes as textures are: nothing handed out twice or written over.
        fresh();
        std::vector<std::pair<uint32_t, uint32_t>> live;
        uint32_t seed = 394 + way;
        const auto random = [&](uint32_t n) { return (seed = seed * 1664525 + 1013904223) / 65536 % n; };
        const auto bad = [&](const std::pair<uint32_t, uint32_t> &l) {
            const auto p = reinterpret_cast<const uint32_t *>(l.first + 32);
            return p[0] != l.first || p[l.second / 4 - 1] != l.first;
        };
        for (int n = 0; n < 60000; ++n) {
            if (live.empty() || random(100) < 52) {
                static const uint32_t sizes[] = { 262256, 65648, 65648, 16496, 16496, 4208 };
                const uint32_t want = random(4) ? sizes[random(6)] : 32 + 16 * random(3000);
                if (const uint32_t p = take(want)) {
                    if (g.at(p, 2) < p + 32 + want) return printf("FAIL: a piece too small\n"), 1;
                    reinterpret_cast<uint32_t *>(p + 32)[0] = p, reinterpret_cast<uint32_t *>(p + 32)[want / 4 - 1] = p;
                    live.push_back({ p, want });
                    continue;
                }
            }
            const size_t i = random(uint32_t(live.size()));
            if (bad(live[i])) return printf("FAIL: written over\n"), 1;
            g.give(live[i].first), live[i] = live.back(), live.pop_back();
            if (n % 50 == 0 && !g.sound(live.size())) return printf("FAIL: links after %d\n", n), 1;
        }
        CHECK(g.sound(live.size()));
        for (const auto &l : live) { CHECK(!bad(l)); g.give(l.first); }
        CHECK(g.sound(0) && g.at(g.head, 2) == g.end);   // (one piece again)
    }
    g_bounds = saved;
    VirtualFree(memory, 0, MEM_RELEASE);
    return 0;
}

int main(int argc, char **argv) {
    unsigned checks = 0;
    auto mem = static_cast<uint8_t *>(VirtualAlloc(nullptr, 0x4000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    const uintptr_t image = uintptr_t(mem), text = image + 0x1000, at = text + 0x123, take = text + 0x800, lay = text + 0x900, bounds = image + 0x3000;
    const auto look = [&] { return find(text, 0x1000, image, 0x4000); };
    CHECK(!look().found());
    make(at, take, lay, bounds);
    Routine r = look();
    CHECK(r.found() && r.bounds == bounds && r.limit[0] == at + 28 && r.limit[1] == at + 37 && r.retry_block == at + 86 && r.retry_total == at + 81);
    // 320 MB first, as 384 less 64; then 192 MB with the same smaller blocks behind it. Nothing else changes.
    std::vector<uint8_t> before(mem, mem + 0x4000);
    CHECK(enlarge(r));
    CHECK(word(r.limit[0]) == 384 && word(r.limit[1]) == 384 && word(r.retry_block) == 192 * MB && word(r.retry_total) == 0x0DA02000);
    unsigned changed = 0;
    for (size_t i = 0; i < before.size(); ++i)
        if (mem[i] != before[i]) ++changed, before[i] = mem[i];
    CHECK(changed == 4);   // (one byte of each number)
    CHECK(look().found() == false);   // (the sizes no longer agree three times over: never changed twice)
    CHECK(!enlarge(r) && !memcmp(mem, before.data(), before.size()));
    // Another tool's numbers stay: the same limit as ours (LimitBreak's), a larger one, two that differ.
    for (const auto &[a, b] : { std::pair<uint32_t, uint32_t>{ 384, 384 }, { 512, 512 }, { 256, 384 }, { 128, 128 } }) {
        make(at, take, lay, bounds), put(at + 28, a), put(at + 37, b);
        before.assign(mem, mem + 0x4000);
        r = look();
        CHECK(r.found() && !enlarge(r) && !memcmp(mem, before.data(), before.size()));
    }
    // A build that is not laid out so is left alone: two such routines, two ways to take memory, sizes that do not agree,
    // bounds outside the game, another laying out.
    make(at, take, lay, bounds), make(at + 0x200, take, lay, bounds);
    CHECK(!look().found());
    memset(mem, 0, 0x4000), make(at, take, lay, bounds), put(at + 91, jump_to(at + 90, take + 16));
    CHECK(!look().found());
    for (int n : { 5, 60, 81, 21, 54, 86 }) {
        make(at, take, lay, bounds), put(at + n, 0x05000000);
        CHECK(!look().found());
    }
    make(at, take, lay, image + 0x4000);
    CHECK(!look().found());
    make(at, take, lay, bounds), put(lay + 9, uint32_t(bounds + 8));
    CHECK(!look().found());
    make(at, take, lay, bounds), mem[lay - image] = 0x90;
    CHECK(!look().found());
    for (int i = 1; i < argc; ++i) {   // the game's own
        std::ifstream f(argv[i], std::ios::binary);
        CHECK(bool(f));
        std::vector<char> raw((std::istreambuf_iterator<char>(f)), {});
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(raw.data() + reinterpret_cast<const IMAGE_DOS_HEADER *>(raw.data())->e_lfanew);
        auto game = static_cast<uint8_t *>(VirtualAlloc(reinterpret_cast<void *>(nt->OptionalHeader.ImageBase), nt->OptionalHeader.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        CHECK(game);
        memcpy(game, raw.data(), nt->OptionalHeader.SizeOfHeaders);
        auto sec = IMAGE_FIRST_SECTION(nt);
        for (unsigned n = 0; n < nt->FileHeader.NumberOfSections; ++n)
            if (sec[n].SizeOfRawData) memcpy(game + sec[n].VirtualAddress, raw.data() + sec[n].PointerToRawData, sec[n].SizeOfRawData);
        uintptr_t start = 0;
        size_t size = 0;
        CHECK(xi12::game::text_section(HMODULE(game), start, size));
        const Routine own = find(start, size, uintptr_t(game), nt->OptionalHeader.SizeOfImage);
        CHECK(own.found() && word(own.limit[0]) == 256 && enlarge(own));
        CHECK(word(own.limit[0]) == 384 && word(own.limit[1]) == 384 && word(own.retry_block) == 192 * MB && word(own.retry_total) == 0x0DA02000);
        VirtualFree(game, 0, MEM_RELEASE);
        // The game started again from the PlayOnline viewer: its DLL loaded anew in the same process, at another address and
        // then at the same one. What is remembered is always in the copy that is loaded now.
        const GameCopy copy(raw);
        void *taken = nullptr;
        for (int run = 0; run < 3; ++run) {
            const HMODULE m = copy.load();
            CHECK(m);
            xi12::texture_memory::start();
            const uintptr_t base = uintptr_t(m), had = g_bounds;
            CHECK(g_bounds > base && g_bounds < base + nt->OptionalHeader.SizeOfImage && g_limit > base && g_left == word(g_limit) && !megabytes());
            // Its numbers changed in each copy (this program has 4 GB to work with, as the game has), and only once.
            CHECK(!strcmp(state(), "on") && word(g_limit) == 384);
            CHECK(xi12::game::text_section(m, start, size));
            const uintptr_t backward = g_fits[1].target - 0x44;
            CHECK(g_fits[0].installed && g_fits[1].installed && g_fits[1].target > start && g_fits[1].target < start + size);
            // The same run with the game's search as it was, for the difference: put back, then changed again.
            const long whole = g_exact;
            CHECK(xi12::game::remove(g_fits[0]) && xi12::game::remove(g_fits[1]));
            if (run_pool(backward, false, checks)) return 1;
            CHECK(g_exact == whole && reuse_exact(start, size) && !reuse_exact(start, size));
            // Same searches installed, another pool. Exact fits must still be refused.
            if (run_pool(backward, false, checks)) return 1;
            CHECK(g_exact == whole);
            if (run_pool(backward, true, checks)) return 1;
            CHECK(g_exact > whole);
            const std::vector<uint8_t> code(reinterpret_cast<const uint8_t *>(start), reinterpret_cast<const uint8_t *>(start) + size);
            xi12::texture_memory::start();
            CHECK(g_bounds == had && !strcmp(state(), "on") && !memcmp(reinterpret_cast<const void *>(start), code.data(), size));
            FreeLibrary(m);
            CHECK(!GetModuleHandleW(L"FFXiMain.dll"));
            CHECK(g_bounds == had && !megabytes());   // (asked by a device that outlives the game: nothing of the copy that is gone is read)
            if (!run) CHECK((taken = VirtualAlloc(m, 0x10000, MEM_RESERVE, PAGE_NOACCESS)) != nullptr);   // (its place taken: the next goes elsewhere)
        }
        VirtualFree(taken, 0, MEM_RELEASE);
    }
    printf("texture memory: %u checks passed (%d of the game's builds)\n", checks, argc - 1);
    return 0;
}
