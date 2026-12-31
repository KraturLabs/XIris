// XIris: more room for the game's textures and models (texture_memory.hpp).

#include "texture_memory.hpp"
#include "game.hpp"
#include "../native/guarded_read.hpp"

namespace xi12
{
	int cfg_int(const char *key, int def);
	void log(const char *fmt, ...);
}

namespace xi12::texture_memory
{
	constexpr uint32_t MB = 1u << 20;
	using native::word;
	static uintptr_t branch(uintptr_t call) { return call + 5 + word(call + 1); }

	// From the PC's memory just asked for (GlobalMemoryStatus) to the block handed to the routine that lays it out. Its
	// sizes and addresses are read from it, so none of them has to stay as it is for a game update to be taken.
	static const char kRoutine[] =
		"8B 44 24 10 B9 ?? ?? ?? ?? C1 E8 14 3D 80 00 00 00 89 46 04 BF ?? ?? ?? ?? 7E 25 "   // MB of memory; up to 128: the smallest
		"3D ?? ?? ?? ?? 7E 07 C7 46 04 ?? ?? ?? ?? "                                            // 27: the limit, compared and set
		"8B 46 04 2D 80 00 00 00 C1 E0 14 8D B8 ?? ?? ?? ?? 8D 88 ?? ?? ?? ?? "                 // 41: the block and the total from it
		"51 E8 ?? ?? ?? ?? 83 C4 04 89 46 0C 85 C0 75 15 "                                      // 64: the first try
		"68 ?? ?? ?? ?? BF ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 04 89 46 0C "                       // 80: the second: total, block
		"8B 46 0C 85 C0 75 08 5F 32 C0 5E 83 C4 20 C3 "                                         // 101: neither: the start fails
		"83 C0 0F 53 24 F0 55 89 46 08 8D 34 38 83 C7 80 57 50 "                                // 116: the block's start and size
		"8D 9E ?? ?? ?? ?? 8D AB ?? ?? ?? ?? E8";                                               // 134: and laid out

	Routine find(uintptr_t text, size_t text_size, uintptr_t image, size_t image_size)
	{
		const uintptr_t at = game::find_unique(text, text_size, kRoutine);
		const auto inside = [&](uintptr_t p) { return p >= text && p < text + text_size && text + text_size - p >= 32; };
		if (!at || !inside(at + 146) || branch(at + 65) != branch(at + 90))
			return {};
		// The smallest block and total, three times over: at the top, in the sum and in the second try.
		const uint32_t block = word(at + 21), total = word(at + 5);
		if (word(at + 54) != block || word(at + 86) != block || word(at + 60) != total || word(at + 81) != total || total <= block)
			return {};
		// The laying out is told where to keep the block's end and start: push end, push start.
		const uintptr_t lay = branch(at + 146);
		if (!inside(lay) || !game::find_unique(lay, 19, "8B 44 24 08 8B 4C 24 04 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 50"))
			return {};
		const uintptr_t bounds = word(lay + 14);
		if (word(lay + 9) != bounds + 4 || bounds < image || bounds - image > image_size - 8)
			return {};
		return { { at + 28, at + 37 }, at + 86, at + 81, bounds };
	}

	bool enlarge(const Routine &r)
	{
		const uint32_t limit = word(r.limit[0]), smallest = word(r.retry_block), rest = word(r.retry_total) - smallest;
		constexpr uint32_t wanted = kWantedMB + 64;
		// (the block: the limit less 128 MB, and the smallest block, 64 MB, on top)
		if (smallest != 64 * MB || word(r.limit[1]) != limit || limit <= 128 || limit >= wanted)
			return false;
		const uint32_t block = (limit - 64) * MB, total = block + rest;
		// (in this order a write that fails halfway leaves no block larger than the memory asked for it)
		return game::write_code(r.retry_total, &total, 4) && game::write_code(r.retry_block, &block, 4) &&
			game::write_code(r.limit[1], &wanted, 4) && game::write_code(r.limit[0], &wanted, 4);
	}

