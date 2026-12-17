#include "adb.h"
#include "identity.h"
#include <stdio.h>
#include <string.h>

/* Classic TCP ADB, 24-byte little-endian headers, one active channel.
   Each OPEN refers to one fixed button service. No persistent shell. */
enum { CNXN=0x4e584e43, AUTH=0x48545541, OPEN=0x4e45504f, OKAY=0x59414b4f,
       WRTE=0x45545257, CLSE=0x45534c43, STLS=0x534c5453,
       PAYLOAD=4096, VERSION=0x01000000, MAX_KEYS_WAITING=4 };
Fire fire;
const char *const fire_labels[FK_COUNT]={
    "Menu","Up","Home","Left","OK","Right","Back","Down","Play / pause",
    "Rewind","Fast forward","YouTube","Netflix","Prime Video","Disney+"
};
static const unsigned keycodes[]={82,19,3,21,23,22,4,20,85,89,90};
_Static_assert(sizeof keycodes/sizeof *keycodes==FK_YOUTUBE,"Fire key order");
static const char *const apps[][2]={
    {"com.amazon.firetv.youtube","com.google.android.youtube.tv"},
    {"com.netflix.ninja",NULL},
    {"com.amazon.firebat","com.amazon.avod.thirdpartyclient"},
    {"com.disney.disneyplus",NULL}
};
_Static_assert(sizeof apps/sizeof *apps==FK_COUNT-FK_YOUTUBE,"App order");
static struct {
    uint8_t from[24+PAYLOAD+1],to[24+PAYLOAD];
    size_t have,need,pos,end;
    uint64_t expires;
    uint32_t channel,peer;
    uint8_t auth,keys[MAX_KEYS_WAITING],current,alternative;
    bool connected,again;
    char response[1537];
    size_t used;
} link;

