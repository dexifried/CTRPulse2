"""Run the native parser, codec and TX-RC scheduler on every embedded entry."""
from arm_lab import Lab, ROOT, CLOCK
from collections import Counter
import csv
import re
from pathlib import Path
import hashlib

SCRATCH = 0x500000
DECODE = SCRATCH + 0x10000
BUFFER = SCRATCH + 0x11000
ROW = SCRATCH + 0x14000
SIG = SCRATCH + 0x18000
TMP = SCRATCH + 0x22000
CAP = SCRATCH + 0x50000

def messages(path):
    data=path.read_text(encoding='utf-8-sig')
    for r in re.split(r'(?m)^name:\s*',data)[1:]:
        lines=r.splitlines()
        d=dict(name=lines[0].strip())
        for line in lines[1:]:
            if not line.startswith('#') and ':' in line:
                k,v=line.split(':',1)
                d[k.strip()]=v.strip()
        yield d

def nec42():
    data=(ROOT/'tests/test_nec42ext.irtest').read_text()
    for g in data.split('name: ')[1:]:
        if g.startswith('encoder_decoder_input'):
            pairs=re.findall(r'protocol: NEC42ext\s+address: ([A-Fa-f0-9 ]+)\s+command: ([A-Fa-f0-9 ]+)\s+repeat: (true|false)',g)
            assert len(pairs)==int(re.search(r'count: (\d+)',g)[1])
            for i,(addr,cmd,rep) in enumerate(pairs):
                if rep=='false':
                    yield dict(name='t'+str(i),protocol='NEC42ext',address=addr.strip(),command=cmd.strip(),type='parsed')

def ident(s,w):
    if not s.call("codec_identify",w,DECODE): return None
    p,a,c=s.read(DECODE,'B3xII')
    return s.text(s.call('infrared_get_protocol_name',p)),a,c

def roundtrip(s,sequence):
    assert s.call('wave_plan',s.addr['plan'],s.addr['wave'])
    n,period,width=s.read('plan','3I')
    assert width==period//6 and n<=24576
    ticks=s.read(s.addr['plan']+12,f'{n}I')
    assert all(a<b for a,b in zip(ticks,ticks[1:]))
    us=lambda d:round(d*1e6/CLOCK)
    prev=base=ticks[0]
    env=[]
    for t in ticks[1:]:
        if t-prev>period*2:
            env+=[us(prev+period-base),us(t-prev-period)]
            base=t
        prev=t
    env.append(us(prev+period-base))
    assert len(env)==len(sequence),(len(env),len(sequence))
    delta=max(abs(x-y) for x,y in zip(env,sequence))
    assert delta<=17,delta
    s.write(BUFFER,f'{3+len(env)}I',s.read('wave')[0],sum(env),len(env),*env)
    return delta

def check(s,doc,index,ref):
    key=s.addr['current']
    israw=ref['type']=='raw'
    result=s.call('ir_get',doc,index,key)
    if result:
        assert israw,(ref['name'],s.text(result))
        return s.text(result),0,0,0,0
    assert s.text(key)==ref['name']
    assert bool(s.read(key+48,'B')[0])==israw
    addr=cmd=None
    if not israw:
        addr,cmd=(int.from_bytes(bytes.fromhex(ref[k]),'little') for k in ('address','command'))
        assert s.read(key+56,'2I')==(addr,cmd)
    s.show(s.call('codec_render',key,s.addr['wave'],0,0))
    seq=s.durations()
    if israw:
        actual=list(map(int,ref['data'].split()))
        if not len(actual)%2: actual.pop()
        assert seq==actual and s.read('wave')[0]==int(ref['frequency'])
    delta=roundtrip(s,seq)
    if not israw:
        decoded=ident(s,BUFFER)
        assert decoded==(ref['protocol'],addr,cmd),(ref,decoded)
    # Check canonical Flipper export and re-import through the linked parser.
    size=s.call('ir_format',key,ROW,8900)
    assert 0<size<8900
    blob=b'Filetype: IR signals file\nVersion: 1\n'+bytes(s.cpu.mem_read(ROW,size))
    s.cpu.mem_write(TMP,blob)
    s.show(s.call('ir_index',CAP,TMP,len(blob)))
    s.show(s.call('ir_get',CAP,0,SIG))
    assert s.cpu.mem_read(SIG,4180)==s.cpu.mem_read(key,4180)
    # Check capture classification against an ideal stream of actual planned edges.
    n=s.read('plan')[0]
    s.write(CAP,'5I',n,0,0,0,0)
    s.cpu.mem_write(CAP+20,bytes(s.cpu.mem_read(s.addr['plan']+12,n*4)))
    error=s.call('capture_decode',CAP,SIG,int(israw))
    rx=not error and s.call('captured_match',SIG,key)
    sir=s.call('wave_packet',s.addr['uart'],s.addr['wave'],0)
    return 'ok',int(sir),int(rx),delta,len(seq)

def main():
    s=Lab()
    assets=ROOT/'native/vendor/assets'
    stats=Counter()
    outpath=ROOT/'evidence/catalog.csv'
    with outpath.open('w',newline='',encoding='utf-8') as output:
        w=csv.writer(output,lineterminator='\n')
        w.writerow(['source','entry','button','type','tx_rc','sir','ideal_rx','max_delta_us','intervals'])
        for bank,fn in enumerate(['tv.ir','audio.ir','projector.ir','ac.ir','test_nec42ext.irtest'],3):
            if bank<7:
                s.show(s.call('app_bank',bank))
                doc=s.addr['remote']
                refs=list(messages(assets/fn))
            else:
                refs=list(nec42())
                txt="Filetype: IR signals file\nVersion: 1\n"+''.join('#\n'+''.join(f'{k}: {v}\n' for k,v in r.items()) for r in refs)
                blob=txt.encode()
                s.cpu.mem_write(SCRATCH,blob)
                doc=s.addr['remote']
                s.show(s.call('ir_index',doc,SCRATCH,len(blob)))
            assert len(refs)==s.read(doc+8)[0]
            for i,r in enumerate(refs):
                result=check(s,doc,i,r)
                kind=r.get('protocol','raw')
                assert result[0]=="ok" and result[2]==1,(fn,i,r['name'],result)
                stats[fn,'raw' if kind=='raw' else 'parsed',result[0]]+=1
                w.writerow([fn,i+1,r['name'],kind,*result])
            output.flush()
            print(fn,len(refs),{key[1:]:n for key,n in stats.items() if key[0]==fn},flush=True)
    assert sum(stats.values())==1991
    print("Native input, TX plan, export and re-import complete.")
    print('Build SHA-256',hashlib.sha256((ROOT/'native/CTRPulse22.3dsx').read_bytes()).hexdigest())

if __name__=='__main__': main()
