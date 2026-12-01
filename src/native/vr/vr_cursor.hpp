#pragma once
#include "d3d8.hpp"
#include "vr_cursor_discovery.hpp"
namespace xi12::native {
class VrCursor {
public:
    ~VrCursor(){shutdown();}
    bool init();
    void shutdown();
    void frame(bool enabled){enabled_=enabled;valid_=false;}
    bool matches(const void *,UINT stride,UINT vertices) const;
    bool screen_to_clip(UINT surface_height,const D3DMATRIX &view,const D3DMATRIX &projection,
        const D3DMATRIX &base,const D3DMATRIX &flat,D3DMATRIX &result) const;
    float scale=1;
    uint64_t anchors=0,draws=0,object_anchors=0;
private:
    using Project=uint8_t (__fastcall *)(uintptr_t,void *,float *,uintptr_t,uintptr_t);
    static uint8_t __fastcall project_hook(uintptr_t,void *,float *,uintptr_t,uintptr_t);
    static uint8_t __fastcall object_hook(uintptr_t,void *,float *,uintptr_t,uintptr_t);
    void record(const float *,const float *,bool);
    static VrCursor *live_;
    VrCursorLayout layout_;
    float world_[3]{},screen_[2]{};
    bool enabled_=false,valid_=false;
};
}
