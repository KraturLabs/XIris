// Native op-0x10 holds one outgoing picture. It never performs feedback copyback.
// Only the two visual helper calls are scoped; native task lifetime and alpha run once.
static inline uintptr_t crossfade_copy_original=0;
DistortionPatch crossfade_patches_[2]{};
bool crossfade_copy_scope_=false,crossfade_composite_scope_=false,crossfade_ready_=false;
unsigned crossfade_copy_seen_=0,crossfade_composite_seen_=0;
Image *crossfade_native_=nullptr;
Microsoft::WRL::ComPtr<IDirect3DTexture8> crossfade_images_[2];
uint64_t crossfade_source_frame_=UINT64_MAX,crossfade_capture_pairs_=0,crossfade_composite_pairs_=0,crossfade_misses_=0;
#ifdef XI12_SCENE_DEBUG
uint64_t crossfade_dump_frame_=UINT64_MAX;
#endif
static void __fastcall crossfade_capture(uintptr_t stream,void *,uintptr_t source,DWORD color,int mip) {
    auto *self=active_scenery_device;
    if(self) {self->crossfade_copy_scope_=true;self->crossfade_copy_seen_=0;self->crossfade_ready_=false;}
    reinterpret_cast<void(__thiscall *)(uintptr_t,uintptr_t,DWORD,int)>(crossfade_copy_original)(stream,source,color,mip);
    if(self) {
        self->crossfade_copy_scope_=false;
#ifdef XI12_SCENE_DEBUG
        if(self->scenery_ && self->scenery_->inspection.effect_crossfade==0)return;
#endif
        if(self->crossfade_copy_seen_==1 && self->capture_screen_history(self->crossfade_images_,color)) {
            self->crossfade_ready_=true;self->crossfade_source_frame_=self->r_.frame;++self->crossfade_capture_pairs_;
        } else ++self->crossfade_misses_;
    }
}
static void __fastcall crossfade_composite(uintptr_t stream,void *,uintptr_t source,DWORD color,int mip) {
    auto *self=active_scenery_device;
    if(self) {self->crossfade_composite_scope_=true;self->crossfade_composite_seen_=0;}
    reinterpret_cast<void(__thiscall *)(uintptr_t,uintptr_t,DWORD,int)>(crossfade_copy_original)(stream,source,color,mip);
    if(self) {self->crossfade_composite_scope_=false;if(self->crossfade_composite_seen_==1)self->mirror_crossfade(color);else ++self->crossfade_misses_;}
}
void install_effect_crossfade(const ClientText &t) {
    const auto initial=t.find("6A FF 68 80 80 80 80 8B 84 B1 94 01 00 00 50 E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 6A 00 6A 00 E8");
    const auto composite=t.find("85 F6 75 11 8B 15 ?? ?? ?? ?? 6A FF 57 52 E8 ?? ?? ?? ?? EB 3C");
    const auto copy=t.branch(initial?initial+15:0);
    if(!initial || !composite || composite<=initial || composite-initial>0x200 || copy!=t.branch(composite+14) ||
       !t.matches(copy,"83 EC 10 33 C0 6A FF 8A 81 58 01 00 00") || !t.matches(copy+0x53,"C2 0C 00") ||
       !t.matches(composite-0x22,"D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 8B F8 C1 E7 18 81 CF 80 80 80 00")) {
        log("native: held crossfade contract missing; original path retained");return;
    }
    crossfade_copy_original=copy;
    const uintptr_t sites[2]{initial+15,composite+14},hooks[2]{uintptr_t(&crossfade_capture),uintptr_t(&crossfade_composite)};
    for(unsigned i=0;i<2;++i) {
        auto &p=crossfade_patches_[i];p.site=sites[i];p.size=5;memcpy(p.saved.data(),reinterpret_cast<const void *>(p.site),5);
        const uint32_t rel=uint32_t(hooks[i]-p.site-5);
        if(!game::write_code(p.site+1,&rel,4)) {remove_effect_crossfade();return;}
    }
    log("native: per-eye held crossfade installed");
}
void remove_effect_crossfade() {
    for(auto &p:crossfade_patches_) {if(p.site)game::write_code(p.site,p.saved.data(),p.size);p={};}
    crossfade_copy_original=0;for(auto &t:crossfade_images_)t.Reset();
    crossfade_copy_scope_=crossfade_composite_scope_=crossfade_ready_=false;crossfade_native_=nullptr;
    log("native: held crossfade capture_pairs=%llu composite_pairs=%llu misses=%llu",crossfade_capture_pairs_,crossfade_composite_pairs_,crossfade_misses_);
}
void observe_crossfade_draw() {
    if(!stereo_selected_ || !stereo_scene_ || independent_view_target_ || vs_!=0x144 || ps_ ||
       rs_[D3DRS_ZENABLE] || rs_[D3DRS_ZWRITEENABLE] || tss_[1][D3DTSS_COLOROP]!=D3DTOP_DISABLE ||
       tss_[0][D3DTSS_COLOROP]!=D3DTOP_SELECTARG1 || tss_[0][D3DTSS_COLORARG1]!=D3DTA_TEXTURE ||
       tss_[0][D3DTSS_ALPHAOP]!=D3DTOP_SELECTARG1 || tss_[0][D3DTSS_ALPHAARG1]!=D3DTA_DIFFUSE)return;
    const auto scene=static_cast<Surface8 *>(stereo_scene_.Get())->img;
    if(crossfade_copy_scope_ && rt_->img!=scene && image_of(tex_[0])==scene && !rs_[D3DRS_ALPHABLENDENABLE] &&
       rt_->img->format==D3DFMT_A8R8G8B8 && rt_->width()==(scene->width>>1) && rt_->height()==(scene->height>>1)) {
        ++crossfade_copy_seen_;crossfade_native_=rt_->img;
    }
    if(crossfade_composite_scope_ && rt_->img==scene && image_of(tex_[0])==crossfade_native_ &&
       rs_[D3DRS_ALPHABLENDENABLE] && rs_[D3DRS_SRCBLEND]==D3DBLEND_SRCALPHA && rs_[D3DRS_DESTBLEND]==D3DBLEND_INVSRCALPHA)
        ++crossfade_composite_seen_;
}
void mirror_crossfade(DWORD color) {
#ifdef XI12_SCENE_DEBUG
    if(scenery_ && scenery_->inspection.effect_crossfade==0)return;
#endif
    if(!crossfade_ready_) {++crossfade_misses_;return;}
    struct Vertex {float x,y,z,w;DWORD diffuse;float u,v;};D3DMATRIX ident;identity(ident);bool ok=true;
    for(unsigned eye=0;eye<2;++eye) {
        SceneryTarget target;DirectX::XMFLOAT4X4 view,projection;
        if(!stereo_.scenery_view(eye,camera_view_,target,view,projection) || !crossfade_images_[eye]) {ok=false;break;}
        const auto &image=static_cast<Texture8 *>(crossfade_images_[eye].Get())->img;
        if(image.width!=(target.width>>1) || image.height!=(target.height>>1)) {crossfade_ready_=false;ok=false;break;}
        const float w=float(target.width)-.5f,h=float(target.height)-.5f;
        const Vertex vertices[4]{{-.5f,-.5f,0,1,color,0,0},{w,-.5f,0,1,color,1,0},{-.5f,h,0,1,color,0,1},{w,h,0,1,color,1,1}};
        ok=effect_recipe_draw(target,crossfade_images_[eye].Get(),ident,ident,0x144,
            [&]{draw_up(D3DPT_TRIANGLESTRIP,2,vertices,sizeof(Vertex));}) && ok;
    }
    if(ok)++crossfade_composite_pairs_;else ++crossfade_misses_;
#ifdef XI12_SCENE_DEBUG
    if(dump_ && ok && crossfade_dump_frame_!=r_.frame) {
        crossfade_dump_frame_=r_.frame;const auto stem=dll_dir()+L"\\crossfade-"+std::to_wstring(r_.frame);
        if(FILE *f=_wfopen((stem+L".json").c_str(),L"w")) {
            fprintf(f,"{\"frame\":%llu,\"source_frame\":%llu,\"color\":%lu,\"capture_pairs\":%llu,\"composite_pairs\":%llu,\"native_size\":[%u,%u],\"eye_size\":[%u,%u]}",r_.frame,crossfade_source_frame_,color,crossfade_capture_pairs_,crossfade_composite_pairs_,crossfade_native_->width,crossfade_native_->height,stereo_.width>>1,stereo_.height>>1);fclose(f);
        }
        for(unsigned i=0;i<3;++i) {
            auto &img=i<2?static_cast<Texture8 *>(crossfade_images_[i].Get())->img:*crossfade_native_;
            if(img.shadow.empty()) {img.shadow.resize(1);img.shadow[0].resize(size_t(img.width)*img.height*4);}
            r_.ensure_open();img.readback(this,0);
            if(FILE *f=_wfopen((stem+L"-"+std::to_wstring(i)+L".bgra").c_str(),L"wb")) {const uint32_t size[2]{img.width,img.height};fwrite(size,8,1,f);fwrite(img.shadow[0].data(),img.shadow[0].size(),1,f);fclose(f);}
        }
        r_.ensure_open();invalidate_owned_state();
    }
#endif
}
