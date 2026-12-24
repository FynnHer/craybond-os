# TODO: make Craybond usable on the website

The website boots the real compiled kernel in a small AArch64 machine in the browser.
Goal: a visitor clicks the screen, types, and something fun answers.
Work top to bottom. Each milestone ends with something a visitor can see.
Sizes: S = an evening, M = a few evenings, L = longer. Line numbers are from commit a03b0e1.

Status, December 2026: the ticked items are done in the demo build on this branch (`kernel/desktop/`, plus changes in the
scheduler, exceptions, UART and boot screen). It was built with clang at `-O2` and tested in the browser machine only.
The Makefile now says `-O2` as well, but GCC and QEMU have not been tried yet, so do that before merging.

## 1. Make it correct

- [x] **S: 64-bit shifts in the page attributes** (`kernel/mmu.c:63`, `:116`)
  `0 << 54` shifts an `int`, which is undefined. GCC lets it pass, clang builds garbage attributes and loops on exceptions. Give the operands the type of the result.
  Done: clang build boots without the website script printing its "patched" note.
- [x] **M: save registers in assembly, before any C runs** (`kernel/exception_vectors_as.S:33-41`, `kernel/gic.c:89-97`)
  The IRQ stub parks `x0`, `sp`, `spsr` and others in `x10`-`x15`, then calls C, which may overwrite them. At `-O2` the saved SPSR becomes `0x120` and the process resumes in EL0 and faults.
  Idea: the vector stub stores the whole register frame itself and hands C a pointer to it.
  Done: `-O2` build reaches the blue screen with no `EXCEPTION` on serial.
- [x] **S: restore every register** (`kernel/process/context_switch.S:39-74`)
  `x29` gets overwritten with `sp` (line 63) and `x10`-`x15` do not survive a switch. Fix together with the item above.
  Done: a test process that fills all registers with a pattern still sees it after many ticks.
- [x] **S: printing must not turn interrupts on** (`kernel/console/serial/uart.c:47-56`, `:66-78`, `kernel/console/kio.c:38-40`)
  They always call `enable_interrupt()`, so printing inside a panic or a handler lets the timer in. Save DAIF, mask, restore what was there.
  Done: nothing interrupts a panic.
- [x] **S: `dtb_scan` reads the header pointer before it is set** (`kernel/dtb.c:95`, first use via `kernel/kernel.c:28`)
  At `-O0` the log says `0x0 memory` and `0xFFFFFFFFBDA00000 memory for user processes`. It also reads address 0.
  Done: the first boot lines show the real size and start.
- [x] **S: skip properties of nodes you are not looking for** (`kernel/dtb.c:115`)
  Their payload is read as tokens, so a scan can derail on data. Every `FDT_PROP` must advance by its length.
  Done: the virtio disk is found even if memory is not the first node.
- [x] **S: no disk must not map page 0** (`kernel/mmu.c:156-160`)
  With address and size 0 the loop maps address 0, so a null pointer no longer faults.
  Done: with no disk, reading `*(int*)0` panics.
- [ ] **S: MMU details** (`kernel/mmu.c:38`, `:69`, `:112`, `:227`)
  The first index is `va >> 39`, not 37. "Shared: Read-Only" uses AP `0b10`, which EL0 cannot read. Line 177's comment says instruction cache but bit 19 is WXN.
  Done: check against the Arm descriptor tables, then boot in QEMU (the browser machine ignores permissions).
- [ ] **S: C++ global constructors never run** (`kernel/console/kconsole/kconsole.cpp:12`, `kernel/boot.s`)
  `kconsole`'s constructor is never called. It works by luck of zeroed memory. Run `.init_array` or drop the constructor, and zero `.bss` in `boot.s` while there.
  Done: a global with a non-zero constructor value prints correctly.
