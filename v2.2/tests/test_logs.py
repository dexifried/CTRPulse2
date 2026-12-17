"""Follow the linked C log writer through a small, RAM-backed libc adapter."""
import csv
import re
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from arm_lab import arm,ROOT,REG
from unicorn import UC_HOOK_CODE
from device import Device,X,A,L,B,MY
sys.path.insert(0,str(ROOT/'tools'))
from inspect_rx import inspect

class LogDevice(Device):
    def __init__(self):
        super().__init__()
        for f in ('fprintf','fputc','fseek','ftell','osGetTime'):
            a=self.addr[f]
            self.cpu.hook_add(UC_HOOK_CODE,self.io,f,a,a)
    def io(self,cpu,address,size,fn):
        if fn=='log_action':return
        a,b,c,d=(cpu.reg_read(x) for x in REG[:4])
        if fn=='fopen' and 'a' in self.text(b): self.files.setdefault(self.text(a),b'')
        ret=0
        if fn=='osGetTime':
            cpu.reg_write(REG[1],1)
            ret=3
        elif fn=='ftell': ret=self.pos
        elif fn=='fseek':
            assert c==2 and b==0
            self.pos=len(self.files[self.path])
        elif fn=='fputc':self.files[self.path]+=bytes([a])
        elif fn=='fprintf':
            fmt=bytes(cpu.mem_read(b,320)).split(b'\0',1)[0].decode()
            args=iter((c,d)+self.read(cpu.reg_read(arm.UC_ARM_REG_SP),'28I'))
            def sub(m):
                spec=m.group(0)
                num=next(args)
                if spec=='%llu':return str(num+(next(args)<<32))
                if spec=='%s':return self.text(num)
                if spec=='%d' and num>=2**31:num-=2**32
                return spec%num
            out=re.sub(r'%(?:llu|s|d|u|0[28]X)',sub,fmt)
            self.files[self.path]+=out.encode()
            ret=len(out)
        else:return super().io(cpu,address,size,fn)
        cpu.reg_write(REG[0],ret & 0xffffffff)
        cpu.reg_write(arm.UC_ARM_REG_PC,cpu.reg_read(arm.UC_ARM_REG_LR))

class Evidence(unittest.TestCase):
    def test_logged_fields(self):
        d=LogDevice();d.press(A);d.press(X)
        d.capture_key([1600],37900)
        d.press(L);d.capture_key([920,650,750,600,910],37900)
        path=MY.rsplit('/',1)[0]+'/'
        lines=d.files[path+'events.csv'].decode().splitlines()
        records=list(csv.reader(lines))
        self.assertEqual(len(records),4)
        self.assertEqual(set(map(len,records)),{41})
        out,normal,sensor=list(csv.DictReader(lines))
        self.assertEqual((out['input'],out['ms1900'],out['mode']),('','4294967299','SIR'))
        self.assertEqual((normal['slot'],normal['state_pre'],normal['rate_id'],normal['intervals']),('0','3','4','1'))
        self.assertEqual((sensor['input'],sensor['slot'],sensor['before'],sensor['active'],sensor['restored'],sensor['restore_fault']),
                         ('Direct RX','1','A5','A4','A5','0'))
        self.assertNotIn(MY,d.files)
        with TemporaryDirectory() as folder:
            tmp=Path(folder)/'sample.bin'
            for slot,marks in [(0,1),(1,3)]:
                tmp.write_bytes(d.files[path+f'rx-{slot:02d}.bin'])
                info,pairs=inspect(tmp)
                self.assertEqual(info['bursts'],marks)
                self.assertEqual(len(pairs),marks*2-1)
                self.assertLess(abs(info['estimate_hz']-37900),70)
            tmp.write_bytes(tmp.read_bytes()[:-1])
            with self.assertRaises(ValueError):inspect(tmp)
if __name__=='__main__':unittest.main(verbosity=2)
