/*
kernel/console/serial/uart.c
UART stands for Universal Asynchronous Receiver/Transmitter.
This file contains functions to initialize and use the UART for serial communication.
By writing to and reading from specific memory-mapped registers,
we can send and receive data over a serial interface.
*/
#include "console/serial/uart.h"
#include "ram_e.h"
#include "gic.h"
#include "process/scheduler.h"

#define UART0_DR   (UART0_BASE + 0x00)
#define UART0_FR   (UART0_BASE + 0x18)
#define UART0_IBRD (UART0_BASE + 0x24)
#define UART0_FBRD (UART0_BASE + 0x28)
#define UART0_LCRH (UART0_BASE + 0x2C)
#define UART0_CR   (UART0_BASE + 0x30)
#define UART0_IMSC (UART0_BASE + 0x38)
#define UART0_ICR  (UART0_BASE + 0x44)

#define RX_INTERRUPTS ((1 << 4) | (1 << 6)) // Data arrived, or data has been waiting for a while

static uint8_t rx_buffer[256];
static volatile uint32_t rx_head, rx_tail;
static process_t *reader; // Whoever sleeps in uart_read

uint64_t get_uart_base(){
    return UART0_BASE;
}

void enable_uart() {
  /*
  This function initializes the UART by configuring its baud rate,
  line control settings, and enabling the transmitter and receiver.
  It writes specific values to the UART's memory-mapped registers
  to set it up for serial communication.
  Example usage: enable_uart(); would initialize the UART for use.
  */
  write32(UART0_CR, 0x0); // Disable UART

  write32(UART0_IBRD, 1); // Set integer baud rate divisor
  write32(UART0_FBRD, 40); // Set fractional baud rate divisor

  write32(UART0_LCRH, (1 << 4) | (1 << 5) | (1 << 6)); // 8 bits, no parity, one stop bit, FIFOs enabled

  write32(UART0_CR, (1 << 0) | (1 << 8) | (1 << 9)); // Enable UART, TX and RX
  write32(UART0_IMSC, RX_INTERRUPTS);
}

void uart_raw_putc(const char c) {
  while (read32(UART0_FR) & (1 << 5)); // Wait until TX FIFO is not full
  write32(UART0_DR, c);
}

void uart_putc(const char c) {
  uint64_t flags = irq_save();
  uart_raw_putc(c);
  irq_restore(flags);
}

void uart_puts(const char *s) {
  uint64_t flags = irq_save();
  uart_raw_puts(s);
  irq_restore(flags);
}

void uart_raw_puts(const char *s){
  while (*s != '\0') {
    uart_raw_putc(*s);
    s++;
  }
}

void uart_puthex(uint64_t value) {
  uint64_t flags = irq_save();
  const char hex_chars[] = "0123456789ABCDEF";
  bool started = false;
  uart_raw_putc('0');
  uart_raw_putc('x');
  for (int i = 60; i >= 0; i -= 4) {
    char curr_char = hex_chars[(value >> i) & 0xF];
    if (started || curr_char != '0' || i == 0) {
      started = true;
      uart_raw_putc(curr_char);
    }
  }
  irq_restore(flags);
}

void uart_receive() {
  /*
  Interrupt handler for incoming characters. Moves them from the UART into the ring buffer
  and wakes the process that is waiting for them. A full buffer drops the newest character.
  */
  while (!(read32(UART0_FR) & (1 << 4))) {
    uint8_t c = read32(UART0_DR);
    if (rx_head - rx_tail < sizeof(rx_buffer)) rx_buffer[rx_head++ % sizeof(rx_buffer)] = c;
  }
  write32(UART0_ICR, RX_INTERRUPTS);
  if (reader) proc_wake(reader);
}

int uart_read(uint64_t msecs) {
  /*
  Returns the next received character, or -1 if none arrives within msecs. The process sleeps meanwhile.
  Example usage: int c = uart_read(500);
  */
  uint64_t flags = irq_save();
  if (rx_head == rx_tail) {
    reader = current_process();
    proc_block(msecs);
    reader = 0;
  }
  int c = rx_head == rx_tail ? -1 : rx_buffer[rx_tail++ % sizeof(rx_buffer)];
  irq_restore(flags);
  return c;
}
