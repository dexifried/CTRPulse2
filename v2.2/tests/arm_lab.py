"""Execute the linked ARM11 functions with simulated Kernel/IR responses.

The simulated clock only advances at SVCs. This is a functional fault-injection
test, NOT a cycle-accurate emulator, an optical measurement or a TV test.
Uses the local build with the ELF symbol table (native/CTRPulse22.elf). No console files needed.
"""
from collections import deque
from pathlib import Path
from struct import pack, unpack
import sys
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UcError, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_INTR, UC_HOOK_MEM_WRITE, UC_HOOK_MEM_READ
from unicorn import arm_const as arm

ROOT = Path(__file__).resolve().parents[1]
ELF = ROOT / "native" / "CTRPulse22.elf"
RESULTS = ROOT / "test-output"
TLS, TOP, BOT, STOP = 0x600000, 0x700000, 0x750000, 0x7ff000
GPIO, PHYS = 0x1ec47020, 0x10147020
CLOCK = 268111856
REG = [getattr(arm, f"UC_ARM_REG_R{i}") for i in range(13)]
def ticks(us):
    return round(us * CLOCK / 1_000_000)

def wire_word(data):
    """The older MSB-first hex notation a logic analyzer might display."""
    return ''.join(f'{int(f"{x:08b}"[::-1], 2):02X}' for x in data)

