#include "app.h"
#include <ctype.h>
#include <string.h>

/* Match keys in the current remote only. Ambiguous aliases are unavailable.
   This lets a learned file drive the pad without guessing a device model. */
const char *const tv_labels[TV_COUNT]={
    "Menu","Up","Home","Left","OK","Right","Back","Down","Exit",
    "Vol -","Mute","Vol +","Input","Info","YouTube","Netflix","Prime Video","Disney+"
};
unsigned tv_rows[TV_COUNT];
static const char *const aliases[TV_COUNT][8]={
    [TV_MENU]={"menu","settings","options"},
    [TV_UP]={"up","arrowup","dpadup","navup","cursorup"},
    [TV_HOME]={"home","smarthub","smarthome","smart"},
    [TV_LEFT]={"left","arrowleft","dpadleft","navleft","cursorleft"},
    [TV_OK]={"ok","enter","select","dpadcenter","center","confirm","okenter"},
    [TV_RIGHT]={"right","arrowright","dpadright","navright","cursorright"},
    [TV_BACK]={"back","return","goback","backreturn","returnback"},
    [TV_DOWN]={"down","arrowdown","dpaddown","navdown","cursordown"},
    [TV_EXIT]={"exit","quit"},
    [TV_VOLDN]={"vol-","volume-","voldown","volumedown","voldn","volumedn","volminus"},
    [TV_MUTE]={"mute","volmute","volumemute"},
    [TV_VOLUP]={"vol+","volume+","volup","volumeup","volplus"},
    [TV_INPUT]={"input","source","av","inputsource","sourceinput"},
    [TV_INFO]={"info","display","information"},
    [TV_YOUTUBE]={"youtube","yt"},
    [TV_NETFLIX]={"netflix"},
    [TV_PRIME]={"primevideo","prime","amazon","amazonvideo","amazonprime"},
    [TV_DISNEY]={"disney+","disneyplus","disney"}
};
static int key_for(const char *name) {
    char s[LABEL_BYTES];
    size_t n=0;
    while (*name && n+1<sizeof s) {
        unsigned char c=(unsigned char)*name++;
        if (c==' ' || c=='_' || (c=='-' && *name)) continue;
        s[n++]=(char)tolower(c);
    }
    if (*name) return -1;
    s[n]=0;
    for (int i=0;i<TV_COUNT;i++)
        for (unsigned k=0;aliases[i][k];k++)
            if (!strcmp(s,aliases[i][k])) return i;
    return -1;
}
bool tv_index(void) {
    for (unsigned j=0;j<TV_COUNT;j++) tv_rows[j]=ui.total;
    if (remote.library) return false;
    for (unsigned i=0;i<ui.total;i++) {
        int key=key_for(remote.entries[rows[i]].label);
        if (key>=0) tv_rows[key]=tv_rows[key]==ui.total ? i : ui.total+1;
    }
    return tv_rows[TV_UP]<ui.total || tv_rows[TV_DOWN]<ui.total ||
           tv_rows[TV_LEFT]<ui.total || tv_rows[TV_RIGHT]<ui.total ||
           tv_rows[TV_HOME]<ui.total || tv_rows[TV_OK]<ui.total || tv_rows[TV_YOUTUBE]<ui.total ||
           tv_rows[TV_NETFLIX]<ui.total || tv_rows[TV_PRIME]<ui.total || tv_rows[TV_DISNEY]<ui.total;
}
