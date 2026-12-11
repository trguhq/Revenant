/* Revenant Arisen: the WebAssembly side of the browser platform.
 * Memory comes from growing the WebAssembly memory; everything else in
 * rv_plat.h is imported from web/revenant.js.
 * GPL-3.0-or-later; see LICENSE.
 */
#include "../common/src/rv_base.h"
#include "../common/src/rv_plat.h"

extern "C" {

void *plat_pages(u32 bytes)
{
    u32 pages = (bytes + 65535u) / 65536u;
    int old = __builtin_wasm_memory_grow(0, pages);
    if (old < 0) return 0;
    return (void *)((unsigned long)old * 65536ul);
}

/* A buffer the page writes files into before handing them to the game. */
static u8 *scratch;
static u32 scratch_cap;

u8 *rv_scratch(u32 len)
{
    if (len + 1 > scratch_cap) {
        scratch_cap = (len + 1 + 65535u) & ~65535u;
        scratch = (u8 *)plat_pages(scratch_cap);
    }
    return scratch;
}

/* Interleaved 16-bit stereo for the page's audio callback. */
short *rv_audio_buffer(int frames)
{
    static short *buf;
    static int cap;
    if (frames > cap) {
        cap = frames;
        buf = (short *)plat_pages((u32)cap * 4u);
    }
    return buf;
}

/* What the compiler may call for block copies. */
void *memcpy(void *d, const void *s, unsigned long n) { __builtin_memcpy(d, s, n); return d; }
void *memmove(void *d, const void *s, unsigned long n) { __builtin_memmove(d, s, n); return d; }
void *memset(void *d, int c, unsigned long n) { __builtin_memset(d, c, n); return d; }

}
