#include "app.h"
#include "gate.h"
#include <stdio.h>
#include <string.h>

static bool dirty,sd_warn;
static aptHookCookie lifecycle;
static SwkbdState kb;

void refresh_now(void) {
    app_present();
    if (sd_warn) {
        screen.tone=WARN;
        snprintf(screen.hint,sizeof screen.hint,"SD log unavailable. Check free space.");
    }
    const Wave *w=&wave;
    if (ui.page==RX) w=ui.waiting ? NULL:&capture.wave;
    if (ui.page==BANKS || ui.page==FUNCTIONS || ui.page>=FIRE_SETUP) w=NULL;
    draw_view(gfxGetFramebuffer(GFX_TOP,GFX_LEFT,NULL,NULL),
              gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,NULL,NULL),&screen,w);
    gfxFlushBuffers();
    gfxSwapBuffers();
    dirty=false;
    gspWaitForVBlank();
}

bool keyboard(char *name,size_t capacity,const char *title) {
    char buf[64]={0};
    bool ip=!strcmp(title,"Fire TV IP address");
    swkbdInit(&kb,ip?SWKBD_TYPE_NUMPAD:SWKBD_TYPE_QWERTY,2,ip?20:28);
    if (ip) swkbdSetNumpadKeys(&kb,'.',':');
    swkbdSetHintText(&kb,title);
    swkbdSetInitialText(&kb,name);
    swkbdSetValidation(&kb,SWKBD_NOTEMPTY_NOTBLANK,0,0);
    SwkbdButton response=swkbdInputText(&kb,buf,sizeof buf);
    dirty=true;
    if (response!=SWKBD_BUTTON_CONFIRM) return false;
    size_t len=strnlen(buf,sizeof buf);
    while (len && buf[len-1]==' ') buf[--len]=0;
    const char *s=buf;
    while (*s==' ') { s++; --len; }
    if (!len || len>=capacity || len>=sizeof buf) return false;
    memcpy(name,s,len+1);
    return true;
}

/* All logging takes place after output has gone idle or RX has stopped.
   Save raw edge intervals for diagnosis separately from verified remotes. */
static bool finish(FILE *f) {
    bool ok=!ferror(f);
    return fclose(f)==0 && ok;
}
static bool write_trace(const char *name) {
    FILE *fp=fopen(name,"wb");
    if (!fp) return false;
    const uint32_t desc[]={0x32585249,ARM_TICKS,capture.n,capture.worst_poll,capture.hz,capture.baud_count};
    bool ok=fwrite(desc,sizeof desc,1,fp)==1 &&
        fwrite(capture.ticks,sizeof(uint32_t),capture.n,fp)==capture.n &&
        fwrite(capture.widths,sizeof(uint32_t),capture.n,fp)==capture.n;
    return finish(fp) && ok;
}
/* Eight non-empty diagnostic samples survive cancellation, failed attempts
   and app restarts. A timeout must not erase the last real measurement. */
