// The material inspector, for developers: XIris says what it decided for the material of any pixel, and shows it for the
// whole picture. Never in a player's build: this file is compiled only with the CMake option XI12_SHADER_RELOAD (the same
// build and switch as the live shaders and materials, shader_reload.cpp and material_reload.cpp), which is off by default.
// Until one of the commands below is given it costs nothing: nothing is made, drawn or read.
//
// To turn it on
//   scripts\Build.ps1 -ShaderReload makes build\renderer-reload\RelWithDebInfo\d3d8.dll. Then, as any /look command
//   (xi12_look_command, xiris\commands\look-command.txt, --look "..." in a tool that passes commands on):
//     inspect X Y [X Y ...]   write down these pixels of the window (0 0 is the top left one; 32 at most, added up)
//     inspect list            write down every surface drawn, one line each
//     inspect view normals | roughness | metal | class | relief | source | off
//     inspect off             all of it off, and its memory given back
//   A label, a grid or a roughness is taken only with Surface Reflections on ("traced shine on"; off in the presets): without
//   it the answers say so, and class, roughness and metal show nothing. Normals need it not.
//   The answers are written anew four times a second while asked for (with a view on each frame, so that the pixels are of
//   the picture last shown), so the last ones are the settled ones, into
//   xiris-inspect.json (a line of JSON for each pixel), xiris-inspect-list.json (a line for each surface) and
//   xiris-inspect-legend.json (the view's colours), beside d3d8.dll, or in native.inspect_dir = D:\my\folder (xiris.ini).
//   A program that has the DLL loaded asks by the export
//     unsigned __cdecl xi12_inspect(const char *what, char *out, unsigned size)    what: "X Y", "list" or "legend"
//   which gives the answer's length (without the final 0) and as much as fits; 0: there is none yet, ask after the next
//   Present. The first call starts the asking, "inspect off" ends it.
//
// What is resolved, and where it lives (scenery_renderer.cpp's ps_sun_own, for our scenery with our own light)
//   Kept per pixel, in the pictures the helper reads:
//     surface.y (R32G32_UINT)   the true face, octahedral, 16 + 16 bits. In its lowest bits, 4 of each half: roughness, 6
//                               bits (63rds, 0 none), and type, 2 bits (0 unknown, 1 labelled, 2 metal, 3 custom finish);
//                               with type 3 two more of each half: metal, 4 bits (15ths).
//     lamps.y (R32G32_UINT)     the normal light falls on, octahedral, 16 + 16 bits: the piece's smooth normal, bent by the
//                               game's bump map or the pack's normal map. Bits 0, 1 and 16: the fog's colour and lamp glass;
//                               2 to 5 and 17 to 20: the relief's share of the bounce light, under path tracing.
//     paint.a (8 bits)          how deep under water. surface.x: the exact distance.
//     A cut-out (trees, fences) keeps its card's plane and smooth normal, and of its material one bit: metal or not
//     (lamps.y bit 2; the helper then takes 19/63 for its roughness). A character keeps its kind, 4 bits (lamps.y 16 to 19),
//     and the game's shine, 4 bits (0 to 3); the helper gives each kind its roughness.
//   Kept nowhere per pixel: the kind (stone, wood, ...), which grid cell, whether roughness came from the pack, a cell, the
//   label or a fallback, roughness finer than 6 bits, the normal before it was bent, the texture, the model, which maps
//   were bound. So on a frame that is asked for, the draws that write `surface` are drawn once more with the same shader
//   text, constants, textures and depth (ps_inspect calls ps_sun_own itself and hands out what it worked out on the way),
//   into three pictures of our own; the rest comes from the draw's record, written as it was drawn (InspectDraw). Nothing
//   the picture is made from is touched. `stored` in the answer is read from the helper's own pictures, to compare.
//   XIris takes no height map and has no depth of relief: a pack's height counts only as far as it is in its normal map.
//   So "relief" here is the angle between the smooth normal and the bent one, and relief_depth is always null.
//
// A pixel's line
//   pixel, window, render_pixel, render_size (the picture before upscaling), frame, world (its place, as !pos has it but
//   +y down), owner: "scenery", "cut-out", "character", "game" (something the game drew itself, or over ours), "sky", "none"
//   (`why` says what is missing). For the first two, the draw:
//     model, surface, lod (far, middle, near: by its distance; one model may stand for more than one), origin
//     texture   identity and content (the two keys material_label and a pack go by), width, height, format
//     label     the texture's own: kind, name, roughness, from "texture" (its entry), "model" (one for this model), "none"
//     grid      tile (one-based; null: none used); for a pixel its cell [column, row] and cell_kind (0: not assigned)
//     pack      open; matched "picture" (by its content), "name", "none", "unknown" (its picture has no key: not DXT1 or
//               DXT3, or being written); map (its key); state "ready", "waiting", "broken", "later", "absent"; listed
//     bound     what the draw had: base, game_bump, normal, roughness, metal, grain ([width, height] or null); height: null
//     strength  Material Maps (1: 100 %)
//     flags     what the draw is; ignored: [{what, why}], what there is for the texture and was not used
//   resolved    label and kind at the pixel; roughness (0 to 1; null: none, matte) as the light uses it, and
//               roughness_before_slope (stone is made rougher the steeper it stands); metal; normal (world, unit, the one the
//               light uses), normal_smooth, normal_face, normal_game_bump (null without one); tilt (the pack's map, x and y, as
//               applied); relief_degrees; relief_depth; source "pack map", "grid cell", "label default", "fallback" (nothing of
//               its own: matte, or metal's own beside a pack's metal), "no label"; normal_source "pack normal map", "game bump
//               map", "both" (Material Maps under 100 %), "smooth". Roughness runs over between neighbouring cells of a grid.
//   stored      what the helper reads: roughness, type, metal, normal, face, and agrees: the words are this surface's own.
//   under       the solid surface below, where a ground layer's material shows: the normals are that one's.
//   A character has resolved (label, metal, normal) and stored alone: its draws are not written down.
// A surface's line in the list: the draw's fields, placements (how many alike), pixels (how many show; null for a see-through
//   layer without a material of its own) and at (a window pixel to ask about, inside it where it can be; null: none shows).
//
// The views: exact colours, 8 bits a channel, no smoothing (each window pixel shows one pixel of the render picture).
//   In all of them   255 0 255 is not our scenery (the sky, the game's own drawing); 255 0 128 is a character, where the
//                    renderer does not decide the value (roughness, relief, source).
//   normals          the world's axes (+y is down): component = colour / 255 * 2 - 1, red x, green y, blue z.
//   roughness        grey: roughness = grey / 255. 0: none resolved. A metal cut-out: 77, the helper's.
//   metal            grey: metal = grey / 255 (steps of 17).
//   class            kInspectColours below, by kind. Where a grid is used, every other cell has three quarters of the
//                    colour (rounded down): the cells show as a chessboard.
//   relief           grey: degrees between the smooth and the bent normal = grey / 255 * 90.
//   source           hue, where the roughness came from: green pack map, cyan grid cell, blue label default, yellow
//                    fallback, red no label. Brightness, the normal's: 255 pack normal map, 170 the game's bump map, 85 smooth.
//
// A ground layer covers the solid piece under it by a pattern of single pixels that changes every frame (ps_layer), as the
// helper sees it: at its thin parts neighbouring pixels, and one pixel in two frames, tell of one or the other.
// Not covered: the headset's eyes, the game's own drawing (Lighting Off resolves no material), HDR output (the views are
// made for an 8-bit window), what a see-through layer without a material adds to the colour, the helper's own changes
// (spreading a glint on uneven paving, water's mirror). An edited scenery.hlsl (shader_reload.cpp) is asked as it is
// edited; one copied from an older build has no ps_inspect and is refused while the inspector is on.
#include "material_inspect.hpp"
#include "pipeline.hpp"
#include "xi.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

