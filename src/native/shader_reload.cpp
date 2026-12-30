// Live shader reload, for developers: the renderer's shaders edited and seen in the running program. Never in a player's
// build: this file is compiled only with the CMake option XI12_SHADER_RELOAD, which is off by default.
//
// To turn it on
//   1. scripts\Build.ps1 -ShaderReload   makes build\renderer-reload\RelWithDebInfo\d3d8.dll (build\renderer, which releases
//      are made from, never has it). The test build (scripts\Build.ps1 -Tests) has it too.
//   2. Make the folder xiris\shaders beside that d3d8.dll before the program starts. Without the folder nothing happens.
// To use it
//   - Every shader's own text is written to xiris\shaders\builtin\<name>.hlsl when the renderer first asks for it.
//   - Copy one up into xiris\shaders and edit it there. It is looked at ten times a second and taken once it has been still
//     for one look; every save after that shows a moment later. Delete it (or rename it) and the built-in one is back.
//   - A file that does not compile, or makes no pipeline: the reason is in xiris.log ("native: shader reload:"), and on the
//     screen where the settings panel runs; the last text that worked stays in use.
//   - What should stay is carried back into the source by hand: `builtin` holds the text as put together from its pieces.
// Covered
//   scenery            our scenery (scenery_renderer.cpp)          look_passes   the window, depth, outline passes (look_passes.cpp)
//   body_glow          glowing bodies (glow_pass.cpp)              screen_hdr    HDR output (screen_hdr.cpp)
//   look_motion, owned_actor_gpu_skin, distort_replay              the .hlsl files the build compiles with fxc
//   sky_, sunlit_, fixed_, program_ + vs_/ps_ + a number           what pipeline.cpp writes for the game's own draws: one file for
//                      each variant, the number its text's hash. An edit changes that variant alone; the number changes
//                      when pipeline.cpp's text does (the old file then does nothing, which the log says).
// Not covered: the headset's own passes (character_eye_visibility.cpp, eye_flares.inl, stereo.cpp), the inspection view
// (scene_debug_view.cpp), constants and root signatures (C++), and the helper's shaders: scripts\Build.ps1 -HelperOnly, then
// the new xiris-helper.exe swapped in.
// The shader cache (xiris\cache) is neither read nor written for a file from the folder.
#include "pipeline.hpp"
#include "xi.hpp"
#include <algorithm>

namespace xi12::native
{
	namespace
	{
		constexpr char kLookMotion[] =
#include "look_motion.hlsl.inc"
			;
		constexpr char kGpuSkin[] =
#include "owned_actor_gpu_skin.hlsl.inc"
			;
		constexpr char kDistortReplay[] =
#include "distort_replay.hlsl.inc"
			;
		constexpr struct { const char *file, *text; } kEmbedded[] = {
			{"look_motion", kLookMotion}, {"owned_actor_gpu_skin", kGpuSkin}, {"distort_replay", kDistortReplay}};

		std::wstring wide(const std::string &s) { return std::wstring(s.begin(), s.end()); }   // (our own names: plain letters)
		bool read_file(const std::wstring &path, std::string &out)
		{
			const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
			if (f == INVALID_HANDLE_VALUE)
				return false;
			out.resize(GetFileSize(f, nullptr));
			DWORD got = 0;
			const bool ok = !out.empty() && ReadFile(f, &out[0], static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size();
			CloseHandle(f);
			if (out.compare(0, 3, "\xEF\xBB\xBF") == 0)
				out.erase(0, 3);   // (the mark some editors put first: the compiler refuses it)
			return ok;
		}
	}

	// ---- the folder ------------------------------------------------------------------------------------------------------
	void ShaderReload::start()
	{
		*this = {};
		folder_ = dll_dir() + L"\\xiris\\shaders\\";
		const DWORD a = GetFileAttributesW(folder_.c_str());
		on_ = a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
		if (!on_)
			return;
		CreateDirectoryW((folder_ + L"builtin").c_str(), nullptr);
		log("native: shader reload on: files in xiris\\shaders replace the built-in ones in xiris\\shaders\\builtin");
		for (const auto &e : kEmbedded)
			asked(e.file, e.text);
		poll();   // (twice: a file is taken once it has been still for one look)
		looked_ = 0;
		poll();
		queue_.clear();   // (nothing is made yet)
	}

