// xi12::sm1 - Direct3D 8 shader bytecode to HLSL (see sm1.hpp).
//
// One pass decodes the token stream into instructions (SM1 instruction tokens carry no length; the operand count
// comes from the opcode), a prepass collects `def` constants and relative addressing, then every instruction becomes
// one or a few HLSL statements on float4 locals named after the D3D registers. The output only references the shared
// contract (VSOut, c[], pc[], tex2dN/texcubeN/sampN); helpers it needs are emitted in front of the body.
#include "sm1.hpp"

#include <d3d9types.h>

#include <array>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace xi12::sm1 {
namespace {

constexpr size_t kMaxTokens = size_t(1) << 18; // a stream with no end token is rejected after this many DWORDs
const char kComp[] = "xyzw";

// ------------------------------------------------------------------------------------------------ token fields

inline bool is_vs_version(DWORD v) { return (v >> 16) == 0xFFFE; }
inline bool is_ps_version(DWORD v) { return (v >> 16) == 0xFFFF; }
inline unsigned ver_of(DWORD v) { return v & 0xFFFF; } // 0x0101 = x_1_1

inline DWORD opcode(DWORD t) { return t & D3DSI_OPCODE_MASK; }
inline unsigned reg_type(DWORD t)
{
    return ((t & D3DSP_REGTYPE_MASK) >> D3DSP_REGTYPE_SHIFT) | ((t & D3DSP_REGTYPE_MASK2) >> D3DSP_REGTYPE_SHIFT2);
}
inline unsigned reg_num(DWORD t) { return t & D3DSP_REGNUM_MASK; }
inline bool relative(DWORD t) { return (t & D3DVS_ADDRESSMODE_MASK) != 0; }
inline unsigned write_mask(DWORD t) { return (t & D3DSP_WRITEMASK_ALL) >> 16; }
inline unsigned swizzle(DWORD t) { return (t & D3DVS_SWIZZLE_MASK) >> D3DVS_SWIZZLE_SHIFT; }
inline unsigned swz_comp(DWORD t, unsigned pos) { return (swizzle(t) >> (2 * pos)) & 3; }
inline DWORD src_mod(DWORD t) { return t & D3DSP_SRCMOD_MASK; }
inline unsigned dst_shift(DWORD t) { return (t & D3DSP_DSTSHIFT_MASK) >> D3DSP_DSTSHIFT_SHIFT; }

// Parameter tokens following an SM1 instruction token; -1 if the opcode isn't an SM1 instruction.
int param_count(DWORD op, DWORD version)
{
    const bool ps14 = is_ps_version(version) && ver_of(version) >= 0x0104;
    switch (op) {
    case D3DSIO_NOP:
    case D3DSIO_PHASE:
        return 0;
    case D3DSIO_MOV: case D3DSIO_RCP: case D3DSIO_RSQ: case D3DSIO_EXP: case D3DSIO_LOG: case D3DSIO_LIT:
    case D3DSIO_FRC: case D3DSIO_EXPP: case D3DSIO_LOGP:
        return 2;
    case D3DSIO_ADD: case D3DSIO_SUB: case D3DSIO_MUL: case D3DSIO_DP3: case D3DSIO_DP4: case D3DSIO_MIN:
    case D3DSIO_MAX: case D3DSIO_SLT: case D3DSIO_SGE: case D3DSIO_DST: case D3DSIO_M4x4: case D3DSIO_M4x3:
    case D3DSIO_M3x4: case D3DSIO_M3x3: case D3DSIO_M3x2: case D3DSIO_BEM:
        return 3;
    case D3DSIO_MAD: case D3DSIO_LRP: case D3DSIO_CND: case D3DSIO_CMP:
        return 4;
    case D3DSIO_DCL: // D3D9 assemblers: declaration token + register
        return 2;
    case D3DSIO_DEF: // register + 4 floats
        return 5;
    case D3DSIO_TEXCOORD: // ps_1_4 texcrd dst, src
    case D3DSIO_TEX:      // ps_1_4 texld dst, src
        return ps14 ? 2 : 1;
    case D3DSIO_TEXKILL: case D3DSIO_TEXDEPTH:
        return 1;
    case D3DSIO_TEXBEM: case D3DSIO_TEXBEML: case D3DSIO_TEXREG2AR: case D3DSIO_TEXREG2GB:
    case D3DSIO_TEXM3x2PAD: case D3DSIO_TEXM3x2TEX: case D3DSIO_TEXM3x3PAD: case D3DSIO_TEXM3x3TEX:
    case D3DSIO_TEXM3x3VSPEC: case D3DSIO_TEXREG2RGB: case D3DSIO_TEXDP3TEX: case D3DSIO_TEXM3x2DEPTH:
    case D3DSIO_TEXDP3: case D3DSIO_TEXM3x3:
        return 2;
    case D3DSIO_TEXM3x3SPEC:
        return 3;
    default:
        return -1;
    }
}

// DWORDs taken by the instruction at p, its own token included (never 0).
size_t inst_size(const DWORD *p, DWORD version)
{
    const DWORD tok = p[0], op = opcode(tok);
    if (op == D3DSIO_COMMENT)
        return 1 + ((tok & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT);
    if (D3DSHADER_VERSION_MAJOR(version) >= 2)
        return 1 + ((tok & D3DSI_INSTLENGTH_MASK) >> D3DSI_INSTLENGTH_SHIFT);
    int n = param_count(op, version);
    if (n < 0) { // unknown SM1 opcode: parameter tokens have bit 31 set, instruction tokens don't
        n = 0;
        while (n < 8 && (p[1 + n] & 0x80000000u))
            ++n;
    }
    return 1 + size_t(n);
}

const char *op_name(DWORD op, bool ps14)
{
    switch (op) {
    case D3DSIO_NOP: return "nop";
    case D3DSIO_MOV: return "mov";
    case D3DSIO_ADD: return "add";
    case D3DSIO_SUB: return "sub";
    case D3DSIO_MAD: return "mad";
    case D3DSIO_MUL: return "mul";
    case D3DSIO_RCP: return "rcp";
    case D3DSIO_RSQ: return "rsq";
    case D3DSIO_DP3: return "dp3";
    case D3DSIO_DP4: return "dp4";
    case D3DSIO_MIN: return "min";
    case D3DSIO_MAX: return "max";
    case D3DSIO_SLT: return "slt";
    case D3DSIO_SGE: return "sge";
    case D3DSIO_EXP: return "exp";
    case D3DSIO_LOG: return "log";
    case D3DSIO_LIT: return "lit";
    case D3DSIO_DST: return "dst";
    case D3DSIO_LRP: return "lrp";
    case D3DSIO_FRC: return "frc";
    case D3DSIO_M4x4: return "m4x4";
    case D3DSIO_M4x3: return "m4x3";
    case D3DSIO_M3x4: return "m3x4";
    case D3DSIO_M3x3: return "m3x3";
    case D3DSIO_M3x2: return "m3x2";
    case D3DSIO_DCL: return "dcl";
    case D3DSIO_TEXCOORD: return ps14 ? "texcrd" : "texcoord";
    case D3DSIO_TEXKILL: return "texkill";
    case D3DSIO_TEX: return ps14 ? "texld" : "tex";
    case D3DSIO_TEXBEM: return "texbem";
    case D3DSIO_TEXBEML: return "texbeml";
    case D3DSIO_TEXREG2AR: return "texreg2ar";
    case D3DSIO_TEXREG2GB: return "texreg2gb";
    case D3DSIO_TEXM3x2PAD: return "texm3x2pad";
    case D3DSIO_TEXM3x2TEX: return "texm3x2tex";
    case D3DSIO_TEXM3x3PAD: return "texm3x3pad";
    case D3DSIO_TEXM3x3TEX: return "texm3x3tex";
    case D3DSIO_TEXM3x3SPEC: return "texm3x3spec";
    case D3DSIO_TEXM3x3VSPEC: return "texm3x3vspec";
    case D3DSIO_EXPP: return "expp";
    case D3DSIO_LOGP: return "logp";
    case D3DSIO_CND: return "cnd";
    case D3DSIO_DEF: return "def";
    case D3DSIO_TEXREG2RGB: return "texreg2rgb";
    case D3DSIO_TEXDP3TEX: return "texdp3tex";
    case D3DSIO_TEXM3x2DEPTH: return "texm3x2depth";
    case D3DSIO_TEXDP3: return "texdp3";
    case D3DSIO_TEXM3x3: return "texm3x3";
    case D3DSIO_TEXDEPTH: return "texdepth";
    case D3DSIO_CMP: return "cmp";
    case D3DSIO_BEM: return "bem";
    case D3DSIO_PHASE: return "phase";
    default: return nullptr;
    }
}

bool is_tex_op(DWORD op)
{
    return (op >= D3DSIO_TEXCOORD && op <= D3DSIO_TEXM3x3VSPEC) ||
           (op >= D3DSIO_TEXREG2RGB && op <= D3DSIO_TEXDEPTH) || op == D3DSIO_BEM;
}

bool is_vs_alu(DWORD op)
{
    switch (op) {
    case D3DSIO_MOV: case D3DSIO_ADD: case D3DSIO_SUB: case D3DSIO_MAD: case D3DSIO_MUL: case D3DSIO_RCP:
    case D3DSIO_RSQ: case D3DSIO_DP3: case D3DSIO_DP4: case D3DSIO_MIN: case D3DSIO_MAX: case D3DSIO_SLT:
    case D3DSIO_SGE: case D3DSIO_EXP: case D3DSIO_LOG: case D3DSIO_LIT: case D3DSIO_DST: case D3DSIO_LRP:
    case D3DSIO_FRC: case D3DSIO_M4x4: case D3DSIO_M4x3: case D3DSIO_M3x4: case D3DSIO_M3x3: case D3DSIO_M3x2:
    case D3DSIO_EXPP: case D3DSIO_LOGP:
        return true;
    default:
        return false;
    }
}

bool is_ps_alu(DWORD op)
{
    switch (op) {
    case D3DSIO_MOV: case D3DSIO_ADD: case D3DSIO_SUB: case D3DSIO_MAD: case D3DSIO_MUL: case D3DSIO_DP3:
    case D3DSIO_DP4: case D3DSIO_LRP: case D3DSIO_CND: case D3DSIO_CMP:
        return true;
    default:
        return false;
    }
}

// ------------------------------------------------------------------------------------------------ text helpers

std::string str(size_t v) { return std::to_string(v); }

std::string fmt(const char *f, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    return buf;
}

float as_float(DWORD bits)
{
    float f;
    std::memcpy(&f, &bits, sizeof f);
    return f;
}

// An HLSL literal that reproduces the float exactly.
std::string fnum(DWORD bits)
{
    const float f = as_float(bits);
    if (!std::isfinite(f))
        return fmt("asfloat(0x%08Xu)", unsigned(bits));
    std::string s = fmt("%.9g", double(f));
    if (s.find_first_of(".e") == std::string::npos)
        s += ".0";
    return s;
}

// True when appending ".xyz" (or "[n]") to e applies to all of e: a postfix expression, optionally negated.
bool postfix(const std::string &e)
{
    size_t i = (!e.empty() && e[0] == '-') ? 1 : 0;
    if (i >= e.size())
        return false;
    while (i < e.size()) {
        const char ch = e[i];
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '.') {
            ++i;
            continue;
        }
        if (ch != '(' && ch != '[')
            return false; // a top-level operator or space
        int depth = 0;
        for (; i < e.size(); ++i) {
            if (e[i] == '(' || e[i] == '[')
                ++depth;
            else if ((e[i] == ')' || e[i] == ']') && --depth == 0)
                break;
        }
        if (i >= e.size())
            return false;
        ++i;
    }
    return true;
}

std::string paren(const std::string &e) { return postfix(e) ? e : "(" + e + ")"; }
std::string sel(const std::string &e, const char *swz) { return paren(e) + swz; }

std::string mask_str(unsigned m)
{
    if (m == 0xF)
        return "";
    std::string s = ".";
    for (unsigned k = 0; k < 4; ++k)
        if (m & (1u << k))
            s += kComp[k];
    return s;
}

// ------------------------------------------------------------------------------------------------ translator

struct Inst {
    size_t at = 0; // token offset of the instruction token
    DWORD tok = 0;
    DWORD op = 0;
    bool coissue = false;
    int n = 0;     // parameter tokens (destination first)
    DWORD p[8] = {};
};

struct Value {           // an instruction result before destination modifiers
    std::string e;       // HLSL expression
    bool scalar = false; // e is a float, replicated to every written component
};

struct Dst {
    std::string lhs;
    unsigned mask = 0xF;
    bool fog = false;    // oFog: scalar, takes .x
    bool ignore = false; // oPts
    bool addr = false;   // a0
};

enum : unsigned {
    H_RCP = 1u << 0,
    H_RSQ = 1u << 1,
    H_LOG = 1u << 2,
    H_EXPP = 1u << 3,
    H_LOGP = 1u << 4,
    H_LIT = 1u << 5,
    H_DST = 1u << 6,
    H_REFLECT = 1u << 7,
};

class Gen {
public:
    Gen(const DWORD *tokens, bool vs, uint32_t cube_mask) : t_(tokens), vs_(vs), cube_(cube_mask) {}
    Result run();

private:
    bool decode();
    bool prepass();
    bool inst(const Inst &in);
    bool alu(const Inst &in);
    bool matrix(const Inst &in, int rows, int dims, Value &v);
    bool ps_tex(const Inst &in);
    bool sample(const Inst &in, unsigned stage, const std::string &coord, std::string &out);

