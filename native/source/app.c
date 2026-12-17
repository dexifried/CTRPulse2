#include "app.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define SAY(field,...) snprintf(field,sizeof(field),__VA_ARGS__)
#define EXPOSE __attribute__((noinline,noclone))
State ui;
View screen;
Report last;
Signal current,learned;
Wave wave;
Group groups[MAX_ENTRIES];
unsigned rows[MAX_ENTRIES];
const char *const engines[]={"SIR","TX-RC","Pair 36"};

static Signal sample,copy;
static Wave marker;
static uint32_t next_focus[FIRST_SD+MAX_SD_FILES],last_group[FIRST_SD+MAX_SD_FILES];
static bool toggle[2][256],held_toggle;
static unsigned hold_count;
static uint64_t due;
static const enum Tool tools[]={SAVE_KEY,LEARN_KEY,FRAME_OPTION,HOLD_OPTION,TRIM_OPTION,SHOW_STATS,TEST_KEY};
static const enum Tool personal[]={RENAME_KEY,LEARN_KEY,FRAME_OPTION,HOLD_OPTION,TRIM_OPTION,SHOW_STATS,TEST_KEY,
                                 MOVE_BACK,MOVE_FORWARD,EXPORT_KEYS,REMOVE_KEY};
static const enum Tool catalog[]={PICK_FUNCTION,SAVE_KEY,FRAME_OPTION,HOLD_OPTION,TRIM_OPTION,SHOW_STATS,TEST_KEY,LEARN_KEY};
#define NITEMS(a) (sizeof(a)/sizeof((a)[0]))
unsigned menu_count(void) {
    return ui.page==BANKS?bank_count:ui.page==FUNCTIONS?ui.groups:
        active_bank==MY_REMOTE?NITEMS(personal):remote.library?NITEMS(catalog):NITEMS(tools);
}
enum Tool tool_at(unsigned i) {
    return active_bank==MY_REMOTE ? personal[i] : remote.library ? catalog[i] : tools[i];
}
const char *display_name(const char *key) {
    static const char *const names[][2]={
        {"Vol_up","Vol +"},{"Vol_dn","Vol -"},{"Ch_next","Ch +"},{"Ch_prev","Ch -"},
        {"Cool_hi","Cool high"},{"Cool_lo","Cool low"},{"Heat_hi","Heat high"},{"Heat_lo","Heat low"},
        {"Dh","Dry"}
    };
    for (unsigned i=0;i<NITEMS(names);i++) if (!strcasecmp(names[i][0],key)) return names[i][1];
    return key;
}
bool needs_power(void) { return ui.total && !ui.problem && ir_power(&current); }

static void say(enum Tone t,const char *message,const char *hint) {
    ui.tone=t;
    SAY(ui.note,"%s",message?message:"");
    SAY(ui.hint,"%s",hint?hint:"");
}
static void reset_note(void) { say(QUIET,"",""); }
void app_stop_hold(void) { ui.pressed=false; hold_count=0; }
static void menu(enum Page page,unsigned index) {
    ui.page=page; ui.menu=index;
    reset_note();
    app_stop_hold();
}
static bool *toggle_for(const Signal *k) {
    if (k->raw || !codec_toggle(k->msg.protocol) || k->msg.address>255) return NULL;
    return &toggle[k->msg.protocol==InfraredProtocolRC6][k->msg.address];
}
static const char *prepare(bool alt) {
    const char *err=codec_render(&current,&wave,ui.frames,alt);
    if (err) return err;
    if (!wave_shorten(&wave,ui.trim)) return "Mark too short. Set trim to 0";
    return NULL;
}
EXPOSE void app_prepare(void) {
    ui.probe=ui.marker=false;
    wave.n=wave.total=0;
    if (!ui.total || ui.focus>=ui.total) {
        ui.problem="No buttons yet";
        memset(&current,0,sizeof current);
        return;
    }
    ui.problem=ir_get(&remote,rows[ui.focus],&current);
    if (!ui.problem) {
        bool *alt=toggle_for(&current);
        ui.problem=prepare(alt && *alt);
    }
}
void app_select(unsigned key) {
    ui.focus=key<ui.total?key:0;
    next_focus[active_bank]=ui.focus;
    reset_note();
    app_prepare();
}
static void choose_group(unsigned g,unsigned focus) {
    ui.group=g;
    last_group[active_bank]=g;
    ui.total=0;
    for (unsigned i=0;i<remote.count;i++) {
        if (!remote.library || !strcmp(remote.entries[i].label,remote.entries[groups[g].item].label))
            rows[ui.total++]=i;
    }
    menu(PAD,0);
    app_select(focus);
}
static void index_bank(unsigned selected) {
    ui.groups=0;
    ui.trim=ui.frames=0;
    ui.hold=false;
    if (remote.library) {
        for (unsigned i=0;i<remote.count;i++) {
            unsigned j=0;
            for (;j<ui.groups;j++)
                if (!strcmp(remote.entries[groups[j].item].label,remote.entries[i].label)) break;
            if (j==ui.groups) groups[ui.groups++]=(Group){i,0};
            groups[j].n++;
        }
    }
    unsigned g=last_group[active_bank];
    choose_group(g<ui.groups?g:0,selected);
    if (ui.groups) menu(FUNCTIONS,ui.group);
}
EXPOSE const char *app_bank(unsigned bank) {
    const char *err=bank_open(bank);
    if (err) return err;
    index_bank(next_focus[active_bank]);
    return NULL;
}
void app_init(void) {
    memset(&ui,0,sizeof ui);
    last.detail="No transmissions";
    const char *e=storage_init();
    index_bank(0);
    if (e) say(WARN,e,"Built-in remotes are available.");
}

