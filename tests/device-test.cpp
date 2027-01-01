// The device test: a stand-in game. It loads our d3d8.dll (the inspection build) as the game does, makes a device on a real
// (hidden) window, draws a few dozen frames through the ordinary Direct3D 8 calls and reads the colours back. Then what no
// other test reaches: a Reset, a Reset that fails, a window whose swap chain cannot be made, a drawing limit below the
// update rate, copies that cannot be made, a buffer locked while the card may read it, a second device after the first is
// released, what a released device leaves in memory, textures and buffers used after their device, and shaders edited while
// it draws (src/native/shader_reload.cpp; everything before that part runs without its folder, so with it off), and the
// material data changed while it draws (src/native/material_reload.cpp), and what the material inspector says of it, by pixel
// and through each view (src/native/material_inspect.cpp). There is no
// FFXiMain.dll here: every search of the game's code finds nothing, and the renderer runs without it.
//
// Colours are read in the middle of shapes, with a margin, and never whole pictures (drivers differ in the last digit). Time
// is only ever checked from below (a wait that did not happen), so a slow PC fails nothing.
//
// It works in device-test\ beside itself (a copy of the DLL, its xiris.ini, its xiris.log): the log stays there to be read.
// Usage: device-tests <d3d8.dll> [--warp] [--no-reload]   (--warp: Windows' software card, for a PC without a graphics card;
// --no-reload: a DLL built without XI12_SHADER_RELOAD, whose folders of shaders and material data must do nothing)
#include "d3d8.hpp"
#include <dxgi1_4.h>
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <share.h>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "dxgi.lib")

namespace {
int g_checks = 0, g_failures = 0;
void check(bool ok, const char *what, ...) {
    ++g_checks;
    if (ok) return;
    ++g_failures;
    va_list args;
    va_start(args, what);
    std::printf("FAIL: ");
    std::vprintf(what, args);
    std::printf("\n");
    va_end(args);
}
#define OK(call) do { const HRESULT hr_ = (call); check(SUCCEEDED(hr_), "line %d: %s -> 0x%08lX", __LINE__, #call, hr_); } while (0)
// (a step nothing after it makes sense without)
#define NEED(ok, what) do { check(ok, "%s", what); if (!(ok)) return false; } while (0)

std::filesystem::path g_folder;
uint64_t(__cdecl *g_device)(const char *, unsigned) = nullptr;   // the inspection build's xi12_device_test (device.cpp)
int(__cdecl *g_look)(const char *) = nullptr;                    // the add-ons' way to the settings
unsigned(__cdecl *g_inspect)(const char *, char *, unsigned) = nullptr;   // the material inspector's answers (material_inspect.cpp)
uint64_t ask(const char *what, unsigned value = 0) { return g_device(what, value); }

std::string log_text() {
    std::string text;
    if (FILE *f = _wfsopen((g_folder / L"xiris.log").c_str(), L"rb", _SH_DENYNO)) {
        char part[4096];
        for (size_t n; (n = fread(part, 1, sizeof part, f)) != 0;) text.append(part, n);
        fclose(f);
    }
    return text;
}
bool logged(const char *words, size_t from = 0) { return log_text().find(words, from) != std::string::npos; }

// ---- the drawing: four rectangles, each through another path ----------------------------------------------------------
constexpr DWORD kScreenVertex = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;   // (0x144: the game's own 2D vertex)
constexpr DWORD kWorldVertex = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;
struct ScreenVertex { float x, y, z, w; DWORD colour; float u, v; };
struct WorldVertex { float x, y, z; DWORD colour; float u, v; };

// vs.1.1: dp4 oPos.x, v0, c0 ... oPos.w, v0, c3; mul oD0, v5, c4; mov oT0, v7 (position by a matrix, colour by a constant)
constexpr DWORD kProgram[] = {0xFFFE0101,
    0x09, 0xC0010000, 0x90E40000, 0xA0E40000, 0x09, 0xC0020000, 0x90E40000, 0xA0E40001,
    0x09, 0xC0040000, 0x90E40000, 0xA0E40002, 0x09, 0xC0080000, 0x90E40000, 0xA0E40003,
    0x05, 0xD00F0000, 0x90E40005, 0xA0E40004, 0x01, 0xE00F0000, 0x90E40007, 0x0000FFFF};
// stream 0: v0 float3, v5 colour, v7 float2 (WorldVertex)
constexpr DWORD kDeclaration[] = {0x20000000, 0x40020000, 0x40040005, 0x40010007, 0xFFFFFFFF};

constexpr DWORD kSky = 0xFF204060, kRed = 0xFFF04020, kGreen = 0xFF30E050, kBlue = 0xFF4050F0, kWhite = 0xFFFFFFFF;

struct Game {
    HWND window = nullptr;
    IDirect3D8 *d3d = nullptr;
    IDirect3DDevice8 *device = nullptr;
    D3DPRESENT_PARAMETERS8 pp{};
    IDirect3DTexture8 *red = nullptr, *green = nullptr, *blue = nullptr, *white = nullptr;
    IDirect3DVertexBuffer8 *corners = nullptr;
    IDirect3DIndexBuffer8 *order = nullptr;
    DWORD program = 0;

    bool open(UINT w, UINT h);
    bool make_art();
    void drop_art();
    void frame(DWORD tint);
    HRESULT present() { return device->Present(nullptr, nullptr, nullptr, nullptr); }
    HRESULT reset(UINT w, UINT h);
    void picture(DWORD tint, const char *when);
};

IDirect3DTexture8 *plain(IDirect3DDevice8 *d, DWORD colour, D3DFORMAT format = D3DFMT_A8R8G8B8) {
    IDirect3DTexture8 *t = nullptr;
    D3DLOCKED_RECT r{};
    if (FAILED(d->CreateTexture(8, 8, 1, 0, format, D3DPOOL_MANAGED, &t)) || FAILED(t->LockRect(0, &r, nullptr, 0))) return t;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) reinterpret_cast<DWORD *>(static_cast<BYTE *>(r.pBits) + y * r.Pitch)[x] = colour;
    t->UnlockRect(0);
    return t;
}

bool Game::open(UINT w, UINT h) {
    pp = {};
    pp.BackBufferWidth = w; pp.BackBufferHeight = h;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8; pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = window; pp.Windowed = TRUE;
    pp.EnableAutoDepthStencil = TRUE; pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    const HRESULT hr = d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &device);   // (0x40, the game's)
    check(hr == D3D_OK && device, "CreateDevice -> 0x%08lX", hr);
    return device != nullptr;
}

bool Game::make_art() {
    red = plain(device, kRed); green = plain(device, kGreen); blue = plain(device, kBlue); white = plain(device, kWhite);
    NEED(red && green && blue && white, "the textures are made");
    // Two rectangles in the screen's lower half, as places of the picture (-1 to 1): the left one by the fixed function,
    // the right one by the program.
    const WorldVertex v[8] = {{-.9f, -.1f, .5f, kWhite, 0, 0}, {-.1f, -.1f, .5f, kWhite, 1, 0}, {-.9f, -.9f, .5f, kWhite, 0, 1}, {-.1f, -.9f, .5f, kWhite, 1, 1},
                              {.1f, -.1f, .5f, kWhite, 0, 0}, {.9f, -.1f, .5f, kWhite, 1, 0}, {.1f, -.9f, .5f, kWhite, 0, 1}, {.9f, -.9f, .5f, kWhite, 1, 1}};
    const WORD i[6] = {0, 1, 2, 2, 1, 3};
    BYTE *to = nullptr;
    OK(device->CreateVertexBuffer(sizeof v, D3DUSAGE_WRITEONLY, kWorldVertex, D3DPOOL_MANAGED, &corners));
    NEED(corners && SUCCEEDED(corners->Lock(0, 0, &to, 0)), "the vertex buffer locks");
    memcpy(to, v, sizeof v); corners->Unlock();
    OK(device->CreateIndexBuffer(sizeof i, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &order));
    NEED(order && SUCCEEDED(order->Lock(0, 0, &to, 0)), "the index buffer locks");
    memcpy(to, i, sizeof i); order->Unlock();
    OK(device->CreateVertexShader(kDeclaration, kProgram, &program, 0));
    return true;
}

void Game::drop_art() {
    if (program) device->DeleteVertexShader(program);
    program = 0;
    for (IUnknown *o : {static_cast<IUnknown *>(red), static_cast<IUnknown *>(green), static_cast<IUnknown *>(blue), static_cast<IUnknown *>(white),
                        static_cast<IUnknown *>(corners), static_cast<IUnknown *>(order)})
        if (o) o->Release();
    red = green = blue = white = nullptr; corners = nullptr; order = nullptr;
}

