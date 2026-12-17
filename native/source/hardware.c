#include "pin.h"
#include "learn.h"
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

Hardware hw;
Packet uart;
Plan plan;
Trace edges[MAX_RISES];

static Handle done;
static uint32_t *page;
static bool opened;
static uint64_t idle_after;
static bool touched_rate;
static bool pin_tried;

static void fail(Report *r, const char *detail, Result rc) {
    r->status = FAILED;
    r->detail = detail;
    r->result = rc;
}

/* Luma's K11 extension resolves the page table, with privileged read/write
   checks. QueryMemory independently checks the caller's user permissions. */
static uint32_t translated(uint32_t address, bool check_write) {
    register uint32_t r0 asm("r0") = address;
    register uint32_t r1 asm("r1") = check_write;
    asm volatile("svc 0x90" : "+r"(r0), "+r"(r1) : : "r2", "r3", "r12", "cc", "memory");
    return r0;
}

static bool verify_map(void) {
    MemInfo m = {0};
    PageInfo pg;
    hw.map_rc = svcQueryMemory(&m, &pg, TX_VA);
    hw.perm = m.perm;
    hw.state = m.state;
    hw.pa_read = hw.pa_write = 0;
    if (R_FAILED(hw.map_rc) || m.state != MEMSTATE_IO ||
        (m.perm & MEMPERM_READWRITE) != MEMPERM_READWRITE ||
        TX_VA < m.base_addr || (uint64_t)m.base_addr + m.size < TX_VA + 4u ||
        hw.model != CFG_MODEL_3DS || R_FAILED(hw.model_rc) ||
        hw.luma < SYSTEM_VERSION(13,0,2)) return false;
    hw.pa_read = translated(TX_VA, false);
    hw.pa_write = translated(TX_VA, true);
    return hw.pa_read == TX_PA && hw.pa_write == TX_PA;
}

static Result query_u8(unsigned cmd, uint8_t *out) {
    uint32_t *b = getThreadCommandBuffer();
    b[0] = IPC_MakeHeader(cmd, 0, 0);
    Result rc = svcSendSyncRequest(iruGetServHandle());
    if (R_SUCCEEDED(rc)) {
        rc = (Result)b[1];
        if (R_SUCCEEDED(rc)) *out = (uint8_t)b[2];
    }
    return rc;
}

void hardware_open(void) {
    memset(&hw, 0, sizeof hw);
    hw.model = 255;
    hw.model_rc = cfguInit();
    if (R_SUCCEEDED(hw.model_rc)) {
        hw.model_rc = CFGU_GetSystemModel(&hw.model);
        cfguExit();
    }
    s64 version = 0;
    if (svcGetSystemInfo(&version, 0x20000, 0) == 1 &&
        R_SUCCEEDED(svcGetSystemInfo(&version, 0x10000, 0))) hw.luma = (uint32_t)version;
    hw.mapped = verify_map(); /* No GPIO access or LED activity on launch. */
    page = memalign(0x1000, 0x1000);
    if (!page) { hw.init = -1; return; }
    memset(page, 0, 0x1000);
    srvSetBlockingPolicy(true);
    hw.init = iruInit(page, 0x1000);
    srvSetBlockingPolicy(false);
    if (R_FAILED(hw.init)) return;
    opened = true;
    hw.rate_rc = IRU_GetBitRate(&hw.initial_rate);
    hw.event_rc = IRU_GetSendFinishedEvent(&done);
    if (R_FAILED(hw.event_rc)) done = 0;
}

void hardware_close(void) {
    if (opened) {
        if (pin_tried) IRU_SetIRLEDState(0);
        if (touched_rate && R_SUCCEEDED(hw.rate_rc) && hw.initial_rate >= 3 && hw.initial_rate <= 18)
            IRU_SetBitRate(hw.initial_rate);
        if (done) svcCloseHandle(done);
        iruExit();
    }
    free(page);
    page = NULL; done = 0;
    pin_tried = touched_rate = opened = false;
}

static bool ready(Report *r) {
    r->state_result = query_u8(0xf, &r->service_state);
    if (R_FAILED(r->state_result)) { fail(r, "Transfer state failed", r->state_result); return false; }
    if (r->service_state != 1) { fail(r, "IR busy. Wait and retry", 0); return false; }
    return true;
}

