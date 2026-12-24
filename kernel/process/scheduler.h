#pragma once

#include "types.h"
#include "process.h"

#define MAX_PROCS 16

#ifdef __cplusplus
extern "C" {
#endif

extern process_t processes[MAX_PROCS];

uint64_t schedule(uint64_t frame);
void start_scheduler();
void start_idle();
process_t* init_process();
process_t* current_process();

void proc_block(uint64_t msecs);
void proc_wake(process_t *proc);
void proc_sleep(uint64_t msecs);
void proc_exit();
bool proc_kill(uint64_t id);

uint64_t cpu_ticks();
uint64_t ticks_per_ms();
uint64_t uptime_ms();
uint64_t switch_count();

#ifdef __cplusplus
}
#endif
