#include "app.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static void fmt(char *p,size_t n,const char *s,...) __attribute__((format(printf,3,4)));
static void fmt(char *p,size_t n,const char *s,...) {
    va_list args; va_start(args,s); vsnprintf(p,n,s,args); va_end(args);
}
#define SET(x,...) fmt(x,sizeof(x),__VA_ARGS__)
static void message(View *v,enum Tone t,const char *m,const char *help) {
    v->tone=t; SET(v->notice,"%s",m); SET(v->hint,"%s",help);
}
static void buttons(View *v,const char *a,const char *b,const char *c,const char *guide) {
    SET(v->foot[0],"%s",a); SET(v->foot[1],"%s",b); SET(v->foot[2],"%s",c); SET(v->guide,"%s",guide);
}
static void timing(View *v,const Wave *w) {
    if (!w || !w->total) return;
    SET(v->right,"%u.%u kHz    /    %u.%u ms",
        (unsigned)(w->hz/1000),(unsigned)(w->hz%1000/100),
        (unsigned)(w->total/1000),(unsigned)(w->total%1000/100));
}
static void current_title(View *v) {
    SET(v->chapter,"%s%s",remote.library?"UNIVERSAL   /   ":"REMOTE   /   ",bank_title(active_bank));
    if (!ui.total) {
        SET(v->title,"%s",active_bank==MY_REMOTE?"Build your remote":"No buttons");
        SET(v->sub,"Learn from a handset or save a key from another remote.");
        return;
    }
    const char *key=remote.entries[rows[ui.focus]].label;
    SET(v->title,"%s",display_name(key));
    if (ui.problem) { SET(v->sub,"%s",ui.problem); return; }
    unsigned frames=codec_frames(&current,ui.frames);
    if (current.raw)
        SET(v->sub,"Raw    /    %u intervals    /    %u cop%s",(unsigned)current.wave.n,frames,frames==1?"y":"ies");
    else SET(v->sub,"%s    /    %02X  %02X    /    %u frame%s",
        infrared_get_protocol_name(current.msg.protocol),(unsigned)current.msg.address,(unsigned)current.msg.command,
        frames,frames==1?"":"s");
    timing(v,&wave);
}
static Packet preview_packet;
static Signal preview;
static void pad(View *v) {
    v->layout=ui.tv_available?WITH_TV:GRID;
    unsigned first=ui.focus/12*12;
    bool locked=ui.mode==TX_RC && !hw.pin_ok;
    SET(v->bottom,"%s",remote.library && ui.groups?display_name(remote.entries[groups[ui.group].item].label):
        bank_title(active_bank));
    SET(v->page,"%u / %u",ui.total?ui.focus+1:0,ui.total);
    v->count=ui.total-first>12 ? 12 : ui.total-first;
    v->focus=ui.focus-first;
    v->selected_power=needs_power();
    for (unsigned i=0;i<v->count;i++) {
        unsigned idx=rows[first+i];
        const char *name=remote.entries[idx].label;
        if (remote.library) {
            SET(v->keys[i],"#%03u",first+i+1);
            const char *proto=ir_get(&remote,idx,&preview)?"Unavailable":
                preview.raw?"Raw":infrared_get_protocol_name(preview.msg.protocol);
            SET(v->notes[i],"%s",proto);
        } else SET(v->keys[i],"%s",display_name(name));
    }
    v->power=v->selected_power || wave.total>LONG_PRESS_US;
    buttons(v,"L  Remotes",!ui.total?"A  Learn":v->power?"SELECT + A":"A  Send","B  Tools",
        locked && hw.direct_blocked?"R  Change output     START  Exit":locked?"Y  Check pin      R  Output      START  Exit":
        remote.library?"X  Save key     Y  Info     R  Output     START  Exit":
        ui.tv_available?"SELECT + X  TV pad     X  Learn     R  Output":"X  Learn     Y  Info     R  Output     START  Exit");
    if (R_FAILED(hw.init) || hw.fault)
        message(v,BAD,"IR unavailable","Close other IR apps and reopen CTR Pulse.");
    else if (!ui.total) message(v,QUIET,"A to learn your first button","Saved keys appear in My remote.");
    else if (ui.problem) message(v,WARN,ui.problem,"This key cannot be sent with these settings.");
    else if (locked && hw.direct_blocked) message(v,BAD,"TX-RC paused for this session","Use R to switch to SIR.");
    else if (locked) message(v,WARN,hw.mapped?"Press Y for a TX-RC check":"Direct output unavailable",
        hw.mapped?"One short test pulse. Then press A for your key.":"Use R for SIR. TX-RC requires CTR-001 and Luma.");
    else if (ui.mode!=TX_RC && !wave_packet(&preview_packet,&wave,ui.mode))
        message(v,WARN,"Select TX-RC for this command","Press R to switch outputs, then Y to check the pin.");
    else if (wave.total>LONG_PRESS_US) message(v,WARN,"Long recording. Hold SELECT + A",
        "Use TX-RC. Hold B to stop at a pause.");
    else if (v->power) message(v,WARN,"Hold SELECT and tap A for Power",
        ui.hold && remote.library?"Keep both held to try more codes. Release to stop.":"A alone sends nothing for this key.");
    else if (remote.library) message(v,QUIET,ui.hold?"Hold A to try the next codes":"A to test this code",
        "Try another with the D-pad. X saves a working key.");
    else if (ui.hold) message(v,QUIET,"Hold A to repeat a key","Release to stop. Limit of 12 sends per hold.");
    else message(v,QUIET,"Aim the rear IR window at your device",
        "Tap a button to select it. Press A or touch Send.");
}