namespace xi12::native {
using Microsoft::WRL::ComPtr;
const uint8_t kInspectColours[16][3] = {
    {56, 56, 56}, {133, 153, 184}, {168, 82, 31}, {31, 199, 237}, {237, 186, 64}, {117, 56, 31}, {204, 240, 255}, {179, 66, 191},
    {232, 199, 158}, {64, 179, 46}, {107, 214, 255}, {207, 97, 51}, {31, 84, 217}, {240, 240, 120}, {120, 90, 60}, {255, 190, 170}};
const char *const kInspectKinds[16] = {"none", "stone", "wood", "metal", "sand", "soil", "snow", "fabric", "paper", "vegetation", "ice",
                                       "ceramic", "water", "polished metal", "leather", "face"};
namespace {
constexpr unsigned kPixels = 32, kPixelWords = 20;
constexpr uint64_t kCounts = kPixels * kPixelWords * 4;   // where the list's counts begin
constexpr const char *kViews[MaterialInspect::Views] = {"off", "normals", "roughness", "metal", "class", "relief", "source"};
constexpr D3D12_RESOURCE_STATES kReadable = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

struct Constants {
    uint32_t size[2], window[2], count, view;
    float depth_step, pad;
    float lens[2], pad2[2];
    DirectX::XMFLOAT4X4 view_to_world;
    uint32_t at[kPixels][4];
};

// What is asked for, by any thread.
struct Wanted {
    std::mutex mutex;
    std::vector<std::pair<unsigned, unsigned>> pixels;
    std::vector<std::string> lines;   // each pixel's answer
    bool list = false;
    std::string list_text;
    unsigned view = 0;
    uint64_t serial = 1;   // +1 with each command: the answers from before it are old
    bool any() const { return !pixels.empty() || list || view; }
} wanted;

// (The words ps_inspect writes: scenery_renderer.cpp. `a`: draw, word, two roughnesses, surface.y; `b`: bent, smooth and
// true normal, solid draw; `c`: the game's bump normal, place on the texture, tilt, depth under water.)
constexpr char shader_head[] = R"(
cbuffer C : register(b0) { uint2 size, window; uint count, view; float depth_step, pad; float2 lens, pad2;
                           row_major float4x4 view_to_world; uint4 at[32]; };
Texture2D<uint4> a : register(t0), b : register(t1), c : register(t2);
Texture2D<uint2> surface : register(t3), lamps : register(t4);
Texture2D<float> sun_depth : register(t5), depth : register(t6);
RWByteAddressBuffer told : register(u0);
float3 unoct(uint q) {
    const float2 e = float2(asint(uint2(q << 16, q)) >> 16) / 32767;
    float3 n = float3(e, 1 - abs(e.x) - abs(e.y));
    const float t = saturate(-n.z);
    n.xy += float2(n.x >= 0 ? -t : t, n.y >= 0 ? -t : t);
    return normalize(n);
}
// Whose the pixel is in the finished picture, by the rules the helper goes by (look_bounce.hlsl's truth_look): 1 our
// scenery, 2 a cut-out, 3 a character, 4 the game's own drawing, 5 the sky.
uint owner(uint2 px) {
    const float d = depth[px], sd = sun_depth[px];
    if (d >= 1) return 5;
    if (abs(abs(sd) - d) > 2 * depth_step) return 4;
    if (!(asuint(sd) >> 31)) return a[px].x ? 1 : 4;
    const float exact = asfloat(surface[px].x), w = lens.x / (d - lens.y);
    return a[px].x && (a[px].y >> 30 & 1) && (lens.x == 0 || abs(exact - w) <= .02 * w) ? 2 : 3;
}
)" XI12_HLSL_WHOLE_PICTURE R"(
float3 grey(float v) { return round(saturate(v) * 255) / 255; }
uint source(uint w) {   // 0 pack map, 1 grid cell, 2 label default, 3 fallback, 4 no label
    if (w >> 10 & 1) return 0;
    if (w >> 12 & 1 && w >> 24 & 15) return 1;
    if (w >> 13 & 1) return 2;
    return (w >> 12 & 1) || (w >> 6 & 15) ? 3 : 4;
}
float3 colour(uint2 px) {
    const uint o = owner(px);
    if (o > 3) return float3(1, 0, 1);
    const uint4 t = a[px], n = b[px];
    const uint w = t.y;
    if (view == 1) return round(saturate(mul(unoct(o == 3 ? lamps[px].y : n.x), (float3x3)view_to_world) * .5 + .5) * 255) / 255;
    if (o == 3) {
        const uint kind = lamps[px].y >> 16 & 15;
        const bool shine = (lamps[px].y & 15) != 0;
        if (view == 3) return shine || kind == 3 || kind == 4 || kind == 13 ? 1 : 0;
        if (view == 4) return kinds[shine ? 13 : kind] / 255.;
        return float3(1, 0, 128. / 255);
    }
    if (view == 2) return o == 2 ? grey((w >> 4 & 3) == 2 ? 77. / 255 : 0) : grey((w >> 4 & 3) ? (t.z & 0xFFFF) / 65535. : 0);
    if (view == 3) return (w >> 6 & 15) * 17 / 255.;
    if (view == 4) {
        const uint3 k = kinds[w & 15];
        return ((w >> 12 & 1) && ((w >> 14 ^ w >> 19) & 1) ? k * 3 / 4 : k) / 255.;
    }
    if (view == 5) return grey(acos(clamp(dot(unoct(n.x), unoct(n.y)), -1, 1)) / 1.5707963);
    static const float3 hue[5] = {float3(0, 1, 0), float3(0, 1, 1), float3(0, 0, 1), float3(1, 1, 0), float3(1, 0, 0)};
    return hue[source(w)] * ((n.w >> 30 & 1) ? 255 : n.w >> 31 ? 170 : 85) / 255;
}
float4 ps_view(float4 at_ : SV_Position) : SV_Target {
    return float4(colour(min(uint2((floor(at_.xy) + .5) * size / window), size - 1)), 1);
}
[numthreads(32, 1, 1)] void cs_pixels(uint i : SV_DispatchThreadID) {
    if (i >= count) return;
    const uint2 px = at[i].xy;
    const uint at_ = i * 80;
    told.Store4(at_, a[px]); told.Store4(at_ + 16, b[px]); told.Store4(at_ + 32, c[px]);
    told.Store4(at_ + 48, uint4(surface[px], lamps[px]));
    told.Store4(at_ + 64, uint4(asuint(sun_depth[px]), asuint(depth[px]), owner(px), source(a[px].y)));
}
[numthreads(8, 8, 1)] void cs_count(uint2 px : SV_DispatchThreadID) {
    if (any(px >= size) || owner(px) > 2) return;
    const uint id = a[px].x;
    const bool inside = all(px >= 3) && all(px + 3 < size) && a[px - uint2(3, 0)].x == id && a[px + uint2(3, 0)].x == id &&
                        a[px - uint2(0, 3)].x == id && a[px + uint2(0, 3)].x == id;
    uint was;
    told.InterlockedAdd(2560 + id * 8, 1, was);
    told.InterlockedMax(2564 + id * 8, (inside ? 0x80000000u : 0) | px.x << 15 | px.y, was);
}
)";
static_assert(kCounts == 2560 && kPixelWords * 4 == 80, "the shader's numbers");

const std::string &shader_text() {
    static const std::string text = [] {
        std::string s = "static const uint3 kinds[16] = {";
        for (unsigned i = 0; i < 16; ++i)
            s += (i ? ", uint3(" : "uint3(") + std::to_string(kInspectColours[i][0]) + ", " + std::to_string(kInspectColours[i][1]) + ", " + std::to_string(kInspectColours[i][2]) + ")";
        return s + "};" + shader_head;
    }();
    return text;
}

// ---- JSON ----------------------------------------------------------------------------------------------------------------
template <class... T> void put(std::string &s, const char *format, T... v) {
    char part[512];
    snprintf(part, sizeof part, format, v...);
    s += part;
}
std::string quoted(const std::string &t) {
    std::string s = "\"";
    for (const char c : t) {
        if (c == '"' || c == '\\') s += '\\', s += c;
        else if (uint8_t(c) < 32 || uint8_t(c) > 126) put(s, "\\u%04x", unsigned(uint8_t(c)));
        else s += c;
    }
    return s + '"';
}
DirectX::XMFLOAT3 unoct(uint32_t q) {
    const float x = float(int16_t(q & 0xFFFF)) / 32767, y = float(int16_t(q >> 16)) / 32767;
    DirectX::XMFLOAT3 n{x, y, 1 - fabsf(x) - fabsf(y)};
    const float t = (std::min)((std::max)(-n.z, 0.f), 1.f);
    n.x += n.x >= 0 ? -t : t, n.y += n.y >= 0 ? -t : t;
    DirectX::XMStoreFloat3(&n, DirectX::XMVector3Normalize(DirectX::XMLoadFloat3(&n)));
    return n;
}
std::string triple(const DirectX::XMFLOAT3 &v, int digits) {
    std::string s;
    put(s, "[%.*f,%.*f,%.*f]", digits, double(v.x), digits, double(v.y), digits, double(v.z));
    return s;
}
std::string sizes(bool there, unsigned w, unsigned h) {
    std::string s = "null";
    if (there) s.clear(), put(s, "[%u,%u]", w, h);
    return s;
}
// The draw's own fields, the same for the pixel's line and the list's.
std::string draw_fields(const InspectDraw &d, const std::string &grid) {
    using Facts = MaterialMaps::Facts;
    std::string model(d.model, strnlen(d.model, 16)), s;
    while (!model.empty() && model.back() == ' ') model.pop_back();
    static const char *const lods[] = {"far", "middle", "near"};
    static const char *const from[] = {"none", "texture", "model"};
    static const char *const matched[] = {"unknown", "none", "picture", "name"};
    static const char *const states[] = {"absent", "waiting", "ready", "broken", "later"};
    s = "\"model\":" + quoted(model);
    put(s, ",\"surface\":%u,\"lod\":\"%s\",\"texture\":", d.surface, lods[(std::min)(d.lod, 2u)]);
    if (d.textured) {
        std::string format;
        for (unsigned i = 0; i < 4; ++i) format += char(d.format >> (8 * i));
        if (d.format < 0x20202020) format = "D3DFMT " + std::to_string(d.format);
        put(s, "{\"identity\":\"%016llx\",\"content\":", static_cast<unsigned long long>(d.identity));
        if (d.pack.keyed) put(s, "\"%016llx\"", static_cast<unsigned long long>(d.pack.content));
        else s += "null";
        put(s, ",\"width\":%u,\"height\":%u,\"format\":%s}", d.width, d.height, quoted(format).c_str());
    } else s += "null";
    const unsigned kind = d.label.kind & 15;
    put(s, ",\"label\":{\"kind\":%u,\"name\":\"%s\",\"roughness\":%.4f,\"from\":\"%s\"},\"grid\":%s,\"pack\":", kind, kInspectKinds[kind],
        d.label.roughness / 255., from[d.label_from], grid.c_str());
    put(s, "{\"open\":%s,\"matched\":\"%s\",\"map\":", d.pack.open ? "true" : "false", matched[d.pack.match]);
    const bool found = d.pack.match >= Facts::Picture;
    if (found) put(s, "\"%016llx\",\"state\":\"%s\",\"listed\":%s}", static_cast<unsigned long long>(d.pack.map), states[d.pack.state], d.pack.listed ? "true" : "false");
    else s += "null,\"state\":null,\"listed\":false}";
    const bool normal = d.mapped && !(d.pack.channels & MaterialMaps::NoNormal);
    s += ",\"bound\":{\"base\":" + sizes(d.textured, d.width, d.height) + ",\"game_bump\":" + sizes(d.bump, d.bump_width, d.bump_height) +
         ",\"normal\":" + sizes(normal, d.pack.width, d.pack.height) +
         ",\"roughness\":" + sizes((d.finish & MaterialMaps::Roughness) != 0, d.pack.width, d.pack.height) +
         ",\"metal\":" + sizes((d.finish & MaterialMaps::Metallic) != 0, d.pack.width, d.pack.height) +
         ",\"grain\":" + sizes(d.mapped && d.pack.grain, d.pack.width, d.pack.height) + ",\"height\":null}";
    put(s, ",\"strength\":%.3f", double(d.strength));

    std::string flags, ignored;
    const auto flag = [&](bool on, const char *name) { if (on) flags += (flags.empty() ? "\"" : ",\"") + std::string(name) + "\""; };
    const auto ignore = [&](const char *what, const std::string &why) {
        ignored += std::string(ignored.empty() ? "" : ",") + "{\"what\":\"" + what + "\",\"why\":\"" + why + "\"}";
    };
    const bool cut = d.alpha_mode == 1;
    flag(cut, "cut-out"), flag(d.alpha_mode == 2, "clamped"), flag(d.blend, "see-through layer"), flag(d.layer, "layer with a material"), flag(d.transport, "transport");
    flag(d.bump, "game bump map"), flag(d.lod == 0, "far model"), flag(d.water, "water surface"), flag(d.sea, "sea"), flag(d.water_sheet, "water sheet"), flag(d.water_picture, "water picture");
    flag(!d.label.kind && !d.grid_known, "no label"), flag(!d.pack.open, "no pack"), flag(d.pack.open && d.pack.match == Facts::None, "no map in the pack"), flag(d.check, "Material Map Coverage on");
    // Why the draw takes no label and no grid (scenery_renderer.cpp's `labels`).
    const char *const no_labels = !d.reflections ? "Surface Reflections is off" : d.water ? "the water's surface takes no material" : d.water_sheet ? "a water sheet takes no material"
                                : d.blend && d.transport ? "a transport's see-through layer takes no material" : "the surface has no texture";
    if (found && !d.mapped)
        ignore("pack maps", cut ? "a cut-out takes no maps" : !(d.strength > 0) ? "Material Maps is at 0 %"
               : d.pack.state == Facts::Broken ? "the map's file is missing, broken or too large" : d.pack.state == Facts::Later ? "the map could not be loaded just now; it is tried again"
               : d.pack.state == Facts::Ready ? "the map came after this draw" : "the map is not on the graphics card yet");
    if (d.mapped) {
        const std::string by = d.pack.listed ? "the pack's xiris-finishes.bin" : "the pack's pack.ini";
        if (d.pack.channels & MaterialMaps::NoNormal) ignore("pack normal", by + " calls it a placeholder");
        if (!(d.pack.channels & MaterialMaps::Roughness)) ignore("pack roughness", by + " says it is only filler");
        else if (!(d.finish & MaterialMaps::Roughness)) ignore("pack roughness", no_labels);
        if (!(d.pack.channels & MaterialMaps::Metallic)) ignore("pack metal", d.pack.listed ? by + " does not name it" : "only a texture in xiris-finishes.bin brings metal");
        else if (!(d.finish & MaterialMaps::Metallic)) ignore("pack metal", no_labels);
        if (normal && d.bump && d.strength >= 1) ignore("game bump map", "the pack's normal map takes its place");
    }
    if (d.label.kind && !d.labels) ignore("label", no_labels);
    if (d.grid_known && !d.grid) ignore("grid", !d.labels ? no_labels : d.finish == 3 ? "the pack brings roughness and metal" : cut ? "a cut-out reads its grid only where that has metal" : "the grids are not on the graphics card yet");
    return s + ",\"flags\":[" + flags + "],\"ignored\":[" + ignored + "]";
}
void write_file(const wchar_t *name, const std::string &text) {
    static const std::wstring dir = [] { const std::string set = cfg("native.inspect_dir"); return set.empty() ? dll_dir() : material_folder(set); }();
    const std::wstring path = dir + L"\\" + name, fresh = path + L".new";   // (whole or not at all, for whoever reads it)
    FILE *f = _wfopen(fresh.c_str(), L"wb");
    const bool ok = f && fwrite(text.data(), 1, text.size(), f) == text.size();
    if (f) fclose(f);
    if (static bool said = false; (!ok || !MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) && !said) {
        said = true;
        log("native: material inspect: the answers could not be written (error %lu)", GetLastError());
    }
}
std::string legend(unsigned view) {
    std::string s = "{\"view\":\"" + std::string(kViews[view]) + "\",\"not_our_scenery\":[255,0,255]";
    switch (view) {
    case MaterialInspect::Normals: s += ",\"decode\":\"component = colour / 255 * 2 - 1\",\"red\":\"world x\",\"green\":\"world y (+ is down)\",\"blue\":\"world z\""; break;
    case MaterialInspect::Roughness: s += ",\"character\":[255,0,128],\"decode\":\"roughness = grey / 255\",\"0\":\"none resolved\""; break;
    case MaterialInspect::Metal: s += ",\"decode\":\"metal = grey / 255\""; break;
    case MaterialInspect::Relief: s += ",\"character\":[255,0,128],\"decode\":\"degrees between the smooth and the bent normal = grey / 255 * 90\""; break;
    case MaterialInspect::Class:
        s += ",\"grid_cells\":\"every other cell has 3/4 of the colour, rounded down\",\"kinds\":{";
        for (unsigned i = 0; i < 16; ++i) put(s, "%s\"%s\":[%u,%u,%u]", i ? "," : "", kInspectKinds[i], unsigned(kInspectColours[i][0]), unsigned(kInspectColours[i][1]), unsigned(kInspectColours[i][2]));
        s += "}"; break;
    case MaterialInspect::Source:
        s += ",\"character\":[255,0,128],\"hue\":{\"pack map\":\"green\",\"grid cell\":\"cyan\",\"label default\":\"blue\",\"fallback\":\"yellow\",\"no label\":\"red\"},"
             "\"brightness\":{\"pack normal map\":255,\"game bump map\":170,\"smooth\":85}"; break;
    default: break;
    }
    return s + "}";
}
bool pixels_of(const char *p, std::vector<std::pair<unsigned, unsigned>> &out) {
    std::vector<unsigned> n;
    for (;;) {
        while (*p == ' ') ++p;
        if (!*p) break;
        char *end;
        if (*p < '0' || *p > '9') return false;
        n.push_back(unsigned(strtoul(p, &end, 10)));
        if ((*end && *end != ' ') || n.back() > 32767) return false;
        p = end;
    }
    for (size_t i = 0; i + 1 < n.size(); i += 2) out.emplace_back(n[i], n[i + 1]);
    return !n.empty() && n.size() % 2 == 0;
}
} // namespace