__attribute__((noinline,noclone)) int archive_trace(void) {
    if (!capture.n || capture.n>RX_CAPACITY) return -1;
    if (!write_trace(PULSE_DIR "last_rx.bin")) sd_warn=true;
    uint8_t slot=0;
    FILE *f=fopen(PULSE_DIR "rx.next","rb");
    if (f) {
        if (fread(&slot,1,1,f)!=1 || slot>=8) slot=0;
        fclose(f);
    }
    char name[96];
    snprintf(name,sizeof name,PULSE_DIR "rx-%02u.bin",(unsigned)slot);
    if (!write_trace(name)) { sd_warn=true; return -1; }
    f=fopen(PULSE_DIR "rx.next","wb");
    uint8_t next=(slot+1)%8;
    if (!f) sd_warn=true;
    else {
        bool ok=fwrite(&next,1,1,f)==1;
        if (!finish(f) || !ok) sd_warn=true;
    }
    return slot;
}
void log_action(bool receive,const char *status) {
    sd_warn=false;
    int slot=receive?archive_trace():-1;
    FILE *fp=fopen(PULSE_DIR "events.csv","a+");
    if (!fp) { sd_warn=true; return; }
    fseek(fp,0,SEEK_END);
    if (ftell(fp)==0)
        fputs("ms1900,action,mode,bank,button,detail,result,expected_us,elapsed_us,count,skips,wide,max_high_ticks,"
              "rx_edges,rx_hz,rx_method,uart_bytes,worst_poll_us,slot,input,intervals,rate_id,stream,"
              "state_pre,status_pre,status_post,start_rc,wait_rc,state_rc,status_rc,after_rc,"
              "gate_rc,dir,mcr,efcr,mask,before,active,restored,touched,restore_fault\n",fp);
    fprintf(fp,"%llu,%u,%s,%u,%u,\"%s\",%08X,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,",
        (unsigned long long)osGetTime(),(unsigned)ui.tx_index,receive?"RX":engines[ui.mode],
        active_bank,ui.total?rows[ui.focus]+1:0,status,receive?0:(unsigned)last.result,
        receive?0:(unsigned)last.expected,receive?0:(unsigned)last.elapsed,receive?0:(unsigned)last.count,
        receive?0:(unsigned)last.skipped,receive?0:(unsigned)last.wide,receive?0:(unsigned)last.max_high,
        receive?(unsigned)capture.n:0,receive?(unsigned)capture.hz:0,receive?(unsigned)capture.method:0,
        receive?(unsigned)capture.baud_count:0,receive?(unsigned)ticks_to_us(capture.worst_poll):0,slot);
    if (receive) {
        const RxReport *r=&rx_report;
        fprintf(fp,"%s,%u,%u,%u,%u,%u,%u,%08X,%08X,%08X,%08X,%08X,",
            rx_names[ui.rx_mode],(unsigned)capture.wave.n,r->rate,r->variable,r->state,r->status,r->after,
            (unsigned)r->start_rc,(unsigned)r->wait_rc,(unsigned)r->state_rc,
            (unsigned)r->status_rc,(unsigned)r->after_rc);
        if (rx_direct(ui.rx_mode)) {
            const GateState *g=&gate_status;
            fprintf(fp,"%08X,%02X,%02X,%02X,%02X,%02X,%02X,%02X,%u,%u",
                (unsigned)g->status,g->dir,g->mcr,g->efcr,g->mask,g->before,g->active,g->restored,
                g->touched,g->rollback_error);
        } else fputs(",,,,,,,,,",fp);
    } else fputs(",,,,,,,,,,,,,,,,,,,,,",fp);
    fputc('\n',fp);
    if (!finish(fp)) sd_warn=true;
}
static void on_apt(APT_HookType event,void *arg) {
    (void)arg;
    if (event==APTHOOK_ONRESTORE || event==APTHOOK_ONWAKEUP) {
        app_stop_hold();
        smart_suspend();
        hw.pin_ok=false;
        dirty=true;
    }
}

int main(void) {
    gfxInitDefault();
    hardware_open();
    app_init();
    aptHook(&lifecycle,on_apt,NULL);
    dirty=true;
    while (aptMainLoop()) {
        hidScanInput();
        uint32_t down=hidKeysDown(),held=hidKeysHeld();
        if (down&KEY_START) break;
        int tap=NONE_BTN;
        if (down&KEY_TOUCH) {
            touchPosition t;
            hidTouchRead(&t);
            tap=hit_test(screen.layout,t.px,t.py);
        }
        if (down || ui.pressed || ui.page==FIRE_PAD) {
            uint32_t tx=ui.tx_index;
            bool pressed=ui.pressed;
            app_input(down,held,tap);
            if (down || tx!=ui.tx_index || pressed!=ui.pressed) dirty=true;
        }
        if (smart_pump()) dirty=true;
        if (dirty) refresh_now();
        else gspWaitForVBlank();
    }
    aptUnhook(&lifecycle);
    smart_exit();
    hardware_close();
    gfxExit();
    return 0;
}
