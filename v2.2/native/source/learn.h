#pragma once
#include "codec.h"

enum { RX_CAPACITY=MAX_RISES };
typedef enum { AUTO_RX, RAW_RX, BURST_RX, DIRECT_RX, DIRECT_RAW_RX, RX_MODES } InputMode;
typedef enum { RX_NONE, RX_CARRIER, RX_LEVEL, RX_START } RxMethod;
typedef struct {
    uint32_t n, worst_poll, baud_count, hz;
    RxMethod method;
    uint32_t ticks[RX_CAPACITY], widths[RX_CAPACITY];
    Wave wave;
} Capture;
extern Capture capture;
enum { RX_PROFILES=3 };
typedef struct {
    uint8_t rate, variable, state, status, after;
    uint32_t start_rc, wait_rc, state_rc, status_rc, after_rc;
} RxReport;
extern RxReport rx_report;
extern unsigned rx_profile;
extern const char *const rx_names[RX_MODES];
extern const char *const rx_profiles[RX_PROFILES];
static inline bool rx_direct(InputMode m) { return m==DIRECT_RX || m==DIRECT_RAW_RX; }

const char *listen_once(Signal *out,InputMode mode);
const char *capture_decode(Capture *rx, Signal *out, bool force_raw);
bool captured_match(const Signal *a,const Signal *b);
