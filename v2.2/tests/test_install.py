"""Exercise the optional upgrade utility with an in-memory FTP double only."""
import unittest
import sys
from ftplib import error_perm
from hashlib import sha256
from unittest.mock import patch
from arm_lab import ROOT
sys.path.insert(0,str(ROOT/'tools'))
import install_ftpd as upd

class MemoryFtp:
    def __init__(self):
        self.dirs={'/3ds/CTRPulse21'}
        self.current=''
        self.files={'/3ds/CTRPulse21/CTRPulse21.3dsx':b'previous'}
        self.uploads=0
        self.corrupt=False
    def cwd(self,d):
        if d not in self.dirs:raise error_perm('550 no folder')
        self.current=d
    def mkd(self,d):self.dirs.add(d)
    def fullname(self,n):return n if n.startswith('/') else self.current+'/'+n
    def voidcmd(self,command):assert command=='TYPE I'
    def size(self,name):
        key=self.fullname(name)
        if key not in self.files:raise error_perm('550 not found')
        return len(self.files[key])
    def retrbinary(self,cmd,receive):
        assert cmd.startswith('RETR ')
        receive(self.files[self.fullname(cmd[5:])])
    def storbinary(self,cmd,stream):
        assert cmd.startswith('STOR ') and cmd.endswith('.tmp')
        self.uploads+=1
        self.files[self.fullname(cmd[5:])]=b'bad' if self.corrupt else stream.read()
    def rename(self,source,target):
        assert self.fullname(target) not in self.files
        self.files[self.fullname(target)]=self.files.pop(self.fullname(source))
class Installer(unittest.TestCase):
    def test_write_and_verify_once(self):
        f=MemoryFtp();app=upd.APP.read_bytes()
        with patch.object(upd,'OLD',sha256(b'previous').hexdigest()):
            self.assertIn('Uploaded',upd.install(f,app))
            self.assertEqual(f.files[upd.DEST+'/'+upd.FILE],app)
            n=f.uploads
            self.assertIn('Already',upd.install(f,app))
            self.assertEqual(f.uploads,n)
            self.assertEqual(f.files['/3ds/CTRPulse21/CTRPulse21.3dsx'],b'previous')
            self.assertFalse(any(name.endswith('.tmp') for name in f.files))
    def test_fail_closed(self):
        f=MemoryFtp();app=upd.APP.read_bytes()
        with self.assertRaises(ValueError):upd.install(f,app)
        self.assertEqual(f.uploads,0)
        key=upd.DEST+'/'+upd.FILE
        with patch.object(upd,'OLD',sha256(b'previous').hexdigest()):
            f.files[key]=b'keep'
            with self.assertRaises(ValueError):upd.install(f,app)
            self.assertEqual(f.files.pop(key),b'keep')
            self.assertEqual(f.uploads,0)
            f.corrupt=True
            with self.assertRaises(ValueError):upd.install(f,app)
            self.assertNotIn(key,f.files)
if __name__=='__main__':unittest.main(verbosity=2)
