// A camera of a test's own -- and the Lumberjack match's intro camera: the view the game makes for the frame (func_80001580's
// call of func_80001E08, the view x projection: gen/patches.py) made from an eye and a point looked at instead, when one is on.
// (wwe13crowd step 10 S5: moved here from announce.c, whose announcers -- JR and King -- are the exe's now:
//  exe src/main/native/native_announce.cpp. This camera was never theirs.)
#include "arcade.h"
#include "gamefn.h"

float qa_cam[7];
#ifdef ARCADE_TEST
// (cam: on, eye x y z, at x y z): the view made by it (guLookAtF's way)
static float sqrt_f(float v) { if (v <= 0) return 0; float x = v > 1 ? v : 1; for (int i = 0; i < 20; i++) x = 0.5f * (x + v / x); return x; }
static void look_view(const float* cam, float* view) {
    float ex = cam[1], ey = cam[2], ez = cam[3];
    float lx = cam[4] - ex, ly = cam[5] - ey, lz = cam[6] - ez, n = sqrt_f(lx * lx + ly * ly + lz * lz);
    if (n < 1e-3f) return;
    lx /= n; ly /= n; lz /= n;
    float rx = ly * 0 - lz * 1, ry = lz * 0 - lx * 0, rz = lx * 1 - ly * 0;           // look x up(0,1,0)
    n = sqrt_f(rx * rx + ry * ry + rz * rz);
    if (n < 1e-3f) return;
    rx /= n; ry /= n; rz /= n;
    float ux = ry * lz - rz * ly, uy = rz * lx - rx * lz, uz = rx * ly - ry * lx;
    float v[16] = { rx, ux, -lx, 0,  ry, uy, -ly, 0,  rz, uz, -lz, 0,
                    -(rx * ex + ry * ey + rz * ez), -(ux * ex + uy * ey + uz * ez), lx * ex + ly * ey + lz * ez, 1 };
    for (int i = 0; i < 16; i++) view[i] = v[i];
}
extern float lumberjack_cam[7];
void qa_camera_mul(float* view, float* proj, float* out) {
    if (qa_cam[0] != 0.0f) look_view(qa_cam, view);
    else if (lumberjack_cam[0] != 0.0f) look_view(lumberjack_cam, view);
    func_80001E08((u32)view, (u32)proj, (u32)out);
}
#endif
