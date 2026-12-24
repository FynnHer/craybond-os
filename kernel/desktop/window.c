/*
kernel/desktop/window.c
Windows with their own pixel buffer. Every program draws into its own one, so programs can be
interrupted anywhere without spoiling what the others draw.
*/
#include "window.h"
#include "graph/graphics.h"
#include "graph/font8x8_basic.h"
#include "gic.h"
#include "ram_e.h"
#include "kstring.h"

#define TITLE_HEIGHT 22

uint32_t hash(uint32_t x, uint32_t y) {
    uint32_t h = x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

uint32_t rnd() {
    static uint32_t s = 2463534242u;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s;
}

int isin(int angle) {
    // Filled on first use by rotating a vector by 1/1024 turn at a time, in 2.30 fixed point
    static int16_t table[1024];
    static bool ready;
    if (!ready) {
        int64_t c = 1 << 30, s = 0;
        for (int i = 0; i < 1024; i++) {
            table[i] = (s + (1 << 15)) >> 16;
            int64_t n = (c * 1073721611 - s * 6588356) >> 30;
            s = (s * 1073721611 + c * 6588356) >> 30;
            c = n;
        }
        ready = true;
    }
    return table[angle & 1023];
}

int icos(int angle) { return isin(angle + 256); }

static uint32_t shade(uint32_t color, uint32_t a) { // color times a / 256
    return ((color & 0xFF00FF) * a >> 8 & 0xFF00FF) | ((color & 0x00FF00) * a >> 8 & 0x00FF00);
}

static void rounded(uint32_t *fb, uint32_t pitch, int x, int y, int wide, int high, int r, uint32_t color) {
    // A filled rectangle with smooth round corners. Distances are in half pixels
    for (int row = 0; row < high; row++)
        for (int col = 0; col < wide; col++) {
            int cx = col < r ? 2 * (r - col) - 1 : col >= wide - r ? 2 * (col - wide + r) + 1 : 0;
            int cy = row < r ? 2 * (r - row) - 1 : row >= high - r ? 2 * (row - high + r) + 1 : 0;
            int a = cx && cy ? ((2 * r + 1) * (2 * r + 1) - cx * cx - cy * cy) * 256 / (8 * r) : 256;
            if (a > 0) fb[(y + row) * pitch + x + col] = a >= 256 ? color : shade(color, a);
        }
}

void win_open(window *w) {
    /*
    Clears the window and draws its frame. The buffer is allocated once and reused when a program is started again.
    */
    uint64_t flags = irq_save();
    if (!w->px) w->px = (uint32_t*)palloc(w->w * w->h * 4);
    irq_restore(flags);
    win_fill(w, 0, 0, w->w, w->h, NIGHT);

    uint32_t *fb = gpu_framebuffer(), pitch = gpu_get_screen_size().width;
    if (w->title) {
        int x = w->x - 4, y = w->y - TITLE_HEIGHT - 3, wide = w->w + 8, high = w->h + TITLE_HEIGHT + 7;
        gpu_fill_rect((rect){{x, y}, {wide, high}}, 0);
        rounded(fb, pitch, x, y, wide, high, 9, w->color);
        rounded(fb, pitch, x + 2, y + TITLE_HEIGHT + 1, wide - 4, high - TITLE_HEIGHT - 3, 7, NIGHT);
        gpu_fill_rect((rect){{x + 2, y + TITLE_HEIGHT + 1}, {wide - 4, 8}}, NIGHT);
        for (int i = 0; w->title[i]; i++) { // Dark letters on the colored bar
            const uint8_t *glyph = font8x8_basic[(uint8_t)w->title[i] & 127];
            for (int row = 0; row < 16; row++)
                for (int col = 0; col < 16; col++)
                    if (glyph[row / 2] & (1 << (7 - col / 2))) fb[(y + 4 + row) * pitch + x + 12 + i * 16 + col] = 0;
        }
    }
    win_present(w);
}

void win_present(window *w) {
    uint32_t pitch = gpu_get_screen_size().width;
    uint64_t *from = (uint64_t*)w->px;
    for (uint32_t y = 0; y < w->h; y++) {
        uint64_t *to = (uint64_t*)(gpu_framebuffer() + (w->y + y) * pitch + w->x);
        for (uint32_t x = 0; x < w->w / 2; x++) *to++ = *from++; // Two pixels at a time, so x and w are even
    }
}

void win_fill(window *w, int x, int y, int width, int height, uint32_t color) {
    if (x < 0) { width += x; x = 0; }
    if (y < 0) { height += y; y = 0; }
    if (x + width > (int)w->w) width = w->w - x;
    if (y + height > (int)w->h) height = w->h - y;
    for (int row = 0; row < height; row++) {
        uint32_t *p = w->px + (y + row) * w->w + x;
        for (int i = 0; i < width; i++) p[i] = color;
    }
}

void win_wax(window *w, int x, int y, int r, uint32_t color) {
    // A round dab with a smooth edge
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++) {
            int px = x + dx, py = y + dy, a = ((2 * r + 1) * (2 * r + 1) - 4 * (dx * dx + dy * dy)) * 256 / (8 * r);
            if (a <= 0 || px < 0 || py < 0 || px >= (int)w->w || py >= (int)w->h) continue;
            uint32_t *p = &w->px[py * w->w + px], c = a >= 256 ? color : shade(color, a);
            if (a >= 256 || (*p & 0xFF) + (*p >> 8 & 0xFF) + (*p >> 16 & 0xFF) < (c & 0xFF) + (c >> 8 & 0xFF) + (c >> 16 & 0xFF)) *p = c; // Never darken a stroke underneath
        }
}

void win_char(window *w, int x, int y, char c, uint32_t scale, uint32_t color) {
    const uint8_t *glyph = font8x8_basic[(uint8_t)c & 127];
    for (int row = 0; row < 8; row++)
        for (int col = 0; col < 8; col++)
            if (glyph[row] & (1 << (7 - col))) win_fill(w, x + col * scale, y + row * scale, scale, scale, color);
}

void win_text(window *w, int x, int y, const char *s, uint32_t scale, uint32_t color) {
    for (; *s; s++, x += 8 * scale) win_char(w, x, y, *s, scale, color);
}

void win_print_args(window *w, int x, int y, uint32_t scale, uint32_t color, const char *fmt, const uint64_t *args, uint32_t count) {
    char text[64];
    uint64_t flags = irq_save(); // The temporary allocator is shared by everybody
    kstring s = string_format_args(fmt, args, count);
    uint32_t n = s.length < 63 ? s.length : 63;
    for (uint32_t i = 0; i < n; i++) text[i] = s.data[i];
    text[n] = 0;
    temp_free(s.data, 256);
    irq_restore(flags);
    win_text(w, x, y, text, scale, color);
}