static void send_packet(Report *r, const Wave *w, enum Engine engine) {
    if (!wave_packet(&uart, w, engine)) { fail(r, "Use TX-RC for this signal", 0); return; }
    r->expected = packet_time(&uart);
    r->baud = uart.baud;
    r->rate = uart.rate;
    if (R_FAILED(hw.rate_rc)) { fail(r, "Initial rate unavailable", hw.rate_rc); return; }
    Result rc = IRU_SetBitRate(uart.rate);
    if (R_FAILED(rc)) { fail(r, "Set rate failed", rc); return; }
    touched_rate = true;
    rc = IRU_GetBitRate(&r->rate_back);
    if (R_FAILED(rc) || r->rate_back != uart.rate) { fail(r, "Rate mismatch", rc); return; }
    if (done) r->event_result = svcClearEvent(done);
    if (!ready(r)) return;
    uint64_t start = svcGetSystemTick();
    /* The packet is static and stays unchanged until completion. */
    rc = IRU_StartSendTransfer(uart.bytes, uart.size);
    if (R_FAILED(rc)) { fail(r, "Start transfer failed", rc); return; }
    r->count = uart.size;
    uint32_t limit = r->expected + 225000u;
    bool busy_seen = false;
    bool use_event = done && R_SUCCEEDED(r->event_result);
    for (;;) {
        /* Wait in short increments. The event is advisory. The command
           named WaitSendTransfer is a cancellation operation on this system. */
        if (use_event && !r->event_seen) {
            Result e = svcWaitSynchronization(done, 3000000LL);
            /* A finite kernel wait can return the positive timeout 0x09401bfe.
               Testing R_SUCCEEDED here would count that as a signal. */
            if (e == 0) r->event_seen = true;
            else if (R_DESCRIPTION(e) != RD_TIMEOUT) { use_event = false; r->event_result = e; }
        } else svcSleepThread(500000LL);
        r->state_result = query_u8(0xf, &r->service_state);
        r->elapsed = ticks_to_us((uint32_t)(svcGetSystemTick() - start));
        if (R_FAILED(r->state_result)) {
            hw.fault = true;
            fail(r, "State unknown. Exit", r->state_result);
            return;
        }
        if (r->service_state == 2) busy_seen = true;
        if (r->service_state == 1 && (busy_seen || r->event_seen || r->elapsed >= 12000u)) break;
        if (r->service_state != 1 && r->service_state != 2) {
            hw.fault = true;
            fail(r, "Unexpected IR state", 0);
            return;
        }
        if (r->elapsed > limit) {
            if (r->service_state == 2) {
                r->cancelled = true;
                r->cancel_result = IRU_WaitSendTransfer();
            }
            hw.fault = true;
            fail(r, "IR timeout. Exit", r->cancel_result);
            return;
        }
    }
    uint8_t err = 0;
    r->error_result = query_u8(0x10, &err);
    r->tx_status = err;
    r->status = SENT;
    r->detail = "Transfer idle";
    if (r->elapsed + 1500u < r->expected) {
        /* A FIFO may still be draining, or the transfer may have been cut short. */
        svcSleepThread((int64_t)(r->expected-r->elapsed) * 1000);
        r->status = NOTICE; r->detail = "Early idle. Check capture";
    } else if (R_SUCCEEDED(r->error_result) && err) {
        r->status = NOTICE; r->detail = "IR status nonzero";
    } else if (!r->event_seen) {
        r->status = NOTICE; r->detail = "Idle without event";
    }
}

static bool safe_pin(Report *r) {
    hw.mapped = verify_map();
    if (!hw.mapped) { hw.pin_ok = false; fail(r, "GPIO map not verified", hw.map_rc); return false; }
    return true;
}

