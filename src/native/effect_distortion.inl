// Device members: the recognized five-point distortion capture/composite recipe.
// Eyes only: on with the eyes by default (native.effect_distortion, central list). Original flat drawing always executes exactly once.
struct DistortionPatch { uintptr_t site=0; std::array<uint8_t,8> saved{}; unsigned size=0; };
static inline std::array<DistortionPatch,2> distortion_patches{};
static inline uintptr_t distortion_drawer=0, distortion_kind=0, distortion_color=0;
static inline uintptr_t distortion_vu_kind=0;
static inline uintptr_t effect_specular_kind=0;
bool effect_specular_scope_=false;uint8_t effect_specular_flags_=0;
bool stereo_effect_tc_=false;
static inline uintptr_t distortion_math_global=0, distortion_projector=0, distortion_projector_x87=0;
bool distortion_math_checked_=false, distortion_math_valid_=false;
static inline uintptr_t distortion_diamond=0;
bool distortion_shape_checked_=false, distortion_shape_valid_=false;
uintptr_t distortion_element_=0;
bool distortion_ready_=false, distortion_composite_=false, distortion_composite_consumed_=false, effect_recipe_drawing_=false;
Image *distortion_original_crop_=nullptr;
uint64_t distortion_frame_=UINT64_MAX, effect_recipe_draws_=0, distortion_pairs_=0, distortion_misses_=0;
bool distortion_reject_logged_=false;
Microsoft::WRL::ComPtr<IDirect3DTexture8> distortion_source_[2], distortion_crop_[2];
struct DistortionEye {
    SceneryTarget target;
    DirectX::XMFLOAT4X4 matrix{}, projection{};
    float pixel[5][2]{}, crop[5][2]{};
};
DistortionEye distortion_eyes_[2];
#ifdef XI12_SCENE_DEBUG
uint64_t distortion_dumped_=UINT64_MAX;
#endif

static void __fastcall distortion_copy(uintptr_t stream,void *,int a,int b,int c,int d,int e) {
    reinterpret_cast<void(__thiscall *)(uintptr_t,int,int,int,int,int)>(distortion_drawer)(stream,a,b,c,d,e);
    if(auto *self=active_scenery_device; self && self->distortion_element_) self->capture_distortion();
}
static void __fastcall distortion_finish(uintptr_t stream,void *,int a,int b,int c,int d,int e) {
    auto *self=active_scenery_device;
    const bool own=self && self->distortion_ready_ && self->distortion_frame_==self->r_.frame &&
        image_of(self->tex_[0])==self->distortion_original_crop_ && self->rt_==self->stereo_scene_.Get() &&
        self->ds_==self->stereo_scene_depth_.Get();
    if(self && self->distortion_ready_ && !own && !self->distortion_reject_logged_) {
        self->distortion_reject_logged_=true;
        log("native: distortion consumer mismatch frame=%u texture=%u target=%u depth=%u vs=%x ps=%x stage1=%u",
            unsigned(self->distortion_frame_==self->r_.frame),unsigned(image_of(self->tex_[0])==self->distortion_original_crop_),
            unsigned(self->rt_==self->stereo_scene_.Get()),unsigned(self->ds_==self->stereo_scene_depth_.Get()),self->vs_,self->ps_,self->tss_[1][D3DTSS_COLOROP]);
    }
    if(self) { self->distortion_composite_=own; self->distortion_composite_consumed_=false; }
    reinterpret_cast<void(__thiscall *)(uintptr_t,int,int,int,int,int)>(distortion_drawer)(stream,a,b,c,d,e);
    if(self) {
        self->distortion_composite_=false;
        if(own && self->distortion_composite_consumed_) self->finish_distortion();
        else if(self->distortion_element_) ++self->distortion_misses_;
        self->distortion_ready_=false;
    }
}

