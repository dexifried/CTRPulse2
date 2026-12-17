"""Regression tests against the new linked 3DS binary."""
from arm_lab import Lab, ticks, GPIO, PHYS, CLOCK
import unittest
class Driver(unittest.TestCase):
    def test_ipc(self):
        for mode in (0,2):
            sim=Lab()
            sim.wave()
            status,desc,r=sim.action(mode)
            self.assertEqual(status,2,desc)
            self.assertEqual(r[9],440 if mode else 235)
            self.assertEqual(len(sim.packets),1)
            self.assertEqual(sim.packet(mode)[2],sim.packets[0])
            self.assertTrue(0x40000 not in sim.cmds and not sim.mmio and not sim.reads)
            self.assertEqual(sim.cmds.count(0x30042),1)
            self.assertEqual(sim.cmds.count(0x90040),1)
            self.assertGreaterEqual(r[8],r[7])

    def test_failures(self):
        for kind,expected,starts in (("stuck",5,1),("no event",4,1),("busy",5,0),("early",4,1),
                                    ("error",4,1),("bad rate",5,0),("start fails",5,1)):
            s=Lab()
            s.wave()
            s.feedback=kind
            status,detail,r=s.action(0)
            self.assertEqual(status,expected,(kind,detail))
            self.assertEqual(len(s.packets),starts)
            self.assertEqual(s.cmds.count(0x40000),int(kind=="stuck"))
            self.assertFalse(s.mmio or s.reads)
            if kind=="stuck":
                self.assertGreaterEqual(r[8],r[7]+225000)
                self.assertEqual(s.action(0)[0],5)
                self.assertEqual(len(s.packets),1)

    def test_no_access_if_unverified(self):
        for case in ("pa","perm","state","old","model","denied"):
            s=Lab()
            if case=="pa": s.pa=PHYS+0x1000
            if case=="perm": s.perm=1
            if case=="state": s.state=0
            if case=="old": s.write(s.addr["hw"]+20,"I",0x0d000100)
            if case=="model": s.write(s.addr["hw"]+40,"B",4)
            if case=="denied": s.write("opened","B",0)
            s.wave()
            self.assertEqual(s.action(1,True)[0],5)
            self.assertEqual(s.action(1)[0],5)
            self.assertEqual(s.reads,0)
            self.assertFalse(s.mmio or s.packets or 0xb0040 in s.cmds)

    def test_probe_failure(self):
        for case in ("direction","no light bit"):
            s=Lab()
            if case=="direction": s.write(GPIO+2,"H",0x81)
            else: s.pin_responds=False
            self.assertEqual(s.action(1,True)[0],5)
            self.assertEqual(s.action(1)[0],5)
            self.assertFalse(s.mmio)
            self.assertFalse(s.read(GPIO,"H")[0]&16)

    def test_guard_and_full_frame(self):
        s=Lab()
        seq=s.wave()
        self.assertEqual(s.action(1)[0],5)
        self.assertFalse(s.mmio or s.reads)
        self.assertEqual(s.action(1,True)[0],3)
        self.assertFalse(s.mmio)
        s.changing=(31,0x80)  # simulated unrelated output changes between rising and falling writes
        s.tick=0x1ff100000-ticks(200000)
        status,detail,r=s.action(1)
        self.assertEqual(status,2,detail)
        self.assertEqual(r[9:12],(863,0,0))
        self.assertEqual(len(s.mmio),1727)
        self.assertTrue(all(bool(v&16)==(i%2==0) for i,(_,v) in enumerate(s.mmio[:-1])))
        self.assertEqual(s.mmio[-1][1],0x8a3 ^ 0x80)
        self.assertTrue(s.mmio[0][0]<2**33<s.mmio[-1][0])
        rising=[t for t,val in s.mmio if val&16]
        periods=[b-a for a,b in zip(rising,rising[1:]) if b-a<10000]
        self.assertLess(abs(CLOCK/(sum(periods)/len(periods))-38000),20)
        gaps=[0]+[i+1 for i,(a,b) in enumerate(zip(rising,rising[1:])) if b-a>10000]
        expected=[sum(seq[:i]) for i in range(0,67,2)]
        self.assertEqual(len(gaps),34)
        self.assertTrue(all(abs((rising[i]-rising[0])*1e6/CLOCK-v)<1.2 for i,v in zip(gaps,expected)))

    def test_preemption(self):
        for kind in ("gap","wide","frozen"):
            s=Lab()
            s.wave()
            self.assertEqual(s.action(1,True)[0],3)
            if kind=="frozen": s.freeze_high=True
            else: s.interrupt=(8 if kind=="gap" else 7,ticks(180))
            status,detail,r=s.action(1)
            self.assertIn(status,(4,5),(kind,detail))
            self.assertLessEqual(r[9],4)
            self.assertTrue(r[10]>0)
            self.assertFalse(s.read(GPIO,'H')[0]&16)
            self.assertFalse(s.mmio[-1][1]&16)

if __name__=="__main__": unittest.main(verbosity=2)
