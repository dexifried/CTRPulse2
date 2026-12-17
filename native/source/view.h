#pragma once
#include "wave.h"

typedef enum { GRID, LIST, LEARN, DETAILS } Layout;
enum Touch { PREV=32, NEXT, LEFT_BTN, CENTER_BTN, RIGHT_BTN, NONE_BTN };
enum Tone { QUIET, GOOD, WARN, BAD, LIVE };
typedef struct {
    Layout layout;
    enum Tone tone;
    bool power,selected_power;
    unsigned count,focus;
    char chapter[56],title[72],sub[88],mode[16],info[48],right[54];
    char notice[84],hint[100],bottom[54],page[24],guide[64];
    char keys[MAX_KEYS][56], notes[MAX_KEYS][48], foot[3][32];
    char detail[7][68];
} View;
int hit_test(Layout layout,int x,int y);
void draw_view(uint8_t *top,uint8_t *bottom,const View *v,const Wave *w);
