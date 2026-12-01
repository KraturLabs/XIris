// The final camera scene-copy colour, discovered from its loaded call and source relationship.
// Eyes only: on with the eyes by default (native.effect_screen, central list). The native helper/update runs once; only its colour operation is mirrored.
DistortionPatch screen_copy_patch_{},screen_level_patch_{};
static inline uintptr_t screen_copy_original_=0,screen_level_original_=0;
bool screen_copy_scope_=false,screen_flash_scope_=false,screen_level_scope_=false;
unsigned screen_copy_seen_=0;
uint64_t screen_copy_pairs_=0,screen_copy_misses_=0;
Microsoft::WRL::ComPtr<IDirect3DTexture8> screen_copy_source_[2];

static void __fastcall screen_copy(uintptr_t stream,void *,uintptr_t source,DWORD color,const void *from,const void *to) {
    auto *self=active_scenery_device;
    if(self) { self->screen_copy_scope_=true;self->screen_copy_seen_=0; }
    reinterpret_cast<void(__thiscall *)(uintptr_t,uintptr_t,DWORD,const void *,const void *)>(screen_copy_original_)(stream,source,color,from,to);
    if(self) {
        self->screen_copy_scope_=false;
        // The look in the eyes (look_eyes.inl): the tint waits for the eyes' cut at Present, so it lands after our light.
        if(self->screen_copy_seen_==1 && !self->eyes_defer_tint(color)) self->mirror_screen_copy(color);
        else if(self->stereo_.mode && self->stereo_selected_) ++self->screen_copy_misses_;
    }
}
static void __fastcall screen_level(uintptr_t stream,void *,int unused,DWORD color) {
    auto *self=active_scenery_device;if(self) self->screen_level_scope_=true;
    reinterpret_cast<void(__thiscall *)(uintptr_t,int,DWORD)>(screen_level_original_)(stream,unused,color);
    if(self) self->screen_level_scope_=false;
}
bool screen_overlay_draw() const {
    if(!stereo_selected_ || !stereo_scene_ || independent_view_target_ || vs_!=(D3DFVF_XYZRHW|D3DFVF_DIFFUSE) || ps_ ||
       rs_[D3DRS_ZENABLE] || rs_[D3DRS_ZWRITEENABLE] || !rs_[D3DRS_ALPHABLENDENABLE]) return false;
    const auto src=rs_[D3DRS_SRCBLEND],dst=rs_[D3DRS_DESTBLEND];
    return (screen_flash_scope_ && rt_==stereo_scene_.Get() && src==D3DBLEND_SRCALPHA && dst==D3DBLEND_ONE) ||
           (screen_level_scope_ && rt_==backbuffer_ && ((src==D3DBLEND_SRCALPHA && dst==D3DBLEND_ONE) ||
                                                   (src==D3DBLEND_INVSRCALPHA && dst==D3DBLEND_SRCALPHA)));
}
// The game's final copy of the world picture onto the window (camera +0x320 colour), validated from the loaded client:
// the call site, or 0. Shared by the eye recipe below and the flat cut (look_frame.inl).
static uintptr_t screen_copy_site(const ClientText &t,uintptr_t &original) {
    const auto color=t.find("8B 86 20 03 00 00 8D 4C 24 18 89 54 24 24 51 8B 0D ?? ?? ?? ?? 89 44 24 14 8D 54 24 2C");
    const auto site=color?color+0x3f:0;
    original=t.branch(site);
    if(!color || !original || !t.matches(color+0x1d,"C6 44 24 17 80") ||
       !t.matches(site,"E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 53") ||
       !t.matches(original,"81 EC 84 00 00 00 56 8B F1 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 3C 01") ||
       !t.matches(original+0x61e,"C2 10 00")) return 0;
    return site;
}
void install_effect_screen(const ClientText &t) {
    uintptr_t original=0;
    const auto site=screen_copy_site(t,original);
    if(!site) {
        log("native: screen colour-copy contract missing; original path retained");return;
    }
    const auto flash=t.find("6A 14 68 ?? ?? ?? ?? 6A 02 6A 05 E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0");
    const auto level=t.find("8B 86 1C 03 00 00 50 53 E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 33 C9 66 8B 4E 12");
    const auto flash_drawer=t.branch(flash?flash+11:0),level_drawer=t.branch(level?level+8:0);
    if(!flash || !level || !t.matches(flash_drawer,"83 EC 08 8D 44 24 00 56 8B F1 8D 4C 24 08") ||
       !t.matches(level_drawer,"83 EC 08 56 57 8B F1 E8 ?? ?? ?? ?? 8B 7C 24 18 81 FF 80 80 80 80") ||
       !t.matches(level_drawer+0x288,"C2 08 00")) {
        log("native: screen overlay contracts missing; original path retained");return;
    }
    screen_level_original_=level_drawer;
    auto &level_patch=screen_level_patch_;level_patch.site=level+8;level_patch.size=5;
    memcpy(level_patch.saved.data(),reinterpret_cast<const void *>(level_patch.site),5);
    const uint32_t level_rel=uint32_t(uintptr_t(&screen_level)-level_patch.site-5);
    if(!game::write_code(level_patch.site+1,&level_rel,4)) { remove_effect_screen();return; }
    screen_copy_original_=original;screen_copy_patch_.site=site;screen_copy_patch_.size=5;
    memcpy(screen_copy_patch_.saved.data(),reinterpret_cast<const void *>(site),5);
    const uint32_t relative=uint32_t(uintptr_t(&screen_copy)-site-5);
    if(!game::write_code(site+1,&relative,4)) { remove_effect_screen();return; }
    log("native: screen colour-copy recipe installed");
}
void remove_effect_screen() {
    for(auto *p:{&screen_copy_patch_,&screen_level_patch_}) {
        if(p->site) game::write_code(p->site,p->saved.data(),p->size);*p={};
    }
    screen_copy_original_=screen_level_original_=0;screen_copy_scope_=screen_flash_scope_=screen_level_scope_=false;
    for(auto &t:screen_copy_source_) t.Reset();
    log("native: screen colour-copy pairs=%llu misses=%llu",screen_copy_pairs_,screen_copy_misses_);
}
void mirror_screen_copy(DWORD color) {
    // Neutral frames need no copy. This does not change the game's own copy, including its quantisation.
    if(!stereo_.mode || !stereo_selected_ || (color&0xffffff)==0x808080 || independent_view_target_ ||
       stereo_.format!=DXGI_FORMAT_B8G8R8A8_UNORM) return;
    SceneryTarget targets[2];DirectX::XMFLOAT4X4 view,projection;
    for(unsigned eye=0;eye<2;++eye) {
        if(!stereo_.scenery_view(eye,camera_view_,targets[eye],view,projection) ||
           !distortion_texture(screen_copy_source_[eye],stereo_.width,stereo_.height,D3DFMT_A8R8G8B8) ||
           !stereo_.snapshot_eye(eye,static_cast<Texture8 *>(screen_copy_source_[eye].Get())->img)) {
            ++screen_copy_misses_;return;
        }
    }
    DWORD old_rs[std::size(rs_)],old_tss[8][32];memcpy(old_rs,rs_,sizeof rs_);memcpy(old_tss,tss_,sizeof tss_);
    rs_[D3DRS_ZENABLE]=rs_[D3DRS_ZWRITEENABLE]=rs_[D3DRS_STENCILENABLE]=rs_[D3DRS_ALPHABLENDENABLE]=0;
    rs_[D3DRS_ALPHATESTENABLE]=rs_[D3DRS_FOGENABLE]=rs_[D3DRS_LIGHTING]=0;
    rs_[D3DRS_CULLMODE]=D3DCULL_NONE;rs_[D3DRS_COLORWRITEENABLE]=15;rs_[D3DRS_FILLMODE]=D3DFILL_SOLID;
    for(auto &stage:tss_) stage[D3DTSS_COLOROP]=stage[D3DTSS_ALPHAOP]=D3DTOP_DISABLE;
    auto &s=tss_[0];s[D3DTSS_COLOROP]=s[D3DTSS_ALPHAOP]=D3DTOP_MODULATE2X;
    s[D3DTSS_COLORARG1]=s[D3DTSS_ALPHAARG1]=D3DTA_TEXTURE;s[D3DTSS_COLORARG2]=s[D3DTSS_ALPHAARG2]=D3DTA_DIFFUSE;
    s[D3DTSS_TEXCOORDINDEX]=0;s[D3DTSS_TEXTURETRANSFORMFLAGS]=D3DTTFF_DISABLE;
    s[D3DTSS_ADDRESSU]=s[D3DTSS_ADDRESSV]=D3DTADDRESS_CLAMP;
    s[D3DTSS_MINFILTER]=s[D3DTSS_MAGFILTER]=D3DTEXF_POINT;s[D3DTSS_MIPFILTER]=D3DTEXF_NONE;
    struct Vertex {float x,y,z,w;DWORD color;float u,v;};
    D3DMATRIX ident;identity(ident);bool ok=true;
    for(unsigned eye=0;eye<2;++eye) {
        const float w=float(targets[eye].width)-.5f,h=float(targets[eye].height)-.5f;
        const Vertex v[4]{{-.5f,-.5f,0,1,color,0,0},{w,-.5f,0,1,color,1,0},{-.5f,h,0,1,color,0,1},{w,h,0,1,color,1,1}};
        ok=effect_recipe_draw(targets[eye],screen_copy_source_[eye].Get(),ident,ident,D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1,
            [&]{draw_up(D3DPT_TRIANGLESTRIP,2,v,sizeof(Vertex));}) && ok;
    }
    memcpy(rs_,old_rs,sizeof rs_);memcpy(tss_,old_tss,sizeof tss_);invalidate_owned_state();
    if(ok) ++screen_copy_pairs_;else ++screen_copy_misses_;
}
