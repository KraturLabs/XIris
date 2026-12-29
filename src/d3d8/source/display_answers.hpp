// What Windows says about the display and the picture formats, kept from when it last gave an answer (issue 388).
//
// Windows' Direct3D object belongs to the displays there were when it was made. When they change under a running game
// (a remote desktop such as Parsec connects), it can answer "not available" to everything. The game asks before each
// picture it makes (D3DXCheckTextureRequirements), never looks whether the first answer failed, and then finds no format
// it can use: blank item icons, and a character that is gone once its gear changes. The graphics card is still the same
// one, so what was true at the start still is.
#pragma once
#include <d3d9.h>
#include <map>
#include <mutex>
#include <tuple>

template <class Windows, class Caps>
class DisplayAnswers
{
public:
	DisplayAnswers(Windows *windows, UINT adapters) : windows_(windows)
	{
		D3DDISPLAYMODE mode;
		for (UINT i = 0; i < adapters; ++i)
			display_mode(i, &mode);
	}

	HRESULT display_mode(UINT adapter, D3DDISPLAYMODE *out)
	{
		if (!out) return D3DERR_INVALIDCALL;
		std::lock_guard<std::mutex> hold(lock_);
		return mode(adapter, *out);
	}

	HRESULT format(UINT adapter, D3DDEVTYPE type, D3DFORMAT screen, DWORD usage, D3DRESOURCETYPE resource, D3DFORMAT asked)
	{
		std::lock_guard<std::mutex> hold(lock_);
		const auto key = std::make_tuple(adapter, type, screen, usage, resource, asked);
		const auto known = formats_.find(key);
		if (known != formats_.end()) return known->second;
		const HRESULT hr = windows_->CheckDeviceFormat(adapter, type, screen, usage, resource, asked);
		// "No" is kept only while Windows answers at all.
		D3DDISPLAYMODE now;
		if (SUCCEEDED(hr) || SUCCEEDED(windows_->GetAdapterDisplayMode(adapter, &now))) formats_[key] = hr;
		return hr;
	}

	// `ask` fills a Caps from Windows; its first success is the answer from then on.
	template <class Ask>
	HRESULT caps(UINT adapter, D3DDEVTYPE type, Caps *out, Ask ask)
	{
		std::lock_guard<std::mutex> hold(lock_);
		const auto key = std::make_pair(adapter, type);
		const auto known = caps_.find(key);
		if (known != caps_.end()) { *out = known->second; return D3D_OK; }
		const HRESULT hr = ask(out);
		if (SUCCEEDED(hr)) caps_[key] = *out;
		return hr;
	}

	// Once each time Windows stops answering: true until read (the log's line).
	bool stopped() { std::lock_guard<std::mutex> hold(lock_); const bool s = news_; news_ = false; return s; }

private:
	HRESULT mode(UINT adapter, D3DDISPLAYMODE &out)
	{
		D3DDISPLAYMODE now = {};
		const HRESULT hr = windows_->GetAdapterDisplayMode(adapter, &now);
		if (SUCCEEDED(hr)) { modes_[adapter] = out = now; failing_ = false; return hr; }
		const auto known = modes_.find(adapter);
		if (known == modes_.end()) return hr;
		if (!failing_) failing_ = news_ = true;
		out = known->second;
		return D3D_OK;
	}

	Windows *windows_;
	std::mutex lock_;
	bool failing_ = false, news_ = false;
	std::map<UINT, D3DDISPLAYMODE> modes_;
	std::map<std::tuple<UINT, D3DDEVTYPE, D3DFORMAT, DWORD, D3DRESOURCETYPE, D3DFORMAT>, HRESULT> formats_;
	std::map<std::pair<UINT, D3DDEVTYPE>, Caps> caps_;
};