// One frame as the game draws one: every state it needs set (a Reset puts them all back), up to EndScene.
void Game::frame(DWORD tint) {
    IDirect3DDevice8 &d = *device;
    const float w = float(pp.BackBufferWidth), h = float(pp.BackBufferHeight);
    d.BeginScene();
    d.Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, kSky, 1.f, 0);
    d.SetRenderState(D3DRS_LIGHTING, FALSE);
    d.SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    d.SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    d.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    d.SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    d.SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    // Upper left: two triangles in the window's own places, from the caller's memory.
    const auto at = [&](float x, float y, float u, float v) { return ScreenVertex{x * w, y * h, .5f, 1, tint, u, v}; };
    const ScreenVertex left[6] = {at(.05f, .05f, 0, 0), at(.45f, .05f, 1, 0), at(.05f, .45f, 0, 1),
                                  at(.05f, .45f, 0, 1), at(.45f, .05f, 1, 0), at(.45f, .45f, 1, 1)};
    d.SetVertexShader(kScreenVertex);
    d.SetTexture(0, red);
    d.DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, left, sizeof *left);
    // Upper right: a piece of the interface (text and windows are drawn so, and held back into one draw: flush_ui).
    const ScreenVertex right[4] = {at(.55f, .05f, 0, 0), at(.95f, .05f, 1, 0), at(.55f, .45f, 0, 1), at(.95f, .45f, 1, 1)};
    d.SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    d.SetTexture(0, green);
    d.DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, right, sizeof *right);
    d.SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    // Lower left: a buffer through the fixed function's matrices.
    D3DMATRIX one{};
    one._11 = one._22 = one._33 = one._44 = 1;
    for (const auto m : {D3DTS_VIEW, D3DTS_PROJECTION, D3DTS_WORLDMATRIX(0)}) d.SetTransform(m, &one);
    d.SetVertexShader(kWorldVertex);
    d.SetStreamSource(0, corners, sizeof(WorldVertex));
    d.SetTexture(0, blue);
    d.DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
    // Lower right: a buffer and indices through a vertex program and its constants, as the game's scenery.
    const float t[4] = {float(tint >> 16 & 255) / 255, float(tint >> 8 & 255) / 255, float(tint & 255) / 255, 1};
    if (program && SUCCEEDED(d.SetVertexShader(program))) {
        d.SetVertexShaderConstant(0, &one, 4);
        d.SetVertexShaderConstant(4, t, 1);
        d.SetIndices(order, 4);
        d.SetTexture(0, white);
        d.DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 4, 0, 2);
    }
    d.EndScene();
}

HRESULT Game::reset(UINT w, UINT h) {
    pp.BackBufferWidth = w; pp.BackBufferHeight = h;
    SetWindowPos(window, nullptr, 0, 0, int(w), int(h), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    return device->Reset(&pp);
}

bool near_to(DWORD a, DWORD b, int margin = 3) {
    for (int s = 0; s < 24; s += 8)
        if (std::abs(int(a >> s & 255) - int(b >> s & 255)) > margin) return false;
    return true;
}
DWORD times(DWORD a, DWORD b) {
    DWORD o = 0xFF000000;
    for (int s = 0; s < 24; s += 8) o |= ((a >> s & 255) * (b >> s & 255) / 255) << s;
    return o;
}
DWORD pixel(const D3DLOCKED_RECT &r, LONG x, LONG y) { return reinterpret_cast<const DWORD *>(static_cast<const BYTE *>(r.pBits) + y * r.Pitch)[x]; }

// The five places a frame leaves a colour of its own: the middle of each rectangle and the gap between them.
void five(const D3DLOCKED_RECT &r, LONG left, LONG top, LONG w, LONG h, DWORD tint, const char *when) {
    const struct { const char *what; float x, y; DWORD colour; } places[] = {
        {"the triangles from memory", .25f, .25f, times(kRed, tint)}, {"the interface's piece", .75f, .25f, times(kGreen, tint)},
        {"the fixed function's buffer", .25f, .75f, kBlue}, {"the vertex program's buffer", .75f, .75f, times(kWhite, tint)},
        {"the cleared background", .5f, .5f, kSky}};
    for (const auto &p : places) {
        const DWORD got = pixel(r, left + LONG(p.x * w), top + LONG(p.y * h));
        check(near_to(got, p.colour), "%s: %s is %06lX, not %06lX", when, p.what, got & 0xFFFFFF, p.colour & 0xFFFFFF);
    }
}

// The back buffer, copied into system memory as a screenshot tool does.
void Game::picture(DWORD tint, const char *when) {
    IDirect3DSurface8 *back = nullptr, *memory = nullptr;
    D3DLOCKED_RECT r{};
    check(SUCCEEDED(device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back)) && back, "%s: there is a back buffer", when);
    if (back && SUCCEEDED(device->CreateImageSurface(pp.BackBufferWidth, pp.BackBufferHeight, D3DFMT_X8R8G8B8, &memory)) &&
        SUCCEEDED(device->CopyRects(back, nullptr, 0, memory, nullptr)) && SUCCEEDED(memory->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
        five(r, 0, 0, LONG(pp.BackBufferWidth), LONG(pp.BackBufferHeight), tint, when);
        memory->UnlockRect();
    } else check(false, "%s: the back buffer is read", when);
    if (memory) memory->Release();
    if (back) back->Release();
}

DWORD tint_of(unsigned i) { return 0xFF000000 | (255 - i * 37 % 160) << 16 | (255 - i * 59 % 160) << 8 | (255 - i * 83 % 160); }
double seconds_of(const std::function<void()> &work) {
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&a);
    work();
    QueryPerformanceCounter(&b);
    return double(b.QuadPart - a.QuadPart) / double(f.QuadPart);
}

constexpr UINT kWide = 320, kHigh = 240, kLimit = 100;   // (kLimit: native.fps_limit in the ini below)

// ---- 1. a few dozen frames --------------------------------------------------------------------------------------------
bool draws(Game &g, const char *who) {
    const uint64_t frame = ask("frame"), shown = ask("shown"), pictures = ask("pictures");
    for (unsigned i = 0; i < 40; ++i) {
        g.frame(tint_of(i));
        if (i % 13 == 0) g.picture(tint_of(i), who);
        const HRESULT hr = g.present();
        if (hr != D3D_OK) { check(false, "%s: Present %u -> 0x%08lX", who, i, hr); return false; }
    }
    check(ask("frame") == frame + 40 && ask("pictures") == pictures + 40, "%s: 40 frames are 40 pictures", who);
    check(ask("shown") == shown + 40, "%s: the window was given 40 pictures, not %llu", who, ask("shown") - shown);
    check(g.device->TestCooperativeLevel() == D3D_OK, "%s: the device is well", who);
    return true;
}

// ---- 2. Reset ----------------------------------------------------------------------------------------------------------
bool resets(Game &g) {
    for (const auto &size : {std::pair<UINT, UINT>{400, 300}, {kWide, kHigh}}) {
        const HRESULT hr = g.reset(size.first, size.second);
        check(hr == D3D_OK, "Reset to %ux%u -> 0x%08lX", size.first, size.second, hr);
        g.frame(tint_of(3)); g.picture(tint_of(3), "after a Reset");
        OK(g.present());
    }
    // One whose pictures cannot be made, twice over; the game (or a plugin) draws on before it looks.
    IDirect3DTexture8 *own = nullptr;
    for (unsigned round = 0; round < 2; ++round) {
        ask("fail_images", 1);
        const HRESULT hr = round ? g.reset(kWide, kHigh) : g.reset(400, 300);
        check(FAILED(hr), "a Reset without its pictures fails (0x%08lX)", hr);
        check(g.device->TestCooperativeLevel() == D3DERR_DEVICENOTRESET, "after a failed Reset the game is asked for another (0x%08lX)",
              g.device->TestCooperativeLevel());
        IDirect3DSurface8 *back = nullptr;
        check(FAILED(g.device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back)) && !back, "after a failed Reset there is no back buffer");
        const uint64_t submits = ask("submits");
        unsigned refused = 0;
        constexpr unsigned kFrames = 30;
        // (in a picture of the game's own there is work for the card in each of these frames)
        OK(g.device->CreateTexture(64, 64, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &own));
        IDirect3DSurface8 *into = nullptr;
        if (own) own->GetSurfaceLevel(0, &into);
        const double took = seconds_of([&] {
            for (unsigned i = 0; i < kFrames; ++i) {
                g.frame(tint_of(i));   // (into nothing the first time: a game that has not looked yet)
                if (into) g.device->SetRenderTarget(into, nullptr);
                g.frame(tint_of(i));
                refused += g.present() == D3DERR_DEVICELOST;
            }
        });
        if (into) into->Release();
        check(refused == kFrames, "Present says so after a failed Reset, %u of %u times", refused, kFrames);
        check(ask("submits") >= submits + kFrames, "after a failed Reset the frames' work still goes to the card (%llu lists in %u frames)",
              ask("submits") - submits, kFrames);
        check(took > .8 * kFrames / kLimit, "after a failed Reset the frame limit holds (%u frames in %.3f s at %u a second)", kFrames, took, kLimit);
        if (own) own->Release();
        own = nullptr;
    }
    check(g.reset(kWide, kHigh) == D3D_OK, "the Reset after the failed ones succeeds");
    check(g.device->TestCooperativeLevel() == D3D_OK, "the device is well again after it");
    return draws(g, "after a Reset that failed and one that did not");
}

// ---- 3. a window whose swap chain cannot be made ------------------------------------------------------------------------
bool swap_chain(Game &g) {
    const size_t from = log_text().size();
    constexpr unsigned kMany = 1000;
    ask("fail_swaps", kMany);
    check(!ask("remake_swap") && !ask("swap"), "the swap chain is gone");
    const uint64_t tried = ask("fail_swaps_left");
    unsigned well = 0;
    const double took = seconds_of([&] {
        for (unsigned i = 0; i < 130; ++i) { g.frame(tint_of(i)); well += g.present() == D3D_OK; }
    });
    const uint64_t tries = tried - ask("fail_swaps_left");
    check(well == 130 && g.device->TestCooperativeLevel() == D3D_OK, "the game runs on without its window's picture (%u of 130 frames)", well);
    check(tries >= 2 && tries <= 2 + uint64_t(took), "it is tried again once a second: %llu tries in %.2f s", tries, took);
    check(logged("the window's picture could not be made again", from), "the log says the window's picture stands still");
    // A Reset meanwhile, to another size: the next try is at once, and at that size.
    OK(g.reset(400, 300));
    ask("fail_swaps", 0);
    g.frame(tint_of(1)); g.picture(tint_of(1), "with no swap chain");
    OK(g.present());
    check(ask("swap") != 0, "the swap chain is back at the first Present that can have it");
    check(ask("swap_width") == 400, "at the size the game asked for meanwhile (%llu wide)", ask("swap_width"));
    check(logged("the window has its picture again", from), "the log says the picture is back");
    OK(g.reset(kWide, kHigh));
    return draws(g, "after the swap chain came back");
}