	void ShaderReload::again(const std::string &file)
	{
		if (std::find(queue_.begin(), queue_.end(), file) == queue_.end())
			queue_.push_back(file);
	}

	bool ShaderReload::next(std::string &file)
	{
		if (queue_.empty())
			return false;
		file = queue_.front();
		queue_.erase(queue_.begin());
		return true;
	}

	bool ShaderReload::poll()
	{
		if (!on_)
			return false;
		const uint64_t now = GetTickCount64();
		if (looked_ && now - looked_ < 100)
			return !queue_.empty();
		looked_ = now;
		std::map<std::string, uint64_t> there;
		WIN32_FIND_DATAW d;
		const HANDLE find = FindFirstFileW((folder_ + L"*.hlsl").c_str(), &d);
		if (find != INVALID_HANDLE_VALUE)
		{
			do
			{
				std::string name;
				for (const wchar_t *c = d.cFileName; *c; ++c)
					name += *c < 128 ? static_cast<char>(tolower(*c)) : '?';
				if (name.size() <= 5 || name.compare(name.size() - 5, 5, ".hlsl") != 0)
					continue;   // (Windows' own matching takes .hlsl~ and the like too)
				const uint64_t stamp[3] = {d.ftLastWriteTime.dwLowDateTime, d.ftLastWriteTime.dwHighDateTime, d.nFileSizeLow};
				there[name.substr(0, name.size() - 5)] = fnv1a(stamp, sizeof stamp) | 1;
			} while (FindNextFileW(find, &d));
			FindClose(find);
		}
		for (auto &[name, f] : files_)
			if (f.used && !there.count(name))
			{
				log("native: shader reload: %s.hlsl is gone: the built-in one again", name.c_str());
				f.versions.clear();
				f.wrong.clear();
				f.seen = f.used = 0;
				again(name);
			}
		for (const auto &[name, stamp] : there)
		{
			File &f = files_[name];
			if (const bool still = f.seen == stamp; f.seen = stamp, !still || f.used == stamp)
				continue;
			std::string text;
			if (!read_file(folder_ + wide(name) + L".hlsl", text))
				continue;   // (an editor still has it, or it is empty: the next look)
			f.used = stamp;
			f.wrong.clear();
			// The last text that worked stays under the new one.
			f.versions.erase(std::remove_if(f.versions.begin(), f.versions.end(), [](const Version &v) { return v.bad; }), f.versions.end());
			if (f.versions.size() > 1)
				f.versions.erase(f.versions.begin(), f.versions.end() - 1);
			f.versions.push_back({std::move(text)});
			log("native: shader reload: %s.hlsl taken%s", name.c_str(), f.asked ? "" : " (no shader of this name has been asked for so far)");
			again(name);
		}
		return !queue_.empty();
	}

	void ShaderReload::asked(const std::string &file, const std::string &builtin)
	{
		File &f = files_[file];
		if (f.asked)
			return;
		f.asked = true;
		const std::wstring path = folder_ + L"builtin\\" + wide(file) + L".hlsl";
		std::string old;
		if (read_file(path, old) && old == builtin)
			return;
		if (FILE *out = _wfopen(path.c_str(), L"wb"))
		{
			fwrite(builtin.data(), 1, builtin.size(), out);
			fclose(out);
		}
	}

	const std::string *ShaderReload::text(const std::string &file) const
	{
		const auto f = files_.find(file);
		if (f != files_.end())
			for (auto v = f->second.versions.rbegin(); v != f->second.versions.rend(); ++v)
				if (!v->bad)
					return &v->text;
		return nullptr;
	}

	bool ShaderReload::refuse(const std::string &file, const char *why)
	{
		const auto f = files_.find(file);
		if (f == files_.end())
			return false;
		auto &all = f->second.versions;
		for (size_t i = all.size(); i-- > 0;)
			if (!all[i].bad)
			{
				all[i].bad = true;
				log("native: shader reload: %s.hlsl does not work, %s stays in use: %s", file.c_str(), text(file) ? "its last text that did" : "the built-in one", why);
				f->second.wrong = why;
				again(file);
				return true;
			}
		return false;
	}

	std::string ShaderReload::path(const std::string &file) const
	{
		const std::wstring w = folder_ + wide(file) + L".hlsl";
		char out[MAX_PATH * 2] = {};
		WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, out, sizeof out - 1, nullptr, nullptr);
		return out;
	}

