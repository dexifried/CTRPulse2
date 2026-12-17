"""Independent limits and optical timing checks on the linked ARM code."""
import random
from itertools import accumulate
import unittest
from device import Device,MY,A,SELECT
from arm_lab import Lab
from catalog import BUFFER, SIG
from test_controls import RECORD, KEY

class Bounds(unittest.TestCase):
    def setUp(self):
        self.s=Lab()

    def accept(self,us,hz=38000):
        s=self.s
        s.write(BUFFER,f'{3+len(us)}I',hz,0,len(us),*us)
        return s.call('wave_check',BUFFER)

    def test_fixed(self):
        self.assertTrue(self.accept([78,520,600]))
        self.assertFalse(self.accept([64,520,600]))
        self.assertTrue(self.accept([150,40,150]))
        self.assertFalse(self.accept([150,39,150]))
        self.assertTrue(self.accept([40000,180000,300]))
        self.assertFalse(self.accept([40001,180000,300]))
        self.assertFalse(self.accept([300,180001,300]))
        self.assertFalse(self.accept([600,500]))
        self.assertFalse(self.accept([600],31999))
        self.assertFalse(self.accept([600],60001))
        self.assertTrue(self.accept([600],32000))
        self.assertTrue(self.accept([600],60000))
        self.assertFalse(self.accept([600,179000]*34+[600]))
        self.assertFalse(self.accept([39000,500,39000]))
        self.assertFalse(self.accept([200,500]*512+[200]))

    def test_moving_window_limits(self):
        rng=random.Random(210)
        for _ in range(180):
            us=[]
            for i in range(rng.randrange(1,23)):
                us += [rng.randint(300,40000),rng.randint(200,175000)]
            us.pop()
            starts=list(accumulate(us,initial=0))
            ranges=list(zip(starts[::2],starts[1::2]))
            good=sum(us[::2])<=560000
            for span,limit in [(100000,75000),(250000,130000),(1000000,250000)]:
                for t in starts:
                    for begin in (t,t-span):
                        good &= sum(max(0,min(end,begin+span)-max(left,begin)) for left,end in ranges)<=limit
            self.assertEqual(self.accept(us),good,us)

    def test_lg_extra_fields(self):
        key=KEY.replace(b'07 00',b'04 00').replace(b'02 00',b'08 00').replace(b'Samsung32',b'NEC')
        for extra,valid in [(b'bits: 32\nvalue: 20 DF 10 EF\n',True),
                            (b'bits: 32\nvalue: 20 DF 10 EE\n',False),
                            (b'bits: 32\n',False)]:
            s=Device({MY:RECORD+key+extra});s.open(2)
            s.press(A,SELECT)
            self.assertEqual(len(s.packets),int(valid))
    def test_marker_preserved(self):
        s=self.s
        self.assertTrue(s.call('wave_marker',s.addr['wave'],38000))
        self.assertEqual(s.durations(),[600,1200,900,1200,1200,1200,900,1200,600])

    def test_max_frames(self):
        s=self.s
        s.show(s.call('app_bank',0))
        for frames in (1,2,3,4,5):
            s.show(s.call('codec_render',s.addr['current'],s.addr['wave'],frames,0))
            d=s.durations()
            self.assertEqual(len(d),67+6*(frames-1))
        self.assertTrue(s.call('codec_render',s.addr['current'],s.addr['wave'],6,0))
        self.assertEqual(s.read('wave','III')[2],0)
    def test_pioneer_multiple_complete_frames(self):
        s=self.s
        body=b'name: V\ntype: parsed\nprotocol: Pioneer\naddress: AA 00 00 00\ncommand: 1C 00 00 00\n'
        b=RECORD+body
        s.cpu.mem_write(BUFFER,b)
        s.show(s.call('ir_index',s.addr['remote'],BUFFER,len(b)))
        s.show(s.call('ir_get',s.addr['remote'],0,SIG))
        s.show(s.call('codec_render',SIG,s.addr['wave'],0,0))
        v=s.durations()
        half=len(v)//2
        self.assertEqual(v[:half],v[half+1:])
        # The 33rd data bit is 0. Its last 500 us of space and the
        # 26 ms inter-frame silence are adjacent, so form one dark interval.
        self.assertEqual(v[half],500+26000)
        self.assertEqual(sum(v[:half+1]),87725)
    def test_short_nec_repeats(self):
        s=self.s
        s.show(s.call('app_bank',1))
        s.show(s.call('codec_render',s.addr['current'],s.addr['wave'],3,0))
        v=s.durations()
        self.assertEqual([sum(v[:i]) for i in (68,72)],[110000,220000])
    def test_timing_too_large_not_partially_sent(self):
        s=self.s
        seq=[550,120000]*7+[550]
        self.assertTrue(self.accept(seq))
        self.assertFalse(s.call('wave_packet',s.addr['uart'],BUFFER,0))
        self.assertEqual(s.read('uart','IH')[1],0)
        self.assertTrue(s.call('wave_plan',s.addr['plan'],BUFFER))
if __name__=='__main__': unittest.main(verbosity=2)
