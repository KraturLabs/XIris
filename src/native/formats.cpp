// D3D8 formats -> DXGI. Luminance and alpha-only formats keep their D3D8 meaning through the SRV component mapping.

#include "native.hpp"
#include <algorithm>

namespace xi12::native
{
	namespace
	{
		constexpr UINT map4(UINT r, UINT g, UINT b, UINT a) { return D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(r, g, b, a); }
		constexpr UINT R = D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0;
		constexpr UINT G = D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_1;
		constexpr UINT ONE = D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1;
		constexpr UINT ZERO = D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_0;

		FormatInfo make(DXGI_FORMAT f, UINT bytes, bool block = false, UINT mapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING)
		{
			FormatInfo i;
			i.dxgi = i.srv = f;
			i.bytes = bytes;
			i.block = block;
			i.mapping = mapping;
			return i;
		}
	}

	const FormatInfo &format_info(D3DFORMAT f)
	{
		static const FormatInfo unknown = {};
		static const std::unordered_map<DWORD, FormatInfo> table = [] {
			std::unordered_map<DWORD, FormatInfo> t;
			t[D3DFMT_A8R8G8B8] = make(DXGI_FORMAT_B8G8R8A8_UNORM, 4);
			t[D3DFMT_X8R8G8B8] = make(DXGI_FORMAT_B8G8R8X8_UNORM, 4);
			t[D3DFMT_R5G6B5] = make(DXGI_FORMAT_B5G6R5_UNORM, 2);
			t[D3DFMT_X1R5G5B5] = make(DXGI_FORMAT_B5G5R5A1_UNORM, 2, false, map4(R, G, 2, ONE));
			t[D3DFMT_A1R5G5B5] = make(DXGI_FORMAT_B5G5R5A1_UNORM, 2);
			{
				FormatInfo i = make(DXGI_FORMAT_B4G4R4A4_UNORM, 2);
				t[D3DFMT_A4R4G4B4] = i;
				i.mapping = map4(R, G, 2, ONE);
				t[D3DFMT_X4R4G4B4] = i;
			}
			t[D3DFMT_A8] = make(DXGI_FORMAT_A8_UNORM, 1);
			t[D3DFMT_L8] = make(DXGI_FORMAT_R8_UNORM, 1, false, map4(R, R, R, ONE));
			t[D3DFMT_A8L8] = make(DXGI_FORMAT_R8G8_UNORM, 2, false, map4(R, R, R, G));
			t[D3DFMT_A4L4] = make(DXGI_FORMAT_R8_UNORM, 1);   // rare; left unconverted
			t[D3DFMT_V8U8] = make(DXGI_FORMAT_R8G8_SNORM, 2, false, map4(R, G, ONE, ONE));
			t[D3DFMT_Q8W8V8U8] = make(DXGI_FORMAT_R8G8B8A8_SNORM, 4);
			t[D3DFMT_V16U16] = make(DXGI_FORMAT_R16G16_SNORM, 4, false, map4(R, G, ONE, ONE));
			t[D3DFMT_DXT1] = make(DXGI_FORMAT_BC1_UNORM, 8, true);
			t[D3DFMT_DXT2] = make(DXGI_FORMAT_BC2_UNORM, 16, true);
			t[D3DFMT_DXT3] = make(DXGI_FORMAT_BC2_UNORM, 16, true);
			t[D3DFMT_DXT4] = make(DXGI_FORMAT_BC3_UNORM, 16, true);
			t[D3DFMT_DXT5] = make(DXGI_FORMAT_BC3_UNORM, 16, true);
			{
				FormatInfo d = make(DXGI_FORMAT_D24_UNORM_S8_UINT, 4);
				d.depth = true;
				d.dxgi = DXGI_FORMAT_R24G8_TYPELESS;
				d.srv = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
				t[D3DFMT_D24S8] = d;
				t[D3DFMT_D24X8] = d;
				t[D3DFMT_D24X4S4] = d;
				FormatInfo d16 = make(DXGI_FORMAT_D16_UNORM, 2);
				d16.depth = true;
				d16.dxgi = DXGI_FORMAT_R16_TYPELESS;
				d16.srv = DXGI_FORMAT_R16_UNORM;
				t[D3DFMT_D16] = d16;
				t[D3DFMT_D16_LOCKABLE] = d16;
				t[D3DFMT_D15S1] = d16;
				FormatInfo d32 = make(DXGI_FORMAT_D32_FLOAT, 4);
				d32.depth = true;
				d32.dxgi = DXGI_FORMAT_R32_TYPELESS;
				d32.srv = DXGI_FORMAT_R32_FLOAT;
				t[D3DFMT_D32] = d32;
			}
			return t;
		}();
		const auto it = table.find(static_cast<DWORD>(f));
		return it == table.end() ? unknown : it->second;
	}

	UINT row_pitch(D3DFORMAT f, UINT width)
	{
		const FormatInfo &i = format_info(f);
		if (i.block)
			return (std::max)(1u, (width + 3) / 4) * i.bytes;
		return width * i.bytes;
	}

	UINT row_count(D3DFORMAT f, UINT height)
	{
		return format_info(f).block ? (std::max)(1u, (height + 3) / 4) : height;
	}
}
