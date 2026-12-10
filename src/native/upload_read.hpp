#pragma once
// Reading back what lies in upload memory (a dynamic buffer's slice): the processor maps it write-combined, so a plain
// read is uncached and goes out to memory on its own. Spell light's reads of effect corners there were most of its time
// (issue 116's profile, ten Fire IV). A streaming load (SSE4.1) takes the whole 64-byte line once and serves the reads
// that follow in it. Each 16-byte load is aligned and holds at least one byte asked for, so it stays within the
// buffer's own page.
#include <cstdint>
#include <cstring>
#include <intrin.h>
#include <smmintrin.h>

namespace xi12::native {

inline bool streaming_loads() {
    static const bool has = [] { int r[4]{}; __cpuid(r, 1); return (r[2] & (1 << 19)) != 0; }();   // (SSE4.1)
    return has;
}

// `size` bytes (at most 16) from `from` in upload memory into `out`; a plain copy without SSE4.1.
inline void upload_read(const uint8_t *from, void *out, unsigned size) {
    if (!streaming_loads()) { std::memcpy(out, from, size); return; }
    alignas(16) uint8_t chunk[32];
    const unsigned skew = unsigned(uintptr_t(from) & 15);
    auto *a = reinterpret_cast<__m128i *>(uintptr_t(from) - skew);
    _mm_store_si128(reinterpret_cast<__m128i *>(chunk), _mm_stream_load_si128(a));
    if (skew + size > 16) _mm_store_si128(reinterpret_cast<__m128i *>(chunk + 16), _mm_stream_load_si128(a + 1));
    std::memcpy(out, chunk + skew, size);
}

} // namespace xi12::native