static void remove_distortion_hooks() {
    for(auto &p:distortion_patches) if(p.site) { game::write_code(p.site,p.saved.data(),p.size); p={}; }
    distortion_drawer=distortion_kind=distortion_vu_kind=distortion_color=distortion_math_global=distortion_projector=distortion_projector_x87=distortion_diamond=0;
}
void remove_effect_distortion() {
    remove_distortion_hooks();
    log("native: distortion pairs=%llu misses=%llu all_recipe_draws=%llu",distortion_pairs_,distortion_misses_,effect_recipe_draws_);
    for(auto &t:distortion_source_) t.Reset();
    for(auto &t:distortion_crop_) t.Reset();
    distortion_ready_=distortion_composite_=false; distortion_element_=0; distortion_original_crop_=nullptr;
    effect_specular_kind=0;effect_specular_scope_=false;stereo_.eye_texcoords=false;
    distortion_math_checked_=distortion_math_valid_=distortion_shape_checked_=distortion_shape_valid_=false;
}
void install_effect_texcoords(const ClientText &t) {
    const auto draw=t.find("83 EC 10 53 55 8B E9 57 33 FF 39 BD 04 01 00 00 0F 84 ?? ?? ?? ?? 8A 85 79 01 00 00 84 C0 74 0B");
    if(!effect_class_dispatch_patch_.site || !draw || !t.matches(draw+0xb8,"8A 85 98 01 00 00 8B 0D") ||
       !t.matches(draw+0x102,"F6 85 98 01 00 00 02") ||
       !t.matches(draw+0x16,"8A 85 79 01 00 00")) {
        log("native: specular eye-coordinate contract missing; original path retained");return;
    }
    effect_specular_kind=draw;stereo_.eye_texcoords=true;
    log("native: specular eye texture-coordinate recipe installed");
}
void install_effect_distortion(const ClientText &t) {
    const auto kind=t.find("81 EC A4 00 00 00 53 55 56 8B F1 8A 0D ?? ?? ?? ?? B0 01 84 C8 57 89 74 24 48");
    const auto copy=t.find("8B 0D ?? ?? ?? ?? 6A FF 55 6A 05 53 55 E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 55 55 8B 80 BC 0E 00 00");
    const auto finish=t.find("8B 0D ?? ?? ?? ?? 6A FF 55 6A 06 6A 04 55 E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 8B 88 90 0A 00 00 49");
    const auto dispatch=effect_class_dispatch_patch_.site;
    const auto color=t.find("8B 15 ?? ?? ?? ?? B9 00 00 80 BF 89 50 0C 89 48 78 89 48 18");
    const auto points=t.find("6A 05 50 68 ?? ?? ?? ?? FF 92 80 00 00 00 A1 ?? ?? ?? ?? 8B 88 C8 0D 00 00");
    if(!kind || !copy || !finish || !dispatch || !color || !points ||
       copy<kind || finish<copy || finish-kind>0x600 || points<kind || points>copy || color<copy || color>finish ||
       t.branch(copy+13)!=t.branch(finish+14) || !t.matches(t.branch(copy+13),"53 56 57 8B F9 E8 ?? ?? ?? ?? 8B D8 C1 E0 05")) {
        log("native: distortion recipe contract missing; original path retained"); return;
    }
    const auto builder=t.branch(kind+0xe8);
    if(!t.matches(builder,"83 EC 08 A1 ?? ?? ?? ?? 53 8B D9 55 8B 88 90 0A 00 00")) {
        log("native: distortion matrix builder contract missing; original path retained"); return;
    }
    const auto math_global=t.data_operand(builder+4);
    // The client holds two copies of the projector and picks one by processor maker (vtable +0x80): SSE and x87.
    // Both negate a negative w, replace a w equal to 0 by 1 and divide 1 by it; only the instruction set differs
    // (the x87 copy skips the second test on the negated branch, where w cannot be 0). Accept whichever is loaded.
    auto projector=t.find("51 53 8B 5C 24 14 8D 91 A0 0B 00 00 85 DB 89 54 24 04 0F 8E");
    if(projector && !t.matches(projector+0xb2,"D9 E0 D8 15 ?? ?? ?? ?? DF E0 F6 C4 44 7A 08 DD D8 D9 05")) projector=0;
    auto projector_x87=t.find("53 8B 5C 24 10 85 DB 0F 8E ?? ?? ?? ?? 8B 4C 24 14 8B 54 24 18 56 8B 74 24 0C 57 8B 7C 24 14 D9 01 D8 0E");
    if(projector_x87 && (!t.matches(projector_x87+0xad,"D8 15 ?? ?? ?? ?? D9 57 08 DF E0 F6 C4 05 7A 04 D9 E0 EB 15 D8 15 ?? ?? ?? ?? DF E0 F6 C4 44 7A 08 DD D8 D9 05") ||
       !t.matches(projector_x87+0x110,"C2 1C 00") ||
       (projector && (t.data_operand(projector_x87+0xaf)!=t.data_operand(projector+0xa4) || t.data_operand(projector_x87+0xd2)!=t.data_operand(projector+0xc5)))))
        projector_x87=0;
    const auto diamond=t.data_operand(points+4,15*sizeof(float));
    const auto current_color=t.data_operand(color+2);
    if(!math_global || (!projector && !projector_x87) || !diamond || !current_color) {
        log("native: distortion projector/diamond contract missing; original path retained"); return;
    }
    distortion_kind=kind; distortion_drawer=t.branch(copy+13); distortion_color=current_color;
    distortion_math_global=math_global; distortion_projector=projector; distortion_projector_x87=projector_x87;
    distortion_diamond=diamond;
    // VuDist invokes the same five-point drawer repeatedly. Keep one native placement update;
    // the existing copy/finish hooks consume each current eye result in that native order.
    const auto vu=t.find("51 A1 ?? ?? ?? ?? 53 8B D9 55 8B 88 90 0A 00 00 56 57");
    const auto callback=vu && t.matches(vu+0x3b,"68")?*reinterpret_cast<const uint32_t *>(vu+0x3c):0;
    if(callback && t.matches(callback,"56 8B 74 24 10 8B CE E8") && t.branch(callback+0x2d,0xe9)==kind) distortion_vu_kind=vu;
    else log("native: VuDist repeated-diamond contract missing; reduced distortion coverage");
    const uintptr_t sites[2]{copy+13,finish+14};
    const uintptr_t hooks[2]{uintptr_t(&distortion_copy),uintptr_t(&distortion_finish)};
    for(unsigned i=0;i<2;++i) {
        auto &p=distortion_patches[i]; p.site=sites[i]; p.size=5;
        memcpy(p.saved.data(),reinterpret_cast<const void *>(p.site),p.size);
        uint8_t patch[5]{0xe8};
        const auto rel=uint32_t(hooks[i]-p.site-5); memcpy(patch+1,&rel,4);
        if(!game::write_code(p.site,patch,p.size)) { remove_distortion_hooks(); log("native: distortion hook failed; original path retained"); return; }
    }
    log("native: distortion recipe installed at +0x%x",unsigned(kind-uintptr_t(GetModuleHandleW(L"FFXiMain.dll"))));
}

