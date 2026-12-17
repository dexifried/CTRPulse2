#pragma once
#include <3ds.h>

/* Temporary sensor-only mode. The bridge's own UART must already be idle. */
typedef struct {
    uint32_t status;
    uint8_t dir, mcr, efcr, mask, before, active, restored;
    bool touched, rollback_error;
} GateState;
extern GateState gate_status;
const char *gate_on(void);
bool gate_release(void);
