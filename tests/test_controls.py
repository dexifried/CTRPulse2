"""Drive the compiled CTR-001 app with button events and simulated SD and IR."""
import csv
import hashlib
import unittest

from arm_lab import ROOT, Lab, ticks, GPIO
from device import (Device,A,B,SELECT,L,R,X,Y,RIGHT,LEFT,UP,DOWN,MY,LIB,PAD,RX,
                    TOOLS,STATS,BANKS,FUNCTIONS,DELETE)
from catalog import SIG,BUFFER,DECODE,ident

RECORD=b'Filetype: IR signals file\nVersion: 1\n'
KEY=b'#\nname: Power\ntype: parsed\nprotocol: Samsung32\naddress: 07 00 00 00\ncommand: 02 00 00 00\n'
RAW=b'#\nname: A lamp\ntype: raw\nfrequency: 38000\nduty_cycle: 0.330000\ndata: 2000 1300 440 520 640 800 500 42000\n'

class Original(unittest.TestCase):
    def test_previous_packets(self):
        sim=Lab()
        with open(ROOT/'tests/reference_1.1.csv') as fp:
            for row in csv.DictReader(fp):
                bank,i=int(row['bank']),int(row['key'])
                if not i: sim.show(sim.call('app_bank',bank))
                sim.call('app_select',i)
                for mode,column in [(0,'sir_sha256'),(2,'pair36_sha256')]:
                    self.assertEqual(hashlib.sha256(sim.packet(mode)[2]).hexdigest(),row[column])
                self.assertTrue(sim.call('wave_plan',sim.addr['plan'],sim.addr['wave']))
                b=sim.cpu.mem_read(sim.addr['plan'],12+4*sim.read('plan')[0])
                self.assertEqual(hashlib.sha256(b).hexdigest(),row['txrc_sha256'])
    def test_start_and_power(self):
        s=Device()
        self.assertFalse(s.cmds or s.packets or s.mmio)
        self.assertEqual(s.title,'Vol -')
        for bank in (0,1):
            s.open(bank)
            for i in range(12):
                s.call('app_select',i)
                before=len(s.packets)
                s.press(A)
                self.assertEqual(len(s.packets),before+(i!=11))
                if i==11:
                    s.press(A,SELECT)
                    self.assertEqual(len(s.packets),before+1)
    def test_navigation(self):
        s=Device()
        s.tap(160,50)
        self.assertEqual(s.title,'Vol +')
        self.assertFalse(s.packets)
        s.tap(160,202)
        self.assertEqual(len(s.packets),1)
        s.tap(40,199)
        self.assertEqual(s.page_id,BANKS)
        s.tap(128,134)
        self.assertEqual((s.page_id,s.bank),(FUNCTIONS,3))
        s.tap(100,48)
        self.assertEqual((s.page_id,s.title),(PAD,'Power'))
        s.tap(300,14)
        self.assertEqual(s.read('ui','3I')[1],12)
        s.tap(10,14);s.press(LEFT)
        self.assertEqual(s.read('ui','3I')[1],316)
        s.press(RIGHT)
        self.assertEqual(s.read('ui','3I')[1],0)
        s.press(B)
        self.assertEqual(s.page_id,TOOLS)
        s.press(A)
        self.assertEqual(s.page_id,FUNCTIONS)
        s.press(B);s.press(B)
        self.assertEqual(s.page_id,PAD)
        s.press(Y)
        self.assertEqual(s.page_id,STATS)
        self.assertEqual(len(s.packets),1)
    def test_alternate_ir_modes(self):
        s=Device()
        s.press(R);s.press(A)
        self.assertFalse(s.packets or s.mmio)
        s.press(Y)
        self.assertEqual(s.read('last','B')[0],3)
        s.press(A)
        self.assertTrue(s.mmio)
        self.assertEqual(s.read(GPIO,'H')[0]&16,0)
        s.press(R);s.press(A)
        self.assertEqual(len(s.packets[-1]),440)

