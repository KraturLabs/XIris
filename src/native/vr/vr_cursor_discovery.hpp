#pragma once
#include "client_discovery.hpp"
#include <vector>
#include <cstring>
#include <utility>

namespace xi12::native {
struct VrCursorLayout {
    uintptr_t project = 0, object = 0;
    uint32_t object_position = 0;
    std::vector<uintptr_t> project_slots, object_slots;
};
inline bool discover_vr_cursor(const ClientText &t, VrCursorLayout &out) {
    VrCursorLayout r;
    r.project=t.find("81 EC C0 00 00 00 8D 8C 24 80 00 00 00 56 E8 ?? ?? ?? ?? 8D 4C 24 44 E8 ?? ?? ?? ?? 8D 4C 24 04 E8 ?? ?? ?? ?? 8B 0D");
    r.object=t.find("8B 01 81 EC C0 00 00 00 56 FF 90 ?? ?? ?? ?? 8B B4 24 C8 00 00 00 50 56 E8 ?? ?? ?? ?? 83 C4 08");
    const auto calls=t.find("8B 16 FF 92 ?? ?? ?? ?? EB 08 8B 16 FF 92 ?? ?? ?? ?? 84 C0 74");
    if(!r.project || !r.object || !calls || !t.matches(r.project+0x113,"C2 0C 00") ||
        !t.matches(r.object+0x125,"C2 0C 00") || !t.branch(r.project+14) ||
        t.branch(r.project+14)!=t.branch(r.object+0x27) ||
        t.branch(r.project+23)!=t.branch(r.object+0x30) ||
        t.branch(r.project+32)!=t.branch(r.object+0x39)) return false;
    uint32_t project_slot,object_slot,position_slot;
    memcpy(&project_slot,reinterpret_cast<void *>(calls+4),4);
    memcpy(&object_slot,reinterpret_cast<void *>(calls+14),4);
    memcpy(&position_slot,reinterpret_cast<void *>(r.object+11),4);
    if(project_slot>4096 || object_slot>4096 || position_slot>object_slot ||
        project_slot!=object_slot+4 || (project_slot|object_slot|position_slot)&3) return false;
    for(auto slot=t.rdata_start;slot+4<=t.rdata_start+t.rdata_size;slot+=4) {
        uintptr_t fn;memcpy(&fn,reinterpret_cast<void *>(slot),4);
        if(fn==r.project) {
            if(slot<t.rdata_start+project_slot)return false;
            uintptr_t first,previous;
            memcpy(&first,reinterpret_cast<void *>(slot-project_slot),4);
            memcpy(&previous,reinterpret_cast<void *>(slot-4),4);
            if(!t.contains(first) || !t.contains(previous))return false;
            r.project_slots.push_back(slot);
        }
        if(fn==r.object && slot>=t.rdata_start+object_slot) {
            uintptr_t getter;memcpy(&getter,reinterpret_cast<void *>(slot-object_slot+position_slot),4);
            // This virtual getter is a pure address-of-field operation; read its
            // discovered field instead of making an extra game call each frame.
            if(!t.matches(getter,"8D 81 ?? ?? ?? ?? C3")) return false;
            uint32_t offset;memcpy(&offset,reinterpret_cast<void *>(getter+2),4);
            if(!offset || offset>65536 || (r.object_position && r.object_position!=offset)) return false;
            r.object_position=offset;r.object_slots.push_back(slot);
        }
    }
    if(r.project_slots.empty() || r.object_slots.empty()) return false;
    out=std::move(r);return true;
}
}
