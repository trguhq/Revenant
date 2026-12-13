/* Revenant Risen: 2D drawing for the interface, and Hershey stroke fonts.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "rv_draw.h"

Draw2D g_draw;

const Col UI_INK       = { 0.91f, 0.86f, 0.75f, 1.00f };
const Col UI_DIM       = { 0.62f, 0.57f, 0.48f, 1.00f };
const Col UI_GOLD      = { 0.86f, 0.70f, 0.32f, 1.00f };
const Col UI_PANEL     = { 0.07f, 0.06f, 0.05f, 0.94f };
const Col UI_PANEL2    = { 0.17f, 0.13f, 0.10f, 0.96f };
const Col UI_EDGE      = { 0.55f, 0.43f, 0.24f, 1.00f };
const Col UI_RED       = { 0.72f, 0.20f, 0.18f, 1.00f };
const Col UI_GREEN     = { 0.42f, 0.62f, 0.34f, 1.00f };
const Col UI_PAPER     = { 0.90f, 0.85f, 0.72f, 0.97f };
const Col UI_PAPER_INK = { 0.17f, 0.11f, 0.07f, 1.00f };
const Col UI_SHADOW    = { 0.00f, 0.00f, 0.00f, 0.55f };

/* ---- fonts ---- */

namespace {

enum { PEN_UP = -128, NGLYPH = 96 };

struct Glyph {
    s8 left, right;
    short n;         /* points */
    s8 *pt;          /* x, y pairs; PEN_UP, PEN_UP lifts the pen */
};

struct FontData {
    bool ok;
    Glyph g[NGLYPH];
    float cap;       /* units from cap line to baseline */
    float base;      /* baseline in units */
};

FontData fonts[FONT_COUNT];

int font_index(const char *name)
{
    /* the file name without folders or extension */
    const char *s = name;
    for (const char *p = name; *p; ++p) if (*p == '/') s = p + 1;
    char b[32];
    int n = 0;
    while (s[n] && s[n] != '.' && n < 31) { b[n] = s[n]; ++n; }
    b[n] = 0;
    if (rv_streq(b, "timesr")) return FONT_ROMAN;
    if (rv_streq(b, "timesi")) return FONT_ITALIC;
    if (rv_streq(b, "timesrb")) return FONT_BOLD;
    if (rv_streq(b, "gothgbt")) return FONT_GOTHIC;
    if (rv_streq(b, "scriptc")) return FONT_SCRIPT;
    if (rv_streq(b, "symbolic")) return FONT_SYMBOL;
    return -1;
}

int num3(const char *p, int n)
{
    int v = 0;
    for (int i = 0; i < n; ++i) if (rv_isdigit(p[i])) v = v * 10 + (p[i] - '0');
    return v;
}

}  // namespace

void font_load(const char *name, const char *text, int len)
{
    int f = font_index(name);
    if (f < 0) { rv_log("font: unknown font file %s", name); return; }
    FontData &fd = fonts[f];
    rv_memset(&fd, 0, sizeof fd);
    fd.cap = 21.0f;
    fd.base = 9.0f;
    int gi = 0;
    int i = 0;
    while (i < len && gi < NGLYPH) {
        /* one line */
        int s = i;
        while (i < len && text[i] != '\n') ++i;
        int e = i;
        if (i < len) ++i;
        if (e > s && text[e - 1] == '\r') --e;
        if (e - s < 10 || text[s] == '#') continue;
        int npairs = num3(text + s + 5, 3);
        const char *p = text + s + 8;
        int avail = (e - s - 8) / 2;
        if (npairs > avail) npairs = avail;
        Glyph &g = fd.g[gi++];
        g.left = (s8)(p[0] - 'R');
        g.right = (s8)(p[1] - 'R');
        g.n = (short)(npairs - 1);
        g.pt = (s8 *)g_perm.alloc((u32)(g.n > 0 ? g.n * 2 : 2));
        for (int k = 1; k < npairs; ++k) {
            char cx = p[k * 2], cy = p[k * 2 + 1];
            if (cx == ' ' && cy == 'R') { g.pt[(k - 1) * 2] = PEN_UP; g.pt[(k - 1) * 2 + 1] = PEN_UP; }
            else { g.pt[(k - 1) * 2] = (s8)(cx - 'R'); g.pt[(k - 1) * 2 + 1] = (s8)(cy - 'R'); }
        }
    }
    fd.ok = gi > 0;
    /* measure the capitals to place the baseline: "H" is glyph 40 */
    if (gi > 40 && f != FONT_SYMBOL) {
        const Glyph &h = fd.g['H' - 32];
        int top = 99, bot = -99;
        for (int k = 0; k < h.n; ++k) {
            if (h.pt[k * 2] == PEN_UP) continue;
            int y = h.pt[k * 2 + 1];
            if (y < top) top = y;
            if (y > bot) bot = y;
        }
        if (bot > top) { fd.cap = (float)(bot - top); fd.base = (float)bot; }
    }
}

