#pragma once

#include "d3d8.hpp"
#include <cmath>
#include <dxgiformat.h>

namespace xi12::native
{
	// A depth format's typeless family (what a depth that is also read is made in) and the format it is read in.
	inline bool eye_depth_formats(DXGI_FORMAT depth,DXGI_FORMAT &family,DXGI_FORMAT &read) {
		switch (depth) {
		case DXGI_FORMAT_D24_UNORM_S8_UINT: family=DXGI_FORMAT_R24G8_TYPELESS; read=DXGI_FORMAT_R24_UNORM_X8_TYPELESS; return true;
		case DXGI_FORMAT_D32_FLOAT: family=DXGI_FORMAT_R32_TYPELESS; read=DXGI_FORMAT_R32_FLOAT; return true;
		case DXGI_FORMAT_D16_UNORM: family=DXGI_FORMAT_R16_TYPELESS; read=DXGI_FORMAT_R16_UNORM; return true;
		case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: family=DXGI_FORMAT_R32G8X24_TYPELESS; read=DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; return true;
		default: return false;
		}
	}

	struct EffectDepthRule
	{
		float cutoff=0, rate=0, scale=0;
		bool valid=false;
		float term(float z,float offset) const {
			z=std::abs(z); if(z>cutoff) return 0;
			const float f=1-z*rate; return f*f*f*scale*offset;
		}
		// The game subtracts this term from both near and far before building its projection.
		D3DMATRIX for_eye(D3DMATRIX projection,float game_z,float eye_z,float offset) const {
			if(!valid || !offset || !projection._34) return projection;
			const double slope=double(projection._33)/projection._34;
			const double intercept=double(projection._43)/std::abs(projection._34);
			if(!(slope>1) || !std::isfinite(slope) || !std::isfinite(intercept)) return projection;
			const double delta=double(term(game_z,offset))-term(eye_z,offset);
			const double near_z=-intercept/slope+delta,far_z=-intercept/(slope-1)+delta;
			if(!(near_z>0 && far_z>near_z)) return projection;
			const double corrected=far_z/(far_z-near_z);
			projection._33=float(projection._34*corrected);
			projection._43=float(-std::abs(projection._34)*near_z*corrected);
			return projection;
		}
	};
	struct EyeDepthDelta
	{
		float slope, intercept;

		void apply(D3DMATRIX &projection) const
		{
			projection._33 += projection._34 * slope;
			projection._43 += std::abs(projection._34) * intercept;
		}
	};

	inline EyeDepthDelta eye_depth_delta(const D3DMATRIX &reference, float near_z)
	{
		const float slope = reference._33 / reference._34;
		const float intercept = reference._43 / std::abs(reference._34);
		const float far_z = slope > 1.f ? -intercept / (slope - 1.f) : 0.f;
		const float eye_slope = far_z > near_z ? far_z / (far_z - near_z) : 1.f;
		return {eye_slope - slope, -near_z * eye_slope - intercept};
	}
}
