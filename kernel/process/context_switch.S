// Interrupts save every register of the running process on its stack, before any C code can touch them.
// C gets the address of that frame and returns the frame to continue with. Returning a different one
// is the whole context switch.
//
// Frame: x0-x30, elr, spsr, sp_el0 = 34 * 8 = 272 bytes. scheduler.c builds the same layout for new processes.

.global irq_el1_asm_handler
irq_el1_asm_handler:
    sub sp, sp, #272
    stp x0, x1, [sp, #(16 * 0)]
    stp x2, x3, [sp, #(16 * 1)]
    stp x4, x5, [sp, #(16 * 2)]
    stp x6, x7, [sp, #(16 * 3)]
    stp x8, x9, [sp, #(16 * 4)]
    stp x10, x11, [sp, #(16 * 5)]
    stp x12, x13, [sp, #(16 * 6)]
    stp x14, x15, [sp, #(16 * 7)]
    stp x16, x17, [sp, #(16 * 8)]
    stp x18, x19, [sp, #(16 * 9)]
    stp x20, x21, [sp, #(16 * 10)]
    stp x22, x23, [sp, #(16 * 11)]
    stp x24, x25, [sp, #(16 * 12)]
    stp x26, x27, [sp, #(16 * 13)]
    stp x28, x29, [sp, #(16 * 14)]
    mrs x1, elr_el1
    mrs x2, spsr_el1
    mrs x3, sp_el0
    stp x30, x1, [sp, #(16 * 15)]
    stp x2, x3, [sp, #(16 * 16)]

    mov x0, sp
    bl irq_el1_handler

.global enter_frame     // void enter_frame(uint64_t frame), does not return
enter_frame:
    mov sp, x0
    ldp x30, x1, [sp, #(16 * 15)]
    ldp x2, x3, [sp, #(16 * 16)]
    msr elr_el1, x1
    msr spsr_el1, x2
    msr sp_el0, x3
    ldp x0, x1, [sp, #(16 * 0)]
    ldp x2, x3, [sp, #(16 * 1)]
    ldp x4, x5, [sp, #(16 * 2)]
    ldp x6, x7, [sp, #(16 * 3)]
    ldp x8, x9, [sp, #(16 * 4)]
    ldp x10, x11, [sp, #(16 * 5)]
    ldp x12, x13, [sp, #(16 * 6)]
    ldp x14, x15, [sp, #(16 * 7)]
    ldp x16, x17, [sp, #(16 * 8)]
    ldp x18, x19, [sp, #(16 * 9)]
    ldp x20, x21, [sp, #(16 * 10)]
    ldp x22, x23, [sp, #(16 * 11)]
    ldp x24, x25, [sp, #(16 * 12)]
    ldp x26, x27, [sp, #(16 * 13)]
    ldp x28, x29, [sp, #(16 * 14)]
    add sp, sp, #272
    eret
