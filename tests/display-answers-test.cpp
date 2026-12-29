// The display and format answers kept for the game (src/d3d8/source/display_answers.hpp), offline: a Windows that stops
// answering, as when Parsec connects, changes nothing the game was already told (issue 388).
#include "display_answers.hpp"
#include <cstdio>
#include <cstdlib>
unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

struct Fake
{
	bool answers = true;
	UINT width = 1920;
	HRESULT GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE *m)
	{
		if (!answers || adapter) return D3DERR_NOTAVAILABLE;   // (as Windows: what the caller passed is left as it was)
		*m = { width, 1080, 60, D3DFMT_X8R8G8B8 };
		return D3D_OK;
	}
	HRESULT CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT screen, DWORD, D3DRESOURCETYPE, D3DFORMAT asked)
	{
		return answers && screen == D3DFMT_X8R8G8B8 && asked != D3DFMT_R8G8B8 ? D3D_OK : D3DERR_NOTAVAILABLE;
	}
};

int main()
{
	Fake windows;
	DisplayAnswers<Fake, int> kept(&windows, 1);
	const auto format = [&](D3DFORMAT f) { return kept.format(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, f); };
	const auto caps = [&](int *out) { return kept.caps(0, D3DDEVTYPE_HAL, out, [&](int *o) { *o = 7; return windows.answers ? D3D_OK : D3DERR_NOTAVAILABLE; }); };
	int c = 0;
	CHECK(format(D3DFMT_DXT3) == D3D_OK && format(D3DFMT_R8G8B8) == D3DERR_NOTAVAILABLE);
	CHECK(caps(&c) == D3D_OK && c == 7);
	CHECK(!kept.stopped());

	windows.answers = false;
	D3DDISPLAYMODE m = {};
	CHECK(kept.display_mode(0, &m) == D3D_OK && m.Width == 1920 && m.Format == D3DFMT_X8R8G8B8);
	CHECK(kept.stopped() && !kept.stopped());
	CHECK(kept.display_mode(0, &m) == D3D_OK && !kept.stopped());   // one line, not one a picture
	CHECK(format(D3DFMT_DXT3) == D3D_OK && format(D3DFMT_R8G8B8) == D3DERR_NOTAVAILABLE);
	c = 0;
	CHECK(caps(&c) == D3D_OK && c == 7);
	CHECK(format(D3DFMT_DXT1) == D3DERR_NOTAVAILABLE);   // first asked while Windows is silent: not kept

	windows.answers = true;
	windows.width = 2560;
	CHECK(format(D3DFMT_DXT1) == D3D_OK);
	CHECK(kept.display_mode(0, &m) == D3D_OK && m.Width == 2560);   // a new screen size still comes through
	windows.answers = false;
	CHECK(kept.display_mode(0, &m) == D3D_OK && m.Width == 2560 && kept.stopped());

	CHECK(kept.display_mode(1, &m) == D3DERR_NOTAVAILABLE);   // a display there never was
	CHECK(kept.display_mode(0, nullptr) == D3DERR_INVALIDCALL);
	std::printf("display answers: %u checks passed\n", checks);
}
