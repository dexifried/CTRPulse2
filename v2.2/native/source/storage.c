#include "storage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

extern const char samsung_ir[],lg_ir[],tv_ir[],audio_ir[],projector_ir[],ac_ir[];
static const char *const builtin[]={samsung_ir,lg_ir,NULL,tv_ir,audio_ir,projector_ir,ac_ir};
static const char *const titles[]={"Samsung","LG","My remote","TV","Audio","Projector","Air conditioner"};
static char sd_files[MAX_SD_FILES][208];
static char content[MAX_FILE+1],stage[MAX_FILE+1],row[MAX_ROW];
static Remote staging;
static Signal check;
Remote remote;
unsigned active_bank, bank_count=FIRST_SD;
bool index_limited;

static int order(const void *a,const void *b) { return strcasecmp((const char*)a,(const char*)b); }

static void scan(const char *folder,unsigned depth) {
    char path[260],sub[208];
    int n=snprintf(path,sizeof path,"%s%s",LIB_DIR,folder);
    if (n<0 || (size_t)n>=sizeof path) { index_limited=true; return; }
    DIR *dir=opendir(path);
    if (!dir) return;
    struct dirent *e;
    while ((e=readdir(dir))) {
        const char *base=e->d_name;
        if (*base=='.' || strpbrk(base,"/\\:")) continue;
        if (bank_count==FIRST_SD+MAX_SD_FILES) { index_limited=true; break; }
        n=snprintf(sub,sizeof sub,"%s%s",folder,base);
        if (n<=0 || (size_t)n+1>=sizeof sub) { index_limited=true; continue; }
        n=snprintf(path,sizeof path,"%s%s",LIB_DIR,sub);
        if (n<=0 || (size_t)n>=sizeof path) continue;
        struct stat st;
        if (stat(path,&st)) continue;
        size_t len=strlen(sub);
        if (S_ISDIR(st.st_mode)) {
            if (depth<4) { sub[len]='/'; sub[len+1]=0; scan(sub,depth+1); }
            else index_limited=true;
        } else if (S_ISREG(st.st_mode) && len>3 && !strcasecmp(sub+len-3,".ir")) {
            sub[len-3]=0;
            memcpy(sd_files[bank_count++-FIRST_SD],sub,len-2);
        }
    }
    closedir(dir);
}

static void rescan(void) {
    bank_count=FIRST_SD;
    index_limited=false;
    scan("",0);
    qsort(sd_files,bank_count-FIRST_SD,sizeof *sd_files,order);
}
const char *bank_title(unsigned id) {
    if (id<FIRST_SD) return titles[id];
    return id<bank_count ? sd_files[id-FIRST_SD] : "Unknown";
}

static bool exists(const char *name) {
    struct stat st;
    return stat(name,&st)==0;
}

static const char *read_document(const char *file,bool empty) {
    FILE *fp=fopen(file,"rb");
    size_t n=0;
    if (!fp) {
        if (!empty || errno!=ENOENT) return "Cannot read file on SD";
        memcpy(stage,IR_HEADER,sizeof IR_HEADER);
        n=sizeof IR_HEADER-1;
    } else {
        n=fread(stage,1,sizeof stage,fp);
        bool err=ferror(fp);
        if (fclose(fp) || err) return "SD read error";
        if (n>MAX_FILE) return "File exceeds 1 MiB";
        stage[n]=0;
    }
    return ir_index(&staging,stage,n);
}
static void use_staged(unsigned id) {
    memcpy(content,stage,staging.bytes+1);
    remote=staging;
    remote.data=content;
    active_bank=id;
}

const char *bank_open(unsigned id) {
    if (id>=bank_count) return "No such remote";
    const char *err;
    if (id<FIRST_SD && id!=MY_REMOTE) {
        err=ir_index(&staging,builtin[id],strlen(builtin[id]));
        if (err) return err;
        remote=staging;
        active_bank=id;
        return NULL;
    }
    char name[270];
    if (id==MY_REMOTE) {
        if (!exists(MY_FILE) && exists(MY_FILE ".bak")) {
            err=read_document(MY_FILE ".bak",false);
            if (err || rename(MY_FILE ".bak",MY_FILE)) return "Restore MyRemote.ir.bak";
        }
        err=read_document(MY_FILE,true);
    } else {
        int n=snprintf(name,sizeof name,"%s%s.ir",LIB_DIR,bank_title(id));
        if (n<=0 || (size_t)n>=sizeof name) return "File path too long";
        err=read_document(name,false);
    }
    if (err) return err;
    use_staged(id);
    return NULL;
}
const char *storage_init(void) {
    mkdir("sdmc:/3ds",0777);
    mkdir(PULSE_DIR,0777);
    mkdir(LIB_DIR,0777);
    rescan();
    const char *err=bank_open(SAMSUNG);
    if (err) return err;
    if (!exists(MY_FILE) && exists(MY_FILE ".bak")) {
        const char *restore=read_document(MY_FILE ".bak",false);
        if (restore || rename(MY_FILE ".bak",MY_FILE)) return "Check MyRemote.ir.bak";
        return "Restored previous saved remote";
    }
    return index_limited ? "SD index limited. See guide" : NULL;
}

