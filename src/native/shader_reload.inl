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
// What is wrong with a file now, for the panel's notice on the screen.
std::string reload_notice() const {
#ifdef XI12_SHADER_RELOAD
    return pipe_.live.notice();
#else
    return {};
#endif
}
#ifdef XI12_SCENE_DEBUG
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
