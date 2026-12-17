#include "app.h"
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
    if (ui.page==BANKS || ui.page==FUNCTIONS) w=NULL;
    draw_view(gfxGetFramebuffer(GFX_TOP,GFX_LEFT,NULL,NULL),
              gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,NULL,NULL),&screen,w);
    gfxFlushBuffers();
    gfxSwapBuffers();
    dirty=false;
    gspWaitForVBlank();
}

bool keyboard(char *name,size_t capacity,const char *title) {
    char buf[64]={0};
    swkbdInit(&kb,SWKBD_TYPE_QWERTY,2,28);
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
void log_action(bool receive,const char *status) {
    FILE *fp=fopen(PULSE_DIR "events.csv","a+");
    if (!fp) { sd_warn=true; return; }
    fseek(fp,0,SEEK_END);
    if (ftell(fp)==0)
        fputs("ms1900,action,mode,bank,button,detail,result,expected_us,elapsed_us,count,skips,wide,max_high_ticks,rx_edges,rx_hz,rx_method,uart_bytes,worst_poll_us\n",fp);
    fprintf(fp,"%llu,%u,%s,%u,%u,%s,%08X,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
        (unsigned long long)osGetTime(),(unsigned)ui.tx_index,receive?"RX":engines[ui.mode],
        active_bank,ui.total?rows[ui.focus]+1:0,status,receive?0:(unsigned)last.result,
        receive?0:(unsigned)last.expected,receive?0:(unsigned)last.elapsed,receive?0:(unsigned)last.count,
        receive?0:(unsigned)last.skipped,receive?0:(unsigned)last.wide,receive?0:(unsigned)last.max_high,
        receive?(unsigned)capture.n:0,receive?(unsigned)capture.hz:0,receive?(unsigned)capture.method:0,
        receive?(unsigned)capture.baud_count:0,receive?(unsigned)ticks_to_us(capture.worst_poll):0);
    sd_warn=!finish(fp);
    if (receive) {
        fp=fopen(PULSE_DIR "last_rx.bin","wb");
        if (!fp) { sd_warn=true; return; }
        const uint32_t desc[]={0x32585249,ARM_TICKS,capture.n,capture.worst_poll,capture.hz,capture.baud_count};
        fwrite(desc,sizeof desc,1,fp);
        fwrite(capture.ticks,sizeof(uint32_t),capture.n,fp);
        fwrite(capture.widths,sizeof(uint32_t),capture.n,fp);
        if (!finish(fp)) sd_warn=true;
    }
}
static void on_apt(APT_HookType event,void *arg) {
    (void)arg;
    if (event==APTHOOK_ONRESTORE || event==APTHOOK_ONWAKEUP) {
        app_stop_hold();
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
        if (down || ui.pressed) {
            uint32_t tx=ui.tx_index;
            bool pressed=ui.pressed;
            app_input(down,held,tap);
            if (down || tx!=ui.tx_index || pressed!=ui.pressed) dirty=true;
        }
        if (dirty) refresh_now();
        else gspWaitForVBlank();
    }
    aptUnhook(&lifecycle);
    hardware_close();
    gfxExit();
    return 0;
}
