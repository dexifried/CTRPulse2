"""Offline replay of private IRX2 files through the 2.1 ARM learner and SIR encoder.

Print summary statistics only. This never opens a device or network connection.
"""
import argparse
import csv
from pathlib import Path
import sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tests'))
from arm_lab import Lab
from catalog import CAP,SIG
from inspect_rx import read_trace

def replay(folder):
    s=Lab()
    records={}
    events=folder/'events.csv'
    if events.is_file():
        with events.open(newline='',encoding='utf8') as f:
            for i,row in enumerate(csv.DictReader(f)):
                if row.get('mode')=='RX' and row.get('slot','') in list('01234567'):
                    records[int(row['slot'])]=(i,row)
    paths=sorted(folder.glob('rx-??.bin'))
    if not paths:paths=[folder/'last_rx.bin']
    ordered=[]
    for p in paths:
        slot=int(p.stem[-2:]) if p.name!='last_rx.bin' else -1
        order,row=records.get(slot,(len(records)+slot,{}))
        ordered.append((order,p,slot,row))
    accepted=[]
    for _,p,slot,row in sorted(ordered):
        _,t,widths,worst,hz,uart=read_trace(p)
        n=len(t)
        if not n:continue
        if row:
            if [n,hz,uart]!=[int(row[k]) for k in ('rx_edges','rx_hz','uart_bytes')]:
                raise ValueError(f'{p.name} does not match its latest log row')
        s.write(CAP,'5I',n,worst,uart,hz,0)
        s.write(CAP+20,f'{n}I',*t)
        s.write(CAP+20+24576*4,f'{n}I',*widths)
        mode=row.get('input','Auto')
        err=s.call('capture_decode',CAP,SIG,int(mode in ('Raw','Direct Raw')))
        summary={'file':p.name,'input':mode,'edges':n,'hz':hz}
        if err:
            yield {**summary,'result':s.text(err)}
            continue
        a=0x620000+len(accepted)*0x2000
        if a>=0x630000:raise ValueError('more than eight trace slots')
        s.cpu.mem_write(a,bytes(s.cpu.mem_read(SIG,4180)))
        raw=s.read(a+48,'B')[0]
        outcome='raw' if raw else 'decoded'
        if row and row.get('detail') not in ('raw','decoded'):
            yield {**summary,'result':'driver declined','reason':row.get('detail','')}
            continue
        if row and outcome!=row['detail']:raise AssertionError(f'{p.name} classification mismatch')
        s.show(s.call('codec_render',a,s.addr['wave'],0,0))
        seq=s.durations()
        matches=[]
        for name,previous,durations in accepted:
            if s.call('captured_match',a,previous):
                delta=max(abs(x-y) for x,y in zip(seq,durations))
                matches.append((name,delta))
        accepted.append((p.name,a,seq))
        packet_size=0
        if s.call('wave_packet',s.addr['uart'],s.addr['wave'],0):
            packet_size=s.read(s.addr['uart']+4,'H')[0]
        yield {**summary,'result':outcome,'intervals':len(seq),'duration_us':sum(seq),
               'sir_bytes':packet_size,'matches_and_max_us_difference':matches}

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path,help='Folder with private copies of events.csv and rx-XX.bin files')
    args=parser.parse_args()
    for outcome in replay(args.folder):
        print('  '.join(f'{k}={v}' for k,v in outcome.items()))
