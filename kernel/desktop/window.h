#pragma once

#include "types.h"

// Crayons
#define PAPER   0xF4EFE6
#define ORANGE  0xFF4500
#define YELLOW  0xFFC21A
#define GREEN   0x35B45A
#define BLUE    0x2F8FFF
#define PINK    0xFF6FA8
#define NIGHT   0x0B0B0E
#define DIM     0x6E6A66

typedef struct {
    const char *title;
    uint32_t x, y, w, h; // Where the content goes on the screen
    uint32_t color;      // Of the frame
    uint32_t *px;        // Content. Programs draw here and show it with win_present
} window;

void win_open(window *w);
void win_present(window *w);
void win_fill(window *w, int x, int y, int width, int height, uint32_t color);
void win_wax(window *w, int x, int y, int r, uint32_t color);
void win_text(window *w, int x, int y, const char *s, uint32_t scale, uint32_t color);
void win_char(window *w, int x, int y, char c, uint32_t scale, uint32_t color);
void win_print_args(window *w, int x, int y, uint32_t scale, uint32_t color, const char *fmt, const uint64_t *args, uint32_t count);

#define win_print(w, x, y, scale, color, fmt, ...) \
    ({ \
        uint64_t _args[] = { __VA_ARGS__ }; \
        win_print_args((w), (x), (y), (scale), (color), (fmt), _args, sizeof(_args) / sizeof(_args[0])); \
    })

uint32_t hash(uint32_t x, uint32_t y);
uint32_t rnd();
int isin(int angle); // 1024 is a full turn, result is scaled by 1 << 14
int icos(int angle);