bool font_ready(int f) { return f >= 0 && f < FONT_COUNT && fonts[f].ok; }

/* ---- drawing ---- */

void Draw2D::init()
{
    b.init(&g_perm, 16000, 24000);
    ui = 1.0f;
}

void Draw2D::begin(int width, int height)
{
    w = width;
    h = height;
    ui = (float)h / 720.0f;
    if (ui < 0.5f) ui = 0.5f;
    proj = M4::ortho(0, (float)w, (float)h, 0, -1, 1);
    cur = proj;
    M4 view = M4::identity();
    plat_viewport(0, 0, w, h);
    plat_camera(view.m, proj.m);
    b.dyn_begin(RV_UNLIT | RV_NODEPTH | RV_BLEND | RV_NOFOG | RV_TWOSIDED);
}

void Draw2D::flush() { b.flush(); }

void Draw2D::clip(float x, float y, float cw, float ch)
{
    flush();
    int x0 = (int)rv_max(0.0f, x), y0 = (int)rv_max(0.0f, y);
    int x1 = (int)rv_min((float)w, x + cw + 0.999f), y1 = (int)rv_min((float)h, y + ch + 0.999f);
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    plat_viewport(x0, h - y1, x1 - x0, y1 - y0);
    M4 p = M4::ortho((float)x0, (float)x1, (float)y1, (float)y0, -1, 1);
    cur = p;
    plat_camera(M4::identity().m, p.m);
}

void Draw2D::unclip()
{
    flush();
    plat_viewport(0, 0, w, h);
    cur = proj;
    plat_camera(M4::identity().m, proj.m);
}

void Draw2D::mirror(float axis)
{
    flush();
    M4 v = M4::identity();
    if (axis != 0) {
        v.m[0] = -1;
        v.m[12] = 2 * axis;
    }
    plat_camera(v.m, cur.m);
}

namespace {

inline u8 pc(float f) { int k = (int)(f * 255.0f + 0.5f); return (u8)(k < 0 ? 0 : k > 255 ? 255 : k); }

inline int put(MB &b, float x, float y, Col c)
{
    RvVert *o = &b.v[b.nv];
    o->x = x; o->y = y; o->z = 0;
    o->r = pc(c.r); o->g = pc(c.g); o->b = pc(c.b); o->a = pc(c.a);
    o->nx = 0; o->ny = 0; o->nz = 127;
    o->e = 255;
    return b.nv++;
}

inline void idx3(MB &b, int i0, int i1, int i2)
{
    b.idx[b.ni++] = (u16)i0; b.idx[b.ni++] = (u16)i1; b.idx[b.ni++] = (u16)i2;
}

}  // namespace

void Draw2D::quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, Col c)
{
    if (c.a <= 0.0f) return;
    b.reserve(4, 6);
    int i0 = put(b, x0, y0, c), i1 = put(b, x1, y1, c), i2 = put(b, x2, y2, c), i3 = put(b, x3, y3, c);
    idx3(b, i0, i1, i2);
    idx3(b, i0, i2, i3);
}

void Draw2D::rect(float x, float y, float rw, float rh, Col c)
{
    quad(x, y, x + rw, y, x + rw, y + rh, x, y + rh, c);
}

