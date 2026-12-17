"""End-to-end learning, file persistence, replay and negative controls."""
from device import Device,A,B,X,Y,R,L,RIGHT,DOWN,SELECT,RX,MY,PAD
from arm_lab import Lab, ticks, CLOCK, GPIO
from catalog import SIG, CAP, BUFFER
import unittest
import random
import math

def decode_stream(s,seq,hz=38000,raw=False,noise=False):
    rng=random.Random(301)
    t=0
    stamp=[]
    for i,us in enumerate(seq):
        if i%2==0:
            for j in range(round(hz*us/1e6)):
                if noise and j==5 and rng.random()<0.2:continue
                stamp.append(ticks(t+j*1e6/hz)+(rng.randrange(0,160) if noise else 0))
        t+=us
    s.write(CAP,'5I',len(stamp),0,0,0,0)
    s.write(CAP+20,f'{len(stamp)}I',*stamp)
    return s.call('capture_decode',CAP,SIG,int(raw))

class Learn(unittest.TestCase):
    def test_full_physical_interface_simulation(self):
        s=Device()
        seq=s.durations()
        expected=s.packet(0)[2]
        s.press(X)
        self.assertEqual(s.page_id,RX)
        for step in (1,2):
            s.capture_key(seq)
            self.assertEqual(s.stage,step)
            self.assertFalse(s.receive or s.mmio or s.packets or MY in s.files)
            self.assertNotIn(0xb0040,s.cmds)
            self.assertNotIn(0x30042,s.cmds)
            self.assertEqual(s.events[-1],(1,'decoded'))
        s.user_label='Sofa volume'
        s.press(X)
        s.press(A)
        self.assertEqual((s.bank,s.page_id,s.title),(2,PAD,'Sofa volume'))
        self.assertIn(b'protocol: Samsung32\n',s.files[MY])
        self.assertIn(b'command: 0B 00 00 00',s.files[MY])
        self.assertFalse(s.packets)
        t=Device(s.files)
        t.press(L);t.press(DOWN);t.press(DOWN);t.press(A)
        self.assertEqual(t.title,'Sofa volume')
        t.press(A)
        self.assertEqual(t.packets,[expected])
        t.press(R);t.press(Y);t.press(A)
        self.assertEqual(len(t.packets),1)
        self.assertEqual(len(t.mmio),1727)
        self.assertFalse(t.read(GPIO,'H')[0]&16)
    def test_raw_unknown_mismatch_relaunch(self):
        s=Device()
        seq=[900,700,600,850,1000,4900,850]
        other=[1400,2100,500,520,970,18000,1050]
        s.press(X);s.press(Y)
        for key,stage in [(seq,1),(other,1),(other,2)]:
            s.capture_key(key)
            self.assertEqual(s.stage,stage)
            self.assertFalse(MY in s.files)
        s.press(A)
        self.assertEqual(s.title,'Key 001')
        self.assertIn(b'type: raw',s.files[MY])
        self.assertIn(b'duty_cycle: 0.166667',s.files[MY])
        t=Device(s.files);t.open(2)
        self.assertLess(max(abs(a-b) for a,b in zip(t.durations(),other)),20)
        t.press(A)
        self.assertEqual(len(t.packets),1)
        t.press(X)
        t.capture_key(seq);t.capture_key(seq);t.press(A)
        self.assertEqual(t.title,'Key 002')
        self.assertIn(b'name: Key 001',t.files[MY])
    def test_abort_without_carrier(self):
        s=Device();s.press(X)
        s.press(A)
        self.assertEqual(s.stage,0)
        self.assertIn('No light',s.events[-1][1])
        self.assertFalse(s.mmio or s.packets or s.receive)
        s.feedback='rx cleanup'
        s.capture_key([600,700,600,700,600])
        self.assertEqual(s.stage,0)
        self.assertIn('cleanup',s.events[-1][1])
        self.assertFalse(s.packets or s.mmio or MY in s.files)
        self.assertEqual(s.action(0)[0],5)
    def test_direction_and_map(self):
        for mode in ('map','direction','busy','denied'):
            s=Lab()
            if mode=='map':s.perm=1
            elif mode=='direction':s.write(GPIO+2,'H',0xb1)
            elif mode=='busy':s.feedback='busy'
            else:s.write('opened','B',0)
            self.assertTrue(s.call('listen_once',SIG,0))
            self.assertFalse(s.packets or s.mmio or s.receive)
            self.assertNotIn(0x500c2,s.cmds)
    def test_noisy_capture(self):
        for sam in (False,True):
            s=Lab()
            seq=s.wave(sam,7,0x0b)
            s.show(decode_stream(s,seq,noise=True))
            self.assertEqual(s.read(SIG+48,'B4x'),(0,))
            self.assertEqual(s.read(SIG+52,'B3xII'),(4 if sam else 0,7,0xb))
    def test_mixed_signals_keep_raw(self):
        s=Lab()
        seq=s.wave()+[45000]+s.wave(True,7,7)
        s.show(decode_stream(s,seq))
        self.assertEqual(s.read(SIG+48,'B'),(1,))
        self.assertEqual(s.read(SIG+76)[0],len(seq))
    def test_bad_edges(self):
        s=Lab()
        s.write(CAP,'5I',6,0,0,0,0)
        s.write(CAP+20,'6I',0,20,40,40,80,200)
        self.assertIn('Invalid edge',s.text(s.call('capture_decode',CAP,SIG,0)))
        s.write(CAP,'I',24576)
        self.assertIn('too long',s.text(s.call('capture_decode',CAP,SIG,0)))
        self.assertTrue(decode_stream(s,s.wave(),30000,True))
    def test_burst_timing_fallback(self):
        s=Device()
        seq=s.durations()
        s.press(X);s.press(Y);s.press(Y)
        s.perm=1
        for i in [1,2]:
            s.tick+=ticks(250000)
            base=s.tick+ticks(9000)
            s.burst_times=[base+ticks(sum(seq[:j])) for j in range(0,len(seq),2)]
            s.call('app_input',A,A,37)
            self.assertEqual(s.stage,i,s.events)
            self.assertFalse(s.mmio or s.packets or s.receive or s.reads)
        self.assertGreater(s.count_reads,0)
        s.press(A)
        self.assertIn(b'protocol: Samsung32',s.files[MY])
    def test_batched_counts_and_fault(self):
        for case in ('batched','count failed'):
            s=Lab();s.feedback=case
            s.burst_times=[s.tick+ticks(5000)]*2
            detail=s.text(s.call('listen_once',SIG,2))
            self.assertIn('batched' if case=='batched' else 'unavailable',detail)
            self.assertFalse(s.receive or s.mmio or s.packets)
    def test_no_unconfirmed_write(self):
        s=Device();s.press(X)
        s.capture_key([600,500,600,500,800,500,400])
        self.assertEqual(s.stage,1)
        s.press(B)
        self.assertFalse(s.files or s.mmio or s.packets)

if __name__=='__main__':unittest.main(verbosity=2)