static uint32_t get32(const uint8_t *s) {
    return s[0]|(s[1]<<8)|(s[2]<<16)|((uint32_t)s[3]<<24);
}
static void put32(uint8_t *p,uint32_t v) {
    p[0]=v; p[1]=v>>8; p[2]=v>>16; p[3]=v>>24;
}
static uint32_t checksum(const uint8_t *p,uint32_t n) {
    uint32_t sum=0;
    for (uint32_t i=0;i<n;i++) sum+=p[i];
    return sum;
}
static void show(enum FireStage state,const char *msg,bool error) {
    fire.stage=state; fire.problem=error;
    snprintf(fire.status,sizeof fire.status,"%s",msg);
    fire.changed++;
}
void adb_reset(void) {
    memset(&link,0,sizeof link);
    link.need=24;
    fire.device[0]=0;
    fire.active=false;
    fire.queued=0;
    show(FIRE_OFF,"Ready to connect",false);
}
void adb_fail(const char *reason) {
    adb_reset();
    show(FIRE_ERROR,reason,true);
}
static void packet(uint32_t cmd,uint32_t a,uint32_t b,const void *payload,size_t n) {
    if (n>PAYLOAD || link.end!=link.pos) { adb_fail("ADB send queue error"); return; }
    uint8_t *p=link.to;
    put32(p,cmd); put32(p+4,a); put32(p+8,b); put32(p+12,n);
    put32(p+16,checksum(payload,n)); put32(p+20,~cmd);
    if (n) memcpy(p+24,payload,n);
    link.pos=0; link.end=24+n;
}
void adb_begin(uint64_t now) {
    adb_reset();
    show(FIRE_AUTH,"Waiting for Fire TV",false);
    link.expires=now+10000;
    packet(CNXN,VERSION,PAYLOAD,"host::",7);
}
size_t adb_outgoing(const uint8_t **bytes) {
    *bytes=link.to+link.pos;
    return link.end-link.pos;
}
void adb_sent(size_t n) {
    if (n>link.end-link.pos) { adb_fail("ADB send size error"); return; }
    link.pos+=n;
}
uint8_t *adb_incoming(size_t *n) {
    *n=link.need-link.have;
    return link.from+link.have;
}
static void handshake(uint32_t cmd,uint32_t a,uint32_t b,uint8_t *p,uint32_t n,uint64_t now) {
    if (cmd==STLS) { adb_fail("Use Fire OS network ADB"); return; }
    if (cmd==CNXN) {
        if (a<VERSION || b<512 || n<8 || memcmp(p,"device::",8)) {
            adb_fail("Unexpected Fire TV reply"); return;
        }
        const char *name=strstr((const char *)p,"ro.product.model=");
        if (name) {
            name+=strlen("ro.product.model=");
            unsigned i=0;
            while (name[i] && name[i]!=';' && i+1<sizeof fire.device) {
                unsigned char c=name[i];
                fire.device[i]=c>=32 && c<127?(char)c:'?'; i++;
            }
            fire.device[i]=0;
        }
        if (!fire.device[0]) strcpy(fire.device,"Fire TV");
        link.connected=true;
        link.expires=0;
        show(FIRE_ON,"Connected. Choose a button.",false);
        return;
    }
    if (cmd!=AUTH || a!=1 || b || n!=20) { adb_fail("Unexpected ADB challenge"); return; }
    if (!link.auth) {
        uint8_t sig[256];
        if (!identity_sign(p,sig)) { adb_fail("Signing failed"); return; }
        packet(AUTH,2,0,sig,sizeof sig);
        link.auth=1; link.expires=now+12000;
        show(FIRE_AUTH,"Checking the 3DS key",false);
    } else if (link.auth==1) {
        const char *pub=identity_public();
        if (!*pub) { adb_fail("Missing public key"); return; }
        packet(AUTH,3,0,pub,strlen(pub)+1);
        link.auth=2; link.expires=now+90000;
        show(FIRE_APPROVE,"Approve USB debugging on your TV",false);
    } else adb_fail("TV declined. Check authorization");
}
bool fire_press(unsigned k) {
    if (k>=FK_COUNT || fire.stage!=FIRE_ON || !link.connected ||
        fire.queued>=MAX_KEYS_WAITING) return false;
    if (k>=FK_YOUTUBE && (fire.queued || fire.active)) return false;
    if ((fire.active && link.current>=FK_YOUTUBE) ||
        (fire.queued && link.keys[fire.queued-1]>=FK_YOUTUBE)) return false;
    link.keys[fire.queued++]=(uint8_t)k;
    fire.changed++;
    return true;
}
static void send_action(uint64_t now) {
    unsigned k=link.current;
    char service[256],status[68];
    if (k<FK_YOUTUBE) {
        snprintf(service,sizeof service,"shell:input keyevent %u && echo CTR_OK",keycodes[k]);
    } else {
        const char *pkg=apps[k-FK_YOUTUBE][link.alternative/2];
        if (!pkg) { adb_fail("Unknown TV application"); return; }
        snprintf(service,sizeof service,
            "shell:am start -a android.intent.action.MAIN -c android.intent.category.%s -p %s && echo CTR_OK",
            (link.alternative&1)?"LEANBACK_LAUNCHER":"LAUNCHER",pkg);
    }
    if (++link.channel==0) link.channel=1;
    link.used=0; link.response[0]=0; link.peer=0;
    link.expires=now+(k>=FK_YOUTUBE?12000:6500);
    fire.active=true;
    snprintf(status,sizeof status,"%s    /    %s",fire_labels[k],k>=FK_YOUTUBE?"Opening":"Sending");
    show(FIRE_ON,status,false);
    packet(OPEN,link.channel,0,service,strlen(service)+1);
}
static void finish_action(void) {
    const char *r=link.response;
    bool ok=strstr(r,"CTR_OK") && !strstr(r,"Error:") && !strstr(r,"Error type") &&
        !strstr(r,"Exception") && !strstr(r,"unable to resolve") && !strstr(r,"not found");
    unsigned k=link.current;
    if (k>=FK_YOUTUBE && !ok && link.alternative<3 &&
        apps[k-FK_YOUTUBE][(link.alternative+1)/2]) {
        link.alternative++; link.again=true;
        return;
    }
    fire.active=false;
    char status[74];
    snprintf(status,sizeof status,"%s    /    %s",fire_labels[k],ok?"Command accepted":
        k>=FK_YOUTUBE?"Unavailable on this TV":"Key command failed");
    if (!ok) fire.queued=0;
    show(FIRE_ON,status,!ok);
}
static void handle(uint32_t cmd,uint32_t a,uint32_t b,uint8_t *p,uint32_t n,uint64_t now) {
    if (!link.connected) { handshake(cmd,a,b,p,n,now); return; }
    if (!fire.active || link.again || b!=link.channel || (link.peer && link.peer!=a)) {
        adb_fail("Wrong ADB channel"); return;
    }
    if (cmd==OKAY && !link.peer && a && !n) { link.peer=a; return; }
    if (cmd==WRTE && link.peer && a==link.peer) {
        size_t room=sizeof link.response-1-link.used;
        if (n>room) { adb_fail("Unexpected reply length"); return; }
        for (unsigned j=0;j<n;j++) link.response[link.used++]=p[j]?(char)p[j]:' ';
        link.response[link.used]=0;
        packet(OKAY,link.channel,link.peer,NULL,0);
        return;
    }
    if (cmd==CLSE && !n) {
        if (!link.peer) { adb_fail("Fire TV refused remote input"); return; }
        packet(CLSE,link.channel,link.peer,NULL,0);
        finish_action();
        link.peer=0; link.expires=now+4000;
        return;
    }
    adb_fail("Unexpected ADB message");
}
void adb_received(size_t n,uint64_t now) {
    if (n>link.need-link.have) { adb_fail("Invalid packet size"); return; }
    link.have+=n;
    if (link.have<link.need) return;
    uint8_t *p=link.from;
    uint32_t cmd=get32(p),a=get32(p+4),b=get32(p+8),len=get32(p+12);
    if (get32(p+20)!=~cmd || len>PAYLOAD) { adb_fail("Invalid ADB header"); return; }
    link.need=len+24;
    if (link.have<link.need) return;
    if (checksum(p+24,len)!=get32(p+16)) { adb_fail("ADB checksum error"); return; }
    p[24+len]=0;
    link.have=0; link.need=24;
    handle(cmd,a,b,p+24,len,now);
}
void adb_advance(uint64_t now) {
    if (link.connected && !fire.active && link.end==link.pos) link.expires=0;
    if (link.expires && now>=link.expires) {
        adb_fail(fire.stage==FIRE_APPROVE?"Approval timed out":"Fire TV timed out");
        return;
    }
    if (!link.connected || link.pos<link.end || link.have || (fire.active && !link.again)) return;
    if (link.again) link.again=false;
    else if (fire.queued) {
        link.current=link.keys[0];
        memmove(link.keys,link.keys+1,--fire.queued);
        link.alternative=0;
    } else return;
    send_action(now);
}