static bool same_file(const char *name,const char *data,size_t n) {
    FILE *f=fopen(name,"rb");
    if (!f) return false;
    char block[1024];
    bool ok=true;
    while (n) {
        size_t sz=n>sizeof block ? sizeof block:n;
        if (fread(block,1,sz,f)!=sz || memcmp(block,data,sz)) {ok=false; break;}
        n-=sz; data+=sz;
    }
    if (fgetc(f)!=EOF || ferror(f)) ok=false;
    if (fclose(f)) ok=false;
    return ok;
}

static bool begin_write(const char *file,const char *data,size_t n) {
    FILE *fp=fopen(file,"wb");
    if (!fp) return false;
    bool ok=fwrite(data,1,n,fp)==n && fflush(fp)==0;
    if (fclose(fp)) ok=false;
    return ok && same_file(file,data,n);
}

/* Never rewrite an imported file. Check staged bytes, then rotate one backup.
   An interrupted rename with a missing current file is recovered on launch. */
static const char *commit(void) {
    if (!begin_write(MY_FILE ".tmp",stage,staging.bytes)) return "SD write failed. Keep old file";
    bool old=exists(MY_FILE);
    if (old) {
        if (exists(MY_FILE ".bak") && remove(MY_FILE ".bak")) return "Cannot rotate backup";
        if (rename(MY_FILE,MY_FILE ".bak")) return "Cannot back up My remote";
    }
    if (rename(MY_FILE ".tmp",MY_FILE)) {
        if (old && rename(MY_FILE ".bak",MY_FILE)) return "Restore MyRemote.ir.bak";
        return "SD rename failed";
    }
    if (!same_file(MY_FILE,stage,staging.bytes)) return "Read-back failed. Check backup";
    use_staged(MY_REMOTE);
    return NULL;
}
const char *edit_remote(enum Update op,unsigned at,const Signal *sig,unsigned *selected) {
    if (!selected || op>MOVE_RIGHT || (op!=ADD_BUTTON && active_bank!=MY_REMOTE))
        return "Open My remote first";
    if (!exists(MY_FILE) && exists(MY_FILE ".bak")) return "Reopen My remote to recover";
    const char *err=read_document(MY_FILE,true);
    if (err || staging.library) return "Check MyRemote.ir on SD";
    if (op!=ADD_BUTTON && (at>=staging.count || staging.bytes!=remote.bytes ||
                             memcmp(stage,remote.data,remote.bytes))) return "Remote changed. Reopen";
    size_t n=staging.bytes;
    unsigned choice=at;
    if (op==ADD_BUTTON || op==RENAME_BUTTON) {
        if (!sig || !*sig->name) return "Name required";
        for (unsigned i=0;i<staging.count;i++)
            if ((op==ADD_BUTTON || i!=at) && !strcasecmp(staging.entries[i].label,sig->name))
                return "Name taken. Choose another";
        if (op==ADD_BUTTON) {
            if (staging.count>=MAX_ENTRIES) return "My remote is full";
            choice=staging.count;
        } else {
            if (ir_get(&staging,at,&check)) return "Cannot read old key";
            memcpy(check.name,sig->name,sizeof check.name);
            sig=&check;
        }
        size_t len=ir_format(sig,row,sizeof row);
        if (!len) return "Invalid key or label";
        if (op==ADD_BUTTON && n && stage[n-1]!='\n') {
            if (n>=MAX_FILE) return "My remote is full";
            stage[n++]='\n';
        }
        size_t first=op==ADD_BUTTON?n:staging.entries[at].start;
        size_t end=op==ADD_BUTTON?n:staging.entries[at].end;
        if (n-(end-first)+len>MAX_FILE) return "My remote is full";
        memmove(stage+first+len,stage+end,n-end);
        memcpy(stage+first,row,len);
        n=n-(end-first)+len;
    } else if (op==DELETE_BUTTON) {
        Entry e=staging.entries[at];
        memmove(stage+e.start,stage+e.end,n-e.end);
        n-=e.end-e.start;
        if (choice+1>=staging.count && choice) --choice;
    } else {
        if ((op==MOVE_LEFT && !at) || (op==MOVE_RIGHT && at+1>=staging.count)) return "End of remote";
        choice=op==MOVE_LEFT ? at-1:at+1;
        unsigned j=op==MOVE_LEFT ? choice:at;
        Entry a=staging.entries[j], b=staging.entries[j+1];
        if (a.end-a.start>sizeof row || stage[b.end-1]!='\n') return "Check file formatting";
        memcpy(row,stage+a.start,a.end-a.start);
        memmove(stage+a.start,stage+b.start,b.end-b.start);
        memcpy(stage+a.start+(b.end-b.start),row,a.end-a.start);
    }
    stage[n]=0;
    err=ir_index(&staging,stage,n);
    if (err) return err;
    if (op!=DELETE_BUTTON && ir_get(&staging,choice,&check)) return "Cannot read new entry";
    if ((err=commit())) return err;
    *selected=choice;
    return NULL;
}