	static const char *g_state = "unavailable";
	static uintptr_t g_bounds = 0, g_limit = 0;   // in the copy of the game last looked at (0: none yet) ...
	static uint32_t g_left = 0;                   // ... and the limit it was left with

	// The game takes a free piece only when it is 32 bytes larger than what is asked for (room for the header of the piece
	// left over), so what one texture leaves is never given to another of the same size: smaller ones go in and break it
	// up, until no piece is large enough for a big one and the game crashes with tens of MB free (KraturLabs/XIris#394).
	// Both of its searches (from the start, from the end) already know how to hand out a whole piece, and only their
	// comparison keeps them from it. An exact fit now passes. 16 bytes over still does not: a header would not fit there.
	static const char *const kFits[2] = {
		"8B CE E8 ?? ?? ?? ?? 8D 4F 20 3B C1 7D 0D 8B 76 10 3B F3 75 E4",   // size of the piece; lea ecx, [edi+20h]; cmp eax, ecx; jge
		"8B CE E8 ?? ?? ?? ?? 8D 4F 20 3B C1 7C E1 8B 4E 08",               // ... jl
	};
	constexpr unsigned kFitsAt = 7, kFitsBytes = 5;
	static game::Detour g_fits[2];
	static void *g_fits_game[2], *g_fits_after[2];   // the game's comparison, and what follows it
	static volatile long g_exact = 0;                // pieces handed out whole (the game's thread, and one at login)

	// Both searches serve several pools. ESI is the candidate header. Only check its
	// address on equality, using ECX which the original comparison overwrites.
	static __declspec(naked) void fits_forward()
	{
		__asm {
			cmp eax, edi
			jne original
			mov ecx, g_bounds
			cmp esi, [ecx]
			jb original
			cmp esi, [ecx + 4]
			jb whole
		original:
			jmp dword ptr [g_fits_game]
		whole:
			lock inc dword ptr [g_exact]
			cmp eax, eax
			jmp dword ptr [g_fits_after]
		}
	}
	static __declspec(naked) void fits_backward()
	{
		__asm {
			cmp eax, edi
			jne original
			mov ecx, g_bounds
			cmp esi, [ecx]
			jb original
			cmp esi, [ecx + 4]
			jb whole
		original:
			jmp dword ptr [g_fits_game + 4]
		whole:
			lock inc dword ptr [g_exact]
			cmp eax, eax
			jmp dword ptr [g_fits_after + 4]
		}
	}

	static bool reuse_exact(uintptr_t text, size_t size)
	{
		uintptr_t at[2];
		for (int i = 0; i < 2; ++i)
			if (!(at[i] = game::find_unique(text, size, kFits[i])))
				return false;
		void *const hooks[2] = { reinterpret_cast<void *>(&fits_forward), reinterpret_cast<void *>(&fits_backward) };
		for (int i = 0; i < 2; ++i)
		{
			// (a new copy of the game: what was changed went with the old one)
			game::Detour d;
			g_fits_after[i] = reinterpret_cast<void *>(at[i] + kFitsAt + kFitsBytes);
			// The game runs none of this yet: the way back is known before its first search.
			if (!game::install(d, at[i] + kFitsAt, hooks[i], kFitsBytes))
			{
				if (i) game::remove(g_fits[0]);
				return false;
			}
			g_fits_game[i] = d.trampoline;
			g_fits[i] = d;
		}
		return true;
	}