static void enter_learn(void) {
    menu(RX,0);
    ui.stage=0;
    ui.rx_mode=AUTO_RX;
    ui.waiting=false;
    memset(&capture,0,sizeof capture);
    memset(&learned,0,sizeof learned);
}
static void save_signal(Signal *sig,enum Update op) {
    unsigned selected=0;
    const char *e=edit_remote(op,ui.focus,sig,&selected);
    if (e) { say(BAD,e,"Your imported remotes are unchanged."); return; }
    index_bank(selected);
    if (op==ADD_BUTTON) say(GOOD,"Saved to My remote",needs_power()?"Hold SELECT and tap A for Power.":"Try A here or reopen My remote after a restart.");
    else if (op==DELETE_BUTTON) say(GOOD,"Button removed","The previous file is in MyRemote.ir.bak.");
    else say(GOOD,"My remote updated","Changes saved to the SD card.");
}
static void name_default(void) {
    default_label(learned.name,sizeof learned.name);
}
static void learn_action(void) {
    if (ui.stage==2) { save_signal(&learned,ADD_BUTTON); return; }
    ui.waiting=true;
    say(LIVE,"Listening for 3 seconds","Tap a handset button now. Keep the remote aimed.");
    refresh_now();
    const char *e=listen_once(&sample,ui.rx_mode);
    ui.waiting=false;
    log_action(true,e?e:sample.raw?"raw":"decoded");
    if (e) {
        ui.misses++;
        say(BAD,e,capture.baud_count?"Bytes seen. Try Y for Burst mode or aim closer.":
            "Aim at the rear window. Try 2 to 10 cm.");
        return;
    }
    bool again=ui.stage==1;
    bool match=again && captured_match(&learned,&sample);
    learned=sample;
    if (match) {
        ui.stage=2;
        name_default();
        say(GOOD,"Two matching samples","X to name the button, then A to save.");
    } else {
        ui.stage=1;
        say(again?WARN:GOOD,again?"Different key. Using latest sample":"First sample captured",
            "Release the handset key. Press A to listen again.");
    }
}
static void edit_label(Signal *s) {
    char name[32];
    SAY(name,"%.30s",s->name);
    if (keyboard(name,sizeof name,"Button name")) {
        SAY(s->name,"%s",name);
        say(GOOD,"Label set","Press A to save this button.");
    }
}
static void copy_key(enum Update op) {
    if (ui.problem) { say(BAD,ui.problem,"Choose a working key first."); return; }
    copy=current;
    char name[32];
    SAY(name,"%.30s",current.name);
    if (keyboard(name,sizeof name,"Button name")) {
        SAY(copy.name,"%s",name);
        save_signal(&copy,op);
    }
}
static void sent_feedback(void) {
    if (last.status==CHECKED) say(GOOD,"TX-RC is ready","Select a button and press A.");
    else if (last.status==FAILED) say(BAD,last.detail,"Y for TX check or details. R changes output.");
    else {
        ui.tone=last.status==NOTICE?WARN:GOOD;
        SAY(ui.note,"%s",last.status==NOTICE?last.detail:ui.marker?"Test pattern sent":"Command sent");
        SAY(ui.hint,"%u %s  /  %u ms  /  %s",(unsigned)last.count,last.trace?"pulses":"bytes",
            (unsigned)(last.elapsed/1000),last.trace?"CPU trace":last.event_seen?"event seen":"idle");
    }
}
static void send_wave(bool test,bool select,bool repeat) {
    ui.probe=test && ui.mode==TX_RC && !hw.pin_ok;
    ui.marker=test && !ui.probe;
    bool *flip=NULL;
    const Wave *w=&wave;
    if (test) {
        if (!wave_marker(&marker,wave.hz>=32000 && wave.hz<=60000 ? wave.hz:38000)) {
            say(BAD,"Invalid test signal","Select a built-in key."); return;
        }
        w=&marker;
    } else {
        if (ui.problem) { say(BAD,ui.problem,"Choose a different button or adjust Tools."); return; }
        if (wave.total>LONG_PRESS_US && !select) {
            say(WARN,"Long recording. Hold SELECT + A","Use TX-RC. Hold B to cancel during a pause.");
            return;
        }
        if (needs_power() && !select) {
            say(WARN,"Power needs SELECT + A","Hold SELECT and tap A. Nothing was sent.");
            return;
        }
        if (ui.mode==TX_RC && !hw.pin_ok) {
            say(WARN,"Press Y to check TX-RC","The first check sends one short test pulse.");
            return;
        }
        flip=toggle_for(&current);
        if (!repeat) held_toggle=flip && *flip;
        const char *e=prepare(held_toggle);
        if (e) { say(BAD,e,"Check the repeat and trim settings."); return; }
    }
    if (!test && w->total>LONG_PRESS_US && ui.mode==TX_RC) {
        say(LIVE,"Sending long recording","Hold B to stop at a pause.");
        refresh_now();
    }
    hardware_run(&last,w,ui.mode,ui.probe);
    ui.tx_index++;
    SAY(ui.last_name,"%.30s / %s",ui.probe?"Pin check":ui.marker?"Marker":current.name,engines[ui.mode]);
    if (flip && !repeat && last.count) *flip=!held_toggle;
    sent_feedback();
    log_action(false,last.detail);
    if (!test && ui.hold && last.status==SENT && w->total<=300000 &&
        (remote.library || !needs_power()) && hold_count<11) {
        ui.pressed=true;
        due=svcGetSystemTick()+us_to_ticks(remote.library?790000:repeat?200000:360000);
    } else ui.pressed=false;
}
static void try_hold(uint32_t held) {
    if (!ui.pressed) return;
    if (!(held&KEY_A) || ui.page!=PAD || (needs_power() && !(held&KEY_SELECT))) {
        app_stop_hold();
        return;
    }
    if (svcGetSystemTick()<due) return;
    ++hold_count;
    if (remote.library) {
        if (ui.focus+1>=ui.total) { app_stop_hold(); return; }
        app_select(ui.focus+1);
        if (ui.problem || wave.total>300000) { app_stop_hold(); return; }
    }
    send_wave(false,(held&KEY_SELECT)!=0,!remote.library);
}