static void check_pin(Report *r) {
    hw.pin_ok = false;
    if (!safe_pin(r)) return;
    /* The first (single) probe is via the OS only. Never change direction.
       Require a 0 -> 1 -> 0 signature at the documented bit before using MMIO. */
    pin_tried = true;
    Result rc = IRU_SetIRLEDState(0);
    if (R_FAILED(rc)) { fail(r, "LED off request failed", rc); return; }
    r->before = PIN_DATA;
    r->pre_dir = PIN_DIR;
    if ((r->before & TX_MASK) || !(r->pre_dir & TX_MASK)) {
        fail(r, "TX not low and output", 0); return;
    }
    uint32_t t0 = (uint32_t)svcGetSystemTick();
    Result on = IRU_SetIRLEDState(1);
    r->during = PIN_DATA;
    r->direction = PIN_DIR;
    Result off = IRU_SetIRLEDState(0);
    r->time_probe = (uint32_t)svcGetSystemTick() - t0;
    r->after = PIN_DATA;
    r->post_dir = PIN_DIR;
    if (R_FAILED(off) || (r->after & TX_MASK)) {
        IRU_SetIRLEDState(0);
        hw.fault = true;
        fail(r, "Off failed. Exit now", off); return;
    }
    if (R_FAILED(on) || !(r->during & TX_MASK) || !(r->direction & TX_MASK) ||
        !(r->post_dir & TX_MASK) || r->pre_dir != r->direction || r->pre_dir != r->post_dir ||
        (((r->during ^ r->before) | (r->after ^ r->before)) & r->pre_dir & ~TX_MASK)) {
        fail(r, "TX signature mismatch", on); return;
    }
    hw.pin_ok = true;
    r->status = CHECKED;
    r->detail = "TX pin followed 0-1-0";
}

static void send_pin(Report *r, const Wave *w) {
    if (!hw.pin_ok) { fail(r, "Use Y for pin check", 0); return; }
    if (!safe_pin(r)) return;
    if (!wave_plan(&plan, w)) { fail(r, "Invalid timing plan", 0); return; }
    r->expected = w->total;
    memset(edges, 0xff, sizeof edges);
    if (!ready(r)) return;
    r->before = PIN_DATA;
    r->pre_dir = PIN_DIR;
    if (!(r->pre_dir & TX_MASK) || (r->before & TX_MASK)) {
        hw.pin_ok = false;
        fail(r, "TX not idle", 0); return;
    }
    /* Leave the OS scheduler and interrupt state intact. */
    emit_grid(r, &plan, edges);
    r->after = PIN_DATA;
    r->post_dir = PIN_DIR;
    if (r->status == FAILED || (r->after & TX_MASK) || r->pre_dir != r->post_dir) {
        hw.pin_ok = false;
        Result rc = IRU_SetIRLEDState(0);
        if (R_FAILED(rc) || (PIN_DATA & TX_MASK)) {
            hw.fault = true; fail(r, "Off failed. Exit now", rc);
        } else if (r->status != FAILED) fail(r, "TX direction changed", 0);
    }
}

void hardware_run(Report *r, const Wave *w, enum Engine engine, bool probe) {
    memset(r, 0, sizeof *r);
    r->detail = "No transmission";
    if (!opened) { fail(r, "IR unavailable", hw.init); return; }
    if (hw.fault) { fail(r, "IR fault. Exit now", 0); return; }
    if (svcGetSystemTick() < idle_after) { fail(r, "Wait then retry", 0); return; }
    if (!ready(r)) return;
    bool home = aptIsHomeAllowed(), sleep = aptIsSleepAllowed();
    aptSetHomeAllowed(false);
    aptSetSleepAllowed(false);
    if (probe) check_pin(r);
    else if (engine == TX_RC) send_pin(r, w);
    else send_packet(r, w, engine);
    /* Longer trains get extra rest even if interrupted. */
    uint32_t rest=120000;
    if (!probe && w && w->n<=MAX_SEGMENTS && w->total>300000) {
        uint32_t active=0;
        for (unsigned i=0;i<w->n;i+=2) active+=w->us[i];
        if (active>100000) rest+=active;
    }
    idle_after = svcGetSystemTick() + us_to_ticks(rest);
    aptSetSleepAllowed(sleep);
    aptSetHomeAllowed(home);
}


/* Start RX via ir:u. Only read RXD while the service owns the session.
   Track both edges. Timing comes from the physical pin, not the UART bytes. */
