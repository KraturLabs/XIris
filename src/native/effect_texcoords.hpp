#pragma once
#include <DirectXMath.h>
namespace xi12::native {
// The texture generator consumes directions: eye translation must never enter this rotation.
inline DirectX::XMVECTOR effect_texture_rotation(DirectX::FXMMATRIX camera_to_eye) {
    auto rotation=camera_to_eye;rotation.r[3]=DirectX::XMVectorSet(0,0,0,1);
    return DirectX::XMQuaternionNormalize(DirectX::XMQuaternionRotationMatrix(rotation));
}
}
