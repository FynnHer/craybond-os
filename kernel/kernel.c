/*
kernel/kernel.c
This is the main kernel file that initializes various subsystems such as UART, GPU, exceptions,
interrupts, timer, and memory management unit (MMU). It serves as the entry point for the kernel.
*/
#include "console/kio.h"
#include "console/serial/uart.h"
#include "graph/graphics.h"
#include "pci.h"
#include "kstring.h"
#include "console/kconsole/kconsole.h"
#include "mmu.h"
#include "exception_handler.h"
#include "ram_e.h"
#include "dtb.h"
#include "gic.h"
#include "process/scheduler.h"
#include "default_process.h"
#include "filesystem/disk.h"
#include "kernel_processes/bootscreen.h"

void kernel_main() {

    enable_uart();

    kprintf("Initializing kernel...");

    kprintf("Reading device tree %h", get_total_ram());

    kprintf("UART output enabled");

    size screen_size = {1024,768};

    kprintf("Preparing for draw");

    gpu_init(screen_size);

    kprintf("GPU initialized");

    kprintf("Device initialization finished");

    set_exception_vectors();

    kprintf("Exception vectors set");

    kprintf("Interrupts init");
    gic_init();

    kprintf("Initializing disk...");
    init_disk();

    mmu_enable_verbose();
    mmu_init();
    kprintf("MMU Mapped");

    kprintf("Kernel initialized successfully!");

    kprintf("Preparing user memory...");

    kprintf("There's %h memory for user processes", get_total_user_ram());

    kprintf("Starting default process");

    start_idle(); // Process 0, runs when nobody else wants to
    start_bootscreen(); // Process 1, becomes the shell

    kprintf("Starting scheduler");

    start_scheduler();

    kprintf_raw("Error: Kernel did not activate any process");
}