// Live reload of the material data, for developers: what each surface is made of, changed and seen in the running program.
// Never in a player's build: this file is compiled only with the CMake option XI12_SHADER_RELOAD (the same build and the
// same switch as the live shaders, shader_reload.cpp), which is off by default.
//
// To turn it on
//   1. scripts\Build.ps1 -ShaderReload   makes build\renderer-reload\RelWithDebInfo\d3d8.dll. The test build has it too.
//   2. Before the program starts, make the folder xiris\materials-live beside that d3d8.dll; or keep it anywhere and name it
//      in xiris.ini: native.material_reload = D:\my\folder. Without the folder nothing happens.
// In the folder (each may be missing: the build's own is used then, and again when the file is taken away)
//   material-labels.bin   one material for each texture ("XMLB"), in place of the one in xiris\ or beside d3d8.dll
//   material_grids.inc    the materials area by area, in place of the compiled-in table: the very file the build compiles
//                         (src/native), so whatever writes that one writes this one. It is the whole table, not additions.
//   drawn.txt             written by XIris: every surface of the zone with its texture's keys, its label and its grid
// The one command (it starts the folder from the build's own tables, changes them and says what it did; under a second)
//   python -I scripts\material-tables.py FOLDER en_bea1:2 sand            the texture on that model's surface 2, as a whole
//   python -I scripts\material-tables.py FOLDER en_bea1:2 A1-D8=stone     ... a part of it: its left half
// Or edit material_grids.inc by hand, or let any other tool write the two files.
// The files are looked at ten times a second and taken once they have been still for one look.
//   - Also watched where they lie: the labels in xiris\ or beside d3d8.dll, and the material pack in use
//     (native.material_pack): index.bin, pack.ini, xiris-finishes.bin, xiris-names.bin, xiris-grids.bin and every map asked for.
//   - One that is broken: the reason is in xiris.log ("native: material reload:"), and on the screen where the settings panel
//     runs; the last good data stays in use. A map that was never whole leaves its texture without maps, as ever.
// Covered: our scenery and characters, by raster and by path tracing. The helper holds none of this data: it reads each
// pixel's material from the picture the renderer hands it, so it follows by itself (its grain remover within some frames).
// Not covered: another folder named in native.material_pack (that takes a start), the textures themselves (the game's), the
// roughness each material has (material_maps.cpp), and material-labels-NextHD.bin (copy it over material-labels.bin).
#include "material_reload.hpp"
#include "xi.hpp"
#include <algorithm>
#include <cstring>

namespace xi12::native
{
	namespace
	{
		constexpr const wchar_t *kPackFiles[] = {L"index.bin", L"pack.ini", L"xiris-finishes.bin", L"xiris-names.bin", L"xiris-grids.bin"};

		uint64_t mix(uint64_t h, uint64_t v) { return (h ^ v) * 0x100000001B3ull; }
	}

	uint64_t file_stamp(const std::wstring &path)
	{
		WIN32_FILE_ATTRIBUTE_DATA d;
		if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			return 0;
		return mix(mix(mix(0xCBF29CE484222325ull, d.ftLastWriteTime.dwLowDateTime), d.ftLastWriteTime.dwHighDateTime), d.nFileSizeLow) | 1;
	}

