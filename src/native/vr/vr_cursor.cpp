#include "vr_cursor.hpp"
#include "game.hpp"
#include "xi.hpp"
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
namespace xi12::native {
using namespace DirectX;
VrCursor *VrCursor::live_=nullptr;
namespace {
XMMATRIX load(const D3DMATRIX &m){XMFLOAT4X4 f;memcpy(&f,&m,64);return XMLoadFloat4x4(&f);}
void store(D3DMATRIX &m,FXMMATRIX v){XMFLOAT4X4 f;XMStoreFloat4x4(&f,v);memcpy(&m,&f,64);}
bool slots(const std::vector<uintptr_t> &sites,uintptr_t from,uintptr_t to){
    for(auto site:sites){
        if(*reinterpret_cast<uintptr_t *>(site)!=from || !game::write_code(site,&to,sizeof to))return false;
    }
    return true;
}
}
bool VrCursor::init(){
    if(!discover_vr_cursor(ClientText::loaded(uintptr_t(GetModuleHandleW(L"FFXiMain.dll"))),layout_)){
        log("native: VR target cursor contract unresolved; retaining panel cursor");return false;
    }
    live_=this;
    if(!slots(layout_.project_slots,layout_.project,uintptr_t(&project_hook)) ||
        !slots(layout_.object_slots,layout_.object,uintptr_t(&object_hook))){shutdown();return false;}
    log("native: VR target cursor ready; actor/object vtables=%u/%u position=+0x%X",
        unsigned(layout_.project_slots.size()),unsigned(layout_.object_slots.size()),layout_.object_position);
    return true;
}
void VrCursor::shutdown(){
    // Roll back only slots we actually own (also covers partial installation).
    for(auto s:layout_.project_slots)if(*reinterpret_cast<uintptr_t *>(s)==uintptr_t(&project_hook))game::write_code(s,&layout_.project,4);
    for(auto s:layout_.object_slots)if(*reinterpret_cast<uintptr_t *>(s)==uintptr_t(&object_hook))game::write_code(s,&layout_.object,4);
    layout_={};enabled_=valid_=false;if(live_==this)live_=nullptr;
}
void VrCursor::record(const float *world,const float *screen,bool success){
    if(!enabled_)return;
    valid_=success;
    for(unsigned i=0;i<3;++i)valid_ &=std::isfinite(world[i]);
    for(unsigned i=0;i<2;++i)valid_ &=std::isfinite(screen[i]);
    if(valid_){
#ifdef XI12_SCENE_DEBUG
        if(!anchors)log("native: VR target first anchor world=[%.3f %.3f %.3f] screen=[%.3f %.3f]",world[0],world[1],world[2],screen[0],screen[1]);
#endif
        memcpy(world_,world,sizeof world_);memcpy(screen_,screen,sizeof screen_);++anchors;
    }
}
uint8_t __fastcall VrCursor::project_hook(uintptr_t actor,void *,float *v,uintptr_t a,uintptr_t b){
    auto &s=*live_;float world[3];memcpy(world,v,sizeof world);
    const auto r=reinterpret_cast<Project>(s.layout_.project)(actor,nullptr,v,a,b);s.record(world,v,r!=0);return r;
}
uint8_t __fastcall VrCursor::object_hook(uintptr_t actor,void *,float *v,uintptr_t a,uintptr_t b){
    auto &s=*live_;float world[3];memcpy(world,reinterpret_cast<void *>(actor+s.layout_.object_position),sizeof world);
    const auto r=reinterpret_cast<Project>(s.layout_.object)(actor,nullptr,v,a,b);s.record(world,v,r!=0);
    if(s.enabled_ && s.valid_)++s.object_anchors;return r;
}
bool VrCursor::matches(const void *data,UINT stride,UINT count)const{
    if(!enabled_ || !valid_ || stride<16 || count<3 || count>64)return false;
    float left=1e20f,top=1e20f,right=-1e20f,bottom=-1e20f;
    for(UINT i=0;i<count;++i){
        const auto *v=reinterpret_cast<const float *>(static_cast<const uint8_t *>(data)+size_t(i)*stride);
        if(!std::isfinite(v[0]) || !std::isfinite(v[1]))return false;
        left=std::min(left,v[0]);right=std::max(right,v[0]);top=std::min(top,v[1]);bottom=std::max(bottom,v[1]);
    }
    return right-left<=96 && bottom-top<=96 && std::abs((left+right)*.5f-screen_[0])<=64 &&
        std::abs((top+bottom)*.5f-screen_[1])<=96;
}
bool VrCursor::screen_to_clip(UINT height,const D3DMATRIX &view,const D3DMATRIX &projection,
    const D3DMATRIX &base,const D3DMATRIX &flat,D3DMATRIX &result)const{
    if(!valid_ || !height || flat._22<=0)return false;
    const auto b=load(base),ref=load(view),p=load(projection);
    const auto anchor=XMVector3TransformCoord(XMVectorSet(world_[0],world_[1],world_[2],1),b);
    const float distance=XMVectorGetX(XMVector3Length(anchor));if(distance<.001f)return false;
    const auto forward=XMVectorScale(anchor,1/distance);
    auto right=XMVector3Cross(forward,XMVectorScale(b.r[1],base._22<0 ? -1.f:1.f));
    if(XMVectorGetX(XMVector3LengthSq(right))<.0025f)return false;
    // Full UI surface height, not this small draw's viewport. World-like size,
    // bounded to 0.3..1.5 of the monitor's apparent size (VR-C reference).
    const float k=std::clamp(8.f,.3f*distance,1.5f*distance)/(.5f*height*flat._22)*scale;
    right=XMVectorScale(XMVector3Normalize(right),k);
    const auto down=XMVectorScale(XMVector3Cross(right,forward),-1);
    const auto origin=XMVectorSetW(XMVectorSubtract(anchor,XMVectorAdd(XMVectorScale(right,screen_[0]),XMVectorScale(down,screen_[1]))),1);
    store(result,XMMATRIX(right,down,XMVectorZero(),origin)*XMMatrixInverse(nullptr,b)*ref*p);
    XMStoreFloat4(reinterpret_cast<XMFLOAT4 *>(&result._31),XMVector4Transform(XMVectorSet(world_[0],world_[1],world_[2],1),ref*p));
    return true;
}
}