MaterialInspect &material_inspect() {
    static MaterialInspect one;
    return one;
}
int material_inspect_command(const char *line) { return material_inspect().command(line); }

// ---- what is asked for -----------------------------------------------------------------------------------------------------
int MaterialInspect::command(const char *line) {
    while (*line == ' ') ++line;
    std::string say;
    {
        std::lock_guard<std::mutex> lock(wanted.mutex);
        if (!strcmp(line, "off")) wanted.pixels.clear(), wanted.lines.clear(), wanted.list = false, wanted.list_text.clear(), wanted.view = 0;
        else if (!strcmp(line, "list")) wanted.list = true;
        else if (!strncmp(line, "view ", 5)) {
            unsigned view = 0;
            while (view < Views && strcmp(line + 5, kViews[view])) ++view;
            if (view == Views) return 0;
            wanted.view = view;
            say = legend(view);
        } else {
            std::vector<std::pair<unsigned, unsigned>> more;
            if (!pixels_of(line, more)) return 0;
            for (const auto &p : more)
                if (std::find(wanted.pixels.begin(), wanted.pixels.end(), p) == wanted.pixels.end()) {
                    if (wanted.pixels.size() >= kPixels) return 0;
                    wanted.pixels.push_back(p), wanted.lines.emplace_back();
                }
        }
        ++wanted.serial;
    }
    if (!say.empty()) write_file(L"xiris-inspect-legend.json", say + "\n");
    return 1;
}

