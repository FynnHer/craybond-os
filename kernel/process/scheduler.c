/*
kernel/process/scheduler.c
Preemptive round-robin scheduler. The timer interrupts the running process every few milliseconds
and schedule() picks the next one that is ready. Processes that wait for time or input are BLOCKED
and cost nothing. Process 0 only waits for interrupts and runs when nobody else can.
*/
#include "scheduler.h"
#include "console/kio.h"
#include "ram_e.h"
#include "gic.h"
#include "kprocess_loader.h"

#define TIME_SLICE_MS 2

extern void enter_frame(uint64_t frame);

process_t processes[MAX_PROCS];
static int current_proc = 0;
static uint64_t slice_start;
static uint64_t switches;

uint64_t cpu_ticks() {
    uint64_t t;
    asm volatile ("isb\n mrs %0, cntpct_el0" : "=r"(t));
    return t;
}

uint64_t ticks_per_ms() {
    uint64_t freq;
    asm volatile ("mrs %0, cntfrq_el0" : "=r"(freq));
    return freq / 1000;
}

uint64_t uptime_ms() { return cpu_ticks() / ticks_per_ms(); }
uint64_t switch_count() { return switches; }
process_t* current_process() { return &processes[current_proc]; }

static void build_frame(process_t *proc) {
    /*
    Prepares the registers a process starts with, in the layout context_switch.S restores.
    A kernel process runs on the stack the frame lies on. A user process has its stack in sp_el0
    and needs a second one for the time it spends in the kernel.
    */
    bool user = (proc->spsr & 0xF) == 0;
    uint64_t top = user ? palloc(0x1000) + 0x1000 : proc->sp;
    uint64_t *f = (uint64_t*)(top - 272);
    for (int i = 0; i < 34; i++) f[i] = 0;
    f[30] = user ? 0 : (uint64_t)proc_exit; // Returning from the main function ends the process
    f[31] = proc->pc;
    f[32] = proc->spsr;
    f[33] = user ? proc->sp : 0;
    proc->frame = (uint64_t)f;
}

uint64_t schedule(uint64_t frame) {
    /*
    Runs inside the interrupt handler. Puts the interrupted process away, wakes sleepers whose time
    has come and returns the saved registers of the next process.
    */
    uint64_t now = cpu_ticks();
    processes[current_proc].runtime += now - slice_start;
    processes[current_proc].frame = frame;
    slice_start = now;

    for (int i = 0; i < MAX_PROCS; i++)
        if (processes[i].state == BLOCKED && now >= processes[i].wake) processes[i].state = READY;

    int next = 0; // Idle, unless somebody else is ready
    for (int i = 1; i <= MAX_PROCS; i++) {
        int candidate = (current_proc + i) % MAX_PROCS;
        if (candidate && processes[candidate].state == READY) { next = candidate; break; }
    }
    if (next != current_proc) switches++;
    current_proc = next;
    if (!processes[next].frame) build_frame(&processes[next]);
    return processes[next].frame;
}

void start_scheduler() {
    /*
    Starts the timer and jumps into process 0. The first tick hands over to the others.
    Does not return.
    */
    disable_interrupt();
    slice_start = cpu_ticks();
    build_frame(&processes[0]);
    timer_init(TIME_SLICE_MS);
    enter_frame(processes[0].frame);
}

static void idle() {
    while (1) asm volatile ("wfi");
}

void start_idle() {
    create_kernel_process(idle, 0)->name = "idle";
}

process_t* init_process() {
    /*
    Finds a free slot. It stays UNUSED, so the scheduler ignores it, until the caller sets it READY.
    */
    for (int i = 0; i < MAX_PROCS; i++) {
        process_t *proc = &processes[i];
        if (proc->state != UNUSED) continue;
        proc->id = i;
        proc->frame = 0;
        proc->runtime = 0;
        proc->name = "?";
        return proc;
    }
    return 0;
}

void proc_block(uint64_t msecs) {
    /*
    Puts the running process to sleep until proc_wake is called or the time is up.
    Setting the timer to zero makes the interrupt, and with it the switch, happen right away.
    */
    uint64_t flags = irq_save();
    process_t *self = current_process();
    self->wake = cpu_ticks() + msecs * ticks_per_ms();
    self->state = BLOCKED;
    asm volatile ("msr cntp_tval_el0, xzr\n isb");
    enable_interrupt();
    while (*(volatile int*)&self->state == BLOCKED) asm volatile ("wfi");
    irq_restore(flags);
}

void proc_wake(process_t *proc) {
    if (proc->state == BLOCKED) proc->state = READY;
}

void proc_sleep(uint64_t msecs) { proc_block(msecs); }

void proc_exit() {
    disable_interrupt();
    current_process()->state = UNUSED;
    asm volatile ("msr cntp_tval_el0, xzr\n isb");
    enable_interrupt();
    while (1) asm volatile ("wfi");
}

bool proc_kill(uint64_t id) {
    /*
    Ends another process. Its slot and stack are free for the next one.
    */
    if (id == 0 || id >= MAX_PROCS || processes[id].state == UNUSED) return false;
    if (id == current_process()->id) proc_exit();
    processes[id].state = UNUSED;
    return true;
}