// ---- 4. a drawing limit below the update rate ----------------------------------------------------------------------------
bool drawing_limit(Game &g) {
    // (both: whether this window is the one in front is the PC's to say)
    check(g_look("fps render 5") && g_look("fps renderbg 5"), "the drawing limit is taken");
    g.frame(tint_of(0)); OK(g.present());   // (the settings are read at a Present)
    g.frame(tint_of(0)); OK(g.present());
    const uint64_t pictures = ask("pictures"), skipped = ask("skipped");
    unsigned drawn = 0, wrong = 0;
    DWORD last = 0;
    constexpr unsigned kUpdates = 100;
    for (unsigned i = 0; i < kUpdates; ++i) {
        const bool draw = ask("draws") != 0;
        const uint64_t frame = ask("frame"), p = ask("pictures"), s = ask("skipped"), before = ask("previous_picture"), shown = ask("shown");
        g.frame(tint_of(i));
        if (draw) last = tint_of(i);
        if (last && (draw || i % 10 == 0)) g.picture(last, draw ? "a drawn update" : "an update that is not drawn keeps the last picture");
        OK(g.present());
        drawn += draw;
        // Every update is a frame; only a drawn one is a picture, is shown, and is the one "the last picture" means after.
        wrong += ask("frame") != frame + 1 || ask("pictures") != p + draw || ask("skipped") != s + !draw || ask("shown") != shown + draw ||
                 ask("previous_picture") != (draw ? frame : before);
    }
    check(!wrong, "pictures are counted only where drawn (%u of %u updates counted wrong)", wrong, kUpdates);
    check(drawn >= 1 && drawn < kUpdates / 2, "a limit of 5 pictures a second at %u updates a second draws fewer (%u of %u)", kLimit, drawn, kUpdates);
    check(ask("pictures") - pictures + ask("skipped") - skipped == kUpdates, "every update is one or the other");
    check(g_look("fps render off") && g_look("fps renderbg off"), "the drawing limit is lifted");
    for (int i = 0; i < 2; ++i) { g.frame(tint_of(0)); OK(g.present()); }
    return draws(g, "after the drawing limit");
}

// ---- 5. reading back, and copies ------------------------------------------------------------------------------------------
bool copies(Game &g) {
    IDirect3DDevice8 &d = *g.device;
    const DWORD tint = tint_of(7);
    g.frame(tint);
    OK(g.present());
    // The screen, as a screenshot: the window's picture where the window is on it.
    IDirect3DSurface8 *screen = nullptr, *back = nullptr;
    POINT at{};
    ClientToScreen(g.window, &at);
    D3DLOCKED_RECT r{};
    OK(d.CreateImageSurface(UINT(at.x) + kWide, UINT(at.y) + kHigh, D3DFMT_A8R8G8B8, &screen));
    NEED(screen, "a surface for the screen");
    OK(d.GetFrontBuffer(screen));
    OK(screen->LockRect(&r, nullptr, D3DLOCK_READONLY));
    five(r, at.x, at.y, LONG(kWide), LONG(kHigh), tint, "GetFrontBuffer");
    screen->UnlockRect();
    // The back buffer locked to be read (Ashita's screenshots).
    OK(d.GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back));
    NEED(back, "the back buffer");
    OK(back->LockRect(&r, nullptr, D3DLOCK_READONLY));
    five(r, 0, 0, LONG(kWide), LONG(kHigh), tint, "the back buffer locked");
    back->UnlockRect();

    // Copies that cannot be made say so.
    IDirect3DTexture8 *target = nullptr, *small_colours = plain(&d, 0, D3DFMT_A8R8G8B8), *one = plain(&d, kRed), *other = plain(&d, kBlue), *sixteen = nullptr;
    OK(d.CreateTexture(8, 8, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &target));
    OK(d.CreateTexture(8, 8, 1, 0, D3DFMT_R5G6B5, D3DPOOL_MANAGED, &sixteen));
    IDirect3DSurface8 *into = nullptr, *from = nullptr, *to = nullptr, *half = nullptr, *memory = nullptr;
    NEED(target && small_colours && one && other && sixteen, "the pictures to copy between");
    target->GetSurfaceLevel(0, &into); one->GetSurfaceLevel(0, &from); other->GetSurfaceLevel(0, &to); sixteen->GetSurfaceLevel(0, &half);
    OK(d.CreateImageSurface(8, 8, D3DFMT_A8R8G8B8, &memory));
    const RECT outside{8, 0, 12, 4};
    const POINT corner{0, 0}, beyond{8, 8};
    const RECT all{0, 0, 8, 8};
    check(FAILED(d.CopyRects(from, nullptr, 0, half, nullptr)), "a copy between two formats is refused");
    check(FAILED(d.CopyRects(from, &outside, 1, to, &corner)), "a copy from outside a picture is refused");
    check(FAILED(d.CopyRects(from, &all, 1, to, &beyond)), "a copy to outside a picture is refused");
    check(FAILED(d.CopyRects(memory, nullptr, 0, into, nullptr)), "a copy from system memory into a picture only the card has is refused");

    // Neither colour has been drawn yet. Copy each through a render target into a different mip.
    // Reading one level must leave the other level's copy on the card current.
    IDirect3DTexture8 *mips = nullptr;
    IDirect3DSurface8 *top = nullptr, *lower = nullptr;
    OK(d.CreateTexture(16, 16, 2, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &mips));
    NEED(mips, "a texture with two levels");
    OK(mips->GetSurfaceLevel(0, &top));
    OK(mips->GetSurfaceLevel(1, &lower));
    NEED(top && lower, "both levels of the texture");
    OK(d.CopyRects(from, nullptr, 0, into, nullptr));
    OK(d.CopyRects(into, &all, 1, top, &corner));
    OK(d.CopyRects(to, nullptr, 0, into, nullptr));
    OK(d.CopyRects(into, nullptr, 0, lower, nullptr));
    OK(mips->LockRect(0, &r, nullptr, D3DLOCK_READONLY));
    check(pixel(r, 4, 4) == kRed, "a texture lock sees the first copy through the target");
    mips->UnlockRect(0);
    OK(lower->LockRect(&r, nullptr, D3DLOCK_READONLY));
    check(pixel(r, 4, 4) == kBlue, "a surface lock sees the second copy through the target");
    lower->UnlockRect();

    // Save the new blue pixels in system memory, then paste one over a fresh red level.
    const RECT dot{0, 0, 1, 1};
    OK(d.CopyRects(into, &all, 1, top, &corner));
    OK(d.CopyRects(top, &all, 1, memory, &corner));
    OK(d.CopyRects(from, nullptr, 0, into, nullptr));
    OK(d.CopyRects(into, nullptr, 0, lower, nullptr));
    OK(d.CopyRects(memory, &dot, 1, lower, &corner));
    OK(mips->LockRect(1, &r, nullptr, D3DLOCK_READONLY));
    check(pixel(r, 0, 0) == kBlue, "a copy to system memory reads the latest pixels");
    check(pixel(r, 1, 0) == kRed, "a partial update preserves neighbouring pixels written by the card");
    mips->UnlockRect(1);
    lower->Release();
    top->Release();
    mips->Release();

    IDirect3DCubeTexture8 *cube = nullptr;
    IDirect3DSurface8 *face = nullptr;
    constexpr auto side = D3DCUBEMAP_FACE_POSITIVE_Z;
    OK(d.CreateCubeTexture(8, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &cube));
    NEED(cube, "a cube for a copy through the target");
    OK(cube->GetCubeMapSurface(side, 0, &face));
    NEED(face, "the destination face");
    OK(d.CopyRects(into, nullptr, 0, face, nullptr));
    OK(cube->LockRect(side, 0, &r, nullptr, D3DLOCK_READONLY));
    check(pixel(r, 4, 4) == kRed, "a cube lock reads the face written by the card");
    cube->UnlockRect(side, 0);
    face->Release();
    cube->Release();

    // A copy between two textures after drawing both must also be visible to a lock.
    const ScreenVertex piece[3] = {{0, 0, .5f, 1, kWhite, 0, 0}, {8, 0, .5f, 1, kWhite, 1, 0}, {0, 8, .5f, 1, kWhite, 0, 1}};
    d.SetVertexShader(kScreenVertex);
    for (IDirect3DTexture8 *t : {one, other}) { d.SetTexture(0, t); OK(d.DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, piece, sizeof *piece)); }
    d.SetTexture(0, nullptr);
    OK(d.CopyRects(from, nullptr, 0, to, nullptr));
    OK(other->LockRect(0, &r, nullptr, D3DLOCK_READONLY));
    check(near_to(pixel(r, 4, 4), kRed, 0), "a lock after a copy reads the copied picture (%06lX)", pixel(r, 4, 4) & 0xFFFFFF);
    other->UnlockRect(0);
    for (IUnknown *o : {static_cast<IUnknown *>(memory), static_cast<IUnknown *>(into), static_cast<IUnknown *>(from), static_cast<IUnknown *>(to), static_cast<IUnknown *>(half),
                        static_cast<IUnknown *>(target), static_cast<IUnknown *>(small_colours), static_cast<IUnknown *>(one), static_cast<IUnknown *>(other),
                        static_cast<IUnknown *>(sixteen), static_cast<IUnknown *>(back), static_cast<IUnknown *>(screen)})
        if (o) o->Release();
    return draws(g, "after the copies");
}

