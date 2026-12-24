/* 
kernel/gic.c
This file implements the Generic Interrupt Controller (GIC) initialization and interrupt handling.
It sets up the GIC Distributor and CPU Interface, configures the timer interrupt,
and provides functions to enable interrupts and handle IRQ exceptions.
IRQ stands for Interrupt Request.
*/
#include "gic.h"
#include "console/kio.h"
#include "ram_e.h"
#include "process/scheduler.h"
#include "console/serial/uart.h"

#define IRQ_TIMER 30
#define IRQ_UART 33

static uint64_t _msecs;

static uint64_t interrupts;

void gic_init() {
    /*
    Initialize the GIC Distributor and CPU Interface by disabling them,
    configuring the timer interrupt, and then enabling them.

    GICD - GIC Distributor -> This component is responsible for receiving interrupts from peripherals
    GICC - GIC CPU Interface -> This component is responsible for delivering interrupts to the CPU cores

    */

    write8(GICD_BASE, 0); // Disable Distributor
    write8(GICC_BASE, 0); // Disable CPU Interface

    uint32_t flag = read32(GICD_BASE + 0x100 + (IRQ_TIMER / 32) * 4); // Read current enable state
    write32(GICD_BASE + 0x100 + (IRQ_TIMER / 32) * 4, flag | (1 << (IRQ_TIMER % 32))); // Enable timer interrupt
    write32(GICD_BASE + 0x800 + (IRQ_TIMER / 4) * 4, 1 << ((IRQ_TIMER % 4) * 8)); // Target CPU 0
    write32(GICD_BASE + 0x400 + (IRQ_TIMER / 4) * 4, 0); // Priority 0

    // The UART is a shared peripheral interrupt, so it sits in the second enable register
    write32(GICD_BASE + 0x100 + (IRQ_UART / 32) * 4, 1 << (IRQ_UART % 32));
    write8(GICD_BASE + 0x800 + IRQ_UART, 1);
    write8(GICD_BASE + 0x400 + IRQ_UART, 0);

    write16(GICC_BASE + 0x004, 0xF0); // Priority mask register

    write8(GICC_BASE, 1); // Enable CPU Interface
    write8(GICD_BASE, 1); // Enable Distributor

    kprintf("[GIC INIT] GIC Initialized\n");
}

void timer_reset() {
    /*
    Reset the timer interval based on the configured seconds.
    */
    uint64_t freq;
    asm volatile ("mrs %0, cntfrq_el0" : "=r"(freq));
    uint64_t interval = (freq * _msecs) / 1000;
    asm volatile ("msr cntp_tval_el0, %0" :: "r"(interval));
}

void timer_enable() {
    /*
    Enable the physical timer by setting the appropriate control bits.
    */
    uint64_t val = 1;
    asm volatile ("msr cntp_ctl_el0, %0" :: "r"(val));
    asm volatile ("msr cntkctl_el1, %0" :: "r"(val));
}

void timer_init(uint64_t msecs) {
    /*
    Initialize the timer with the specified interval in seconds.
    */
    _msecs = msecs;
    timer_reset();
    timer_enable();
}

void enable_interrupt() {
    /*
    Enable global interrupts by clearing the interrupt mask.
    */
    asm volatile ("msr daifclr, #2"); // Enable IRQs
    asm volatile ("isb");
}

void disable_interrupt() {
    /*
    Disable global interrupts by setting the interrupt mask.
    */
    asm volatile ("msr daifset, #2"); // Disable IRQs
    asm volatile ("isb");
}

uint64_t irq_save() {
    /*
    Mask interrupts and return the previous state, so code that needs them off
    can be called from code that already has them off.
    Example usage: uint64_t f = irq_save(); ...; irq_restore(f);
    */
    uint64_t flags;
    asm volatile ("mrs %0, daif" : "=r"(flags));
    disable_interrupt();
    return flags;
}

void irq_restore(uint64_t flags) {
    asm volatile ("msr daif, %0" :: "r"(flags));
    asm volatile ("isb");
}

uint64_t irq_count() {
    return interrupts;
}

uint64_t irq_el1_handler(uint64_t frame) {
    /*
    Called by irq_el1_asm_handler with the saved registers of the interrupted process.
    Returns the saved registers of the process to continue with, which may be another one.
    */
    uint32_t irq = read32(GICC_BASE + 0xC);
    if (irq >= 1020) return frame; // Spurious, nothing to acknowledge
    interrupts++;

    if (irq == IRQ_TIMER) timer_reset();
    else if (irq == IRQ_UART) uart_receive();

    write32(GICC_BASE + 0x10, irq); // End of Interrupt
    return schedule(frame);
}
