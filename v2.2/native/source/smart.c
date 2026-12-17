#include "app.h"
#include "fire.h"
#include <string.h>
#include <stdio.h>

#define NOTE app_message
#define PAGE app_page
#define SET(x,...) snprintf(x,sizeof(x),__VA_ARGS__)
#define DIRS (KEY_DUP|KEY_DDOWN|KEY_DLEFT|KEY_DRIGHT)

enum { IR_DOWN=FK_COUNT, IR_UP, IR_MUTE, IR_POWER };
static const char *const slot_label[]={"Volume -","Volume +","Mute","TV power"};
static const char *const source_label[]={"Samsung","LG","My remote 2.1","My remote 2.2","Current remote"};
static const unsigned fallback_indices[]={0,1,2,11};
static unsigned source,slot,selected_app,fire_focus;
static unsigned defaults;
static Signal assigned[4],candidate;
static char names[4][48];
static bool valid[4];
static const Remote *choices;
static char steps[20];
static unsigned position;
static uint64_t next_step;
static uint32_t held_button;
static unsigned repeated;
static uint64_t repeat_at;
static bool suspended;
static unsigned last_change;
static Wave ir_wave;

static bool usable(const Signal *s,unsigned i) {
    if (i!=3 && ir_power(s)) return false;
    static Packet test;
    return !codec_render(s,&ir_wave,0,false) && ir_wave.total<=LONG_PRESS_US &&
           wave_packet(&test,&ir_wave,SIR);
}
static void assignments(void) {
    defaults=active_bank==LG?LG:SAMSUNG;
    for (unsigned i=0;i<4;i++) {
        const char *e=link_load(i,&assigned[i]);
        bool preset=e && !strcmp(e,"Empty");
        if (preset) {
            const Remote *doc=link_source(defaults);
            e=doc?ir_get(doc,fallback_indices[i],&assigned[i]):"Missing profile";
        }
        valid[i]=!e && usable(&assigned[i],i);
        SET(names[i],"%.46s",!valid[i]?"Choose a key":preset?source_label[defaults]:assigned[i].name);
    }
}
static void ir_action(unsigned i) {
    if (i>=4 || !valid[i] || !usable(&assigned[i],i)) {
        NOTE(WARN,"Choose an IR key","Y for Setup, then Y for IR keys.");
        return;
    }
    hardware_settle();
    hardware_run(&last,&ir_wave,SIR,false);
    ui.tx_index++;
    SET(ui.last_name,"Fire TV / %s / SIR",slot_label[i]);
    /* No ADB credentials or personal labels enter the event log. */
    if (last.status==FAILED) NOTE(BAD,last.detail,"Check the IR settings on the regular grid.");
    else {
        char line[65];
        SET(line,"%s    /    Infrared",slot_label[i]);
        NOTE(last.status==NOTICE?WARN:GOOD,line,last.detail);
    }
    if (last.status!=SENT) held_button=0;
}

