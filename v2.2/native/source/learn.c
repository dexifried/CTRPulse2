#include "learn.h"
#include <string.h>

/* RXD can expose the carrier rather than the envelope. Estimate period
   from adjacent falling edges, then reconstruct the quiet intervals. */
Capture capture;
const char *const rx_names[RX_MODES]={"Auto","Raw","Burst","Direct RX","Direct Raw"};
const char *const rx_profiles[RX_PROFILES]={"96k stream","115k stream","38k fixed"};
static Wave canonical;
static Signal proposed;
static unsigned diff(uint32_t a,uint32_t b) { return a>b ? a-b : b-a; }
static bool near(unsigned a,unsigned b,unsigned limit) { return diff(a,b)<=limit; }

static bool comparable(const Wave *a,const Wave *b) {
    if (a->n!=b->n || !a->n || a->n>MAX_SEGMENTS || !near(a->hz,b->hz,1600)) return false;
    for (unsigned i=0;i<a->n;i++) {
        unsigned d=diff(a->us[i],b->us[i]);
        if (d>125 && d*8u>a->us[i]) return false;
    }
    return true;
}
bool captured_match(const Signal *a,const Signal *b) {
    if (a->raw!=b->raw) return false;
    return a->raw ? comparable(&a->wave,&b->wave) : codec_same(&a->msg,&b->msg);
}

static bool prefix(const Wave *w,unsigned offset,const Wave *match) {
    if (w->n-offset<match->n) return false;
    for (unsigned i=0;i<match->n;i++) {
        uint32_t d=diff(w->us[offset+i],match->us[i]);
        if (d>170 && d*6>match->us[i]) return false;
    }
    return true;
}
static bool is_repeat(InfraredProtocol p,const Wave *w,unsigned at) {
    unsigned n=w->n-at;
    const uint32_t *v=w->us+at;
    if (p==InfraredProtocolNEC || p==InfraredProtocolNECext ||
        p==InfraredProtocolNEC42 || p==InfraredProtocolNEC42ext)
        return n>=3 && near(v[0],9000,1100) && near(v[1],2250,400) && near(v[2],560,200);
    if (p==InfraredProtocolSamsung32)
        return n>=5 && near(v[0],4500,650) && near(v[1],4500,650) && near(v[2],550,200) &&
               near(v[3],1650,300) && near(v[4],550,200);
    return false;
}

/* Never discard the remainder of a compound remote signal just because
   the first part decoded. Keep unknown multi-command sequences as raw. */
static bool classify(Wave *w, Signal *out, bool measured) {
    InfraredMessage m={0};
    if (!codec_identify(w,&m)) return false;
    memset(&proposed,0,sizeof proposed);
    proposed.msg=m;
    for (unsigned alt=0;alt<=(unsigned)codec_toggle(m.protocol);alt++) {
        if (codec_render(&proposed,&canonical,FIRST_ONLY,alt)) return false;
        if (measured && !near(w->hz,canonical.hz,2400)) return false;
        if (!prefix(w,0,&canonical)) continue;
        unsigned j=canonical.n;
        while (j<w->n) {
            if (w->us[j]<3500) return false;
            ++j;
            if (prefix(w,j,&canonical)) j+=canonical.n;
            else if (is_repeat(m.protocol,w,j)) j+=(m.protocol==InfraredProtocolSamsung32 ? 5u:3u);
            else return false;
        }
        out->msg=m;
        return true;
    }
    return false;
}

static const char *from_periods(Capture *rx,uint32_t step,bool precise) {
    Wave *w=&rx->wave;
    rx->hz=(ARM_TICKS+step/2)/step;
    if (rx->hz<31500 || rx->hz>60700) return "Carrier outside range";
    w->hz=100*((rx->hz+50)/100);
    /* Estimates at the two edges can move a fraction of a percent. */
    if (w->hz<32000) w->hz=32000;
    if (w->hz>60000) w->hz=60000;
    /* Raw mode resolves short silences even when a missed pair of
       carrier cycles could look identical. Auto allows two missing pulses.
       Both modes require a second independently matching capture. */
    uint32_t split=precise?step+us_to_ticks(MIN_SPACE):step*7/2+1;
    unsigned first=0;
    for (unsigned j=1;j<=rx->n;j++) {
        if (j<rx->n && rx->ticks[j]-rx->ticks[j-1]<split) continue;
        if (j-first<3) {
            if (j==rx->n && w->n==2) {
                w->n=1;
                w->total=w->us[0];
                return "Only one burst and a stray pulse";
            }
            return "Stray pulse. Retry closer";
        }
        if (w->n>=MAX_SEGMENTS) return "Too many bursts";
        uint32_t end=rx->ticks[j-1]+step;
        w->us[w->n++]=ticks_to_us(end-rx->ticks[first]);
        if (j<rx->n) {
            if (w->n>=MAX_SEGMENTS) return "Too many pauses";
            w->us[w->n++]=ticks_to_us(rx->ticks[j]-end);
        }
        first=j;
    }
    if (w->n==1) {
        /* Keep a visible diagnostic. An isolated burst has no data gaps. */
        w->total=w->us[0];
        return "Only one burst received";
    }
    if (w->n<3 || !wave_check(w)) return "Timing outside limits";
    rx->method=RX_CARRIER;
    return NULL;
}

/* When only burst starts are visible the mark length cannot be measured.
   Infer only protocols with a recognizable leader, known length and checks
   on the data. In particular, do not guess an unobservable final SIRC bit. */
