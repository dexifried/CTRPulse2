#include "pin.h"

/* No interrupts are masked. A delayed edge is never followed by a catch-up
   pulse train. Timestamps bound the software requests, not optical power.
   This entry point is only reached after the checks in hardware.c. */
static inline uint32_t tick(void) { return (uint32_t)svcGetSystemTick(); }
static inline bool earlier(uint32_t a, uint32_t b) { return (int32_t)(a-b) < 0; }

/* Relative cost of polling this console, including a bank read. This runs
   with TX low, before the schedule starts. It cannot predict all interrupts. */
static void measure_poll(Report *r) {
    uint32_t t[64];
    uint32_t prev=tick();
    for (unsigned i=0;i<64;i++) {
        (void)PIN_DATA;
        uint32_t now=tick();
        t[i]=now-prev; prev=now;
    }
    for (unsigned i=1;i<64;++i) {
        unsigned j=i;
        uint32_t d=t[i];
        while (j && t[j-1]>d) { t[j]=t[j-1]; --j; }
        t[j]=d;
    }
    r->median_step=t[32];
    r->p90_step=t[57];
}

void emit_grid(Report *r, const Plan *grid, Trace *samples) {
    uint32_t n = grid->n;
    uint32_t period = grid->period;
    uint32_t on = grid->width;
    if (!n || n > MAX_RISES || period < ARM_TICKS/60000u || period > ARM_TICKS/32000u+1 ||
        on != period/6 || !(PIN_DIR & TX_MASK) || (PIN_DATA & TX_MASK)) {
        r->status = FAILED; r->detail = "Pin or plan changed";
        return;
    }
    measure_poll(r);
    if (!r->median_step || r->p90_step > (on*2u)/3u) {
        r->status=FAILED; r->detail="Slow clock polling. Use SIR";
        return;
    }
    r->trace = true;
    r->status = SENT;
    r->detail = "GPIO loop complete";
    uint32_t start = tick() + period * 4;
    uint32_t allow = start;
    uint32_t last = start;
    bool long_recording=grid->rise[n-1]>us_to_ticks(LONG_PRESS_US-2000);
    for (uint32_t i = 0; i < n; ++i) {
        /* HID is sampled only in a planned dark interval, never during a mark. */
        if (long_recording && i && grid->rise[i]-grid->rise[i-1]>ARM_TICKS/250u) {
            hidScanInput();
            if (hidKeysHeld() & (KEY_B | KEY_START)) {
                r->status=NOTICE;
                r->detail="Stopped during pause";
                r->skipped+=n-i;
                break;
            }
        }
        uint32_t target = start + grid->rise[i];
        samples[i] = (Trace){ grid->rise[i], UINT32_MAX, UINT32_MAX };
        if (!(PIN_DIR & TX_MASK)) {
            r->status = FAILED; r->detail = "TX direction changed";
            r->skipped += n - i;
            break;
        }
        uint32_t now;
        /* All intervals are much shorter than 2^31 ticks. */
        do { now = tick(); } while (earlier(now, target));
        uint32_t late = now - target;
        if (late > r->max_late) r->max_late = late;
        if (late > period * 4) {
            r->status = NOTICE; r->detail = "Timing gap. Frame aborted";
            r->skipped += n - i;
            break;
        }
        if (late > (on*2u)/3u || earlier(now, allow)) { ++r->skipped; continue; }

        /* Preserve other bank outputs on each edge using a fresh halfword.
           Never copy the direction halfword back to this register. */
        uint16_t level=PIN_DATA;
        if (level & TX_MASK) {
            r->status = FAILED; r->detail = "Unexpected pin state";
            r->skipped += n - i;
            break;
        }
        const uint32_t rise = now;
        PIN_DATA = (uint16_t)(level | TX_MASK);
        uint16_t high = PIN_DATA;
        const uint32_t deadline = target + on;
        uint32_t fall;
        unsigned guard = 256;
        do { fall = tick(); } while (earlier(fall, deadline) && --guard);
        pin_low();
        uint16_t low = PIN_DATA;
        last = tick();
        ++r->count;
        samples[i].rise = rise - start;
        samples[i].fall = fall - start;

        uint32_t width = fall - rise;
        if (width > r->max_high) r->max_high = width;
        if (width > period / 4) ++r->wide;
        /* Preserve a low interval after a late off transition. */
        allow = last + 3u * width;
        if (!(high & TX_MASK) || (low & TX_MASK) || !guard) {
            r->status = FAILED; r->detail = "Readback or clock fault";
            r->skipped += n - i - 1;
            break;
        }
        if (width > period/2) {
            r->status = NOTICE; r->detail = "Long pulse. Frame aborted";
            r->skipped += n - i - 1;
            break;
        }
    }
    pin_low();
    r->elapsed = ticks_to_us(tick() - start);
    if (PIN_DATA & TX_MASK) {
        r->status = FAILED; r->detail = "Pin stayed high. Exit now";
    } else if (r->status == SENT && (r->wide || r->skipped)) {
        r->status = NOTICE; r->detail = "Timing deviations logged";
    }
}