/* Entering setup only loads settings. Network and key creation require A. */
void smart_setup(void) {
    PAGE(FIRE_SETUP,0);
    assignments();
    fire_load();
    held_button=0;
    last_change=fire.changed;
}
static void edit_address(void) {
    char buf[24];
    SET(buf,"%s",fire.address);
    if (!keyboard(buf,sizeof buf,"Fire TV IP address")) return;
    uint32_t ip; uint16_t port;
    if (!fire_address(buf,&ip,&port)) {
        NOTE(BAD,"Check the Fire TV address","Use a private IPv4 address. Port defaults to 5555.");
        return;
    }
    SET(fire.address,"%s",buf);
    NOTE(GOOD,"Address ready","A connects to that Fire TV.");
}
static bool connecting(void) {
    return fire.stage>=FIRE_KEYGEN && fire.stage<=FIRE_APPROVE;
}
static void setup_input(uint32_t down,int hit) {
    if ((down&KEY_B) || hit==LEFT_BTN) {
        bool busy=connecting();
        fire_stop();
        PAGE(busy?FIRE_SETUP:PAD,0);
        if (!busy) app_prepare();
        return;
    }
    if (connecting()) return;
    if ((down&KEY_X) || hit==0) { edit_address(); return; }
    if ((down&KEY_Y) || hit==RIGHT_BTN || hit==1) { PAGE(FIRE_LINK,0); return; }
    if ((down&KEY_A) || hit==CENTER_BTN || hit==2) {
        if (!fire.address[0]) { edit_address(); return; }
        NOTE(QUIET,"","");
        fire_start();
        last_change=fire.changed;
    }
}
static void fire_send(unsigned k,bool repeat) {
    if (k>=IR_DOWN && k<=IR_POWER) { ir_action(k-IR_DOWN); return; }
    if (k>=FK_COUNT) return;
    if (!fire_press(k)) {
        if (!repeat) NOTE(WARN,"Fire TV is busy","Wait for the current command to finish.");
        held_button=0;
        return;
    }
    NOTE(QUIET,"","");
    fire_focus=k;
}
static unsigned key_action(uint32_t down,uint32_t held,int hit) {
    if (hit>=0 && hit<=8) return (unsigned)hit;
    if (hit>=9 && hit<12) return FK_YOUTUBE+(unsigned)hit-9;
    if (hit==LEFT_BTN) return FK_REW;
    if (hit==RIGHT_BTN) return FK_FWD;
    if (down&KEY_L) return IR_DOWN;
    if (down&KEY_R) return IR_UP;
    if (held&KEY_SELECT) {
        if (down&KEY_A) return IR_POWER;
        if (down&KEY_X) return IR_MUTE;
        if (down&KEY_DUP) return FK_YOUTUBE;
        if (down&KEY_DLEFT) return FK_NETFLIX;
        if (down&KEY_DRIGHT) return FK_PRIME;
        if (down&KEY_DDOWN) return FK_DISNEY;
    }
    if (down&KEY_A) return FK_OK;
    if (down&KEY_B) return FK_BACK;
    if (down&KEY_X) return FK_HOME;
    if (down&KEY_DUP) return FK_UP;
    if (down&KEY_DLEFT) return FK_LEFT;
    if (down&KEY_DRIGHT) return FK_RIGHT;
    if (down&KEY_DDOWN) return FK_DOWN;
    return 99;
}
static void remote_input(uint32_t down,uint32_t held,int hit) {
    if ((down&KEY_Y) || hit==CENTER_BTN) {
        held_button=0; fire_stop(); PAGE(FIRE_SETUP,0); return;
    }
    if (!down) {
        if (!held_button || (held&held_button)!=held_button || (held&KEY_SELECT) || repeated>=12) {
            held_button=0; return;
        }
        if (svcGetSystemTick()<repeat_at || ((held_button&DIRS) && (fire.queued || fire.active))) return;
        fire_send(key_action(held_button,held,NONE_BTN),true);
        repeated++; repeat_at=svcGetSystemTick()+us_to_ticks(180000);
        return;
    }
    held_button=0;
    unsigned k=key_action(down,held,hit);
    if (k==99) return;
    if (!(held&KEY_SELECT) && (down&(DIRS|KEY_L|KEY_R))) {
        held_button=down&(DIRS|KEY_L|KEY_R);
        repeated=1;
    }
    fire_send(k,false);
    repeat_at=svcGetSystemTick()+us_to_ticks(390000);
}

