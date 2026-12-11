/* Revenant Arisen: keyboard and mouse state, and the entry points a platform
 * calls into the game.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_INPUT_H
#define RV_INPUT_H

#include "rv_base.h"

/* Key codes: printable keys are their upper-case ASCII code. */
enum {
    KEY_BACKSPACE = 8, KEY_TAB = 9, KEY_ENTER = 13, KEY_ESC = 27, KEY_SPACE = 32,
    KEY_LEFT = 200, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_SHIFT, KEY_CTRL, KEY_ALT,
    KEY_DELETE, KEY_HOME, KEY_END, KEY_PGUP, KEY_PGDN,
    KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12,
    KEY_COUNT = 256
};

enum { MB_LEFT, MB_RIGHT, MB_MIDDLE };

struct Input {
    float mx, my;              /* pixels from the top left */
    float dmx, dmy;            /* movement this frame */
    float wheel;
    bool down[KEY_COUNT], pressed[KEY_COUNT];
    bool btn[3], bpress[3], brelease[3];
    float press_x[3], press_y[3];
    float btn_time[3];         /* seconds held */
    bool dragged[3];           /* moved more than a few pixels while held */
    int chars[32];
    int nchars;
    bool focus;
    void end_frame();
};

extern Input g_in;

#ifdef __cplusplus
extern "C" {
#endif
/* called by the platform */
void rv_boot(void);
void rv_data_file(const char *name, const char *text, int len);
void rv_start(int w, int h);
void rv_frame(float dt, int w, int h);
void rv_key(int code, int down);
void rv_char(int c);
void rv_mouse(float x, float y);
void rv_button(int b, int down);
void rv_wheel(float d);
void rv_focus(int has);
void rv_audio(short *out, int frames, int rate);
void rv_import(const u8 *data, u32 len);
#ifdef __cplusplus
}
#endif

#endif