class Lab:
    def __init__(self):
        cpu = self.cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        cpu.ctl_set_cpu_model(arm.UC_CPU_ARM_11MPCORE)
        cpu.mem_map(0x100000, 0x700000)
        cpu.mem_map(GPIO & ~4095, 4096)
        with ELF.open("rb") as f:
            elf = ELFFile(f)
            assert elf.header["e_machine"] == "EM_ARM"
            for seg in elf.iter_segments():
                if seg.header.p_type == 'PT_LOAD':
                    cpu.mem_write(seg.header.p_vaddr, seg.data())
            self.addr = {s.name:s.entry.st_value for s in elf.get_section_by_name('.symtab').iter_symbols() if s.name}
        cpu.reg_write(arm.UC_ARM_REG_C1_C0_2, 0xf00000)
        cpu.reg_write(arm.UC_ARM_REG_FPEXC, 1 << 30)
        cpu.reg_write(arm.UC_ARM_REG_C13_C0_3, TLS)
        self.write(TLS, "4I", 0x21545624, 0, self.read('_impure_ptr')[0], TLS+0x1000)
        self.write(GPIO, 'HH', 0x8a3, 0x91)
        self.write('opened', 'B', 1)
        self.write('iruHandle', 'I', 71)
        self.write('iruSharedMemSize', 'I', 4096)
        self.write('iruSharedMemHandle', 'I', 73)
        self.write('done', 'I', 72)
        self.write('hw', '5I5I5B', 0,0,0,0,0, 0x0d050000,3,2,PHYS,PHYS, 0,6,1,0,0)
        self.write(self.addr['last']+4, "I", TLS+0x500)
        cpu.mem_write(TLS+0x500,b"Simulated idle\0")
        self.tick = 0xfffa0000  # force low 32-bit wrap inside a frame
        self.step = 149
        self.perm = 3
        self.state = 2
        self.pa = PHYS
        self.pin_responds = True
        self.freeze_high = False
        self.changing = None
        self.interrupt = None
        self.rate = 6
        self.mmio, self.reads, self.cmds, self.packets = [], 0, [], []
        self.feedback = "normal"
        self.ready_after = 0
        self.receive = False
        self.rx_changes = deque()
        self.rx_mode = []
        self.bridge = {4:0x40,10:1,11:0xa5,12:0,15:6}
        self.bridge_log = []
        self.bridge_handle = False
        self.subaddress = None
        self.burst_times = []
        self.count_reads = 0
        cpu.hook_add(UC_HOOK_INTR, self._irq)
        cpu.hook_add(UC_HOOK_MEM_WRITE, self._store, None, GPIO & ~4095, GPIO | 4095)
        cpu.hook_add(UC_HOOK_MEM_READ, self._load, None, GPIO & ~4095, GPIO | 4095)

    def write(self, where, fmt, *values):
        pos = self.addr[where] if isinstance(where,str) else where
        self.cpu.mem_write(pos, pack('<'+fmt, *values))

    def read(self, where, fmt="I"):
        import struct
        pos = self.addr[where] if isinstance(where,str) else where
        return unpack('<'+fmt, self.cpu.mem_read(pos,struct.calcsize('<'+fmt)))

    def text(self,pointer):
        return bytes(self.cpu.mem_read(pointer,96)).split(b'\0')[0].decode('ascii')

    def _load(self,cpu,access,address,size,value,user):
        assert address in (GPIO, GPIO+2) and size == 2
        self.reads += 1

    def _store(self,cpu,access,address,size,value,user):
        assert address == GPIO and size == 2, ("unexpected store",hex(address),size)
        old, = self.read(GPIO,'H')
        assert (old ^ value) & ~0x10 == 0, (old, value)
        self.mmio.append((self.tick,value))

    def _irq(self,cpu,exception,_user):
        assert exception == 2, (exception, hex(cpu.reg_read(arm.UC_ARM_REG_PC)))
        op = cpu.mem_read(cpu.reg_read(arm.UC_ARM_REG_PC)-4,1)[0]
        def reg(n): return cpu.reg_read(REG[n])
        def reply(*values):
            for r,val in zip(REG, values):
                cpu.reg_write(r, val & 0xffffffff)
        if op == 0x28:  # svcGetSystemTick
            step = self.step
            if self.receive and not self.rx_changes: step=ticks(100 if self.burst_times else 500)
            if self.mmio:
                k = len(self.mmio)
                if self.interrupt and self.interrupt[0] == k:
                    step += self.interrupt[1]
                    self.interrupt = None
                if self.changing and self.changing[0] == k:
                    self.write(GPIO,'H',self.read(GPIO,'H')[0] ^ self.changing[1])
                    self.changing = None
                if self.freeze_high and self.mmio[-1][1] & 16:
                    step = 0
            self.tick += step
            while self.receive and self.rx_changes and self.tick>=self.rx_changes[0][0]:
                _, high=self.rx_changes.popleft()
                self.write(GPIO,'H',(self.read(GPIO,'H')[0]&~32) | (high*32))
            reply(self.tick, self.tick >> 32)
        elif op == 0x02:
            assert reg(2) == GPIO
            reply(0,GPIO & ~4095,4096,self.perm,self.state,0)
        elif op == 0x90:
            assert reg(0) == GPIO and reg(1) in (0,1)
            reply(self.pa)
        elif op == 0x0a:
            self.tick += ticks(reg(0)/1000)
            reply(0)
        elif op == 0x19:
            assert reg(0)==72
            reply(0)
        elif op == 0x24:
            assert reg(0)==72
            deadline = self.tick + ticks(reg(2)/1000)
            if deadline < self.ready_after or self.feedback=="no event":
                self.tick=deadline
                reply(0x09401bfe)  # timeout
            else:
                self.tick=max(self.tick,self.ready_after)
                reply(0)
        elif op == 0xb0:
            assert not self.bridge_handle and reg(0)==0 and self.text(reg(2))=='i2c::IR'
            if self.feedback=='bridge unavailable':
                reply(0x09401bfe)
            else:
                self.bridge_handle=True
                self.write(reg(1),'I',74)
                reply(0)
        elif op==0x23 and reg(0)==74:
            assert self.bridge_handle
            self.bridge_handle=False
            reply(0)
        elif op==0x32 and reg(0)==74:
            assert self.bridge_handle
            buf=TLS+128
            hdr,dev,n,desc,ptr=self.read(buf,'5I')
            assert dev==13
            rc=0
            if hdr==0x140082:
                assert n in (1,2) and desc==(n<<14)|0x402, (n,hex(desc))
                packet=self.read(ptr,f'{n}B')
                assert packet[0]%8==0
                sub=self.subaddress=packet[0]>>3
                assert sub in self.bridge, sub
                if n==2:
                    assert sub==11 and ((packet[1]^self.bridge[11])&~1)==0
                    self.bridge_log.append(('write',sub,packet[1]))
                    activation=not packet[1]&1
                    if self.feedback=='restore failure' and not activation: rc=0xe0e10fec
                    else:
                        self.bridge[sub]=packet[1]
                        self.receive=activation
                        if self.feedback=='activation failure' and activation: rc=0xe0e10fec
                        if self.feedback=='one bad restore' and not activation:
                            self.feedback='normal'
                            rc=0xe0e10fec
            else:
                assert hdr==0x150080 and n==1
                sub=self.subaddress
                flag,ptr=self.read(TLS+0x180,'II')
                assert flag==0x4002,(hex(flag),hex(ptr))
                val=self.bridge[sub]
                self.bridge_log.append(('read',sub,val))
                if self.feedback=='read failure':rc=0xe0e10fec
                if self.feedback=='bad activation' and sub==11 and self.receive:
                    val|=1
                    self.feedback='normal'
                self.write(ptr,'B',val)
            self.write(buf,'2I',hdr,rc)
            reply(0)
        elif op == 0x32:
            assert reg(0)==71
            buf = TLS+128
            hdr, arg, desc, ptr = self.read(buf, '4I')
            self.cmds.append(hdr)
            val,rc = 0,0
            if hdr == 0x00090040:
                assert arg in (3,4,5,6,7,14,15)
                self.rate = arg
            elif hdr == 0x000a0000: val = self.rate if self.feedback!="bad rate" else 1
            elif hdr == 0x000f0000:
                val=3 if self.feedback=="busy" or (self.receive and self.feedback!='ended') else (2 if self.tick < self.ready_after else 1)
            elif hdr == 0x000500c2:
                assert self.read(buf,"6I")== (0x500c2,4096,2048,ptr,0,73) and ptr in (0,1)
                self.rx_mode.append((self.rate,ptr))
                assert not self.receive
                self.receive=True
            elif hdr == 0x00070000:
                assert self.receive
                self.count_reads+=1
                val=sum(t<=self.tick for t in self.burst_times)
                if self.feedback=="count failed": rc=0xe0e10fec
            elif hdr == 0x00060000:
                assert self.receive
                self.receive=False
                val=sum(t<=self.tick for t in self.burst_times) if self.burst_times else 34
                if self.feedback=="rx cleanup": rc=0xe0e10fec
            elif hdr == 0x00100000:
                val=1 if self.feedback=="error" else 6 if self.feedback=="ended" and self.receive else 0
            elif hdr == 0x00030042:
                assert 1 <= arg <= 0x800 and desc == (arg << 4) | 10
                assert ptr == self.addr['uart'] + 8
                self.packets.append(bytes(cpu.mem_read(ptr,arg)))
                bps = {5:72000,6:48000,7:36000,14:57600,15:38400}[self.rate]
                delay_us = 7000 + round(arg * 10e6 / bps)
                if self.feedback == "early": delay_us = 5000
                if self.feedback == "stuck": delay_us = 900000
                if self.feedback == "start fails": rc = 0xe0e10fec
                self.ready_after = self.tick + ticks(delay_us)
            elif hdr == 0x00040000:
                assert self.feedback == "stuck", "unexpected cancellation"
                self.ready_after = 0
            elif hdr == 0x000b0040:
                assert arg in (0,1)
                if self.pin_responds:
                    self.write(GPIO,'H',(self.read(GPIO,'H')[0] & ~0x10) | arg*16)
                self.tick += ticks(16)
            else: raise AssertionError(f"Unexpected IPC {hdr:08X}")
            self.write(buf,"III",hdr,rc,val)
            reply(0)
        else: raise AssertionError(f"unexpected SVC {op:02x}")

    def call(self, name, *args):
        cpu = self.cpu
        cpu.reg_write(arm.UC_ARM_REG_SP,0x6ff000)
        cpu.reg_write(arm.UC_ARM_REG_LR,STOP)
        if len(args)>4:
            self.write(0x6ff000, f"{len(args)-4}I", *args[4:])
        for reg,value in zip(REG,args[:4]):
            cpu.reg_write(reg,value & 0xffffffff)
        try:
            if name in ('identity_open','identity_sign','worker_entry'):
                cpu.emu_start(self.addr[name],STOP,timeout=150000000)
            else: cpu.emu_start(self.addr[name], STOP, count=120000000)
        except UcError:
            print(name,'failed at',hex(cpu.reg_read(arm.UC_ARM_REG_PC)),file=sys.stderr)
            raise
        assert cpu.reg_read(arm.UC_ARM_REG_PC)==STOP, f"instruction limit in {name}"
        return cpu.reg_read(REG[0])

    def rx_train(self, seq, hz=38000):
        """Simulate falling edges, followed by a return to idle 2.6 us later."""
        t0=self.tick+ticks(3000)
        t=0
        for i,x in enumerate(seq):
            if not i%2:
                for j in range(round(x*hz/1e6)):
                    stamp=t0+ticks(t+1e6*j/hz)
                    self.rx_changes.extend([(stamp,0),(stamp+ticks(2.6),1)])
            t+=x

    def wave(self,samsung=True,addr=7,cmd=11):
        self.write(self.addr["current"]+48,'B3xB3xIII',0,4 if samsung else 0,addr,cmd,0)
        self.show(self.call("codec_render",self.addr["current"],self.addr["wave"],0,0))
        return self.durations()

    def durations(self):
        hz, duration, n = self.read("wave","III")
        seq = self.read(self.addr["wave"]+12, f"{n}I")
        assert sum(seq)==duration and n%2 and 32000<=hz<=60000
        return list(seq)

    def packet(self, mode):
        assert self.call("wave_packet",self.addr["uart"],self.addr["wave"],mode)
        baud,size,rate = self.read("uart","IHB")
        return baud, rate, bytes(self.cpu.mem_read(self.addr["uart"]+8,size))


    def action(self,mode,probe=False):
        self.tick += ticks(200000)
        self.call('hardware_run', self.addr["last"], self.addr["wave"],mode,int(probe))
        r = self.read("last","22I")
        return r[0]&0xff, self.text(r[1]),r

    def draw(self,name):
        from PIL import Image
        self.call('app_present')
        page=self.read('ui','B')[0]
        w=self.addr['capture']+20+24576*8 if page==4 else 0 if page in (1,2) else self.addr['wave']
        self.call('draw_view',TOP,BOT,self.addr['screen'],w)
        screen=Image.new("RGB",(400,490),"#05080e")
        for ptr,width,xy in ((TOP,400,(0,0)),(BOT,320,(40,250))):
            fb=bytes(self.cpu.mem_read(ptr,width*240*3))
            frame=Image.frombytes('RGB',(240,width),fb,'raw','BGR').transpose(Image.Transpose.ROTATE_90)
            screen.paste(frame,xy)
        RESULTS.mkdir(exist_ok=True)
        screen.save(RESULTS/(name+".png"))

    def press(self,key,held=0,hit=37):
        self.tick+=ticks(250000)
        self.call('app_input',key,key|held,hit)

    def show(self, code):
        if code:
            raise AssertionError(self.text(code))