static void move(uint32_t down,int hit,unsigned n) {
    if (!n) return;
    unsigned count=(n+4)/5;
    if (hit>=0 && hit<5) {
        unsigned index=ui.menu/5*5+(unsigned)hit;
        if (index<n) ui.menu=index;
    } else if (down&KEY_DUP) ui.menu=(ui.menu+n-1)%n;
    else if (down&KEY_DDOWN) ui.menu=(ui.menu+1)%n;
    else if ((down&KEY_DLEFT) || hit==PREV) ui.menu=((ui.menu/5+count-1)%count)*5;
    else if ((down&KEY_DRIGHT) || hit==NEXT) ui.menu=((ui.menu/5+1)%count)*5;
}
static void change_source(unsigned n) {
    source=n%5;
    ui.menu=0;
    choices=link_source(source);
    NOTE(QUIET,"","");
}
static void links_input(uint32_t down,int hit) {
    if (ui.page==FIRE_LINK) {
        if ((down&KEY_B) || hit==LEFT_BTN) { PAGE(FIRE_SETUP,0); return; }
        move(down,hit,4);
        if ((down&KEY_A) || hit==CENTER_BTN || (hit>=0 && hit<4)) {
            slot=ui.menu; PAGE(FIRE_PICK,0); change_source(defaults);
        }
        return;
    }
    if ((down&KEY_B) || hit==LEFT_BTN) { PAGE(FIRE_LINK,slot); return; }
    if (down&KEY_L) { change_source(source+4); return; }
    if ((down&KEY_R) || hit==RIGHT_BTN) { change_source(source+1); return; }
    if (!choices || !choices->count) return;
    move(down,hit,choices->count);
    if (!((down&KEY_A) || hit==CENTER_BTN)) return;
    const char *e=ir_get(choices,ui.menu,&candidate);
    if (!e && !usable(&candidate,slot)) e="Key unsafe or unsupported for SIR";
    if (e) { NOTE(BAD,e,"Select a different key."); return; }
    /* link_save uses the staging buffer, so reacquire it on any error. */
    e=link_save(slot,&candidate);
    if (e) { change_source(source); NOTE(BAD,e,"Check the SD card."); return; }
    assigned[slot]=candidate; valid[slot]=true;
    SET(names[slot],"%.46s",candidate.name);
    PAGE(FIRE_LINK,slot);
    NOTE(GOOD,"IR assignment saved","This only changes the Fire TV pad.");
}
void smart_apps(void) {
    PAGE(TV_APPS,0);
    selected_app=0;
}
static unsigned step_key(char c) {
    switch (c) {
        case 'H':return TV_HOME; case 'U':return TV_UP; case 'D':return TV_DOWN;
        case 'L':return TV_LEFT; case 'R':return TV_RIGHT; case 'A':return TV_OK;
        default:return TV_COUNT;
    }
}
static void apps_input(uint32_t down,int hit) {
    if ((down&KEY_B) || hit==LEFT_BTN) {
        if (ui.page==TV_APPS) { PAGE(TV_PAD,0); ui.tv_key=TV_OK; if (tv_rows[TV_OK]<ui.total) app_select(tv_rows[TV_OK]); }
        else PAGE(TV_APPS,selected_app);
        return;
    }
    if (ui.page==TV_REPLAY) return;
    if (ui.page==TV_TRAIN) {
        size_t n=strlen(steps);
        if (n && steps[n-1]=='A') {
            if ((down&KEY_Y) || hit==RIGHT_BTN) {
                const char *e=route_save(active_bank,selected_app,steps);
                if (e) { NOTE(BAD,e,"Check the SD card."); return; }
                PAGE(TV_APPS,selected_app);
                NOTE(GOOD,"App shortcut saved","Use A or tap the app to replay.");
            }
            return;
        }
        char c=!n ? ((down&KEY_X)||hit==CENTER_BTN?'H':0):
            (down&KEY_DUP)?'U':(down&KEY_DDOWN)?'D':(down&KEY_DLEFT)?'L':(down&KEY_DRIGHT)?'R':
            ((down&KEY_A)||hit==CENTER_BTN)?'A':0;
        if (!c || (n>=17 && c!='A')) return;
        if (!app_tv_pulse(step_key(c))) return;
        steps[n]=c; steps[n+1]=0;
        NOTE(QUIET,"","");
        return;
    }
    move(down,hit,4);
    selected_app=ui.menu;
    if ((down&KEY_X) || hit==RIGHT_BTN) {
        if (active_bank>LG || ui.mode!=SIR) {
            NOTE(WARN,"Use Samsung or LG in SIR mode","You can also learn a key with the app name.");
            return;
        }
        PAGE(TV_TRAIN,0); steps[0]=0;
        return;
    }
    if ((down&KEY_Y) && active_bank<=LG) {
        const char *e=route_save(active_bank,selected_app,"");
        NOTE(e?BAD:GOOD,e?e:"Using the remote's app key","The recorded menu path is now off.");
        return;
    }
    if (!((down&KEY_A)||hit==CENTER_BTN||(hit>=0 && hit<4))) return;
    route_read(active_bank,selected_app,steps,sizeof steps);
    if (steps[0]) {
        if (ui.mode!=SIR) { NOTE(WARN,"Use SIR for menu shortcuts","Change output on the regular grid."); return; }
        PAGE(TV_REPLAY,0); position=0; next_step=0;
    } else if (tv_rows[TV_YOUTUBE+selected_app]<ui.total)
        app_tv_pulse(TV_YOUTUBE+selected_app);
    else NOTE(WARN,"No dedicated IR key","Press X to record Home, directions and OK.");
}
bool smart_input(uint32_t down,uint32_t held,int hit) {
    if (ui.page==FIRE_PAD) remote_input(down,held,hit);
    else if (!down) return true;
    else if (ui.page==FIRE_SETUP) setup_input(down,hit);
    else if (ui.page==FIRE_LINK || ui.page==FIRE_PICK) links_input(down,hit);
    else apps_input(down,hit);
    return true;
}
void smart_suspend(void) { suspended=true; held_button=0; }
void smart_exit(void) { fire_stop(); }
bool smart_pump(void) {
    if (suspended) {
        suspended=false;
        if (ui.page==TV_REPLAY || ui.page==TV_TRAIN) PAGE(TV_APPS,selected_app);
        if (ui.page>=FIRE_SETUP) { fire_stop(); PAGE(FIRE_SETUP,0); }
        return true;
    }
    if (ui.page==TV_REPLAY) {
        if (next_step && svcGetSystemTick()<next_step) return false;
        char c=steps[position];
        if (!c || !app_tv_pulse(step_key(c))) {
            PAGE(TV_APPS,selected_app);
            NOTE(BAD,"Shortcut stopped","Check aim and IR output. Try one step at a time.");
        } else if (!steps[++position]) {
            PAGE(TV_APPS,selected_app);
            NOTE(GOOD,"Menu steps sent","Check that the TV opened the intended app.");
        } else next_step=svcGetSystemTick()+us_to_ticks(c=='H'?2400000:580000);
        return true;
    }
    if (ui.page!=FIRE_SETUP && ui.page!=FIRE_PAD) return false;
    fire_pump();
    if (fire.stage==FIRE_ON && ui.page==FIRE_SETUP) {
        PAGE(FIRE_PAD,0); fire_focus=FK_OK; held_button=0;
    }
    if (fire.stage==FIRE_ERROR && ui.page==FIRE_PAD) {
        PAGE(FIRE_SETUP,0); held_button=0;
    }
    if (fire.changed==last_change) return false;
    last_change=fire.changed;
    return true;
}

