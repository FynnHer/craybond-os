#pragma once

#include "types.h"

typedef struct {
    uint64_t frame;     // Saved registers, on the stack the process was interrupted on (see context_switch.S)
    uint64_t sp;        // Stack pointer the process starts with
    uint64_t pc;        // Program counter
    uint64_t spsr;      // Saved program status register
    uint64_t id;        // Process ID
    uint64_t stack;     // Bottom of the stack, kept when a slot is reused
    const char *name;
    uint64_t wake;      // Counter value at which a BLOCKED process continues
    uint64_t runtime;   // Counter ticks spent running
    enum { UNUSED, READY, BLOCKED } state; // Process state
} process_t;