static void tool(enum Tool op) {
    reset_note();
    switch (op) {
        case SAVE_KEY: copy_key(ADD_BUTTON); return;
        case RENAME_KEY: copy_key(RENAME_BUTTON); return;
        case MOVE_BACK: save_signal(NULL,MOVE_LEFT); return;
        case MOVE_FORWARD: save_signal(NULL,MOVE_RIGHT); return;
        case REMOVE_KEY:
            if (!ui.total) { say(WARN,"No button selected","Learn or copy a key first."); return; }
            menu(DELETE_KEY,0); return;
        case LEARN_KEY: enter_learn(); return;
        case SHOW_STATS: menu(STATS,0); return;
        case PICK_FUNCTION: menu(FUNCTIONS,ui.group); return;
        case TEST_KEY: menu(PAD,0); send_wave(true,false,false); return;
        case FRAME_OPTION:
            ui.frames=ui.frames>=MAX_FRAMES ? 0 : ui.frames ? ui.frames+1:2;
            app_prepare(); break;
        case TRIM_OPTION:
            ui.trim=(ui.trim+80)%240; app_prepare(); break;
        case HOLD_OPTION: ui.hold=!ui.hold; break;
        case EXPORT_KEYS: {
            char name[34]="My remote";
            if (!keyboard(name,sizeof name,"New .ir file name")) return;
            const char *e=export_remote(name);
            if (e) say(BAD,e,"Choose a new filename and try again.");
            else say(GOOD,"Created an SD copy","Find your copy in Remotes.");
            return;
        }
    }
}
static unsigned step(unsigned i,unsigned total,int delta) {
    if (!total) return 0;
    int k=((int)i+delta)%(int)total;
    return (unsigned)(k<0?k+(int)total:k);
}
static void nav(uint32_t down,int hit,bool grid) {
    unsigned *idx=grid?&ui.focus:&ui.menu;
    unsigned count=grid?ui.total:menu_count(), page=grid?12:5;
    if (!count) return;
    unsigned n=*idx;
    if (hit==PREV || hit==NEXT || (!grid && (down&(KEY_L|KEY_R)))) {
        unsigned pages=(count+page-1)/page;
        n=page*step(n/page,pages,(hit==PREV || (down&KEY_L))?-1:1);
    } else if (hit>=0 && (unsigned)hit<page) {
        unsigned k=n/page*page+(unsigned)hit;
        if (k<count) n=k;
    } else if (down & (KEY_DLEFT|KEY_DRIGHT|KEY_DUP|KEY_DDOWN)) {
        int d=(down&KEY_DLEFT)?(grid?-1:-5):(down&KEY_DRIGHT)?(grid?1:5):
              (down&KEY_DUP)?(grid?-3:-1):(grid?3:1);
        n=step(n,count,d);
    }
    if (n!=*idx) {
        if (grid) app_select(n);
        else { *idx=n; reset_note(); }
    }
}
static void accept_menu(void) {
    if (ui.page==BANKS) {
        const char *err=app_bank(ui.menu);
        if (err) say(BAD,err,"Choose another remote.");
    } else if (ui.page==FUNCTIONS) choose_group(ui.menu,ui.menu==ui.group?ui.focus:0);
    else if (ui.page==TOOLS) tool(tool_at(ui.menu));
}

