// The material pack's keys, index and map files (src/native/material_pack.cpp), offline. The keys were checked against
// Vana Client's own (a Python copy of dat/zone.rs content_key found 17 080 retail textures in the pack's index).
#include "material_maps.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
    vmat[16] = 3;   // a third level would be 2 x 2: under the 4 texels a side the pack keeps
    CHECK(!f.read(vmat));
    vmat[16] = 2;
    vmat.pop_back();
    CHECK(!f.read(vmat));   // cut short
    CHECK(material_path(L"C:\\pack", 0x12ab00ull << 40) == L"C:\\pack\\maps\\12\\12ab000000000000.vmat");

    // Its height map beside it: the same size and levels, BC4 (8 bytes a block): 4 + 1 blocks.
    vmat.push_back(0);
    CHECK(f.read(vmat) && !f.height_map);
    std::vector<uint8_t> vhgt{'V', 'H', 'G', 'T'};
    for (uint32_t v : {1u, 8u, 8u, 2u}) put32(vhgt, v);
    for (int i = 0; i < 5 * 8; ++i) vhgt.push_back(uint8_t(200 + i));
    CHECK(f.read_height(vhgt) && f.height_map == vhgt.data() + 20 && f.height_map[39] == 239);
    vhgt.pop_back();
    CHECK(!f.read_height(vhgt) && !f.height_map);   // cut short
    vhgt.push_back(0);
    vhgt[16] = 1;
    CHECK(!f.read_height(vhgt));   // its levels differ from the map's
    vhgt[16] = 2, vhgt[8] = 16;
    CHECK(!f.read_height(vhgt));   // so does its width
    vhgt[8] = 8, vhgt[0] = 'X';
    CHECK(!f.read_height(vhgt) && !f.read_height(vmat));   // not a height map
    vhgt[0] = 'V';
    CHECK(f.read_height(vhgt) && f.read(vmat) && !f.height_map);   // a map read anew has none until its own is read
    CHECK(material_path(L"C:\\pack", 0x12ab00ull << 40, L".vhgt") == L"C:\\pack\\maps\\12\\12ab000000000000.vhgt");
    std::printf("material maps: %u checks passed\n", checks);
    return 0;
}
