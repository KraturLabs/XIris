// The material pack on the GPU (material_maps.hpp).
#include "material_maps.hpp"
#include "material_reload.hpp"
#include "native.hpp"
#include "xi.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace xi12::native {
namespace {
constexpr MaterialGrid built_grids[] = {
#include "material_grids.inc"
};
// The grids in use: the compiled-in ones (and in a developer's build a file's in their place, material_reload.cpp).
struct GridTable {
    const MaterialGrid *first;
    size_t count;
    constexpr const MaterialGrid *begin() const { return first; }
    constexpr const MaterialGrid *end() const { return first + count; }
    constexpr const MaterialGrid &operator[](size_t i) const { return first[i]; }
};
#ifdef XI12_SHADER_RELOAD
GridTable grids{built_grids, std::size(built_grids)};
#else
constexpr GridTable grids{built_grids, std::size(built_grids)};
#endif
static_assert(std::size(built_grids) <= kMaterialGridsMost);
// Scenery roughness sets both the spread and the strength of a reflection. Dry stone takes a faint
// sheen. Polished floors use the ceramic label. Scenery metal has a broader highlight than shiny gear.
// Keep the metal cut-outs in look_bounce.hlsl at the same roughness as solid metal.
// Unknown, stone, wood, metal, sand, soil, snow, fabric, paper, vegetation, ice, ceramic, water.
// On characters sand, soil, snow and water mean mail, rough hide, silk and polished leather (look_bounce.hlsl's
// kCharacterRough has their roughness).
static constexpr uint8_t roughness[kMaterialKinds] = {0, 97, 142, 77, 211, 223, 178, 235, 235, 197, 20, 48, 18};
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
static MaterialGridTiles grid_tiles;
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
        grid_tiles = material_grid_tiles(grids.first, grids.count);
        label_read_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    } catch (const std::bad_alloc &) {
        labels = {};
        grid_sources = {};
        grid_tiles = {};
    }
    labels_loaded.store(true, std::memory_order_release);
}