- [ ] **S: small ones**
  Missing returns (`kernel/dtb.c:59`, `:85`, `kernel/graph/graphics.c:199`), `permission` possibly unset (`mmu.c:113`), comma instead of `&&` (`kernel/ram_e.c:225`), missing `break` (`graphics.c:84`), `init_process()` can return 0 and is not checked (`kernel/process/kprocess_loader.c:19`), the DMA wait reads a non-volatile field (`kernel/fw/fw_cfg.c:64`).
- [ ] **M: clean with GCC and clang, `-O0` and `-O2`, no warnings**
  Each optimiser finds different undefined behaviour. Add `CC`/`ARCH` overrides to the Makefiles so both are one command.
  Done: four builds, zero warnings, same blue screen.

**Visible:** the log on the website shows true numbers.

## 2. Fast and honest boot screen

- [x] **S: draw the caption once per step** (`kernel/kernel_processes/bootscreen.c:129`)
  `boot_draw_name` sits inside the brush loop, so it redraws 121 times per step. Boot takes 0.16 billion instructions, the loading screen about 10.4 billion, roughly a minute in the browser.
  Done: the crayon C forms in a few seconds.
- [x] **S: a delay that waits** (`bootscreen.c:147`, `:152`)
  `k > 500000` never runs and the `int` loop to 100000000000 never ends. Wait on `cntpct_el0` instead of counting.
  Done: same animation speed at `-O0` and `-O2`.
- [x] **M: the percentage means something** (`bootscreen.c:140-144`, `kernel/kernel.c:20-70`)
  Count finished init steps and show their names.
  Done: the bar ends at 100 and then the next thing starts.
- [x] **S: keep the joke**
  `panic_with_info("Failed to load", 0x12345)` and "CRAYON NOT CRAYING" are on purpose and the website celebrates them. Move it, do not delete it: a `panic` command, or a rare unlucky boot.
  Done: a visitor can still reach the blue screen.
- [ ] **S: quieter, cheaper console** (`kernel/kernel.c:52`, `kernel/console/kconsole/kconsole.cpp:88-99`)
  Verbose MMU logging fills the screen and every scroll redraws all of it. Log to serial only, or move pixel rows up instead of redrawing text.
  Done: scrolling is not noticeable.
- [ ] **S: panic stops the CPU** (`kernel/exception_handler.c:73`, `:90`)
  Mask interrupts, then loop on `wfi`, so the visitor's fan stays quiet.

**Visible:** a real boot screen that finishes.

## 3. Keyboard input

- [x] **S: route the UART interrupt** (`kernel/gic.c:19-42`)
  The UART is interrupt id 33 (SPI 1). Enable it in the distributor like id 30. It sits in the second enable register.
- [x] **M: PL011 receive** (`kernel/console/serial/uart.c:23-39`, `kernel/gic.c:89-104`)
  Set the RX bit in UARTIMSC. In the handler read UARTDR while UARTFR says not empty, put bytes in a ring buffer, clear with UARTICR, write EOI. Also EOI ids you do not know.
  Done: typed characters echo on screen and serial.
- [x] **M: line editing** (new file under `kernel/console/`)
  Collect until Enter, handle Backspace (`0x08` and `0x7F`), ignore other control bytes, limit the length, draw a cursor.
  Done: you can type, fix a typo and press Enter.

**Visible:** the visitor types and the screen answers.

## 4. A tiny shell

- [x] **M: prompt and command table** (new `kernel/shell/`)
  One table of name, help text and function. A `shell` kernel process replaces `start_bootscreen()` once booting is done (`kernel/kernel.c:66`).
  Done: `help` lists everything, unknown words get a friendly answer.
- [x] **S: `ps`, `mem`, `uptime`**
  `ps` reads `processes[]` (`kernel/process/scheduler.c:13`). `mem` needs how far the allocators got (`kernel/ram_e.c:118`, `:182`). `uptime` is `cntpct_el0 / cntfrq_el0`.
  Done: numbers change when you start something.