typedef struct {
    InfraredProtocol proto;
    unsigned n,pre,space,mark,zero,one;
} Pattern;
static const Pattern patterns[]={
    {InfraredProtocolNEC,       34,9000,4500,560,560,1690},
    {InfraredProtocolNEC42,     44,9000,4500,560,560,1690},
    {InfraredProtocolSamsung32, 34,4480,4480,560,560,1680},
    {InfraredProtocolPioneer,   34,8500,4225,500,500,1500},
    {InfraredProtocolRCA,       26,4000,4000,500,1000,2000},
    {InfraredProtocolKaseikyo,  50,3456,1728,432,432,1296},
};
static bool decode_starts(Wave *w,const uint32_t *t,unsigned n,InfraredMessage *msg) {
    if (n<3) return false;
    unsigned lead=ticks_to_us(t[1]-t[0]),best=600;
    const Pattern *p=NULL;
    for (unsigned i=0;i<sizeof patterns/sizeof *patterns;i++) {
        const Pattern *q=&patterns[i];
        unsigned d=diff(lead,q->pre+q->space);
        if (q->n==n && d<best) {p=q; best=d;}
    }
    if (!p) return false;
    w->n=2; w->hz=infrared_get_protocol_frequency(p->proto);
    w->us[0]=p->pre; w->us[1]=p->space;
    for (unsigned i=1;i+1<n;i++) {
        unsigned dt=ticks_to_us(t[i+1]-t[i]);
        unsigned us=dt<p->mark+(p->zero+p->one)/2 ? p->zero : p->one;
        /* Keep an ambiguity band around the decision boundary.
           Inverse fields or parity still have to agree in the codec. */
        if (diff(dt,p->mark+us)>(p->one-p->zero)/2-25) return false;
        w->us[w->n++]=p->mark;
        w->us[w->n++]=us;
    }
    w->us[w->n++]=p->mark;
    return wave_check(w) && codec_identify(w,msg) && msg->protocol==p->proto;
}
static bool from_starts(Capture *rx,Signal *out) {
    unsigned start=0;
    for (unsigned j=1;j<=rx->n;j++) {
        if (j<rx->n && rx->ticks[j]-rx->ticks[j-1]<us_to_ticks(16000)) continue;
        unsigned n=j-start;
        const uint32_t *t=rx->ticks+start;
        InfraredMessage m;
        if (!start) {
            if (!decode_starts(&rx->wave,t,n,&out->msg)) return false;
        } else if (n==2 && (out->msg.protocol==InfraredProtocolNEC ||
                             out->msg.protocol==InfraredProtocolNEC42) &&
                   near(ticks_to_us(t[1]-t[0]),11250,600)) {
            /* Confirmed short repeat, no new data. */
        } else if (n==3 && out->msg.protocol==InfraredProtocolSamsung32 &&
                   near(ticks_to_us(t[1]-t[0]),9000,600) && near(ticks_to_us(t[2]-t[1]),2200,380)) {
            /* Samsung repeat leader and its single data bit. */
        } else if (!decode_starts(&canonical,t,n,&m) || !codec_same(&out->msg,&m)) return false;
        start=j;
    }
    rx->method=RX_START;
    return true;
}

const char *capture_decode(Capture *rx,Signal *out,bool force_raw) {
    memset(out,0,sizeof *out);
    rx->method=RX_NONE;
    rx->hz=0;
    Wave *w=&rx->wave;
    w->hz=w->total=w->n=0;
    if (!rx->n) return "No light detected on RXD";
    if (rx->n>=RX_CAPACITY) return "Recording too long. Tap briefly";
    if (rx->n<5) return "Too few pulses";
    uint16_t hist[35]={0};
    unsigned peak=0;
    for (uint32_t i=1;i<rx->n;i++) {
        if (rx->ticks[i]<=rx->ticks[i-1] || rx->ticks[i]>us_to_ticks(MAX_US))
            return "Invalid edge time";
        unsigned d=ticks_to_us(rx->ticks[i]-rx->ticks[i-1]);
        if (d>=15 && d<=33 && ++hist[d]>hist[peak]) peak=d;
    }
    if (!peak && !force_raw) {
        if (from_starts(rx,out)) return NULL;
        w->n=w->total=0;
        if (rx->n>(MAX_SEGMENTS+1)/2) return "No carrier detected";
        for (uint32_t i=0;i<rx->n;i++) {
            uint32_t width=rx->widths[i];
            if (width<us_to_ticks(MIN_US) || width>us_to_ticks(MAX_MARK)) return "No carrier detected";
            w->us[w->n++]=ticks_to_us(width);
            if (i+1<rx->n) {
                uint32_t dt=rx->ticks[i+1]-rx->ticks[i];
                if (width>=dt) return "Overlapping pulses";
                w->us[w->n++]=ticks_to_us(dt-width);
            }
        }
        w->hz=38000;
        if (!wave_check(w) || !classify(w,out,false)) return "Unidentified envelope";
        w->hz=infrared_get_protocol_frequency(out->msg.protocol);
        rx->method=RX_LEVEL;
        return NULL;
    }
    if (!peak) return "Raw needs visible carrier";
    uint32_t sum=0, count=0, step=us_to_ticks(peak);
    for (uint32_t i=1;i<rx->n;i++) {
        unsigned dt=rx->ticks[i]-rx->ticks[i-1];
        if (diff(dt,step)*5<=step) { sum+=dt; count++; }
    }
    if (!count || count*10<rx->n*6) return "Sparse pulses. Change aim";
    const char *error=from_periods(rx,(sum+count/2)/count,force_raw);
    if (error) return error;
    if (!force_raw && classify(w,out,true)) return NULL;
    out->raw=true;
    out->wave=*w;
    out->duty_ppm=166667;
    return NULL;
}
