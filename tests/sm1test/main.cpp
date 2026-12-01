// sm1test: offline check of xi12::sm1 (src/native/sm1.cpp).
//
//  1. with folders of captured FFXI shaders (*.bin, not distributed) as arguments, translates each and compiles it (vs_5_0 / ps_5_0) behind the
//     shared contract header, writing the HLSL to tests/sm1test/out/;
//  2. assembles synthetic vs_1_1 / ps_1_1..ps_1_4 programs with D3DXAssembleShader (d3dx9_43.dll) covering every
//     opcode and modifier the translator supports, translates and compiles them; unsupported ones must fail cleanly;
//  3. evaluates a set of small programs on WARP (the translated body called from a compute shader) and compares the
//     results with hand-computed D3D8 expectations (lit, dst, cnd, cmp, _bx2, dp3, shifts, co-issue, a0, ...).
// Exit code = number of failures.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "sm1.hpp"

namespace {

const std::string kRepo = SM1TEST_REPO;
const std::string kOut = kRepo + "/tests/sm1test/out";

// The shared contract header (docs/HOW-IT-WORKS.md) the device prepends.
const char kHeader[] =
    "struct VSOut { float4 pos : SV_Position; float4 d0 : COLOR0; float4 d1 : COLOR1; float4 t[8] : TEXCOORD0; float fog : TEXCOORD8; };\n"
    "cbuffer VSC : register(b0) { float4 c[96]; };\n"
    "cbuffer PSC : register(b1) { float4 pc[8]; };\n"
    "Texture2D tex2d0 : register(t0); Texture2D tex2d1 : register(t1); Texture2D tex2d2 : register(t2); Texture2D tex2d3 : register(t3);\n"
    "TextureCube texcube0 : register(t4); TextureCube texcube1 : register(t5); TextureCube texcube2 : register(t6); TextureCube texcube3 : register(t7);\n"
    "SamplerState samp0 : register(s0); SamplerState samp1 : register(s1); SamplerState samp2 : register(s2); SamplerState samp3 : register(s3);\n"
    "\n";

const char kVsWrap[] = "\nVSOut vs_main(VSIn v) { return vs_body(v); }\n";
const char kPsWrap[] = "\nfloat4 ps_main(VSOut i) : SV_Target { return ps_body(i); }\n";

int g_failures = 0;

void failed() { ++g_failures; }

// ------------------------------------------------------------------------------------------------ helpers

bool read_file(const std::string &path, std::vector<DWORD> &out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    out.assign((bytes.size() + 3) / 4 + 1, 0);
    std::memcpy(out.data(), bytes.data(), bytes.size());
    out.resize(bytes.size() / 4);
    return true;
}

void write_file(const std::string &path, const std::string &text)
{
    std::ofstream f(path, std::ios::binary);
    f << text;
}

std::string blob_text(ID3DBlob *b)
{
    if (!b)
        return {};
    std::string s(static_cast<const char *>(b->GetBufferPointer()), b->GetBufferSize());
    while (!s.empty() && (s.back() == '\0' || s.back() == '\n' || s.back() == '\r'))
        s.pop_back();
    return s;
}

// D3DCompile; returns the bytecode blob (caller releases) or null with the messages in msg.
ID3DBlob *compile(const std::string &src, const char *entry, const char *profile, std::string &msg)
{
    ID3DBlob *code = nullptr, *err = nullptr;
    const HRESULT hr = D3DCompile(src.data(), src.size(), "sm1", nullptr, nullptr, entry, profile,
                                  D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err);
    msg = blob_text(err);
    if (err)
        err->Release();
    if (FAILED(hr)) {
        if (code)
            code->Release();
        if (msg.empty())
            msg = "D3DCompile failed without a message";
        return nullptr;
    }
    return code;
}

// D3DXAssembleShader from d3dx9_43.dll (ID3DXBuffer has ID3DBlob's layout, D3DXMACRO is D3D_SHADER_MACRO).
using AssembleFn = HRESULT(WINAPI *)(LPCSTR, UINT, const D3D_SHADER_MACRO *, void *, DWORD, ID3DBlob **, ID3DBlob **);
AssembleFn g_assemble = nullptr;

bool assemble(const char *src, std::vector<DWORD> &tokens, std::string &msg)
{
    ID3DBlob *code = nullptr, *err = nullptr;
    const HRESULT hr = g_assemble(src, UINT(std::strlen(src)), nullptr, nullptr, 0, &code, &err);
    msg = blob_text(err);
    if (err)
        err->Release();
    if (FAILED(hr) || !code)
        return false;
    tokens.assign(code->GetBufferSize() / 4, 0);
    std::memcpy(tokens.data(), code->GetBufferPointer(), tokens.size() * 4);
    code->Release();
    return true;
}

std::string first_line(const std::string &s)
{
    const size_t n = s.find('\n');
    return n == std::string::npos ? s : s.substr(0, n);
}

std::string hex(uint32_t v)
{
    char b[16];
    std::snprintf(b, sizeof b, "0x%X", v);
    return b;
}

// Translate + wrap + compile; prints one line. Returns the full HLSL (empty on failure).
std::string check_shader(const std::string &label, const std::vector<DWORD> &tok, uint32_t cube_mask, bool quiet_ok = false)
{
    const bool vs = !tok.empty() && (tok[0] >> 16) == 0xFFFE;
    const size_t len = xi12::sm1::token_length(tok.data());
    const xi12::sm1::Result r = vs ? xi12::sm1::translate_vs(tok.data()) : xi12::sm1::translate_ps(tok.data(), cube_mask);
    if (len != tok.size()) {
        std::printf("FAIL %-28s token_length %zu, stream has %zu DWORDs\n", label.c_str(), len, tok.size());
        failed();
    }
    if (!r.ok) {
        std::printf("FAIL %-28s translate: %s\n", label.c_str(), r.error.c_str());
        failed();
        return {};
    }
    const std::string full = kHeader + r.hlsl + (vs ? kVsWrap : kPsWrap);
    std::string msg;
    ID3DBlob *code = compile(full, vs ? "vs_main" : "ps_main", vs ? "vs_5_0" : "ps_5_0", msg);
    if (!code) {
        std::printf("FAIL %-28s D3DCompile:\n%s\n", label.c_str(), msg.c_str());
        failed();
        return full;
    }
    code->Release();
    if (!quiet_ok || !msg.empty()) {
        std::printf("ok   %-28s %s  inputs=%s textures=%s max_const=%d a0=%d%s%s\n", label.c_str(), vs ? "vs" : "ps",
                    hex(r.inputs).c_str(), hex(r.textures).c_str(), r.max_const, int(r.uses_a0),
                    msg.empty() ? "" : "\n     warnings: ", first_line(msg).c_str());
    }
    return full;
}

// ------------------------------------------------------------------------------------------------ 1. FFXI shaders

void ffxi_shaders(int folders, char **folder)
{
    std::printf("== FFXI shaders (%d folders)\n", folders);
    CreateDirectoryA(kOut.c_str(), nullptr);
    std::map<std::string, std::string> written;
    for (int f = 0; f < folders; ++f) {
        const std::string dir = std::string(folder[f]) + "/", d = std::to_string(f + 1);
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA((dir + "*.bin").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) {
            std::printf("FAIL no shaders in %s\n", dir.c_str());
            failed();
            continue;
        }
        do {
            const std::string name = fd.cFileName;
            if (name.rfind("vs_", 0) != 0 && name.rfind("ps_", 0) != 0)
                continue; // decl_*.bin are vertex declarations
            std::vector<DWORD> tok;
            if (!read_file(dir + name, tok) || tok.empty()) {
                std::printf("FAIL %s: unreadable\n", name.c_str());
                failed();
                continue;
            }
            const std::string label = d + "/" + name.substr(0, name.size() - 4);
            const std::string hlsl = check_shader(label, tok, 0);
            if (hlsl.empty())
                continue;
            const std::string base = name.substr(0, name.size() - 4);
            auto it = written.find(base);
            if (it == written.end()) {
                write_file(kOut + "/" + base + ".hlsl", hlsl);
                written[base] = hlsl;
            } else if (it->second != hlsl) {
                write_file(kOut + "/" + base + "." + d + ".hlsl", hlsl);
            }
            if (name[0] == 'p') { // the same pixel shader with every stage bound as a cube map
                check_shader(label + " (cube)", tok, 0xF);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    std::printf("   wrote %zu files to %s\n", written.size(), kOut.c_str());
}

// ------------------------------------------------------------------------------------------------ 2. synthetic coverage

struct Program {
    const char *name;
    const char *src;
    uint32_t cube_mask;
};

const Program kCoverage[] = {
    {"vs11_all",
     "vs_1_1\n"
     "dcl_position v0\n"
     "dcl_normal v3\n"
     "dcl_color v5\n"
     "dcl_texcoord v7\n"
     "def c90, 1, 0.5, 0.25, 2\n"
     "mov a0.x, c20.x\n"
     "mov r0, c[a0.x + 10]\n"
     "add r1, v0, -c1\n"
     "sub r2, r1, c2.wzyx\n"
     "mad r3, r1, r2, c3\n"
     "mul r4, r3, c4.x\n"
     "mov r5, c8\n"
     "dp3 r5.x, r4, c5\n"
     "dp4 r5.y, r4, c6\n"
     "dst r6, r5, r4\n"
     "expp r7, r5.x\n"
     "exp r7.y, r5.y\n"
     "lit r8, r6\n"
     "logp r9, r7.z\n"
     "log r9.w, r7.w\n"
     "mov r10, c9\n"
     "frc r10.xy, r9\n"
     "max r11, r10, r9\n"
     "min r11, r11, c90\n"
     "rcp r0.x, r11.y\n"
     "rsq r0.y, r11.z\n"
     "sge r1, r0, c7\n"
     "slt r2, r0, -c7\n"
     "m3x2 r3.xy, v3, c30\n"
     "m3x3 r4.xyz, v3, c30\n"
     "m3x4 r5, v3, c30\n"
     "m4x3 r6.xyz, v0, c30\n"
     "m4x4 r7, v0, c[a0.x + 40]\n"
     "m4x4 oPos, v0, c0\n"
     "nop\n"
     "mov oD0, v5\n"
     "mov oD1.xyz, r1.zxyw\n"
     "mov oFog, r2.w\n"
     "mov oPts, c90.x\n"
     "mov oT0, r3\n"
     "mov oT1.xy, r4\n"
     "mov oT2, r5\n"
     "mov oT3, r6\n"
     "mov oT4, r7\n"
     "mov oT5, r8\n"
     "mov oT6, r9\n"
     "mov oT7, v7\n",
     0},
    {"vs11_noinput",
     "vs_1_1\n"
     "mov oPos, c0\n",
     0},
    {"ps11_a",
     "ps_1_1\n"
     "def c7, 0.5, 0.25, 0.125, 1\n"
     "tex t0\n"
     "tex t1\n"
     "texcoord t2\n"
     "texkill t3\n"
     "mov r0, t0\n"
     "add r0, r0, -t1_bias\n"
     "sub r1, t1_bx2, -v0_bx2\n"
     "mul_x2 r1, r1, 1-v1\n"
     "mad_x4 r1, r1, c0, t2\n"
     "mad_d2 r1, r1, c1.a, -t2_bias\n"
     "lrp_sat r0, c7, r0, r1\n"
     "nop\n",
     0},
    {"ps11_b",
     "ps_1_1\n"
     "tex t0\n"
     "dp3 r1.rgb, t0, v0\n"
     "+mov r1.a, t0.b\n"
     "dp3_x2 r1, r1_bx2, t0_bx2\n"
     "mov r0, r1\n"
     "cnd r0, r0.a, r1, c7\n",
     0},
    {"ps11_cube",
     "ps_1_1\n"
     "tex t0\n"
     "tex t1\n"
     "tex t2\n"
     "tex t3\n"
     "mul r0, t0, t1\n"
     "mad r0, t2, t3, r0\n",
     0xA},
    {"ps12_dp3",
     "ps_1_2\n"
     "tex t0\n"
     "texdp3tex t1, t0_bx2\n"
     "texdp3 t2, t0\n"
     "dp4 r1, t1, t2\n"
     "cmp r0, r1, t1, -t2\n",
     0},
    {"ps13_reg2",
     "ps_1_3\n"
     "tex t0\n"
     "texreg2ar t1, t0\n"
     "texreg2gb t2, t0\n"
     "texreg2rgb t3, t0\n"
     "mul r0, t1, t2\n"
     "mad r0, t3, c0, r0\n",
     0x8},
    {"ps13_m3x2",
     "ps_1_3\n"
     "tex t0\n"
     "texm3x2pad t1, t0_bx2\n"
     "texm3x2tex t2, t0_bx2\n"
     "mov r0, t2\n",
     0},
    {"ps13_m3x3tex",
     "ps_1_3\n"
     "tex t0\n"
     "texm3x3pad t1, t0_bx2\n"
     "texm3x3pad t2, t0_bx2\n"
     "texm3x3tex t3, t0_bx2\n"
     "mov r0, t3\n",
     0x8},
    {"ps13_m3x3spec",
     "ps_1_3\n"
     "tex t0\n"
     "texm3x3pad t1, t0_bx2\n"
     "texm3x3pad t2, t0_bx2\n"
     "texm3x3spec t3, t0_bx2, c0\n"
     "mov r0, t3\n",
     0x8},
    {"ps13_m3x3vspec",
     "ps_1_3\n"
     "tex t0\n"
     "texm3x3pad t1, t0_bx2\n"
     "texm3x3pad t2, t0_bx2\n"
     "texm3x3vspec t3, t0_bx2\n"
     "mov r0, t3\n",
     0x8},
    {"ps13_m3x3",
     "ps_1_3\n"
     "tex t0\n"
     "texm3x3pad t1, t0_bx2\n"
     "texm3x3pad t2, t0_bx2\n"
     "texm3x3 t3, t0_bx2\n"
     "mov r0, t3\n",
     0},
    {"ps14_all",
     "ps_1_4\n"
     "def c0, 1, 0.5, 0.25, 0\n"
     "texld r0, t0\n"
     "texcrd r1.rgb, t1\n"
     "texcrd r4.rg, t3_dw.xyw\n"
     "mov r4.b, c0.b\n"
     "phase\n"
     "texld r2, r1_dz\n"
     "texld r3, r4\n"
     "texkill r1\n"
     "add_x8 r0.rgb, r0, r1_x2\n"
     "+mov r0.a, c0.b\n"
     "mul_d8 r1.rgb, r2.r, r3.g\n"
     "+mov r1.a, r2.a\n"
     "mad_d4_sat r2, r0, c0, -r1\n"
     "cnd r0, r2, r0, r1\n"
     "cmp_sat r0, r0, r1_bx2, 1-r2\n"
     "mov_sat r5.a, r0.b\n"
     "+mul r5.rgb, r0, r2\n"
     "lrp r0, r5.a, r0, r5\n",
     0x8},
};

// Must fail with a clear error (outside the shared contract).
const Program kUnsupported[] = {
    {"ps11_texbem", "ps_1_1\ntex t0\ntexbem t1, t0\nmov r0, t1\n", 0},
    {"ps11_texbeml", "ps_1_1\ntex t0\ntexbeml t1, t0\nmov r0, t1\n", 0},
    {"ps13_texm3x2depth", "ps_1_3\ntex t0\ntexm3x2pad t1, t0_bx2\ntexm3x2depth t2, t0_bx2\nmov r0, t0\n", 0},
    {"ps14_texdepth", "ps_1_4\ntexcrd r5.rgb, t0\nphase\ntexld r0, t0\ntexdepth r5\n", 0},
    {"ps14_bem", "ps_1_4\ntexld r1, t1\nbem r1.rg, c0, r1\nphase\ntexld r0, r1\n", 0},
    {"ps14_stage5", "ps_1_4\ntexld r5, t0\nmov r0, r5\n", 0},
    {"vs20", "vs_2_0\ndcl_position v0\nmov oPos, v0\n", 0},
};

void synthetic()
{
    std::printf("== synthetic coverage (D3DXAssembleShader)\n");
    const std::string dir = kOut + "/synthetic";
    CreateDirectoryA(dir.c_str(), nullptr);
    for (const Program &p : kCoverage) {
        std::vector<DWORD> tok;
        std::string msg;
        if (!assemble(p.src, tok, msg)) {
            std::printf("FAIL %-28s D3DXAssembleShader: %s\n", p.name, msg.c_str());
            failed();
            continue;
        }
        const std::string hlsl = check_shader(p.name, tok, p.cube_mask);
        if (!hlsl.empty())
            write_file(dir + "/" + p.name + ".hlsl", hlsl);
    }
    for (const Program &p : kUnsupported) {
        std::vector<DWORD> tok;
        std::string msg;
        if (!assemble(p.src, tok, msg)) {
            std::printf("FAIL %-28s D3DXAssembleShader: %s\n", p.name, msg.c_str());
            failed();
            continue;
        }
        const bool vs = (tok[0] >> 16) == 0xFFFE;
        const xi12::sm1::Result r = vs ? xi12::sm1::translate_vs(tok.data()) : xi12::sm1::translate_ps(tok.data(), 0);
        if (r.ok) {
            std::printf("FAIL %-28s translated although unsupported\n", p.name);
            failed();
        } else {
            std::printf("ok   %-28s rejected: %s\n", p.name, r.error.c_str());
        }
        if (xi12::sm1::token_length(tok.data()) != tok.size()) {
            std::printf("FAIL %-28s token_length %zu, stream has %zu DWORDs\n", p.name,
                        xi12::sm1::token_length(tok.data()), tok.size());
            failed();
        }
    }
    // malformed input
    const DWORD bad_version[] = {0xFFFE0200, 0x0000FFFF};
    const DWORD wrong_kind[] = {0xFFFF0101, 0x0000FFFF};
    const DWORD bad_op[] = {0xFFFE0101, 0x00000019, 0x0000FFFF};
    const xi12::sm1::Result r1 = xi12::sm1::translate_vs(bad_version), r2 = xi12::sm1::translate_vs(wrong_kind),
                            r3 = xi12::sm1::translate_vs(bad_op), r4 = xi12::sm1::translate_vs(nullptr);
    const bool all_rejected = !r1.ok && !r2.ok && !r3.ok && !r4.ok;
    std::printf("%s malformed streams rejected: \"%s\" / \"%s\" / \"%s\" / \"%s\"\n", all_rejected ? "ok  " : "FAIL",
                r1.error.c_str(), r2.error.c_str(), r3.error.c_str(), r4.error.c_str());
    if (!all_rejected)
        failed();
}

// ------------------------------------------------------------------------------------------------ 3. numeric checks on WARP

struct F4 {
    float x, y, z, w;
};

struct Check {
    int slot; // vs: 0 pos, 1 d0, 2 d1, 3+k oTk, 11 fog (x); ps: 0 = r0
    F4 v;
};

struct NumTest {
    const char *name;
    const char *src;
    std::vector<std::pair<int, F4>> consts; // c# (vs) or pc# (ps)
    std::vector<std::pair<int, F4>> inputs; // vs: v#; ps: 0 = v0, 1 = v1, 2 + k = texture coordinate k
    std::vector<Check> checks;
    std::vector<DWORD> raw; // used instead of src when src is null (streams D3DX would not assemble)
};

const float kInf = std::numeric_limits<float>::infinity();

class Warp {
public:
    bool init()
    {
        const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev_, nullptr,
                                     &ctx_)))
            return false;
        const UINT sizes[3] = {96 * 16, 8 * 16, 16 * 16};
        for (int k = 0; k < 3; ++k) {
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = sizes[k];
            bd.Usage = D3D11_USAGE_DEFAULT;
            bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            if (FAILED(dev_->CreateBuffer(&bd, nullptr, &cb_[k])))
                return false;
        }
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 16 * 16;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        bd.StructureByteStride = 16;
        if (FAILED(dev_->CreateBuffer(&bd, nullptr, &out_)))
            return false;
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
        ud.Format = DXGI_FORMAT_UNKNOWN;
        ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.NumElements = 16;
        if (FAILED(dev_->CreateUnorderedAccessView(out_, &ud, &uav_)))
            return false;
        bd.Usage = D3D11_USAGE_STAGING;
        bd.BindFlags = 0;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        return SUCCEEDED(dev_->CreateBuffer(&bd, nullptr, &stage_));
    }

    // Runs cs_main of src with the three constant buffers; out receives 16 float4.
    bool run(const std::string &src, const float *vsc, const float *psc, const float *tin, float *out, std::string &msg)
    {
        ID3DBlob *code = compile(src, "cs_main", "cs_5_0", msg);
        if (!code)
            return false;
        ID3D11ComputeShader *cs = nullptr;
        const HRESULT hr = dev_->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &cs);
        code->Release();
        if (FAILED(hr)) {
            msg = "CreateComputeShader failed";
            return false;
        }
        ctx_->UpdateSubresource(cb_[0], 0, nullptr, vsc, 0, 0);
        ctx_->UpdateSubresource(cb_[1], 0, nullptr, psc, 0, 0);
        ctx_->UpdateSubresource(cb_[2], 0, nullptr, tin, 0, 0);
        const UINT junk[4] = {0x7fc00bad, 0x7fc00bad, 0x7fc00bad, 0x7fc00bad};
        ctx_->ClearUnorderedAccessViewUint(uav_, junk);
        ctx_->CSSetConstantBuffers(0, 3, cb_);
        ctx_->CSSetUnorderedAccessViews(0, 1, &uav_, nullptr);
        ctx_->CSSetShader(cs, nullptr, 0);
        ctx_->Dispatch(1, 1, 1);
        ctx_->CopyResource(stage_, out_);
        D3D11_MAPPED_SUBRESOURCE m;
        bool ok = SUCCEEDED(ctx_->Map(stage_, 0, D3D11_MAP_READ, 0, &m));
        if (ok) {
            std::memcpy(out, m.pData, 16 * 16);
            ctx_->Unmap(stage_, 0);
        } else {
            msg = "Map failed";
        }
        cs->Release();
        return ok;
    }