	bool read_material_grids(const std::vector<uint8_t> &text, std::vector<MaterialGrid> &out, std::string &why)
	{
		out.clear();
		const char *p = reinterpret_cast<const char *>(text.data()), *const end = p + text.size();
		unsigned line = 1;
		const auto wrong = [&](const char *what) {
			why = "line " + std::to_string(line) + ": " + what;
			out.clear();
			return false;
		};
		const auto space = [&] {   // (and comments)
			for (; p < end; ++p)
				if (*p == '/' && p + 1 < end && p[1] == '/')
				{
					while (p < end && *p != '\n')
						++p;
					--p;   // (the line's end is counted below)
				}
				else if (*p == '\n')
					++line;
				else if (*p != ' ' && *p != '\t' && *p != '\r')
					break;
		};
		const auto next = [&](const char *word) {
			space();
			const size_t n = strlen(word);
			if (size_t(end - p) < n || memcmp(p, word, n))
				return false;
			p += n;
			return true;
		};
		if (text.size() > 3 && !memcmp(p, "\xEF\xBB\xBF", 3))
			p += 3;
		out.reserve(text.size() / 1150);   // (an entry as the tools write it)
		for (space(); p < end; space())
		{
			if (!next("{") || !next("0x"))
				return wrong("an entry starts with {0x and the picture's key");
			MaterialGrid g{};
			unsigned digits = 0;
			for (; p < end && isxdigit(static_cast<unsigned char>(*p)); ++p, ++digits)
				g.content_key = g.content_key << 4 | unsigned(*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10);
			if (!digits || digits > 16 || !next("ull") || !next(","))
				return wrong("a key is up to 16 hexadecimal digits, then ull and a comma");
			size_t n = 0;
			while (next("\""))
			{
				for (; p < end && *p != '"' && *p != '\n'; ++p)
				{
					if (*p < '0' || *p >= '0' + int(kMaterialKinds))
						return wrong("a cell is a material from 0 to 9, or : ; < for 10 to 12");
					if (n == 1024)
						return wrong("an entry with more than 32 x 32 cells");
					g.cells[n++] = *p;
				}
				if (p >= end || *p != '"')
					return wrong("a row without its closing quote");
				++p;
			}
			if (n != 1024)
				return wrong("an entry with fewer than 32 x 32 cells");
			if (!next("}"))
				return wrong("an entry ends with }");
			next(",");
			if (!out.empty() && g.content_key <= out.back().content_key)
				return wrong("the keys are not in order, or one is there twice");
			g.metal = memchr(g.cells, '3', 1024) != nullptr;
			out.push_back(g);
		}
		if (out.empty())
			return wrong("no entries");
		if (out.size() > kMaterialGridsMost)
			return wrong("more entries than one picture on the graphics card holds");
		return true;
	}

	bool read_material_pack(const std::wstring &dir, MaterialPackTables &out, std::string &why, bool &busy)
	{
		out = {};
		std::vector<uint8_t> file;
		busy = false;
		if (!material_read_file(dir + L"\\index.bin", file, &busy) || !out.index.read(file))
		{
			why = "index.bin is missing, unreadable or broken";
			return false;
		}
		// Each of the others may be missing. One that is there and cannot be read is refused, with the index beside it.
		const auto table = [&](const wchar_t *name, const char *magic, MaterialIndex &to) {
			if (!file_stamp(dir + L"\\" + name))
				return true;
			if (!material_read_file(dir + L"\\" + name, file, &busy))
				return false;
			return to.read(file, magic) || (file.size() == 8 && !memcmp(file.data(), magic, 4) && !memcmp(file.data() + 4, "\0\0\0\0", 4));   // (none in it: Texture Foundry's usual xiris-finishes.bin)
		};
		if (!table(L"xiris-finishes.bin", "XMFI", out.finishes)) { why = "xiris-finishes.bin is broken"; return false; }
		if (!table(L"xiris-names.bin", "XMNM", out.names)) { why = "xiris-names.bin is broken"; return false; }
		if (!table(L"xiris-grids.bin", "XMGR", out.grids)) { why = "xiris-grids.bin is broken"; return false; }
		if (material_read_file(dir + L"\\pack.ini", file, &busy))
			out.roughness = material_pack_roughness(file);
		else if (busy) { why = "pack.ini cannot be read"; return false; }
		return true;
	}

	void MaterialReload::start(const std::wstring &dll, const std::wstring &folder, const std::wstring &pack)
	{
		*this = {};
		dll_ = dll, folder_ = folder, pack_ = pack;
		const DWORD a = GetFileAttributesW(folder.c_str());
		on_ = a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
		if (!on_)
			return;
		// What the ordinary start reads is in use already, as of now; the folder's own files are taken at the first looks.
		std::wstring from;
		labels_.seen = labels_.used = label_stamp(from);
		if (from.compare(0, folder_.size(), folder_) == 0)
			labels_.used = 0;
		grids_.seen = file_stamp(folder_ + L"\\material_grids.inc");
		tables_.seen = tables_.used = pack_stamp();
		log("native: material reload on: material-labels.bin and material_grids.inc in the live folder replace the build's own; the material pack is watched");
	}