    bool dst(const Inst &in, DWORD tok, Dst &d);
    bool src_base(const Inst &in, DWORD tok, unsigned offset, std::string &out);
    bool src(const Inst &in, DWORD tok, std::string &out, unsigned offset = 0);
    bool src_scalar(const Inst &in, DWORD tok, unsigned pos, std::string &out);
    bool modify(const Inst &in, DWORD tok, const std::string &x, bool scalar, std::string &out);
    bool store(const Inst &in, const Dst &d, Value v, unsigned op_mask);
    void flush();

    void emit(const std::string &s) { body_ += "    " + s + "\n"; }
    void note_const(unsigned n) { if (int(n) > res_.max_const) res_.max_const = int(n); }
    unsigned ps_temps() const { return ver_ >= 0x0104 ? 6u : 2u; }
    std::string helpers() const;
    std::string consts_decl() const;
    std::string finish_vs() const;
    std::string finish_ps() const;

    bool fail(const Inst &in, const std::string &what);
    bool fail_at(size_t at, const std::string &what);
    std::string reg_text(DWORD tok) const;
    std::string src_text(DWORD tok) const;
    std::string disasm(const Inst &in) const;
    std::string version_text() const;

    const DWORD *t_;
    bool vs_;
    uint32_t cube_;
    DWORD version_ = 0;
    unsigned ver_ = 0;
    Result res_;
    std::vector<Inst> code_;
    std::map<unsigned, std::array<DWORD, 4>> defs_;
    bool rel_ = false;          // relative constant addressing anywhere
    bool local_consts_ = false; // relative addressing + def: constants are copied into a local array
    uint32_t temps_ = 0;        // r# referenced
    uint32_t tregs_ = 0;        // ps_1_0..1_3 t# referenced
    bool mtx_ = false;          // texm3x2/texm3x3 accumulator used
    unsigned pad_ = 0;          // texm*pad rows seen in the current sequence
    unsigned pad_rows_ = 0;     // 2 = texm3x2 sequence, 3 = texm3x3 sequence
    unsigned helpers_ = 0;
    bool defer_ = false;        // inside a co-issued pair: evaluate now, write after the pair
    unsigned tmp_ = 0;
    std::vector<std::string> pending_;
    std::string body_;
    std::string err_;
};

bool Gen::fail(const Inst &in, const std::string &what)
{
    if (err_.empty())
        err_ = what + " (token " + str(in.at) + ": " + disasm(in) + ")";
    return false;
}

bool Gen::fail_at(size_t at, const std::string &what)
{
    if (err_.empty())
        err_ = what + " (token " + str(at) + ")";
    return false;
}

std::string Gen::version_text() const
{
    return fmt("%s_%u_%u", vs_ ? "vs" : "ps", unsigned(D3DSHADER_VERSION_MAJOR(version_)),
               unsigned(D3DSHADER_VERSION_MINOR(version_)));
}

// ------------------------------------------------------------------------------------------------ disassembly (comments, errors)

std::string Gen::reg_text(DWORD tok) const
{
    const unsigned type = reg_type(tok), n = reg_num(tok);
    const std::string ns = str(n);
    if (vs_) {
        switch (type) {
        case D3DSPR_TEMP: return "r" + ns;
        case D3DSPR_INPUT: return "v" + ns;
        case D3DSPR_CONST: return relative(tok) ? (n ? "c[a0.x + " + ns + "]" : "c[a0.x]") : "c" + ns;
        case D3DSPR_ADDR: return "a" + ns;
        case D3DSPR_RASTOUT: return n == 0 ? "oPos" : n == 1 ? "oFog" : n == 2 ? "oPts" : "oRast" + ns;
        case D3DSPR_ATTROUT: return "oD" + ns;
        case D3DSPR_TEXCRDOUT: return "oT" + ns;
        default: break;
        }
    } else {
        switch (type) {
        case D3DSPR_TEMP: return "r" + ns;
        case D3DSPR_INPUT: return "v" + ns;
        case D3DSPR_CONST: return "c" + ns;
        case D3DSPR_TEXTURE: return "t" + ns;
        default: break;
        }
    }
    return "regtype" + str(type) + "[" + ns + "]";
}

std::string Gen::src_text(DWORD tok) const
{
    std::string pre, post;
    switch (src_mod(tok)) {
    case D3DSPSM_NONE: break;
    case D3DSPSM_NEG: pre = "-"; break;
    case D3DSPSM_BIAS: post = "_bias"; break;
    case D3DSPSM_BIASNEG: pre = "-"; post = "_bias"; break;
    case D3DSPSM_SIGN: post = "_bx2"; break;
    case D3DSPSM_SIGNNEG: pre = "-"; post = "_bx2"; break;
    case D3DSPSM_COMP: pre = "1-"; break;
    case D3DSPSM_X2: post = "_x2"; break;
    case D3DSPSM_X2NEG: pre = "-"; post = "_x2"; break;
    case D3DSPSM_DZ: post = "_dz"; break;
    case D3DSPSM_DW: post = "_dw"; break;
    case D3DSPSM_ABS: post = "_abs"; break;
    case D3DSPSM_ABSNEG: pre = "-"; post = "_abs"; break;
    default: post = fmt("_mod%u", unsigned(src_mod(tok) >> D3DSP_SRCMOD_SHIFT)); break;
    }
    std::string swz;
    const unsigned s = swizzle(tok);
    if (s != 0xE4) {
        swz = ".";
        if (s == 0x00 || s == 0x55 || s == 0xAA || s == 0xFF)
            swz += kComp[s & 3];
        else
            for (unsigned k = 0; k < 4; ++k)
                swz += kComp[swz_comp(tok, k)];
    }
    return pre + reg_text(tok) + post + swz;
}

std::string Gen::disasm(const Inst &in) const
{
    std::string s = in.coissue ? "+" : "";
    const char *name = op_name(in.op, !vs_ && ver_ >= 0x0104);
    s += name ? name : fmt("op%u", unsigned(in.op));
    if (in.op == D3DSIO_DEF) {
        s += " " + reg_text(in.p[0]);
        for (int k = 1; k < 5; ++k)
            s += fmt(", %g", double(as_float(in.p[k])));
        return s;
    }
    if (in.op == D3DSIO_DCL)
        return s + " " + reg_text(in.p[1]) + mask_str(write_mask(in.p[1]));
    if (in.n == 0)
        return s;
    const DWORD d = in.p[0];
    switch (dst_shift(d)) {
    case 0: break;
    case 1: s += "_x2"; break;
    case 2: s += "_x4"; break;
    case 3: s += "_x8"; break;
    case 15: s += "_d2"; break;
    case 14: s += "_d4"; break;
    case 13: s += "_d8"; break;
    default: s += fmt("_shift%u", dst_shift(d)); break;
    }
    if (d & D3DSPDM_SATURATE)
        s += "_sat";
    if (d & D3DSPDM_PARTIALPRECISION)
        s += "_pp";
    s += " " + reg_text(d) + mask_str(write_mask(d));
    for (int k = 1; k < in.n; ++k)
        s += ", " + src_text(in.p[k]);
    return s;
}

// ------------------------------------------------------------------------------------------------ decoding

bool Gen::decode()
{
    size_t i = 1;
    for (;;) {
        if (i >= kMaxTokens)
            return fail_at(i, "no end token");
        const DWORD tok = t_[i], op = opcode(tok);
        if (op == D3DSIO_END)
            return true;
        if (op == D3DSIO_COMMENT) {
            i += 1 + ((tok & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT);
            continue;
        }
        const int n = param_count(op, version_);
        if (n < 0)
            return fail_at(i, fmt("opcode %u (0x%04X) is not an SM1 instruction", unsigned(op), unsigned(op)));
        Inst in;
        in.at = i;
        in.tok = tok;
        in.op = op;
        in.coissue = (tok & D3DSI_COISSUE) != 0;
        in.n = n;
        for (int k = 0; k < n; ++k)
            in.p[k] = t_[i + 1 + size_t(k)];
        code_.push_back(in);
        i += 1 + size_t(n);
    }
}

bool Gen::prepass()
{
    for (const Inst &in : code_) {
        if (in.op == D3DSIO_DEF) {
            const unsigned n = reg_num(in.p[0]);
            if (reg_type(in.p[0]) != D3DSPR_CONST || n >= (vs_ ? 96u : 8u) || relative(in.p[0]))
                return fail(in, "def of a register outside the constant file");
            defs_[n] = {in.p[1], in.p[2], in.p[3], in.p[4]};
            continue;
        }
        if (in.op == D3DSIO_DCL)
            continue;
        for (int k = 1; k < in.n; ++k)
            if (vs_ && reg_type(in.p[k]) == D3DSPR_CONST && relative(in.p[k]))
                rel_ = true;
    }
    local_consts_ = rel_ && !defs_.empty();
    return true;
}

// ------------------------------------------------------------------------------------------------ operands

bool Gen::dst(const Inst &in, DWORD tok, Dst &d)
{
    const unsigned type = reg_type(tok), n = reg_num(tok);
    d.mask = write_mask(tok);
    if (relative(tok))
        return fail(in, "relative addressing on a destination");
    if (vs_) {
        switch (type) {
        case D3DSPR_TEMP:
            if (n < 12) {
                temps_ |= 1u << n;
                d.lhs = "r" + str(n);
                return true;
            }
            break;
        case D3DSPR_ADDR:
            if (n == 0) {
                d.addr = true;
                return true;
            }
            break;
        case D3DSPR_RASTOUT:
            if (n == D3DSRO_POSITION) {
                d.lhs = "o.pos";
                return true;
            }
            if (n == D3DSRO_FOG) {
                d.fog = true;
                return true;
            }
            if (n == D3DSRO_POINT_SIZE) {
                d.ignore = true;
                return true;
            }
            break;
        case D3DSPR_ATTROUT:
            if (n < 2) {
                d.lhs = "o.d" + str(n);
                return true;
            }
            break;
        case D3DSPR_TEXCRDOUT:
            if (n < 8) {
                d.lhs = "o.t[" + str(n) + "]";
                return true;
            }
            break;
        default:
            break;
        }
    } else {
        switch (type) {
        case D3DSPR_TEMP:
            if (n < ps_temps()) {
                temps_ |= 1u << n;
                d.lhs = "r" + str(n);
                return true;
            }
            break;
        case D3DSPR_TEXTURE:
            if (ver_ < 0x0104 && n < 4) {
                tregs_ |= 1u << n;
                d.lhs = "t" + str(n);
                return true;
            }
            break;
        default:
            break;
        }
    }
    return fail(in, "unsupported destination register " + reg_text(tok));
}

bool Gen::src_base(const Inst &in, DWORD tok, unsigned offset, std::string &out)
{
    const unsigned type = reg_type(tok), n = reg_num(tok) + offset;
    const bool rel = relative(tok);
    if (rel && !(vs_ && type == D3DSPR_CONST))
        return fail(in, "relative addressing on " + reg_text(tok));
    if (vs_) {
        switch (type) {
        case D3DSPR_TEMP:
            if (n < 12) {
                temps_ |= 1u << n;
                out = "r" + str(n);
                return true;
            }
            break;
        case D3DSPR_INPUT:
            if (n < 16) {
                res_.inputs |= 1u << n;
                out = "v.v" + str(n);
                return true;
            }
            break;
        case D3DSPR_CONST:
            if (rel) { // vs_1_1: the index register is always a0.x
                res_.uses_a0 = true;
                res_.max_const = 95;
                out = std::string(local_consts_ ? "cl" : "c") + "[a0" + (n ? " + " + str(n) : std::string()) + "]";
                return true;
            }
            if (n < 96) {
                const bool def = defs_.count(n) != 0;
                if (!def)
                    note_const(n);
                out = local_consts_ ? "cl[" + str(n) + "]" : def ? "cd" + str(n) : "c[" + str(n) + "]";
                return true;
            }
            break;
        default:
            break;
        }
    } else {
        switch (type) {
        case D3DSPR_TEMP:
            if (n < ps_temps()) {
                temps_ |= 1u << n;
                out = "r" + str(n);
                return true;
            }
            break;
        case D3DSPR_INPUT:
            if (n < 2) {
                out = "i.d" + str(n);
                return true;
            }
            break;
        case D3DSPR_CONST:
            if (n < 8) {
                if (defs_.count(n)) {
                    out = "cd" + str(n);
                } else {
                    note_const(n);
                    out = "pc[" + str(n) + "]";
                }
                return true;
            }
            break;
        case D3DSPR_TEXTURE:
            if (ver_ >= 0x0104) { // ps_1_4: t# are the texture coordinates
                if (n < 8) {
                    out = "i.t[" + str(n) + "]";
                    return true;
                }
            } else if (n < 4) {
                tregs_ |= 1u << n;
                out = "t" + str(n);
                return true;
            }
            break;
        default:
            break;
        }
    }
    return fail(in, "unsupported source register " + reg_text(tok));
}

bool Gen::modify(const Inst &in, DWORD tok, const std::string &x, bool scalar, std::string &out)
{
    switch (src_mod(tok)) {
    case D3DSPSM_NONE: out = x; return true;
    case D3DSPSM_NEG: out = "-" + x; return true;
    case D3DSPSM_BIAS: out = "(" + x + " - 0.5)"; return true;
    case D3DSPSM_BIASNEG: out = "(0.5 - " + x + ")"; return true;
    case D3DSPSM_SIGN: out = "(2 * " + x + " - 1)"; return true;
    case D3DSPSM_SIGNNEG: out = "(1 - 2 * " + x + ")"; return true;
    case D3DSPSM_COMP: out = "(1 - " + x + ")"; return true;
    case D3DSPSM_X2: out = "(2 * " + x + ")"; return true;
    case D3DSPSM_X2NEG: out = "(-2 * " + x + ")"; return true;
    case D3DSPSM_ABS: out = "abs(" + x + ")"; return true;
    case D3DSPSM_ABSNEG: out = "-abs(" + x + ")"; return true;
    case D3DSPSM_DZ:
    case D3DSPSM_DW: // ps_1_4 texld/texcrd: project .xy by the third/fourth component
        if (scalar)
            break;
        out = "float4(" + x + ".xy / " + x + (src_mod(tok) == D3DSPSM_DZ ? ".z" : ".w") + ", 1, 1)";
        return true;
    default:
        break;
    }
    return fail(in, "unsupported source modifier " + str(src_mod(tok) >> D3DSP_SRCMOD_SHIFT) + " on " + src_text(tok));
}

bool Gen::src(const Inst &in, DWORD tok, std::string &out, unsigned offset)
{
    std::string b;
    if (!src_base(in, tok, offset, b))
        return false;
    if (swizzle(tok) != 0xE4) {
        b += '.';
        for (unsigned k = 0; k < 4; ++k)
            b += kComp[swz_comp(tok, k)];
    }
    return modify(in, tok, b, false, out);
}

// One component of a source: the swizzle's selector at position pos (scalar instructions use pos 3 = .w in SM1).
bool Gen::src_scalar(const Inst &in, DWORD tok, unsigned pos, std::string &out)
{
    std::string b;
    if (!src_base(in, tok, 0, b))
        return false;
    b += '.';
    b += kComp[swz_comp(tok, pos)];
    return modify(in, tok, b, true, out);
}

bool Gen::store(const Inst &in, const Dst &d, Value v, unsigned op_mask)
{
    const DWORD tok = in.p[0];
    if ((tok & D3DSP_DSTMOD_MASK) & ~DWORD(D3DSPDM_SATURATE | D3DSPDM_PARTIALPRECISION | D3DSPDM_MSAMPCENTROID))
        return fail(in, "unsupported destination modifier");
    static const char *const kShift[16] = {nullptr, "2", "4", "8", nullptr, nullptr, nullptr, nullptr, nullptr,
                                           nullptr, nullptr, nullptr, nullptr, "0.125", "0.25", "0.5"};
    if (const unsigned sh = dst_shift(tok)) {
        if (!kShift[sh])
            return fail(in, "unsupported destination shift " + str(sh));
        v.e = paren(v.e) + " * " + kShift[sh];
    }
    if (tok & D3DSPDM_SATURATE)
        v.e = "saturate(" + v.e + ")";

    const unsigned m = d.mask & op_mask;
    if (d.ignore) {
        emit("// oPts is not used");
        return true;
    }
    if (m == 0) {
        emit("// no components written");
        return true;
    }
    if (d.fog) {
        if (!(m & 1))
            emit("// oFog: only .x is used");
        else
            emit("o.fog = " + (v.scalar ? v.e : sel(v.e, ".x")) + ";");
        return true;
    }
    if (defer_) { // co-issued pair: both halves read their sources before either writes
        const std::string t = "_co" + str(tmp_++);
        emit("float4 " + t + " = " + v.e + ";");
        v.e = t;
        v.scalar = false;
    }
    const std::string ms = mask_str(m);
    const std::string line = d.lhs + ms + " = " + (v.scalar || m == 0xF ? v.e : sel(v.e, ms.c_str())) + ";";
    if (defer_)
        pending_.push_back(line);
    else
        emit(line);
    return true;
}

void Gen::flush()
{
    for (const std::string &s : pending_)
        emit(s);
    pending_.clear();
}

// ------------------------------------------------------------------------------------------------ instructions

bool Gen::inst(const Inst &in)
{
    switch (in.op) {
    case D3DSIO_NOP:
    case D3DSIO_PHASE: // ps_1_4: registers simply carry over
    case D3DSIO_DEF:   // collected by prepass()
    case D3DSIO_DCL:   // D3D9 assembler declarations; the device's input layout does this job
        return true;
    default:
        break;
    }
    if (is_tex_op(in.op)) {
        if (vs_)
            return fail(in, "texture instruction in a vertex shader");
        return ps_tex(in);
    }
    if (vs_ ? !is_vs_alu(in.op) : !is_ps_alu(in.op))
        return fail(in, vs_ ? "not a vertex shader instruction" : "not a pixel shader instruction");
    return alu(in);
}

bool Gen::matrix(const Inst &in, int rows, int dims, Value &v)
{
    std::string a;
    if (!src(in, in.p[1], a))
        return false;
    if (dims == 3)
        a = sel(a, ".xyz");
    v.e = "float4(";
    for (int k = 0; k < 4; ++k) {
        if (k)
            v.e += ", ";
        if (k >= rows) {
            v.e += "0";
            continue;
        }
        std::string m;
        if (!src(in, in.p[2], m, unsigned(k)))
            return false;
        v.e += "dot(" + a + ", " + (dims == 3 ? sel(m, ".xyz") : m) + ")";
    }
    v.e += ")";
    return true;
}

bool Gen::alu(const Inst &in)
{
    Dst d;
    if (!dst(in, in.p[0], d))
        return false;
    if (d.addr) { // vs_1_1 mov a0.x, src: a0 = floor(src.x)
        if (in.op != D3DSIO_MOV)
            return fail(in, "only mov can write a0");
        std::string x;
        if (!src_scalar(in, in.p[1], 0, x))
            return false;
        res_.uses_a0 = true;
        emit("a0 = (int)floor(" + x + ");");
        return true;
    }

    std::string a, b, c;
    auto S = [&](int k, std::string &out) { return src(in, in.p[1 + k], out); };
    auto W = [&](std::string &out) { return src_scalar(in, in.p[1], 3, out); }; // SM1 scalar ops read .w
    Value v;
    unsigned om = 0xF;
    switch (in.op) {
    case D3DSIO_MOV:
        if (!S(0, a)) return false;
        v.e = a;
        break;
    case D3DSIO_ADD:
        if (!S(0, a) || !S(1, b)) return false;
        v.e = a + " + " + b;
        break;
    case D3DSIO_SUB:
        if (!S(0, a) || !S(1, b)) return false;
        v.e = a + " - " + b;
        break;
    case D3DSIO_MUL:
        if (!S(0, a) || !S(1, b)) return false;
        v.e = a + " * " + b;
        break;
    case D3DSIO_MAD:
        if (!S(0, a) || !S(1, b) || !S(2, c)) return false;
        v.e = a + " * " + b + " + " + c;
        break;
    case D3DSIO_LRP: // src0 * src1 + (1 - src0) * src2
        if (!S(0, a) || !S(1, b) || !S(2, c)) return false;
        v.e = "lerp(" + c + ", " + b + ", " + a + ")";
        break;
    case D3DSIO_DP3:
        if (!S(0, a) || !S(1, b)) return false;
        v = {"dot(" + sel(a, ".xyz") + ", " + sel(b, ".xyz") + ")", true};
        break;
    case D3DSIO_DP4:
        if (!S(0, a) || !S(1, b)) return false;
        v = {"dot(" + a + ", " + b + ")", true};
        break;
    case D3DSIO_MIN:
    case D3DSIO_MAX:
        if (!S(0, a) || !S(1, b)) return false;
        v.e = std::string(in.op == D3DSIO_MIN ? "min(" : "max(") + a + ", " + b + ")";
        break;
    case D3DSIO_SLT:
    case D3DSIO_SGE:
        if (!S(0, a) || !S(1, b)) return false;
        v.e = "float4(" + a + (in.op == D3DSIO_SLT ? " < " : " >= ") + b + ")";
        break;
    case D3DSIO_RCP:
        if (!W(a)) return false;
        v = {"sm1_rcp(" + a + ")", true};
        helpers_ |= H_RCP;
        break;
    case D3DSIO_RSQ:
        if (!W(a)) return false;
        v = {"sm1_rsq(" + a + ")", true};
        helpers_ |= H_RSQ;
        break;
    case D3DSIO_EXP:
        if (!W(a)) return false;
        v = {"exp2(" + a + ")", true};
        break;
    case D3DSIO_LOG:
        if (!W(a)) return false;
        v = {"sm1_log(" + a + ")", true};
        helpers_ |= H_LOG;
        break;
    case D3DSIO_EXPP:
        if (!W(a)) return false;
        v.e = "sm1_expp(" + a + ")";
        helpers_ |= H_EXPP;
        break;
    case D3DSIO_LOGP:
        if (!W(a)) return false;
        v.e = "sm1_logp(" + a + ")";
        helpers_ |= H_LOGP;
        break;
    case D3DSIO_LIT:
        if (!S(0, a)) return false;
        v.e = "sm1_lit(" + a + ")";
        helpers_ |= H_LIT;
        break;
    case D3DSIO_DST:
        if (!S(0, a) || !S(1, b)) return false;
        v.e = "sm1_dst(" + a + ", " + b + ")";
        helpers_ |= H_DST;
        break;
    case D3DSIO_FRC:
        if (!S(0, a)) return false;
        v.e = "frac(" + a + ")";
        break;
    case D3DSIO_M4x4: if (!matrix(in, 4, 4, v)) return false; break;
    case D3DSIO_M4x3: if (!matrix(in, 3, 4, v)) return false; om = 0x7; break;
    case D3DSIO_M3x4: if (!matrix(in, 4, 3, v)) return false; break;
    case D3DSIO_M3x3: if (!matrix(in, 3, 3, v)) return false; om = 0x7; break;
    case D3DSIO_M3x2: if (!matrix(in, 2, 3, v)) return false; om = 0x3; break;
    case D3DSIO_CND:
        if (ver_ < 0x0104) { // ps_1_1..1_3: the condition is always r0.a
            if (!src_scalar(in, in.p[1], 3, a)) return false;
        } else if (!S(0, a)) {
            return false;
        }
        if (!S(1, b) || !S(2, c)) return false;
        v.e = "(" + a + " > 0.5) ? " + b + " : " + c;
        break;
    case D3DSIO_CMP:
        if (!S(0, a) || !S(1, b) || !S(2, c)) return false;
        v.e = "(" + a + " >= 0) ? " + b + " : " + c;
        break;
    default:
        return fail(in, "unsupported instruction");
    }
    return store(in, d, v, om);
}

bool Gen::sample(const Inst &in, unsigned stage, const std::string &coord, std::string &out)
{
    if (stage >= 4)
        return fail(in, "texture stage " + str(stage) + " (the shared contract binds stages 0..3)");
    res_.textures |= 1u << stage;
    const std::string s = str(stage);
    if (cube_ & (1u << stage))
        out = "texcube" + s + ".Sample(samp" + s + ", " + sel(coord, ".xyz") + ")";
    else
        out = "tex2d" + s + ".Sample(samp" + s + ", " + sel(coord, ".xy") + ")";
    return true;
}

bool Gen::ps_tex(const Inst &in)
{
    const DWORD d0 = in.p[0];
    const unsigned n = reg_num(d0);
    const std::string ns = str(n);
    Dst d;
    std::string s, e;

    switch (in.op) {
    case D3DSIO_TEXBEM:
    case D3DSIO_TEXBEML:
    case D3DSIO_BEM:
        return fail(in, "needs the bump-environment matrix (D3DTSS_BUMPENVMAT*/BUMPENVLSCALE/LOFFSET), which the "
                        "shared contract has no constants for");
    case D3DSIO_TEXDEPTH:
    case D3DSIO_TEXM3x2DEPTH:
        return fail(in, "writes depth; ps_body has no depth output in the shared contract");
    default:
        break;
    }

    if (ver_ >= 0x0104) {
        switch (in.op) {
        case D3DSIO_TEXCOORD: // texcrd rN, src
            if (!dst(in, d0, d) || !src(in, in.p[1], s))
                return false;
            return store(in, d, {"float4(" + sel(s, ".xyz") + ", 1)", false}, 0xF);
        case D3DSIO_TEX: // texld rN, src: stage N
            if (!dst(in, d0, d) || !src(in, in.p[1], s) || !sample(in, n, s, e))
                return false;
            return store(in, d, {e, false}, 0xF);
        case D3DSIO_TEXKILL: // rN (value) or tN (texture coordinates)
            if (!src_base(in, d0, 0, s))
                return false;
            emit("clip(" + sel(s, ".xyz") + ");");
            return true;
        default:
            return fail(in, "not a ps_1_4 instruction");
        }
    }

    // ps_1_0..1_3: the destination is the texture register of the stage the instruction works on
    if (reg_type(d0) != D3DSPR_TEXTURE || n >= 4)
        return fail(in, "texture instruction without a t0..t3 destination");
    const std::string tc = "i.t[" + ns + "]";
    switch (in.op) {
    case D3DSIO_TEXCOORD:
        if (!dst(in, d0, d))
            return false;
        return store(in, d, {"saturate(float4(" + tc + ".xyz, 1))", false}, 0xF);
    case D3DSIO_TEX:
        if (!dst(in, d0, d) || !sample(in, n, tc, e))
            return false;
        return store(in, d, {e, false}, 0xF);
    case D3DSIO_TEXKILL: // ps_1_1..1_3 test the stage's texture coordinates
        emit("clip(" + tc + ".xyz);");
        return true;
    default:
        break;
    }

    if (!dst(in, d0, d) || !src(in, in.p[1], s))
        return false;
    const std::string row = "dot(" + tc + ".xyz, " + sel(s, ".xyz") + ")";
    switch (in.op) {
    case D3DSIO_TEXREG2AR:
        if (!sample(in, n, "float3(" + sel(s, ".w") + ", " + sel(s, ".x") + ", 0)", e))
            return false;
        break;
    case D3DSIO_TEXREG2GB:
        if (!sample(in, n, "float3(" + sel(s, ".y") + ", " + sel(s, ".z") + ", 0)", e))
            return false;
        break;
    case D3DSIO_TEXREG2RGB:
        if (!sample(in, n, sel(s, ".xyz"), e))
            return false;
        break;
    case D3DSIO_TEXDP3TEX:
        if (!sample(in, n, "float3(" + row + ", 0, 0)", e))
            return false;
        break;
    case D3DSIO_TEXDP3:
        return store(in, d, {row, true}, 0xF);
    case D3DSIO_TEXM3x2PAD:
        if (pad_ != 0)
            return fail(in, "texm3x2pad out of sequence");
        mtx_ = true;
        pad_ = 1;
        pad_rows_ = 2;
        emit("mtx.x = " + row + ";");
        return true;
    case D3DSIO_TEXM3x2TEX:
        if (pad_ != 1 || pad_rows_ != 2)
            return fail(in, "texm3x2tex without a texm3x2pad before it");
        pad_ = 0;
        emit("mtx.y = " + row + ";");
        if (!sample(in, n, "float3(mtx.xy, 0)", e))
            return false;
        break;
    case D3DSIO_TEXM3x3PAD:
        if (pad_ > 1 || (pad_ == 1 && pad_rows_ != 3))
            return fail(in, "texm3x3pad out of sequence");
        mtx_ = true;
        pad_rows_ = 3;
        emit(std::string("mtx.") + kComp[pad_] + " = " + row + ";");
        ++pad_;
        return true;
    case D3DSIO_TEXM3x3TEX:
    case D3DSIO_TEXM3x3SPEC:
    case D3DSIO_TEXM3x3VSPEC:
    case D3DSIO_TEXM3x3:
        if (pad_ != 2 || pad_rows_ != 3)
            return fail(in, "needs two texm3x3pad before it");
        pad_ = 0;
        emit("mtx.z = " + row + ";");
        if (in.op == D3DSIO_TEXM3x3)
            return store(in, d, {"float4(mtx, 1)", false}, 0xF);
        if (in.op == D3DSIO_TEXM3x3TEX) {
            if (!sample(in, n, "mtx", e))
                return false;
        } else {
            std::string eye;
            if (in.op == D3DSIO_TEXM3x3SPEC) {
                if (!src(in, in.p[2], eye))
                    return false;
                eye = sel(eye, ".xyz");
            } else {
                if (n < 2)
                    return fail(in, "texm3x3vspec below stage 2");
                eye = "float3(i.t[" + str(n - 2) + "].w, i.t[" + str(n - 1) + "].w, " + tc + ".w)";
            }
            helpers_ |= H_REFLECT;
            if (!sample(in, n, "sm1_reflect(mtx, " + eye + ")", e))
                return false;
        }
        break;
    default:
        return fail(in, "unsupported texture instruction");
    }
    return store(in, d, {e, false}, 0xF);
}

// ------------------------------------------------------------------------------------------------ output

std::string Gen::helpers() const
{
    std::string h;
    if (helpers_ & H_RCP)
        h += "float sm1_rcp(float x) { return x == 0 ? asfloat(0x7f800000u) : 1 / x; }\n";
    if (helpers_ & H_RSQ)
        h += "float sm1_rsq(float x) { x = abs(x); return x == 0 ? asfloat(0x7f800000u) : 1 / sqrt(x); }\n";
    if (helpers_ & H_LOG)
        h += "float sm1_log(float x) { x = abs(x); return x == 0 ? asfloat(0xff800000u) : log2(x); }\n";
    if (helpers_ & H_EXPP)
        h += "float4 sm1_expp(float x) { float f = floor(x); return float4(exp2(f), x - f, exp2(x), 1); }\n";
    if (helpers_ & H_LOGP)
        h += "float4 sm1_logp(float x)\n"
             "{\n"
             "    x = abs(x);\n"
             "    uint b = asuint(x);\n"
             "    float4 r = float4((float)((int)(b >> 23) - 127), asfloat((b & 0x007fffffu) | 0x3f800000u), log2(x), 1);\n"
             "    return x == 0 ? float4(asfloat(0xff800000u), 1, asfloat(0xff800000u), 1) : r;\n"
             "}\n";
    if (helpers_ & H_LIT)
        h += "float4 sm1_lit(float4 s)\n"
             "{\n"
             "    float p = clamp(s.w, -127.9961, 127.9961);\n"
             "    float4 d = float4(1, 0, 0, 1);\n"
             "    if (s.x > 0)\n"
             "    {\n"
             "        d.y = s.x;\n"
             "        if (s.y > 0)\n"
             "            d.z = exp2(p * log2(s.y));\n"
             "    }\n"
             "    return d;\n"
             "}\n";
    if (helpers_ & H_DST)
        h += "float4 sm1_dst(float4 a, float4 b) { return float4(1, a.y * b.y, a.z, b.w); }\n";
    if (helpers_ & H_REFLECT)
        h += "float3 sm1_reflect(float3 n, float3 e) { return 2 * dot(n, e) / dot(n, n) * n - e; }\n";
    if (!h.empty())
        h += "\n";
    return h;
}

std::string Gen::consts_decl() const
{
    std::string h;
    if (local_consts_) {
        h += "    float4 cl[96];\n";
        h += "    for (int k = 0; k < 96; ++k)\n        cl[k] = c[k];\n";
    }
    for (const auto &kv : defs_) {
        const std::string val = "float4(" + fnum(kv.second[0]) + ", " + fnum(kv.second[1]) + ", " +
                                fnum(kv.second[2]) + ", " + fnum(kv.second[3]) + ")";
        if (local_consts_)
            h += "    cl[" + str(kv.first) + "] = " + val + ";\n";
        else
            h += "    const float4 cd" + str(kv.first) + " = " + val + ";\n";
    }
    return h;
}

std::string Gen::finish_vs() const
{
    std::string h = "// " + version_text() + ", translated by xi12::sm1\n";
    h += helpers();
    h += "struct VSIn\n{\n";
    if (!res_.inputs)
        h += "    uint vertex_id : SV_VertexID; // the shader reads no input register\n";
    for (unsigned n = 0; n < 16; ++n)
        if (res_.inputs & (1u << n))
            h += "    float4 v" + str(n) + " : V" + str(n) + ";\n";
    h += "};\n\n";
    h += "VSOut vs_body(VSIn v)\n{\n";
    h += "    VSOut o;\n";
    h += "    o.pos = float4(0, 0, 0, 0);\n";
    h += "    o.d0 = float4(1, 1, 1, 1);\n";
    h += "    o.d1 = float4(0, 0, 0, 0);\n";
    for (unsigned k = 0; k < 8; ++k)
        h += "    o.t[" + str(k) + "] = float4(0, 0, 0, 1);\n";
    h += "    o.fog = 1;\n";
    for (unsigned n = 0; n < 12; ++n)
        if (temps_ & (1u << n))
            h += "    float4 r" + str(n) + " = 0;\n";
    if (res_.uses_a0)
        h += "    int a0 = 0;\n";
    h += consts_decl();
    h += body_;
    h += "    // D3D8 clamps the color and fog outputs to [0, 1] before interpolation\n";
    h += "    o.d0 = saturate(o.d0);\n";
    h += "    o.d1 = saturate(o.d1);\n";
    h += "    o.fog = saturate(o.fog);\n";
    h += "    return o;\n}\n";
    return h;
}

std::string Gen::finish_ps() const
{
    std::string h = "// " + version_text() + ", translated by xi12::sm1\n";
    h += helpers();
    h += "float4 ps_body(VSOut i)\n{\n";
    for (unsigned n = 0; n < 6; ++n)
        if (n == 0 || (temps_ & (1u << n)))
            h += "    float4 r" + str(n) + " = 0;\n";
    for (unsigned n = 0; n < 4; ++n)
        if (tregs_ & (1u << n))
            h += "    float4 t" + str(n) + " = 0;\n";
    if (mtx_)
        h += "    float3 mtx = 0;\n";
    h += consts_decl();
    h += body_;
    h += "    return r0;\n}\n";
    return h;
}

Result Gen::run()
{
    if (!t_) {
        res_.error = "null token pointer";
        return res_;
    }
    version_ = t_[0];
    res_.version = version_;
    ver_ = ver_of(version_);
    if (vs_ ? (!is_vs_version(version_) || ver_ < 0x0100 || ver_ > 0x0101)
            : (!is_ps_version(version_) || ver_ < 0x0100 || ver_ > 0x0104)) {
        res_.error = fmt("unsupported version token 0x%08X (expected %s)", unsigned(version_),
                         vs_ ? "vs_1_0/vs_1_1" : "ps_1_0..ps_1_4");
        return res_;
    }
    if (!decode() || !prepass()) {
        res_.error = err_;
        return res_;
    }
    for (size_t i = 0; i < code_.size(); ++i) {
        const Inst &in = code_[i];
        const bool next_co = i + 1 < code_.size() && code_[i + 1].coissue;
        defer_ = !vs_ && (in.coissue || next_co);
        if (in.op != D3DSIO_DCL)
            emit("// " + disasm(in));
        if (!inst(in)) {
            res_.error = err_;
            return res_;
        }
        if (!next_co)
            flush();
    }
    if (pad_ != 0) {
        res_.error = "texm3x2pad/texm3x3pad sequence not completed";
        return res_;
    }
    res_.hlsl = vs_ ? finish_vs() : finish_ps();
    res_.ok = true;
    return res_;
}

Result guarded(const DWORD *tokens, bool vs, uint32_t cube_mask)
{
    try {
        Gen g(tokens, vs, cube_mask);
        return g.run();
    } catch (...) {
        Result r;
        r.error = "internal error while translating (out of memory?)";
        return r;
    }
}

} // namespace

Result translate_vs(const DWORD *tokens) { return guarded(tokens, true, 0); }

Result translate_ps(const DWORD *tokens, uint32_t cube_mask) { return guarded(tokens, false, cube_mask); }

size_t token_length(const DWORD *tokens)
{
    if (!tokens || (!is_vs_version(tokens[0]) && !is_ps_version(tokens[0])))
        return 0;
    size_t i = 1;
    while (i < kMaxTokens) {
        if (opcode(tokens[i]) == D3DSIO_END)
            return i + 1;
        i += inst_size(tokens + i, tokens[0]);
    }
    return 0;
}

} // namespace xi12::sm1