// ---- 6. a moving buffer, a pixel program, and a piece of the picture --------------------------------------------------------
bool pieces(Game &g) {
    IDirect3DDevice8 &d = *g.device;
    // A dynamic buffer locked again after a draw from it: DISCARD and a plain lock give new memory (the card may still read the
    // old), the plain one with the old contents, and NOOVERWRITE the same memory.
    IDirect3DVertexBuffer8 *moving = nullptr;
    const WorldVertex v[3] = {{-.9f, .9f, .5f, kWhite, 0, 0}, {.9f, .9f, .5f, kWhite, 1, 0}, {-.9f, -.9f, .5f, kWhite, 0, 1}};
    BYTE *first = nullptr, *again = nullptr, *same = nullptr, *thrown = nullptr;
    OK(d.CreateVertexBuffer(sizeof v, D3DUSAGE_WRITEONLY | D3DUSAGE_DYNAMIC, kWorldVertex, D3DPOOL_DEFAULT, &moving));
    NEED(moving && SUCCEEDED(moving->Lock(0, 0, &first, D3DLOCK_DISCARD)) && first, "a dynamic buffer locks");
    memcpy(first, v, sizeof v); moving->Unlock();
    d.BeginScene();
    d.SetVertexShader(kWorldVertex); d.SetTexture(0, g.red); d.SetStreamSource(0, moving, sizeof *v);
    OK(d.DrawPrimitive(D3DPT_TRIANGLELIST, 0, 1));
    d.EndScene();
    OK(moving->Lock(0, 0, &again, 0));
    check(again && again != first && !memcmp(again, v, sizeof v), "a plain lock gives new memory with the old contents");
    moving->Unlock();
    OK(moving->Lock(0, 0, &same, D3DLOCK_NOOVERWRITE));
    check(same == again, "a lock that overwrites nothing gives the same memory");
    moving->Unlock();
    OK(moving->Lock(0, 0, &thrown, D3DLOCK_DISCARD));
    check(thrown && thrown != again, "a lock that discards gives new memory");
    moving->Unlock();
    d.SetStreamSource(0, nullptr, 0);
    moving->Release();

    // One pixel program with a plain picture, a cube and the plain one again: each needs its own translation.
    // ps.1.1: tex t0; mul r0, t0, v0
    constexpr DWORD kPixels[] = {0xFFFF0101, 0x42, 0xB00F0000, 0x05, 0x800F0000, 0xB0E40000, 0x90E40000, 0x0000FFFF};
    IDirect3DCubeTexture8 *cube = nullptr;
    DWORD pixels = 0;
    OK(d.CreatePixelShader(kPixels, &pixels));
    OK(d.CreateCubeTexture(8, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &cube));
    NEED(pixels && cube, "a pixel program and a cube");
    for (int face = 0; face < 6; ++face) {
        D3DLOCKED_RECT r{};
        OK(cube->LockRect(D3DCUBEMAP_FACES(face), 0, &r, nullptr, 0));
        for (int i = 0; r.pBits && i < 64; ++i) reinterpret_cast<DWORD *>(static_cast<BYTE *>(r.pBits) + i / 8 * r.Pitch)[i % 8] = kBlue;
        cube->UnlockRect(D3DCUBEMAP_FACES(face), 0);
    }
    g.frame(tint_of(5));
    d.BeginScene();
    d.SetVertexShader(kScreenVertex);
    d.SetPixelShader(pixels);
    d.SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    const struct { IDirect3DBaseTexture8 *art; DWORD colour; } bands[] = {{g.red, kRed}, {cube, kBlue}, {g.green, kGreen}};
    for (int i = 0; i < 3; ++i) {
        const float x = 40.f + 40.f * float(i);
        const ScreenVertex band[4] = {{x, 40, .5f, 1, kWhite, .2f, .2f}, {x + 40, 40, .5f, 1, kWhite, .8f, .2f},
                                      {x, 80, .5f, 1, kWhite, .2f, .8f}, {x + 40, 80, .5f, 1, kWhite, .8f, .8f}};
        d.SetTexture(0, bands[i].art);
        OK(d.DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, band, sizeof *band));
    }
    d.SetPixelShader(0);
    d.SetTexture(0, nullptr);
    d.EndScene();

    // A piece of the back buffer into system memory, at another place: that piece, opaque, and nothing round it.
    IDirect3DSurface8 *back = nullptr, *memory = nullptr;
    D3DLOCKED_RECT r{};
    OK(d.GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back));
    OK(d.CreateImageSurface(160, 64, D3DFMT_X8R8G8B8, &memory));
    NEED(back && memory && SUCCEEDED(memory->LockRect(&r, nullptr, 0)), "a surface for the piece");
    for (int y = 0; y < 64; ++y) memset(static_cast<BYTE *>(r.pBits) + y * r.Pitch, 0x11, 160 * 4);
    memory->UnlockRect();
    const RECT part{40, 45, 160, 75};
    const POINT to{7, 9};
    OK(d.CopyRects(back, &part, 1, memory, &to));
    OK(memory->LockRect(&r, nullptr, D3DLOCK_READONLY));
    for (int i = 0; i < 3; ++i) {
        const DWORD got = pixel(r, 7 + 20 + 40 * i, 9 + 15);
        check(near_to(got, bands[i].colour) && got >> 24 == 0xFF, "the pixel program's band %d is %08lX, not %08lX", i, got, bands[i].colour);
    }
    check(near_to(pixel(r, 7, 9), kRed) && near_to(pixel(r, 126, 38), kGreen), "the piece reaches its corners (%08lX, %08lX)", pixel(r, 7, 9), pixel(r, 126, 38));
    check(pixel(r, 6, 24) == 0x11111111 && pixel(r, 127, 24) == 0x11111111 && pixel(r, 60, 8) == 0x11111111 && pixel(r, 60, 39) == 0x11111111,
          "nothing round the piece is written");
    memory->UnlockRect();
    OK(d.DeletePixelShader(pixels));
    for (IUnknown *o : {static_cast<IUnknown *>(memory), static_cast<IUnknown *>(back), static_cast<IUnknown *>(cube)}) o->Release();
    OK(g.present());
    return draws(g, "after the pieces");
}

// ---- 7. a released device, and the next one -------------------------------------------------------------------------------
// This process' memory: its address space not free, and what it holds on the graphics cards (theirs and the shared), in MB.
struct Memory { double space = 0, card = 0; };
Memory memory_now() {
    Memory m;
    MEMORY_BASIC_INFORMATION b{};
    for (uint64_t at = 0; at < UINT32_MAX && VirtualQuery(reinterpret_cast<void *>(uintptr_t(at)), &b, sizeof b); at = uint64_t(uintptr_t(b.BaseAddress)) + b.RegionSize)
        if (b.State != MEM_FREE) m.space += double(b.RegionSize) / (1 << 20);
    IDXGIFactory1 *factory = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return m;
    IDXGIAdapter1 *card = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &card) == S_OK; ++i) {
        IDXGIAdapter3 *ask3 = nullptr;
        if (SUCCEEDED(card->QueryInterface(IID_PPV_ARGS(&ask3)))) {
            for (const auto group : {DXGI_MEMORY_SEGMENT_GROUP_LOCAL, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL}) {
                DXGI_QUERY_VIDEO_MEMORY_INFO v{};
                if (SUCCEEDED(ask3->QueryVideoMemoryInfo(0, group, &v))) m.card += double(v.CurrentUsage) / (1 << 20);
            }
            ask3->Release();
        }
        card->Release();
    }
    factory->Release();
    return m;
}
// What a released device may leave, in MB: the heaps' and the drivers' own growth, far below any of the renderer's pieces
// that matter (its upload ring is 96). The first device is not held to the address space: the graphics card's driver and
// Direct3D's own files, which it loads, stay.
constexpr double kSpaceMargin = 16, kCardMargin = 8;
Memory g_before, g_released;   // before the first device, and after the last one released

// `kept`: Direct3D's own device stayed (loader_lock), and with it the freed memory its driver keeps for the next one. From
// then on that is what "before" is: the next device has to take it up, not add to it.
void released(const char *who, bool kept = false) {
    const Memory last = g_released;
    const bool first = last.space == 0;
    Memory m;
    // (Direct3D keeps the memory of a freed upload buffer some seconds for the next one of its size, also in a program with
    // nothing of ours in it: waited for)
    for (int i = 0; i < 80; ++i) {
        m = memory_now();
        if (kept || (m.card <= g_before.card + kCardMargin && (first || m.space <= last.space + kSpaceMargin))) break;
        Sleep(250);
    }
    std::printf("%s released: %.1f MB of address space in use (%+.1f), %.1f MB of graphics memory (%.1f before any device)\n", who, m.space,
                m.space - (first ? g_before : last).space, m.card, g_before.card);
    g_released = m;
    if (kept) { g_before.card = m.card; return; }
    check(m.card <= g_before.card + kCardMargin, "%s left %.1f MB of graphics memory behind (%.0f allowed)", who, m.card - g_before.card, kCardMargin);
    if (!first) check(m.space <= last.space + kSpaceMargin, "%s left %.1f MB of address space behind (%.0f allowed)", who, m.space - last.space, kSpaceMargin);
}