class Buttons(unittest.TestCase):
    def test_frame_count_and_trim(self):
        s=Device()
        s.press(B);s.press(DOWN);s.press(DOWN);s.press(A)
        self.assertEqual(s.read('ui','5I')[4],2)
        seq=s.durations()
        self.assertEqual(seq[67:],[46000,4500,4500,550,1650,550])
        s.press(DOWN);s.press(DOWN);s.press(A)
        t=s.durations()
        self.assertEqual((seq[0]-t[0],t[1]-seq[1]),(80,80))
        s.press(B);s.press(A)
        self.assertEqual(len(s.packets),1)
    def test_sony_repeat_train(self):
        s=Device()
        s.open(3);s.press(A)
        v=s.durations()
        starts=[sum(v[:j]) for j in range(0,len(v),2) if v[j]==2400]
        self.assertEqual(starts,[0,45000,90000])
        self.assertEqual(ident(s,s.addr['wave']),('SIRC',1,21))
        s.press(A)
        self.assertFalse(s.packets)
        s.press(A,SELECT)
        self.assertEqual(len(s.packets),1)
    def test_rc_toggle(self):
        for protocol in ('RC5','RC6'):
            key=KEY.replace(b'Samsung32',protocol.encode()).replace(b'Power',b'Volume')
            s=Device({MY:RECORD+key})
            s.open(2)
            s.press(A);s.press(A);s.press(A)
            self.assertEqual(len(s.packets),3)
            self.assertEqual(s.packets[0],s.packets[2])
            self.assertNotEqual(s.packets[0],s.packets[1])
    def test_hold_release_and_stop(self):
        s=Device()
        s.press(B)
        for _ in range(3):s.press(DOWN)
        s.press(A);s.press(B);s.press(A)
        for _ in range(18):
            s.tick+=ticks(400000)
            s.call('app_input',0,A,37)
        self.assertEqual(len(s.packets),12)
        s.press(A)
        s.call('app_input',0,0,37)
        s.tick+=ticks(1000000);s.call('app_input',0,A,37)
        self.assertEqual(len(s.packets),13)
        s.call('app_select',11);s.press(A,SELECT)
        s.tick+=ticks(1000000);s.call('app_input',0,A|SELECT,37)
        self.assertEqual(len(s.packets),14)
    def test_library_search(self):
        s=Device()
        s.open(3);s.press(DOWN);s.press(A)
        s.press(B)
        for _ in range(3):s.press(DOWN)
        s.press(A);s.press(B);s.press(A)
        self.assertEqual(s.title,'Vol_up')
        s.tick+=ticks(1200000)
        s.call('app_input',0,A,37)
        self.assertEqual(s.read('ui','3I')[1],1)
        s.call('app_input',0,0,37)
        self.assertEqual(len(s.packets),2)
        s.user_label="Raise"
        s.press(X)
        self.assertEqual(s.title,'Raise')
        self.assertIn(b'name: Raise\n',s.files[MY])
    def test_long_tx_requires_chord_and_cancels(self):
        raw=RAW.split(b'data:')[0]+b'data: '+b'500 120000 '*8+b'500\n'
        s=Device({MY:RECORD+raw});s.open(2)
        s.press(R);s.press(Y)
        s.press(A)
        self.assertFalse(s.mmio)
        s.cancel_key=B
        s.press(A,SELECT)
        self.assertEqual(s.events[-1],(0,'Stopped during pause'))
        self.assertTrue(s.mmio)
        self.assertEqual(s.read(GPIO,'H')[0]&16,0)
        self.assertFalse(s.packets)

class SD(unittest.TestCase):
    def test_import_copy_and_export(self):
        path=LIB+'Room/TV.ir'
        s=Device({path:RECORD+KEY+RAW})
        self.assertEqual(s.read('bank_count')[0],8)
        s.open(7);s.press(RIGHT)
        self.assertEqual(s.title,'A lamp')
        s.user_label='My lamp';s.press(B);s.press(A)
        self.assertEqual(s.bank,2)
        self.assertIn(b'42000\n',s.files[MY])
        self.assertEqual(s.files[path],RECORD+KEY+RAW)
        s.cpu.mem_write(BUFFER,b'Desk\0')
        s.show(s.call('export_remote',BUFFER))
        self.assertEqual(s.files[LIB+'Desk.ir'],s.files[MY])
        self.assertTrue(s.call('export_remote',BUFFER))
        s.cpu.mem_write(BUFFER,b'../bad\0')
        self.assertTrue(s.call('export_remote',BUFFER))
    def test_rename_reorder_and_remove(self):
        s=Device({MY:RECORD+KEY+RAW});s.open(2)
        s.user_label='TV';s.press(B);s.press(A)
        self.assertEqual(s.title,'TV')
        s.press(A)
        self.assertFalse(s.packets,'built-in power code remains protected after renaming')
        s.show(s.call('edit_remote',4,0,0,BUFFER))
        self.assertLess(s.files[MY].index(b'A lamp'),s.files[MY].index(b'name: TV'))
        s.open(2)
        s.call('app_select',0)
        s.press(B);s.press(UP);s.press(A)
        self.assertEqual(s.page_id,DELETE)
        s.press(A);self.assertIn(b'A lamp',s.files[MY])
        s.press(A,SELECT)
        self.assertNotIn(b'A lamp',s.files[MY])
        self.assertIn(b'A lamp',s.files[MY+'.bak'])
    def test_failures_and_restore(self):
        for case in ('write','flush','rename'):
            s=Device({MY:RECORD+RAW});s.fail=case
            self.assertTrue(s.call('edit_remote',0,0,s.addr['current'],BUFFER))
            self.assertEqual(s.files[MY],RECORD+RAW)
            self.assertEqual(s.bank,0)
        t=Device({MY+'.bak':RECORD+KEY})
        t.open(2)
        self.assertEqual(t.title,'Power')
        self.assertEqual(t.files[MY],RECORD+KEY)
    def test_duplicate_and_corrupt(self):
        s=Device({MY:RECORD+KEY})
        s.call('app_select',11)
        self.assertTrue(s.call('edit_remote',0,0,s.addr['current'],BUFFER))
        self.assertEqual(s.files[MY],RECORD+KEY)
        s.files[MY]=b'broken'
        self.assertTrue(s.call('edit_remote',0,0,s.addr['current'],BUFFER))
        self.assertEqual(s.files[MY],b'broken')
    def test_bad_files(self):
        for data in (b'',b'\0',RECORD.replace(b'1',b'3'),RECORD+KEY.replace(b'Power',b'a'*100),
                     RECORD+RAW.replace(b'38000',b'76543'),RECORD+RAW.replace(b'2000',b'0'),
                     RECORD+KEY.replace(b'02 00',b'02 11'),RECORD+KEY+b'type: raw\n',
                     RECORD+RAW.replace(b'2000',b'9'*50),RECORD+KEY.replace(b'Samsung32',b'???')):
            s=Device({MY:data})
            err=s.call('app_bank',2)
            if not err:
                s.press(A,SELECT)
                self.assertFalse(s.mmio or s.packets)
    def test_nul_bom_and_crlf(self):
        s=Device({MY:b'\xef\xbb\xbf'+(RECORD+RAW).replace(b'\n',b'\r\n')})
        s.open(2);self.assertEqual(s.title,'A lamp')
        s.press(A)
        self.assertTrue(s.packets)

if __name__=='__main__':unittest.main(verbosity=2)