	std::string ShaderReload::notice() const
	{
		for (const auto &[name, f] : files_)
			if (!f.wrong.empty())
			{
				const std::string whole = path(name);   // (the compiler's words start with it: the name alone is enough here)
				const bool said = f.wrong.compare(0, whole.size(), whole) == 0;
				std::string line = name + ".hlsl" + (said ? "" : ": ") + f.wrong.substr(said ? whole.size() : 0, 400);
				for (char &c : line)
					if (c == '\n' || c == '\r')
						c = ' ';
				return line;
			}
		return {};
	}

	// ---- the pipelines' side ----------------------------------------------------------------------------------------------
	// The shader `file`'s text from the folder makes, or null: the built-in one is to be used. A name that ends in _ gets the
	// built-in text's hash after it (one of many the renderer writes).
	ID3DBlob *Pipeline::compile_live(const std::string &src, const char *entry, const char *target, const wchar_t *dxil_target, UINT flags, const char *name)
	{
		// Our own sun's shaders are the scenery's text with one line before it: the same file.
		static const std::string kOwn = "#define XI12_OWN 1\n";
		const bool own = src.compare(0, kOwn.size(), kOwn) == 0;
		std::string &file = live_file_;
		file = name;
		if (file.back() == '_')
		{
			char hash[20];
			snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(fnv1a(src.data(), src.size())));
			file += hash;
		}
		live.asked(file, own ? src.substr(kOwn.size()) : src);
		while (const std::string *over = live.text(file))
		{
			uint64_t h = fnv1a(over->data(), over->size());
			for (const char *s : {entry, target, own ? "own" : ""})
				h = fnv1a(s, strlen(s) + 1, h);
			h = fnv1a(&flags, sizeof flags, h);
			if (const auto have = live_blobs_.find(h); have != live_blobs_.end())
				return have->second.Get();
			const std::string whole = (own ? kOwn + "#line 1\n" : std::string()) + *over;
			Microsoft::WRL::ComPtr<ID3DBlob> code, err;
			LARGE_INTEGER t0, t1, qf;
			QueryPerformanceCounter(&t0);
			const HRESULT hr = dxil_target
				? compile_dxil(whole, entry[0] == 'v' ? L"vs_main" : L"ps_main", dxil_target, &code, &err)
				: d3dcompile_(whole.data(), whole.size(), live.path(file).c_str(), nullptr, nullptr, entry, target, flags, 0, &code, &err);
			QueryPerformanceCounter(&t1);
			QueryPerformanceFrequency(&qf);
			if (SUCCEEDED(hr) && code)
			{
				log("native: shader reload: %s.hlsl %s compiled in %.0f ms", file.c_str(), entry, 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(qf.QuadPart));
				return (live_blobs_[h] = code).Get();
			}
			live.refuse(file, err ? static_cast<const char *>(err->GetBufferPointer()) : "the compiler gave no reason");
		}
		return nullptr;
	}

	// The game's draws that use `file`: their pipelines go, and the next draw makes them again.
	void Pipeline::reload(const std::string &file)
	{
		const auto users = live_users_.find(file);
		if (users == live_users_.end())
			return;
		for (const DrawKey &k : users->second)
			if (const auto p = psos_.find(k); p != psos_.end())
			{
				r_->release_later(p->second);
				psos_.erase(p);
			}
		live_users_.erase(users);
	}

	bool shader_refused(Renderer &r, const char *file)
	{
		return r.shaders && r.shaders->live.refuse(file, "Direct3D makes no pipeline from it (its inputs, outputs or registers do not fit)");
	}

	D3D12_SHADER_BYTECODE shader_program_live(Renderer &r, const char *file, const char *entry, const char *target, UINT flags, D3D12_SHADER_BYTECODE built)
	{
		if (!r.shaders || !r.shaders->live.on())
			return built;
		for (const auto &e : kEmbedded)
			if (!strcmp(e.file, file))
				if (ID3DBlob *b = r.shaders->compile_live(e.text, entry, target, nullptr, flags | D3DCOMPILE_OPTIMIZATION_LEVEL3, file))
					return {b->GetBufferPointer(), b->GetBufferSize()};
		return built;
	}
}
