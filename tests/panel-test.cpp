// Offline test of the settings panel (src/native/panel): its tabs and rows, and on a stand-in renderer what it sends at
// login (only what is not so already), at a switch of character, what it saves and what it brings over from an add-on's
// folder. Every tab is drawn once with ImGui (no picture: its textures are only marked made).
#include "panel/panel.hpp"
#include "panel/panel_rows.hpp"
#include "imgui.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace xi12 { void log(const char *, ...) {} }
namespace xi12::native { void look_settings_panel(int (*)(const char *)) {} }

// The stand-in renderer: its values, and every line it is sent ("defaults" puts the start values back).
static std::map<std::string, std::string> start_values = { { "dlss", "0" }, { "sharpen", "0.500" }, { "aniso", "16" }, { "world", "1" } };
static std::map<std::string, std::string> renderer = start_values;
static std::vector<std::string> sent;
extern "C" int __cdecl xi12_look_command(const char *line) {
    sent.push_back(line);
    if (!std::strcmp(line, "defaults")) renderer = start_values;
    return 1;
}
extern "C" unsigned __cdecl xi12_look_values(char *out, unsigned size) {
    std::string s = "format=1\nready=1\n";
    for (const auto &[k, v] : renderer) s += k + "=" + v + "\n";
    const size_t n = (std::min)(s.size(), size_t(size) - 1);
    std::memcpy(out, s.data(), n);
    out[n] = 0;
    return unsigned(s.size());
}

static std::string read(const std::filesystem::path &p) {   // (without the line ends' \r: the panel writes text files)
    std::string s;
    if (FILE *f = _wfopen(p.c_str(), L"rb")) { char b[4096]; s.assign(b, fread(b, 1, sizeof b, f)); fclose(f); }
    s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
    return s;
}
static void write(const std::filesystem::path &p, const char *s) {
    std::filesystem::create_directories(p.parent_path());
    if (FILE *f = _wfopen(p.c_str(), L"wb")) { fputs(s, f); fclose(f); }
}
static ImDrawData *frame() {
    ImDrawData *d = xi12::panel::frame(1920, 1080);
    if (d && d->Textures)   // (the device's part: made, or let go)
        for (ImTextureData *t : *d->Textures) {
            if (t->Status == ImTextureStatus_WantCreate || t->Status == ImTextureStatus_WantUpdates) { t->SetTexID(1); t->SetStatus(ImTextureStatus_OK); }
            else if (t->Status == ImTextureStatus_WantDestroy) { t->SetTexID(ImTextureID_Invalid); t->SetStatus(ImTextureStatus_Destroyed); }
        }
    return d;
}

