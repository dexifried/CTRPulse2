"""Fault injection for the receiver profiles, pin sampling and rolling evidence."""
import struct
import unittest
from arm_lab import Lab,ticks,GPIO,CLOCK,TLS
from device import Device,A,B,L,R,X,Y,SELECT,MY
from catalog import CAP,SIG
from test_learning import decode_stream

DIR='sdmc:/3ds/CTRPulse22/'
class Receiver21(unittest.TestCase):
    def test_profile_streams_and_partial(self):
        d=Device();d.press(X)
        for cfg in [(4,1),(3,1),(15,0)]:
            d.capture_key([1600],37900)
            self.assertEqual(d.rx_mode[-1],cfg)
            self.assertEqual(d.stage,0)
            self.assertIn('Only one burst',d.events[-1][1])
            self.assertFalse(d.bridge_log or d.mmio or d.packets or d.receive)
            d.press(SELECT)
        self.assertEqual(d.cmds.count(0x500c2),3)
        self.assertEqual(d.cmds.count(0x60000),3)
        self.assertEqual(d.cmds.count(0x100000),6)
        d.feedback='ended'
        d.capture_key([1000,1000,700,500,450])
        self.assertEqual(d.stage,0)
        self.assertIn('ended early',d.events[-1][1])
        self.assertEqual(d.read('rx_report','5B'),(4,1,1,6,0))
        self.assertNotIn(MY,d.files)
    def test_one_burst_is_never_a_key(self):
        d=Lab()
        for precise in (True,False):
            for seq in ([1600],[4500],[4500,4500,30]):
                err=decode_stream(d,seq,37900,raw=precise)
                self.assertIn('Only one burst',d.text(err))
                rate,t,n=d.read(CAP+20+24576*8,'3I')
                self.assertLess(abs(rate-37900),100)
                self.assertLess(abs(t-seq[0]),20)
                self.assertEqual(n,1)
                self.assertEqual(d.read(SIG+48,'B'),(0,))
    def test_direct_and_replay(self):
        d=Device()
        seq=d.durations();expected=d.packet(0)[2]
        d.press(X);d.press(L)
        d.write(TLS+0x180,'II',0x8002,0x233450)
        for step in [1,2]:
            d.capture_key(seq)
            self.assertEqual((d.stage,d.bridge[11]),(step,0xa5))
            self.assertEqual(d.read(TLS+0x180,'II'),(0x8002,0x233450))
            self.assertFalse(d.bridge_handle or d.receive or d.packets or d.mmio)
            self.assertEqual(d.events[-1][1],'decoded')
        self.assertEqual([x for x in d.bridge_log if x[0]=='write'],[('write',11,164),('write',11,165)]*2)
        self.assertEqual(set(d.cmds),{0xf0000})
        d.user_label='Vol -';d.press(X);d.press(A)
        self.assertIn(b'protocol: Samsung32',d.files[MY])
        d.press(A)
        self.assertEqual(d.packets,[expected])
    def test_direct_unknown(self):
        d=Device();d.press(X);d.press(L);d.press(Y)
        for _ in range(2): d.capture_key([900,700,600,850,1000,4900,850])
        self.assertEqual(d.stage,2)
        d.press(A)
        self.assertIn(b'type: raw',d.files[MY])
        self.assertFalse(d.receive or d.bridge_handle or d.packets or d.mmio)
    def test_guards(self):
        for fault in ('busy','map','model','high','direction','bridge unavailable','read failure',
                      'mask','efcr','dir','mcr','activation failure','bad activation'):
            with self.subTest(fault=fault):
                s=Lab();s.feedback=fault
                if fault=='map':s.perm=1
                if fault=='model':s.write(s.addr['hw']+40,'B',4)
                if fault=='high':s.write(GPIO,'H',0x8b3)
                if fault=='direction':s.write(GPIO+2,'H',0xb1)
                if fault=='mask':s.bridge[12]=1
                if fault=='efcr':s.bridge[15]=4
                if fault=='dir':s.bridge[10]=0
                if fault=='mcr':s.bridge[4]=0
                initial=dict(s.bridge)
                self.assertTrue(s.call('listen_once',SIG,3))
                if fault not in ('activation failure','bad activation'):
                    self.assertFalse([x for x in s.bridge_log if x[0]=='write'])
                self.assertEqual(s.bridge,initial)
                self.assertFalse(s.bridge_handle or s.receive or s.packets or s.mmio)
                self.assertNotIn(0x500c2,s.cmds)
                if fault=='bridge unavailable':
                    self.assertEqual(s.read('gate_status')[0],0x09401bfe)
    def test_timeout_and_rollback(self):
        for case in ('normal','one bad restore','restore failure'):
            s=Lab();s.feedback=case
            err=s.text(s.call('listen_once',SIG,3))
            self.assertFalse(s.packets or s.mmio)
            if case=='restore failure':
                self.assertIn('restore failed',err)
                self.assertTrue(s.bridge_handle)
                self.assertEqual(s.action(0)[0],5)
                s.feedback='normal'
                self.assertTrue(s.call('gate_release'))
            else:self.assertIn('No light',err)
            self.assertEqual(s.bridge[11],0xa5)
            self.assertFalse(s.bridge_handle or s.receive)
    def test_txrc_latch(self):
        d=Lab();d.wave()
        self.assertEqual(d.action(1,True)[0],3)
        d.interrupt=(7,ticks(80))
        self.assertEqual(d.action(1)[0],4)
        count=len(d.mmio)
        self.assertEqual(d.action(1,True)[0],5)
        self.assertEqual(d.action(1)[0],5)
        self.assertEqual(d.action(0)[0],2)
        self.assertEqual(len(d.mmio),count)
        self.assertEqual(len(d.packets),1)
    def test_rotation(self):
        d=Device();p=d.addr['capture']
        for i in range(10):
            if i==4:
                d=Device(d.files);p=d.addr['capture']
            d.write(p,'5I',5,1500,i,38100,0)
            d.write(p+20,'5I',0,7070,14140,21210,28280)
            d.write(p+20+24576*4,'5I',80,80,90,80,90)
            self.assertEqual(d.call('archive_trace'),i%8)
            data=d.files[DIR+'last_rx.bin']
            self.assertEqual(data,d.files[DIR+f'rx-{i%8:02d}.bin'])
            self.assertEqual(struct.unpack_from('<6I',data),(0x32585249,CLOCK,5,1500,38100,i))
            self.assertEqual(len(data),64)
        self.assertEqual(len(d.files),10)
        d.write(p,'I',0)
        self.assertEqual(d.call('archive_trace'),0xffffffff)
        self.assertEqual(d.files[DIR+'last_rx.bin'],data)

if __name__=='__main__':unittest.main(verbosity=2)
