// Scope the native common element draw, including its MMB branch before virtual +48.
// The shared ordered dispatch identifies the verified common method; matrices do not.
static inline uintptr_t effect_space_common=0;
uintptr_t effect_space_element_=0;
uint32_t effect_space_flags_=0;
uint64_t effect_space_calls_=0,effect_space_prepared_=0;
bool stereo_effect_camera_=false;
void install_effect_viewspace(const ClientText &t) {
    if(!effect_element.builder && discover_effect_element(t)) {log("native: effect coordinate producer unavailable; original path retained");return;}
    const auto common=t.find("83 EC 50 8D 44 24 0C 55 8B E9 51 D9 85 38 01 00 00 D8 8D 34 01 00 00");
    const auto callback=t.find("8B 4C 24 04 8B 01 FF 60 2C");
    const auto drain=t.find("8B 46 0C 8B 7E 04 50 FF 56 08 83 C4 04 C7 46 14 00 00 00 00 85 FF 8B F7");
    if(!common || !callback || !drain || !t.matches(common+0x3b,"8B 8D 0C 01 00 00") || !t.matches(common+0x306,"C3") ||
       !t.matches(effect_element.builder+0x5f,"A8 04 74 53 A8 08 74 4F 8D AB A0 00 00 00 8D 73 60")) {
        log("native: effect coordinate/ABI contract missing; original path retained");return;
    }
    effect_space_common=common;
    log("native: effect coordinate scope uses shared ordered dispatch");
}
void remove_effect_viewspace() {
    effect_space_common=effect_space_element_=0;effect_space_flags_=0;
    log("native: effect coordinate scopes=%llu prepared_draws=%llu",effect_space_calls_,effect_space_prepared_);
}

uint32_t effect_camera_flags() const {
    if(!effect_space_element_ || !(effect_space_flags_&4))return 0;
#ifdef XI12_SCENE_DEBUG
    if(scenery_ && scenery_->inspection.effect_viewspace==0)return 0;
#endif
    return effect_space_flags_;
}
