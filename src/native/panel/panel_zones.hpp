#pragma once
// Zone settings: a zone's own values for the look, over the character's normal settings while they are in it. A zone
// keeps only what was changed for it; everything else there follows the normal settings. Plain logic, no ImGui and no
// Windows (tests/panel-test.cpp); the panel (panel.cpp) keeps, sends and draws them.
#include "panel.hpp"
#include "panel_rows.hpp"
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace xi12::panel {
using ZoneSettings = std::unordered_map<std::string, std::string>;   // a setting's key, or "lighting" (its three switches in one), to its value
using Zones = std::map<int, ZoneSettings>;                           // by the zone's number

// Two entries are no one zone: Caves & Indoors, whose settings go under those of every indoor zone, and the Mog House
// (MOG_HOUSE, panel.hpp), one for all of them.
constexpr int CAVES = 10001;
bool zone_indoors(int zone);           // the game itself lights it as indoors (its zone files), or it is a Mog House

const char *zone_name(int zone);       // as the game names it, in Japanese in a Japanese panel; nullptr: no such zone
std::string zone_title(int zone);      // "Valkurm Dunes (103)"; "Mog House"
std::vector<int> zones_by_name(const std::string &part);   // every zone whose name (English too) or number has `part`, by name; the two above first

// Whether a zone can have its own value: every setting of the picture and its speed, and the lighting mode. Not the
// Quality Preset, the screen's (V-Sync, HDR), the headset's, nor the panel's own.
bool zoned(const std::string &key);
// The settings a zone keeps for a row: itself, but for a row that sets several (Background FPS, DLSS 5's preset).
std::vector<std::string> covers(const std::string &key);
// What a pick of DLSS 5's preset sets, and the preset those values make (0: none, custom).
std::vector<std::pair<std::string, std::string>> dlss5_preset_keys(int preset);
int dlss5_preset_of(const Values &v);
// The renderer's settings a zone's own come to, in the order they are sent.
std::vector<std::pair<std::string, std::string>> zone_lines(const ZoneSettings &zone);
// What of a page's rows a zone can have of its own; `here`: the character is in it, so the lines about the picture hold.
std::vector<Row> zone_rows(const std::vector<Row> &page, bool here);

// The zones file: "[103]", then that zone's key=value lines. Each part is given without its heading.
std::string zones_text(const Zones &zones, int format);
std::vector<std::pair<int, std::string>> zones_parts(const std::string &text, std::string &head);
}
