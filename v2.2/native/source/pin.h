#ifndef CTR_PULSE_PIN_H
#define CTR_PULSE_PIN_H
#include "hardware.h"

/* CTR-CPU-01 P24.5 -> U1 TX-RC. The TX driver never writes direction, IRQ or bridge registers. */
#define TX_MASK ((uint16_t)0x10u)
#define RX_MASK ((uint16_t)0x20u) /* P24.10, U1 RXD, active low input */
#define TX_VA (OS_MMIO_VADDR + 0x47020u)
#define TX_PA (OS_MMIO_PADDR + 0x47020u)
#define PIN_DATA (*(volatile uint16_t *)TX_VA)
#define PIN_DIR (*(const volatile uint16_t *)(TX_VA + 2u))

_Static_assert(TX_VA == 0x1ec47020u && TX_PA == 0x10147020u, "Review MMIO map");
_Static_assert(SYSCLOCK_ARM11 == ARM_TICKS, "Review tick calibration");
_Static_assert((0x400u >> 6) == TX_MASK, "GPIO service bit 10 = bank 3 bit 4");

static inline void pin_low(void) {
    PIN_DATA = (uint16_t)(PIN_DATA & ~TX_MASK);
}
#endif
