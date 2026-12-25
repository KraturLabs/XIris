#include "panel_zones.hpp"
#include "panel_i18n.hpp"
#include "../look_settings.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <set>

namespace xi12::panel {
namespace {
struct ZoneName { int zone; const char *en, *ja; };
constexpr ZoneName NAMES[] = {
#include "zone_names.inl"
};
std::string lower(std::string s) {
    for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}
}

const char *zone_name(int zone) {
    for (const ZoneName &n : NAMES) if (n.zone == zone) return active_lang() == Lang::Ja ? n.ja : n.en;
    return nullptr;
}
std::string zone_title(int zone) {
    const char *name = zone_name(zone);
    return (name ? std::string(name) + " " : std::string()) + "(" + std::to_string(zone) + ")";
}
std::vector<int> zones_by_name(const std::string &part) {
    const std::string want = lower(part);
    std::vector<int> list;
    for (const ZoneName &n : NAMES)
        if (lower(n.en).find(want) != std::string::npos || std::string(n.ja).find(part) != std::string::npos || std::to_string(n.zone) == part)
            list.push_back(n.zone);
    std::stable_sort(list.begin(), list.end(), [](int a, int b) { return std::string(zone_name(a)) < zone_name(b); });
    return list;
}

bool zoned(const std::string &key) {
    if (key == "lighting") return true;
    static const std::set<std::string> no = { "look", "preset", "sun", "sun_maps", "traced", "vsync" };   // (sun, sun_maps, traced: "lighting")
    return remembered(key) && !local(key) && !no.count(key) && key.rfind("hdr", 0) != 0 && key.rfind("vr_", 0) != 0;
}
std::vector<std::string> covers(const std::string &key) {
    if (key == "dlss5_preset") return { "dlss5_mix", "dlss5_tone", "dlss5_detail", "dlss5_keep" };
    if (key == "fps_background") return { "fps_background", "render_background" };
    return { key };
}
std::vector<std::pair<std::string, std::string>> dlss5_preset_keys(int preset) {
    if (preset < 1 || preset > int(native::LookDlss5Presets)) return {};
    const auto text = [](float n) { char s[16]; snprintf(s, sizeof s, "%.6g", n); return std::string(s); };
    const float *p = native::kDlss5Presets[preset - 1];
    const bool mix = preset <= int(native::LookDlss5PresetsMixed);
    std::vector<std::pair<std::string, std::string>> out = { { "dlss5_mix", mix ? "1" : "0" }, { "dlss5_tone", text(p[0]) }, { "dlss5_detail", text(p[1]) } };
    if (mix) out.emplace_back("dlss5_keep", text(p[2]));
    return out;
}
int dlss5_preset_of(const Values &v) {
    for (int i = 1; i <= int(native::LookDlss5Presets); ++i) {
        const auto keys = dlss5_preset_keys(i);
        if (std::all_of(keys.begin(), keys.end(), [&](const auto &k) {
                const auto it = v.find(k.first);
                return it != v.end() && std::abs(std::atof(it->second.c_str()) - std::atof(k.second.c_str())) < 0.001;
            })) return i;
    }
    return 0;
}

std::vector<std::pair<std::string, std::string>> zone_lines(const ZoneSettings &zone) {
    std::unordered_map<std::string, std::string> all;
    for (const auto &[k, v] : zone)
        if (k != "lighting") all[k] = v;
        else for (const auto &[part, x] : lighting_keys(std::atoi(v.c_str()))) all[part] = x;
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto &k : order()) if (const auto it = all.find(k); it != all.end()) out.emplace_back(k, it->second);
    return out;
}

std::vector<Row> zone_rows(const std::vector<Row> &page, bool here) {
    std::vector<Row> out;
    for (size_t i = 0; i < page.size();) {
        const auto title = [](const Row &r) { return r.head || r.kind == Kind::Heading; };
        size_t end = i + 1;
        while (end < page.size() && !title(page[end])) ++end;
        std::vector<Row> in;
        bool any = title(page[i]) && zoned(page[i].key);
        for (size_t j = i + !!title(page[i]); j < end; ++j) {
            const Row &r = page[j];
            const bool line = r.kind == Kind::State;
            if (line ? !r.aside && !here : !zoned(r.key)) continue;
            any |= !line;
            in.push_back(r);
        }
        if (any && title(page[i])) {
            Row h = page[i];
            h.resets.erase(std::remove_if(h.resets.begin(), h.resets.end(), [](const std::string &k) { return !zoned(k); }), h.resets.end());
            out.push_back(std::move(h));
        }
        if (any) std::move(in.begin(), in.end(), std::back_inserter(out));
        i = end;
    }
    return out;
}

std::string zones_text(const Zones &zones, int format) {
    std::string s = "format=" + std::to_string(format) + "\n";
    for (const auto &[zone, own] : zones) {
        s += "[" + std::to_string(zone) + "]\n";
        if (const auto it = own.find("lighting"); it != own.end()) s += "lighting=" + it->second + "\n";
        for (const auto &k : order()) if (const auto it = own.find(k); it != own.end()) s += k + "=" + it->second + "\n";
    }
    return s;
}
std::vector<std::pair<int, std::string>> zones_parts(const std::string &text, std::string &head) {
    std::vector<std::pair<int, std::string>> out;
    head.clear();
    for (size_t at = 0; at < text.size();) {
        const size_t end = (std::min)(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line[0] == '[') out.emplace_back(std::atoi(line.c_str() + 1), std::string());
        else (out.empty() ? head : out.back().second) += line + "\n";
    }
    out.erase(std::remove_if(out.begin(), out.end(), [](const auto &p) { return !zone_name(p.first); }), out.end());
    return out;
}
}