    ~Warp()
    {
        if (stage_) stage_->Release();
        if (uav_) uav_->Release();
        if (out_) out_->Release();
        for (ID3D11Buffer *b : cb_)
            if (b) b->Release();
        if (ctx_) ctx_->Release();
        if (dev_) dev_->Release();
    }

private:
    ID3D11Device *dev_ = nullptr;
    ID3D11DeviceContext *ctx_ = nullptr;
    ID3D11Buffer *cb_[3] = {};
    ID3D11Buffer *out_ = nullptr;
    ID3D11Buffer *stage_ = nullptr;
    ID3D11UnorderedAccessView *uav_ = nullptr;
};

bool close_to(float got, float want)
{
    if (std::isinf(want))
        return got == want;
    return std::fabs(got - want) <= 1e-4f * std::fmax(1.f, std::fabs(want));
}

std::vector<NumTest> numeric_tests()
{
    const float lit_clamped = std::pow(0.999f, 127.9961f); // lit clamps the exponent to +-127.9961
    return {
        // ---------------------------------------------------------------- vertex shaders
        {"vs lit",
         "vs_1_1\nlit r0, c0\nmov oT0, r0\nlit r1, c1\nmov oT1, r1\nlit r2, c2\nmov oT2, r2\n"
         "lit r3, c3\nmov oT3, r3\nlit r4, c4\nmov oT4, r4\nmov oPos, c95\n",
         {{0, {0.5f, 0.8f, 0, 2}}, {1, {-0.5f, 0.8f, 0, 2}}, {2, {0.5f, -0.8f, 0, 2}}, {3, {0.25f, 0.999f, 0, 200}},
          {4, {0.25f, 0.5f, 0, 0}}},
         {},
         {{3, {1, 0.5f, 0.64f, 1}}, {4, {1, 0, 0, 1}}, {5, {1, 0.5f, 0, 1}}, {6, {1, 0.25f, lit_clamped, 1}},
          {7, {1, 0.25f, 1, 1}}}},
        {"vs dst",
         "vs_1_1\nmov r1, c0\ndst r0, r1, c1\nmov oT0, r0\nmov oPos, c95\n",
         {{0, {9, 2, 3, 9}}, {1, {9, 4, 9, 5}}},
         {},
         {{3, {1, 8, 3, 5}}}},
        {"vs dp3 dp4 swizzle negate mask",
         "vs_1_1\nmov r1, c0\ndp3 r0, r1, c1\nmov oT0, r0\nmov r2, c2\ndp4 r2.y, r1, c1\nmov oT1, r2\n"
         "mov oT2.xy, -c0.wzyx\nmad oT3, r1, c1.x, -r1\nmov r3, c2\nmov r3.xz, -c0.wzyx\nmov oT4, r3\n"
         "mov oPos, c95\n",
         {{0, {1, 2, 3, 4}}, {1, {4, 5, 6, 7}}},
         {},
         {{3, {32, 32, 32, 32}}, {4, {0, 60, 0, 0}}, {5, {-4, -3, 0, 1}}, {6, {3, 6, 9, 12}}, {7, {-4, 0, -2, 0}}}},
        {"vs rcp rsq log exp expp logp frc",
         "vs_1_1\nrcp r0.x, c0.x\nrcp r0.y, c0.y\nrsq r0.z, c0.x\nrsq r0.w, c0.z\nmov oT0, r0\n"
         "log r1.x, c0.x\nlog r1.y, c0.w\nlog r1.z, -c0.w\nexp r1.w, c1.x\nmov oT1, r1\n"
         "expp r2, c1.y\nmov oT2, r2\nlogp r3, c1.z\nmov oT3, r3\nmov r4, c3\nfrc r4.xy, c2\nmov oT4, r4\n"
         "rcp r5, c0.w\nmov oT5, r5\nmov oPos, c95\n",
         {{0, {0, 4, -4, 8}}, {1, {3, 2.5f, 10, 0}}, {2, {1.25f, -0.25f, 7, 7}}},
         {},
         {{3, {kInf, 0.25f, kInf, 0.5f}},
          {4, {-kInf, 3, 3, 8}},
          {5, {4, 0.5f, 5.656854f, 1}},
          {6, {3, 1.25f, 3.321928f, 1}},
          {7, {0.25f, 0.75f, 0, 0}},
          {8, {0.125f, 0.125f, 0.125f, 0.125f}}}},
        {"vs sge slt min max sub mul add",
         "vs_1_1\nmov r1, c0\nsge r0, r1, c1\nmov oT0, r0\nslt r0, r1, c1\nmov oT1, r0\nmin r0, r1, c1\nmov oT2, r0\n"
         "max r0, r1, c1\nmov oT3, r0\nsub r0, r1, c1\nmov oT4, r0\nmul r0, r1, c1\nmov oT5, r0\n"
         "add r0, r1, c1.wzyx\nmov oT6, r0\nmov oPos, c95\n",
         {{0, {1, 2, 3, 4}}, {1, {2, 2, 2, 3}}},
         {},
         {{3, {0, 1, 1, 1}}, {4, {1, 0, 0, 0}}, {5, {1, 2, 2, 3}}, {6, {2, 2, 3, 4}}, {7, {-1, 0, 1, 1}},
          {8, {2, 4, 6, 12}}, {9, {4, 4, 5, 6}}}},
        {"vs a0 relative addressing (floor)",
         "vs_1_1\nmov a0.x, c0.x\nmov oT0, c[a0.x + 20]\nmov a0.x, c0.y\nmov oT1, c[a0.x + 21]\n"
         "mov a0.x, c0.z\nmov r1, c1\nm4x4 oT2, r1, c[a0.x + 30]\nmov oPos, c95\n",
         {{0, {2.7f, -0.5f, 1.0f, 0}}, {1, {1, 1, 1, 1}}, {20, {1, 1, 1, 1}}, {21, {2, 2, 2, 2}},
          {22, {5, 6, 7, 8}}, {31, {1, 0, 0, 0}}, {32, {0, 2, 0, 0}}, {33, {0, 0, 3, 0}}, {34, {1, 1, 1, 1}}},
         {},
         {{3, {5, 6, 7, 8}}, {4, {1, 1, 1, 1}}, {5, {1, 2, 3, 4}}}},
        {"vs m4x4 m4x3 m3x4 m3x3 m3x2",
         "vs_1_1\ndcl_position v0\nmov r1, c0\nmov r3, c0\nmov r4, c0\nm4x4 r0, v0, c10\nmov oT0, r0\nm4x3 r1.xyz, v0, c10\nmov oT1, r1\n"
         "m3x4 r2, v0, c10\nmov oT2, r2\nm3x3 r3.xyz, v0, c10\nmov oT3, r3\nm3x2 r4.xy, v0, c10\nmov oT4, r4\n"
         "mov oPos, v0\n",
         {{10, {1, 0, 0, 5}}, {11, {0, 2, 0, 6}}, {12, {0, 0, 3, 7}}, {13, {1, 1, 1, 1}}},
         {{0, {1, 2, 3, 1}}},
         {{0, {1, 2, 3, 1}}, {3, {6, 10, 16, 7}}, {4, {6, 10, 16, 0}}, {5, {1, 4, 9, 6}}, {6, {1, 4, 9, 0}},
          {7, {1, 4, 0, 0}}}},
        {"vs outputs: clamp, fog, defaults, def",
         "vs_1_1\ndef c40, 1, 2, 3, 4\nmov oD0, c0\nmov oD1, -c0\nmov oFog, c0.z\nmov oT0, c40\nmov oPts, c0.x\nmov oPos, c95\n",
         {{0, {1.5f, -0.5f, 0.5f, 2}}, {40, {9, 9, 9, 9}}},
         {},
         {{0, {0, 0, 0, 0}}, {1, {1, 0, 0.5f, 1}}, {2, {0, 0.5f, 0, 0}}, {11, {0.5f, 0.5f, 0.5f, 0.5f}},
          {3, {1, 2, 3, 4}}, {10, {0, 0, 0, 1}}}},
        // D3D8-style stream (no oPos write, unmasked oFog): every output keeps its default
        {"vs defaults (raw tokens: nop; mov oFog, c0)",
         nullptr,
         {{0, {0.25f, 7, 7, 7}}},
         {},
         {{0, {0, 0, 0, 0}}, {1, {1, 1, 1, 1}}, {2, {0, 0, 0, 0}}, {3, {0, 0, 0, 1}}, {10, {0, 0, 0, 1}},
          {11, {0.25f, 0.25f, 0.25f, 0.25f}}},
         {0xFFFE0101, 0x00000000, 0x00000001, 0xC00F0001, 0xA0E40000, 0x0000FFFF}},
        {"vs def + relative addressing",
         "vs_1_1\ndef c5, 1, 2, 3, 4\nmov a0.x, c0.x\nmov oT0, c[a0.x + 2]\nmov oT1, c[a0.x + 3]\nmov oPos, c95\n",
         {{0, {3.2f, 0, 0, 0}}, {5, {9, 9, 9, 9}}, {6, {6, 6, 6, 6}}},
         {},
         {{3, {1, 2, 3, 4}}, {4, {6, 6, 6, 6}}}},
        {"vs inputs",
         "vs_1_1\ndcl_normal v3\ndcl_texcoord v7\nmov r0, v3\nadd oT0, r0, v7\nmov oD0, v3.w\nmov oPos, c95\n",
         {},
         {{3, {1, 2, 3, 0.25f}}, {7, {10, 20, 30, 40}}},
         {{3, {11, 22, 33, 40.25f}}, {1, {0.25f, 0.25f, 0.25f, 0.25f}}}},
        // ---------------------------------------------------------------- pixel shaders
        {"ps dp3 _bx2",
         "ps_1_1\ndp3 r0, v0_bx2, v1_bx2\n",
         {},
         {{0, {0.75f, 0.25f, 0.5f, 1}}, {1, {1, 0.5f, 0, 0}}},
         {{0, {0.5f, 0.5f, 0.5f, 0.5f}}}},
        {"ps dp3 rgb + co-issued alpha",
         "ps_1_1\ndp3_sat r0.rgb, v0_bx2, v1_bx2\n+mul_x4 r0.a, v0, v1.b\n",
         {},
         {{0, {1, 1, 0.5f, 0.25f}}, {1, {1, 1, 1, 0.5f}}},
         {{0, {1, 1, 1, 1}}}},
        {"ps shifts _x2 _x4 (no clamp)",
         "ps_1_1\nmul_x2 r0.rgb, v0, c0\n+mul_x4 r0.a, v0, c0\n",
         {{0, {0.5f, 0.5f, 0.5f, 0.5f}}},
         {{0, {0.75f, 0.25f, 0.5f, 1}}},
         {{0, {0.75f, 0.25f, 0.5f, 2}}}},
        {"ps shifts _d2 _x4_sat",
         "ps_1_1\nmul_d2 r0.rgb, v0, c1\n+mul_x4_sat r0.a, v0, c1\n",
         {{1, {1, 1, 1, 1}}},
         {{0, {0.75f, 0.25f, 0.5f, 1}}},
         {{0, {0.375f, 0.125f, 0.25f, 1}}}},
        {"ps_1_4 shifts _x8 _d4 _d8 _sat",
         "ps_1_4\nmul_x8 r0.r, v0, c0\nmul_d4 r0.g, v0, c1\nmul_d8 r0.b, v0, c1\nmov_sat r0.a, -v0\n",
         {{0, {0.5f, 0.5f, 0.5f, 0.5f}}, {1, {1, 1, 1, 1}}},
         {{0, {0.75f, 0.25f, 0.5f, 1}}},
         {{0, {3, 0.0625f, 0.0625f, 0}}}},
        {"ps cnd r0.a > 0.5",
         "ps_1_1\nmov r0, c0\ncnd r1, r0.a, c1, c2\nmov r0, r1\n",
         {{0, {0, 0, 0, 0.6f}}, {1, {0.1f, 0.2f, 0.3f, 0.4f}}, {2, {0.9f, 0.8f, 0.7f, 0.6f}}},
         {},
         {{0, {0.1f, 0.2f, 0.3f, 0.4f}}}},
        {"ps cnd r0.a == 0.5 takes src2",
         "ps_1_1\nmov r0, c0\ncnd r1, r0.a, c1, c2\nmov r0, r1\n",
         {{0, {1, 1, 1, 0.5f}}, {1, {0.1f, 0.2f, 0.3f, 0.4f}}, {2, {0.9f, 0.8f, 0.7f, 0.6f}}},
         {},
         {{0, {0.9f, 0.8f, 0.7f, 0.6f}}}},
        {"ps_1_4 cnd per component",
         "ps_1_4\nmov r1, c1\ncnd r0, c0, r1, c2\n",
         {{0, {0.6f, 0.5f, 0.4f, 1}}, {1, {0.1f, 0.2f, 0.3f, 0.4f}}, {2, {0.9f, 0.8f, 0.7f, 0.6f}}},
         {},
         {{0, {0.1f, 0.8f, 0.7f, 0.4f}}}},
        {"ps_1_2 cmp",
         "ps_1_2\nmov r1, c1\ncmp r0, c0, r1, c2\n",
         {{0, {-1, 0, 1, -0.5f}}, {1, {0.1f, 0.2f, 0.3f, 0.4f}}, {2, {0.9f, 0.8f, 0.7f, 0.6f}}},
         {},
         {{0, {0.9f, 0.2f, 0.3f, 0.6f}}}},
        {"ps lrp",
         "ps_1_1\nmov r1, c1\nlrp r0, c0, r1, c2\n",
         {{0, {0.25f, 0.25f, 0.25f, 0.25f}}, {1, {1, 0, 1, 0}}, {2, {0, 1, 0.5f, 0.5f}}},
         {},
         {{0, {0.25f, 0.75f, 0.625f, 0.375f}}}},
        {"ps invert, negate, _bias",
         "ps_1_1\nmov r1, c0\nadd r0, 1-v0, -r1_bias\n",
         {{0, {0.25f, 0.5f, 1, 0}}},
         {{0, {0.75f, 0.25f, 0.5f, 1}}},
         {{0, {0.5f, 0.75f, 0, 0.5f}}}},
        {"ps mad _bias, -_bx2",
         "ps_1_1\nmad r0, v0_bias, c0, -v1_bx2\n",
         {{0, {1, 1, 1, 1}}},
         {{0, {0.75f, 0.25f, 0.5f, 1}}, {1, {1, 0.5f, 0, 0}}},
         {{0, {-0.75f, -0.25f, 1, 1.5f}}}},
        {"ps co-issue reads before writes",
         "ps_1_1\nmov r0, c0\nmov r0.rgb, c1\n+mov r0.a, r0.b\n",
         {{0, {0.1f, 0.2f, 0.3f, 0.4f}}, {1, {0.5f, 0.6f, 0.7f, 0.8f}}},
         {},
         {{0, {0.5f, 0.6f, 0.7f, 0.3f}}}},
        {"ps texcoord saturates, w = 1",
         "ps_1_1\ntexcoord t0\nmov r0, t0\n",
         {},
         {{2, {1.5f, 0.25f, -1, 7}}},
         {{0, {1, 0.25f, 0, 1}}}},
        {"ps def override",
         "ps_1_1\ndef c3, 0.5, 0.25, 0.125, 1\nmul r0, c3, c0\n",
         {{0, {1, 1, 1, 0.5f}}, {3, {9, 9, 9, 9}}},
         {},
         {{0, {0.5f, 0.25f, 0.125f, 0.5f}}}},
        {"ps_1_2 dp4 replicate swizzle",
         "ps_1_2\ndp4 r0, c0, c1\nmov r0.a, c1.b\n",
         {{0, {0.1f, 0.2f, 0.3f, 0.4f}}, {1, {0.5f, 0.6f, 0.9f, 0.8f}}},
         {},
         {{0, {0.76f, 0.76f, 0.76f, 0.9f}}}},
        {"ps_1_2 texm3x3",
         "ps_1_2\ntexcoord t0\ntexm3x3pad t1, t0\ntexm3x3pad t2, t0\ntexm3x3 t3, t0\nadd r0, t3, c0\n",
         {{0, {0, 0, 0, 0}}},
         {{2, {0.5f, 0.25f, 1, 0}}, {3, {1, 0, 0, 0}}, {4, {0, 1, 0, 0}}, {5, {0, 0, 1, 0}}},
         {{0, {0.5f, 0.25f, 1, 1}}}},
        {"ps_1_2 texdp3",
         "ps_1_2\ntexcoord t0\ntexdp3 t1, t0\nmov r0, t1\n",
         {},
         {{2, {0.5f, 0.25f, 1, 0}}, {3, {1, 2, 3, 0}}},
         {{0, {4, 4, 4, 4}}}},
        {"ps_1_4 texcrd, _x2, replicate .r/.g",
         "ps_1_4\ntexcrd r1.rgb, t0\nmov r0, c0\nsub r0.rgb, r1_x2, c1\nmov r0.a, r1.g\n",
         {{0, {9, 9, 9, 9}}, {1, {0.1f, 0.1f, 0.1f, 0.1f}}},
         {{2, {0.1f, 0.2f, 0.3f, 0.4f}}},
         {{0, {0.1f, 0.3f, 0.5f, 0.2f}}}},
    };
}

