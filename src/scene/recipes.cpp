#include "recipes.hpp"
#include <cstring>

namespace xi12::scene {
namespace {
template<class T> T read(uint32_t p) { T v; std::memcpy(&v,reinterpret_cast<void*>(p),sizeof v); return v; }
uint32_t ptr(uint32_t p) { return read<uint32_t>(p); }
uint32_t next(uint32_t p) { auto handle=ptr(p+8); return handle?ptr(handle):0; }
uint32_t texture_resource(uint32_t p) {
    if (!p) return 0;
    int depth=(read<uint8_t>(p+0x24)&127)==1?-1:0;
    for (;p;p=next(p)) {
        auto type=read<uint8_t>(p+0x24)&127;
        if(type==1) ++depth;
        if(type==0 && --depth<0) break;
        if(type==32) return p;
    }
    return 0;
}
// The game's name resolver (local FUN_1003af20 over the folder walk FUN_10072440, same depth rule as
// texture_resource): `named` says a texture of that name is in the walk, so a miss is only "not uploaded yet".
uint32_t lookup(uint32_t raw,uint32_t name,uint32_t manager,bool &named) {
    auto root=raw;
    if((read<uint8_t>(raw+0x24)&127)!=1) { auto handle=ptr(raw+0x28); root=handle?ptr(handle):0; }
    for(auto resource=texture_resource(root);resource;resource=texture_resource(next(resource))) {
        if(std::memcmp(reinterpret_cast<void*>(resource+0x31),reinterpret_cast<void*>(name),16))continue;
        named=true;
        for(auto texture=ptr(manager+8);texture;texture=ptr(texture+0x38))
            if(ptr(texture+8)==resource) return texture;
    }
    return 0;
}
}
uint32_t authored_hidden_groups(uint32_t raw) {
    // The original V2 interpreter suppresses these material groups for this
    // resource kind. Preserve this authored selection without mutating part flags.
    uint32_t hidden=0;
    switch(read<uint8_t>(raw+0x33)) {
    case 2:hidden=2;break;
    case 3:hidden=6;break;
    case 4:hidden=14;break;
    case 5:hidden=14|256|16;break;
    case 6:hidden=14|256;break;
    case 0x12:hidden=32;break;
    case 0x22:hidden=128;break;
    case 0x32:hidden=64;break;
    }
    return hidden;
}
uint32_t recipe_group(uint32_t authored_flags, uint32_t reflection_flags, bool reflective_part) {
    return reflective_part && (reflection_flags & 0xffff) ? 8 : (authored_flags >> 8) & 15;
}
std::vector<RecipeDraw> resolve_recipes(uint32_t raw, uint32_t manager, uint64_t mesh,
                                      RecipeTexture bind, void *context, uint32_t hidden_groups,
                                      bool include_suppressed, uint32_t default_factor, float &light_gain,
                                      bool cloth, const char **cause, uint32_t *detail, uint64_t *carried_texture) {
    std::vector<RecipeDraw> result;
    // An empty result names its reason: a census must tell "not ready yet" from "not supported".
    const auto refuse = [&](const char *why, uint32_t value = 0) -> std::vector<RecipeDraw> {
        if (cause) *cause = why;
        if (detail) *detail = value;
        return {};
    };
    // V2 resets the factor at part entry. Ambient and diffuse gain carry
    // through the model until a material command writes them.
    uint32_t authored[11]{default_factor},first=0;
    std::memcpy(authored + 4, &light_gain, sizeof light_gain);
    uint64_t texture=0;
    // A cloth mesh has no prebuilt buffer object; raw+0x5e is its edge list.
    const auto start=ptr(raw+0x36),buffer=cloth?0u:ptr(raw+0x5e);
    const bool reflective=buffer && read<uint8_t>(buffer+0x69)!=0;
    const uint32_t mirrored=read<uint8_t>(raw+0x34)&1u;
    const uint32_t hidden = authored_hidden_groups(raw) | hidden_groups;
    for(uint32_t offset=0;offset<1024*1024;) {
        const auto at=start+offset;auto op=read<uint16_t>(at);
        if(op==0xffff){ if(carried_texture) *carried_texture=texture; return result; }
        if(op&0x8000) {
            switch((op>>4)&15) {
            case 0: {
                bool named=false;
                auto object=(op&1)?ptr(at+2):lookup(raw,at+2,manager,named);
                if(!object) {
                    if(!(op&1) && named) return refuse("texture named by the mesh is not uploaded yet");
                    // The game resolves a name once and stores null when the walk misses it (or an earlier
                    // resolution did); it then sets no texture, so the one bound before stays: carry `texture`.
                    if(carried_texture && !texture) texture=*carried_texture;
                    offset+=18;break;
                }
                auto native=ptr(object+0x40);if(!native)native=ptr(object+0x44);
                if(!native)return refuse("texture not uploaded yet");
                texture=bind(context,native,object);
                offset+=18;break;
            }
            case 1:
                std::memcpy(authored,reinterpret_cast<void*>(at+2),44);
                std::memcpy(&light_gain, authored + 4, sizeof light_gain);
                offset+=46;
                break;
            default:return refuse("material command of a kind we do not read",(op>>4)&15); // the stock model path handles it
            }
            continue;
        }
        const auto n=read<uint16_t>(at+2);
        uint32_t count,size,topology;
        if(op==0x54){count=n*3;size=4+n*30;topology=4;}
        else if(op==0x5453){count=n+2;size=24+n*10;topology=5;}
        // Colour-only (untextured) triangles are never drawn: the game's buffer builder gives them no
        // indices (local 0x1002ce30 skips 0x43 and 0x4353), and its cloth draw steps over them too.
        else if(op==0x43){offset+=4+n*10;continue;}
        else if(op==0x4353){offset+=12+n*2;continue;}
        else return refuse("unknown triangle record",op);
        auto group = recipe_group(authored[3], authored[7], reflective);
        if(include_suppressed || !(hidden&(1u<<group)))for(uint32_t mirror=0;mirror<=mirrored;mirror++) {
            RecipeDraw r{};r.draw={mesh,{texture,0},first,count,topology,mirror};
            std::memcpy(r.authored,authored,44);result.push_back(r);
        }
        first+=count;offset+=size;
    }
    return refuse("triangle stream has no end mark");
}
} // namespace xi12::scene
