#ifndef CTR_PULSE_HARDWARE_H
#define CTR_PULSE_HARDWARE_H
#include <3ds.h>
#include "wave.h"

typedef struct {
    Result init, event_rc, map_rc, model_rc, rate_rc;
    uint32_t luma, perm, state, pa_read, pa_write;
    uint8_t model, initial_rate;
    bool mapped, pin_ok, fault, direct_blocked;
} Hardware;

typedef struct {
    uint32_t target, rise, fall;  /* CPU samples immediately before the stores, in ticks */
} Trace;

enum Status {
    NONE, READY, SENT, CHECKED, NOTICE, FAILED
};

typedef struct {
    enum Status status;
    const char *detail;
    Result result, event_result, state_result, error_result, cancel_result;
    uint32_t expected, elapsed, count, skipped, wide, max_high, max_late;
    uint32_t tx_status, time_probe, baud;
    uint16_t before, during, after, direction, pre_dir, post_dir;
    uint8_t rate, rate_back, service_state;
    bool event_seen, trace, cancelled;
    uint32_t median_step, p90_step;
} Report;

extern Hardware hw;
extern Packet uart;
extern Plan plan;
extern Trace edges[MAX_RISES];

void hardware_open(void);
void hardware_close(void);
void hardware_settle(void);
void hardware_run(Report *r, const Wave *w, enum Engine engine, bool probe);
void emit_grid(Report *r, const Plan *grid, Trace *samples);
#endif
