"""Install next to the known 1.1 build on an explicitly named ftpd server.
The remote is checked before any write. Existing app files are never replaced.
"""
import argparse
from ftplib import FTP, error_perm, all_errors
from io import BytesIO
from hashlib import sha256
from pathlib import Path
from secrets import token_hex
import sys

OLD = 'b87860cff31c37899fcabf99bac788311020bfd31b60213ab431ddeffa3a7cb3'
ROOT = Path(__file__).resolve().parents[1]
FILE = 'CTRPulse2.3dsx'
APP = ROOT/'sd'/'3ds'/'CTRPulse2'/FILE
DEST = '/3ds/CTRPulse2'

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
    old=download(ftp,'/3ds/CTRPulse/CTRPulse.3dsx',173432)
    if sha256(old).hexdigest()!=OLD:
        raise ValueError('Expected CTR Pulse 1.1 was not found. No write performed.')
    try:
        ftp.cwd(DEST)
    except error_perm as error:
        if not str(error).startswith('550'): raise
        ftp.mkd(DEST)
        ftp.cwd(DEST)
    def present():
        try:
            ftp.voidcmd('TYPE I')
            length=ftp.size(FILE)
        except error_perm as error:
            if str(error).startswith('550'): return False
            raise
        if length!=len(blob) or download(ftp,FILE,len(blob))!=blob:
            raise ValueError('A different version already exists. It has been left in place.')
        return True
    if present(): return 'Already present and verified'
    stage='stage-'+token_hex(8)+'.tmp'
    ftp.storbinary('STOR '+stage,BytesIO(blob))
    if download(ftp,stage,len(blob))!=blob:
        raise ValueError('Verification failed before rename. The temporary file is '+stage)
    if present(): return 'Already present and verified'
    ftp.rename(stage,FILE)
    if not present(): raise ValueError('Final download check failed')
    return 'Uploaded and verified'

def main():
    args=argparse.ArgumentParser(description='Copy CTR Pulse 2 to the original test console running ftpd.')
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
