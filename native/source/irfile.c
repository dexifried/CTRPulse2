#include "irfile.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

typedef struct {const char *p,*end;} Slice;
static bool ws(char c) { return c==' ' || c=='\t' || c=='\r'; }
static void trim(Slice *s) {
    while (s->p<s->end && ws(*s->p)) s->p++;
    while (s->p<s->end && ws(s->end[-1])) s->end--;
}
static bool equal(Slice s,const char *name) {
    return (size_t)(s.end-s.p)==strlen(name) && !memcmp(s.p,name,s.end-s.p);
}
static bool take(Slice s,char *out,size_t n) {
    size_t len=s.end-s.p;
    if (!len || len>=n) return false;
    for (size_t i=0;i<len;i++) {
        unsigned c=(unsigned char)s.p[i];
        if (c<32 || c==127) return false;
        out[i]=(char)c;
    }
    out[len]=0;
    return true;
}
static bool next(Slice *s,Slice *key,Slice *val) {
    while (s->p<s->end) {
        const char *e=memchr(s->p,'\n',s->end-s->p);
        Slice row={s->p,e?e:s->end};
        s->p=e?e+1:s->end;
        trim(&row);
        if (row.p==row.end || *row.p=='#') continue;
        const char *sep=memchr(row.p,':',row.end-row.p);
        *key=(Slice){row.p,sep?sep:row.end};
        *val=(Slice){sep?sep+1:row.end,row.end};
        trim(key); trim(val);
        return true;
    }
    return false;
}
static int hexval(char c) {
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}
static bool le32(Slice val,uint32_t *out) {
    uint32_t n=0;
    for (unsigned i=0;i<4;i++) {
        trim(&val);
        if (val.end-val.p<2) return false;
        int hi=hexval(*val.p++),lo=hexval(*val.p++);
        if (hi<0 || lo<0) return false;
        n|=(uint32_t)(hi*16+lo)<<(i*8);
        if (i<3 && (val.p==val.end || !ws(*val.p))) return false;
    }
    *out=n;
    return val.p==val.end;
}
static bool number(Slice *s,uint32_t *out) {
    uint32_t n=0;
    const char *start=s->p;
    while (s->p<s->end && *s->p>='0' && *s->p<='9') {
        if (n>1000000u) return false;
        n=n*10+(unsigned)(*s->p++-'0');
    }
    if (s->p==start || (s->p<s->end && !ws(*s->p))) return false;
    *out=n;
    trim(s);
    return true;
}
static bool duty(Slice val,uint32_t *out) {
    if (equal(val,"1") || equal(val,"1.0") || equal(val,"1.000000")) {
        *out=1000000; return true;
    }
    if (val.p<val.end && *val.p=='0') val.p++;
    if (val.p==val.end || *val.p++!='.' || val.end-val.p>9) return false;
    uint32_t n=0,base=100000;
    while (val.p<val.end) {
        unsigned c=(unsigned char)*val.p++;
        if (c<'0' || c>'9') return false;
        n+=(c-'0')*base; base/=10;
    }
    *out=n;
    return n!=0;
}
const char *ir_index(Remote *doc,const char *data,size_t size) {
    doc->count=0; doc->bytes=0; doc->data=NULL; doc->library=false;
    if (!data || size>MAX_FILE || !size || memchr(data,0,size)) return "Empty, binary or over 1 MiB";
    Slice s={data,data+size},key,val;
    if (size>=3 && !memcmp(data,"\xef\xbb\xbf",3)) s.p+=3;
    if (!next(&s,&key,&val) || !equal(key,"Filetype")) return "Missing Flipper IR header";
    doc->library=equal(val,"IR library file");
    if (!doc->library && !equal(val,"IR signals file")) return "Unknown IR file type";
    if (!next(&s,&key,&val) || !equal(key,"Version") || !equal(val,"1")) return "Need IR format version 1";
    unsigned n=0;
    while (next(&s,&key,&val)) {
        if (!equal(key,"name")) {
            if (!n) return "Missing button name";
            continue;
        }
        if (n==MAX_ENTRIES) return "Over 2048 entries";
        Entry *e=&doc->entries[n];
        if (!take(val,e->label,sizeof e->label)) return "Invalid button name";
        e->start=key.p-data;
        e->end=size;
        if (n) doc->entries[n-1].end=e->start;
        ++n;
    }
    if (!n && doc->library) return "Library has no buttons";
    doc->count=n; doc->data=data; doc->bytes=size;
    return NULL;
}

