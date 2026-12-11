// XIris: FFXiMain.dll patching helpers.

#include "game.hpp"
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace xi12::game
{
	bool text_section(HMODULE mod, uintptr_t &start, size_t &size)
	{
		const auto base = reinterpret_cast<uintptr_t>(mod);
		const auto dos = reinterpret_cast<IMAGE_DOS_HEADER *>(base);
		const auto nt = reinterpret_cast<IMAGE_NT_HEADERS32 *>(base + dos->e_lfanew);
		auto sec = IMAGE_FIRST_SECTION(nt);
		for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++)
			if (memcmp(sec->Name, ".text", 5) == 0)
			{
				start = base + sec->VirtualAddress;
				size = sec->Misc.VirtualSize;
				return true;
			}
		return false;
	}

	bool ffximain_text(uintptr_t &start, size_t &size)
	{
		const HMODULE mod = GetModuleHandleA("FFXiMain.dll");
		return mod && text_section(mod, start, size);
	}

	static std::vector<int> parse(const char *s)
	{
		std::vector<int> out;
		std::istringstream is(s);
		std::string tok;
		while (is >> tok)
			out.push_back(tok == "??" ? -1 : static_cast<int>(std::stoul(tok, nullptr, 16)));
		return out;
	}

	uintptr_t find_unique(uintptr_t start, size_t size, const char *pattern)
	{
		const auto pat = parse(pattern);
		uintptr_t hit = 0;
		int hits = 0;
		const auto p = reinterpret_cast<const uint8_t *>(start);
		for (size_t i = 0; i + pat.size() <= size; i++)
		{
			size_t j = 0;
			for (; j < pat.size(); j++)
				if (pat[j] >= 0 && p[i + j] != static_cast<uint8_t>(pat[j]))
					break;
			if (j == pat.size())
			{
				hit = start + i;
				if (++hits > 1)
					return 0;
			}
		}
		return hits == 1 ? hit : 0;
	}

	bool is_jump_to(uintptr_t at, const void *dest)
	{
		const auto t = reinterpret_cast<const uint8_t *>(at);
		return t[0] == 0xE9 && at + 5 + *reinterpret_cast<const int32_t *>(t + 1) == reinterpret_cast<uintptr_t>(dest);
	}

	bool write_code(uintptr_t addr, const void *bytes, size_t len)
	{
		auto t = reinterpret_cast<uint8_t *>(addr);
		DWORD old;
		if (!VirtualProtect(t, len, PAGE_EXECUTE_READWRITE, &old))
			return false;
		for (size_t i = 0; i < len; i++)
		{
			const uint8_t b = static_cast<const uint8_t *>(bytes)[i];
			if (t[i] != b)
				t[i] = b;
		}
		VirtualProtect(t, len, old, &old);
		FlushInstructionCache(GetCurrentProcess(), t, len);
		return true;
	}

	bool install(Detour &d, uintptr_t target, void *hook)
	{
		if (d.installed)
			return true;
		auto tramp = static_cast<uint8_t *>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
		if (!tramp)
			return false;
		memcpy(tramp, reinterpret_cast<const void *>(target), 5);
		tramp[5] = 0xE9;
		*reinterpret_cast<int32_t *>(tramp + 6) = static_cast<int32_t>((target + 5) - (reinterpret_cast<uintptr_t>(tramp) + 10));
		FlushInstructionCache(GetCurrentProcess(), tramp, 32);
		memcpy(d.saved, reinterpret_cast<const void *>(target), 5);
		uint8_t patch[5] = { 0xE9 };
		*reinterpret_cast<int32_t *>(patch + 1) = static_cast<int32_t>(reinterpret_cast<uintptr_t>(hook) - (target + 5));
		if (!write_code(target, patch, 5))
		{
			VirtualFree(tramp, 0, MEM_RELEASE);   // (nothing was written: no one can be inside it)
			return false;
		}
		d.target = target;
		d.trampoline = tramp;
		d.hook = hook;
		d.installed = true;
		return true;
	}

	bool remove(Detour &d)
	{
		if (!d.installed)
			return true;
		if (!is_jump_to(d.target, d.hook) || !write_code(d.target, d.saved, 5))
			return false;
		d.installed = false;   // the trampoline is leaked on purpose: another thread could still be inside it
		return true;
	}
}