bool distortion_texture(Microsoft::WRL::ComPtr<IDirect3DTexture8> &texture,UINT w,UINT h,D3DFORMAT format) {
    if(texture) {
        const auto &img=static_cast<Texture8 *>(texture.Get())->img;
        if(img.width!=w || img.height!=h || img.format!=format) texture.Reset();
    }
    return texture || SUCCEEDED(CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,format,D3DPOOL_DEFAULT,&texture));
}

// The snapshot and the crop drawn from it share the eye's format. Labels and the panel stay in UI colours.
bool eye_texture(Microsoft::WRL::ComPtr<IDirect3DTexture8> &texture,UINT w,UINT h,D3DFORMAT format) {
    if (!distortion_texture(texture,w,h,format)) return false;
    auto &image=static_cast<Texture8 *>(texture.Get())->img;
    return image.wide()==stereo_.wide() || image.reback(this,w,h,stereo_.wide());
}

// Change only the state the recipe needs, then invalidate cached bindings after restoring it.
template<class Draw> bool effect_recipe_draw(const SceneryTarget &target,IDirect3DBaseTexture8 *texture,
    const D3DMATRIX &world,const D3DMATRIX &projection,DWORD fvf,Draw draw,unsigned texture_stage=0) {
    const auto old_target=independent_view_target_; const auto old_vp=vp_; const auto old_vs=vs_,old_ps=ps_;
    const auto old_world=xf_[10],old_view=xf_[0],old_projection=xf_[1];
    IDirect3DBaseTexture8 *old_textures[std::size(tex_)]; memcpy(old_textures,tex_,sizeof old_textures);
    independent_view_target_=&target; vp_={0,0,target.width,target.height,0,1};
    for(auto &t:tex_) t=nullptr; tex_[texture_stage]=texture; vs_=fvf; ps_=0;
    xf_[10]=world; identity(xf_[0]); xf_[1]=projection;
    dirty_=DIRTY_ALL; bound_pso_=nullptr; const auto before=effect_recipe_draws_; effect_recipe_drawing_=true;
    draw(); effect_recipe_drawing_=false;
    independent_view_target_=old_target; vp_=old_vp; vs_=old_vs; ps_=old_ps;
    xf_[10]=old_world; xf_[0]=old_view; xf_[1]=old_projection; memcpy(tex_,old_textures,sizeof old_textures);
    invalidate_owned_state();
    return effect_recipe_draws_==before+1;
}

