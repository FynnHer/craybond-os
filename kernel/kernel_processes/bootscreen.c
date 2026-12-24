/*
kernel/kernel_processes/bootscreen.c
This file implements a simple bootscreen process that displays graphics on the screen.
It initializes a bootscreen process that runs in the kernel, drawing graphics
to the framebuffer in a loop with a delay.
*/
#include "bootscreen.h"
#include "process/kprocess_loader.h"
#include "console/kio.h"
#include "graph/graphics.h"
#include "kstring.h"
#include "ram_e.h"
#include "process/scheduler.h"
#include "desktop/desktop.h"
#include "desktop/window.h"
#include "gic.h"

__attribute__((section(".text.kbootscreen")))
static void boot_draw_name(point middle, int yoffset, uint64_t percent) {
    uint64_t flags = irq_save();
    kstring s = string_format("Craybond OS - Crayons are for losers - %i%", percent);
    irq_restore(flags);
    int scale = 2;
    uint32_t char_size = gpu_get_char_size(scale);
    int xo = middle.x - (s.length / 2) * char_size;
    int yo = middle.y + yoffset;
    gpu_fill_rect((rect){{xo, yo}, {char_size * s.length, char_size}}, 0x0);
    gpu_draw_string(s, (point){xo, yo}, scale, 0xFFFFFF);
    flags = irq_save();
    temp_free(s.data, 256);
    irq_restore(flags);
}

__attribute__((section(".text.kbootscreen"))) // Code section for bootscreen process
void bootscreen() {
    /*
    Draws the C with a crayon, clockwise from the top right, while the percentage counts up.
    Then this process starts the desktop and turns into the shell.
    */
    disable_visual();
    gpu_clear(0);
    size screen_size = gpu_get_screen_size();
    point middle = {screen_size.width / 2, screen_size.height / 2 - 30};

    // Fixed point (scale 1 << 16), because the kernel does not use the floating point unit.
    // Start at -45 degrees. Every step turns the point by 1.5 degrees, 180 steps make 270 degrees.
    int radius = screen_size.height / 4;
    int64_t x = (int64_t)radius * 46341, y = (int64_t)radius * -46341;
    const int64_t cos_step = 65514, sin_step = 1716;

    for (int i = 0; i <= 180; i++) {
        point tip = {middle.x + (x >> 16), middle.y + (y >> 16)};
        int thickness = 9;
        for (int bx = -thickness; bx <= thickness; bx++)
            for (int by = -thickness; by <= thickness; by++) {
                point p = {tip.x + bx, tip.y + by};
                // Leave some paper showing, that is what makes it wax
                if (bx * bx + by * by <= thickness * thickness && hash(p.x, p.y) % 9 > 1) gpu_draw_pixel(p, 0xFF4500);
            }
        int64_t next_x = (x * cos_step + y * sin_step) >> 16;
        y = (y * cos_step - x * sin_step) >> 16;
        x = next_x;
        if (i % 3 == 0) boot_draw_name(middle, screen_size.height / 3 + 20, i * 100 / 180);
        proc_sleep(14);
    }
    proc_sleep(500);

    if (gpu_framebuffer()) desktop_main();
    kprintf("The desktop needs a RAM framebuffer (-device ramfb)");
}

void start_bootscreen() {
    /*
    This function starts the bootscreen process by creating a kernel process
    that runs the bootscreen function. It uses the kernel process loader to
    create the process with a specified stack size.
    Example usage: start_bootscreen(); would initialize and run the bootscreen process.
    */

    extern uint8_t kbootscreen_start;
    extern uint8_t kbootscreen_end;
    // extern uint8_t kbootscreen_rodata_start;
    // extern uint8_t kbootscreen_rodata_end;
    process_t *proc = create_kernel_process(bootscreen,
        (uint64_t)&kbootscreen_end - (uint64_t)&kbootscreen_start/*,
        (uint64_t)&kbootscreen_start, (void*)0x0, 0*/);
    if (proc) proc->name = "boot";
}