	// Follow the same free list backwards as the game's image allocator. A busy pool
	// can change while we read it. Discard broken links instead of reporting partial totals.
	bool describe_pool(char *out, size_t size)
	{
		uint32_t bounds[2];
		if (!native::read_guarded(g_bounds, bounds, sizeof bounds))
			return false;
		const auto head = bounds[0], end = bounds[1];
		struct Header { uint32_t type, used, next, prev, next_free, prev_free; } h;
		if (!head || end <= head || !native::read_guarded(end, &h, sizeof h) || h.next || !h.used)
			return false;

		uint32_t free = 0, largest = 0, count = 0;
		for (auto after = end; h.prev_free; )
		{
			const auto at = h.prev_free;
			if (at < head || at >= after || (at & 15) || !native::read_guarded(at, &h, sizeof h))
				return false;
			if (h.used) // The first block anchors the list even when occupied.
			{
				if (at != head) return false;
				break;
			}
			if (h.next_free != after || h.next > after || h.next - at < 32 || h.next <= at)
				return false;
			const auto bytes = h.next - at - 32; // exclude the block header
			free += bytes;
			if (bytes > largest) largest = bytes;
			++count;
			after = at;
		}
		snprintf(out, size, "%u MB capacity, %u bytes occupied (including headers), %u bytes free in %u blocks, largest free payload %u bytes, %ld exact fits reused",
			(end - head + MB / 2) / MB, end - head - free, free, count, largest, g_exact);
		return true;
	}

	unsigned megabytes()
	{
		uint32_t bounds[2]{};   // (not readable: that copy of the game has ended, as when it was left for the PlayOnline viewer)
		if (!g_bounds || !native::read_guarded(g_bounds, bounds, sizeof bounds) || !bounds[0])
			return 0;
		return (bounds[1] - bounds[0] + MB / 2) / MB;   // (the end it keeps is 144 bytes short)
	}
	const char *state() { return g_state; }

	void start()
	{
		const HMODULE module = GetModuleHandleW(L"FFXiMain.dll");
		uintptr_t text = 0;
		size_t size = 0;
		// Once for each copy of the game: one started again from the PlayOnline viewer is loaded anew in the same process.
		uint32_t limit = 0;
		if (g_bounds && native::read_guarded(g_limit, &limit, sizeof limit) && limit == g_left)
			return;
		g_bounds = 0;
		g_state = "unavailable";
		if (!module || !game::text_section(module, text, size))   // (a loader's own call before the game is loaded: not yet)
			return;
		const auto image = reinterpret_cast<uintptr_t>(module);
		const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(image + reinterpret_cast<const IMAGE_DOS_HEADER *>(image)->e_lfanew);
		const Routine r = find(text, size, image, nt->OptionalHeader.SizeOfImage);
		if (!r.found())
		{
			log("texture memory: the game's routine was not found in this game build: the game's own size");
			return;
		}
		g_bounds = r.bounds;
		g_limit = r.limit[0];
		g_left = word(g_limit);
		MEMORYSTATUSEX m{ sizeof m };
		if (!GlobalMemoryStatusEx(&m) || m.ullTotalVirtual < (3ull << 30))
		{
			g_state = "small";
			log("texture memory: the game has only %llu MB to work with: the game's own size", m.ullTotalVirtual >> 20);
			return;
		}
		if (!cfg_int("native.texture_memory", 1))
		{
			g_state = "off";
			log("texture memory: off in xiris.ini (native.texture_memory = 0): the game's own size");
			return;
		}
		if (word(r.bounds))
		{
			log("texture memory: the game made its block before XIris started: %u MB", megabytes());
			return;
		}
		// Room for it in one piece now, or the game's numbers stay: its own tries are then 192 MB and 64 MB, as ever.
		const uint32_t own = word(r.limit[0]), total = kWantedMB * MB + word(r.retry_total) - word(r.retry_block);
		void *room = VirtualAlloc(nullptr, total, MEM_RESERVE, PAGE_NOACCESS);
		if (room)
			VirtualFree(room, 0, MEM_RELEASE);
		g_state = "on";
		if (!room)
			log("texture memory: no free piece of %u MB: the game's own size", total / MB);
		else if (enlarge(r))
		{
			log("texture memory: the game asks for %u MB, and for its own %u MB if it cannot have them", kWantedMB, own - 64);
			g_exact = 0;
			log("texture memory: free pieces that fit exactly are %s", reuse_exact(text, size) ? "used again only in the texture and model pool" : "left as the game has them (its search was not found)");
		}
		else
		{
			g_state = "other";
			log("texture memory: the game's numbers are not its own (a limit of %u): another tool's size stays", own);
		}
		g_left = word(g_limit);
	}
}