	// The labels' file in use: the folder's, then as the ordinary start looks for it (material_maps.cpp's read_labels).
	uint64_t MaterialReload::label_stamp(std::wstring &from) const
	{
		uint64_t place = 0;
		for (const std::wstring &at : {folder_, dll_ + L"\\xiris", dll_})
		{
			++place;
			from = at + L"\\material-labels.bin";
			if (const uint64_t s = file_stamp(from))
				return mix(s, place) | 1;
		}
		from.clear();
		return 0;
	}

	uint64_t MaterialReload::pack_stamp() const
	{
		uint64_t h = 0xCBF29CE484222325ull, any = 0;
		for (const wchar_t *name : kPackFiles)
		{
			const uint64_t s = file_stamp(pack_ + L"\\" + name);
			h = mix(h, s);
			any |= s;
		}
		return any ? h | 1 : 0;
	}

	void MaterialReload::say(std::string &wrong, const char *file, const std::string &why)
	{
		wrong = std::string(file) + ": " + why;
		log("native: material reload: %s is not taken, what was in use stays: %s", file, why.c_str());
	}

	bool MaterialReload::poll(Fresh &out)
	{
		if (!on_)
			return false;
		const uint64_t now = GetTickCount64();
		if (looked_ && now - looked_ < 100)
			return false;
		looked_ = now;
		std::vector<uint8_t> file;
		bool again = false;
		// (No memory left in the 32-bit game: said as any other fault, and tried at the file's next change.)
		std::wstring from;
		if (const uint64_t stamp = label_stamp(from); labels_.look(stamp))
		{
			if (!stamp)
				labels_.used = 0, say(wrong_labels_, "material-labels.bin", "there is none left");
			else if (material_read_file(from, file, &again) || !again)   // (another program still has it: the next look)
			{
				labels_.used = stamp;
				try { out.labels = out.label_table.read(file, "XMLB"); }
				catch (const std::bad_alloc &) { out.labels = false; }
				if (out.labels) wrong_labels_.clear();
				else say(wrong_labels_, "material-labels.bin", "it is no whole table of labels");
			}
		}
		if (const uint64_t stamp = file_stamp(folder_ + L"\\material_grids.inc"); grids_.look(stamp))
		{
			std::string why = "it cannot be read";
			file.clear();
			if (!stamp)
			{
				grids_.used = 0;
				wrong_grids_.clear();
				if (own_grids_) out.grids = true, own_grids_ = false;   // (the compiled-in table again)
			}
			else if (material_read_file(folder_ + L"\\material_grids.inc", file, &again) || !again)
			{
				grids_.used = stamp;
				try { out.grids = !file.empty() && read_material_grids(file, out.grid_table, why); }
				catch (const std::bad_alloc &) { out.grids = false; why = "no memory left for it"; }
				if (out.grids) wrong_grids_.clear(), own_grids_ = true;
				else say(wrong_grids_, "material_grids.inc", why);
			}
		}
		if (const uint64_t stamp = pack_stamp(); tables_.look(stamp))
		{
			tables_.used = stamp;
			std::string why;
			bool busy = false;
			try { out.pack = read_material_pack(pack_, out.pack_tables, why, busy); }
			catch (const std::bad_alloc &) { out.pack = false; why = "no memory left for it"; }
			if (out.pack) wrong_pack_.clear();
			else if (busy) tables_.used = 0;   // (the next look)
			else say(wrong_pack_, "the material pack", why);
		}
		return out.any();
	}

	void MaterialReload::map(const std::string &file, const char *why)
	{
		if (on_ && why)
			say(wrong_maps_[file], file.c_str(), why);
		else
			wrong_maps_.erase(file);
	}

	std::string MaterialReload::notice() const
	{
		for (const std::string *s : {&wrong_labels_, &wrong_grids_, &wrong_pack_})
			if (!s->empty())
				return *s;
		return wrong_maps_.empty() ? std::string() : wrong_maps_.begin()->second;
	}

	MaterialReload &material_reload()
	{
		static MaterialReload one;
		return one;
	}
}