void close(Game &g, const char *who) {
    const size_t from = log_text().size();
    // (what the game had bound stays bound: letting go of that is the device's part)
    g.drop_art();
    const ULONG left = g.device->Release();
    g.device = nullptr;
    check(left == 0, "%s: nothing holds the device after its Release (%lu)", who, left);
    check(ask("images") == 0 && ask("buffers") == 0, "%s: no picture or buffer is left (%llu pictures, %llu buffers)", who, ask("images"), ask("buffers"));
    check(!logged("left behind by the released device", from), "%s: Direct3D knows of no object left behind (the log names them)", who);
    released(who);
}

// The game may let its textures and buffers go only after the device, and lock them once more before.
bool leftovers(Game &g) {
    IDirect3DDevice8 &d = *g.device;
    IDirect3DTexture8 *kept = plain(&d, kRed), *target = nullptr;
    IDirect3DSurface8 *into = nullptr;
    IDirect3DVertexBuffer8 *still = nullptr, *moving = nullptr, *large = nullptr;
    constexpr UINT kLarge = 6u << 20;   // (past the renderer's 4 MB pages: one of its own)
    OK(d.CreateTexture(64, 64, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &target));
    OK(d.CreateVertexBuffer(4096, D3DUSAGE_WRITEONLY, kWorldVertex, D3DPOOL_MANAGED, &still));
    OK(d.CreateVertexBuffer(4096, D3DUSAGE_WRITEONLY | D3DUSAGE_DYNAMIC, kWorldVertex, D3DPOOL_DEFAULT, &moving));
    OK(d.CreateVertexBuffer(kLarge, D3DUSAGE_WRITEONLY | D3DUSAGE_DYNAMIC, kWorldVertex, D3DPOOL_DEFAULT, &large));
    NEED(kept && target && still && moving && large, "textures and buffers to keep");
    target->GetSurfaceLevel(0, &into);
    d.SetTexture(1, kept);
    DWORD block = 0;
    OK(d.CreateStateBlock(D3DSBT_ALL, &block));   // (it holds what is bound)
    d.SetTexture(1, nullptr);
    g.frame(tint_of(2));
    OK(g.present());
    g.drop_art();
    const ULONG left = d.Release();
    g.device = nullptr;
    check(left == 0, "the third device: nothing holds it after its Release (%lu)", left);
    D3DLOCKED_RECT r{};
    OK(kept->LockRect(0, &r, nullptr, 0));
    check(near_to(pixel(r, 4, 4), kRed, 0), "a texture kept past its device still has its picture");
    kept->UnlockRect(0);
    check(FAILED(into->LockRect(&r, nullptr, D3DLOCK_READONLY)), "a picture only the card had is gone with the device");
    const struct { IDirect3DVertexBuffer8 *buffer; UINT size; DWORD flags; } locks[] = {
        {still, 4096, 0}, {moving, 4096, D3DLOCK_NOOVERWRITE}, {moving, 4096, D3DLOCK_DISCARD}, {large, kLarge, D3DLOCK_DISCARD}, {large, kLarge, 0}};
    for (const auto &l : locks) {
        BYTE *to = nullptr;
        const HRESULT hr = l.buffer->Lock(0, 0, &to, l.flags);
        check(SUCCEEDED(hr) && to, "a buffer kept past its device locks (flags 0x%lX) -> 0x%08lX", l.flags, hr);
        if (SUCCEEDED(hr) && to) memset(to, 1, l.size);
        l.buffer->Unlock();
    }
    for (IUnknown *o : {static_cast<IUnknown *>(into), static_cast<IUnknown *>(target), static_cast<IUnknown *>(kept), static_cast<IUnknown *>(still),
                        static_cast<IUnknown *>(moving), static_cast<IUnknown *>(large)})
        o->Release();
    check(ask("images") == 0 && ask("buffers") == 0, "the third device: what the game let go late is gone too (%llu pictures, %llu buffers)", ask("images"), ask("buffers"));
    released("the third device");
    return true;
}

// A game let go of as a DLL gives its device back under Windows' loader lock: no thread can start or end until the lock is
// free, and Direct3D's device waits for its driver's threads. So that object stays, and the rest goes without a hang.
void loader_lock(Game &g) {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto take = reinterpret_cast<LONG(NTAPI *)(ULONG, ULONG *, ULONG_PTR *)>(GetProcAddress(ntdll, "LdrLockLoaderLock"));
    const auto give = reinterpret_cast<LONG(NTAPI *)(ULONG, ULONG_PTR)>(GetProcAddress(ntdll, "LdrUnlockLoaderLock"));
    ULONG_PTR cookie = 0;
    const bool held = take && give && take(0, nullptr, &cookie) >= 0;
    check(held, "the loader lock is taken");
    g.drop_art();
    g.device->Release();
    g.device = nullptr;
    if (held) give(0, cookie);
    check(ask("images") == 0 && ask("buffers") == 0, "released under the loader lock: no picture or buffer is left (%llu, %llu)", ask("images"), ask("buffers"));
    released("the fourth device, under the loader lock,", true);
}