static bool sample_rxd(Capture *rx) {
    const uint32_t quiet=us_to_ticks(MAX_SPACE+5000), limit=us_to_ticks(MAX_US);
    const uint32_t wait=us_to_ticks(3000000);
    uint32_t t0=(uint32_t)svcGetSystemTick(), base=t0, prev=t0, last=t0;
    uint32_t worst_at=0;
    bool high=(PIN_DATA&RX_MASK)!=0;
    while (rx->n<RX_CAPACITY) {
        uint32_t now=(uint32_t)svcGetSystemTick();
        bool level=(PIN_DATA&RX_MASK)!=0;
        if (rx->n) {
            if (now-last>quiet) break;
            if (now-base>limit) return false;
            if (now-prev>rx->worst_poll) {
                rx->worst_poll=now-prev;
                worst_at=rx->n;
            }
        } else if (now-t0>wait) break;
        if (high && !level) {
            if (!rx->n) base=now;
            rx->ticks[rx->n++]=now-base;
            last=now;
        } else if (!high && level && rx->n) {
            rx->widths[rx->n-1]=now-last;
        }
        high=level;
        prev=now;
    }
    /* An OS pause after the last edge is harmless for a completed mark.
       Refuse a long interruption inside a recording rather than invent data. */
    return worst_at==rx->n || rx->worst_poll<=us_to_ticks(140);
}

/* Optional low-resolution fall-back. IRU command 7 returns the count
   between StartRecvTransfer and WaitRecvTransfer. Some modules buffer
   several bytes, in which case their individual times are unknowable. */
static const char *sample_counts(Capture *rx) {
    const uint32_t wait=us_to_ticks(3000000),quiet=us_to_ticks(145000);
    const uint32_t pace=us_to_ticks(90);
    uint32_t first=(uint32_t)svcGetSystemTick(),prev=first,last=first,base=first;
    while (rx->n<512) {
        uint32_t now;
        do { now=(uint32_t)svcGetSystemTick(); } while (now-prev<pace);
        uint32_t *buf=getThreadCommandBuffer();
        buf[0]=IPC_MakeHeader(7,0,0);
        Result rc=svcSendSyncRequest(iruGetServHandle());
        if (R_FAILED(rc) || R_FAILED((Result)buf[1])) return "RX count unavailable";
        uint32_t count=buf[2];
        now=(uint32_t)svcGetSystemTick();
        if (rx->n && now-prev>rx->worst_poll) rx->worst_poll=now-prev;
        if (count!=rx->n) {
            if (count!=rx->n+1) return "Bytes batched. Try Auto";
            if (!rx->n) base=now;
            rx->ticks[rx->n++]=now-base;
            last=now;
        }
        if (!rx->n && now-first>wait) return "No burst data";
        if (rx->n && now-last>quiet) return NULL;
        if (rx->n && now-base>us_to_ticks(900000)) return "Tap one button briefly";
        prev=now;
    }
    return "Too many UART bytes";
}

const char *listen_once(Signal *out,InputMode mode) {
    memset(&capture,0,sizeof capture);
    memset(out,0,sizeof *out);
    if (!opened || hw.fault || R_FAILED(hw.rate_rc)) return "IR session unavailable";
    if (svcGetSystemTick()<idle_after) return "Wait then retry";
    if (mode!=BURST_RX) {
        if (!(hw.mapped=verify_map())) return "GPIO map not verified";
        if ((PIN_DIR & RX_MASK) || (PIN_DATA & TX_MASK)) return "RX direction or TX busy";
    }
    Report r={0};
    if (!ready(&r)) return "IR not idle";
    if (R_FAILED(IRU_SetBitRate(15))) return "Cannot set RX rate";
    touched_rate=true;
    bool home=aptIsHomeAllowed(), sleep=aptIsSleepAllowed();
    aptSetHomeAllowed(false);
    aptSetSleepAllowed(false);
    const char *failure="Cannot start RX";
    if (R_SUCCEEDED(IRU_StartRecvTransfer(0x800,0))) {
        svcSleepThread(2000000LL);
        if (mode==BURST_RX) failure=sample_counts(&capture);
        else failure=sample_rxd(&capture)?NULL:"RX interrupted. Tap again";
        Result rc=IRU_WaitRecvTransfer(&capture.baud_count);
        if (R_FAILED(rc) || !ready(&r)) {
            hw.fault=true;
            failure="RX cleanup failed. Exit";
        } else if (!failure) {
            if (mode==BURST_RX && capture.baud_count!=capture.n) failure="Bytes changed. Tap again";
            else failure=capture_decode(&capture,out,mode==RAW_RX);
        }
    }
    aptSetSleepAllowed(sleep);
    aptSetHomeAllowed(home);
    return failure;
}
