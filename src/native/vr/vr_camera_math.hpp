#pragma once
#include <DirectXMath.h>
#include <cmath>

namespace xi12::native {
// Optional VR-C "level": cancel the orbit pitch, not the orbit translation.
// Default-off is essential: cancelling pitch makes an orbit look like a lift.
inline DirectX::XMMATRIX vr_level_from_camera(float up_y, float up_z, bool level) {
    const float sign = up_y < 0 ? -1.f : 1.f;
    return DirectX::XMMatrixRotationX(level ? std::atan2(-up_z * sign, std::abs(up_y)) : 0.f);
}
}