// ---- 8. shaders edited while the renderer runs (src/native/shader_reload.cpp) ---------------------------------------------
bool g_reload = true;                       // (--no-reload)
std::vector<std::pair<size_t, size_t>> g_meant;   // the log's parts where Direct3D is meant to complain, from and to
DWORD red_place(Game &g) {   // the triangles from memory (five)
    IDirect3DSurface8 *back = nullptr;
    D3DLOCKED_RECT r{};
    DWORD got = 0;
    if (SUCCEEDED(g.device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back)) && back) {
        if (SUCCEEDED(back->LockRect(&r, nullptr, D3DLOCK_READONLY))) { got = pixel(r, LONG(.25f * kWide), LONG(.25f * kHigh)); back->UnlockRect(); }
        back->Release();
    }
    return got;
}
// Frames until `done`, ten seconds at most; how long it took, or below 0.
double frames_until(Game &g, const std::function<bool()> &done) {
    bool ok = false;
    const double took = seconds_of([&] {
        for (const uint64_t end = GetTickCount64() + 10000; !ok && GetTickCount64() < end;) { g.frame(kWhite); ok = done(); OK(g.present()); }
    });
    return ok ? took : -1;
}
void write(const std::filesystem::path &p, const std::string &text) { std::ofstream(p, std::ios::binary) << text; }
std::string read(const std::filesystem::path &p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
std::string swapped(std::string s, const std::string &a, const std::string &b) {
    const size_t at = s.rfind(a);
    check(at != std::string::npos, "a shader's text has \"%s\"", a.c_str());
    return at == std::string::npos ? s : s.replace(at, a.size(), b);
}
bool live_shaders(Game &g) {
    namespace fs = std::filesystem;
    const fs::path folder = g_folder / L"xiris" / L"shaders", builtin = folder / L"builtin";
    check(!logged("shader reload"), "without its folder the live reload does nothing");
    fs::create_directories(folder);
    if (!g.open(kWide, kHigh) || !g.make_art() || !draws(g, "with the shader folder")) return false;
    if (!g_reload) {
        check(!logged("shader reload") && !fs::exists(builtin), "a build without the live reload takes no notice of the folder");
        close(g, "the device beside a shader folder");
        fs::remove_all(folder);
        return true;
    }
    IDirect3DDevice8 *const same = g.device;
    // The game's own draws: every fixed-function pixel shader these frames use, its red and blue exchanged.
    std::vector<fs::path> pixels;
    NEED(fs::exists(builtin), "the built-in shaders are written out");
    for (const auto &f : fs::directory_iterator(builtin))
        if (f.path().filename().wstring().rfind(L"fixed_ps_", 0) == 0) pixels.push_back(f.path().filename());
    NEED(!pixels.empty(), "the game's pixel shaders are among them");
    const auto put = [&](const std::function<std::string(std::string)> &edit) { for (const auto &p : pixels) write(folder / p, edit(read(builtin / p))); };
    const DWORD exchanged = (kRed & 0xFF00FF00) | (kRed & 0xFF) << 16 | (kRed >> 16 & 0xFF);
    check(ask("passes", 1) == 15, "our own passes are made");
    g.frame(kWhite);
    check(near_to(red_place(g), kRed), "before an edit the picture is as built");
    put([](std::string s) { return swapped(s, "return cur;", "return cur.bgra;"); });
    double took = frames_until(g, [&] { return near_to(red_place(g), exchanged); });
    check(took >= 0, "an edited shader shows (%06lX, not %06lX)", red_place(g) & 0xFFFFFF, exchanged & 0xFFFFFF);
    std::printf("an edit of the game's pixel shader shows after %.2f s\n", took);
    // One that does not compile, then one that compiles and fits no pipeline: said, and the picture stays.
    const auto stays = [&](const char *what) {
        const size_t from = log_text().size();
        const char *const word = "does not work, its last text that did stays in use";
        unsigned wrong = 0;
        check(frames_until(g, [&] { wrong += !near_to(red_place(g), exchanged); return logged(word, from); }) >= 0, "%s is said in the log", what);
        for (int i = 0; i < 40; ++i) { g.frame(kWhite); wrong += !near_to(red_place(g), exchanged); OK(g.present()); }
        check(!wrong, "%s: the last picture that worked stays (%u frames did not)", what, wrong);
    };
    put([](const std::string &s) { return s + "\nthis is no shader\n"; });
    stays("a broken shader");
    check(logged("error X3000"), "with the compiler's own words");
    const size_t meant = log_text().size();
    put([](const std::string &s) { return "Texture2D nowhere : register(t77);\n" + swapped(s, "return cur;", "return cur + nowhere.Load(0);"); });
    stays("a shader that fits no pipeline");
    g_meant.emplace_back(meant, log_text().size());
    put([](std::string s) { return swapped(s, "return cur;", "return cur.grba;"); });
    const DWORD turned = (kRed & 0xFF0000FF) | (kRed >> 8 & 0xFF) << 16 | (kRed >> 16 & 0xFF) << 8;
    check(frames_until(g, [&] { return near_to(red_place(g), turned); }) >= 0, "a mended shader shows");

    // Our own passes and the programs the build compiles: each edited, broken and put back. (Their pictures need the game's
    // world: here, that they are made anew and stay whole.)
    for (const std::string name : {"look_passes", "body_glow", "scenery", "look_motion", "screen_hdr", "owned_actor_gpu_skin"}) {
        const fs::path file = folder / (name + ".hlsl");
        const std::string text = read(builtin / (name + ".hlsl")), place = name + ".hlsl in place";
        size_t from = log_text().size();
        check(!text.empty(), "%s is written out", name.c_str());
        write(file, text + "\n// edited\n");
        took = frames_until(g, [&] { ask("passes"); return logged(place.c_str(), from) && logged("compiled in", from); });
        const std::string log = log_text();
        check(took >= 0 && log.find(name + ".hlsl", log.find("compiled in", from) - 60) != std::string::npos && !logged("does not work", from), "%s edited is made anew", name.c_str());
        const size_t at = log.find(place, from);
        std::printf("%s after %.2f s\n", at == std::string::npos ? place.c_str() : log.substr(at, log.find_first_of("\r\n", at) - at).c_str(), took);
        check(ask("passes") == 15, "%s edited: our passes are whole", name.c_str());
        from = log_text().size();
        write(file, text + "\nthis is no shader\n");
        check(frames_until(g, [&] { ask("passes"); return logged((name + ".hlsl does not work").c_str(), from) && logged(place.c_str(), from); }) >= 0, "%s broken is said", name.c_str());
        check(ask("passes") == 15, "%s broken: our passes are whole", name.c_str());
        if (name == "look_passes" || name == "body_glow") {
            const size_t before = log_text().size();
            write(file, swapped(text, "register(t0)", "register(t77)"));
            check(frames_until(g, [&] { return ask("passes") && logged("Direct3D makes no pipeline", before); }) >= 0, "%s that fits no pipeline is said", name.c_str());
            check(ask("passes") == 15, "%s that fits no pipeline: our passes are whole", name.c_str());
            g.frame(kWhite); OK(g.present());
            g_meant.emplace_back(before, log_text().size());
        }
        fs::remove(file);
        check(frames_until(g, [&] { return logged((name + ".hlsl is gone").c_str(), from); }) >= 0, "%s taken away is said", name.c_str());
    }
    for (const auto &p : pixels) fs::remove(folder / p);
    check(frames_until(g, [&] { return near_to(red_place(g), kRed); }) >= 0, "without the files the built-in shaders are back");
    check(g.device == same && g.device->TestCooperativeLevel() == D3D_OK, "all on one device");
    if (!draws(g, "after the edited shaders")) return false;
    close(g, "the device with edited shaders");
    fs::remove_all(folder);
    return true;
}

// ---- 9. the material data changed while the renderer runs (src/native/material_reload.cpp) ------------------------------------
// The renderer draws two squares for us, each with a texture of its own, and says what material each shows at its left and
// its right half (device_test's "material", shader_reload.inl).
std::string table(const char *magic, const std::vector<std::pair<uint64_t, uint64_t>> &pairs) {
    std::string b(magic, 4);
    const uint32_t n = uint32_t(pairs.size());
    b.append(reinterpret_cast<const char *>(&n), 4);
    for (const auto &p : pairs) b.append(reinterpret_cast<const char *>(&p.first), 8).append(reinterpret_cast<const char *>(&p.second), 8);
    return b;
}
uint64_t ground_key(unsigned square) {   // the content key of a square's texture (material_pack.cpp's material_key)
    constexpr uint64_t prime = 0x100000001B3ull;
    uint64_t h = 0xCBF29CE484222325ull;
    const auto mix = [&](uint64_t v) { h = (h ^ v) * prime; };
    mix(8ull << 32 | 8); mix(1);
    for (int b = 0; b < 4; ++b) mix(0x84108410ull + square * 0x10001ull);
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
    return h ^ (h >> 31);
}
std::string grid_text(uint64_t key, char left, char right) {
    char head[40];
    snprintf(head, sizeof head, "{0x%016llxull,\n", key);
    std::string s = head;
    for (int y = 0; y < 32; ++y) s += " \"" + std::string(16, left) + std::string(16, right) + (y < 31 ? "\"\n" : "\"},\n");
    return s;
}
// ---- 10. the material inspector (src/native/material_inspect.cpp) --------------------------------------------------------------
// The same two squares, drawn as in the game: 64 x 64 pixels, the left one 0 to 31 across. What is asked by pixel and what the
// views show must be the tables' and the pack's own numbers. `pack`: its folder; the files are the caller's to take away.
std::string inspected(const char *what) {
    ask("inspect");
    std::string s(g_inspect(what, nullptr, 0), '\0');
    if (s.empty()) return s;
    s.resize(s.size() + 1);
    s.resize(g_inspect(what, s.data(), unsigned(s.size())));
    return s;
}
double number_in(const std::string &json, const char *field, size_t from = 0) {   // the first number after "field":
    const size_t at = json.find("\"" + std::string(field) + "\":", from);
    if (at == std::string::npos) return -999;
    return atof(json.c_str() + json.find(':', at) + 1 + (json[json.find(':', at) + 1] == '['));
}
void inspector(const std::filesystem::path &live, const std::filesystem::path &pack, Game &g) {
    namespace fs = std::filesystem;
    const auto until = [&](const char *pixel, const char *has, const char *what) {   // asked again until the changed files are in use
        std::string s;
        const double took = frames_until(g, [&] { g_look(("inspect " + std::string(pixel)).c_str()); s = inspected(pixel); return s.find(has) != std::string::npos; });
        check(took >= 0, "%s: no %s in %s", what, has, s.c_str());
        return s;
    };
    const auto has = [](const std::string &s, const char *part, const char *what) { check(s.find(part) != std::string::npos, "%s: no %s in %s", what, part, s.c_str()); };
    const auto near_ = [](double a, double b, double by, const char *what) { check(fabs(a - b) <= by, "%s: %.4f, not %.4f", what, a, b); };
    const auto at = [](unsigned x, unsigned y) { return ask("inspect", y * 64 + x); };
    const auto view = [&](const char *name) { check(g_look(("inspect view " + std::string(name)).c_str()) == 1, "the view %s is known", name); };
    check(!g_look("inspect 5") && !g_look("inspect view nothing") && !g_look("inspect 5 x") && !g_look("inspect 70000 1"), "a command that is none is refused");
    check(!fs::exists(g_folder / L"xiris-inspect.json"), "nothing is written before anything is asked");
    const uint64_t plain[2] = {at(8, 32), at(40, 32)};

    // Labels: sand on the left (its own entry), and nothing on the right. No pack entry for either.
    fs::remove(live / L"material_grids.inc");
    write(pack / L"index.bin", table("VMIX", {{0x77, 0x77}}));
    write(live / L"material-labels.bin", table("XMLB", {{0x1001, 4}}));
    until("40 32", "\"no map in the pack\"", "a pack without the texture");
    std::string s = until("8 32", "\"label\":\"sand\"", "a label");
    has(s, "\"model\":\"test ground\",\"surface\":0", "the draw");
    has(s, "\"identity\":\"0000000000001001\"", "the texture");
    has(s, "\"width\":8,\"height\":8,\"format\":\"DXT1\"", "the texture's size");
    has(s, "\"from\":\"texture\"", "the label's source");
    has(s, "\"source\":\"label default\",\"normal_source\":\"smooth\"", "the values' sources");
    has(s, "\"matched\":\"none\"", "the pack has nothing for it");
    has(s, "\"agrees\":true", "the helper's words are this surface's");
    near_(number_in(s, "roughness", s.find("\"resolved\"")), 211 / 255., .0001, "sand's roughness");
    near_(number_in(s, "roughness", s.find("\"stored\"")), 52 / 63., .0001, "... as the helper reads it, in 63rds");
    has(s, "\"normal\":[0.0000,0.0000,-1.0000]", "the normal");
    s = until("40 32", "\"surface\":1", "the other square");
    has(s, "\"label\":\"none\"", "no label");
    has(s, "\"source\":\"no label\"", "no label's source");
    has(s, "\"no label\"", "no label is flagged");
    s = inspected("31 32");
    s = until("31 32", "\"surface\":0", "the left square's last column");
    s = until("32 32", "\"surface\":1", "the right square's first column");
    until("64 32", "outside the window", "a pixel that is not there");
    view("class");
    check(at(8, 32) == 0xEDBA40 && at(40, 32) == 0x383838, "the class view: %06llX %06llX", at(8, 32), at(40, 32));
    view("roughness");
    check(at(8, 32) == 0xD3D3D3 && at(40, 32) == 0, "the roughness view: %06llX %06llX", at(8, 32), at(40, 32));
    view("source");
    check(at(8, 32) == 0x000055 && at(40, 32) == 0x550000, "the source view: %06llX %06llX", at(8, 32), at(40, 32));
    view("normals");
    check(at(8, 32) == 0x808000 && at(40, 32) == 0x808000, "the normals view: %06llX", at(8, 32));

    // A grid on the left square: metal in its left half (cells 0 to 15), nothing assigned in the right one. A cell is a pixel.
    write(live / L"material_grids.inc", grid_text(ground_key(0), '3', '0'));
    s = until("15 32", "\"source\":\"grid cell\"", "a grid");
    has(s, "\"label\":\"metal\"", "the last metal cell");
    has(s, "\"cell\":[15,16],\"cell_kind\":3", "the last metal cell's place");
    has(s, "\"metal\":1.0000", "metal");
    s = until("16 32", "\"cell\":[16,16],\"cell_kind\":0", "the first cell after the boundary");
    has(s, "\"label\":\"sand\"", "... has the texture's label");
    has(s, "\"source\":\"label default\"", "... and says so");
    view("class");
    const uint64_t whole = 0x1FC7ED, part = 0x1795B1;   // (metal, and three quarters of it)
    check((at(14, 32) == whole && at(15, 32) == part) || (at(14, 32) == part && at(15, 32) == whole), "the cells show: %06llX %06llX", at(14, 32), at(15, 32));
    check(at(16, 32) == 0xEDBA40 || at(16, 32) == 0xB18B30, "the boundary is where the grid has it: %06llX", at(16, 32));
    view("metal");
    check(at(15, 32) == 0xFFFFFF && at(16, 32) == 0, "the metal view: %06llX %06llX", at(15, 32), at(16, 32));
    view("roughness");
    check(at(8, 32) == 0x4D4D4D, "metal's roughness: %06llX", at(8, 32));

    // A map on the right square: roughness 64, metal 255 and a normal leaning toward +u (its smallest level is flat). First as
    // the pack's index has it alone (roughness counts, metal does not), then with the pack's own word for metal too.
    std::string vmat = "VMAT";
    for (const uint32_t v : {1u, 8u, 8u, 2u}) vmat.append(reinterpret_cast<const char *>(&v), 4);
    const auto blocks = [&](int n, int red, int green) { for (int i = 0; i < n; ++i) { vmat += char(red); vmat += char(red); vmat.append(6, 0); vmat += char(green); vmat += char(green); vmat.append(6, 0); } };
    blocks(4, 200, 128); blocks(1, 128, 128); blocks(5, 64, 255);
    char name[24]; snprintf(name, sizeof name, "%016llx.vmat", ground_key(1) ^ 5);
    const fs::path file = pack / L"maps" / std::string(name, 2) / name;
    fs::create_directories(file.parent_path());
    write(pack / L"index.bin", table("VMIX", {{ground_key(1), ground_key(1) ^ 5}}));
    s = until("40 32", "\"state\":\"broken\"", "a map whose file is missing");
    has(s, "\"what\":\"pack maps\",\"why\":\"the map's file is missing", "... is told as ignored, and why");
    has(s, "\"normal\":null,\"roughness\":null,\"metal\":null", "... and nothing of it is bound");
    write(file, vmat);
    s = until("40 32", "\"source\":\"pack map\"", "a pack's map");
    has(s, "\"matched\":\"picture\"", "how the pack found it");
    has(s, "\"normal\":[8,8],\"roughness\":[8,8],\"metal\":null", "what is bound");
    has(s, "\"what\":\"pack metal\"", "its metal is told as ignored");
    near_(number_in(s, "roughness", s.find("\"resolved\"")), 64 / 255., .0001, "the map's roughness");
    near_(number_in(s, "metal", s.find("\"resolved\"")), 0, 0, "its metal is not taken");
    near_(number_in(s, "tilt"), 2 * 72 / 255., .002, "the map's tilt");
    near_(number_in(s, "normal", s.find("\"resolved\"")), 2 * 72 / 255., .002, "the normal leans as the map says");
    near_(number_in(s, "relief_degrees"), 34.38, .1, "the relief");
    has(s, "\"normal_smooth\":[0.0000,0.0000,-1.0000]", "the normal before the map");
    has(s, "\"relief_depth\":null", "there is no depth");
    write(pack / L"xiris-finishes.bin", table("XMFI", {{ground_key(1) ^ 5, 3}}));
    s = until("40 32", "\"metal\":[8,8]", "a map with its own metal");
    has(s, "\"listed\":true", "the pack's own entry");
    near_(number_in(s, "metal", s.find("\"resolved\"")), 1, 0, "its metal is taken");
    view("roughness");
    check(at(40, 32) == 0x404040, "the map in the roughness view: %06llX", at(40, 32));
    view("relief");
    check(at(40, 32) == 0x616161 && at(8, 32) == 0, "the relief view: %06llX %06llX", at(40, 32), at(8, 32));
    view("source");
    check(at(40, 32) == 0x00FF00 && at(8, 32) == 0x005555, "the map in the source view: %06llX %06llX", at(40, 32), at(8, 32));
    view("normals");
    check(((at(40, 32) >> 16) == 199 || (at(40, 32) >> 16) == 200) && (at(40, 32) & 0xFFFF) == 0x8016, "the map in the normals view: %06llX", at(40, 32));

    // Everything drawn.
    check(g_look("inspect list") == 1, "the list is known");
    s = inspected("list");
    check(std::count(s.begin(), s.end(), '\n') == 2, "two surfaces in the list: %s", s.c_str());
    size_t from = 0;
    for (int i = 0; i < 2; ++i) { near_(number_in(s, "pixels", from), 2048, 0, "a square's pixels"); near_(number_in(s, "placements", from), 1, 0, "one placement"); from = s.find('\n', from) + 1; }
    std::string written = read(g_folder / L"xiris-inspect.json"), listed = read(g_folder / L"xiris-inspect-list.json"), legend = read(g_folder / L"xiris-inspect-legend.json");
    check(written.find("\"pixel\":[40,32]") != std::string::npos && listed == s && legend.find("\"view\":\"normals\"") != std::string::npos, "the files are written");

    // Off: the picture is the plain one again, and nothing is written any more.
    check(g_look("inspect off") == 1, "off is known");
    for (const wchar_t *f : {L"xiris-inspect.json", L"xiris-inspect-list.json", L"xiris-inspect-legend.json"}) fs::remove(g_folder / f);
    fs::remove(pack / L"xiris-finishes.bin");
    fs::remove(live / L"material_grids.inc");
    write(pack / L"index.bin", table("VMIX", {{0x77, 0x77}}));
    write(live / L"material-labels.bin", table("XMLB", {{0x1001, 6}, {0x1002, 5}}));
    for (int i = 0; i < 40; ++i) { g.frame(kWhite); at(0, 0); OK(g.present()); }
    check(at(8, 32) == plain[0] && at(40, 32) == plain[1], "off, the picture is as before: %06llX %06llX", at(8, 32), at(40, 32));
    check(!fs::exists(g_folder / L"xiris-inspect.json"), "off, nothing is written");
}
bool live_materials(Game &g) {
    namespace fs = std::filesystem;
    const fs::path live = g_folder / L"xiris" / L"materials-live", pack = g_folder / L"materials", labels = live / L"material-labels.bin",
                   grids = live / L"material_grids.inc";
    const auto look = [&](unsigned what = 0) { return ask("material", what); };
    const auto seen = [](uint64_t a, uint64_t b, uint64_t c, uint64_t d) { return a | b << 8 | c << 16 | d << 24; };
    // The reload is on or off for a process as its first device finds the folder, so prepare() has made it.
    if (!g.open(kWide, kHigh) || !g.make_art() || !draws(g, "with the material folder")) return false;
    IDirect3DDevice8 *const same = g.device;
    const uint64_t none = seen(0, 0, 0, 0);
    check(look() == none, "the test's ground has no material to begin with (%llX)", look());
    const auto shows = [&](uint64_t want, const char *what, unsigned view = 0) {
        const double took = frames_until(g, [&] { return look(view) == want; });
        check(took >= 0, "%s: %llX, not %llX", what, look(view), want);
        if (took >= 0) std::printf("%s after %.2f s\n", what, took);
    };
    // `broken` written: said in the log, and what was in use stays on the screen.
    const auto stays = [&](uint64_t want, const char *word, const char *what, const fs::path &file, const std::string &broken, unsigned view = 0) {
        const size_t from = log_text().size();
        unsigned wrong = 0;
        write(file, broken);
        check(frames_until(g, [&] { wrong += look(view) != want; return logged(word, from); }) >= 0, "%s is said in the log", what);
        for (int i = 0; i < 40; ++i) { g.frame(kWhite); wrong += look(view) != want; OK(g.present()); }
        check(!wrong, "%s: what was in use stays (%u frames did not)", what, wrong);
    };
    write(labels, table("XMLB", {{0x1001, 4}, {0x1002, 5}}));
    if (!g_reload) {
        write(grids, grid_text(ground_key(0), '1', '0'));
        for (int i = 0; i < 100; ++i) { g.frame(kWhite); OK(g.present()); }
        check(look() == none && !logged("material reload") && !fs::exists(live / L"drawn.txt"), "a build without the live reload takes no notice of the files (%llX)", look());
        check(!g_inspect && !g_look("inspect list") && !g_look("inspect 5 5"), "... and has no material inspector");
    } else {
        check(logged("material reload on"), "the live reload is on");
        shows(seen(4, 4, 5, 5), "a file of labels shows");
        write(labels, table("XMLB", {{0x1001, 6}, {0x1002, 5}}));
        shows(seen(6, 6, 5, 5), "one changed label shows, its neighbour's the same");
        // (the squares' keys in order, as the table must be)
        const uint64_t other = ground_key(0) ^ 1;
        const auto two = [&](char left, char right) {
            const std::string a = grid_text(ground_key(0), left, right), b = grid_text(other, '2', '2');
            return ground_key(0) < other ? a + b : b + a;
        };
        write(grids, two('1', '0'));
        shows(seen(1, 6, 5, 5), "a file of grids changes half of one texture");
        write(grids, two('1', '9'));
        shows(seen(1, 9, 5, 5), "... then its other half");
        stays(seen(1, 9, 5, 5), "material_grids.inc is not taken", "a broken file of grids", grids, two('4', '4').substr(0, 2000));
        stays(seen(1, 9, 5, 5), "material-labels.bin is not taken", "a broken file of labels", labels, "XMLB");
        write(grids, two('1', '3'));
        shows(seen(1, 3, 5, 5), "a mended file of grids shows");
        fs::remove(grids);
        shows(seen(6, 6, 5, 5), "without its file the compiled-in grids are back");
        // A pack beside the DLL: one texture's map, then both, then a broken map in place of a whole one.
        std::string vmat = "VMAT";
        for (const uint32_t v : {1u, 4u, 4u, 1u}) vmat.append(reinterpret_cast<const char *>(&v), 4);
        vmat.append(32, char(0x80));
        const auto map = [&](unsigned square) { char n[24]; snprintf(n, sizeof n, "%016llx.vmat", ground_key(square)); return pack / L"maps" / std::string(n, 2) / n; };
        const auto index = [&](bool both) {
            std::vector<std::pair<uint64_t, uint64_t>> p{{ground_key(0), ground_key(0)}};
            if (both) p.emplace_back(ground_key(1), ground_key(1));
            std::sort(p.begin(), p.end());
            return table("VMIX", p);
        };
        check(look(1) == seen(253, 253, 253, 253), "no pack to begin with (%llX)", look(1));
        for (unsigned i = 0; i < 2; ++i) { fs::create_directories(map(i).parent_path()); write(map(i), vmat); }
        write(pack / L"index.bin", index(false));
        shows(seen(254, 254, 253, 253), "a pack that was not there before shows", 1);
        write(pack / L"index.bin", index(true));
        shows(seen(254, 254, 254, 254), "a pack's index changed shows", 1);
        size_t from = log_text().size();
        write(map(1), vmat + vmat);   // (a map file may have more behind it)
        check(frames_until(g, [&] { look(1); return logged(".vmat in place", from); }) >= 0, "a changed map is read again");
        stays(seen(254, 254, 254, 254), ".vmat is not taken", "a broken map", map(1), vmat.substr(0, 30), 1);
        stays(seen(254, 254, 254, 254), "the material pack is not taken", "a broken index", pack / L"index.bin", "VMIX", 1);
        write(pack / L"index.bin", index(false));
        shows(seen(254, 254, 253, 253), "a mended index shows", 1);
        inspector(live, pack, g);
        const std::string list = read(live / L"drawn.txt");
        check(list.find("test ground") != std::string::npos && list.find("0000000000001001") != std::string::npos, "what is drawn is listed for the tool");
        fs::remove(labels);
    }
    look(2);
    check(g.device == same && g.device->TestCooperativeLevel() == D3D_OK, "all on one device");
    if (!draws(g, "after the changed materials")) return false;
    close(g, "the device with changed materials");
    std::error_code e;
    fs::remove_all(pack, e);
    return true;
}

bool play(Game &g) {
    g_before = memory_now();
    if (!g.open(kWide, kHigh) || !g.make_art() || !draws(g, "without the game")) return false;
    ask("clock");   // (the frame limits need the game's clock: a stand-in for it, from here)
    if (!resets(g) || !swap_chain(g) || !drawing_limit(g) || !copies(g) || !pieces(g)) return false;
    close(g, "the first device");
    // The PlayOnline viewer's "Play again": another device in the same process, on the same window.
    if (!g.open(kWide, kHigh) || !g.make_art() || !draws(g, "a second device")) return false;
    close(g, "the second device");
    if (!g.open(kWide, kHigh) || !g.make_art() || !draws(g, "a third device") || !leftovers(g)) return false;
    // One that cannot be made (there is no such window) leaves nothing either.
    D3DPRESENT_PARAMETERS8 pp = g.pp;
    pp.hDeviceWindow = reinterpret_cast<HWND>(uintptr_t(0x7FFFFFF0));
    IDirect3DDevice8 *none = nullptr;
    check(FAILED(g.d3d->CreateDevice(0, D3DDEVTYPE_HAL, pp.hDeviceWindow, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &none)) && !none, "a device without a window is refused");
    released("a device that could not be made");
    if (!live_shaders(g) || !live_materials(g)) return false;
    // (without the folder again: an edited shader kept in the shader cache would show in the devices from here on)
    if (!g.open(kWide, kHigh) || !g.make_art() || !draws(g, "a fourth device")) return false;
    loader_lock(g);
    if (!g.open(kWide, kHigh) || !g.make_art() || !draws(g, "a fifth device")) return false;
    g.drop_art();
    check(g.device->Release() == 0, "the fifth device goes");
    g.device = nullptr;
    released("the fifth device");
    return true;
}
bool prepare(const std::filesystem::path &dll, bool warp) {
    std::error_code e;
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    g_folder = std::filesystem::path(self).parent_path() / L"device-test";
    std::filesystem::remove_all(g_folder, e);
    std::filesystem::create_directories(g_folder / L"xiris" / L"materials-live", e);   // (empty until live_materials)
    std::filesystem::copy_file(dll, g_folder / L"d3d8.dll", e);
    NEED(!e, "the DLL is copied into the test's folder");
    std::ofstream(g_folder / L"xiris.ini") << "native.fps_limit = " << kLimit << "\nd3d12_debug = 1\n" << (warp ? "native.test_warp = 1\n" : "");
    const HMODULE m = LoadLibraryW((g_folder / L"d3d8.dll").c_str());
    NEED(m, "the DLL loads");
    g_device = reinterpret_cast<decltype(g_device)>(GetProcAddress(m, "xi12_device_test"));
    g_look = reinterpret_cast<decltype(g_look)>(GetProcAddress(m, "xi12_look_command"));
    g_inspect = reinterpret_cast<decltype(g_inspect)>(GetProcAddress(m, "xi12_inspect"));
    NEED(g_device && g_look, "the DLL is the inspection build (build\\renderer-tests)");
    return true;
}
}

