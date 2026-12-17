#include "wave.h"
#include <string.h>

static uint32_t nearest(uint64_t numerator, uint32_t divisor) {
    return (uint32_t)((numerator + divisor / 2u) / divisor);
}

uint32_t ticks_to_us(uint32_t ticks) { return nearest((uint64_t)ticks * 1000000, ARM_TICKS); }
uint32_t us_to_ticks(uint32_t us) { return nearest((uint64_t)us * ARM_TICKS, 1000000); }

/* Bound carrier activity independently of total recording length.
   The peak occupation in a sliding window occurs at the start of a mark
   (or on a plateau containing one). Both cursors advance monotonically.
   Units count the entire burst, even its low portions. */
static bool window_ok(const Wave *w,unsigned span,unsigned budget) {
    uint32_t left=0,right=0,active=0;
    unsigned j=0;
    for (unsigned i=0;i<w->n;i+=2) {
        while (j<w->n && right<left+span) {
            if (!(j&1u)) active+=w->us[j];
            right+=w->us[j++];
        }
        uint32_t part=active;
        if (right>left+span && (j&1u)) part-=right-(left+span);
        if (part>budget) return false;
        active-=w->us[i];
        left+=w->us[i];
        if (i+1<w->n) left+=w->us[i+1];
    }
    return true;
}

static bool valid(const Wave *w, uint32_t *total) {
    if (w->hz < 32000 || w->hz > 60000 || !w->n || !(w->n & 1) ||
        w->n > MAX_SEGMENTS) return false;
    uint32_t sum = 0, active = 0, rises = 0;
    for (unsigned i = 0; i < w->n; i++) {
        uint32_t v = w->us[i];
        if (v<MIN_SPACE || v>((i&1u)?MAX_SPACE:MAX_MARK)) return false;
        if (!(i & 1)) {
            active += v;
            uint32_t cycles=nearest((uint64_t)v*w->hz,1000000);
            if (cycles<3) return false;
            rises+=cycles;
            if (rises>MAX_RISES) return false;
        }
        sum += v;
    }
    if (sum > MAX_US || active > MAX_ACTIVE) return false;
    if (active>75000 && !window_ok(w,100000,75000)) return false;
    if (active>130000 && !window_ok(w,250000,130000)) return false;
    /* At most one quarter of a second of carrier in any second.
       With one-sixth duty this targets at most 1/24 s of high time.
       Dense sequences must also pass both shorter windows above. */
    if (active>250000 && !window_ok(w,1000000,250000)) return false;
    *total = sum;
    return true;
}

bool wave_check(Wave *w) {
    w->total = 0;
    return valid(w, &w->total);
}

bool wave_marker(Wave *w, uint32_t hz) {
    /* Five bursts of distinct widths. Deliberately lacks a TV frame header. */
    static const uint32_t seq[] = {600, 1200, 900, 1200, 1200, 1200, 900, 1200, 600};
    w->hz = hz;
    w->n = (uint32_t)(sizeof seq / sizeof seq[0]);
    memcpy(w->us, seq, sizeof seq);
    return wave_check(w);
}

bool wave_shorten(Wave *w, uint16_t trim) {
    if (!wave_check(w) || trim > 160) return false;
    if (!trim) return true;
    /* Move only falling edges. Keep all rising edges at their original times. */
    for (unsigned i = 0; i < w->n; i += 2)
        if (w->us[i] < (unsigned)trim + MIN_US ||
            (i+1 < w->n && w->us[i+1] > (unsigned)MAX_SPACE - trim)) return false;
    for (unsigned i = 0; i < w->n; i += 2) {
        w->us[i] -= trim;
        if (i+1 < w->n) w->us[i+1] += trim;
    }
    return wave_check(w);
}

uint32_t packet_time(const Packet *p) {
    return p->baud ? nearest((uint64_t)p->size * 10000000, p->baud) : 0;
}

bool wave_packet(Packet *p, const Wave *w, enum Engine engine) {
    uint32_t total;
    p->size = 0;
    if (!valid(w, &total) || total != w->total) return false;
    if (engine == PAIR36) {
        if (w->hz < 35000 || w->hz > 40000) return false;
        p->baud = 72000; p->rate = 5;
    } else if (engine == SIR) {
        if (w->hz >= 35000 && w->hz < 37200) { p->baud = 36000; p->rate = 7; }
        else if (w->hz >= 37200 && w->hz <= 41000) { p->baud = 38400; p->rate = 15; }
        else if (w->hz >= 46000 && w->hz <= 50000) { p->baud = 48000; p->rate = 6; }
        else if (w->hz >= 54000 && w->hz <= 60000) { p->baud = 57600; p->rate = 14; }
        else return false;
    } else return false;

    /* One uninterrupted 8N1 transfer. Round absolute edges to the nearest
       carrier period, so small timing errors cannot accumulate across bits. */
    const unsigned stride = engine == PAIR36 ? 2 : 1;
    const unsigned hz = p->baud / stride;
    uint32_t cycles = nearest((uint64_t)total * hz, 1000000);
    uint32_t size = (cycles * stride + 9) / 10;
    if (!size || size > MAX_BYTES) return false;
    p->size = (uint16_t)size;
    memset(p->bytes, 0xff, size);
    unsigned i = 0;
    uint32_t edge = w->us[0];
    uint32_t boundary = nearest((uint64_t)edge * hz, 1000000);
    for (uint32_t c = 0; c < cycles; c++) {
        if (c >= boundary) {
            if (++i >= w->n) return false;
            edge += w->us[i];
            boundary = nearest((uint64_t)edge * hz, 1000000);
        }
        unsigned slot = (c * stride) % 10;  /* 0 = mandatory start, 9 = mandatory stop */
        uint8_t *byte = &p->bytes[c * stride / 10];
        if (!(i & 1)) {
            if (slot && slot < 9) *byte &= (uint8_t)~(1u << (slot - 1));
        } else if (engine == PAIR36 && !slot) {
            /* The compulsory start is followed by an equal pulse half a
               carrier period later. The pair has zero ideal 36 kHz component. */
            *byte &= 0xfeu;
        }
    }
    return true;
}

bool wave_plan(Plan *p, const Wave *w) {
    uint32_t total;
    p->n = 0;
    if (!valid(w, &total) || total != w->total) return false;
    p->period = nearest(ARM_TICKS, w->hz);
    p->width = p->period / 6;  /* target 16.7% high, with room below 25% */
    uint32_t cursor = 0;
    for (unsigned i = 0; i < w->n; ++i) {
        if (!(i & 1)) {
            uint32_t count = nearest((uint64_t)w->us[i] * w->hz, 1000000);
            if (p->n + count > MAX_RISES) return false;
            uint32_t base = us_to_ticks(cursor);
            for (uint32_t j = 0; j < count; ++j)
                p->rise[p->n++] = base + nearest((uint64_t)j * ARM_TICKS, w->hz);
        }
        cursor += w->us[i];
    }
    return p->n != 0;
}
