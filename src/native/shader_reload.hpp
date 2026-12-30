// Live shader reload, a developer's tool: how to use it is at the top of shader_reload.cpp. Compiled in only with the CMake
// option XI12_SHADER_RELOAD (off: the two functions below are what stood in their callers' places, and nothing else is here).
#pragma once
#include "native.hpp"
#include <map>
#include <string>
#include <vector>

namespace xi12::native
{
#ifdef XI12_SHADER_RELOAD
	// The folder of shader files, and which text of each is in use.
	class ShaderReload
	{
	public:
		void start();   // on where the folder is there
		bool on() const { return on_; }
		// Between two frames: the folder looked at, ten times a second at most. True when a file's shaders are to be made again.
		bool poll();
		bool next(std::string &file);   // ... each of them, until there is none
		// A program is asked for: its built-in text goes into the folder's `builtin`.
		void asked(const std::string &file, const std::string &builtin);
		const std::string *text(const std::string &file) const;   // the file's text to use (null: the built-in one)
		// That text does not work: the one before it is used from here on, and the file's shaders are made again. False: there was none.
		bool refuse(const std::string &file, const char *why);
		std::string path(const std::string &file) const;          // for the compiler's messages
		std::string notice() const;                               // what is wrong now, for the screen (empty: nothing)
	private:
		struct Version { std::string text; bool bad = false; };
		struct File
		{
			bool asked = false;
			uint64_t seen = 0, used = 0;       // the file's time and size: at the last look, and as read (0: none)
			std::vector<Version> versions;     // the newest last
			std::string wrong;
		};
		void again(const std::string &file);
		bool on_ = false;
		std::wstring folder_;
		uint64_t looked_ = 0;
		std::map<std::string, File> files_;
		std::vector<std::string> queue_;
	};
	// A pipeline could not be made from this file's shaders: true when it is worth another try, with the file's text before.
	bool shader_refused(Renderer &r, const char *file);
	D3D12_SHADER_BYTECODE shader_program_live(Renderer &r, const char *file, const char *entry, const char *target, UINT flags, D3D12_SHADER_BYTECODE built);
#else
	inline bool shader_refused(Renderer &, const char *) { return false; }
#endif
	// A program fxc made at build time (src/d3d8/CMakeLists.txt) from `file`.hlsl.
	template <size_t N> D3D12_SHADER_BYTECODE shader_program(Renderer &r, const char *file, const char *entry, const char *target, const BYTE (&built)[N], UINT flags = 0)
	{
#ifdef XI12_SHADER_RELOAD
		return shader_program_live(r, file, entry, target, flags, {built, N});
#else
		(void)r, (void)file, (void)entry, (void)target, (void)flags;
		return {built, N};
#endif
	}
}