- [x] **S: `crayon`, `clear`, `about`, `panic`**
  `crayon` runs the boot drawing again, `panic` is the joke from milestone 2.

**Visible:** a shell a visitor can play with.

## 5. Processes you can see

- [x] **M: unmask interrupts in processes** (`kernel/process/kprocess_loader.c:31`)
  `0x3C5` masks IRQs, so the timer never preempts. Needs milestone 1's register saving first. Then lock what is shared (console, allocators).
  Done: two processes print interleaved.
- [x] **M: states, sleep, exit, kill** (`kernel/process/scheduler.c:25-44`, `shared/process.h`)
  Use `BLOCKED` for sleeping and waiting on keys, add an idle process that does `wfi`, reuse free slots (`MAX_PROCS` is 16).
  Done: an idle shell uses almost no host CPU.
- [ ] **S: two crayons at once** (five programs already run side by side in windows, `race` is still missing)
  Two processes drawing in two colours in two halves of the screen, started by a `race` command.
  Done: they visibly draw together and `ps` shows both.

**Visible:** multitasking you can watch.

## 6. One or two programs

- [ ] **M: paint with crayons**
  Arrow keys move (they arrive as `ESC [ A` to `D`), number keys pick a colour, `q` quits.
- [x] **M: snake**
  You already wrote one in C in `projects_in_c`. Swap its input for your ring buffer and its drawing for `gpu_fill_rect`, and time steps with the counter.
  Done: `snake` starts from the shell and `q` returns to it.

**Visible:** a reason to stay on the page.

## Later, if it is still fun

- [ ] **L: virtio-blk driver.** The machine only answers the device id today, so it needs work on both sides.
- [ ] **M: a small filesystem** (flat, read-only first). `ls`, `cat`.
- [ ] **L: real EL0 programs.** Fix `sync_el0_handler_c` (`kernel/process/syscall.c:14`): a C function straight in the vector saves no registers. Retest `shared/process_loader.c`.
- [ ] **L: virtio-gpu in the browser.** Only useful for learning. ramfb already works.

## What the browser machine supports

| Thing | Address | IRQ | Notes |
|---|---|---|---|
| RAM, 64 MB | `0x40000000` | | device tree at the start, kernel at `0x41000000` |
| PL011 UART | `0x09000000` | 33 (SPI 1) | DR, FR (RXFE, RXFF, TXFE), IMSC, RIS, MIS, ICR; RX bits 4 and 6 |
| GICv2 distributor | `0x08000000` | | CTLR, ISENABLER0/1, ICENABLER0/1; priority and target writes ignored |
| GICv2 CPU interface | `0x08010000` | | CTLR, IAR, EOIR; no new IRQ until you EOI |
| EL1 physical timer | system registers | 30 | 62.5 MHz; use `cntpct_el0`, not `cntvct_el0` |
| fw_cfg | `0x09020000` | | DMA interface only; one file, `etc/ramfb` |
| ramfb | in your RAM | | 32-bit XRGB, any size that fits |
| PCI config space | `0x4010000000` | | empty, reads all ones |
| virtio-mmio | `0x0a003e00` | none | magic and device id 2, nothing behind it |

Not there: FP and SIMD (build with `-mgeneral-regs-only`), a second core, a virtio transport,
memory permission checks (test those in QEMU), and any other device or system register.
Time follows executed instructions, so `uptime` is machine time, not wall clock.
After writing code into memory run `ic iallu`, as on real hardware.

## Updating the website

In the website repo, with this repo next to it:

```bash
tools/build-kernel.sh            # or: tools/build-kernel.sh path/to/craybond-os
```

It builds with clang, boots the result and only then replaces `assets/kernel/`. Commit and push the website after.
Keep printing `Kernel initialized successfully!` on serial and keep `kernel/boot.s`; the script checks for both.
Only `kernel/` and `shared/` are compiled.