EXPOSE void app_input(uint32_t down,uint32_t held,int hit) {
    if (!down) { try_hold(held); return; }
    app_stop_hold();
    bool ok=(down&KEY_A) || hit==CENTER_BTN;
    bool back=(down&KEY_B) || hit==LEFT_BTN;
    if (ui.page==PAD) {
        if (down&KEY_L || hit==LEFT_BTN) { menu(BANKS,active_bank); return; }
        if (down&KEY_B || hit==RIGHT_BTN) { menu(TOOLS,0); return; }
        if (down&KEY_X) {
            if (remote.library) copy_key(ADD_BUTTON); else enter_learn();
            return;
        }
        if (down&KEY_R) {
            ui.mode=(enum Engine)((ui.mode+1)%NUM_ENGINES);
            ui.trim=0; reset_note(); app_prepare(); return;
        }
        if (down&KEY_Y) {
            if (ui.mode==TX_RC && !hw.pin_ok) send_wave(true,false,false);
            else menu(STATS,0);
            return;
        }
        if (ok) {
            if (!ui.total) { enter_learn(); return; }
            send_wave(false,(held&KEY_SELECT)!=0,false);
            if (!(down&KEY_A)) app_stop_hold();
            return;
        }
        nav(down,hit,true);
        return;
    }
    if (back) {
        if (ui.page==FUNCTIONS) menu(BANKS,active_bank);
        else menu(PAD,0);
        return;
    }
    if (ui.page==DELETE_KEY) {
        if (ok && (held&KEY_SELECT)) save_signal(NULL,DELETE_BUTTON);
        return;
    }
    if (ui.page==RX) {
        if (down&KEY_Y || hit==RIGHT_BTN) {
            if (ui.stage==2 && !(down&KEY_Y)) edit_label(&learned);
            else { InputMode next=(InputMode)((ui.rx_mode+1)%RX_MODES); enter_learn(); ui.rx_mode=next; }
        } else if (down&KEY_X && ui.stage==2) edit_label(&learned);
        else if (down&KEY_R) { InputMode mode=ui.rx_mode; enter_learn(); ui.rx_mode=mode; }
        else if (ok) learn_action();
        return;
    }
    if (ui.page==STATS) {
        if (ok) menu(PAD,0);
        else if (down&KEY_X || hit==RIGHT_BTN) enter_learn();
        return;
    }
    if (hit==RIGHT_BTN || down&KEY_X) { enter_learn(); return; }
    if (ok) { accept_menu(); return; }
    if (hit>=0 && hit<5 && ui.menu/5*5+(unsigned)hit<menu_count()) {
        nav(down,hit,false);
        if (ui.page==BANKS || ui.page==FUNCTIONS) accept_menu();
    } else nav(down,hit,false);
}
