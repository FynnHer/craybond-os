/*
kernel/desktop/programs.c
The programs on the desktop. Each one is a process with an endless loop. None of them hands over
control on purpose except by sleeping: the timer takes the CPU away when their time is up.
*/
#include "desktop.h"
#include "window.h"
#include "process/scheduler.h"
#include "process/kprocess_loader.h"
#include "graph/graphics.h"
#include "gic.h"
#include "ram_e.h"
#include "kstring.h"

static window crayon_window  = { .title = "crayon", .x = 14,  .y = 60, .w = 316, .h = 288, .color = ORANGE };
static window life_window    = { .title = "life",   .x = 354, .y = 60, .w = 316, .h = 288, .color = GREEN };
static window donut_window   = { .title = "donut",  .x = 694, .y = 60, .w = 316, .h = 288, .color = PINK };
static window monitor_window = { .title = "ps",     .x = 694, .y = 384, .w = 316, .h = 370, .color = BLUE };
static window bar            = { .x = 0, .y = 4, .w = 1024, .h = 24 };

/* ---------- crayon: curves a gear wheel would draw ---------- */

void crayon_main() {
    static const int16_t curves[][4] = { // big radius, small radius, turns ratio p / q
        {88, 48, 7, 3}, {80, 58, 5, 2}, {100, 36, 11, 4}, {70, 66, 8, 3}, {96, 40, 13, 5}, {74, 62, 3, 1},
    };
    static const uint32_t colors[] = { ORANGE, YELLOW, PINK, BLUE, GREEN };
    window *w = &crayon_window;
    win_open(w);
    for (uint32_t n = 0;; n++) {
        const int16_t *c = curves[n % 6];
        win_fill(w, 0, 0, w->w, w->h, NIGHT);
        int steps = 1024 * c[3];
        for (int t = 0; t <= steps; t++) {
            int u = t * c[2] / c[3];
            int x = w->w / 2 + ((c[0] * icos(t) + c[1] * icos(u)) >> 14);
            int y = w->h / 2 + ((c[0] * isin(t) - c[1] * isin(u)) >> 14);
            win_wax(w, x, y, 3, colors[(t * 5 / (steps + 1) + n) % 5]);
            if (t % 12 == 0) { win_present(w); proc_sleep(16); }
        }
        win_present(w);
        proc_sleep(1500);
    }
}

/* ---------- life: Conway's rules ---------- */

#define LW 79
#define LH 72

void life_main() {
    static uint8_t age[2][LH][LW];
    window *w = &life_window;
    win_open(w);
    for (;;) {
        int now = 0;
        for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) age[0][y][x] = rnd() % 4 == 0;
        for (int generation = 0; generation < 700; generation++) {
            for (int y = 0; y < LH; y++) {
                uint8_t *up = age[now][(y + LH - 1) % LH], *row = age[now][y], *down = age[now][(y + 1) % LH];
                for (int x = 0; x < LW; x++) {
                    int l = x ? x - 1 : LW - 1, r = x < LW - 1 ? x + 1 : 0;
                    int n = !!up[l] + !!up[x] + !!up[r] + !!row[l] + !!row[r] + !!down[l] + !!down[x] + !!down[r];
                    uint8_t a = row[x];
                    uint8_t next = n == 3 || (a && n == 2) ? (a < 250 ? a + 1 : a) : 0;
                    age[!now][y][x] = next;
                    // Newborn cells are yellow, old ones settle into green
                    win_fill(w, x * 4, y * 4, 3, 3, !next ? NIGHT : next < 3 ? YELLOW : next < 12 ? 0x9CCB3B : GREEN);
                }
            }
            now = !now;
            win_present(w);
            proc_sleep(60);
        }
    }
}

/* ---------- donut: a torus from points, a depth buffer and no floating point ---------- */

#define DW 158
#define DH 144

void donut_main() {
    static const uint32_t shades[] = { 0x3A1024, 0x6B1D3F, 0xA32C5C, 0xD9437E, PINK, 0xFF9CC4, 0xFFD0E2 };
    static int32_t depth[DH][DW];
    static uint8_t shade[DH][DW];
    window *w = &donut_window;
    win_open(w);
    for (int a = 0, b = 0;; a += 9, b += 5) {
        for (int y = 0; y < DH; y++) for (int x = 0; x < DW; x++) depth[y][x] = 0, shade[y][x] = 0;
        int ca = icos(a), sa = isin(a), cb = icos(b), sb = isin(b);
        for (int theta = 0; theta < 1024; theta += 9) {
            int ct = icos(theta), st = isin(theta);
            int ring = (2 << 14) + ct; // Distance of this point from the axis
            for (int phi = 0; phi < 1024; phi += 3) {
                int cp = icos(phi), sp = isin(phi);
                int rs = (ring * (int64_t)sp) >> 14, rc = (ring * (int64_t)cp) >> 14;
                int x = ((int64_t)rc * cb + ((int64_t)rs * sa >> 14) * sb - ((int64_t)st * ca >> 14) * sb) >> 14;
                int y = ((int64_t)rc * sb - ((int64_t)rs * sa >> 14) * cb + ((int64_t)st * ca >> 14) * cb) >> 14;
                int z = (8 << 14) + (int)(((int64_t)ca * rs + (int64_t)st * sa) >> 14);
                int near = (1 << 28) / z; // 1 / z, 14 bits
                int px = DW / 2 + (((int64_t)x * near >> 14) * 174 >> 14), py = DH / 2 - (((int64_t)y * near >> 14) * 174 >> 14);
                if (px < 0 || py < 0 || px >= DW - 1 || py >= DH - 1) continue;
                int ct_sp = ct * sp >> 14;
                int light = (((cp * ct >> 14) * sb) - ct_sp * ca - st * sa + ((st * ca >> 14) - (ct_sp * sa >> 14)) * cb) >> 14;
                int s = 24 + (light + 6000) / 400; // 1 is the darkest, 96 the brightest
                s = light < -6000 ? 24 + (light + 6000) / 600 : s; s = s < 4 ? 4 : s > 96 ? 96 : s;
                for (int i = 0; i < 4; i++) { // Cover the neighbours too, or the far side shines through between points
                    int32_t *d = &depth[py + i / 2][px + i % 2];
                    if (near > *d) *d = near, shade[py + i / 2][px + i % 2] = s;
                }
            }
        }
        for (int y = 1; y < DH - 1; y++) for (int x = 1; x < DW - 1; x++) {
            int s = shade[y][x], l = shade[y][x - 1], r = shade[y][x + 1], u = shade[y - 1][x], d = shade[y + 1][x];
            if (l && r && u && d) { // Inside: the middle of the four neighbours removes the last gaps
                int low = l, high = l;
                if (r < low) low = r; if (r > high) high = r;
                if (u < low) low = u; if (u > high) high = u;
                if (d < low) low = d; if (d > high) high = d;
                s = (l + r + u + d - low - high) / 2;
            }
            uint32_t c = NIGHT;
            if (s) { // Blend between two neighbouring shades
                uint32_t a = shades[(s - 1) / 16], b = shades[(s - 1) / 16 + 1], t = (s - 1) % 16;
                c = (((a & 0xFF00FF) * (16 - t) + (b & 0xFF00FF) * t) >> 4 & 0xFF00FF) | (((a & 0xFF00) * (16 - t) + (b & 0xFF00) * t) >> 4 & 0xFF00);
            }
            win_fill(w, x * 2, y * 2, 2, 2, c);
        }
        win_present(w);
        proc_sleep(50);
    }
}

