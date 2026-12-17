#include "view.h"
#include <string.h>

/* Rotated BGR8 buffers. All layout and font work happens outside RX and TX. */
enum {
    INK=0x0b1220, PANEL=0x172438, RAISED=0x20334a, EDGE=0x2b4055,
    WHITE=0xf4f7fc, TEXT=0xc2cfdf, MUTED=0x97abc4, MINT=0x64eed0,
    CORAL=0xff8a83, GOLD=0xffca79, BLUE=0x89bcff, TURQ=0x113838
};
enum Face { TINY, BODY, LABEL, BIG, TITLE, FACES };
static const int baseline[FACES]={9,11,12,13,19};
extern const uint8_t pulse_font[];
static const uint8_t *font[FACES][95];
static uint8_t *fb;
static int width;
static void init_font(void) {
    const uint8_t *p=pulse_font;
    for (int face=0;face<FACES;face++) for (int c=0;c<95;c++) {
        font[face][c]=p; p+=5+p[3]*p[4];
    }
}
static inline uint8_t *at(int x,int y) { return fb+3*(240*x+239-y); }
static void rect(int x,int y,int w,int h,uint32_t c) {
    if (x<0) { w+=x; x=0; }
    if (y<0) { h+=y; y=0; }
    if (x+w>width) w=width-x;
    if (y+h>240) h=240-y;
    if (w<=0 || h<=0) return;
    for (int i=x;i<x+w;i++) {
        uint8_t *p=at(i,y+h-1);
        for (int j=0;j<h;j++) {
            *p++=(uint8_t)c; *p++=(uint8_t)(c>>8); *p++=(uint8_t)(c>>16);
        }
    }
}
static void tile(int x,int y,int w,int h,uint32_t c) {
    rect(x+3,y,w-6,h,c);
    rect(x+1,y+1,2,h-2,c); rect(x+w-3,y+1,2,h-2,c);
    rect(x,y+3,1,h-6,c); rect(x+w-1,y+3,1,h-6,c);
}
static const uint8_t *glyph(enum Face f,unsigned char c) {
    return font[f][(c>=32 && c<=126 ? c:'?')-32];
}
static int measure(enum Face f,const char *s) {
    int pixels=0;
    for (;*s;s++) pixels+=glyph(f,(unsigned char)*s)[0];
    return pixels;
}
static void character(int x,int y,const uint8_t *p,uint32_t c) {
    int w=p[3],h=p[4];
    x+=(int8_t)p[1]; y+=(int8_t)p[2]; p+=5;
    for (int j=0;j<h;j++) for (int i=0;i<w;i++) {
        unsigned alpha=*p++;
        if (!alpha || (unsigned)(x+i)>=(unsigned)width || (unsigned)(y+j)>=240) continue;
        uint8_t *target=at(x+i,y+j);
        for (int z=0;z<3;z++)
            target[z]=(uint8_t)((target[z]*(255-alpha)+((c>>(z*8))&255)*alpha+127)/255);
    }
}
enum Align { LEFT, MIDDLE, RIGHT };
static void text(int x,int y,int w,enum Face f,const char *s,uint32_t c,enum Align align) {
    int full=measure(f,s);
    bool cut=full>w;
    if (!cut && align==MIDDLE) x+=(w-full)/2;
    if (!cut && align==RIGHT) x+=w-full;
    y+=baseline[f];
    if (cut) w-=3*glyph(f,'.')[0];
    while (*s) {
        const uint8_t *g=glyph(f,(uint8_t)*s++);
        if (cut && w<g[0]) break;
        character(x,y,g,c);
        w-=g[0]; x+=g[0];
    }
    if (cut) for (int i=0;i<3;i++) {
        const uint8_t *g=glyph(f,'.');
        character(x,y,g,c); x+=g[0];
    }
}
static uint32_t accent(const View *v) {
    switch (v->tone) {
        case GOOD:return MINT;
        case WARN:return GOLD;
        case BAD:return CORAL;
        case LIVE:return BLUE;
        default:return WHITE;
    }
}
static void plot(const Wave *w,uint32_t color) {
    tile(15,107,370,47,PANEL);
    for (int x=24;x<378;x+=22) rect(x,112,1,37,RAISED);
    for (int y=116;y<150;y+=14) rect(20,y,360,1,RAISED);
    if (!w || !w->total || !w->n || w->n>MAX_SEGMENTS) {
        rect(24,131,352,1,EDGE);
        return;
    }
    unsigned t=0;
    int prev=24;
    for (unsigned i=0;i<w->n;i++) {
        t+=w->us[i];
        int px=24+(int)((t*352u+w->total/2)/w->total);
        if (!(i&1u)) {
            rect(prev,117,px-prev+1,27,TURQ);
            rect(prev,116,1,29,color); rect(px,116,1,29,color);
            rect(prev,116,px-prev+1,2,color);
        } else rect(prev,143,px-prev+1,2,MUTED);
        prev=px;
    }
}
static void upper(const View *v,const Wave *w) {
    rect(0,0,400,240,INK);
    const int heights[5]={6,14,22,10,5};
    for (int i=0;i<5;i++) rect(16+i*5,18-heights[i]/2,3,heights[i],i==4?GOLD:MINT);
    text(48,9,118,BIG,"CTR Pulse",WHITE,LEFT);
    text(134,12,30,TINY,"2.2",MUTED,LEFT);
    text(166,11,135,BODY,v->info,MUTED,RIGHT);
    tile(311,7,74,23,RAISED);
    text(311,12,74,TINY,v->mode,MINT,MIDDLE);
    rect(16,36,368,1,EDGE);
    text(16,43,368,TINY,v->chapter,MINT,LEFT);
    if (v->layout==DETAILS) {
        for (int i=0;i<7;i++)
            text(16,62+i*17,368,BODY,v->detail[i],i%2?TEXT:WHITE,LEFT);
    } else {
        text(15,57,370,TITLE,v->title,WHITE,LEFT);
        text(16,86,368,BODY,v->sub,TEXT,LEFT);
        if (v->extra[0][0]) {
            tile(15,107,370,68,PANEL);
            for (int j=0;j<3;j++)
                text(24,112+20*j,352,j==0?LABEL:BODY,v->extra[j],j==0?MINT:TEXT,LEFT);
        } else {
            plot(w,v->tone==LIVE?BLUE:MINT);
            text(16,161,212,TINY,v->layout==LEARN?"RECEIVED SIGNAL":"PLANNED SIGNAL",MUTED,LEFT);
            text(176,159,208,BODY,v->right,TEXT,RIGHT);
        }
    }
    tile(12,182,376,49,PANEL);
    rect(19,192,3,28,accent(v));
    text(30,188,349,LABEL,v->notice,accent(v),LEFT);
    text(30,208,349,BODY,v->hint,TEXT,LEFT);
}
static void arrow(int x,int y,int step) {
    tile(x,y,32,28,RAISED);
    for (int i=0;i<6;++i) {
        rect(x+15+step*(2-i),y+13-i,3,2,WHITE);
        rect(x+15+step*(2-i),y+13+i,3,2,WHITE);
    }
}
int hit_test(Layout layout,int x,int y) {
    if (x<0 || x>=320 || y<0 || y>=240) return NONE_BTN;
    if (y<34 && layout==TV_GRID && x>=218 && x<315) return APPS_BTN;
    if (y<34 && (layout==GRID || layout==WITH_TV || layout==LIST)) {
        if (x<42) return PREV;
        if (x>=278) return NEXT;
        if (layout==WITH_TV && x>=194 && x<276) return TV_BTN;
    }
    if (y>=36 && y<180 && x>=6 && x<314) {
        if ((layout==GRID || layout==WITH_TV || layout==TV_GRID || layout==FIRE_GRID) && (x-6)%104<100 && (y-36)%36<32)
            return (y-36)/36*3+(x-6)/104;
        if ((layout==LIST || layout==SIMPLE_LIST) && (y-36)%29<27) return (y-36)/29;
        if (layout==SETUP && y>=40 && (y-40)%47<42) return (y-40)/47;
    }
    if (y>=183 && y<219 && x>=6 && x<314 && (x-6)%104<100)
        return LEFT_BTN+(x-6)/104;
    return NONE_BTN;
}
static void lower(const View *v) {
    rect(0,0,320,240,INK);
    if (v->layout==GRID || v->layout==WITH_TV || v->layout==LIST) {
        arrow(6,4,-1); arrow(282,4,1);
        int count=measure(BODY,v->page);
        int right=v->layout==WITH_TV?187:272;
        text(46,10,right-52-count,BIG,v->bottom,WHITE,LEFT);
        text(right-90,11,90,BODY,v->page,MUTED,RIGHT);
        if (v->layout==WITH_TV) {
            tile(194,4,82,28,TURQ);
            text(194,10,82,LABEL,"TV pad",MINT,MIDDLE);
        }
    } else if (v->layout==TV_GRID) {
        text(9,9,208,BIG,v->bottom,WHITE,LEFT);
        tile(218,4,96,28,TURQ);
        text(218,10,96,LABEL,"Apps",MINT,MIDDLE);
    } else {
        text(10,9,300,BIG,v->bottom,WHITE,MIDDLE);
        rect(8,32,304,1,EDGE);
    }
    if (v->layout==GRID || v->layout==TV_GRID || v->layout==FIRE_GRID || v->layout==WITH_TV) {
        for (unsigned i=0;i<v->count && i<12;i++) {
            int x=6+(i%3)*104, y=36+(i/3)*36;
            bool active=i==v->focus;
            bool disabled=(v->disabled&(1u<<i))!=0;
            bool direction=(v->layout==TV_GRID || v->layout==FIRE_GRID) && (i==1 || i==3 || i==5 || i==7);
            bool app=v->layout==FIRE_GRID && i>=9;
            static const uint32_t service[]={0x592332,0x462032,0x103c55};
            uint32_t tint=disabled?MUTED:active?INK:direction?MINT:WHITE;
            tile(x,y,100,32,disabled?INK:active?(v->selected_power?GOLD:MINT):app?service[i-9]:direction?TURQ:PANEL);
            const char *label=v->keys[i];
            if (v->notes[i][0]) {
                text(x+4,y+2,92,LABEL,label,tint,MIDDLE);
                text(x+4,y+17,92,TINY,v->notes[i],active?INK:MUTED,MIDDLE);
            } else {
                enum Face f=measure(BIG,label)>92?BODY:BIG;
                if (direction && !disabled) {
                    int cx=x+19,cy=y+15;
                    for (int j=0;j<7;j++) {
                        int shift=(i==1 || i==3?1:-1)*(j-3);
                        if (i==3 || i==5) {
                            rect(cx+shift,cy-j,3,2,tint); rect(cx+shift,cy+j,3,2,tint);
                        } else {
                            rect(cx-j,cy+shift,2,3,tint); rect(cx+j,cy+shift,2,3,tint);
                        }
                    }
                }
                text(x+(direction?17:4),y+(f==BIG?7:9),direction?79:92,f,label,tint,MIDDLE);
            }
        }
    } else if (v->layout==LIST || v->layout==SIMPLE_LIST) {
        for (unsigned i=0;i<v->count && i<5;i++) {
            int y=36+29*i;
            bool a=i==v->focus;
            tile(6,y,308,27,a?MINT:PANEL);
            int note=measure(TINY,v->notes[i]);
            if (note>122) note=122;
            text(16,y+5,278-note,LABEL,v->keys[i],a?INK:WHITE,LEFT);
            text(304-note,y+7,note,TINY,v->notes[i],a?INK:MUTED,RIGHT);
        }
    } else {
        for (unsigned i=0;i<3;i++) {
            int y=40+i*47;
            tile(6,y,308,42,((v->layout==LEARN || v->layout==SETUP) && i==v->focus)?TURQ:PANEL);
            text(17,y+5,286,LABEL,v->keys[i],i==v->focus?MINT:WHITE,LEFT);
            text(17,y+23,286,BODY,v->notes[i],TEXT,LEFT);
        }
    }
    for (int i=0;i<3;i++) {
        int x=6+i*104;
        uint32_t fill=i==1?(v->power?GOLD:BLUE):RAISED;
        tile(x,184,100,34,fill);
        text(x+3,193,94,LABEL,v->foot[i],i==1?INK:WHITE,MIDDLE);
    }
    text(6,224,308,TINY,v->guide,MUTED,MIDDLE);
}
void draw_view(uint8_t *top,uint8_t *bottom,const View *v,const Wave *w) {
    if (!font[0][0]) init_font();
    fb=top; width=400; upper(v,w);
    fb=bottom; width=320; lower(v);
}
