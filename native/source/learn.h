#pragma once
#include "codec.h"

enum { RX_CAPACITY=MAX_RISES };
typedef enum { AUTO_RX, RAW_RX, BURST_RX, RX_MODES } InputMode;
typedef enum { RX_NONE, RX_CARRIER, RX_LEVEL, RX_START } RxMethod;
typedef struct {
    uint32_t n, worst_poll, baud_count, hz;
    RxMethod method;
    uint32_t ticks[RX_CAPACITY], widths[RX_CAPACITY];
    Wave wave;
} Capture;
extern Capture capture;

const char *listen_once(Signal *out,InputMode mode);
const char *capture_decode(Capture *rx, Signal *out, bool force_raw);
bool captured_match(const Signal *a,const Signal *b);
