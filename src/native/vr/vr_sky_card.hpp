#pragma once
#include "d3d8.hpp"
#include <DirectXMath.h>
#include <cmath>

namespace xi12::native {
// Reorient a distant screen-parallel camera-space card without moving its centre.
// The caller restricts this to fixed-function two-triangle scene draws.
inline bool sky_card_matrix(const D3DMATRIX &view,const D3DMATRIX &world,
    const D3DMATRIX &view_from_camera,const D3DMATRIX &eye_projection,DirectX::XMFLOAT3 up,D3DMATRIX &result) {
    using namespace DirectX;
    auto load=[](const D3DMATRIX &m){XMFLOAT4X4 v;memcpy(&v,&m,sizeof v);return XMLoadFloat4x4(&v);};
    if(!XMMatrixIsIdentity(load(view))) return false;
    const float zlen=std::sqrt(world._31*world._31+world._32*world._32+world._33*world._33);
    if(zlen<1e-6f || std::fabs(world._33/zlen)<.9f) return false;
    const auto center=XMVectorSet(world._41,world._42,world._43,1);
    if(XMVectorGetX(XMVector3LengthSq(center))<400.f) return false;
    const auto eye=XMMatrixInverse(nullptr,load(view_from_camera)).r[3];
    const auto delta=XMVectorSubtract(eye,center);
    if(XMVectorGetX(XMVector3LengthSq(delta))<1e-6f) return false;
    const auto forward=XMVector3Normalize(delta);
    auto right=XMVector3Cross(XMLoadFloat3(&up),forward);
    if(XMVectorGetX(XMVector3LengthSq(right))<.0025f) return false;
    right=XMVector3Normalize(right);
    const auto top=XMVector3Cross(forward,right);
    const XMMATRIX rotation(right,top,forward,XMVectorSet(0,0,0,1));
    const auto turn=XMMatrixTranslation(-world._41,-world._42,-world._43)*rotation*
        XMMatrixTranslation(world._41,world._42,world._43);
    // Build from local vertices, not projected positions: inverse-projection
    // cancellation at a distant card can push one eye beyond the far clip plane.
    XMFLOAT4X4 output;XMStoreFloat4x4(&output,load(world)*turn*load(view_from_camera)*load(eye_projection));
    memcpy(&result,&output,sizeof result);return true;
}
}