const char *export_remote(const char *name) {
    if (active_bank!=MY_REMOTE || !remote.count) return "Open My remote first";
    if (!name || !*name || strlen(name)>32) return "Enter a file name";
    for (const char *p=name;*p;p++)
        if (!((*p>='0' && *p<='9') || (*p>='A' && *p<='Z') || (*p>='a' && *p<='z') ||
              *p==' ' || *p=='-' || *p=='_')) return "Letters, digits, spaces, - or _";
    char path[128];
    snprintf(path,sizeof path,"%s%s.ir",LIB_DIR,name);
    if (exists(path)) return "Name already on SD";
    if (!begin_write(PULSE_DIR "export.tmp",remote.data,remote.bytes)) return "Export failed";
    if (exists(path) || rename(PULSE_DIR "export.tmp",path)) return "Cannot create copy";
    rescan();
    return NULL;
}

void default_label(char *name,size_t n) {
    unsigned highest=0;
    if (!read_document(MY_FILE,true)) {
        for (unsigned i=0;i<staging.count;i++) {
            const char *s=staging.entries[i].label;
            if (strncasecmp(s,"Key ",4)) continue;
            char *after=NULL;
            unsigned long tag=strtoul(s+4,&after,10);
            if (!*after && tag>highest && tag<999999u) highest=(unsigned)tag;
        }
    }
    snprintf(name,n,"Key %03u",highest+1);
}

const Remote *link_source(unsigned source) {
    if (source<2) {
        const char *s=builtin[source];
        if (ir_index(&staging,s,strlen(s))) return NULL;
    } else if (source==2 || source==3) {
        /* A previous user-managed bank is exclusively opened for reading. */
        if (read_document(source==2?"sdmc:/3ds/CTRPulse21/MyRemote.ir":MY_FILE,false)) return NULL;
    } else return source==4 && !remote.library ? &remote:NULL;
    return staging.library?NULL:&staging;
}
static const char *const slots[]={
    PULSE_DIR "fire-vol-down.ir",PULSE_DIR "fire-vol-up.ir",
    PULSE_DIR "fire-mute.ir",PULSE_DIR "fire-power.ir"
};
static bool auxiliary_write(const char *path,const char *data,size_t bytes) {
    char tmp[110],bak[110];
    if (snprintf(tmp,sizeof tmp,"%s.tmp",path)>=(int)sizeof tmp ||
        snprintf(bak,sizeof bak,"%s.bak",path)>=(int)sizeof bak) return false;
    if (!begin_write(tmp,data,bytes)) return false;
    bool old=exists(path);
    if (old && ((exists(bak) && remove(bak)) || rename(path,bak))) return false;
    if (rename(tmp,path)) {
        if (old) rename(bak,path);
        return false;
    }
    return same_file(path,data,bytes);
}
const char *link_load(unsigned slot,Signal *out) {
    if (slot>=4) return "Invalid IR slot";
    const char *file=slots[slot];
    char backup[110];
    snprintf(backup,sizeof backup,"%s.bak",file);
    if (!exists(file) && exists(backup)) file=backup;
    if (!exists(file)) return "Empty";
    const char *e=read_document(file,false);
    if (e || staging.count!=1) return "Bad Fire IR file";
    return ir_get(&staging,0,out);
}
const char *link_save(unsigned slot,const Signal *sig) {
    if (slot>=4 || !sig) return "Invalid IR assignment";
    const char *file=slots[slot];
    strcpy(stage,IR_HEADER);
    size_t size=strlen(stage),frame=ir_format(sig,stage+size,MAX_ROW);
    if (!frame || ir_index(&staging,stage,frame+size) || staging.count!=1 ||
        ir_get(&staging,0,&check)) return "Cannot save this IR key";
    if (!auxiliary_write(file,stage,size+frame)) return "Check SD card";
    return NULL;
}
static bool route_path(char *path,unsigned bank,unsigned app) {
    if (bank>1 || app>3) return false;
    snprintf(path,96,PULSE_DIR "tv-%u-app-%u.txt",bank,app);
    return true;
}
static bool valid_route(const char *route) {
    size_t len=strlen(route);
    return len>=2 && len<=18 && route[0]=='H' && route[len-1]=='A' &&
           strspn(route+1,"UDLR")==len-2;
}
const char *route_save(unsigned bank,unsigned app,const char *route) {
    char path[96];
    if (!route_path(path,bank,app) || (*route && !valid_route(route))) return "Invalid menu path";
    return auxiliary_write(path,route,strlen(route))?NULL:"Could not save path";
}
void route_read(unsigned bank,unsigned app,char *text,size_t n) {
    char path[96];
    if (!n) return;
    text[0]=0;
    if (n<19 || !route_path(path,bank,app)) return;
    FILE *f=fopen(path,"rb");
    if (!f) return;
    size_t len=fread(text,1,n-1,f);
    bool ok=fgetc(f)==EOF && !ferror(f);
    fclose(f);
    text[len]=0;
    if (!ok || len!=strlen(text) || !valid_route(text)) text[0]=0;
}
