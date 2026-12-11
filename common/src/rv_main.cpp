/* Revenant Arisen: entry points (world viewer, until the game proper is in).
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_base.h"
#include "rv_data.h"
#include "rv_input.h"
#include "rv_world.h"
#include "rv_sky.h"

Input g_in;

void Input::end_frame()
{
    for (int i = 0; i < KEY_COUNT; ++i) pressed[i] = false;
    for (int i = 0; i < 3; ++i) { bpress[i] = brelease[i] = false; }
    wheel = 0;
    dmx = dmy = 0;
    nchars = 0;
}

static Sky S;
static MB dynb;
static float cam_yaw = 0.6f, cam_pitch = 0.35f, cam_dist = 60.0f, t_acc;
static int cur_place = -1;
static V3 focus;
static int focus_area;

static void go_place(int i)
{
    World &W = g_world_data;
    if (W.nplace == 0) return;
    cur_place = (i + W.nplace) % W.nplace;
    const Place &p = W.place[cur_place];
    focus = p.pos;
    focus_area = AREA_ISLAND;
    cam_dist = rv_max(25.0f, p.r * 3.0f);
    cam_yaw = -p.yaw + RV_PI * 0.5f + 0.5f;
    rv_log("place %d: %s at %d %d %d r %d", cur_place, p.type, (int)p.pos.x, (int)p.pos.y, (int)p.pos.z, (int)p.r);
}

extern "C" void rv_boot(void)
{
    g_perm.init(24u << 20, "perm");
    g_world.init(96u << 20, "world");
    g_frame.init(16u << 20, "frame");
    db_init();
}

extern "C" void rv_data_file(const char *name, const char *text, int len) { db_add(name, text, len); }

extern "C" void rv_start(int w, int h)
{
    (void)w; (void)h;
    db_done();
    static const char *const types[] = {
        "docks", "village", "inn", "cottage", "cottage", "church", "cemetery", "crypt", "mausoleum",
        "mansion", "garden", "lighthouse", "stone_circle", "witch_hut", "pond", "fisher_hut", "cave",
        "shipwreck", "castle", "well", "fairy_circle", "windmill", "boathouse"
    };
    Quality q;
    q.detail = 2;
    q.flora = 1.0f;
    q.view = 260.0f;
    q.terrain_step = 1;
    Rng names;
    names.seed(7, "names");
    g_world_data.generate(12345u, 260.0f, 55.0f, types, RV_COUNT(types), "oak birch hawthorn yew gorse heather fern",
                          q, names);
    dynb.init(&g_perm, 20000, 60000);
    S.hour = 15.5f;
    S.weather = WX_CLEAR;
    S.fog_scale = 1.0f;
    S.moon_phase = 3;
    go_place(0);
}

extern "C" void rv_frame(float dt, int w, int h)
{
    World &W = g_world_data;
    t_acc += dt;
    if (g_in.btn[MB_RIGHT] || g_in.btn[MB_LEFT]) { cam_yaw += g_in.dmx * 0.005f; cam_pitch += g_in.dmy * 0.005f; }
    if (g_in.down[KEY_LEFT]) cam_yaw -= dt;
    if (g_in.down[KEY_RIGHT]) cam_yaw += dt;
    if (g_in.down[KEY_UP]) cam_pitch += dt * 0.5f;
    if (g_in.down[KEY_DOWN]) cam_pitch -= dt * 0.5f;
    cam_pitch = rv_clampf(cam_pitch, -0.2f, 1.5f);
    cam_dist *= 1.0f - g_in.wheel * 0.001f;
    if (g_in.down['Z']) cam_dist *= 1.0f - dt;
    if (g_in.down['X']) cam_dist *= 1.0f + dt;
    cam_dist = rv_clampf(cam_dist, 2.0f, 1500.0f);
    if (g_in.pressed['P']) go_place(cur_place + 1);
    if (g_in.pressed['O']) go_place(cur_place - 1);
    if (g_in.pressed['U']) {
        /* down the first stairs of this place, or back */
        for (int i = 0; i < W.nhs; ++i) {
            const Hotspot &e = W.hs[i];
            if (e.kind != HS_STAIRS || e.target < 0 || e.area != focus_area) continue;
            if (focus_area == AREA_ISLAND && e.place != cur_place) continue;
            const Hotspot &t = W.hs[e.target];
            focus_area = t.area;
            focus = t.area == AREA_ISLAND ? t.pos : W.area[t.area].origin;
            cam_dist = 20;
            rv_log("to area %d", focus_area);
            break;
        }
    }
    if (g_in.pressed['J'] && cur_place >= 0) {
        /* stand at the way in, looking at the place */
        const Place &p = W.place[cur_place];
        focus = p.entry;
        V3 d = p.entry - p.pos;
        cam_yaw = rv_atan2(d.z, d.x);
        cam_dist = rv_max(16.0f, p.r * 1.6f);
        cam_pitch = 0.3f;
    }
    float wx = 0, wz = 0;
    if (g_in.down['W']) wz -= 1;
    if (g_in.down['S']) wz += 1;
    if (g_in.down['A']) wx -= 1;
    if (g_in.down['D']) wx += 1;
    float sp = cam_dist * dt;
    focus.x += (rv_cos(cam_yaw) * wz - rv_sin(cam_yaw) * wx) * sp;
    focus.z += (rv_sin(cam_yaw) * wz + rv_cos(cam_yaw) * wx) * sp;
    if (g_in.down['N']) S.hour += dt * 2.0f;
    if (S.hour >= 24) S.hour -= 24;
    S.underground = focus_area != AREA_ISLAND;
    S.update(dt, 1234u);
    W.update(dt);

    V3 at = focus + v3(0, 1.5f, 0);
    V3 eye = at + v3(rv_cos(cam_yaw) * rv_cos(cam_pitch), rv_sin(cam_pitch), rv_sin(cam_yaw) * rv_cos(cam_pitch)) * cam_dist;
    if (focus_area == AREA_ISLAND) {
        float g = W.T.height(eye.x, eye.z);
        if (eye.y < g + 1.0f) eye.y = g + 1.0f;
    }
    M4 view = M4::lookat(eye, at, v3(0, 1, 0));
    M4 proj = M4::perspective(60.0f * RV_DEG, (float)w / (float)(h > 0 ? h : 1), 0.3f, 3000.0f);
    int inb = W.inside(focus + v3(0, 0.5f, 0), focus_area);

    plat_frame_begin();
    plat_viewport(0, 0, w, h);
    plat_clear(S.L.fog[0], S.L.fog[1], S.L.fog[2], 1, 1);
    plat_camera(view.m, proj.m);
    /* the nearest lamps */
    RvLights L = S.L;
    L.npoint = 0;
    for (int i = 0; i < W.nlight && L.npoint < 4; ++i) {
        const Light &l = W.light[i];
        if (l.area != focus_area || !l.on || dist(l.pos, at) > 30) continue;
        int k = L.npoint++;
        L.ppos[k][0] = l.pos.x; L.ppos[k][1] = l.pos.y; L.ppos[k][2] = l.pos.z;
        L.pcol[k][0] = l.col[0]; L.pcol[k][1] = l.col[1]; L.pcol[k][2] = l.col[2];
        L.prange[k] = l.range;
    }
    if (focus_area != AREA_ISLAND && L.npoint < 4) {
        int k = L.npoint++;
        L.ppos[k][0] = at.x; L.ppos[k][1] = at.y + 1.0f; L.ppos[k][2] = at.z;
        L.pcol[k][0] = 1.0f; L.pcol[k][1] = 0.8f; L.pcol[k][2] = 0.55f;
        L.prange[k] = 18.0f;
    }
    plat_lights(&L);
    if (focus_area == AREA_ISLAND) {
        dynb.dyn_begin(RV_UNLIT | RV_NOFOG | RV_NODEPTH | RV_BLEND);
        S.draw(dynb, eye);
        dynb.dyn_end();
    }
    V3 look = norm(at - eye);
    W.draw(eye, look, focus_area, S, t_acc, inb);
    plat_frame_end();
    g_in.end_frame();
}

