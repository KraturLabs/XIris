// Live reload of the material data, a developer's tool: how to use it is at the top of material_reload.cpp. Compiled in only
// with the CMake option XI12_SHADER_RELOAD (nothing here exists without it).
#pragma once
#ifdef XI12_SHADER_RELOAD
#include "material_maps.hpp"
#include <map>

namespace xi12::native
{
	// material_grids.inc as text, exactly as the build compiles it. False: `why`, with the line it goes wrong at.
	bool read_material_grids(const std::vector<uint8_t> &text, std::vector<MaterialGrid> &out, std::string &why);

	// A material pack's own tables, read together. False: `why`, and nothing of them is to be used.
	struct MaterialPackTables
	{
		MaterialIndex index, names, finishes, grids;
		bool roughness = true;
	};
	// `busy`: another program holds one of them just now, so it is worth another try.
	bool read_material_pack(const std::wstring &dir, MaterialPackTables &out, std::string &why, bool &busy);

	uint64_t file_stamp(const std::wstring &path);   // its time and size; 0: there is none
	// Something that changes on disk, by its stamp: new once it has been still for one look.
	struct FileWatch
	{
		uint64_t seen = 0, used = 0;
		bool look(uint64_t stamp)
		{
			const bool still = seen == stamp;
			seen = stamp;
			return still && used != stamp;
		}
	};

	class MaterialReload
	{
	public:
		// `dll`: the renderer's folder; `folder`: the developer's; `pack`: the material pack's. On where `folder` is there.
		void start(const std::wstring &dll, const std::wstring &folder, const std::wstring &pack);
		bool on() const { return on_; }
		const std::wstring &folder() const { return folder_; }
		// What a look at the files found, read and whole: what is not set stays as it is.
		struct Fresh
		{
			bool labels = false, grids = false, pack = false;
			MaterialIndex label_table;
			std::vector<MaterialGrid> grid_table;   // (empty: the compiled-in one again)
			MaterialPackTables pack_tables;
			bool any() const { return labels || grids || pack; }
		};
		// Between two frames: ten looks a second at most. True when there is something in `out`.
		bool poll(Fresh &out);
		// A map file of the pack (`file`: its name) is broken, or whole again (why null).
		void map(const std::string &file, const char *why);
		std::string notice() const;   // what is wrong now, for the screen (empty: nothing)
	private:
		void say(std::string &wrong, const char *file, const std::string &why);
		uint64_t label_stamp(std::wstring &from) const;
		uint64_t pack_stamp() const;
		bool on_ = false, own_grids_ = false;
		std::wstring dll_, folder_, pack_;
		uint64_t looked_ = 0;
		FileWatch labels_, grids_, tables_;
		std::string wrong_labels_, wrong_grids_, wrong_pack_;
		std::map<std::string, std::string> wrong_maps_;
	};
	MaterialReload &material_reload();   // the process' one, started with the labels' first read (material_maps.cpp)
}
#endif
