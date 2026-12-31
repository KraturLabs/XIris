// Live shader reload (shader_reload.cpp), the device's part: at the end of Present, with nothing recorded, every pipeline a
// changed file is in is made again. Members of Device (device.cpp); without XI12_SHADER_RELOAD they do nothing.
void reload_shaders() {
#ifdef XI12_SHADER_RELOAD
    if (!pipe_.live.poll()) return;
    r_.wait_idle();
    last_pso_=bound_pso_=stereo_pso_=panel_pso_=framegen_layer_pso_=nullptr;   // (the pipeline cache's)
    LARGE_INTEGER f,a,b;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    std::string file;
    while (pipe_.live.next(file)) {   // (one that turns out not to work comes round again, with its text before)
        pipe_.reload(file);
        if (file=="look_passes") look_passes_.reload_shaders();
        else if (file=="body_glow") glow_pass_.reload_shaders();
        else if (file=="screen_hdr") r_.reload_screen_pass();
        else if (file=="scenery") { if (scenery_) scenery_->color.reload_shaders(); }
        else if (file=="owned_actor_gpu_skin") { if (scenery_) scenery_->actor_color.reload_shaders(); }
        else if (file=="look_motion") { motion_.reload_shaders(); for (LookMotion &m:eye_motion_) m.reload_shaders(); }
        else if (file=="distort_replay") { replay_fan_pso_.Reset(); replay_copy_pso_.Reset(); replay_failed_=false; }
        QueryPerformanceCounter(&b);
        log("native: shader reload: %s.hlsl in place at frame %llu (%.0f ms)",file.c_str(),static_cast<unsigned long long>(r_.frame),
            1000.0*double(b.QuadPart-a.QuadPart)/double(f.QuadPart));
    }
#endif
}
// Live reload of the material data (material_reload.cpp), at the same place: a changed file is taken, the zone's surfaces get
// their labels again, and once a second drawn.txt says what is drawn, where that changed.
void reload_materials() {
#ifdef XI12_SHADER_RELOAD
    if (!scenery_ || !material_reload().on()) return;
    if (scenery_->color.reload_materials()&1) label_scenery();
    static uint64_t listed=0,last=0;
    if (const uint64_t now=GetTickCount64(); now>=listed+1000) {
        listed=now;
        std::vector<std::string> lines;
        for (const auto &[key,asset]:scenery_->registry.surface_assets) if (asset)
            for (unsigned i=0;i<asset->surfaces.size();++i) {
                const auto &s=asset->surfaces[i];
                if (auto line=s.texture ? material_drawn_line(asset->name,i,s.texture_identity,static_cast<Texture8 *>(s.texture.Get())->img,s.label) : std::string(); !line.empty()) lines.push_back(std::move(line));
            }
        std::sort(lines.begin(),lines.end());
        lines.erase(std::unique(lines.begin(),lines.end()),lines.end());
        std::string text="model\tsurface\ttexture\tpicture\toriginal\tlabel\tgrid\n";
        for (const auto &line:lines) text+=line;
        const uint64_t hash=fnv1a(text.data(),text.size());
        if (hash!=last && !lines.empty())
            if (FILE *out=_wfopen((material_reload().folder()+L"\\drawn.txt").c_str(),L"wb")) { fwrite(text.data(),1,text.size(),out); fclose(out); last=hash; }
    }
#endif
}
#ifdef XI12_SHADER_RELOAD
// The material inspector (material_inspect.cpp): at the cut, the world picture complete and the helper not yet at work, what
// our scenery and the characters wrote is read beside what the scenery pass wrote down ...
void inspect_cut() {
    MaterialInspect &m=material_inspect();
    ID3D12Resource *wrote[3]{};
    if (!m.begun() || !scenery_ || !world_depth_ || !world_depth_->res || !backbuffer_ || !sun_targets_.inspect(r_.frame,true,wrote)) return;
    flush_ui();
    r_.ensure_open();
    r_.transition(world_depth_->res,world_depth_->state,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    MaterialInspect::Frame f;
    f.surface=wrote[0]; f.lamps=wrote[1]; f.sun_depth=wrote[2]; f.depth=r_.srv_cpu.at(world_depth_->srv);
    f.depth_step=world_depth_->format==D3DFMT_D16 || world_depth_->format==D3DFMT_D16_LOCKABLE ? 1.f/65535 : 1.f/16777215;
    memcpy(f.projection,&scenery_->main_projection,64); f.jitter[0]=jitter_now_[0]; f.jitter[1]=jitter_now_[1];
    f.window_width=backbuffer_->width(); f.window_height=backbuffer_->height(); f.window_format=backbuffer_->img->res->GetDesc().Format;
    m.cut(r_,f);
    sun_targets_.inspect(r_.frame,false,wrote);
    invalidate_owned_state();
}
// ... and at Present the view, if one is on, takes the window.
void inspect_show() {
    flush_ui();
    if (material_inspect().show(r_,*backbuffer_->img)) invalidate_owned_state();
}
#endif
// What is wrong with a file now, for the panel's notice on the screen.
std::string reload_notice() const {
#ifdef XI12_SHADER_RELOAD
    const std::string shaders=pipe_.live.notice();
    return shaders.empty() ? material_reload().notice() : shaders;
#else
    return {};
#endif
}
#ifdef XI12_SCENE_DEBUG
// The device test's ground: two squares side by side, each with a texture of its own (8 x 8 DXT1), drawn by our scenery's own
// pass into a picture of this function's, in the material check's colours. Returns the materials seen at four places, a byte
// each from the lowest: the left square's left and right half, then the right square's (0 to 12 as in material_grids.inc; 254:
// green, its texture has a map; 253: another colour). `value` 0: the materials; 1: the maps; 2: ends it. From 16 on (the test's
// "inspect" + 16): drawn as in the game, asked by the inspector (material_inspect.cpp) and its view, if one is on, laid over it;
// returns the colour (0xRRGGBB) of pixel value - 16, counted along the rows of 64.
uint64_t test_material(unsigned value) {
    if (!scenery_) return UINT64_MAX;
    auto &registry=scenery_->registry; auto &color=scenery_->color;
    static SceneryInputs light; static uint32_t no_bias=0;
    constexpr uint64_t kKey=0x7E57;
    if (value==2) { registry.objects.erase(kKey); registry.surface_assets.erase(kKey); return 0; }
    if (publish_material_labels()) label_scenery();
    if (!registry.surface_assets.count(kKey)) {
        auto asset=std::make_shared<SceneryAsset>();
        memcpy(asset->name,"test ground     ",16);
        asset->covered=true; asset->bounds.min={-1,-1,0}; asset->bounds.max={1,1,1};
        for (unsigned i=0;i<2;++i) {
            ScenerySurface s;
            Microsoft::WRL::ComPtr<IDirect3DTexture8> texture; D3DLOCKED_RECT to{};
            if (FAILED(CreateTexture(8,8,1,0,D3DFMT_DXT1,D3DPOOL_MANAGED,&texture)) || FAILED(texture->LockRect(0,&to,nullptr,0))) return UINT64_MAX;
            for (unsigned b=0;b<4;++b) { const uint8_t block[8]{uint8_t(0x10+i),0x84,uint8_t(0x10+i),0x84,0,0,0,0}; memcpy(static_cast<uint8_t *>(to.pBits)+b/2*to.Pitch+b%2*8,block,8); }
            texture->UnlockRect(0);
            texture.As(&s.texture);
            const float left=i ? 0.f : -1.f;
            for (unsigned c=0;c<4;++c) {
                SceneryVertex v{}; const float u=float(c&1),w=float(c>>1);
                v.position={left+u,1-2*w,.5f}; v.normal={0,0,-1}; v.color=0xFFFFFFFF; v.uv={u,w}; v.tangent={1,0,0};
                s.vertices.push_back(v);
            }
            s.indices={0,1,2,2,1,3}; s.two_sided=true; s.texture_identity=0x1001+i;
            s.label=material_label(s.texture_identity,asset->name);
            asset->surfaces.push_back(std::move(s));
        }
        registry.surface_assets[kKey]=asset;
        light.ready=true;
        SceneObject &o=registry.objects[kKey];
        o.key=kKey; o.owned=true; o.status=SceneStatus::Current; o.admission=SceneryAdmission::Ordinary; o.area_input=&light;
        DirectX::XMStoreFloat4x4(&o.world,DirectX::XMMatrixIdentity());
        for (auto &lod:o.lods) lod=asset;
        for (auto &bias:registry.scenery_layout.bias) if (!bias) bias=uintptr_t(&no_bias);
        ++registry.surface_version;
    }
    constexpr UINT kSide=64;
    Image picture,depth;
    uint64_t seen=UINT64_MAX;
    Microsoft::WRL::ComPtr<ID3D12Resource> extra[4]; UINT views[4]{UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX};
    const bool asks=value>=16;
    const unsigned extras=asks ? 4 : 3;
    bool ok=picture.create(this,kSide,kSide,1,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,true) &&
        depth.create(this,kSide,kSide,1,1,D3DUSAGE_DEPTHSTENCIL,D3DFMT_D24S8,D3DPOOL_DEFAULT,false);
    const DXGI_FORMAT formats[4]{DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R32G32_UINT,DXGI_FORMAT_R32G32_UINT};   // the sun's share, our depth, the surface, the lamp surface (LookSunTargets)
    D3D12_CPU_DESCRIPTOR_HANDLE targets[4]{};
    for (unsigned i=0;i<extras && ok;++i) {
        D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{}; d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width=d.Height=kSide; d.DepthOrArraySize=d.MipLevels=1;
        d.Format=formats[i]; d.SampleDesc.Count=1; d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        ok=SUCCEEDED(r_.dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&extra[i]))) &&
            (views[i]=r_.rtv_cpu.alloc())!=UINT_MAX;
        if (ok) { r_.dev->CreateRenderTargetView(extra[i].Get(),nullptr,r_.rtv_cpu.at(views[i])); targets[i]=r_.rtv_cpu.at(views[i]); }
    }
    if (ok && color.own_ready()) {
        const float grey[4]{.02f,.02f,.02f,1};
        r_.ensure_open();
        r_.transition(picture.res,picture.state,D3D12_RESOURCE_STATE_RENDER_TARGET);
        r_.transition(depth.res,depth.state,D3D12_RESOURCE_STATE_DEPTH_WRITE);
        r_.list->ClearRenderTargetView(picture.rtv_handle(this,0),grey,0,nullptr);
        r_.list->ClearDepthStencilView(depth.dsv_handle(this),D3D12_CLEAR_FLAG_DEPTH|D3D12_CLEAR_FLAG_STENCIL,1,0,0,nullptr);
        color.material_maps(value ? 1.f : 0.f,material_pack_dir(),!asks,true);
        D3D12_SAMPLER_DESC sampler{}; sampler.Filter=D3D12_FILTER_MIN_MAG_MIP_POINT; sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        sampler.MaxAnisotropy=1; sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_NEVER; sampler.MaxLOD=D3D12_FLOAT32_MAX;
        color.material_state({sampler,sampler});
        color.sun_targets(targets);
        DirectX::XMFLOAT4X4 one; DirectX::XMStoreFloat4x4(&one,DirectX::XMMatrixIdentity());
        color.render(registry,picture,depth,one,{0,0,0},nullptr,one);
        color.sun_targets(nullptr);
#ifdef XI12_SHADER_RELOAD
        if (MaterialInspect &m=material_inspect(); asks && m.begun()) {
            constexpr auto readable=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            for (unsigned i=1;i<4;++i) { D3D12_RESOURCE_STATES state=D3D12_RESOURCE_STATE_RENDER_TARGET; r_.transition(extra[i].Get(),state,readable); }
            r_.transition(depth.res,depth.state,readable);
            MaterialInspect::Frame f;
            f.surface=extra[2].Get(); f.lamps=extra[3].Get(); f.sun_depth=extra[1].Get(); f.depth=r_.srv_cpu.at(depth.srv); f.depth_step=1.f/16777215;
            memcpy(f.projection,&one,64);
            f.window_width=f.window_height=kSide; f.window_format=picture.res->GetDesc().Format;
            m.cut(r_,f);
            m.show(r_,picture);
            m.finish(r_);
        }
#endif
        const bool read=picture.readback(this,0);
        if (read && asks) {
            const uint8_t *p=picture.shadow[0].data()+((value-16)%(kSide*kSide))*4;
            seen=uint64_t(p[2])<<16|uint64_t(p[1])<<8|p[0];
        } else if (read) {
            static constexpr float classes[13][3]{{.22f,.22f,.22f},{.52f,.60f,.72f},{.66f,.32f,.12f},{.12f,.78f,.93f},{.93f,.73f,.25f},{.46f,.22f,.12f},
                {.8f,.94f,1},{.70f,.26f,.75f},{.91f,.78f,.62f},{.25f,.70f,.18f},{.42f,.84f,1},{.81f,.38f,.20f},{.12f,.33f,.85f}};   // (scenery_renderer.cpp's check view)
            seen=0;
            for (unsigned at=0;at<4;++at) {
                const uint8_t *p=picture.shadow[0].data()+(kSide/2*kSide+kSide/8+at*kSide/4)*4;   // (blue first)
                uint64_t kind=253;
                if (value) kind=p[1]>p[2]+60 ? 254 : 253;
                else for (unsigned k=0;k<13;++k) {
                    bool same=true;
                    for (unsigned c=0;c<3;++c) same&=std::abs(int(p[2-c])-int(classes[k][c]*255+.5f))<=3;
                    if (same) kind=k;
                }
                seen|=kind<<(8*at);
            }
        }
    }
    for (unsigned i=0;i<extras;++i) { r_.release_later(extra[i].Detach()); r_.rtv_cpu.release(views[i]); }
    picture.destroy(this); depth.destroy(this);
    return seen;
}
// The device test (tests/device-test.cpp) reaches no world, so it asks for our own passes here (`make`), and whether they are
// there: 15 for all.
uint64_t test_passes(bool make) {
    if (!scenery_) return 0;
    if (make) {
        if (!look_passes_.init(r_) || !motion_.init(r_)) return 0;
        r_.set_hdr(true); r_.set_hdr(false);   // (its pass; the window goes back at once)
    }
    OwnedActorGpuSkin skin;   // (the device lets its own go without a game)
    return uint64_t(look_passes_.ready())|uint64_t(glow_pass_.ready(r_,DXGI_FORMAT_B8G8R8A8_UNORM))<<1|uint64_t(scenery_->color.own_ready() && scenery_->color.cut_ready())<<2|uint64_t(skin.init(r_))<<3;
}
#endif
