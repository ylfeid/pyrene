// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include "io.h"
#include "pl011.h"

#define UART_DR     0x00
#define UART_FR     0x18
#define UART_LCRH   0x2c
#define UART_CR     0x30
#define UART_IMSC   0x38
#define UART_ICR    0x44

#define FR_BUSY     (1u << 3)
#define FR_RXFE     (1u << 4)
#define FR_TXFF     (1u << 5)

#define LCRH_FEN    (1u << 4)
#define LCRH_WLEN8  (3u << 5)

#define CR_UARTEN   (1u << 0)
#define CR_TXE      (1u << 8)
#define CR_RXE      (1u << 9)

#define INT_RX      (1u << 4)
#define INT_RT      (1u << 6)

static uintptr_t uart_base;

void pl011_init(uintptr_t base)
{
    uart_base = base;

    while (mmio_read32(base + UART_FR) & FR_BUSY)
        ;

    mmio_write32(base + UART_CR, 0);
    mmio_write32(base + UART_LCRH, 0);
    mmio_write32(base + UART_LCRH, LCRH_WLEN8 | LCRH_FEN);
    mmio_write32(base + UART_CR, CR_UARTEN | CR_TXE | CR_RXE);
}

void pl011_putc(char c)
{
    while (mmio_read32(uart_base + UART_FR) & FR_TXFF)
        ;
    mmio_write32(uart_base + UART_DR, (uint32_t)c);
}
/* Returns the next received byte, or -1 if none is waiting. */
int pl011_getc(void)
{
    if (mmio_read32(uart_base + UART_FR) & FR_RXFE)
        return -1;
    return (int)(mmio_read32(uart_base + UART_DR) & 0xff);
}

/* Interrupt when the receive fifo fills past its level or goes quiet. */
void pl011_enable_rx_irq(void)
{
    mmio_write32(uart_base + UART_ICR, INT_RX | INT_RT);
    mmio_write32(uart_base + UART_IMSC, INT_RX | INT_RT);
}
