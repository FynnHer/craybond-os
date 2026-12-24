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

static void wobbly_line(uint32_t *fb, uint32_t pitch, int x, int y, int length, bool vertical, uint32_t color) {
    // Three pixels thick, never quite straight, with the paper showing through
    for (int i = 0; i < length; i++) {
        int off = (int)(hash(i / 9, x + y) % 3) - 1;
        for (int t = 0; t < 3; t++) {
            int px = vertical ? x + t + off : x + i, py = vertical ? y + i : y + t + off;
            if (hash(px, py) % 8) fb[py * pitch + px] = color;
        }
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
        gpu_fill_rect((rect){{x, y}, {wide, high}}, NIGHT);
        for (int row = 3; row < TITLE_HEIGHT; row++)
            for (int col = 3; col < wide - 3; col++)
                if (hash(x + col, y + row) % 7) fb[(y + row) * pitch + x + col] = w->color;
        wobbly_line(fb, pitch, x + 1, y + 1, wide - 2, false, w->color);
        wobbly_line(fb, pitch, x + 1, y + high - 4, wide - 2, false, w->color);
        wobbly_line(fb, pitch, x + 1, y + 1, high - 3, true, w->color);
        wobbly_line(fb, pitch, x + wide - 4, y + 1, high - 3, true, w->color);
        gpu_fill_rect((rect){{x + 8, y + 3}, {string_l(w->title).length * 16 + 8, TITLE_HEIGHT - 3}}, NIGHT);
        for (int i = 0; w->title[i]; i++) gpu_draw_char((point){x + 12 + i * 16, y + 5}, w->title[i], 2, w->color);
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
    // A dab of crayon. The gaps depend on the place and not on the stroke, like the grain of paper
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++) {
            int px = x + dx, py = y + dy;
            if (dx * dx + dy * dy > r * r + 1 || px < 0 || py < 0 || px >= (int)w->w || py >= (int)w->h) continue;
            if (hash(px, py) % 9 > 1) w->px[py * w->w + px] = color;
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
