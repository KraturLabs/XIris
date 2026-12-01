// Native feedback blur has an initial capture, a visual composite, and a copyback.
// Scope those exact calls; the native state machine/camera updates execute once.
static inline uintptr_t history_copy_original=0,history_composite_original=0;
DistortionPatch history_patches_[3]{};
unsigned history_copy_phase_=0,history_copy_seen_=0,history_composite_seen_=0;
bool history_composite_scope_=false,history_ready_=false;
Image *history_native_=nullptr;
UINT history_native_width_=0,history_native_height_=0;
uint64_t history_initial_pairs_=0,history_update_pairs_=0,history_composite_pairs_=0,history_misses_=0;
uint64_t history_source_frame_=UINT64_MAX;
#ifdef XI12_SCENE_DEBUG
uint64_t history_dump_frame_=UINT64_MAX;
uint64_t history_age_min_=UINT64_MAX,history_age_max_=0,history_future_sources_=0;
#endif
Microsoft::WRL::ComPtr<IDirect3DTexture8> screen_copy_scratch_[2],history_images_[2];

static void __fastcall history_initial(uintptr_t stream,void *,uintptr_t source,DWORD color,int mip) {
    auto *self=active_scenery_device;
    if(self) {self->history_copy_phase_=1;self->history_copy_seen_=0;self->history_ready_=false;}
    reinterpret_cast<void(__thiscall *)(uintptr_t,uintptr_t,DWORD,int)>(history_copy_original)(stream,source,color,mip);
    if(self) {self->history_copy_phase_=0;if(self->history_copy_seen_==1)self->capture_history_copy(color,true);else ++self->history_misses_;}
}
static void __fastcall history_update(uintptr_t stream,void *,uintptr_t source,DWORD color,int mip) {
    auto *self=active_scenery_device;
    if(self) {self->history_copy_phase_=2;self->history_copy_seen_=0;}
    reinterpret_cast<void(__thiscall *)(uintptr_t,uintptr_t,DWORD,int)>(history_copy_original)(stream,source,color,mip);
    if(self) {self->history_copy_phase_=0;if(self->history_copy_seen_==1)self->capture_history_copy(color,false);else {self->history_ready_=false;++self->history_misses_;}}
}
static void __fastcall history_composite(uintptr_t stream,void *,uintptr_t source,DWORD color,const int *to,const float *uv,int mip) {
    auto *self=active_scenery_device;
    if(self) {self->history_composite_scope_=true;self->history_composite_seen_=0;}
    reinterpret_cast<void(__thiscall *)(uintptr_t,uintptr_t,DWORD,const int *,const float *,int)>(history_composite_original)(stream,source,color,to,uv,mip);
    if(self) {self->history_composite_scope_=false;if(self->history_composite_seen_==1)self->mirror_history_composite(color,uv);else ++self->history_misses_;}
}
void install_effect_history(const ClientText &t) {
    const auto initial=t.find("6A FF 68 80 80 80 80 8B 84 B1 94 01 00 00 50 E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 53 53 E8");
    const auto update=t.find("6A FF 68 80 80 80 80 8B 94 B1 94 01 00 00 52 E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 53 53 E8");
    const auto composite=t.find("8D 4C 24 10 6A FF 8D 54 24 24 51 8B 0D ?? ?? ?? ?? 52 57 50 E8 ?? ?? ?? ?? EB 49");
    const auto copy=t.branch(initial?initial+15:0),draw=t.branch(composite?composite+20:0);
    if(!initial || !update || !composite || initial>=composite || composite>=update || update-initial>0x200 ||
       copy!=t.branch(update+15) || !t.matches(copy,"83 EC 10 33 C0 6A FF 8A 81 58 01 00 00") ||
       !t.matches(copy+0x53,"C2 0C 00") || !t.matches(draw,"83 EC 74 56 8B F1 8B 8C 24 84 00 00 00") ||
       !t.matches(draw+0x12e,"C2 14 00") ||
       !t.matches(composite-0x1a,"8B BD 2C 03 00 00 81 E7 FF FF FF 00 C1 E0 18 0B F8 3B F3 75 20 A1")) {
        log("native: feedback history contract missing; original path retained");return;
    }
    history_copy_original=copy;history_composite_original=draw;
    const uintptr_t sites[3]{initial+15,update+15,composite+20};
    const uintptr_t hooks[3]{uintptr_t(&history_initial),uintptr_t(&history_update),uintptr_t(&history_composite)};
    for(unsigned i=0;i<3;++i) {
        auto &p=history_patches_[i];p.site=sites[i];p.size=5;memcpy(p.saved.data(),reinterpret_cast<const void *>(p.site),5);
        const uint32_t rel=uint32_t(hooks[i]-p.site-5);
        if(!game::write_code(p.site+1,&rel,4)) {remove_effect_history();return;}
    }
    log("native: per-eye feedback history installed");
}
void remove_effect_history() {
    for(auto &p:history_patches_) {if(p.site)game::write_code(p.site,p.saved.data(),p.size);p={};}
    history_copy_original=history_composite_original=0;
    for(auto &t:screen_copy_scratch_)t.Reset();for(auto &t:history_images_)t.Reset();
    history_copy_phase_=0;history_composite_scope_=history_ready_=false;history_native_=nullptr;
    log("native: feedback initial_pairs=%llu update_pairs=%llu composite_pairs=%llu misses=%llu",history_initial_pairs_,history_update_pairs_,history_composite_pairs_,history_misses_);
#ifdef XI12_SCENE_DEBUG
    log("native: feedback history source age min=%llu max=%llu future=%llu",history_age_min_,history_age_max_,history_future_sources_);
#endif
}
void observe_history_draw() {
    if(!stereo_selected_ || !stereo_scene_ || independent_view_target_ || vs_!=0x144 || ps_ ||
       rs_[D3DRS_ZENABLE] || rs_[D3DRS_ZWRITEENABLE] || tss_[1][D3DTSS_COLOROP]!=D3DTOP_DISABLE ||
       tss_[0][D3DTSS_COLOROP]!=D3DTOP_MODULATE2X || tss_[0][D3DTSS_ALPHAOP]!=D3DTOP_SELECTARG1)return;
    const auto scene=static_cast<Surface8 *>(stereo_scene_.Get())->img;
    if(history_copy_phase_ && rt_->img!=scene && image_of(tex_[0])==scene && !rs_[D3DRS_ALPHABLENDENABLE] &&
       rt_->img->format==D3DFMT_A8R8G8B8 && rt_->width()==(scene->width>>1) && rt_->height()==(scene->height>>1)) {
        ++history_copy_seen_;history_native_=rt_->img;history_native_width_=scene->width;history_native_height_=scene->height;
    }
    if(history_composite_scope_ && rt_->img==scene && image_of(tex_[0])==history_native_ &&
       rs_[D3DRS_ALPHABLENDENABLE] && rs_[D3DRS_SRCBLEND]==D3DBLEND_SRCALPHA && rs_[D3DRS_DESTBLEND]==D3DBLEND_INVSRCALPHA)
        ++history_composite_seen_;
}
bool capture_screen_history(Microsoft::WRL::ComPtr<IDirect3DTexture8> (&images)[2],DWORD color) {
    struct Vertex {float x,y,z,w;DWORD diffuse;float u,v;};D3DMATRIX ident;identity(ident);
    for(unsigned eye=0;eye<2;++eye) {
        SceneryTarget scene;DirectX::XMFLOAT4X4 view,projection;
        if(!stereo_.scenery_view(eye,camera_view_,scene,view,projection) || scene.width<2 || scene.height<2 ||
           !distortion_texture(screen_copy_scratch_[eye],scene.width,scene.height,D3DFMT_A8R8G8B8) ||
           !distortion_texture(images[eye],scene.width>>1,scene.height>>1,D3DFMT_A8R8G8B8) ||
           !stereo_.snapshot_eye(eye,static_cast<Texture8 *>(screen_copy_scratch_[eye].Get())->img)) return false;
        auto &image=static_cast<Texture8 *>(images[eye].Get())->img;
        r_.transition(image.res,image.state,D3D12_RESOURCE_STATE_RENDER_TARGET);
        SceneryTarget target;target.width=image.width;target.height=image.height;target.color=image.res->GetDesc().Format;
        target.rtv=image.rtv_handle(this,0);target.view_id=eye+1;
        const float w=float(target.width)-.5f,h=float(target.height)-.5f;
        const Vertex vertices[4]{{-.5f,-.5f,0,1,color,0,0},{w,-.5f,0,1,color,1,0},{-.5f,h,0,1,color,0,1},{w,h,0,1,color,1,1}};
        if(!effect_recipe_draw(target,screen_copy_scratch_[eye].Get(),ident,ident,0x144,
            [&]{draw_up(D3DPT_TRIANGLESTRIP,2,vertices,sizeof(Vertex));})) return false;
    }
    return true;
}
void capture_history_copy(DWORD color,bool first) {
    history_ready_=false;
#ifdef XI12_SCENE_DEBUG
    if(scenery_ && scenery_->inspection.effect_history==0)return;
#endif
    if(!stereo_.mode || !history_native_ || !history_native_width_ || !history_native_height_) {++history_misses_;return;}
    if(!capture_screen_history(history_images_,color)) {++history_misses_;return;}
    history_source_frame_=r_.frame;history_ready_=true;if(first)++history_initial_pairs_;else ++history_update_pairs_;
}
void mirror_history_composite(DWORD color,const float *uv) {
#ifdef XI12_SCENE_DEBUG
    if(scenery_ && scenery_->inspection.effect_history==0)return;
#endif
    if(!history_ready_ || !uv) {++history_misses_;return;}
#ifdef XI12_SCENE_DEBUG
    if(history_source_frame_>r_.frame)++history_future_sources_;
    else {const auto age=r_.frame-history_source_frame_;history_age_min_=(std::min)(history_age_min_,age);history_age_max_=(std::max)(history_age_max_,age);}
#endif
    for(unsigned i=0;i<4;++i)if(!std::isfinite(uv[i])) {++history_misses_;return;}
    struct Vertex {float x,y,z,w;DWORD diffuse;float u,v;};D3DMATRIX ident;identity(ident);bool ok=true;
    for(unsigned eye=0;eye<2;++eye) {
        SceneryTarget target;DirectX::XMFLOAT4X4 view,projection;
        if(!stereo_.scenery_view(eye,camera_view_,target,view,projection) || !history_images_[eye]) {ok=false;break;}
        const auto &image=static_cast<Texture8 *>(history_images_[eye].Get())->img;
        if(image.width!=(target.width>>1) || image.height!=(target.height>>1)) {history_ready_=false;ok=false;break;}
        const float w=float(target.width)-.5f,h=float(target.height)-.5f;
        const Vertex vertices[4]{{-.5f,-.5f,0,1,color,uv[0],uv[2]},{w,-.5f,0,1,color,uv[1],uv[2]},
            {-.5f,h,0,1,color,uv[0],uv[3]},{w,h,0,1,color,uv[1],uv[3]}};
        ok=effect_recipe_draw(target,history_images_[eye].Get(),ident,ident,0x144,
            [&]{draw_up(D3DPT_TRIANGLESTRIP,2,vertices,sizeof(Vertex));}) && ok;
    }
    if(ok)++history_composite_pairs_;else ++history_misses_;
#ifdef XI12_SCENE_DEBUG
    if(dump_ && ok && history_dump_frame_!=r_.frame) {
        history_dump_frame_=r_.frame;
        const auto stem=dll_dir()+L"\\history-"+std::to_wstring(r_.frame);
        if(FILE *f=_wfopen((stem+L".json").c_str(),L"w")) {
            fprintf(f,"{\"frame\":%llu,\"source_frame\":%llu,\"native_size\":[%u,%u],\"eye_size\":[%u,%u],\"color\":%lu,\"uv\":[%.9g,%.9g,%.9g,%.9g],\"initial_pairs\":%llu,\"update_pairs\":%llu,\"composite_pairs\":%llu}",r_.frame,history_source_frame_,history_native_->width,history_native_->height,stereo_.width>>1,stereo_.height>>1,color,uv[0],uv[1],uv[2],uv[3],history_initial_pairs_,history_update_pairs_,history_composite_pairs_);fclose(f);
        }
        // These are the retained history inputs consumed above, before the native copyback.
        for(unsigned i=0;i<3;++i) {
            auto &img=i<2?static_cast<Texture8 *>(history_images_[i].Get())->img:*history_native_;
            if(img.shadow.empty()) {img.shadow.resize(1);img.shadow[0].resize(size_t(img.width)*img.height*4);}
            r_.ensure_open();img.readback(this,0);
            const auto name=stem+L"-"+std::to_wstring(i)+L".bgra";
            if(FILE *f=_wfopen(name.c_str(),L"wb")) {const uint32_t size[2]{img.width,img.height};fwrite(size,8,1,f);fwrite(img.shadow[0].data(),img.shadow[0].size(),1,f);fclose(f);}
        }
        r_.ensure_open();invalidate_owned_state();
    }
#endif
}