void Draw2D::rect_grad(float x, float y, float rw, float rh, Col top, Col bottom)
{
    b.reserve(4, 6);
    int i0 = put(b, x, y, top), i1 = put(b, x + rw, y, top);
    int i2 = put(b, x + rw, y + rh, bottom), i3 = put(b, x, y + rh, bottom);
    idx3(b, i0, i1, i2);
    idx3(b, i0, i2, i3);
}

void Draw2D::frame(float x, float y, float rw, float rh, float t, Col c)
{
    rect(x, y, rw, t, c);
    rect(x, y + rh - t, rw, t, c);
    rect(x, y + t, t, rh - 2 * t, c);
    rect(x + rw - t, y + t, t, rh - 2 * t, c);
}

void Draw2D::line(float x0, float y0, float x1, float y1, float t, Col c)
{
    float dx = x1 - x0, dy = y1 - y0;
    float l = rv_sqrt(dx * dx + dy * dy);
    float ht = t * 0.5f;
    if (l < 1e-4f) { rect(x0 - ht, y0 - ht, t, t, c); return; }
    float ux = dx / l * ht, uy = dy / l * ht;   /* along, half thickness */
    float nx = -uy, ny = ux;                   /* across */
    /* square caps so joined strokes meet */
    x0 -= ux; y0 -= uy; x1 += ux; y1 += uy;
    quad(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}

void Draw2D::tri(float x0, float y0, float x1, float y1, float x2, float y2, Col c)
{
    b.reserve(3, 3);
    int i0 = put(b, x0, y0, c), i1 = put(b, x1, y1, c), i2 = put(b, x2, y2, c);
    idx3(b, i0, i1, i2);
}

void Draw2D::circle(float x, float y, float r, Col c, int segs)
{
    if (segs < 3) segs = 3;
    b.reserve(segs + 1, segs * 3);
    int ci = put(b, x, y, c);
    int first = b.nv;
    for (int i = 0; i < segs; ++i) {
        float a = (float)i / (float)segs * 6.2831853f;
        put(b, x + rv_cos(a) * r, y + rv_sin(a) * r, c);
    }
    for (int i = 0; i < segs; ++i) idx3(b, ci, first + i, first + (i + 1) % segs);
}

void Draw2D::ring(float x, float y, float r, float t, Col c, int segs)
{
    if (segs < 3) segs = 3;
    b.reserve(segs * 2, segs * 6);
    int first = b.nv;
    float r0 = r - t * 0.5f, r1 = r + t * 0.5f;
    for (int i = 0; i < segs; ++i) {
        float a = (float)i / (float)segs * 6.2831853f;
        float cs = rv_cos(a), sn = rv_sin(a);
        put(b, x + cs * r0, y + sn * r0, c);
        put(b, x + cs * r1, y + sn * r1, c);
    }
    for (int i = 0; i < segs; ++i) {
        int a0 = first + i * 2, a1 = first + ((i + 1) % segs) * 2;
        idx3(b, a0, a0 + 1, a1 + 1);
        idx3(b, a0, a1 + 1, a1);
    }
}

/* ---- text ---- */

namespace {

inline float stroke_w(float size) { float t = size * 0.085f; return t < 1.0f ? 1.0f : t; }

inline const Glyph *glyph_of(int f, int ch)
{
    if (!font_ready(f)) f = FONT_ROMAN;
    if (!font_ready(f)) return 0;
    if (ch < 32 || ch >= 32 + NGLYPH) ch = '?';
    return &fonts[f].g[ch - 32];
}

}  // namespace

float Draw2D::glyph(int f, float x, float y, float size, Col c, int ch)
{
    const Glyph *g = glyph_of(f, ch);
    if (!g) return size * 0.5f;
    const FontData &fd = fonts[font_ready(f) ? f : FONT_ROMAN];
    float s = size / fd.cap;
    float ox = x - g->left * s;
    float oy = y + size - fd.base * s;   /* y is the cap line */
    float t = stroke_w(size);
    bool pen = false;
    float px = 0, py = 0;
    for (int k = 0; k < g->n; ++k) {
        if (g->pt[k * 2] == PEN_UP) { pen = false; continue; }
        float qx = ox + g->pt[k * 2] * s, qy = oy + g->pt[k * 2 + 1] * s;
        if (pen) line(px, py, qx, qy, t, c);
        px = qx; py = qy;
        pen = true;
    }
    return (g->right - g->left) * s;
}

float Draw2D::text_width(int f, float size, const char *s, int n) const
{
    if (!s) return 0;
    float wsum = 0;
    for (int i = 0; s[i] && (n < 0 || i < n); ++i) {
        if (s[i] == '\n') break;
        const Glyph *g = glyph_of(f, (u8)s[i]);
        if (!g) { wsum += size * 0.5f; continue; }
        const FontData &fd = fonts[font_ready(f) ? f : FONT_ROMAN];
        wsum += (g->right - g->left) * (size / fd.cap);
    }
    return wsum;
}

float Draw2D::text_n(int f, float x, float y, float size, Col c, const char *s, int n)
{
    float x0 = x;
    for (int i = 0; s[i] && i < n; ++i) x += glyph(f, x, y, size, c, (u8)s[i]);
    return x - x0;
}

float Draw2D::text(int f, float x, float y, float size, Col c, const char *s, int align)
{
    if (!s) return 0;
    int n = 0;
    while (s[n] && s[n] != '\n') ++n;
    float wdt = text_width(f, size, s, n);
    if (align == ALIGN_CENTER) x -= wdt * 0.5f;
    else if (align == ALIGN_RIGHT) x -= wdt;
    text_n(f, x, y, size, c, s, n);
    return wdt;
}

namespace {

/* the next line of wrapped text from s: its length, and where the next begins */
int wrap_line(const Draw2D &d, int f, float size, float maxw, const char *s, int *next)
{
    int i = 0, last_break = -1;
    float wsum = 0;
    while (s[i] && s[i] != '\n') {
        if (s[i] == ' ') last_break = i;
        float cw = d.text_width(f, size, s + i, 1);
        if (wsum + cw > maxw && i > 0) {
            if (last_break > 0) { *next = last_break + 1; return last_break; }
            *next = i;
            return i;
        }
        wsum += cw;
        ++i;
    }
    *next = s[i] == '\n' ? i + 1 : i;
    return i;
}

}  // namespace

float Draw2D::text_wrap(int f, float x, float y, float size, float maxw, Col c, const char *s, float line_gap)
{
    if (!s) return 0;
    float y0 = y;
    while (*s) {
        int next;
        int n = wrap_line(*this, f, size, maxw, s, &next);
        text_n(f, x, y, size, c, s, n);
        y += size * line_gap;
        s += next;
    }
    return y - y0;
}

float Draw2D::wrap_height(int f, float size, float maxw, const char *s, float line_gap) const
{
    if (!s) return 0;
    float hgt = 0;
    while (*s) {
        int next;
        wrap_line(*this, f, size, maxw, s, &next);
        hgt += size * line_gap;
        s += next;
    }
    return hgt;
}

void Draw2D::text_fit(int f, float x, float y, float size, float maxw, Col c, const char *s, int align)
{
    if (!s) return;
    float wdt = text_width(f, size, s);
    if (wdt <= maxw) { text(f, x, y, size, c, s, align); return; }
    /* a little smaller first, kept on the same middle line */
    if (wdt * 0.72f <= maxw) {
        float sz = size * maxw / wdt;
        text(f, x, y + (size - sz) * 0.5f, sz, c, s, align);
        return;
    }
    size *= 0.72f;
    y += size * 0.14f;
    float dots = text_width(f, size, "...");
    int n = 0;
    float acc = 0;
    while (s[n] && s[n] != '\n') {
        float cw = text_width(f, size, s + n, 1);
        if (acc + cw + dots > maxw) break;
        acc += cw;
        ++n;
    }
    float tw = acc + dots;
    if (align == ALIGN_CENTER) x -= tw * 0.5f;
    else if (align == ALIGN_RIGHT) x -= tw;
    x += text_n(f, x, y, size, c, s, n);
    text_n(f, x, y, size, c, "...", 3);
}
