#pragma once

#include "types.h"

typedef struct {
    const char *name;
    const char *help;
    void (*main)();
} program;

extern const program programs[];

uint64_t start_program(const char *name); // Returns the process id, or 0
void desktop_main();                      // Starts everything and turns into the shell
void shell_main();

void crayon_main();
void life_main();
void donut_main();
void monitor_main();
void primes_main();
void snake_main();