int wmain(int argc, wchar_t **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) { std::printf("usage: device-tests <d3d8.dll> [--warp]\n"); return 2; }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);   // (a crash ends the test, with no window waiting for an answer)
    std::thread([] {
        Sleep(180000);
        std::printf("FAIL: the test hangs (three minutes)\n");
        TerminateProcess(GetCurrentProcess(), 99);
    }).detach();
    bool warp = false;
    for (int i = 2; i < argc; ++i) { warp |= !wcscmp(argv[i], L"--warp"); g_reload &= wcscmp(argv[i], L"--no-reload") != 0; }
    if (prepare(argv[1], warp)) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"XIrisDeviceTest";
        RegisterClassW(&wc);
        Game g;
        g.window = CreateWindowExW(WS_EX_NOACTIVATE, wc.lpszClassName, L"XIris device test", WS_POPUP, 40, 30, int(kWide), int(kHigh), nullptr, nullptr, wc.hInstance, nullptr);
        const auto create = reinterpret_cast<IDirect3D8 *(WINAPI *)(UINT)>(GetProcAddress(GetModuleHandleW((g_folder / L"d3d8.dll").c_str()), "Direct3DCreate8"));
        g.d3d = create ? create(220) : nullptr;
        check(g.window && g.d3d, "a window and Direct3DCreate8");
        double took = 0;
        if (g.window && g.d3d) took = seconds_of([&] { check(play(g), "every part was reached"); });
        // Direct3D's own checks (its debug layer, on where Windows has it): no error of ours in any of the above.
        std::string log = log_text();
        for (auto m = g_meant.rbegin(); m != g_meant.rend(); ++m) log.erase(m->first, m->second - m->first);   // (a shader that fits no pipeline, on purpose)
        for (const char *severity : {"d3d12 debug [sev 0", "d3d12 debug [sev 1"})
            if (const size_t at = log.find(severity); at != std::string::npos) check(false, "%s", log.substr(at, log.find('\n', at) - at).c_str());
        check(log.find("device lost") == std::string::npos, "the graphics card was not lost");
        const size_t card = log.find("D3D12 device on ");
        std::printf("%s; Direct3D's debug layer %s; %.1f s\n", card == std::string::npos ? "no card named" : log.substr(card, log.find(" ->", card) - card).c_str(),
                    log.find("D3D12 debug layer on") == std::string::npos ? "not here" : "on", took);
    }
    if (g_failures) std::printf("device: %d of %d checks failed (the log: %ls)\n", g_failures, g_checks, (g_folder / L"xiris.log").c_str());
    else std::printf("device: all %d checks passed\n", g_checks);
    TerminateProcess(GetCurrentProcess(), UINT((std::min)(g_failures, 98)));   // (at once: the DLL's threads are not waited for)
    return 0;
}