void numeric()
{
    std::printf("== numeric checks (translated HLSL run on WARP vs. hand-computed D3D8 results)\n");
    Warp warp;
    if (!warp.init()) {
        std::printf("FAIL could not create a WARP device\n");
        failed();
        return;
    }
    for (const NumTest &t : numeric_tests()) {
        std::vector<DWORD> tok = t.raw;
        std::string msg;
        if (t.src && !assemble(t.src, tok, msg)) {
            std::printf("FAIL %-40s D3DXAssembleShader: %s\n", t.name, msg.c_str());
            failed();
            continue;
        }
        const bool vs = (tok[0] >> 16) == 0xFFFE;
        const xi12::sm1::Result r = vs ? xi12::sm1::translate_vs(tok.data()) : xi12::sm1::translate_ps(tok.data(), 0);
        if (!r.ok) {
            std::printf("FAIL %-40s translate: %s\n", t.name, r.error.c_str());
            failed();
            continue;
        }
        float vsc[96 * 4] = {}, psc[8 * 4] = {}, tin[16 * 4] = {}, out[16 * 4] = {};
        for (const auto &c : t.consts)
            std::memcpy((vs ? vsc : psc) + c.first * 4, &c.second, 16);
        for (const auto &in : t.inputs)
            std::memcpy(tin + in.first * 4, &in.second, 16);
        std::string src = kHeader + r.hlsl;
        src += "\ncbuffer TIN : register(b2) { float4 tin[16]; };\n"
               "RWStructuredBuffer<float4> tout : register(u0);\n"
               "[numthreads(1, 1, 1)]\nvoid cs_main()\n{\n";
        if (vs) {
            src += "    VSIn v = (VSIn)0;\n";
            for (int n = 0; n < 16; ++n)
                if (r.inputs & (1u << n))
                    src += "    v.v" + std::to_string(n) + " = tin[" + std::to_string(n) + "];\n";
            src += "    VSOut o = vs_body(v);\n"
                   "    tout[0] = o.pos;\n    tout[1] = o.d0;\n    tout[2] = o.d1;\n"
                   "    for (int k = 0; k < 8; ++k)\n        tout[3 + k] = o.t[k];\n"
                   "    tout[11] = o.fog.xxxx;\n}\n";
        } else {
            src += "    VSOut i = (VSOut)0;\n    i.d0 = tin[0];\n    i.d1 = tin[1];\n"
                   "    for (int k = 0; k < 8; ++k)\n        i.t[k] = tin[2 + k];\n"
                   "    i.fog = 1;\n    tout[0] = ps_body(i);\n}\n";
        }
        if (!warp.run(src, vsc, psc, tin, out, msg)) {
            std::printf("FAIL %-40s %s\n", t.name, msg.c_str());
            failed();
            continue;
        }
        bool ok = true;
        std::string detail;
        for (const Check &c : t.checks) {
            const float *got = out + c.slot * 4;
            const float want[4] = {c.v.x, c.v.y, c.v.z, c.v.w};
            for (int k = 0; k < 4; ++k) {
                if (!close_to(got[k], want[k])) {
                    ok = false;
                    char b[160];
                    std::snprintf(b, sizeof b, "\n     slot %d: got (%g, %g, %g, %g) want (%g, %g, %g, %g)", c.slot,
                                  got[0], got[1], got[2], got[3], want[0], want[1], want[2], want[3]);
                    detail += b;
                    break;
                }
            }
        }
        std::printf("%s %-40s%s\n", ok ? "ok  " : "FAIL", t.name, detail.c_str());
        if (!ok) {
            failed();
            std::printf("%s\n", r.hlsl.c_str());
        }
    }
}

} // namespace

int main(int argc, char **argv)
{
    HMODULE d3dx = LoadLibraryA("d3dx9_43.dll");
    g_assemble = d3dx ? reinterpret_cast<AssembleFn>(GetProcAddress(d3dx, "D3DXAssembleShader")) : nullptr;

    ffxi_shaders(argc - 1, argv + 1);
    if (g_assemble) {
        synthetic();
        numeric();
    } else {
        std::printf("FAIL d3dx9_43.dll / D3DXAssembleShader not available: synthetic and numeric checks skipped\n");
        failed();
    }
    std::printf("== %d failure(s)\n", g_failures);
    return g_failures;
}
