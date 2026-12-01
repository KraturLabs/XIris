#pragma once
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <vector>
#include <deque>
#include <DirectXMath.h>

namespace xi12::native {
// The selected native processor can use MOVAPS on any matrix row. Ordinary Win32 new/vector<byte|float>
// promises only fundamental alignment, NOT this native ABI. Use an explicit allocator at native heap boundaries.
template<class T> struct NativeAlignedAllocator {
    using value_type=T;
    using is_always_equal=std::true_type;
    NativeAlignedAllocator() noexcept=default;
    template<class U> NativeAlignedAllocator(const NativeAlignedAllocator<U> &) noexcept {}
    T *allocate(std::size_t n) {
        if(n>std::size_t(-1)/sizeof(T))throw std::bad_array_new_length();
        return static_cast<T *>(::operator new(n*sizeof(T),std::align_val_t{alignof(T)>16?alignof(T):16}));
    }
    void deallocate(T *p,std::size_t) noexcept {
        ::operator delete(p,std::align_val_t{alignof(T)>16?alignof(T):16});
    }
    template<class U> bool operator==(const NativeAlignedAllocator<U> &) const noexcept {return true;}
    template<class U> bool operator!=(const NativeAlignedAllocator<U> &) const noexcept {return false;}
};
using NativeFloatVector=std::vector<float,NativeAlignedAllocator<float>>;

class Device;
// The actual production snapshot type is shared with the isolated ABI test. Keep element's native byte layout;
// align BOTH the object and its container allocation. Copy sizeof(element), never sizeof(EyeHalo) (tail padding).
struct alignas(16) EyeHalo {
    alignas(16) uint8_t element[0x194]{};
    Device *device=nullptr;
    uintptr_t source=0;
    DirectX::XMFLOAT3 world{};
    float near_distance=0,far_distance=0,gain=0,main_opacity=0;
};
using EyeHaloQueue=std::deque<EyeHalo,NativeAlignedAllocator<EyeHalo>>;
static_assert(std::is_standard_layout_v<EyeHalo> && alignof(EyeHalo)>=16);
static_assert(offsetof(EyeHalo,element)==0 && sizeof(EyeHalo)%16==0);
static_assert((offsetof(EyeHalo,element)+0x60)%16==0 && (offsetof(EyeHalo,element)+0xa0)%16==0);
static_assert(sizeof(EyeHalo::element)==0x194);
}
