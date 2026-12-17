"""Verify a compiled CTR Pulse 2.2 build, collect simulated evidence and screenshots."""
import os, re, sys, csv, hashlib, subprocess
from pathlib import Path
from collections import Counter

root=Path(__file__).resolve().parents[1]
evidence=root/'evidence'
evidence.mkdir(exist_ok=True)
def run(log,*args):
    p=subprocess.run([sys.executable,'-B',*args],cwd=root,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    text=p.stdout.decode('utf-8','replace').replace('\r','')
    print(text[-1150:],flush=True)
    if p.returncode: raise SystemExit(p.returncode)
    (evidence/log).write_bytes(text.encode('utf-8'))

def main():
    if not __debug__: raise SystemExit('Use Python without -O.')
    native=(root/'native/CTRPulse22.3dsx').read_bytes()
    assert native==(root/'sd/3ds/CTRPulse22/CTRPulse22.3dsx').read_bytes()
    assert native[:4]==b'3DSX'
    meta=int.from_bytes(native[32:36],'little')
    assert native[meta:meta+4]==b'SMDH'
    assert 'CTR Pulse 2.2'.encode('utf-16-le') in native[meta:meta+14016]
    digest=hashlib.sha256(native).hexdigest()
    print('3DSX',len(native),digest,flush=True)
    run('tests.txt','-m','unittest','discover','-s','tests','-v')
    run('catalog-test.txt','tests/catalog.py')
    rows=list(csv.DictReader((evidence/'catalog.csv').open(encoding='utf-8')))
    assert len(rows)==1991
    library=[r for r in rows if r['source'].endswith('.ir')]
    assert len(library)==1974
    assert len({r['type'] for r in rows if r['type']!='raw'})==14
    assert all(r['tx_rc']=='ok' and r['ideal_rx']=='1' for r in rows)
    assert sum(r['sir']=='1' for r in library)==1957
    sys.path.insert(0,str(root/'tests'))
    from device import Device,X,L,A,Y,R,DOWN,SELECT
    from PIL import Image
    d=Device()
    d.draw('remote');d.press(X,SELECT);d.draw('tv-pad');d.press(Y)
    d.press(L);d.draw('library')
    d.open(3);d.press(A);d.draw('universal')
    d.open(0);d.press(X);d.draw('learn')
    d.capture_key([1600],37900);d.draw('isolated')
    d.press(L);d.draw('direct')
    seq=d.wave()
    d.capture_key(seq);d.draw('match');d.capture_key(seq);d.draw('confirm')
    d.user_label='Sofa volume';d.press(X);d.press(A);d.draw('saved')
    d.press(R);d.press(Y);d.press(A);d.press(Y);d.draw('bench')
    d.open(0);d.call('app_select',11);d.draw('power')
    for name in ('remote','tv-pad','library','universal','learn','direct','isolated','match','confirm','saved','bench','power'):
        path=root/'test-output'/(name+'.png')
        assert Image.open(path).size==(400,490)
        (evidence/path.name).write_bytes(path.read_bytes())
    assert (root/'native/CTRPulse22.3dsx').read_bytes()==native
    print('Per-library results',Counter((r['source'],r['sir']) for r in library))
    print('All checks passed. These are simulated screens and signals.')

if __name__=='__main__': main()
