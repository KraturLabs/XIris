#pragma once
#include <DirectXMath.h>
#include <cstdint>

namespace xi12::native {
// Native bit 4 is a camera-relative direction frame; 4+8 is already in view space.
// Billboards retain their published basis while their centre changes view direction.
inline DirectX::XMMATRIX effect_camera_map(uint32_t flags,bool batch,DirectX::FXMVECTOR centre,
    DirectX::FXMMATRIX camera_to_eye) {
    using namespace DirectX;
    if((flags&12)==12)return XMMatrixIdentity();
    auto direction=camera_to_eye;direction.r[3]=XMVectorSet(0,0,0,1);
    if((flags&1) && !(flags&0x1c0) && !batch)
        return XMMatrixTranslationFromVector(XMVector3TransformCoord(centre,direction)-centre);
    return direction;
}
}
