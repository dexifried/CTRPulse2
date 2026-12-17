"""Install next to the known 2.1 build on an explicitly named ftpd server.
The remote is checked before any write. Existing app files are never replaced.
"""
import argparse
from ftplib import FTP, error_perm, all_errors
from io import BytesIO
from hashlib import sha256
from pathlib import Path
from secrets import token_hex
import sys

OLD = '677ef1592eb093be30b2c207c24de18a71ec4f5adc6bb7557f3f74a45a8b0ec2'
ROOT = Path(__file__).resolve().parents[1]
FILE = 'CTRPulse22.3dsx'
APP = ROOT/'sd'/'3ds'/'CTRPulse22'/FILE
DEST = '/3ds/CTRPulse22'

def download(ftp,path,size):
    data=bytearray()
    def receive(block):
        if len(data)+len(block)>size:
            raise ValueError('Unexpected remote file size. No replacement attempted.')
        data.extend(block)
    ftp.retrbinary('RETR '+path,receive)
    return bytes(data)

def install(ftp,blob):
    if not blob.startswith(b'3DSX'): raise ValueError('Missing 3DSX header')
    old=download(ftp,'/3ds/CTRPulse21/CTRPulse21.3dsx',882980)
    if sha256(old).hexdigest()!=OLD:
        raise ValueError('Expected CTR Pulse 2.1 was not found. No write performed.')
    try:
        ftp.cwd(DEST)
    except error_perm as error:
        if not str(error).startswith('550'): raise
        ftp.mkd(DEST)
        ftp.cwd(DEST)
    result=put(ftp,FILE,blob)
    folder=APP.parent/'licenses'
    if folder.is_dir():
        try: ftp.cwd(DEST+'/licenses')
        except error_perm as e:
            if not str(e).startswith('550'): raise
            ftp.mkd(DEST+'/licenses')
            ftp.cwd(DEST+'/licenses')
        for entry in sorted(folder.iterdir()):
            if entry.name in ('GPL-3.0.txt','libctru-notice.md','NOTICE.md','OFL.txt','Mbed-TLS.txt'):
                put(ftp,entry.name,entry.read_bytes())
    return result

def put(ftp,name,blob):
    def present():
        try:
            ftp.voidcmd('TYPE I')
            length=ftp.size(name)
        except error_perm as error:
            if str(error).startswith('550'): return False
            raise
        if length!=len(blob) or download(ftp,name,len(blob))!=blob:
            raise ValueError('A different version already exists. It has been left in place.')
        return True
    if present(): return 'Already present and verified'
    stage='stage-'+token_hex(8)+'.tmp'
    ftp.storbinary('STOR '+stage,BytesIO(blob))
    if download(ftp,stage,len(blob))!=blob:
        raise ValueError('Verification failed before rename. The temporary file is '+stage)
    if present(): return 'Already present and verified'
    ftp.rename(stage,name)
    if not present(): raise ValueError('Final download check failed')
    return 'Uploaded and verified'

def main():
    args=argparse.ArgumentParser(description='Copy CTR Pulse 2.2 to the original test console running ftpd.')
    args.add_argument('address')
    args.add_argument('port',type=int,nargs='?',default=5000)
    a=args.parse_args()
    blob=APP.read_bytes()
    print('Local SHA-256',sha256(blob).hexdigest())
    with FTP(timeout=10) as ftp:
        ftp.connect(a.address,a.port)
        ftp.login()
        print(install(ftp,blob),DEST+'/'+FILE)
if __name__=='__main__':
    try: main()
    except all_errors + (ValueError,) as exc:
        sys.exit('Install stopped. '+str(exc))