static void tv_pad(View *v) {
    v->layout=TV_GRID;
    v->count=12;
    v->focus=ui.tv_key;
    SET(v->chapter,"TV NAVIGATION    /    %s",bank_title(active_bank));
    SET(v->bottom,"%s   /   TV pad",bank_title(active_bank));
    for (unsigned i=0;i<v->count;i++) {
        if (tv_rows[i]>=ui.total) v->disabled|=1u<<i;
        SET(v->keys[i],"%s",tv_labels[i]);
    }
    SET(v->keys[TV_OK],"A   OK");
    SET(v->keys[TV_BACK],"B   Back");
    SET(v->keys[TV_HOME],"X   Home");
    SET(v->keys[TV_VOLDN],"L   Vol -");
    SET(v->keys[TV_VOLUP],"R   Vol +");
    buttons(v,tv_rows[TV_INPUT]<ui.total?"Input":"","Y  Remote",tv_rows[TV_INFO]<ui.total?"Info":"",
        "D-pad  Move     SELECT + X  Apps     START  Exit");
    if (ui.mode==TX_RC && !hw.pin_ok)
        message(v,WARN,"TX-RC unavailable","Y for Remote. Press R to change output.");
    else message(v,QUIET,"D-pad moves the TV cursor","A selects. B goes back. X opens Home. Y leaves.");
}
static const char *const tool_name[]={
    "Save to My remote","Learn a button","Frames per press","Hold A",
    "Shorten pulses","Signal details","Test output","Change function",
    "Rename button","Move earlier","Move later","Export copy","Remove button"
};
static const char *const tool_text[]={
    "Copy this key without changing its original file.",
    "Point a handset at the 3DS and record a new key.",
    "Auto uses the minimum for the selected protocol.",
    "Repeats or tests up to 12 while A stays held.",
    "Try 80 us if the receiver stretches pulses.",
    "Check the last transmission and IR session.",
    "Sends a short marker or checks TX-RC.",
    "Choose a different control in this library.",
    "Change the selected label in My remote.",
    "Move this button one position toward the start.",
    "Move this button one position toward the end.",
    "Save a separate .ir file in the remotes folder.",
    "Review the button before removing it."
};
static void list(View *v) {
    v->layout=LIST;
    unsigned first=ui.menu/5*5, n=menu_count();
    v->count=n-first>5?5:n-first;
    v->focus=ui.menu-first;
    SET(v->page,"%u / %u",ui.menu+1,n);
    SET(v->bottom,"%s",ui.page==BANKS?"Remotes":ui.page==TOOLS?"Tools":"Choose a function");
    for (unsigned i=0;i<v->count;i++) {
        unsigned j=first+i;
        if (ui.page==BANKS) {
            const char *p=bank_title(j);
            const char *tail=strrchr(p,'/');
            SET(v->keys[i],"%s",tail?tail+1:p);
            SET(v->notes[i],"%s",j==MY_REMOTE?"SAVED":j>=FIRST_SD?"SD FILE":j>=TV_LIB?"UNIVERSAL":"BUILT IN");
        } else if (ui.page==FUNCTIONS) {
            SET(v->keys[i],"%s",display_name(remote.entries[groups[j].item].label));
            SET(v->notes[i],"%u codes",groups[j].n);
        } else {
            enum Tool t=tool_at(j);
            SET(v->keys[i],"%s",tool_name[t]);
            switch (t) {
                case FRAME_OPTION:
                    if (ui.frames) SET(v->notes[i],"At least %u",ui.frames);
                    else SET(v->notes[i],"Auto");
                    break;
                case TRIM_OPTION: SET(v->notes[i],"%u us",ui.trim); break;
                case HOLD_OPTION: SET(v->notes[i],"%s",!ui.hold?"Off":remote.library?"Try next":"Repeat"); break;
                case TEST_KEY: SET(v->notes[i],"%s",ui.mode==TX_RC && !hw.pin_ok?"Check pin":"5 bursts"); break;
                default: break;
            }
        }
    }
    if (ui.page==TOOLS) {
        enum Tool t=tool_at(ui.menu);
        message(v,t==REMOVE_KEY||t==TEST_KEY?WARN:QUIET,tool_name[t],tool_text[t]);
        if (ui.problem) SET(v->sub,"%s",ui.problem);
        if (t==EXPORT_KEYS || t==RENAME_KEY || t==SAVE_KEY) SET(v->right,"Flipper .ir format");
    } else if (ui.page==BANKS) {
        const char *name=bank_title(ui.menu);
        const char *tail=strrchr(name,'/');
        SET(v->chapter,"LIBRARY    /    %u SD FILES",bank_count-FIRST_SD);
        SET(v->title,"%s",tail?tail+1:name);
        SET(v->sub,"%s",ui.menu>=FIRST_SD?name:ui.menu==MY_REMOTE?"Buttons you learned or saved from other remotes.":
            ui.menu>=TV_LIB?"Universal library    /    Choose a function, then test a code.":
            ui.menu==SAMSUNG?"Samsung32    /    20 keys    /    TV pad":"NEC    /    20 keys    /    LG and RCA webOS");
        SET(v->right,"%s",ui.menu==active_bank?"Selected remote":"");
        message(v,QUIET,"Tap a remote or press A",index_limited?"SD index reached its limit. See guide.":
            "Add .ir files to /3ds/CTRPulse22/remotes on SD.");
    } else {
        v->right[0]=0;
        SET(v->chapter,"UNIVERSAL    /    %s",bank_title(active_bank));
        SET(v->title,"%s",v->keys[v->focus]);
        SET(v->sub,"%u candidates for this control.",groups[ui.menu].n);
        message(v,QUIET,"Choose a function to start","A opens the grid. No code is sent on selection.");
    }
    buttons(v,"B  Back",ui.page==TOOLS?"A  Choose":"A  Open",ui.page==BANKS?"X  Fire TV":"X  Learn",
        ui.page==TOOLS?"Tap to select     A  Choose     L / R  Page":"D-pad  Move     L / R  Page     START  Exit");
}

