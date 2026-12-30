// The material pack on the GPU (material_maps.hpp).
#include "material_maps.hpp"
#include "native.hpp"
#include "xi.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string_view>

namespace xi12::native {
namespace {
struct Grid {
    uint64_t content_key;
    char cells[1025];   // rows of material IDs, in native texture order
    // Known at build time. The first cut-out used to scan every grid even with reflections off.
    bool metal = std::string_view(cells, 1024).find('3') != std::string_view::npos;
};
constexpr Grid grids[] = {
#include "material_grids.inc"
};
// Scenery roughness sets both the spread and the strength of a reflection. Dry stone takes a faint
// sheen. Polished floors use the ceramic label. Scenery metal has a broader highlight than shiny gear.
// Keep the metal cut-outs in look_bounce.hlsl at the same roughness as solid metal.
// Unknown, stone, wood, metal, sand, soil, snow, fabric, paper, vegetation, ice, ceramic, water.
static constexpr uint8_t roughness[] = {0, 97, 142, 77, 211, 223, 178, 235, 235, 197, 20, 48, 18};
// The grids lie in columns of 512 (32 cells a side each; scenery_renderer.cpp's ps_sun_own finds grid t at column
// t / 512, row t % 512): Direct3D 12's 16384 a side holds 512 columns of them.
constexpr UINT kGridColumn = 512;
constexpr UINT kGridColumns = UINT((std::size(grids) + kGridColumn - 1) / kGridColumn);
static_assert(kGridColumns * 32 <= D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION);
constexpr uint64_t kBudget = 24ull << 20;   // map bytes sent to the GPU in one frame (a zone's first frames spread over a few)
std::string narrow(const std::wstring &w) {
    std::string s;
    for (wchar_t c : w)
        s += c < 128 ? char(c) : '?';
    return s;
}
} // namespace

const std::wstring &material_pack_dir() {
    static const std::wstring dir = [] {
        const std::string set = cfg("native.material_pack");
        if (set.empty())
            return dll_dir() + L"\\materials";
        return material_folder(set);
    }();
    return dir;
}

// One table for the process. The DLL is pinned by crash_record::install before device setup.
// The pool callback owns no device or scene data, so releasing a device never waits for the disk.
static MaterialIndex labels, grid_sources;
static std::atomic<bool> labels_loaded{false};
static bool labels_ready = false;   // only the game thread uses the table after publishing it
static double label_read_ms;

static void CALLBACK read_labels(PTP_CALLBACK_INSTANCE, void *) {
    try {
        const auto dir = dll_dir();
        std::vector<uint8_t> bytes;
        const auto start = std::chrono::steady_clock::now();
        // The download's xiris folder, then beside d3d8.dll for builds and older installs.
        const bool loaded = material_read_file(dir + L"\\xiris\\material-labels.bin", bytes) ||
                            material_read_file(dir + L"\\material-labels.bin", bytes);
        if (loaded)
            labels.read(bytes, "XMLB");
        // A pack can identify the original picture for an upscale. Keep the same finish
        // at every Material Maps strength, even when the writer only supplied normals.
        if (material_read_file(material_pack_dir() + L"\\xiris-grids.bin", bytes))
            grid_sources.read(bytes, "XMGR");
        label_read_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    } catch (const std::bad_alloc &) {
        labels = {};
        grid_sources = {};
    }
    labels_loaded.store(true, std::memory_order_release);
}

void start_material_labels() {
    static const bool queued = TrySubmitThreadpoolCallback(read_labels, nullptr, nullptr) != FALSE;
    if (!queued) {
        log("native: could not start surface material label read");
        labels_ready = true;
    }
}

bool publish_material_labels() {
    if (labels_ready || !labels_loaded.load(std::memory_order_acquire)) return false;
    labels_ready = true;
    log("native: %zu surface material labels read_ms=%.2f", labels.content.size(), label_read_ms);
    if (!grid_sources.content.empty())
        log("native: %zu replacement textures linked to original material grids", grid_sources.content.size());
    return !labels.content.empty();
}

MaterialLabel material_label(uint64_t identity, const char (&model)[17]) {
    if (!identity || !labels_ready) return {};
    uint64_t kind;
    if (!labels.find_surface(identity, model, kind) || kind >= sizeof roughness) return {};
    return {uint8_t(kind), roughness[kind]};
}

// The key of its top level (material_key), worked out once for each time the game writes that level: false for none. The
// caller has seen that its CPU copy is there and on the GPU as written.
static bool image_key(Image &image, uint64_t &key) {
    if (!image.material_keyed) {
        const auto &top = image.shadow.front();
        image.material_keyed = material_key(uint32_t(image.format), top.data(), top.size(), image.width, image.height, image.material_content) ? 1 : 2;
    }
    key = image.material_content;
    return image.material_keyed == 1;
}

static int grid_tile(uint64_t key) {
    const auto found = std::lower_bound(std::begin(grids), std::end(grids), key,
        [](const Grid &grid, uint64_t k) { return grid.content_key < k; });
    return found != std::end(grids) && found->content_key == key ? int(found - std::begin(grids)) + 1 : 0;
}

int material_grid_tile(Image &image) {
    if (image.material_grid >= 0) return image.material_grid;
    if (!labels_ready || image.any_dirty || image.shadow.empty() || image.faces != 1) return 0;
    uint64_t key, original;
    image.material_grid = 0;
    if (image_key(image, key)) {
        image.material_grid = grid_tile(key);
        if (!image.material_grid && grid_sources.find(key, original))
            image.material_grid = grid_tile(original);
    }
    return image.material_grid;
}

uint32_t material_character(Image &image) {
    if (image.material_picture >= 0) return uint32_t(image.material_picture);
    // Leave the picture unidentified while loading so its first draw afterwards gets the finish.
    if (!labels_ready || image.any_dirty || image.shadow.empty() || image.faces != 1) return 0;
    uint64_t key, kind = 0;
    const bool keyed = image_key(image, key);
    int tile = material_grid_tile(image);
    if (!keyed || !labels.find(key, kind)) {
        // An upscale can name the original in XMGR. Otherwise XMLB links unambiguous
        // character texture identities to the original picture's content key.
        uint64_t original;
        if ((keyed && grid_sources.find(key, original)) ||
            (image.character_identity && labels.find(image.character_identity, original))) {
            labels.find(original, kind);
            if (!tile) tile = grid_tile(original);
        }
    }
    // Four bits, including the character shader's polished metal, leather and faces.
    image.material_picture = tile * 16 + (kind < 16 ? int(kind) : 0);
    return uint32_t(image.material_picture);
}

bool material_grid_has_metal(int tile) {
    return tile > 0 && size_t(tile) <= std::size(grids) && grids[tile - 1].metal;
}

void prepare_material_grids(Image &atlas, Device *device) {
    if (!atlas.res) {
        const UINT rows = UINT(std::min<size_t>(std::size(grids), kGridColumn));
        if (!atlas.create(device, kGridColumns * 32, rows * 32, 1, 1, 0, D3DFMT_A8L8, D3DPOOL_MANAGED, false))
            return;
        auto *pixels = atlas.shadow.front().data();
        for (size_t t = 0; t < std::size(grids); ++t)
            for (size_t i = 0; i < 1024; ++i) {
                const unsigned kind = grids[t].cells[i] - '0';
                const size_t x = t / kGridColumn * 32 + i % 32, y = t % kGridColumn * 32 + i / 32;
                uint8_t *pixel = pixels + (y * kGridColumns * 32 + x) * 2;
                pixel[0] = roughness[kind];
                pixel[1] = uint8_t(kind);
            }
    }
    atlas.upload_dirty(device);
    renderer_of(device).transition(atlas.res, atlas.state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void MaterialMaps::open(Renderer &r, const std::wstring &dir) {
    if (dir == dir_ && tried_ && (!open_again_ || GetTickCount64() < open_again_))
        return;
    close(r);
    dir_ = dir;
    tried_ = true;
    std::vector<uint8_t> file;
    bool again = false;
    if (!material_read_file(dir + L"\\index.bin", file, &again) || !index_.read(file)) {
        if (again)   // (no memory just now, or another program holds it)
            open_again_ = GetTickCount64() + 10000;
        log("native: material maps: no pack in %s (index.bin missing or unreadable)", narrow(dir.substr(dir.find_last_of(L"\\/") + 1)).c_str());
        return;
    }
    log("native: material maps: %zu textures indexed in %s", index_.content.size(), narrow(dir.substr(dir.find_last_of(L"\\/") + 1)).c_str());
    roughness_ = !material_read_file(dir + L"\\pack.ini", file) || material_pack_roughness(file);
    if (material_read_file(dir + L"\\xiris-finishes.bin", file) && finishes_.read(file, "XMFI"))
        log("native: material maps: %zu textures with individual channel selections", finishes_.content.size());
    if (material_read_file(dir + L"\\xiris-names.bin", file) && names_.read(file, "XMNM"))
        log("native: material maps: %zu texture names (for HD packs' textures)", names_.content.size());
    else
        log("native: material maps: no names file (xiris-names.bin): textures an HD pack replaced find no maps");
}

std::string MaterialMaps::state() const {
    if (!tried_)
        return "off";
    if (!ready())
        return "no material pack found in " + narrow(dir_);
    char s[256];
    snprintf(s, sizeof s, "Active: %u textures with maps (%u matched by name), %u without%s%s%s", known_, by_name_, unknown_,
             names_.content.empty() ? " (no name mapping file for HD packs)" : "", failed_ ? " (some maps could not be loaded)" : "",
             finishes_.content.empty() ? (roughness_ ? "" : "; using XIris roughness values because the pack has none") : "; includes custom surface finishes");
    return s;
}

void MaterialMaps::begin(Renderer &r, bool active) {
    spent_ = 0;
    frame_ = r.frame;
    now_ = GetTickCount64();
    ++pass_;
    const int publish = material_publish(frame_, active, published_, active_);
    MaterialReader::Read got;
    while (publish && (publish < 0 || spent_ < kBudget) && reader_.take(got)) {
        asked_.erase(got.key);
        MaterialFile mat;
        Map m;
        if (publish < 0)
            continue;   // (maps off: the file is let go)
        // Not had for a reason that may pass: asked again later, not every frame (MaterialRetry).
        const auto later = [&](const char *why) {
            retry_.failed(got.key, now_);
            if (!retry_said_)
                log("native: material maps: %s could not be loaded just now (%s); it is tried again later", narrow(material_path(dir_, got.key)).c_str(), why);
            retry_said_ = true;
        };
        if (!got.ok && got.again)
            later("no memory left, or another program holds the file");
        else if (!got.ok || !mat.read(got.file)) {
            bad_.insert(got.key);   // (the pack's file is missing or broken: textures that need it draw without)
            if (!failed_++)
                log("native: material maps: %s missing or unreadable (textures that need it draw without)", narrow(material_path(dir_, got.key)).c_str());
        } else if (!maps_.count(got.key)) {
            uint64_t selection;
            m.channels = roughness_ ? Roughness : 0;
            if (finishes_.find(got.key, selection) && selection <= 7)
                m.channels = unsigned(selection);
            if (!upload(r, mat, m)) {
                // (A file larger than the upload ring may never fit: that one is not tried again.)
                if (got.file.size() > r.upload_most())
                    bad_.insert(got.key);
                else
                    later("no room on the graphics card");
                continue;
            }
            retry_.done(got.key);
            m.used_ms = now_, m.used_pass = pass_;
            maps_.emplace(got.key, m);
            spent_ += got.file.size();
        }
    }
    if (now_ < swept_ + 10000)   // (by the clock: a game in the background at one frame a second sweeps as often)
        return;
    swept_ = now_;
    if (known_ + unknown_ != logged_) {   // (a few times a minute at most, when something changed)
        logged_ = known_ + unknown_;
        log("native: material maps: %u of our textures with maps (%u by their names), %u without, %zu maps on the GPU, %u unreadable; "
            "the last frame's %u draws: %u the game's bump pieces, %u cut-outs, %u without a texture; %u looks waited on a picture being written",
            known_, by_name_, unknown_, maps_.size(), failed_, census_[0], census_[1], census_[2], census_[3], waiting_);
    }
    waiting_ = 0;
    for (auto it = maps_.begin(); it != maps_.end();)
        if (material_unused(it->second.used_ms, now_, it->second.used_pass, pass_)) {
            drop(r, it->second);
            it = maps_.erase(it);
        } else
            ++it;
}

bool MaterialMaps::prepare(Renderer &r, Image &image, uint64_t identity, Views *views) {
    if (!ready() || image.material_state == 1)
        return false;
    if (image.material_state == 0) {
        // Keyed once its top level is on the GPU as written (a new texture's first frame goes without; Image::upload_dirty
        // asks again when the game writes that level anew).
        if (image.any_dirty || image.faces != 1 || image.shadow.empty()) {
            ++waiting_;
            return false;
        }
        uint64_t key = 0, map = 0;
        const bool by_picture = image_key(image, key) && index_.find(key, map);
        // (an HD pack's picture: the map of the game's own texture of that name)
        const bool by_name = !by_picture && identity && names_.find(identity, map);
        if (!by_picture && !by_name) {
            image.material_state = 1;
            ++unknown_;
            return false;
        }
        image.material_map = map;
        image.material_state = 2;
        ++known_;
        by_name_ += by_name;
    }
    auto found = maps_.find(image.material_map);
    if (found == maps_.end()) {
        if (bad_.count(image.material_map))
            image.material_state = 1;   // (the pack's file is missing, broken or too large: drawn without)
        else if (!views && !retry_.waits(image.material_map, now_) && asked_.insert(image.material_map).second)
            reader_.ask(image.material_map, material_path(dir_, image.material_map));
        return false;
    }
    found->second.used_ms = now_, found->second.used_pass = pass_;
    if (views) {
        const auto &m = found->second;
        views->normal = r.srv_cpu.at(m.srv[0]);
        views->finish = m.res[1] ? r.srv_cpu.at(m.srv[1]) : r.null_srv_2d;
        views->grain = m.res[2] ? r.srv_cpu.at(m.srv[2]) : r.null_srv_2d;
        views->channels = m.channels;
    }
    return true;
}

bool MaterialMaps::upload(Renderer &r, const MaterialFile &mat, Map &out) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = mat.width;
    desc.Height = mat.height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = UINT16(mat.levels);
    desc.Format = DXGI_FORMAT_BC5_UNORM;
    desc.SampleDesc.Count = 1;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT foot[16];
    UINT rows[16];
    UINT64 row_bytes[16], total = 0;
    r.dev->GetCopyableFootprints(&desc, 0, mat.levels, 0, foot, rows, row_bytes, &total);
    const uint8_t *layers[] = {mat.normal, (out.channels & (Roughness | Metallic)) ? mat.rough_metal : nullptr, mat.grain};
    for (unsigned i = 0; i < std::size(layers); ++i) {
        const uint8_t *src = layers[i];
        if (!src) continue;
        if (FAILED(r.dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                  IID_PPV_ARGS(&out.res[i])))) {
            drop(r, out);
            return false;
        }
        const UploadAlloc up = r.upload(total, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
        if (!up.cpu) {
            drop(r, out);
            return false;
        }
        r.ensure_open();   // (a large piece from a full ring ended the list: the copies go in a new one)
        for (uint32_t l = 0; l < mat.levels; ++l) {
            const size_t line = size_t(((mat.width >> l) + 3) / 4) * 16;
            for (UINT y = 0; y < rows[l]; ++y)
                memcpy(up.cpu + foot[l].Offset + UINT64(foot[l].Footprint.RowPitch) * y, src + line * y, line);
            src += MaterialFile::level_bytes(mat.width >> l, mat.height >> l);
            D3D12_TEXTURE_COPY_LOCATION to{}, from{};
            to.pResource = out.res[i];
            to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            to.SubresourceIndex = l;
            from.pResource = up.res;
            from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            from.PlacedFootprint = foot[l];
            from.PlacedFootprint.Offset += up.offset;
            r.list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        }
        D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COPY_DEST;
        r.transition(out.res[i], state, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        out.srv[i] = r.srv_cpu.alloc();
        if (out.srv[i] == ~0u) {
            drop(r, out);
            return false;
        }
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_BC5_UNORM;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels = mat.levels;
        r.dev->CreateShaderResourceView(out.res[i], &view, r.srv_cpu.at(out.srv[i]));
    }
    return true;
}

void MaterialMaps::drop(Renderer &r, Map &m) {
    for (unsigned i = 0; i < std::size(m.res); ++i) {
        if (m.srv[i] != ~0u)
            r.srv_cpu.release(m.srv[i]);
        r.release_later(m.res[i]);
        m.res[i] = nullptr;
        m.srv[i] = ~0u;
    }
}

void MaterialMaps::close(Renderer &r) {
    reader_.stop();
    asked_.clear();
    bad_.clear();
    retry_.clear();
    retry_said_ = false;
    open_again_ = 0;
    for (auto &[key, m] : maps_)
        drop(r, m);
    maps_.clear();
    index_ = {};
    names_ = {};
    finishes_ = {};
    tried_ = false, roughness_ = true;
    known_ = by_name_ = unknown_ = failed_ = logged_ = 0;
}
} // namespace xi12::native