int main() {
    using namespace xi12::panel;
    unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
    // The tabs and rows: every tab's labels are each drawn once (ImGui tells rows apart by them), in flat and in VR.
    CHECK(tabs().size() == 11 && tabs().back().vr);
    CHECK(tab_of("pt") == tab_of("traced") && tab_of("pt") >= 0 && tab_of("nothing") == -1);
    CHECK(local("show_fps") && remembered("show_fps") && !remembered("headset_level") && command("nothing", "1").empty());
    CHECK(headset("headset_level") && headset_line("headset_level", "1") == "level 1" && headset_actions("headset_recenter"));
    for (const char *vr : { "0", "1" })
        for (const Tab &t : tabs()) {
            Values v = { { "ready", "1" }, { "state_vr", vr }, { "headset_ready", "1" }, { "sun", "1" }, { "traced", "1" } };
            std::set<std::string> labels;
            for (const Row &r : rows(t.word, v))
                if (r.kind != Kind::State && r.kind != Kind::Heading && r.kind != Kind::Modes && r.kind != Kind::View)
                    CHECK(labels.insert(r.label).second);
        }

    // Shadow maps (a card without ray tracing, or chosen on one with it): what needs rays greyed, the renderer's own rows in
    // those tabs not; GI's views and the path-traced reference gone from the list.
    {
        const auto find = [](const std::vector<Row> &rs, const char *key) -> Row { for (const Row &r : rs) if (r.key == key) return r; return Row{}; };
        for (const std::string rt : { "maps", "yes" }) {
            const Values v = { { "ready", "1" }, { "sun", "1" }, { "sun_own", "1" }, { "sun_cutouts", "1" }, { "state_rt", rt },
                               { "sun_maps", rt == "yes" ? "1" : "0" }, { "sun_bounce", "1" }, { "lamps_own", "1" }, { "ao", "1" }, { "traced", "1" } };
            CHECK(find(rows("bounce", v), "sun_bounce").off && !find(rows("bounce", v), "glow_light").off);
            CHECK(find(rows("lamps", v), "lamps_own").off && !find(rows("lamps", v), "lamps_far").off);
            CHECK(find(rows("traced", v), "traced").off && find(rows("shade", v), "ao").off && !find(rows("shade", v), "sun_darkness").off);
            CHECK(find(rows("checks", v), "ao_view").off && find(rows("checks", v), "view").items.size() == 9 && find(rows("effects", v), "lamp_halos").off);
            CHECK((find(rows("sun", v), "sun_maps").key.empty() == (rt == "maps")) && find(rows("sun", v), "plant_self").off);
            CHECK(!find(rows("lamps", v), "lamps_indoors").off && !find(rows("effects", v), "shafts").off);
        }
        for (const char *rt : {"yes", "maps", "no"}) {
            const Values off = { {"state_rt", rt}, {"sun", "0"}, {"glows", "1"}, {"cel", "1"}, {"lamps_own", "1"} };
            CHECK(!find(rows("effects", off), "cel").off && !find(rows("effects", off), "cel_outline").off);
            CHECK(!find(rows("effects", off), "glows_still").off && !find(rows("effects", off), "gear_shine").off);
            CHECK(!find(rows("lamps", off), "lamps_far").off && find(rows("effects", off), "lamp_halos").off);
            CHECK(find(rows("effects", off), "shafts").off && find(rows("lamps", off), "lamps_indoors").off);
        }
        const Values v = { { "ready", "1" }, { "sun", "1" }, { "sun_own", "1" }, { "sun_cutouts", "1" }, { "state_rt", "yes" },
                           { "sun_bounce", "1" }, { "lamps_own", "1" } };
        CHECK(!find(rows("bounce", v), "sun_bounce").off && !find(rows("sun", v), "plant_self").off && !find(rows("effects", v), "lamp_halos").off);
        Values ray_only = v;
        ray_only["sun_maps"] = "1";
        ray_only["state_sun_features"] = "1";
        CHECK(find(rows("sun", ray_only), "sun_maps").key.empty() && !find(rows("bounce", ray_only), "sun_bounce").off);
        CHECK(find(rows("sun", ray_only), "sun_soft").off && find(rows("effects", ray_only), "shafts").off);
        CHECK(find(rows("checks", v), "view").items.size() == 14 && command("sun_maps", "1") == "sun maps on" && remembered("sun_maps"));
    }

    wchar_t temp[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, temp));
    const std::filesystem::path root = std::filesystem::path(temp) / (L"xi12-panel-" + std::to_wstring(GetCurrentProcessId()));
    const auto settings = root / L"xiris" / L"settings", characters = settings / L"characters";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    init(nullptr, root.wstring());
    CHECK(std::filesystem::is_directory(characters));
    // Nothing shows and nothing is sent before anyone logs in.
    CHECK(frame() == nullptr && sent.empty());
    // At login: only what is not so already (sharpen 0.5 is; the renderer reports 0.500), never what is not a setting.
    write(characters / L"Zulu.txt", "dlss=2\nsharpen=0.5\nbogus=1\nworld=abc\n");
    CHECK(command("character Zulu") == 1);
    CHECK(frame() == nullptr);
    CHECK(sent == std::vector<std::string>{ command("dlss", "2") });
    // A name that cannot be a file's is refused.
    CHECK(command("character ../Zulu") == 0 && command("character ") == 0);
    // Another character: the start values first, then theirs.
    sent.clear();
    write(characters / L"Yuki.txt", "aniso=4\n");
    CHECK(command("character Yuki") == 1);
    frame();
    CHECK(sent.size() == 2 && sent[0] == "defaults" && sent[1] == command("aniso", "4"));
    // The FPS counter: the panel's own (never sent), saved with the character's settings.
    sent.clear();
    CHECK(command("fps") == 1);
    CHECK(frame() != nullptr);
    CHECK(read(characters / L"Yuki.txt") == "aniso=4\nshow_fps=1\n" && sent.empty());
    command("fps");
    CHECK(frame() == nullptr && read(characters / L"Yuki.txt") == "aniso=4\nshow_fps=0\n");
    // An add-on's folder: each file not here yet comes over; one here already stays as it is.
    write(root / L"old" / L"settings.txt", "dlss=3\n");
    write(root / L"old" / L"characters" / L"Xan.txt", "dlss=1\n");
    write(root / L"old" / L"characters" / L"Zulu.txt", "dlss=4\n");
    write(root / L"old" / L"characters" / L"not a name.txt", "dlss=4\n");
    CHECK(command(("import " + (root / L"old").string()).c_str()) == 1);
    frame();
    CHECK(read(settings / L"settings.txt") == "dlss=3\n" && read(characters / L"Xan.txt") == "dlss=1\n");
    CHECK(read(characters / L"Zulu.txt") == "dlss=2\nsharpen=0.5\nbogus=1\nworld=abc\n" && !std::filesystem::exists(characters / L"not a name.txt"));
    // Every tab drawn (in flat; the VR tab greyed), then closed again. (A window that sizes itself to what it holds is
    // hidden on its first frame, while ImGui measures it.)
    for (const Tab &t : tabs()) {
        CHECK(command(t.word.c_str()) == 1);
        frame();
        ImDrawData *d = frame();
        CHECK(d && d->TotalVtxCount > 0);
    }
    command("off");
    CHECK(frame() == nullptr);
    // What the renderer has to say, in its own words (its values): each line is drawn, a quad for every letter. A zone the
    // game could not load: at the top of the panel, and on the screen with the panel shut. A game with 2 GB of memory: in
    // the panel. The renderer's second program stopped: in the panel, with its Restart button unless the game has to be
    // restarted, and its missing file named (issues 26 and 31).
    const auto quads = [](const std::string &s) { return 4 * int(std::count_if(s.begin(), s.end(), [](char c) { return c != ' '; })); };
    const auto drawn = [&] { frame(); ImDrawData *d = frame(); return d ? d->TotalVtxCount : 0; };   // (the second frame: sized)
    const auto opened = [&] { command("off"); command("on"); return drawn(); };   // (opening reads the values again at once)
    const int plain = opened();
    CHECK(plain > 0 && opened() == plain);
    const std::string zone = "The game could not load this zone, most likely for want of memory: only characters are drawn until "
        "the game is restarted.", memory = "This game has 2 GB of memory to work with, not 4: pol.exe is not large-address-aware.";
    renderer["state_zone_notice"] = zone;
    CHECK(opened() >= plain + quads(zone));
    command("off");
    CHECK(drawn() >= quads(zone));
    renderer.erase("state_zone_notice");
    renderer["state_memory_notice"] = memory;
    CHECK(opened() >= plain + quads(memory));
    command("off");
    CHECK(frame() == nullptr);
    renderer.erase("state_memory_notice");
    renderer["state_helper"] = "stopped";
    bool restart = false;
    for (const char *why : { "", "missing", "other version" }) {
        renderer["state_helper_why"] = why;
        const std::string said = helper_stopped({ { "state_helper_why", why } }, restart);
        CHECK(restart == (std::strcmp(why, "other version") != 0) && (said.find("xiris-helper.exe is not in the xiris folder") != std::string::npos) == !std::strcmp(why, "missing"));
        CHECK(opened() >= plain + quads(said) + (restart ? quads("Restart Lighting & Upscaling") : 0));
    }
    renderer.erase("state_helper");
    renderer.erase("state_helper_why");
    CHECK(opened() == plain);
    command("off");
    CHECK(frame() == nullptr);
    // Windower's add-on asks for the panel's hold on the mouse in a file beside the game's command file: "0" while the
    // panel does not have it; gone when the game closes.
    const auto mouse = root / (L"look-command-" + std::to_wstring(GetCurrentProcessId()) + L".txt.mouse");
    CHECK(!std::filesystem::exists(mouse) && command("mouse-file") == 1);
    frame();
    CHECK(read(mouse) == "0");
    // Panel Size: the panel's own (never sent), 100% at start, saved with the character's settings; with no window, the
    // panel's size is the interface's own times it.
    CHECK(local("panel_size") && local_start("panel_size") == "100" && local_start("show_fps") == "0" && command("panel_size", "150").empty());
    write(characters / L"Wren.txt", "show_fps=1\npanel_size=150\n");
    sent.clear();
    CHECK(command("character Wren") == 1);
    CHECK(frame() != nullptr && ImGui::GetStyle().FontScaleMain == 1.5f);
    CHECK(std::find(sent.begin(), sent.end(), "panel_size=150") == sent.end());
    shutdown();
    CHECK(!std::filesystem::exists(mouse));
    std::filesystem::remove_all(root);
    std::printf("settings panel: %u checks passed\n", checks);
    return 0;
}