static void rx(View *v) {
    v->layout=LEARN;
    v->focus=ui.stage;
    bool direct=rx_direct(ui.rx_mode);
    SET(v->chapter,"LEARN   /   %s   /   %s",rx_names[ui.rx_mode],direct?"Sensor only":
        ui.rx_mode==BURST_RX?"Byte timing":rx_profiles[rx_profile]);
    SET(v->title,"%s",ui.waiting?"Listening...":ui.stage==2?learned.name:
        ui.stage==1?"Repeat the same key":"Learn a button");
    if (ui.waiting) SET(v->sub,"Tap the handset key once while keeping it aimed.");
    else if (ui.tone==BAD && capture.n) {
        if (capture.wave.n==1)
            SET(v->sub,"%u pulses in one burst. No button data gaps.",(unsigned)capture.n);
        else SET(v->sub,"%u edges    /    %u Hz    /    %u UART bytes",(unsigned)capture.n,
            (unsigned)capture.hz,(unsigned)capture.baud_count);
    } else if (ui.stage) {
        if (learned.raw) SET(v->sub,"Raw    /    %u intervals    /    %u edges",(unsigned)learned.wave.n,(unsigned)capture.n);
        else SET(v->sub,"%s    /    Address %02X    /    Command %02X",
            infrared_get_protocol_name(learned.msg.protocol),(unsigned)learned.msg.address,(unsigned)learned.msg.command);
    } else SET(v->sub,"Keep the remote close to the IR window on the rear edge.");
    v->right[0]=0;
    if (!ui.waiting) timing(v,&capture.wave);
    SET(v->bottom,"Learn    /    %u of 3",ui.stage+1);
    SET(v->keys[0],"1    Aim at the 3DS from 2 to 10 cm");
    SET(v->notes[0],"Press A, then tap the handset button.");
    SET(v->keys[1],"2    Repeat the same press");
    SET(v->notes[1],"Release it first. A starts the second sample.");
    SET(v->keys[2],"3    Save to My remote");
    SET(v->notes[2],"Use X to name the button before saving.");
    buttons(v,"B  Back",ui.waiting?"Listening":ui.stage==2?"A  Save":"A  Listen",
        ui.stage==2?"X  Name":ui.rx_mode==RAW_RX?"Y  Burst":ui.rx_mode==BURST_RX?"Y  Auto":
        ui.rx_mode==DIRECT_RAW_RX?"Y  Direct":"Y  Raw",
        ui.stage==2?"R  Restart     START  Exit":
        direct?"L  Auto     R  Restart     START  Exit":
        ui.rx_mode==BURST_RX?"L  Direct RX     R  Restart     START  Exit":"L  Direct RX    SELECT  Rate    R  Restart");
    if (direct) message(v,QUIET,"Experimental sensor capture","A wakes the sensor briefly. L returns to Auto.");
    else if (ui.rx_mode==BURST_RX)
        message(v,QUIET,"Burst timing for known remotes","Try when Auto sees bytes but misses the carrier.");
    else if (ui.rx_mode==RAW_RX)
        message(v,QUIET,"Keep the original burst timings","Use a short tap. A second match confirms it.");
    else message(v,QUIET,"Press A when your handset is ready","The 3DS listens without sending a command.");
}
static void stats(View *v) {
    v->layout=DETAILS;
    v->focus=3;
    SET(v->chapter,"SIGNAL DETAILS    /    LAST ACTION");
    SET(v->detail[0],"#%u    %s",(unsigned)ui.tx_index,ui.tx_index?ui.last_name:"No transmission yet");
    SET(v->detail[1],"%s    %08X",last.detail?last.detail:"Idle",(unsigned)last.result);
    SET(v->detail[2],"Duration %u us    /    Expected %u us",(unsigned)last.elapsed,(unsigned)last.expected);
    SET(v->detail[3],"Skipped %u    /    Wide %u    /    Max high %u ticks",
        (unsigned)last.skipped,(unsigned)last.wide,(unsigned)last.max_high);
    SET(v->detail[4],"IR %08X    /    Map %08X    /    Pin %s",(unsigned)hw.init,(unsigned)hw.map_rc,
        hw.direct_blocked?"paused":hw.pin_ok?"checked":hw.mapped?"available":"locked");
    SET(v->detail[5],"RX %u edges    /    %u bytes    /    %u Hz",
        (unsigned)capture.n,(unsigned)capture.baud_count,(unsigned)capture.hz);
    SET(v->detail[6],"Worst RX poll %u us    /    Luma %u.%u.%u",(unsigned)ticks_to_us(capture.worst_poll),
        (unsigned)GET_VERSION_MAJOR(hw.luma),(unsigned)GET_VERSION_MINOR(hw.luma),(unsigned)GET_VERSION_REVISION(hw.luma));
    SET(v->bottom,"IR bench");
    SET(v->keys[0],"SIR    /    Standard"); SET(v->notes[0],"Uses the built-in serial infrared controller.");
    SET(v->keys[1],"TX-RC    /    Direct"); SET(v->notes[1],"Press Y on the remote to check the pin first.");
    SET(v->keys[2],"Pair 36    /    Experimental"); SET(v->notes[2],"Alternate output for 35 to 40 kHz controls.");
    buttons(v,"B  Back","A  Remote","X  Learn","R on the remote switches the output");
    message(v,QUIET,"Check the device for a response","Timing and status describe the 3DS only.");
}
void app_present(void) {
    View *v=&screen;
    memset(v,0,sizeof *v);
    SET(v->mode,"%s",ui.page==RX?"RX":engines[ui.mode]);
    SET(v->info,"%s",hw.model==CFG_MODEL_3DS?"CTR-001":"3DS");
    current_title(v);
    if (ui.page>=TV_APPS) smart_present(v);
    else if (ui.page==PAD) pad(v);
    else if (ui.page==TV_PAD) tv_pad(v);
    else if (ui.page==RX) rx(v);
    else if (ui.page==STATS) stats(v);
    else if (ui.page==DELETE_KEY) {
        v->layout=LEARN; v->power=true; v->focus=3;
        SET(v->bottom,"Remove from My remote?");
        SET(v->keys[0],"%s",current.name);
        SET(v->notes[0],"This removes one saved button.");
        SET(v->keys[1],"Hold SELECT and tap A");
        SET(v->notes[1],"Press B to keep the button.");
        SET(v->keys[2],"Backup    /    MyRemote.ir.bak");
        SET(v->notes[2],"The backup lasts until the next edit.");
        buttons(v,"B  Keep","SELECT + A","","No IR output on this screen");
        message(v,WARN,"Remove the selected button?","Only My remote will change.");
    } else list(v);
    if (ui.note[0]) message(v,ui.tone,ui.note,ui.hint);
}
