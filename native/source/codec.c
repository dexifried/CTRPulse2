#include "codec.h"
#include <setjmp.h>
#include <string.h>
#include <stdlib.h>

/* The upstream codec needs only transient objects. One call owns the
   arena, on the main thread, entirely outside any optical operation.
   Error branches in upstream Furi code must not terminate Homebrew Launcher. */
static uint64_t arena[2048];
static size_t head;
static jmp_buf failed;
_Noreturn void codec_abort(void) { longjmp(failed,1); }
void *codec_alloc(size_t n) {
    if (!n || n > sizeof(arena)-16) codec_abort();
    size_t units=(n+7)/8+1; /* room for aligned stores at the tail of a bit array */
    if (head+units>sizeof(arena)/sizeof(*arena)) codec_abort();
    void *p=arena+head;
    head+=units;
    return memset(p,0,units*8);
}
void codec_free(void *p) { (void)p; }

bool codec_same(const InfraredMessage *a,const InfraredMessage *b) {
    return a->address==b->address && a->command==b->command && a->protocol==b->protocol;
}
bool codec_toggle(InfraredProtocol p) {
    return p==InfraredProtocolRC5 || p==InfraredProtocolRC5X || p==InfraredProtocolRC6;
}
bool codec_valid(const InfraredMessage *msg) {
    if ((unsigned)msg->protocol>=InfraredProtocolMAX) return false;
    unsigned a=infrared_get_protocol_address_length(msg->protocol);
    unsigned c=infrared_get_protocol_command_length(msg->protocol);
    return a && c && (a>=32 || !(msg->address>>a)) && (c>=32 || !(msg->command>>c));
}
unsigned codec_frames(const Signal *key,unsigned requested) {
    unsigned n=1;
    if (!key->raw && (unsigned)key->msg.protocol<InfraredProtocolMAX)
        n=infrared_get_protocol_min_repeat_count(key->msg.protocol);
    return requested>n ? requested : n;
}
static bool append(Wave *out,uint32_t us,bool on) {
    if (!us || us>MAX_SPACE) return false;
    if (!out->n && !on) return true;  /* remove only the initial idle */
    if ((out->n & 1u)==(unsigned)on) {
        out->us[out->n-1]+=us;
        return out->us[out->n-1]<=MAX_SPACE;
    }
    if (out->n>=MAX_SEGMENTS) return false;
    out->us[out->n++]=us;
    return true;
}

static const char *render_frames(const Signal *key,Wave *out,unsigned frames,bool toggle) {
    if (key->raw) {
        *out=key->wave;
        if (!wave_check(out)) return "Raw timing outside limits";
        uint32_t gap=key->tail_us ? key->tail_us : 45000;
        for (unsigned r=1;r<frames;r++) {
            if (!append(out,gap,false)) return "Raw repeat too long";
            for (unsigned j=0;j<key->wave.n;j++)
                if (!append(out,key->wave.us[j],!(j&1u))) return "Raw repeat too long";
        }
    } else {
        if (!codec_valid(&key->msg)) return "Invalid address or command";
        InfraredEncoderHandler *enc=infrared_alloc_encoder();
        infrared_reset_encoder(enc,&key->msg);
        /* A fresh Flipper encoder starts at toggle=0. Advance it once for
           an alternate physical keypress, never between repeats of a press. */
        if (toggle && codec_toggle(key->msg.protocol))
            infrared_reset_encoder(enc,&key->msg);
        out->hz=infrared_get_protocol_frequency(key->msg.protocol);
        for (unsigned frame=0;frame<frames;frame++) {
            for (unsigned i=0;;++i) {
                if (i>=2048) return "Codec did not end frame";
                bool on=false;
                uint32_t us=0;
                InfraredStatus rc=infrared_encode(enc,&us,&on);
                if (rc!=InfraredStatusOk && rc!=InfraredStatusDone) return "Codec error";
                /* Preserve the field-tested CTR Pulse 1.1 Samsung timing,
                   including the exact SIR byte stream, for the first frame. */
                if (!frame && key->msg.protocol==InfraredProtocolSamsung32) {
                    if (us==4500) us=4480;
                    else if (us==550) us=560;
                    else if (us==1650) us=1680;
                }
                if (!append(out,us,on)) return "Frame sequence too long";
                if (rc==InfraredStatusDone) break;
            }
        }
        infrared_free_encoder(enc);
    }
    if (out->n && !(out->n&1)) --out->n;
    return wave_check(out) ? NULL : "Timing limit. Use Auto frames";
}
const char *codec_render(const Signal *key,Wave *out,unsigned requested,bool toggle) {
    if (!key || !out || out==&key->wave) return "Invalid source";
    out->total=out->hz=out->n=0;
    head=0;
    if (setjmp(failed)) { out->n=out->total=0; return "Codec rejected button"; }
    unsigned frames=requested==FIRST_ONLY ? 1 : codec_frames(key,requested);
    if (!frames || frames>MAX_FRAMES) return "Frame count outside limits";
    const char *e=render_frames(key,out,frames,toggle);
    if (e) out->n=out->total=0;
    return e;
}

bool codec_identify(const Wave *w,InfraredMessage *out) {
    if (!w || !out || !w->n || w->n>MAX_SEGMENTS || !(w->n&1)) return false;
    head=0;
    if (setjmp(failed)) return false;
    InfraredDecoderHandler *dec=infrared_alloc_decoder();
    const InfraredMessage *msg=infrared_decode(dec,false,180000);
    for (unsigned i=0;i<w->n && !msg;i++) msg=infrared_decode(dec,!(i&1u),w->us[i]);
    if (!msg) msg=infrared_check_decoder_ready(dec);
    if (!msg) msg=infrared_decode(dec,false,180000);
    bool valid=msg && codec_valid(msg) && !msg->repeat;
    if (valid) *out=*msg;
    infrared_free_decoder(dec);
    return valid;
}
