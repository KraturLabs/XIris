// The material pack's keys, index and map files (src/native/material_pack.cpp), offline. The keys were checked against
// Vana Client's own (a Python copy of dat/zone.rs content_key found 17 080 retail textures in the pack's index).
#include "material_maps.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>
using namespace xi12::native;
unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
constexpr uint32_t kDxt1 = 0x31545844, kDxt3 = 0x33545844, kArgb = 21;
void put32(std::vector<uint8_t> &b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
void put64(std::vector<uint8_t> &b, uint64_t v) { for (int i = 0; i < 8; ++i) b.push_back(uint8_t(v >> (8 * i))); }
} // namespace

int main() {
    // Keys, as Vana Client makes them.
    uint8_t blocks[16];
    for (int i = 0; i < 16; ++i)
        blocks[i] = uint8_t(i);
    uint64_t key = 0;
    CHECK(material_key(kDxt1, blocks, 16, 8, 4, key) && key == 0x55796e3da1239bd4ull);   // two DXT1 blocks
    const uint8_t dxt3[16] = {0x12, 0x34, 0x8F, 0xF8, 0x00, 0x77, 0x9A, 0xFF, 1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(material_key(kDxt3, dxt3, 16, 4, 4, key) && key == 0x5a10ec531c280958ull);     // its alpha doubled (and capped)
    CHECK(!material_key(kDxt1, blocks, 15, 8, 4, key));    // fewer bytes than its blocks
    CHECK(!material_key(kArgb, blocks, 16, 2, 2, key));    // a format the pack is not keyed by here
    CHECK(material_key(kDxt1, blocks, 16, 4, 4, key) && key != 0x55796e3da1239bd4ull);   // the size is in the key

    // The index: sorted pairs, found by content key.
    std::vector<uint8_t> index{'V', 'M', 'I', 'X'};
    put32(index, 3);
    for (uint64_t k : {5ull, 9ull, 0xFFFFFFFFFFFFFFF0ull}) put64(index, k), put64(index, k * 2 + 1);
    MaterialIndex ix;
    uint64_t map = 0;
    CHECK(ix.read(index) && ix.content.size() == 3);
    CHECK(ix.find(9, map) && map == 19);
    CHECK(ix.find(0xFFFFFFFFFFFFFFF0ull, map) && map == 0xFFFFFFFFFFFFFFF0ull * 2 + 1);
    CHECK(!ix.find(6, map) && !ix.find(0, map));
    std::vector<uint8_t> unsorted = index;
    std::memcpy(unsorted.data() + 8, unsorted.data() + 24, 8);   // the first key made equal to the second
    CHECK(!ix.read(unsorted));
    index.pop_back();
    CHECK(!ix.read(index));   // cut short
    // Our names file: the same pairs under its own mark, read only as such.
    std::vector<uint8_t> names{'X', 'M', 'N', 'M'};
    put32(names, 1);
    put64(names, 0x1234), put64(names, 77);
    CHECK(!ix.read(names) && ix.read(names, "XMNM") && ix.find(0x1234, map) && map == 77);

    // A specific piece takes precedence. Another model using the same texture takes the texture's class.
    std::vector<uint8_t> labels{'X', 'M', 'L', 'B'};
    put32(labels, 2);
    put64(labels, 0x1234), put64(labels, 1);
    put64(labels, 0x137c37988b5ec8a2ull), put64(labels, 3);
    CHECK(ix.read(labels, "XMLB"));
    CHECK(ix.find_surface(0x1234, "fixture         ", map) && map == 3);
    CHECK(ix.find_surface(0x1234, "another         ", map) && map == 1);
    CHECK(!ix.find_surface(0x5678, "fixture         ", map));

    // A map file: 8 x 8 with two levels (8 x 8, 4 x 4): 4 + 1 blocks of 16 bytes for each map.
    std::vector<uint8_t> vmat{'V', 'M', 'A', 'T'};
    for (uint32_t v : {1u, 8u, 8u, 2u}) put32(vmat, v);
    for (int i = 0; i < 2 * 5 * 16; ++i) vmat.push_back(uint8_t(i));
    MaterialFile f;
    CHECK(f.read(vmat) && f.width == 8 && f.levels == 2 && f.chain == 80);
    CHECK(f.normal == vmat.data() + 20 && f.rough_metal == vmat.data() + 100 && f.rough_metal[0] == 80);
    CHECK(!f.grain);
    auto ground = vmat;
    ground.insert(ground.end(), 80, 128);
    ground.insert(ground.end(), {'G','R','N','1'});
    CHECK(f.read(ground) && f.grain == ground.data() + 180 && f.rough_metal[0] == 80);
    ground.pop_back();
    CHECK(f.read(ground) && !f.grain);   // a partial extension still has a usable normal map
    vmat[16] = 3;   // a third level would be 2 x 2: under the 4 texels a side the pack keeps
    CHECK(!f.read(vmat));
    vmat[16] = 2;
    vmat.pop_back();
    CHECK(!f.read(vmat));   // cut short
    // 20 bytes that say 65536 x 65536: in the 32-bit game that level's size wraps to 0, so only the side limit refuses it.
    std::vector<uint8_t> huge{'V', 'M', 'A', 'T'};
    for (uint32_t v : {1u, 65536u, 65536u, 1u}) put32(huge, v);
    CHECK(!f.read(huge));
    CHECK(material_path(L"C:\\pack", 0x12ab00ull << 40) == L"C:\\pack\\maps\\12\\12ab000000000000.vmat");

    // pack.ini: only `roughness = none` leaves the pack's roughness out (Texture Foundry's line); no file, another value,
    // a comment line, an unknown key or a key that only starts the same keep it.
    const auto ini = [](const char *text) { return std::vector<uint8_t>(text, text + std::strlen(text)); };
    CHECK(material_pack_roughness({}));
    CHECK(!material_pack_roughness(ini("; What this pack's maps hold besides normals (Texture Foundry). none: XIris keeps its own.\r\n"
                                       "roughness = none\r\n")));
    CHECK(!material_pack_roughness(ini("\xEF\xBB\xBFRoughness=None ; hand-written")));   // (a UTF-8 mark, case, a comment after)
    CHECK(!material_pack_roughness(ini("metal = none\nroughness\t=\tnone")));         // (no line end at the end)
    CHECK(material_pack_roughness(ini("roughness = full")) && material_pack_roughness(ini("roughness = ")));
    CHECK(material_pack_roughness(ini("; roughness = none\n# roughness = none\nroughnesses = none\nroughness none")));
    CHECK(material_pack_roughness(ini("roughness = none\nroughness = full")));   // (the last line wins)

    // Publishing the reader's files: once a frame, by its first pass with maps (VR's second eye takes the same maps and no
    // second budget); a flat view drawn without maps before the eyes keeps them; off since before the last frame, let go.
    {
        uint64_t published = ~0ull, last_active = 0;
        CHECK(material_publish(10, true, published, last_active) == 1);    // frame 10: the left eye
        CHECK(material_publish(10, true, published, last_active) == 0);    // ... the right eye
        CHECK(material_publish(11, false, published, last_active) == 0);   // frame 11: the flat view, without maps
        CHECK(material_publish(11, true, published, last_active) == 1);    // ... then the eyes
        CHECK(material_publish(11, true, published, last_active) == 0);
        CHECK(material_publish(12, false, published, last_active) == 0);   // maps turned off: kept for a frame
        CHECK(material_publish(13, false, published, last_active) == -1);  // ... then let go, every frame
        CHECK(material_publish(500, false, published, last_active) == -1);
        CHECK(material_publish(501, true, published, last_active) == 1);   // back on
    }

    // Letting go of maps nothing needs: after a minute by the clock at any speed, and never on a window's first frames
    // back from a long pause.
    CHECK(!material_unused(5000, 64999, 10, 69) && material_unused(5000, 65000, 10, 70));   // 1 FPS: a minute, not an hour
    CHECK(!material_unused(5000, 35000, 10, 1810));     // 60 FPS: half a minute
    CHECK(material_unused(5000, 65000, 10, 3610));      // ... a minute
    CHECK(!material_unused(5000, 3605000, 10, 11));     // an hour minimised, then its first frame back: kept
    CHECK(!material_unused(5000, 3605000, 10, 69) && material_unused(5000, 3606000, 10, 70));   // ... still unneeded: let go

    // The pack's folder from xiris.ini: the same folder saved as UTF-8 and in Windows' own code page, slashes at its end
    // dropped.
    {
        const std::wstring folder = L"C:\\caf\u00e9\\pack";
        CHECK(material_folder("C:\\caf\xC3\xA9\\pack") == folder);
        CHECK(material_folder("C:\\caf\xC3\xA9\\pack\\/") == folder);
        CHECK(material_folder("D:/materials") == L"D:/materials" && material_folder("").empty());
        if (GetACP() != CP_UTF8) {
            char ansi[64]{};
            BOOL lost = FALSE;
            const int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, folder.c_str(), -1, ansi, int(sizeof ansi), nullptr, &lost);
            if (n && !lost)   // (a code page without the letter cannot name the folder)
                CHECK(material_folder(ansi) == folder);
        }
    }

    // The reader thread: a good file, a broken one and a missing one come back in the order asked, each marked as it
    // is; stop() drops what is asked and read, and the next ask starts the thread again.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "xiris-material-reader-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto put_file = [&](const char *name, const std::vector<uint8_t> &bytes) {
        std::ofstream(dir / name, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
    };
    vmat.push_back(159);   // (whole again)
    CHECK(f.read(vmat));
    put_file("good.vmat", vmat);
    put_file("broken.vmat", huge);
    {
        MaterialReader reader;
        MaterialReader::Read r;
        CHECK(!reader.take(r));
        for (int round = 0; round < 2; ++round) {
            reader.ask(1, (dir / "good.vmat").wstring());
            reader.ask(2, (dir / "broken.vmat").wstring());
            reader.ask(3, (dir / "missing.vmat").wstring());
            std::vector<MaterialReader::Read> got;
            for (int tries = 0; got.size() < 3 && tries < 5000; ++tries)
                if (reader.take(r))
                    got.push_back(std::move(r));
                else
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            CHECK(got.size() == 3 && got[0].key == 1 && got[0].ok && got[0].file == vmat);
            CHECK(got[1].key == 2 && !got[1].ok && got[2].key == 3 && !got[2].ok);
            CHECK(!reader.take(r));
            reader.stop();
        }
        reader.ask(4, (dir / "good.vmat").wstring());
        reader.stop();
        CHECK(!reader.take(r));
        reader.ask(5, (dir / "good.vmat").wstring());   // (left running: the destructor stops it)
    }

    // Fifty files of 4 MB asked for and none taken: the reader stops at what it may hold (one file more at most), goes on
    // as they are taken, and ends while it waits for room.
    {
        std::vector<uint8_t> large{'V', 'M', 'A', 'T'};
        for (uint32_t v : {1u, 2048u, 1024u, 1u}) put32(large, v);
        large.resize(20 + 2 * MaterialFile::level_bytes(2048, 1024));
        put_file("large.vmat", large);
        MaterialReader reader;
        const auto full = [&] {
            for (int tries = 0; reader.held() < MaterialReader::kHeld && tries < 10000; ++tries)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            std::this_thread::sleep_for(std::chrono::milliseconds(200));   // (time to read more, if it would)
            return reader.held() >= MaterialReader::kHeld && reader.held() < MaterialReader::kHeld + large.size();
        };
        const auto ask = [&] {
            for (uint64_t k = 0; k < 50; ++k)
                reader.ask(k, (dir / "large.vmat").wstring());
        };
        ask();
        CHECK(full());
        MaterialReader::Read r;
        uint64_t taken = 0;
        for (int tries = 0; taken < 50 && tries < 20000; ++tries)
            if (reader.take(r)) {
                CHECK(r.ok && r.key == taken && r.file.size() == large.size());
                ++taken;
            } else
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(taken == 50 && !reader.held());
        ask();
        CHECK(full());
        reader.stop();
        CHECK(!reader.held() && !reader.take(r));
    }

    // Why a file could not be had: another program holding it passes; a missing or a broken one does not. What passes is
    // asked for again ten seconds later, then after twice as long each time, to 320 seconds.
    {
        std::vector<uint8_t> bytes;
        bool again = true;
        CHECK(!material_read_file((dir / "missing.vmat").wstring(), bytes, &again) && !again);
        const HANDLE other = CreateFileW((dir / "good.vmat").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(other != INVALID_HANDLE_VALUE);
        CHECK(!material_read_file((dir / "good.vmat").wstring(), bytes, &again) && again);
        MaterialReader reader;
        MaterialReader::Read r;
        const auto one = [&](const char *name) {
            reader.ask(1, (dir / name).wstring());
            for (int tries = 0; tries < 5000; ++tries, std::this_thread::sleep_for(std::chrono::milliseconds(1)))
                if (reader.take(r))
                    return true;
            return false;
        };
        CHECK(one("good.vmat") && !r.ok && r.again);
        CloseHandle(other);
        CHECK(one("good.vmat") && r.ok && !r.again);
        CHECK(one("broken.vmat") && !r.ok && !r.again && r.file.empty());
        CHECK(one("missing.vmat") && !r.ok && !r.again);

        MaterialRetry retry;
        CHECK(!retry.waits(1, 0));
        retry.failed(1, 1000);
        CHECK(retry.waits(1, 1000) && retry.waits(1, 10999) && !retry.waits(1, 11000) && !retry.waits(2, 1000));
        retry.failed(1, 11000);
        CHECK(retry.waits(1, 30999) && !retry.waits(1, 31000));
        for (int i = 0; i < 40; ++i)
            retry.failed(1, 0);
        CHECK(retry.waits(1, 319999) && !retry.waits(1, 320000));
        retry.done(1);
        CHECK(!retry.waits(1, 0));
    }
    fs::remove_all(dir);
    std::printf("material maps: %u checks passed\n", checks);
    return 0;
}
