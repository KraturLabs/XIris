// The shadow maps' axes (src/rtworker/look_map_axes.hpp), offline: on the game's path for the sun and moon, at XIris's
// tilts, the maps' columns stay put as the light moves; the axes are square to each other and to the light. And the
// camera's place and the way it looks, for a right-handed view (FFXI's) and a left-handed one.
#include "look_map_axes.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
using namespace xi12::look;
unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
// Toward the light at `along` degrees on the path (0 and 180 at the horizon), the path turned `tilt` degrees south:
// look_helper.inl's look_shape_sun shapes the way the light shines as (cos, sin cos tilt, sin sin tilt).
void toward_at(float along, float tilt, float out[3]) {
    const float a = along / 57.2957795f, t = tilt / 57.2957795f;
    out[0] = -std::cos(a);
    out[1] = -std::sin(a) * std::cos(t);
    out[2] = -std::sin(a) * std::sin(t);
}
} // namespace

int main() {
    for (float tilt : {0.f, 15.f, -30.f, 45.f}) {
        float first[3], up[3], toward[3];
        toward_at(20.f, tilt, toward);
        map_axes(toward, first, up);
        for (float along = 20.f; along <= 160.f; along += 0.5f) {
            float across[3];
            toward_at(along, tilt, toward);
            map_axes(toward, across, up);
            CHECK(dot(across, first) > 0.99999f);   // the columns stay where they are (the old guide: 0.26 apart at noon, 15 degrees)
            CHECK(std::fabs(dot(across, across) - 1) < 1e-5f && std::fabs(dot(up, up) - 1) < 1e-5f);
            CHECK(std::fabs(dot(across, toward)) < 1e-5f && std::fabs(dot(up, toward)) < 1e-5f && std::fabs(dot(across, up)) < 1e-5f);
        }
    }
    // Straight overhead (a light off the game's path) and at the horizon: still whole axes, square to the light.
    const float overhead[3] = {0, 1, 0}, horizon[3] = {1, 0, 0};
    for (const float *toward : {overhead, horizon}) {
        float across[3], up[3];
        map_axes(toward, across, up);
        CHECK(std::fabs(dot(across, across) - 1) < 1e-5f && std::fabs(dot(across, toward)) < 1e-5f && std::fabs(dot(up, toward)) < 1e-5f);
    }
    // The camera: a view looking from `eye` at `at`, built as D3DX's LookAtRH (FFXI's, with P._34 = -1) and LookAtLH
    // (P._34 = 1). Either way the maps go toward what it looks at (taking the view's +z put them behind FFXI's camera).
    const float eye[3] = {1, 2, 3}, at[3] = {4, 2, 7}, world_up[3] = {0, -1, 0};
    for (float hand : {-1.f, 1.f}) {
        float z[3] = {hand * (at[0] - eye[0]), hand * (at[1] - eye[1]), hand * (at[2] - eye[2])}, x[3], y[3];
        const float zl = std::sqrt(dot(z, z));
        for (float &c : z) c /= zl;
        x[0] = world_up[1] * z[2] - world_up[2] * z[1], x[1] = world_up[2] * z[0] - world_up[0] * z[2], x[2] = world_up[0] * z[1] - world_up[1] * z[0];
        const float xl = std::sqrt(dot(x, x));
        for (float &c : x) c /= xl;
        y[0] = z[1] * x[2] - z[2] * x[1], y[1] = z[2] * x[0] - z[0] * x[2], y[2] = z[0] * x[1] - z[1] * x[0];
        const float view[16] = {x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0,
                                -dot(x, eye), -dot(y, eye), -dot(z, eye), 1};
        float projection[16] = {};
        projection[11] = hand;
        float place[3], ahead[3];
        map_camera(view, projection, place, ahead);
        const float to[3] = {(at[0] - eye[0]) / 5, (at[1] - eye[1]) / 5, (at[2] - eye[2]) / 5};   // (3, 0, 4) over its length
        CHECK(std::fabs(place[0] - eye[0]) < 1e-4f && std::fabs(place[1] - eye[1]) < 1e-4f && std::fabs(place[2] - eye[2]) < 1e-4f);
        CHECK(dot(ahead, to) > 0.9999f);
    }
    std::printf("map axes: %u checks passed\n", checks);
    return 0;
}