unsigned MaterialInspect::answer(const char *what, char *out, unsigned size) {
    std::string text;
    if (out && size) *out = 0;
    if (!what) return 0;
    if (!strcmp(what, "legend")) {
        std::lock_guard<std::mutex> lock(wanted.mutex);
        text = legend(wanted.view);
    } else {
        std::vector<std::pair<unsigned, unsigned>> one;
        const bool list = !strcmp(what, "list");
        if (!list && (!pixels_of(what, one) || one.size() != 1)) return 0;
        bool known = false;
        {
            std::lock_guard<std::mutex> lock(wanted.mutex);
            if (list) known = wanted.list, text = wanted.list_text;
            else if (const auto at = std::find(wanted.pixels.begin(), wanted.pixels.end(), one[0]); at != wanted.pixels.end())
                known = true, text = wanted.lines[size_t(at - wanted.pixels.begin())];
        }
        if (!known) command(what);
    }
    if (out && size) {
        const size_t n = (std::min)(text.size(), size_t(size) - 1);
        memcpy(out, text.data(), n);
        out[n] = 0;
    }
    return unsigned(text.size());
}

// ---- the scenery pass ------------------------------------------------------------------------------------------------------
bool MaterialInspect::make(Renderer &r, Picture &p, unsigned width, unsigned height, DXGI_FORMAT format, bool readable) {
    drop(r, p);
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = width, d.Height = height, d.DepthOrArraySize = d.MipLevels = 1;
    d.Format = format, d.SampleDesc.Count = 1, d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = format;
    p.state = D3D12_RESOURCE_STATE_RENDER_TARGET;
    if (FAILED(r.dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, p.state, &clear, IID_PPV_ARGS(&p.res)))) return false;
    p.rtv = r.rtv_cpu.alloc();
    if (readable) p.srv = r.srv_cpu.alloc();
    if (p.rtv == ~0u || (readable && p.srv == ~0u)) { drop(r, p); return false; }
    r.dev->CreateRenderTargetView(p.res, nullptr, r.rtv_cpu.at(p.rtv));
    if (readable) r.dev->CreateShaderResourceView(p.res, nullptr, r.srv_cpu.at(p.srv));
    return true;
}
void MaterialInspect::drop(Renderer &r, Picture &p) {
    if (p.rtv != ~0u) r.rtv_cpu.release(p.rtv);
    if (p.srv != ~0u) r.srv_cpu.release(p.srv);
    r.release_later(p.res);
    p = {};
}

