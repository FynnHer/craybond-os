/*
kernel/desktop/shell.c
The shell, and snake, which takes over its window. Input comes from the UART. Everything the shell
prints also goes back out there, so it works over a serial line without a screen.
*/
#include "desktop.h"
#include "window.h"
#include "console/serial/uart.h"
#include "exception_handler.h"
#include "process/scheduler.h"
#include "gic.h"
#include "ram_e.h"
#include "kstring.h"

#define COLS 40
#define ROWS 18
#define LINE 20 // Pixels per row

static window shell_window = { .title = "shell", .x = 14, .y = 384, .w = 656, .h = 370, .color = YELLOW };
static char text[ROWS][COLS];
static uint32_t ink[ROWS]; // One colour per row
static int row, col;

static void newline() {
    col = 0;
    if (++row < ROWS) return;
    row = ROWS - 1;
    for (int r = 0; r < ROWS - 1; r++) {
        ink[r] = ink[r + 1];
        for (int c = 0; c < COLS; c++) text[r][c] = text[r + 1][c];
    }
    for (int c = 0; c < COLS; c++) text[ROWS - 1][c] = 0;
}

static void say(const char *s, uint32_t color) {
    ink[row] = color;
    for (; *s; s++) {
        uart_raw_putc(*s);
        if (*s == '\n') { newline(); ink[row] = color; continue; }
        if (col == COLS) { newline(); ink[row] = color; }
        text[row][col++] = *s;
    }
}

static void say_number(uint64_t n, uint32_t color) {
    char s[21];
    int i = 20;
    s[i] = 0;
    do { s[--i] = '0' + n % 10; n /= 10; } while (n);
    say(s + i, color);
}

static void draw(bool cursor) {
    window *w = &shell_window;
    win_fill(w, 0, 0, w->w, w->h, NIGHT);
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            if (text[r][c] > ' ') win_char(w, 8 + c * 16, 6 + r * LINE, text[r][c], 2, ink[r]);
    if (cursor) win_fill(w, 8 + col * 16, 5 + row * LINE, 14, 17, YELLOW);
    win_present(w);
}

/* ---------- snake ---------- */

#define SW 32
#define SH 17

void snake_main() {
    static uint8_t bx[SW * SH], by[SW * SH];
    window *w = &shell_window;
    int length = 4, dx = 1, dy = 0, fx = 24, fy = 8, turn = 0;
    for (int i = 0; i < length; i++) bx[i] = 10 - i, by[i] = 8;

    for (;;) {
        // Take keys until the next step is due. Only the first turn per step counts, so you cannot fold back on yourself
        uint64_t due = uptime_ms() + (length < 40 ? 130 - 2 * length : 50);
        int nx = dx, ny = dy;
        for (uint64_t now; (now = uptime_ms()) < due;) {
            int c = uart_read(due - now);
            if (c == 'q') return;
            if (c == 27) { turn = 1; continue; }
            if (turn == 1 && c == '[') { turn = 2; continue; }
            if (turn == 2) c = c == 'A' ? 'w' : c == 'B' ? 's' : c == 'C' ? 'd' : c == 'D' ? 'a' : 0;
            turn = 0;
            if (c == 'w' && !dy) nx = 0, ny = -1;
            if (c == 's' && !dy) nx = 0, ny = 1;
            if (c == 'a' && !dx) nx = -1, ny = 0;
            if (c == 'd' && !dx) nx = 1, ny = 0;
        }
        dx = nx, dy = ny;
        int hx = (bx[0] + dx + SW) % SW, hy = (by[0] + dy + SH) % SH;
        bool dead = false;
        for (int i = 0; i < length - 1; i++) if (bx[i] == hx && by[i] == hy) dead = true;
        if (dead) break;
        if (hx == fx && hy == fy) {
            if (length < SW * SH - 1) length++;
            bool taken;
            do {
                fx = rnd() % SW, fy = rnd() % SH, taken = false;
                for (int i = 0; i < length; i++) if (bx[i] == fx && by[i] == fy) taken = true;
            } while (taken);
        }
        for (int i = length - 1; i > 0; i--) bx[i] = bx[i - 1], by[i] = by[i - 1];
        bx[0] = hx, by[0] = hy;

        win_fill(w, 0, 0, w->w, w->h, NIGHT);
        win_fill(w, 8, 5, SW * 20, SH * 20, 0x15151B);
        for (int i = length - 1; i >= 0; i--) win_wax(w, 18 + bx[i] * 20, 15 + by[i] * 20, 10, i ? (i % 2 ? GREEN : 0x58C878) : YELLOW);
        win_wax(w, 18 + fx * 20, 15 + fy * 20, 8, ORANGE);
        win_print(w, 8, 352, 2, PAPER, "%i   arrows or wasd, q quits", length - 4);
        win_present(w);
    }
    say("You ate ", PAPER); say_number(length - 4, PAPER); say(". Then yourself.\n", PAPER);
}

