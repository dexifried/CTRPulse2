#include "adb.h"
#include "identity.h"
#include "storage.h"
#include <3ds.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FIRE_ADDRESS PULSE_DIR "firetv.txt"
static int sock=-1;
static uint32_t *socbuf;
static bool soc_ok;
static struct sockaddr_in endpoint;
static uint64_t deadline;
static Thread worker;
static const char *key_error;

bool fire_address(const char *s,uint32_t *host,uint16_t *port) {
    if (!s || !host || !port) return false;
    unsigned parts[4]={0};
    for (int i=0;i<4;i++) {
        unsigned count=0;
        while (*s>='0' && *s<='9') {
            if (++count>3) return false;
            parts[i]=parts[i]*10+(*s++-'0');
        }
        if (!count || parts[i]>255 || (i<3 && *s++!='.')) return false;
    }
    if (parts[0]!=10 && !(parts[0]==172 && parts[1]>=16 && parts[1]<=31) &&
        !(parts[0]==192 && parts[1]==168)) return false;
    unsigned number=5555;
    if (*s==':') {
        ++s; number=0; unsigned count=0;
        while (*s>='0' && *s<='9') {
            if (++count>4) return false;
            number=number*10+(*s++-'0');
        }
    }
    if (*s || number<5555 || number>5585) return false;
    *host=(parts[0]<<24)|(parts[1]<<16)|(parts[2]<<8)|parts[3];
    *port=number;
    return true;
}
void fire_load(void) {
    if (fire.address[0]) return;
    FILE *fp=fopen(FIRE_ADDRESS,"rb");
    if (!fp) return;
    char buf[24]={0};
    size_t n=fread(buf,1,sizeof buf-1,fp);
    bool ok=fgetc(fp)==EOF && !ferror(fp) && !memchr(buf,0,n);
    fclose(fp);
    uint32_t host; uint16_t port;
    if (ok && fire_address(buf,&host,&port)) memcpy(fire.address,buf,n+1);
}
static void remember(void) {
    FILE *fp=fopen(FIRE_ADDRESS,"wb");
    if (!fp) return;
    fwrite(fire.address,1,strlen(fire.address),fp);
    fclose(fp);
}
static void close_resources(void) {
    if (worker) {
        identity_cancel(true);
        threadJoin(worker,U64_MAX);
        threadFree(worker);
        worker=NULL;
    }
    identity_close();
    if (sock>=0) { close(sock); sock=-1; }
    if (soc_ok) { socExit(); soc_ok=false; }
    free(socbuf); socbuf=NULL;
}
void fire_stop(void) {
    close_resources();
    adb_reset();
}
static void worker_entry(void *arg) {
    (void)arg;
    key_error=identity_open();
}
void fire_start(void) {
    fire_stop();
    uint32_t host; uint16_t port;
    if (!fire_address(fire.address,&host,&port)) { adb_fail("Enter a local Fire TV address"); return; }
    memset(&endpoint,0,sizeof endpoint);
    endpoint.sin_family=AF_INET;
    endpoint.sin_addr.s_addr=htonl(host);
    endpoint.sin_port=htons(port);
    identity_cancel(false); key_error=NULL;
    fire.stage=FIRE_KEYGEN; fire.changed++;
    strcpy(fire.status,"Preparing the 3DS pairing key");
    int32_t priority=0x30;
    svcGetThreadPriority(&priority,CUR_THREAD_HANDLE);
    if (priority<0x19 || priority>0x3e) priority=0x30;
    worker=threadCreate(worker_entry,NULL,65536,priority+1,-2,false);
    if (!worker) adb_fail("Cannot start pairing worker");
}
static bool pending(void) {
    return errno==EWOULDBLOCK || errno==EAGAIN || errno==EINTR ||
        errno==EINPROGRESS || errno==EALREADY;
}
static void dial(uint64_t now) {
    socbuf=memalign(0x1000,0x100000);
    if (!socbuf || socInit(socbuf,0x100000)!=0) { adb_fail("3DS Wi-Fi service unavailable"); return; }
    soc_ok=true;
    sock=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (sock<0) { adb_fail("Socket unavailable"); return; }
    int flags=fcntl(sock,F_GETFL,0);
    if (flags<0 || fcntl(sock,F_SETFL,flags|O_NONBLOCK)<0) { adb_fail("Cannot set socket mode"); return; }
    if (connect(sock,(struct sockaddr *)&endpoint,sizeof endpoint)==0) { adb_begin(now); return; }
    if (!pending()) { adb_fail("Cannot reach Fire TV"); return; }
    deadline=now+6500;
    fire.stage=FIRE_DIAL; fire.changed++;
    strcpy(fire.status,"Connecting to Fire TV");
}
static void dial_pending(uint64_t now) {
    if (now>=deadline) { adb_fail("No connection. Check IP and ADB"); return; }
    struct pollfd fd={sock,POLLOUT,0};
    int r=poll(&fd,1,0);
    if (r<0 && errno!=EINTR) { adb_fail("Wi-Fi error. Reconnect"); return; }
    if (r<=0) return;
    /* libctru connects may finish asynchronously. Confirm with the socket,
       since POLLOUT may also mean that connection was refused. */
    if (!connect(sock,(struct sockaddr *)&endpoint,sizeof endpoint) || errno==EISCONN) {
        adb_begin(now); return;
    }
    if (!pending()) adb_fail("Check Fire TV IP and debugging");
}
static void transfer(uint64_t now) {
    adb_advance(now);
    for (int step=0;step<12 && fire.stage!=FIRE_ERROR;step++) {
        const uint8_t *bytes;
        size_t n=adb_outgoing(&bytes);
        if (n) {
            ssize_t sent=send(sock,bytes,n,MSG_DONTWAIT);
            if (sent<0 && pending()) return;
            if (sent<=0) { adb_fail("Fire TV connection lost"); return; }
            adb_sent((size_t)sent);
        } else {
            uint8_t *buf=adb_incoming(&n);
            enum FireStage before=fire.stage;
            ssize_t received=recv(sock,buf,n,MSG_DONTWAIT);
            if (received<0 && pending()) return;
            if (received<=0) { adb_fail("Fire TV disconnected"); return; }
            adb_received((size_t)received,now);
            if (before!=FIRE_ON && fire.stage==FIRE_ON) remember();
        }
    }
}
void fire_pump(void) {
    if (fire.stage==FIRE_OFF || fire.stage==FIRE_ERROR) return;
    uint64_t now=svcGetSystemTick()*1000ULL/SYSCLOCK_ARM11;
    if (fire.stage==FIRE_KEYGEN) {
        if (threadJoin(worker,0)!=0) return;
        threadFree(worker);
        worker=NULL;
        if (key_error) adb_fail(key_error);
        else dial(now);
    } else if (fire.stage==FIRE_DIAL) dial_pending(now);
    else transfer(now);
    if (fire.stage==FIRE_ERROR) close_resources();
}