bool MaterialInspect::begin(Renderer &r, unsigned width, unsigned height, const DirectX::XMFLOAT4X4 &view) {
    begun_ = false;
    if (failed_) return false;
    {
        std::lock_guard<std::mutex> lock(wanted.mutex);
        if (!wanted.any()) return false;
        const bool time = serial_done_ != wanted.serial || GetTickCount64() >= read_ms_ + 250;
        listing_ = wanted.list && time;
        due_ = listing_ || (!wanted.pixels.empty() && (time || wanted.view));   // (beside a view each frame: both of one picture)
        if (!due_ && !wanted.view) return false;
    }
    if (!told_[0].res || width != width_ || height != height_) {
        width_ = width, height_ = height;
        for (Picture &p : told_)
            if (!make(r, p, width, height, kFormat, true)) {
                failed_ = true;
                log("native: material inspect: no memory for its pictures (%ux%u); it stays off", width, height);
                return false;
            }
    }
    r.ensure_open();
    const float zero[4]{};
    for (Picture &p : told_) {
        r.transition(p.res, p.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
        r.list->ClearRenderTargetView(r.rtv_cpu.at(p.rtv), zero, 0, nullptr);
    }
    DirectX::XMStoreFloat4x4(&view_to_world_, DirectX::XMMatrixInverse(nullptr, DirectX::XMLoadFloat4x4(&view)));
    draws_.clear();
    number_ = r.frame;
    return begun_ = true;
}
void MaterialInspect::targets(Renderer &r, D3D12_CPU_DESCRIPTOR_HANDLE (&out)[kTargets]) {
    for (unsigned i = 0; i < kTargets; ++i) out[i] = r.rtv_cpu.at(told_[i].rtv);
}

// ---- the picture complete ----------------------------------------------------------------------------------------------------
bool MaterialInspect::pipelines(Renderer &r, DXGI_FORMAT window) {
    if (root_ && view_pso_ && pso_format_ == window) return true;
    const auto compile = [&](const char *entry, const char *target) { return r.shaders->compile(shader_text(), entry, target, "material_inspect", nullptr, D3DCOMPILE_OPTIMIZATION_LEVEL3); };
    if (!root_) {
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 7, 0, 0, 0};
        D3D12_ROOT_PARAMETER p[3]{};
        p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        p[1].DescriptorTable = {1, &range};
        p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
        const D3D12_ROOT_SIGNATURE_DESC desc{3, p, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> blob, error;
        if (FAILED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error)) ||
            FAILED(r.dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)))) return false;
        for (const bool counts : {false, true}) {
            ID3DBlob *cs = compile(counts ? "cs_count" : "cs_pixels", "cs_5_0");
            if (!cs) return false;
            D3D12_COMPUTE_PIPELINE_STATE_DESC c{};
            c.pRootSignature = root_.Get(), c.CS = {cs->GetBufferPointer(), cs->GetBufferSize()};
            if (FAILED(r.dev->CreateComputePipelineState(&c, IID_PPV_ARGS(&(counts ? count_pso_ : pixels_pso_))))) return false;
        }
        for (unsigned &v : frame_srv_)
            if ((v = r.srv_cpu.alloc()) == ~0u) return false;
    }
    ID3DBlob *vs = compile("vs_main", "vs_5_0"), *ps = compile("ps_view", "ps_5_0");
    if (!vs || !ps) return false;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC g{};
    g.pRootSignature = root_.Get(), g.SampleMask = UINT_MAX, g.SampleDesc.Count = 1;
    g.VS = {vs->GetBufferPointer(), vs->GetBufferSize()}, g.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    g.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID, g.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    g.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    g.NumRenderTargets = 1, g.RTVFormats[0] = window;
    g.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    r.release_later(view_pso_.Detach());
    pso_format_ = window;
    return SUCCEEDED(r.dev->CreateGraphicsPipelineState(&g, IID_PPV_ARGS(&view_pso_)));
}

