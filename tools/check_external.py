"""Optional read-only compatibility check with an existing Flipper-IRDB checkout."""
from pathlib import Path
import argparse
import sys
import csv
from collections import Counter

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tests'))
from arm_lab import Lab

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('tv_folder',type=Path,help='The TVs directory of the IRDB tree')
    parser.add_argument('csv',type=Path,help='Path for per-entry outcomes')
    args=parser.parse_args()
    files=sorted(args.tv_folder.rglob('*.ir'))
    if not files: raise SystemExit('No .ir files found.')
    counts=Counter()
    s=Lab()
    with args.csv.open('w',encoding='utf-8',newline='') as f:
        w=csv.writer(f)
        w.writerow(['file','entry','status'])
        for p in files:
            if not p.is_file(): continue
            name=p.relative_to(args.tv_folder).as_posix()
            data=p.read_bytes()
            if len(data)>1048576:
                counts['oversize file']+=1
                w.writerow([name,0,'oversize file'])
                continue
            addr=0x500000
            doc=s.addr['remote']
            signal=s.addr['current']
            s.cpu.mem_write(addr,data)
            err=s.call('ir_index',doc,addr,len(data))
            if err:
                w.writerow([name,0,s.text(err)])
                counts['file error']+=1
                continue
            for i in range(s.read(doc+8)[0]):
                err=s.call('ir_get',doc,i,signal)
                if not err:
                    err=s.call('codec_render',signal,s.addr['wave'],0,0)
                if not err and not s.call('wave_plan',s.addr['plan'],s.addr['wave']):
                    result='planning failed'
                else:
                    result=s.text(err) if err else 'ok'
                w.writerow([name,i+1,result])
                counts[result]+=1
    print(len(files),'files',dict(counts))

if __name__=='__main__': main()
