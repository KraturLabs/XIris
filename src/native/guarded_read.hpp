// The game's memory read without first asking Windows whether it can be read: VirtualQuery takes 30 to 40 us a call in
// the game's process, too slow for what runs every frame. The read is tried, and a fault means "cannot be read".
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <excpt.h>

namespace xi12::native {
// Copies the `n` bytes at `from`; false where any of them cannot be read (`to` may then be partly written).
// No C++ objects in here: a function with __try cannot hold any that need unwinding.
inline bool read_guarded(uintptr_t from, void *to, size_t n) noexcept {
    if (from <= 0x10000) return false;   // never mapped: a null pointer is not worth a fault every frame
    __try { std::memcpy(to, reinterpret_cast<const void *>(from), n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}