/* ---------- primes: a process that never sleeps ---------- */

void primes_main() {
    volatile uint64_t found = 0;
    for (uint64_t n = 2;; n++) {
        bool prime = true;
        for (uint64_t d = 2; d * d <= n; d++) if (n % d == 0) { prime = false; break; }
        if (prime) found++;
    }
}

/* ---------- ps: who is using the CPU ---------- */

void monitor_main() {
    static const uint32_t colors[] = { DIM, YELLOW, ORANGE, GREEN, PINK, BLUE };
    uint64_t before[MAX_PROCS], last = cpu_ticks(), last_switches = switch_count(), last_interrupts = irq_count();
    window *w = &monitor_window;
    for (int i = 0; i < MAX_PROCS; i++) before[i] = processes[i].runtime;
    win_open(w);
    win_open(&bar);
    for (;;) {
        proc_sleep(500);
        uint64_t now = cpu_ticks(), span = now - last, switches = switch_count(), interrupts = irq_count();
        win_fill(w, 0, 0, w->w, w->h, NIGHT);
        int y = 8;
        for (int i = 0; i < MAX_PROCS; i++) {
            process_t *p = &processes[i];
            uint64_t spent = p->runtime >= before[i] ? p->runtime - before[i] : 0;
            before[i] = p->runtime;
            if (p->state == UNUSED || y > 270) continue;
            uint32_t percent = spent * 100 / span, c = colors[i < 6 ? i : 1 + i % 5];
            if (percent > 100) percent = 100;
            win_print(w, 6, y, 2, c, "%i %s", i, (uint64_t)p->name);
            win_fill(w, 152, y + 5, 80, 6, 0x24262C); win_fill(w, 152, y + 5, percent * 80 / 100 + 1, 6, c);
            win_print(w, 268 - (percent > 99 ? 16 : 0), y, 2, c, percent < 10 ? " %i%" : "%i%", percent);
            y += 26;
        }
        win_print(w, 6, 308, 1, PAPER, "%i context switches per second", (switches - last_switches) * 1000 / (span / ticks_per_ms()));
        win_print(w, 6, 324, 1, PAPER, "%i interrupts per second", (interrupts - last_interrupts) * 1000 / (span / ticks_per_ms()));
        win_print(w, 6, 340, 1, PAPER, "%i KB of kernel heap in use", palloc_used() / 1024);
        win_present(w);

        win_fill(&bar, 0, 0, bar.w, bar.h, NIGHT);
        win_text(&bar, 12, 4, "Craybond OS", 2, ORANGE);
        win_print(&bar, 720, 4, 2, PAPER, "up %i seconds", uptime_ms() / 1000);
        win_present(&bar);
        last = now, last_switches = switches, last_interrupts = interrupts;
    }
}

/* ---------- starting them ---------- */

const program programs[] = {
    { "crayon", "gear wheel curves", crayon_main },
    { "life", "Conway's game of life", life_main },
    { "donut", "a torus without floats", donut_main },
    { "ps", "who uses the CPU", monitor_main },
    { "primes", "never sleeps, watch ps", primes_main },
    { 0, 0, 0 },
};

uint64_t start_program(const char *name) {
    for (const program *p = programs; p->name; p++) {
        if (strcmp(p->name, name) != 0) continue;
        if (p->main != primes_main) // One window each, so one process each
            for (int i = 1; i < MAX_PROCS; i++)
                if (processes[i].state != UNUSED && processes[i].name == p->name) return 0;
        uint64_t flags = irq_save();
        process_t *proc = create_kernel_process(p->main, 0);
        if (proc) proc->name = p->name;
        irq_restore(flags);
        return proc ? proc->id : 0;
    }
    return 0;
}

void desktop_main() {
    gpu_clear(NIGHT);
    current_process()->name = "shell";
    start_program("crayon");
    start_program("life");
    start_program("donut");
    start_program("ps");
    shell_main();
}