const char *ir_get(const Remote *doc,unsigned index,Signal *sig) {
    memset(sig,0,sizeof *sig);
    if (!doc->data || index>=doc->count) return "Choose a button";
    const Entry *e=doc->entries+index;
    Slice s={doc->data+e->start,doc->data+e->end},k,v;
    unsigned seen=0;
    uint32_t bits=0,value=0;
    while (next(&s,&k,&v)) {
        const char *const names[]={"name","type","protocol","address","command","frequency","duty_cycle","data","bits","value"};
        unsigned i=0;
        while (i<10 && !equal(k,names[i])) i++;
        if (i==10 || (seen&(1u<<i))) return "Unknown or repeated field";
        seen|=1u<<i;
        switch (i) {
        case 0:
            if (!take(v,sig->name,sizeof sig->name)) return "Bad label";
            break;
        case 1:
            sig->raw=equal(v,"raw");
            if (!sig->raw && !equal(v,"parsed")) return "Unknown signal type";
            break;
        case 2: {
            char p[22];
            if (!take(v,p,sizeof p)) return "Bad protocol";
            sig->msg.protocol=infrared_get_protocol_by_name(p);
            if (sig->msg.protocol==InfraredProtocolUnknown) return "Unsupported protocol";
            break;
        }
        case 3: if (!le32(v,&sig->msg.address)) return "Bad address"; break;
        case 4: if (!le32(v,&sig->msg.command)) return "Bad command"; break;
        case 5: if (!number(&v,&sig->wave.hz) || v.p!=v.end) return "Bad carrier"; break;
        case 6: if (!duty(v,&sig->duty_ppm)) return "Bad duty cycle"; break;
        case 7: {
            Wave *w=&sig->wave;
            uint32_t n;
            while (v.p<v.end) {
                if (!number(&v,&n) || !n) return "Invalid duration";
                if (w->n==MAX_SEGMENTS) {
                    if (v.p!=v.end) return "Over 1024 timings";
                    sig->tail_us=n;
                } else w->us[w->n++]=n;
            }
            if (w->n && !(w->n&1)) sig->tail_us=w->us[--w->n];
            break;
        }
        case 8: if (!number(&v,&bits) || v.p!=v.end) return "Invalid bit count"; break;
        case 9: if (!le32(v,&value)) return "Invalid wire value"; break;
        }
    }
    if (seen&0x300u) {
        /* Some NEC exports also contain a human-readable MSB-first word.
           Require it to encode exactly the same four bytes as the fields. */
        if (seen!=0x31fu || bits!=32 || sig->msg.protocol!=InfraredProtocolNEC ||
            !codec_valid(&sig->msg)) return "Invalid NEC metadata";
        uint8_t a=sig->msg.address,c=sig->msg.command;
        uint8_t bytes[4]={a,(uint8_t)~a,c,(uint8_t)~c};
        uint32_t expected=0;
        for (unsigned b=0;b<4;b++)
            for (unsigned j=0;j<8;j++)
                expected|=((bytes[b]>>j)&1u)<<(8*b+7-j);
        if (value!=expected) return "NEC metadata conflicts";
        seen=0x1f;
    }
    if (seen!=(sig->raw?0xe3u:0x1fu)) return "Incomplete IR entry";
    if (!sig->raw) return codec_valid(&sig->msg)?NULL:"Address or command too large";
    if (sig->wave.hz<32000 || sig->wave.hz>60000) return "Carrier outside 32-60 kHz";
    if (sig->tail_us>MAX_SPACE || !wave_check(&sig->wave)) return "Raw timing outside limits";
    return NULL;
}

#define PUT(...) do { int count=snprintf(b,size,__VA_ARGS__); \
    if (count<0 || (size_t)count>=size) return 0; \
    b+=count; size-=count; } while (0)
size_t ir_format(const Signal *sig,char *buf,size_t size) {
    char *b=buf;
    size_t len=strnlen(sig->name,LABEL_BYTES);
    if (!len || len>=LABEL_BYTES || ws(sig->name[0]) || ws(sig->name[len-1])) return 0;
    for (size_t j=0;j<len;j++) if ((unsigned char)sig->name[j]<32 || sig->name[j]==127) return 0;
    PUT("#\nname: %s\n",sig->name);
    if (!sig->raw) {
        if (!codec_valid(&sig->msg)) return 0;
        PUT("type: parsed\nprotocol: %s\n",infrared_get_protocol_name(sig->msg.protocol));
        for (int j=0;j<2;j++) {
            unsigned v=j ? sig->msg.command:sig->msg.address;
            PUT("%s: %02X %02X %02X %02X\n",j?"command":"address",v&255,(v>>8)&255,(v>>16)&255,v>>24);
        }
    } else {
        if (!sig->wave.n || sig->wave.n>MAX_SEGMENTS || !(sig->wave.n&1)) return 0;
        unsigned ppm=sig->duty_ppm?sig->duty_ppm:166667;
        if (ppm>1000000) return 0;
        PUT("type: raw\nfrequency: %u\nduty_cycle: %u.%06u\ndata:",(unsigned)sig->wave.hz,ppm/1000000,ppm%1000000);
        for (unsigned i=0;i<sig->wave.n;i++) PUT(" %u",(unsigned)sig->wave.us[i]);
        if (sig->tail_us) PUT(" %u",(unsigned)sig->tail_us);
        PUT("\n");
    }
    return b-buf;
}
bool ir_power(const Signal *sig) {
    const char *t=sig->name;
    if (!sig->raw && ((sig->msg.protocol==InfraredProtocolSamsung32 && sig->msg.address==7 && sig->msg.command==2)
        || (sig->msg.protocol==InfraredProtocolNEC && sig->msg.address==4 && sig->msg.command==8))) return true;
    if (!strcasecmp(t,"off") || !strcasecmp(t,"on")) return true;
    for (;*t;++t)
        if (!strncasecmp(t,"power",5) || !strncasecmp(t,"pwr",3) || !strncasecmp(t,"on/off",6)
            || !strncasecmp(t,"standby",7)) return true;
    return false;
}
