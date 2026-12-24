#pragma once

#include "types.h"

#define GICD_BASE 0x08000000
#define GICC_BASE 0x08010000

void gic_init();
void timer_init(uint64_t msecs);
void disable_interrupt();
void enable_interrupt();
uint64_t irq_save();
void irq_restore(uint64_t flags);
uint64_t irq_count();