void start_material_labels() {
#ifdef XI12_SHADER_RELOAD
    static const bool watching = [] {   // (before the first read: a file changed after it is a change)
        const std::string set = cfg("native.material_reload");
        material_reload().start(dll_dir(), set.empty() ? dll_dir() + L"\\xiris\\materials-live" : material_folder(set), material_pack_dir());
        return true;
    }();
    (void)watching;
#endif
    static const bool queued = TrySubmitThreadpoolCallback(read_labels, nullptr, nullptr) != FALSE;
    if (!queued) {
        log("native: could not start surface material label read");
        grid_tiles = material_grid_tiles(grids.first, grids.count);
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
    const auto found = std::lower_bound(grids.begin(), grids.end(), key,
        [](const MaterialGrid &grid, uint64_t k) { return grid.content_key < k; });
    const size_t at = size_t(found - grids.begin());
    return at < grid_tiles.tile.size() && found->content_key == key ? int(grid_tiles.tile[at]) + 1 : 0;
}

#ifdef XI12_SHADER_RELOAD
static uint32_t material_data = 0;   // +1 each time the material data changed: what a picture was found to be is then old
static void still_known(Image &image) {
    if (image.material_data == material_data) return;
    image.material_data = material_data;
    image.material_state = 0;
    image.material_grid = image.material_picture = -1;
}
#else
static void still_known(Image &) {}
#endif

int material_grid_tile(Image &image) {
    still_known(image);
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
    still_known(image);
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
    return tile > 0 && size_t(tile) <= grid_tiles.first.size() && grids[grid_tiles.first[tile - 1]].metal;
}

void prepare_material_grids(Image &atlas, Device *device) {
    if (!atlas.res) {
        const size_t count = labels_ready ? grid_tiles.first.size() : 0;   // (none yet: made once they are read)
        const UINT rows = UINT((std::min)(count, kMaterialGridColumn)), columns = UINT((count + kMaterialGridColumn - 1) / kMaterialGridColumn);
        if (!count) return;
        if (!atlas.create(device, columns * 32, rows * 32, 1, 1, 0, D3DFMT_A8L8, D3DPOOL_MANAGED, false))
            return;
        auto *pixels = atlas.shadow.front().data();
        for (size_t t = 0; t < count; ++t)
            for (size_t i = 0; i < 1024; ++i) {
                const unsigned kind = grids[grid_tiles.first[t]].cells[i] - '0';
                const size_t x = t / kMaterialGridColumn * 32 + i % 32, y = t % kMaterialGridColumn * 32 + i / 32;
                uint8_t *pixel = pixels + (y * columns * 32 + x) * 2;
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
        if (publish < 0) {   // (maps off: the file is let go)
#ifdef XI12_SHADER_RELOAD
            if (const auto old = maps_.find(got.key); old != maps_.end()) drop(r, old->second), maps_.erase(old);   // (it was read because it changed)
#endif
            continue;
        }
        // Not had for a reason that may pass: asked again later, not every frame (MaterialRetry).
        const auto later = [&](const char *why) {
            retry_.failed(got.key, now_);
            if (!retry_said_)
                log("native: material maps: %s could not be loaded just now (%s); it is tried again later", narrow(material_path(dir_, got.key)).c_str(), why);
            retry_said_ = true;
        };
#ifdef XI12_SHADER_RELOAD
        const auto old = maps_.find(got.key);
        const auto file = [&] { return narrow(material_path(L"maps", got.key).substr(10)); };
        if (old != maps_.end()) {   // a map in use whose file changed: the old one until the new one is there
            m.channels = channels_of(got.key);
            const bool whole = got.ok && mat.read(got.file);
            if (whole && upload(r, mat, m)) {
                m.used_ms = old->second.used_ms, m.used_pass = old->second.used_pass;
                drop(r, old->second);
                old->second = m;
                spent_ += got.file.size();
                material_reload().map(file(), nullptr);
                log("native: material reload: %s in place at frame %llu", file().c_str(), static_cast<unsigned long long>(frame_));
            } else if (whole || got.again) {
                if (!whole || got.file.size() <= r.upload_most())
                    watched_[watched_at_[got.key]].used = ~0ull;   // (no room or no memory just now: read again)
                else
                    material_reload().map(file(), "it is too large for the graphics card's upload memory");
            } else
                material_reload().map(file(), "missing or broken");
            continue;
        }
#endif
        if (!got.ok && got.again)
            later("no memory left, or another program holds the file");
        else if (!got.ok || !mat.read(got.file)) {
            bad_.insert(got.key);   // (the pack's file is missing or broken: textures that need it draw without)
#ifdef XI12_SHADER_RELOAD
            material_reload().map(file(), "missing or broken");
#endif
            if (!failed_++)
                log("native: material maps: %s missing or unreadable (textures that need it draw without)", narrow(material_path(dir_, got.key)).c_str());
        } else if (!maps_.count(got.key)) {
            m.channels = channels_of(got.key);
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
#ifdef XI12_SHADER_RELOAD
            material_reload().map(file(), nullptr);
#endif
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

// Which channels of a map are the author's: its own entry, else what pack.ini says of the pack.
unsigned MaterialMaps::channels_of(uint64_t key) const {
    uint64_t selection;
    return finishes_.find(key, selection) && selection <= 7 ? unsigned(selection) : roughness_ ? unsigned(Roughness) : 0u;
}

bool MaterialMaps::prepare(Renderer &r, Image &image, uint64_t identity, Views *views) {
    still_known(image);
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
        else if (!views && !retry_.waits(image.material_map, now_) && asked_.insert(image.material_map).second) {
#ifdef XI12_SHADER_RELOAD
            watch_map(image.material_map);
#endif
            reader_.ask(image.material_map, material_path(dir_, image.material_map));
        }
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
#ifdef XI12_SHADER_RELOAD
    watched_.clear();
    watched_at_.clear();
    watch_next_ = 0;
#endif
    tried_ = false, roughness_ = true;
    known_ = by_name_ = unknown_ = failed_ = logged_ = 0;
}

#ifdef XI12_SHADER_RELOAD
// ---- live reload, for developers (material_reload.cpp) ---------------------------------------------------------------------
void MaterialMaps::watch_map(uint64_t key) {
    if (!material_reload().on())
        return;
    const uint64_t stamp = file_stamp(material_path(dir_, key));   // (before it is read: a change after it is a change)
    const auto [at, added] = watched_at_.emplace(key, watched_.size());
    if (added)
        watched_.push_back({key, stamp, stamp});
    else
        watched_[at->second].seen = watched_[at->second].used = stamp;
}

void MaterialMaps::watch() {
    if (watched_.empty())
        return;
    // Two looks at one file lie a tenth of a second apart at least (still for one look: whoever writes it is done).
    const uint64_t now = GetTickCount64();
    if (!watch_next_) {
        if (now < watch_round_ + 100)
            return;
        watch_round_ = now;
    }
    for (int i = 0; i < 64 && watch_next_ < watched_.size(); ++i, ++watch_next_) {
        Watched &w = watched_[watch_next_];
        FileWatch look{w.seen, w.used};
        const std::wstring path = material_path(dir_, w.key);
        const uint64_t stamp = file_stamp(path);
        const bool changed = look.look(stamp);
        w.seen = look.seen;
        if (!changed || !asked_.insert(w.key).second)   // (asked for already: at a later look)
            continue;
        w.used = stamp;
        if (bad_.erase(w.key))
            ++material_data;   // (its textures were given up: looked up again)
        retry_.done(w.key);
        reader_.ask(w.key, path);
    }
    if (watch_next_ >= watched_.size())
        watch_next_ = 0;
}

void MaterialMaps::take(MaterialIndex &&index, MaterialIndex &&names, MaterialIndex &&finishes, bool roughness) {
    if (!tried_)   // (not opened yet: open reads the files as they are then)
        return;
    index_ = std::move(index), names_ = std::move(names), finishes_ = std::move(finishes);
    roughness_ = roughness;
    open_again_ = 0;
    bad_.clear();
    retry_.clear();
    known_ = by_name_ = unknown_ = failed_ = logged_ = 0;
    // The maps on the card stay theirs, each by its key. One whose channels are others now is read again.
    for (const auto &[key, m] : maps_)
        if (const auto at = watched_at_.find(key); at != watched_at_.end() && m.channels != channels_of(key))
            watched_[at->second].used = ~0ull;
}

// ---- what was decided, for the inspector (material_inspect.cpp) --------------------------------------------------------------
MaterialMaps::Facts MaterialMaps::facts(Image &image, uint64_t identity) const {
    Facts f;
    f.open = ready();
    if (!image.any_dirty && image.faces == 1 && !image.shadow.empty())
        f.keyed = image_key(image, f.content);
    if (!f.open || (!f.keyed && !identity))
        return f;
    f.match = f.keyed && index_.find(f.content, f.map) ? Facts::Picture : identity && names_.find(identity, f.map) ? Facts::Name : Facts::None;
    if (f.match == Facts::None)
        return f;
    uint64_t selection;
    f.channels = channels_of(f.map);
    f.listed = finishes_.find(f.map, selection) && selection <= 7;
    if (const auto m = maps_.find(f.map); m != maps_.end()) {
        const D3D12_RESOURCE_DESC d = m->second.res[0]->GetDesc();
        f.state = Facts::Ready;
        f.channels = m->second.channels;
        f.width = unsigned(d.Width), f.height = d.Height;
        f.finish = m->second.res[1] != nullptr, f.grain = m->second.res[2] != nullptr;
    } else
        f.state = bad_.count(f.map) ? Facts::Broken : retry_.waits(f.map, now_) ? Facts::Later : asked_.count(f.map) ? Facts::Waiting : Facts::Absent;
    return f;
}

unsigned material_label_from(uint64_t identity, const char (&model)[17]) {
    uint64_t kind, general;
    if (!identity || !labels_ready || !labels.find_surface(identity, model, kind))
        return 0;
    // (An entry of the texture's own that says the same is told as that one.)
    return labels.find(identity, general) && general == kind ? 1 : 2;
}

// How many entries of one table the other has not, or has otherwise.
static size_t changed_entries(const MaterialIndex &a, const MaterialIndex &b) {
    size_t n = 0, i = 0, j = 0;
    while (i < a.content.size() || j < b.content.size())
        if (j == b.content.size() || (i < a.content.size() && a.content[i] < b.content[j])) ++n, ++i;
        else if (i == a.content.size() || b.content[j] < a.content[i]) ++n, ++j;
        else n += a.map[i++] != b.map[j++];
    return n;
}
static size_t changed_entries(const GridTable &a, const GridTable &b) {
    size_t n = 0, i = 0, j = 0;
    while (i < a.count || j < b.count)
        if (j == b.count || (i < a.count && a[i].content_key < b[j].content_key)) ++n, ++i;
        else if (i == a.count || b[j].content_key < a[i].content_key) ++n, ++j;
        else n += std::memcmp(a[i++].cells, b[j++].cells, 1024) != 0;
    return n;
}

unsigned take_material_changes(MaterialMaps &maps, uint64_t frame) {
    if (!labels_ready)   // (the first read is still under way)
        return 0;
    MaterialReload::Fresh fresh;
    const bool any = material_reload().poll(fresh);
    maps.watch();
    if (!any)
        return 0;
    static std::vector<MaterialGrid> file_grids;
    const auto say = [&](const char *what, size_t count, size_t changed) {
        log("native: material reload: %s in place at frame %llu: %zu entries, %zu changed", what, static_cast<unsigned long long>(frame), count, changed);
    };
    if (fresh.labels) {
        say("material-labels.bin", fresh.label_table.content.size(), changed_entries(labels, fresh.label_table));
        labels = std::move(fresh.label_table);
    }
    if (fresh.grids) {
        const bool own = !fresh.grid_table.empty();
        const GridTable now = own ? GridTable{fresh.grid_table.data(), fresh.grid_table.size()} : GridTable{built_grids, std::size(built_grids)};
        say(own ? "material_grids.inc" : "the compiled-in grids", now.count, changed_entries(grids, now));
        file_grids.swap(fresh.grid_table);   // (its memory, and `now` with it, stays where it is)
        grids = now;
        grid_tiles = material_grid_tiles(grids.first, grids.count);
    }
    if (fresh.pack) {
        say("the material pack", fresh.pack_tables.index.content.size(), changed_entries(maps.index(), fresh.pack_tables.index));
        grid_sources = std::move(fresh.pack_tables.grids);
        maps.take(std::move(fresh.pack_tables.index), std::move(fresh.pack_tables.names), std::move(fresh.pack_tables.finishes), fresh.pack_tables.roughness);
    }
    ++material_data;
    return (fresh.labels ? 1u : 0u) | (fresh.grids ? 2u : 0u) | (fresh.pack ? 4u : 0u);
}

std::string material_drawn_line(const char (&model)[17], unsigned surface, uint64_t identity, const Image &image, MaterialLabel label) {
    if (image.material_keyed != 1)
        return {};
    const uint64_t picture = image.material_content;
    uint64_t original = picture;
    int tile = grid_tile(picture);
    if (!tile && grid_sources.find(picture, original))
        tile = grid_tile(original);
    char line[160];
    snprintf(line, sizeof line, "%.16s\t%u\t%016llx\t%016llx\t%016llx\t%u\t%s\n", model, surface, static_cast<unsigned long long>(identity),
             static_cast<unsigned long long>(picture), static_cast<unsigned long long>(original), unsigned(label.kind), tile ? "grid" : "-");
    return line;
}
#endif
} // namespace xi12::native
