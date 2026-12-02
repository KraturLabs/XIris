#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace xi12::native::crash_record {
// Always on, once per process: when the game is about to crash (an exception nothing handled), one line in xiris.log
// names the fault, where it happened and on which thread (the one that installed it is taken for the game's; any other is
// named by where it started). Nothing of it runs before that.
void install();
// The line's text: the fault, its place as file+offset, and the return addresses a scan finds from `stack` up to
// `stack_end` (nearest first). Offline-testable; the crash handler passes the crashing thread's stack.
void describe(const EXCEPTION_RECORD &record, uintptr_t stack, uintptr_t stack_end, char *out, size_t size);
}
