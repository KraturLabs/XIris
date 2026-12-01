#pragma once
#include <cstddef>
#include <cstdint>

namespace xi12::scene {
// Versioned local IPC. All offsets/counts are bytes or fixed-width elements.
// IDs are session-local, monotonically assigned; no game/COM pointers cross
// IPC.
constexpr uint32_t protocol_version = 8;
constexpr uint32_t transport_bytes = 8 * 1024 * 1024;
constexpr uint32_t mapping_header_bytes = 4096;
enum class Kind : uint32_t {
    Padding,
    Model,
    DeleteModel,
    Mesh,
    DeleteMesh,
    Pose,
    Selection,
    Reference,
    Frame,
    End,
    View,
    Texture,
    DeleteTexture,
    Material,
    Draw,
    Actor,
    DeleteActor,
    ModelParts,
    Appearance,
    DeleteInstance,
    Rig,
    Clip,
    DeleteClip,
    Animation,
    PreparedPart,
    PreparedAppearance
};
enum class Fault : uint32_t { None, Full, PacketSize, Protocol, GameData, Worker, QueueFull, WrongThread };
struct alignas(64) Counter {
    volatile long value;
    char padding[60];
};
struct Control {
    Counter written, consumed, fault, producer_done;
    uint32_t version, capacity, session_pid, reserved;
};
static_assert(sizeof(long) == 4 && sizeof(Counter) == 64);
#pragma pack(push, 4)
struct Packet {
    Kind kind;
    uint32_t bytes;
    uint64_t id;
};
struct Model {
    uint32_t bones, reserved;
    uint64_t actor;
};
// Current actor state and owned, observed model generations. Bit 0 of flags is
// the original mixed camera/query result; other hide flags remain
// authoritative.
struct Actor {
    uint32_t flags, models;
    float position[3], opacity;
}; // then uint64_t model[models]
struct ModelParts {
    uint32_t count, reserved;
}; // then uint64_t instance[count], current enabled parts of this model
// Appearance (empty payload, id=actor) starts its observed draw list this
// frame. Absence of Appearance retains the previous list; lifetime comes from
// Actor. Following arrays: uint16 bone words[2*(one+two)], remap[remaps],
// duplicate[duplicates], float source[one*6+two*14] (plus mirror source if
// present), normalized commands.
struct Mesh {
    uint32_t one, two, duplicates, mirrored, remaps, commands_bytes;
};
struct Pose {
    uint64_t revision;
    uint32_t frame, bones;
}; // then float4x4[bones]
struct Rig {
    uint32_t bones, reserved;
}; // id=model; then immutable 30-byte bind records[bones]
struct Clip {
    uint32_t bytes, reserved;
}; // then owned motion resource bytes; no source addresses
struct Motion {
    uint64_t clip;
    uint32_t layer, reserved;
    float time, weight, amount, next;
};
struct Animation {
    uint32_t frame, bones, nodes, reserved;
    float position[3], direction[3], scale[3]; // scale in x,y,z order
}; // id=model; then bone mask bytes[bones], Motion[nodes]
struct Selection {
    uint64_t mesh, pose_revision, deformation;
    uint32_t frame, reuse;
    float world[16];
    uint64_t instance;
};
struct Reference {
    uint64_t mesh, pose_revision, deformation;
    uint32_t frame, vertices, mirrored, reserved;
    uint64_t instance;
};
// Reference arrays: primary position float3[n], normal float3[n], optional
// mirror arrays.
struct Frame {
    uint32_t frame, reserved;
    uint64_t published_qpc;
};
struct View {
    uint32_t frame, reserved;
    float view[16], projection[16];
};
struct Texture {
    uint32_t width, height, levels, faces, format, bytes;
}; // tightly packed mip data, face-major; original D3D format, never a COM
   // pointer
enum RenderField : uint32_t {
    ZEnable,
    ZWrite,
    ZFunc,
    Cull,
    BlendEnable,
    SrcBlend,
    DstBlend,
    BlendOp,
    AlphaTest,
    AlphaFunc,
    AlphaRef,
    ColorWrite,
    ZBias,
    Lighting,
    Normalize,
    Specular,
    LocalViewer,
    Ambient,
    TFactor,
    FogEnable,
    FogColor,
    FogTable,
    FogVertex,
    FogStart,
    FogEnd,
    FogDensity,
    RangeFog,
    RenderCount
};
constexpr uint32_t render_states[RenderCount] = {7,  14, 23,  22, 27,  19,  20, 171, 15,
                                                 25, 24, 168, 47, 137, 143, 29, 142, 139,
                                                 60, 28, 34,  35, 140, 36,  37, 38,  48};
enum StageField : uint32_t {
    ColorOp,
    ColorArg1,
    ColorArg2,
    AlphaOp,
    AlphaArg1,
    AlphaArg2,
    TexCoord,
    TexTransform,
    AddressU,
    AddressV,
    AddressW,
    MagFilter,
    MinFilter,
    MipFilter,
    LodBias,
    MaxMip,
    MaxAnisotropy,
    BorderColor,
    StageCount
};
constexpr uint32_t stage_states[StageCount] = {1,  2,  3,  4,  5,  6,  11, 24, 13,
                                               14, 25, 16, 17, 18, 19, 20, 21, 15};
struct Stage {
    uint32_t state[StageCount];
    float matrix[16];
};
struct Light {
    uint32_t type;
    float diffuse[4], specular[4], ambient[4], position[3], direction[3];
    float range, falloff, attenuation0, attenuation1, attenuation2, theta, phi;
};
struct Material {
    uint32_t state[RenderCount];
    float surface[17]; // D3DMATERIAL8: diffuse, ambient, specular, emissive, power
    uint32_t light_count;
    Light lights[8];
    Stage stages[2];
};
struct Draw {
    uint64_t mesh, textures[2];
    uint32_t first, count, topology, mirror;
};
struct RecipeDraw {
    Draw draw;
    uint32_t authored[11]; // Original 44-byte V2 material recipe; no pointers.
};
struct PreparedPart {
    uint64_t instance, mesh;
    uint32_t count, frame;
}; // id=model; then RecipeDraw[count], independently discovered before drawing
struct PreparedAppearance {
    uint64_t instance, mesh;
    uint32_t count, frame, prior_draws, ambient;
    Material base;
}; // id=model; then RecipeDraw[count] in authored order
#pragma pack(pop)
static_assert(sizeof(Packet) == 16 && sizeof(Model) == 16 && sizeof(Mesh) == 24);
static_assert(sizeof(Actor) == 24 && sizeof(ModelParts) == 8);
static_assert(sizeof(Animation) == 52 && sizeof(Motion) == 32 && sizeof(Rig) == 8);
static_assert(sizeof(Pose) == 16 && sizeof(Selection) == 104 && sizeof(Reference) == 48);
static_assert(offsetof(Selection, world) == 32);
static_assert(sizeof(Frame) == 16 && sizeof(View) == 136);
static_assert(sizeof(Texture) == 24 && sizeof(Draw) == 40 && sizeof(Light) == 104);
inline uint32_t aligned(uint32_t n) { return (n + 15u) & ~15u; }
} // namespace xi12::scene
