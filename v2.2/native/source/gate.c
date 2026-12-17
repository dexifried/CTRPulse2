#include "gate.h"
#include <string.h>

/* CTR-IR-01 / SC16IS750. Only writable subaddress is IOState. Its GPIO0
   drives PWDOWN on the optical transceiver. The CPU samples RXD separately.
   Never change the pin direction, interrupt mask, UART controls or FIFOs. */
enum { IR_DEVICE=13, MODE=0x04, DIR=0x0a, STATE=0x0b, INTERRUPTS=0x0c, EXTRA=0x0f };
GateState gate_status;
static Handle link_ir;
static bool restore_pending;

static Result open_ir_link(void) {
    /* Luma's ControlService op 0 creates a process-local second reference.
       The OS keeps the original handle. Nonzero includes a positive timeout. */
    Handle result=0;
    register u32 r0 asm("r0")=0;
    register u32 r1 asm("r1")=(u32)&result;
    register u32 r2 asm("r2")=(u32)"i2c::IR";
    asm volatile("svc 0xb0" : "+r"(r0),"+r"(r1),"+r"(r2) : : "r3","r12","cc","memory");
    if (r0 || !result) return r0 ? (Result)r0 : -1;
    link_ir=result;
    return 0;
}

static bool select_ir(uint8_t reg,bool set,uint8_t value) {
    if (!link_ir || (set && reg!=STATE)) return false;
    u8 packet[2]={(u8)(reg<<3),value};
    u32 n=set?2:1;
    u32 *cmd=getThreadCommandBuffer();
    cmd[0]=IPC_MakeHeader(0x14,2,2);
    cmd[1]=IR_DEVICE; cmd[2]=n;
    cmd[3]=IPC_Desc_StaticBuffer(n,1); cmd[4]=(u32)packet;
    Result rc=svcSendSyncRequest(link_ir);
    if (rc==0) rc=(Result)cmd[1];
    if (rc) gate_status.status=(uint32_t)rc;
    return rc==0;
}

static bool get_reg(uint8_t reg,uint8_t *value) {
    if (!select_ir(reg,false,0)) return false;
    u32 *cmd=getThreadCommandBuffer(), *out=getThreadStaticBuffers();
    u32 saved[2]={out[0],out[1]};
    u8 byte=0;
    cmd[0]=IPC_MakeHeader(0x15,2,0);
    cmd[1]=IR_DEVICE; cmd[2]=1;
    out[0]=IPC_Desc_StaticBuffer(1,0); out[1]=(u32)&byte;
    Result rc=svcSendSyncRequest(link_ir);
    out[0]=saved[0]; out[1]=saved[1];
    if (rc==0) rc=(Result)cmd[1];
    if (rc) { gate_status.status=(uint32_t)rc; return false; }
    *value=byte;
    return true;
}

bool gate_release(void) {
    GateState *s=&gate_status;
    if (restore_pending && link_ir) {
        for (unsigned i=0;i<3 && restore_pending;i++) {
            uint8_t pins=0,dir=0;
            if (!get_reg(DIR,&dir) || dir!=s->dir || !get_reg(STATE,&pins)) continue;
            if ((pins&1)!=(s->before&1)) {
                if (!select_ir(STATE,true,(pins&~1u)|(s->before&1u))) continue;
            }
            if (get_reg(STATE,&s->restored) &&
                !((s->restored^s->before)&s->dir)) restore_pending=false;
        }
    }
    s->rollback_error=restore_pending;
    /* If restoration failed, keep our handle only for a final close-time retry. */
    if (!restore_pending && link_ir) {
        svcCloseHandle(link_ir);
        link_ir=0;
    }
    return !restore_pending;
}

const char *gate_on(void) {
    if (link_ir || restore_pending) return "IR sensor needs cleanup";
    GateState *s=&gate_status;
    memset(s,0,sizeof *s);
    s->status=(uint32_t)open_ir_link();
    if (s->status) return "Direct RX unavailable on this Luma";
    if (!get_reg(DIR,&s->dir) || !get_reg(EXTRA,&s->efcr) ||
        !get_reg(MODE,&s->mcr) || !get_reg(INTERRUPTS,&s->mask))
        return "Cannot check receiver state";
    if (!(s->dir&1) || s->mask || (s->efcr&6)!=6 || !(s->mcr&0x40))
        return "Bridge busy or not in IrDA mode";
    if (!get_reg(STATE,&s->before)) return "Sensor power read failed";
    uint8_t pins=0,dir=0,extra=0;
    if (!get_reg(DIR,&dir) || !get_reg(EXTRA,&extra) || dir!=s->dir ||
        extra!=s->efcr || !get_reg(STATE,&pins) || ((pins^s->before)&dir))
        return "Receiver state changed";
    if (s->before&1) {
        /* Mark rollback necessary even if the write reports a bus error. */
        s->touched=restore_pending=true;
        if (!select_ir(STATE,true,pins&~1u)) return "Sensor activation failed";
    }
    if (!get_reg(STATE,&s->active) || ((s->active^(s->before&~1u))&dir))
        return "Sensor activation not verified";
    return NULL;
}