extern "C" void rv_key(int code, int down)
{
    if (code < 0 || code >= KEY_COUNT) return;
    if (down && !g_in.down[code]) g_in.pressed[code] = true;
    g_in.down[code] = down != 0;
}

extern "C" void rv_char(int c) { if (g_in.nchars < RV_COUNT(g_in.chars)) g_in.chars[g_in.nchars++] = c; }

extern "C" void rv_mouse(float x, float y)
{
    g_in.dmx += x - g_in.mx;
    g_in.dmy += y - g_in.my;
    g_in.mx = x;
    g_in.my = y;
}

extern "C" void rv_button(int b, int down)
{
    if (b < 0 || b > 2) return;
    if (down) { g_in.bpress[b] = true; g_in.press_x[b] = g_in.mx; g_in.press_y[b] = g_in.my; }
    else g_in.brelease[b] = true;
    g_in.btn[b] = down != 0;
}

extern "C" void rv_wheel(float d) { g_in.wheel += d; }
extern "C" void rv_focus(int has) { g_in.focus = has != 0; }
extern "C" void rv_audio(short *out, int frames, int rate) { (void)rate; rv_memset(out, 0, (u32)frames * 4u); }
extern "C" void rv_import(const u8 *data, u32 len) { (void)data; (void)len; }