void capture_distortion() {
    using namespace DirectX;
    ++distortion_misses_;
    if(!distortion_shape_checked_) {
        const float expected[15]{0,0,0,-1,0,0,0,-1,0,1,0,0,0,1,0};
        distortion_shape_valid_=!memcmp(reinterpret_cast<const void *>(distortion_diamond),expected,sizeof expected);
        distortion_shape_checked_=true;
        log("native: distortion initialized diamond contract=%u",unsigned(distortion_shape_valid_));
    }
    if(!distortion_shape_valid_) return;
    if(!stereo_selected_ || !stereo_scene_ || !stereo_scene_depth_ || !tex_[0] || !rt_->container ||
       rt_->subresource() || rt_->width()!=256 || rt_->height()!=256 || vs_!=(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1) || ps_ ||
       image_of(tex_[0])!=static_cast<Surface8 *>(stereo_scene_.Get())->img || rs_[D3DRS_ZENABLE] || rs_[D3DRS_ZWRITEENABLE] || rs_[D3DRS_ALPHABLENDENABLE] ||
       tss_[1][D3DTSS_COLOROP]!=D3DTOP_DISABLE) return;
    const auto format=rt_->img->format;
    if(format!=D3DFMT_A8R8G8B8 || static_cast<Surface8 *>(stereo_scene_.Get())->img->format!=format) return;
    stereo_.set_projection(xf_[1],stereo_world_projection_);
    XMFLOAT4X4 original,reference; memcpy(&original,reinterpret_cast<const void *>(distortion_element_+0xa0),64);
    memcpy(&reference,&camera_view_,64);
    const auto original_matrix=XMLoadFloat4x4(&original),inverse=XMMatrixInverse(nullptr,XMLoadFloat4x4(&reference));
    const auto flags=*reinterpret_cast<const uint32_t *>(distortion_element_+0x10c);
    const bool billboard=(flags&1) && !(flags&0x1c0);
    const XMFLOAT3 points[5]{{0,0,0},{-1,0,0},{0,-1,0},{1,0,0},{0,1,0}};
    const unsigned corners[4]{1,2,4,3};
    for(unsigned eye=0;eye<2;++eye) {
        auto &out=distortion_eyes_[eye]; XMFLOAT4X4 view;
        if(!stereo_.scenery_view(eye,camera_view_,out.target,view,out.projection)) return;
        uint32_t cw,ch; copy_size(out.target.width,out.target.height,cw,ch);   // the game's 256 x 256 at the eye's scale
        if(!eye_texture(distortion_source_[eye],out.target.width,out.target.height,format) ||
           !eye_texture(distortion_crop_[eye],cw,ch,format)) return;
        const auto camera_to_eye=inverse*XMLoadFloat4x4(&view);
        auto matrix=original_matrix*camera_to_eye;
        if(effect_camera_flags()&4)matrix=original_matrix*effect_camera_map(flags,false,original_matrix.r[3],camera_to_eye);
        else if(billboard) { matrix=original_matrix; matrix.r[3]=XMVector3TransformCoord(original_matrix.r[3],camera_to_eye); }
        XMStoreFloat4x4(&out.matrix,matrix);
        if(effect_depth_enabled() && !(flags&0x400000)) {
            const auto projection=stereo_.effect_projection(eye,original._43,out.matrix._43,
                *reinterpret_cast<const float *>(distortion_element_+0x128),effect_depth_rule);
            memcpy(&out.projection,&projection,64);
        }
        float low[2]{FLT_MAX,FLT_MAX},high[2]{-FLT_MAX,-FLT_MAX};
        for(unsigned p=0;p<5;++p) {
            const auto clip=XMVector3Transform(XMLoadFloat3(&points[p]),matrix*XMLoadFloat4x4(&out.projection));
            const float w=std::abs(XMVectorGetW(clip)); const float reciprocal=w>0?1.f/w:1.f;
            out.pixel[p][0]=(XMVectorGetX(clip)*reciprocal+1)*.5f*out.target.width;
            out.pixel[p][1]=(1-XMVectorGetY(clip)*reciprocal)*.5f*out.target.height;
            for(unsigned axis=0;axis<2;++axis) {
                const float v=out.pixel[p][axis]; if(!std::isfinite(v)) return;
                low[axis]=(std::min)(low[axis],v); high[axis]=(std::max)(high[axis],v);
            }
        }
        for(unsigned p=0;p<5;++p) for(unsigned a=0;a<2;++a) {
            const float extent=high[a]-low[a]; out.crop[p][a]=(out.pixel[p][a]-low[a])*(extent>=256?255.f/extent:1.f);
        }
        auto &source=static_cast<Texture8 *>(distortion_source_[eye].Get())->img;
        if(!stereo_.snapshot_eye(eye,source)) return;
        auto &crop=static_cast<Texture8 *>(distortion_crop_[eye].Get())->img;
        r_.transition(crop.res,crop.state,D3D12_RESOURCE_STATE_RENDER_TARGET);
        SceneryTarget target; target.width=cw; target.height=ch; target.color=crop.res->GetDesc().Format;
        target.rtv=crop.rtv_handle(this,0); target.view_id=eye+1;
        // The fan consumes only the freshly copied diamond. Clear its exterior for deterministic edge filtering.
        const float zero[4]{}; r_.list->ClearRenderTargetView(target.rtv,zero,0,nullptr);
        struct Vertex {float x,y,z,w;DWORD diffuse;float u,v;}; Vertex vertices[4];
        for(unsigned v=0;v<4;++v) {
            const unsigned p=corners[v]; vertices[v]={out.crop[p][0]*cw/256,out.crop[p][1]*ch/256,0,1,0,
                out.pixel[p][0]/out.target.width,out.pixel[p][1]/out.target.height};
        }
        D3DMATRIX ident; identity(ident);
        if(!effect_recipe_draw(target,distortion_source_[eye].Get(),ident,xf_[1],D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1,
            [&]{draw_up(D3DPT_TRIANGLESTRIP,2,vertices,sizeof(Vertex));})) return;
    }
    distortion_original_crop_=rt_->img; distortion_frame_=r_.frame; distortion_ready_=true;
    --distortion_misses_; ++distortion_pairs_;
#ifdef XI12_SCENE_DEBUG
    const auto &first_eye=distortion_eyes_[0];
    if(dump_ && distortion_dumped_!=r_.frame &&
       std::abs(first_eye.pixel[0][0]/first_eye.target.width-.5f)<.1f &&
       std::abs(first_eye.pixel[0][1]/first_eye.target.height-.5f)<.1f) {
        distortion_dumped_=r_.frame;
        const auto path=dll_dir()+L"\\distortion-"+std::to_wstring(r_.frame)+L"-recipe.txt";
        if(FILE *f=_wfopen(path.c_str(),L"w")) {
            fprintf(f,"frame %llu element %p flags %08x source %p crop %p\n",r_.frame,reinterpret_cast<void *>(distortion_element_),flags,
                image_of(tex_[0])->res,rt_->img->res);
            fprintf(f,"original_matrix");
            for(unsigned n=0;n<16;++n) fprintf(f," %.9g",reinterpret_cast<const float *>(&original)[n]); fprintf(f,"\n");
            for(unsigned eye=0;eye<2;++eye) {
                const auto &e=distortion_eyes_[eye]; fprintf(f,"eye %u size %u %u\n",eye,e.target.width,e.target.height);
                for(unsigned p=0;p<5;++p) fprintf(f,"point %u pixel %.9g %.9g crop %.9g %.9g\n",p,e.pixel[p][0],e.pixel[p][1],e.crop[p][0],e.crop[p][1]);
            }
            fclose(f);
        }
        for(unsigned eye=0;eye<2;++eye) for(unsigned kind=0;kind<2;++kind) {
            auto &img=static_cast<Texture8 *>((kind?distortion_crop_[eye]:distortion_source_[eye]).Get())->img;
            // Ordinary render targets are GPU-only; Image::readback requires an explicitly allocated CPU copy.
            if(img.shadow.empty()) { img.shadow.resize(1); img.shadow[0].resize(size_t(img.width)*img.height*4); }
            img.readback(this,0);
            const auto name=dll_dir()+L"\\distortion-"+std::to_wstring(r_.frame)+L"-"+std::to_wstring(eye)+(kind?L"-crop.bgra":L"-source.bgra");
            if(FILE *f=_wfopen(name.c_str(),L"wb")) { const uint32_t size[2]{img.width,img.height}; fwrite(size,8,1,f); fwrite(img.shadow[0].data(),img.shadow[0].size(),1,f); fclose(f); }
        }
        invalidate_owned_state();
    }
#endif
}
void finish_distortion() {
    struct Vertex {float x,y,z;DWORD diffuse;float u,v;};
    const float points[6][3]{{0,0,0},{-1,0,0},{0,-1,0},{1,0,0},{0,1,0},{-1,0,0}};
    const auto color=*reinterpret_cast<const uint32_t *>(distortion_color);
    const float offset=*reinterpret_cast<const float *>(distortion_element_+0x194);
    for(unsigned eye=0;eye<2;++eye) {
        auto &v=distortion_eyes_[eye]; Vertex vertices[6];
        for(unsigned p=0;p<6;++p) { const unsigned uv=p==5?1:p; vertices[p]={points[p][0],points[p][1],0,p?0x00808080u:color,v.crop[uv][0]/255,v.crop[uv][1]/255}; }
        D3DMATRIX world,projection; memcpy(&world,&v.matrix,64); memcpy(&projection,&v.projection,64);
        world._41+=offset; world._42+=offset;
        if(!effect_recipe_draw(v.target,distortion_crop_[eye].Get(),world,projection,D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1,
            [&]{draw_up(D3DPT_TRIANGLEFAN,4,vertices,sizeof(Vertex));})) ++distortion_misses_;
    }
}
