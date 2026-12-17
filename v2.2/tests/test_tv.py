"""Drive joystick, touch and hold against the actual linked 3DS app in Unicorn."""
import unittest
from arm_lab import ticks
from device import Device, A,B,Y,X,SELECT,L,R,UP,DOWN,LEFT,RIGHT,PAD,MY
from catalog import ident
from test_controls import RECORD,KEY

TV_PAD=7
PROFILES=[
    ('Samsung32',7,[0x1a,0x60,0x79,0x65,0x68,0x62,0x58,0x61,0x2d,0x0b,0x0f,0x07,0x01,0x1f]),
    ('NEC',4,[0x43,0x40,0x7c,0x07,0x44,0x06,0x28,0x41,0x5b,0x03,0x09,0x02,0x0b,0xaa]),
]
class TvPad(unittest.TestCase):
    def test_dpad_and_touch(self):
        for bank,(proto,addr,cmd) in enumerate(PROFILES):
            s=Device();s.open(bank);s.call('app_select',11)
            s.press(X,SELECT)
            self.assertEqual((s.page_id,s.title),(TV_PAD,'OK'))
            self.assertFalse(s.mmio or s.packets)
            for key,k in [(UP,1),(DOWN,7),(LEFT,3),(RIGHT,5),(A,4),(B,6),(X,2),(L,9),(R,11)]:
                cnt=len(s.packets);s.press(key)
                self.assertEqual(len(s.packets),cnt+1)
                self.assertEqual(ident(s,s.addr['wave']),(proto,addr,cmd[k]))
                self.assertEqual(s.page_id,TV_PAD)
            s.press(Y)
            self.assertEqual((s.page_id,s.title),(PAD,'Power'))
            s.tap(231,13)
            self.assertEqual(s.page_id,TV_PAD)
            for k in range(14):
                cnt=len(s.packets)
                s.tap(54+104*(k%3),52+36*(k//3)) if k<12 else s.tap(48 if k==12 else 260,200)
                self.assertEqual(len(s.packets),cnt+1)
                self.assertEqual(ident(s,s.addr['wave']),(proto,addr,cmd[k]))
                self.assertEqual(s.packet(0)[2],s.packets[-1])
            s.tap(137,202)
            self.assertEqual((s.page_id,s.title),(PAD,'Power'))
            self.assertEqual(len(s.packets),23)
            self.assertFalse(s.mmio)
    def test_held_and_chords(self):
        s=Device();s.press(X,SELECT)
        s.press(UP|LEFT)
        self.assertFalse(s.packets)
        s.press(UP)
        for _ in range(16):
            s.tick+=ticks(420000);s.call('app_input',0,UP,37)
        self.assertEqual(len(s.packets),12)
        self.assertEqual(len(set(s.packets)),1)
        s.press(RIGHT);s.call('app_input',0,0,37)
        s.tick+=ticks(800000);s.call('app_input',0,RIGHT,37)
        self.assertEqual(len(s.packets),13)
        s.press(A)
        s.tick+=ticks(800000);s.call('app_input',0,A,37)
        self.assertEqual(len(s.packets),14)
        s.press(X)
        s.call('app_input',B,B,37) # no manual delay
        self.assertEqual(len(s.packets),16)
        self.assertEqual(s.title,'Back')
    def test_user_labels_and_unavailable_actions(self):
        def button(label,code):
            return KEY.replace(b'Power',label).replace(b'02 00',code+b' 00')
        doc=RECORD+button(b'Arrow_up',b'60')+button(b'Enter',b'68')+button(b'Return',b'58')
        doc+=button(b'Left',b'02')+button(b'Home',b'79')+button(b'Smart Hub',b'79')
        s=Device({MY:doc});s.open(2);s.press(X,SELECT)
        self.assertEqual(s.page_id,TV_PAD)
        for key,cmd in [(UP,96),(A,104),(B,88)]:
            s.press(key)
            self.assertEqual(ident(s,s.addr['wave']),('Samsung32',7,cmd))
        self.assertEqual(len(s.packets),3)
        for key in (DOWN,RIGHT,LEFT,X,L,R):s.press(key)
        self.assertEqual(len(s.packets),3) # absent, duplicate, or power
        s.press(Y);s.open(3);s.press(A);s.press(X,SELECT)
        self.assertEqual(s.page_id,PAD)
        self.assertEqual(len(s.packets),3)
if __name__=='__main__':unittest.main(verbosity=2)