/* ---------- commands ---------- */

static bool is(const char *a, const char *b) { return strcmp(a, b) == 0; }

static void help() {
    say("snake       play\n"
        "run NAME    start a program\n"
        "kill N      stop process N\n"
        "ps mem uptime echo clear about\n"
        "panic       the famous blue screen\n"
        "crash       read a null pointer\n"
        "Programs: ", PAPER);
    for (const program *p = programs; p->name; p++) { say(p->name, PAPER); say(" ", PAPER); }
    say("\n", PAPER);
}

static void list() {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (processes[i].state == UNUSED) continue;
        say_number(i, PAPER); say(i < 10 ? "  " : " ", PAPER); say(processes[i].name, PAPER);
        while (col < 14) say(" ", PAPER);
        say(i == (int)current_process()->id ? "running" : processes[i].state == READY ? "ready" : "sleeping", PAPER);
        while (col < 26) say(" ", PAPER);
        say_number(processes[i].runtime / ticks_per_ms(), PAPER); say(" ms\n", PAPER);
    }
}

static void execute(char *line) {
    char *arg = line;
    while (*arg && *arg != ' ') arg++;
    if (*arg) *arg++ = 0;
    while (*arg == ' ') arg++;

    if (!*line) return;
    else if (is(line, "help")) help();
    else if (is(line, "ps")) list();
    else if (is(line, "snake")) snake_main();
    else if (is(line, "echo")) { say(arg, PAPER); say("\n", PAPER); }
    else if (is(line, "clear")) {
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) text[r][c] = 0;
        row = col = 0;
    }
    else if (is(line, "uptime")) { say_number(uptime_ms() / 1000, PAPER); say(" seconds, ", PAPER); say_number(switch_count(), PAPER); say(" switches\n", PAPER); }
    else if (is(line, "mem")) { say_number(get_total_ram() >> 20, PAPER); say(" MB in total, ", PAPER); say_number(palloc_used() >> 10, PAPER); say(" KB of heap used\n", PAPER); }
    else if (is(line, "about")) say("Craybond OS. Started on 14 December 2025.\nA kernel in C and AArch64 assembly.\nCrayons are for losers.\n", PAPER);
    else if (is(line, "panic")) { disable_interrupt(); panic_with_info("Failed to load", 0x12345); }
    else if (is(line, "crash")) { disable_interrupt(); *(volatile int*)0 = 1; }
    else if (is(line, "kill")) {
        uint64_t id = 0;
        for (char *c = arg; *c >= '0' && *c <= '9' && id < 100; c++) id = id * 10 + *c - '0';
        if (!*arg) say("kill what? Try ps for the numbers.\n", ORANGE);
        else if (id == 0) say("Somebody has to do nothing.\n", ORANGE);
        else if (id == current_process()->id) say("That is me. No.\n", ORANGE);
        else if (proc_kill(id)) { say("Stopped ", PAPER); say(processes[id].name, PAPER); say(". Start it again with run.\n", PAPER); }
        else say("No such process.\n", ORANGE);
    }
    else {
        // "run donut" and just "donut" both work
        const char *name = is(line, "run") ? arg : line;
        for (const program *p = programs; p->name; p++) {
            if (!is(p->name, name)) continue;
            uint64_t id = start_program(name);
            if (id) { say(name, PAPER); say(" is process ", PAPER); say_number(id, PAPER); say("\n", PAPER); }
            else say("Already running, or no slot left.\n", ORANGE);
            return;
        }
        say("I do not know ", ORANGE); say(name, ORANGE); say(". Try help.\n", ORANGE);
    }
}

void shell_main() {
    static char line[COLS - 3];
    uint32_t length = 0;
    int escape = 0;
    bool blink = true;
    win_open(&shell_window);
    say("Everything here runs at once. Type help.\n> ", YELLOW);
    for (;;) {
        draw(blink);
        int c = uart_read(500);
        if (c < 0) { blink = !blink; continue; }
        blink = true;
        for (; c >= 0; c = uart_read(1)) { // Everything that is already there, then draw once
            if (escape) { escape = escape == 1 && c == '[' ? 2 : 0; continue; } // Arrow keys mean nothing here
            if (c == 27) escape = 1;
            else if (c == '\r' || c == '\n') {
                line[length] = 0;
                length = 0;
                say("\n", YELLOW);
                execute(line);
                say("> ", YELLOW);
            }
            else if ((c == 8 || c == 127) && length) { length--; text[row][--col] = 0; uart_raw_puts("\b \b"); }
            else if (c >= ' ' && c < 127 && length < sizeof(line) - 1) { char s[2] = { c, 0 }; line[length++] = c; say(s, YELLOW); }
        }
    }
}
