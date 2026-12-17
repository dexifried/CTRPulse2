#ifndef CTR_PULSE_WAVE_H
#define CTR_PULSE_WAVE_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Positive durations, mark first and last. No inter-frame silence here. */
enum { MAX_SEGMENTS = 1023, MAX_BYTES = 2048, MAX_RISES = 24576, MAX_KEYS = 12,
       MAX_US = 6000000, MAX_MARK = 40000, MAX_SPACE = 180000, MAX_ACTIVE = 560000,
       MIN_US = 80, MIN_SPACE = 40, LONG_PRESS_US = 750000 };
#define ARM_TICKS 268111856u
typedef struct {
    uint32_t hz, total;
    uint32_t n, us[MAX_SEGMENTS];
} Wave;

enum Engine { SIR, TX_RC, PAIR36, NUM_ENGINES };
typedef struct {
    uint32_t baud;
    uint16_t size;
    uint8_t rate, reserved;
    uint8_t bytes[MAX_BYTES];
} Packet;

typedef struct {
    uint32_t n, period, width;
    uint32_t rise[MAX_RISES];
} Plan;

bool wave_check(Wave *w);
bool wave_marker(Wave *w, uint32_t hz);
bool wave_shorten(Wave *w, uint16_t trim);
bool wave_packet(Packet *p, const Wave *w, enum Engine engine);
bool wave_plan(Plan *p, const Wave *w);
uint32_t ticks_to_us(uint32_t ticks);
uint32_t us_to_ticks(uint32_t us);
uint32_t packet_time(const Packet *p);
#endif