bool MaterialInspect::buffers(Renderer &r, uint64_t bytes) {
    if (out_ && bytes_ >= bytes) return true;
    r.release_later(out_), r.release_later(read_);
    out_ = read_ = nullptr;
    bytes_ = bytes + 4096;
    D3D12_HEAP_PROPERTIES heap{};
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER, d.Width = bytes_, d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1, d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    const bool ok = SUCCEEDED(r.dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&read_)));
    heap.Type = D3D12_HEAP_TYPE_DEFAULT, d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    out_state_ = D3D12_RESOURCE_STATE_COMMON;
    return ok && SUCCEEDED(r.dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, out_state_, nullptr, IID_PPV_ARGS(&out_)));
}

void MaterialInspect::cut(Renderer &r, const Frame &f) {
    if (!begun_) return;
    begun_ = false;
    unsigned view;
    uint64_t serial;
    {
        std::lock_guard<std::mutex> lock(wanted.mutex);
        view = wanted.view, serial = wanted.serial, asked_ = wanted.pixels;
    }
    const uint64_t bytes = kCounts + (uint64_t(draws_.size()) + 1) * 8;
    if (!pipelines(r, f.window_format) || (due_ && !buffers(r, bytes))) {
        failed_ = true;
        log("native: material inspect: its shaders or buffers could not be made; it stays off");
        return;
    }
    if (view && (!view_.res || view_width_ != f.window_width || view_height_ != f.window_height || view_format_ != f.window_format)) {
        view_width_ = f.window_width, view_height_ = f.window_height, view_format_ = f.window_format;
        if (!make(r, view_, view_width_, view_height_, view_format_, false)) view = 0;
    }
    frame_ = f;
    Constants c{};
    c.size[0] = width_, c.size[1] = height_, c.window[0] = f.window_width, c.window[1] = f.window_height;
    c.count = unsigned(asked_.size()), c.view = view, c.depth_step = f.depth_step;
    c.lens[0] = f.projection[14], c.lens[1] = f.projection[11] * f.projection[10];   // (look_common.hlsli's view_w)
    c.view_to_world = view_to_world_;
    for (size_t i = 0; i < asked_.size(); ++i) {
        c.at[i][0] = (std::min)(unsigned((uint64_t(asked_[i].first) * 2 + 1) * width_ / (2 * uint64_t(f.window_width))), width_ - 1);
        c.at[i][1] = (std::min)(unsigned((uint64_t(asked_[i].second) * 2 + 1) * height_ / (2 * uint64_t(f.window_height))), height_ - 1);
    }
    // (Room first: a full ring ends the list, and what was bound with it.)
    const UploadAlloc empty = due_ ? r.upload(bytes, 16) : UploadAlloc{};
    const UploadAlloc constants = r.upload(sizeof c, 256);
    if (!constants.cpu || (due_ && !empty.cpu)) return;
    memcpy(constants.cpu, &c, sizeof c);
    r.ensure_open();
    const DXGI_FORMAT formats[3]{DXGI_FORMAT_R32G32_UINT, DXGI_FORMAT_R32G32_UINT, DXGI_FORMAT_R32_FLOAT};
    ID3D12Resource *const theirs[3]{f.surface, f.lamps, f.sun_depth};
    D3D12_CPU_DESCRIPTOR_HANDLE table[7];
    for (unsigned i = 0; i < 3; ++i) {
        r.transition(told_[i].res, told_[i].state, kReadable);
        table[i] = r.srv_cpu.at(told_[i].srv);
        D3D12_SHADER_RESOURCE_VIEW_DESC v{};
        v.Format = formats[i], v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING, v.Texture2D.MipLevels = 1;
        r.dev->CreateShaderResourceView(theirs[i], &v, r.srv_cpu.at(frame_srv_[i]));
        table[3 + i] = r.srv_cpu.at(frame_srv_[i]);
    }
    table[6] = f.depth;
    const D3D12_GPU_DESCRIPTOR_HANDLE views = r.gpu_srv_table(table, 7);
    auto *l = r.list;
    if (view) {
        r.transition(view_.res, view_.state, D3D12_RESOURCE_STATE_RENDER_TARGET);
        const D3D12_VIEWPORT viewport{0, 0, float(view_width_), float(view_height_), 0, 1};
        const D3D12_RECT scissor{0, 0, LONG(view_width_), LONG(view_height_)};
        const D3D12_CPU_DESCRIPTOR_HANDLE to = r.rtv_cpu.at(view_.rtv);
        l->SetGraphicsRootSignature(root_.Get());
        l->SetGraphicsRootConstantBufferView(0, constants.gpu);
        l->SetGraphicsRootDescriptorTable(1, views);
        l->SetPipelineState(view_pso_.Get());
        l->RSSetViewports(1, &viewport), l->RSSetScissorRects(1, &scissor);
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        l->OMSetRenderTargets(1, &to, FALSE, nullptr);
        l->DrawInstanced(3, 1, 0, 0);
        view_frame_ = r.frame;
    }
    if (!due_) return;
    memset(empty.cpu, 0, size_t(bytes));
    r.transition(out_, out_state_, D3D12_RESOURCE_STATE_COPY_DEST);
    l->CopyBufferRegion(out_, 0, empty.res, empty.offset, bytes);
    r.transition(out_, out_state_, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    l->SetComputeRootSignature(root_.Get());
    l->SetComputeRootConstantBufferView(0, constants.gpu);
    l->SetComputeRootDescriptorTable(1, views);
    l->SetComputeRootUnorderedAccessView(2, out_->GetGPUVirtualAddress());
    if (!asked_.empty()) l->SetPipelineState(pixels_pso_.Get()), l->Dispatch(1, 1, 1);
    if (listing_) l->SetPipelineState(count_pso_.Get()), l->Dispatch((width_ + 7) / 8, (height_ + 7) / 8, 1);
    r.transition(out_, out_state_, D3D12_RESOURCE_STATE_COPY_SOURCE);
    l->CopyBufferRegion(read_, 0, out_, 0, bytes);
    reading_ = true;
    serial_done_ = serial;
}

bool MaterialInspect::show(Renderer &r, Image &window) {
    if (view_frame_ != r.frame || !view_.res || !window.res) return false;
    const D3D12_RESOURCE_DESC d = window.res->GetDesc();
    if (d.Width != view_width_ || d.Height != view_height_ || d.Format != view_format_) return false;
    r.ensure_open();
    r.transition(view_.res, view_.state, D3D12_RESOURCE_STATE_COPY_SOURCE);
    r.transition(window.res, window.state, D3D12_RESOURCE_STATE_COPY_DEST);
    r.list->CopyResource(window.res, view_.res);
    return true;
}

// ---- the answers -----------------------------------------------------------------------------------------------------------
std::string MaterialInspect::pixel_line(const uint32_t *p, unsigned x, unsigned y) const {
    using namespace DirectX;
    const uint32_t *a = p, *b = p + 4, *c = p + 8, surface_w = p[12], surface = p[13], lamps = p[15], owner = p[18], source = p[19];
    static const char *const owners[] = {"none", "scenery", "cut-out", "character", "game", "sky"};
    static const char *const sources[] = {"pack map", "grid cell", "label default", "fallback", "no label"};
    static const char *const types[] = {"unknown", "labelled", "metal", "custom"};
    const unsigned rx = (std::min)(unsigned((uint64_t(x) * 2 + 1) * width_ / (2 * uint64_t(frame_.window_width))), width_ - 1);
    const unsigned ry = (std::min)(unsigned((uint64_t(y) * 2 + 1) * height_ / (2 * uint64_t(frame_.window_height))), height_ - 1);
    std::string s;
    if (x >= frame_.window_width || y >= frame_.window_height) {
        put(s, "{\"pixel\":[%u,%u],\"window\":[%u,%u],\"frame\":%llu,\"owner\":\"none\",\"why\":\"it lies outside the window\"}", x, y, frame_.window_width,
            frame_.window_height, static_cast<unsigned long long>(number_));
        return s;
    }
    put(s, "{\"pixel\":[%u,%u],\"window\":[%u,%u],\"render_pixel\":[%u,%u],\"render_size\":[%u,%u],\"frame\":%llu,\"owner\":\"%s\"", x, y, frame_.window_width,
        frame_.window_height, rx, ry, width_, height_, static_cast<unsigned long long>(number_), owners[(std::min)(owner, 5u)]);
    const XMMATRIX to_world = XMLoadFloat4x4(&view_to_world_);
    const auto world = [&](uint32_t q) {
        XMFLOAT3 n = unoct(q);
        XMStoreFloat3(&n, XMVector3Normalize(XMVector3TransformNormal(XMLoadFloat3(&n), to_world)));
        return triple(n, 4);
    };
    const auto half = [](uint32_t v) { return double(PackedVector::XMConvertHalfToFloat(PackedVector::HALF(v & 0xFFFF))); };
    const float *P = frame_.projection;
    float depth;
    memcpy(&depth, &p[17], 4);
    if (owner != 5 && P[0] != 0 && P[5] != 0 && P[11] != 0 && depth != P[11] * P[10]) {   // (as look_common.hlsli's point_at)
        float w = P[14] / (depth - P[11] * P[10]);
        if (owner == 1 || owner == 2) memcpy(&w, &surface_w, 4);
        const float nx = 2 * (float(rx) - frame_.jitter[0]) / float(width_) - 1, ny = 1 - 2 * (float(ry) - frame_.jitter[1]) / float(height_), z = P[11] * w;
        XMFLOAT3 at{(nx * w - z * P[8]) / P[0], (ny * w - z * P[9]) / P[5], z};
        XMStoreFloat3(&at, XMVector3TransformCoord(XMLoadFloat3(&at), to_world));
        s += ",\"world\":" + triple(at, 3);
    }
    if (owner == 3) {   // (its words alone: look_bounce.hlsl's truth_look reads them so)
        const bool shine = (lamps & 15) != 0;
        const unsigned kind = shine ? 13 : lamps >> 16 & 15;
        put(s, ",\"resolved\":{\"label\":\"%s\",\"kind\":%u,\"roughness\":null,\"metal\":%d,\"normal\":", kInspectKinds[kind], kind, int(shine || kind == 3 || kind == 4 || kind == 13));
        s += world(lamps) + ",\"source\":null},\"stored\":{\"type\":\"character\"";
        put(s, ",\"kind\":%u,\"shine\":%.4f,\"normal\":", lamps >> 16 & 15, (lamps & 15) * 4 / 255.);
        return s + world(lamps) + "}}";
    }
    if (owner < 1 || owner > 2 || !a[0] || a[0] > draws_.size()) return s + "}";
    const InspectDraw &d = draws_[a[0] - 1];
    const uint32_t w = a[1], type = w >> 4 & 3, metal = w >> 6 & 15, kind = w & 15;
    const bool cut = (w >> 30 & 1) != 0, layer = w >> 31 != 0;
    std::string grid = "null";
    if (w >> 12 & 1) grid.clear(), put(grid, "{\"tile\":%d,\"cell\":[%u,%u],\"cell_kind\":%u}", d.grid, w >> 14 & 31, w >> 19 & 31, w >> 24 & 15);
    s += "," + draw_fields(d, grid);
    put(s, ",\"origin\":[%.3f,%.3f,%.3f]", double(d.origin[0]), double(d.origin[1]), double(d.origin[2]));
    put(s, ",\"resolved\":{\"label\":\"%s\",\"kind\":%u,\"roughness\":", kInspectKinds[kind], kind);
    if (!type) s += "null,\"roughness_before_slope\":null";
    else if (cut) s += "0.3016,\"roughness_before_slope\":null";   // (19/63: look_bounce.hlsl's worn metal)
    else put(s, "%.5f,\"roughness_before_slope\":%.5f", (a[2] & 0xFFFF) / 65535., (a[2] >> 16) / 65535.);
    const bool pack = (b[3] >> 30 & 1) != 0, bump = b[3] >> 31 != 0;
    put(s, ",\"metal\":%.4f,\"normal\":", metal / 15.);
    s += world(b[0]) + ",\"normal_smooth\":" + world(b[1]) + ",\"normal_face\":" + world(b[2]) + ",\"normal_game_bump\":" + (bump ? world(c[0]) : "null");
    const XMFLOAT3 bent = unoct(b[0]), smooth = unoct(b[1]);
    if (pack) put(s, ",\"tilt\":[%.4f,%.4f]", half(c[2]), half(c[2] >> 16));
    else s += ",\"tilt\":null";
    const InspectDraw *solid = b[3] & 0x3FFFFFFF && (b[3] & 0x3FFFFFFF) <= draws_.size() ? &draws_[(b[3] & 0x3FFFFFFF) - 1] : nullptr;
    const char *const normal = pack ? (bump && solid && solid->strength < 1 ? "both" : "pack normal map") : bump ? "game bump map" : "smooth";
    put(s, ",\"relief_degrees\":%.2f,\"relief_depth\":null,\"source\":\"%s\",\"normal_source\":\"%s\",\"uv\":[%.4f,%.4f],\"under_water\":%s}",
        acos((std::min)(1., double(bent.x) * smooth.x + double(bent.y) * smooth.y + double(bent.z) * smooth.z)) * 57.29577951, sources[(std::min)(source, 4u)], normal,
        half(c[1]), half(c[1] >> 16), c[3] ? "true" : "false");
    // What the helper reads there.
    const unsigned finish = (surface & 15) | (surface >> 12 & 0xF0), kept = finish >> 6;
    if (cut) put(s, ",\"stored\":{\"roughness\":%s,\"type\":\"%s\",\"metal\":%d", lamps & 4 ? "0.3016" : "null", lamps & 4 ? "metal" : "unknown", lamps & 4 ? 1 : 0);
    else {
        put(s, ",\"stored\":{\"roughness\":%.4f,\"type\":\"%s\",\"metal\":%.4f", (finish & 63) / 63., types[kept],
            kept == 2 ? 1. : kept == 3 ? ((surface >> 4 & 3) | (surface >> 18 & 12)) / 15. : 0.);
    }
    s += ",\"normal\":" + (frame_.lamps ? world(lamps) : std::string("null")) + ",\"face\":" + world(surface) + ",\"agrees\":" + (surface == a[3] ? "true}" : "false}");
    if (layer && solid) {
        std::string model(solid->model, strnlen(solid->model, 16));
        while (!model.empty() && model.back() == ' ') model.pop_back();
        put(s, ",\"under\":{\"model\":%s,\"surface\":%u,\"identity\":\"%016llx\"}", quoted(model).c_str(), solid->surface, static_cast<unsigned long long>(solid->identity));
    }
    return s + "}";
}

std::string MaterialInspect::list_lines(const uint32_t *counts) const {
    struct Alike { unsigned placements = 0; uint64_t pixels = 0; uint32_t at = 0; bool seen = false; };
    std::map<std::string, Alike> all;
    for (size_t i = 0; i < draws_.size(); ++i) {
        const InspectDraw &d = draws_[i];
        std::string grid = "null";
        if (d.grid) grid.clear(), put(grid, "{\"tile\":%d}", d.grid);
        Alike &one = all[draw_fields(d, grid)];
        ++one.placements;
        one.pixels += counts[(i + 1) * 2];
        one.at = (std::max)(one.at, counts[(i + 1) * 2 + 1]);
        one.seen |= !d.blend || d.layer;
    }
    std::string text;
    for (const auto &[fields, one] : all) {
        put(text, "{\"frame\":%llu,", static_cast<unsigned long long>(number_));
        text += fields;
        put(text, ",\"placements\":%u,\"pixels\":", one.placements);
        if (one.seen) put(text, "%llu", static_cast<unsigned long long>(one.pixels)); else text += "null";
        if (one.pixels) {   // (the window pixel that shows this one of the render picture's)
            const uint64_t x = one.at >> 15 & 0xFFFF, y = one.at & 0x7FFF;
            put(text, ",\"at\":[%u,%u]}\n", unsigned((x * 2 + 1) * frame_.window_width / (2 * uint64_t(width_))), unsigned((y * 2 + 1) * frame_.window_height / (2 * uint64_t(height_))));
        } else text += ",\"at\":null}\n";
    }
    return text;
}

void MaterialInspect::finish(Renderer &r) {
    const uint64_t now = GetTickCount64();
    std::vector<std::string> lines;
    std::string list;
    bool any, none = false;
    {
        std::lock_guard<std::mutex> lock(wanted.mutex);
        any = wanted.any();
        if (any && !reading_ && (!wanted.pixels.empty() || wanted.list)) {
            // Asked for, and no picture of ours for a second: said, once a second.
            if (!seen_ms_) seen_ms_ = now;
            none = now >= seen_ms_ + 1000;
            asked_ = wanted.pixels;
        }
    }
    begun_ = false;
    if (!any) {
        if (told_[0].res || view_.res || out_) {
            for (Picture &p : told_) drop(r, p);
            drop(r, view_);
            r.release_later(out_), r.release_later(read_);
            out_ = read_ = nullptr, bytes_ = 0;
            std::vector<InspectDraw>().swap(draws_);
        }
        reading_ = failed_ = false;
        seen_ms_ = 0;
        return;
    }
    if (reading_) {
        reading_ = false;
        r.wait_idle();
        void *data = nullptr;
        const uint64_t bytes = kCounts + (uint64_t(draws_.size()) + 1) * 8;
        const D3D12_RANGE range{0, SIZE_T(bytes)}, nothing{0, 0};
        if (FAILED(read_->Map(0, &range, &data)) || !data) return;
        const auto *words = static_cast<const uint32_t *>(data);
        for (size_t i = 0; i < asked_.size(); ++i) lines.push_back(pixel_line(words + i * kPixelWords, asked_[i].first, asked_[i].second));
        if (listing_) list = list_lines(words + kCounts / 4);
        read_->Unmap(0, &nothing);
        seen_ms_ = GetTickCount64();
        if (listing_ || seen_ms_ >= read_ms_ + 250) read_ms_ = seen_ms_;
    } else if (none) {
        seen_ms_ = now;
        const char *const why = failed_ ? "the inspector could not make its pictures or shaders (xiris.log)"
                                        : "our scenery was not drawn with XIris's own light (no zone, Lighting Off, the headset, or the helper is not ready)";
        for (const auto &p : asked_) {
            std::string s;
            put(s, "{\"pixel\":[%u,%u],\"frame\":%llu,\"owner\":\"none\",\"why\":\"%s\"}", p.first, p.second, static_cast<unsigned long long>(r.frame), why);
            lines.push_back(s);
        }
    } else return;
    {
        std::lock_guard<std::mutex> lock(wanted.mutex);
        for (size_t i = 0; i < lines.size(); ++i)
            if (const auto at = std::find(wanted.pixels.begin(), wanted.pixels.end(), asked_[i]); at != wanted.pixels.end())
                wanted.lines[size_t(at - wanted.pixels.begin())] = lines[i];
        if (!list.empty() && wanted.list) wanted.list_text = list;
    }
    if (!lines.empty()) {
        std::string text;
        for (const auto &l : lines) text += l + "\n";
        write_file(L"xiris-inspect.json", text);
    }
    if (!list.empty()) write_file(L"xiris-inspect-list.json", list);
}

void MaterialInspect::release(Renderer &r) {
    for (Picture &p : told_) drop(r, p);
    drop(r, view_);
    r.release_later(out_), r.release_later(read_);
    for (unsigned v : frame_srv_) if (v != ~0u) r.srv_cpu.release(v);
    r.release_later(view_pso_.Detach()), r.release_later(pixels_pso_.Detach()), r.release_later(count_pso_.Detach());
    r.release_later(root_.Detach());
    *this = {};
}
} // namespace xi12::native

extern "C" __declspec(dllexport) unsigned __cdecl xi12_inspect(const char *what, char *out, unsigned size) {
    return xi12::native::material_inspect().answer(what, out, size);
}
