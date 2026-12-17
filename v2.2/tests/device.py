"""Execute the actual linked app with a RAM-backed mock of newlib SD I/O."""
from unicorn import UC_HOOK_CODE
from arm_lab import Lab, REG, arm, ticks

A,B,SELECT,START,RIGHT,LEFT,UP,DOWN,R,L,X,Y=(1<<i for i in range(12))
MY='sdmc:/3ds/CTRPulse22/MyRemote.ir'
LIB='sdmc:/3ds/CTRPulse22/remotes/'
PAD,BANKS,FUNCTIONS,TOOLS,RX,STATS,DELETE=range(7)
SD=0x680000
class Device(Lab):
    def __init__(self, files=None):
        super().__init__()
        self.files=files if files is not None else {}
        self.dirs={}
        self.handle=None
        self.user_label=None
        self.cancel_key=0
        self.fail=''
        self.events=[]
        self.path=''
        self.pos=0
        for f in ('mkdir','opendir','readdir','closedir','stat','fopen','fread','fwrite','fclose',
                  'fgetc','fflush','rename','remove','__errno','keyboard','refresh_now','log_action','hidScanInput','hidKeysHeld'):
            a=self.addr[f]
            self.cpu.hook_add(UC_HOOK_CODE,self.io,f,a,a)
        self.call('app_init')

    def io(self,cpu,address,size,fn):
        a,b,c,d=(cpu.reg_read(r) for r in REG[:4])
        ret=0
        def string(p):
            return bytes(cpu.mem_read(p,320)).split(b'\0',1)[0].decode('utf8')
        if fn=='hidKeysHeld': ret=self.cancel_key
        elif fn=='opendir':
            directory=string(a)
            entries=sorted({f[len(directory):].split('/')[0] for f in self.files if f.startswith(directory)})
            ret=SD+0x2000+len(self.dirs)*0x400
            self.dirs[ret]=iter(entries)
        elif fn=='closedir':
            del self.dirs[a]
        elif fn=='readdir':
            item=next(self.dirs[a],None)
            if item:
                cpu.mem_write(a+5,item.encode()+b'\0')
                ret=a
        elif fn=='stat':
            name=string(a)
            if name in self.files: self.write(b+8,'I',0x8000)
            elif any(x.startswith(name+'/') for x in self.files): self.write(b+8,'I',0x4000)
            else: ret=-1
        elif fn=='__errno':
            ret=SD+0x1800
        elif fn=='fopen':
            assert not self.handle
            p,mode=string(a),string(b)
            if 'w' in mode: self.files[p]=b''
            if p in self.files:
                ret=self.handle=SD
                self.path=p
                self.pos=0
                self.write(SD+12,'H',0)
            else: self.write(SD+0x1800,'I',2)
        elif fn=='fread':
            assert self.handle==d
            data=self.files[self.path][self.pos:self.pos+b*c]
            if data: cpu.mem_write(a,data)
            self.pos+=len(data)
            ret=len(data)//b
        elif fn=='fwrite':
            assert self.handle==d
            if self.fail!='write':
                self.files[self.path]+=bytes(cpu.mem_read(a,b*c))
                ret=c
        elif fn=='fgetc':
            ret=-1 if self.pos==len(self.files[self.path]) else self.files[self.path][self.pos]
        elif fn=='fclose':
            assert self.handle==a
            self.handle=None
        elif fn=='fflush' and self.fail=='flush': ret=-1
        elif fn=='rename':
            src,dst=string(a),string(b)
            if src not in self.files or dst in self.files or (self.fail=='rename' and src==MY+'.tmp'):
                ret=-1
            else: self.files[dst]=self.files.pop(src)
        elif fn=='remove':
            if string(a) not in self.files: ret=-1
            else: del self.files[string(a)]
        elif fn=='keyboard':
            if self.user_label:
                cpu.mem_write(a,self.user_label.encode('ascii')[:b-1]+b'\0')
                ret=1
        elif fn=='log_action':
            self.events.append((a,string(b)))
        cpu.reg_write(REG[0],ret & 0xffffffff)
        cpu.reg_write(arm.UC_ARM_REG_PC,cpu.reg_read(arm.UC_ARM_REG_LR))

    @property
    def page_id(self): return self.read('ui','B')[0]
    @property
    def stage(self): return self.read(self.addr['ui']+40)[0]
    @property
    def bank(self): return self.read('active_bank')[0]
    @property
    def title(self): return self.text(self.addr['current'])
    def open(self,n): self.show(self.call('app_bank',n))
    def tap(self,x,y):
        self.call('app_present')
        idx=self.call('hit_test',self.read('screen','B')[0],x,y)
        self.press(1<<20,hit=idx)
    def capture_key(self,seq,hz=38000):
        self.tick+=ticks(250000)
        self.rx_train(seq,hz)
        self.call('app_input',A,A,37)