static void controls(View *v,const char *left,const char *middle,const char *right,const char *guide) {
    SET(v->foot[0],"%s",left); SET(v->foot[1],"%s",middle);
    SET(v->foot[2],"%s",right); SET(v->guide,"%s",guide);
}
static void notice(View *v,enum Tone tone,const char *message,const char *hint) {
    v->tone=tone;
    SET(v->notice,"%s",message);
    SET(v->hint,"%s",hint);
}
static void setup_view(View *v) {
    bool busy=connecting();
    v->layout=SETUP; v->focus=busy?2:fire.address[0]?2:0;
    SET(v->mode,"Wi-Fi");
    SET(v->chapter,"FIRE TV   /   ADB   /   SETUP");
    SET(v->title,"%s",fire.stage==FIRE_APPROVE?"Check the TV":busy?"Connecting":"Fire TV Stick");
    SET(v->sub,"Fire OS    /    Approve only your 3DS on a trusted network.");
    if (fire.stage==FIRE_APPROVE) {
        const char *finger=identity_fingerprint();
        SET(v->extra[0],"Match the pairing fingerprint on your TV");
        SET(v->extra[1],"%.23s",finger);
        SET(v->extra[2],"%.23s",strlen(finger)>=24?finger+24:"");
    } else {
        SET(v->extra[0],"Settings    /    My Fire TV    /    Developer Options");
        SET(v->extra[1],"Turn on ADB debugging. Use the same Wi-Fi.");
        SET(v->extra[2],"Find the IP in My Fire TV > About > Network.");
    }
    SET(v->bottom,"Fire TV    /    Connection");
    SET(v->keys[0],"X   Fire TV IP address");
    SET(v->notes[0],"%s",fire.address[0]?fire.address:"Tap to enter the address on the TV.");
    SET(v->keys[1],"Y   Set infrared buttons");
    SET(v->notes[1],"Volume, mute and power use the IR window.");
    SET(v->keys[2],"A   Connect with Wi-Fi");
    SET(v->notes[2],"Use the TV remote to approve the first time.");
    controls(v,busy?"B  Cancel":"B  Back",busy?"Waiting":"A  Connect",busy?"":"Y  IR keys",
        busy?"B  Cancel    START  Exit":"X  Address    Y  IR keys    START  Exit");
    if (busy || fire.stage==FIRE_ERROR)
        notice(v,busy?LIVE:BAD,fire.status,fire.stage==FIRE_KEYGEN?"First use can take a few minutes. B cancels.":
           fire.stage==FIRE_APPROVE?"Accept only if the fingerprint matches.":busy?"B cancels the attempt.":"Check address and ADB. Press A to retry.");
    else notice(v,QUIET,"Only connect to your own Fire TV","The pairing key stays in the 2.2 folder.");
}
static void fire_view(View *v) {
    v->layout=FIRE_GRID; v->count=12;
    v->focus=fire_focus<9?fire_focus:fire_focus>=FK_YOUTUBE && fire_focus<=FK_PRIME?
             9+fire_focus-FK_YOUTUBE:12;
    SET(v->chapter,"FIRE TV   /   %.38s",fire.device);
    SET(v->title,"%s",fire_focus<FK_COUNT?fire_labels[fire_focus]:"Fire TV");
    SET(v->mode,"Wi-Fi + IR");
    SET(v->sub,"D-pad moves. A selects. B goes back. X opens Home.");
    SET(v->extra[0],"L / R   Volume    SELECT + A   TV power");
    SET(v->extra[1],"SELECT + X   Mute     SELECT + Down   Disney+");
    SET(v->extra[2],"SELECT + Up   YouTube    Left / Right   Netflix / Prime");
    SET(v->bottom,"Fire TV    /    Wi-Fi + IR");
    for (unsigned i=0;i<12;i++) SET(v->keys[i],"%s",fire_labels[i<9?i:FK_YOUTUBE+i-9]);
    SET(v->keys[2],"X  Home"); SET(v->keys[4],"A  OK"); SET(v->keys[6],"B  Back");
    controls(v,"Rewind","Y  Setup","Forward","Tap an app    Y  Disconnect    START  Exit");
    notice(v,fire.problem?WARN:fire.active?LIVE:GOOD,fire.status,
        fire.problem?"Check the app is installed and can open.":"Aim at the TV only for the IR buttons.");
}
static void links_view(View *v) {
    bool pick=ui.page==FIRE_PICK;
    v->layout=pick?LIST:SIMPLE_LIST;
    unsigned n=pick?(choices?choices->count:0):4,first=ui.menu/5*5;
    v->count=n-first>5?5:n-first; v->focus=ui.menu-first;
    SET(v->mode,"SIR");
    SET(v->chapter,"FIRE TV   /   IR BUTTONS");
    SET(v->title,"%s",pick?slot_label[slot]:"Choose an IR button");
    SET(v->sub,"%s",pick?"L / R changes source. A copies a button to this slot.":
        "Use a TV for power and a learned key for volume.");
    SET(v->extra[0],"%s",pick?source_label[source]:"Separate IR assignments");
    SET(v->extra[1],"%s",pick?"Use My remote 2.1 for earlier recordings.":"The default follows your Samsung or LG grid.");
    SET(v->extra[2],"A copy stays here. Original remotes stay unchanged.");
    SET(v->bottom,"%s",pick?source_label[source]:"Fire TV    /    IR assignments");
    SET(v->page,"%u / %u",n?ui.menu+1:0,n);
    for (unsigned i=0;i<v->count;i++) {
        if (pick) SET(v->keys[i],"%.47s",choices->entries[first+i].label);
        else {
            SET(v->keys[i],"%s",slot_label[i]);
            SET(v->notes[i],"%.46s",names[i]);
        }
    }
    controls(v,"B  Back",pick?"A  Assign":"A  Choose",pick?"R  Source":"",
        pick?"L / R  Source    D-pad  Move    A  Assign":"Tap a slot to choose a button");
    notice(v,n?QUIET:WARN,n?"Choose the matching function":"No keys here",
        pick?"L / R changes source. A saves without sending.":"B returns to Fire TV setup.");
}
static void apps_view(View *v) {
    SET(v->chapter,"TV SHORTCUTS    /    %.29s",bank_title(active_bank));
    SET(v->title,"%s",tv_labels[TV_YOUTUBE+selected_app]);
    if (ui.page==TV_APPS) {
        v->layout=SIMPLE_LIST; v->count=4; v->focus=ui.menu;
        SET(v->sub,"Tap to launch. X records a menu path in SIR mode.");
        SET(v->extra[0],"IR shortcuts    /    Current TV");
        SET(v->extra[1],"Menu paths replay Home, directions and OK.");
        SET(v->extra[2],"Check the Home layout before using a saved path.");
        SET(v->bottom,"TV apps");
        for (unsigned i=0;i<4;i++) {
            char path[20];
            route_read(active_bank,i,path,sizeof path);
            SET(v->keys[i],"%s",tv_labels[TV_YOUTUBE+i]);
            SET(v->notes[i],"%s",path[0]?"SAVED PATH":tv_rows[TV_YOUTUBE+i]<ui.total?"IR KEY":
                active_bank<=LG?"SET UP":"NO KEY");
        }
        controls(v,"B  TV pad","A  Launch","X  Record","Y  Clear path    X  Record    START  Exit");
        notice(v,QUIET,"Aim at the TV's IR receiver","App keys vary by TV. X records your own path.");
    } else {
        size_t n=strlen(steps);
        bool done=n && steps[n-1]=='A',playing=ui.page==TV_REPLAY;
        v->layout=SETUP; v->focus=playing?3:!n?0:done?2:1;
        SET(v->bottom,"%s",playing?"Playing shortcut":"Record TV shortcut");
        SET(v->sub,"%s",playing?"Keep aiming. B stops any remaining steps.":"Each press sends IR to the TV now.");
        SET(v->extra[0],"Steps   /   %s",n?steps:"Waiting for Home");
        SET(v->extra[1],"H = Home     U D L R = directions     A = OK");
        SET(v->extra[2],"Up to 16 moves. Keep the IR window aimed.");
        SET(v->keys[0],"1    X opens Home");
        SET(v->notes[0],"Wait until the Home menu is ready.");
        SET(v->keys[1],"2    D-pad to the app. A opens it.");
        SET(v->notes[1],"Move one step at a time. Check the TV.");
        SET(v->keys[2],"3    Y saves this shortcut");
        SET(v->notes[2],"If the wrong app opened, cancel with B.");
        controls(v,"B  Cancel",playing?"Playing":!n?"X  Home":done?"":"A  Open",done && !playing?"Y  Save":"",
            "B  Stop    START  Exit");
        notice(v,LIVE,playing?"Sending recorded steps":done?"Check the app on the TV":
            n?"Move to the app, then press A":"Press X to begin",done && !playing?
            "Save only if it opened the right app.":"Each TV may start Home at a different place.");
    }
}
void smart_present(View *v) {
    v->right[0]=0;
    if (ui.page==FIRE_SETUP) setup_view(v);
    else if (ui.page==FIRE_PAD) fire_view(v);
    else if (ui.page==FIRE_LINK || ui.page==FIRE_PICK) links_view(v);
    else apps_view(v);
}
