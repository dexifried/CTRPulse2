"""Read local IRX2 evidence. Standard library only, no device access."""
import argparse
from collections import Counter
from pathlib import Path
import struct

def read_trace(path):
    size=path.stat().st_size
    if size<24 or size>24+8*24576: raise ValueError('length outside IRX2 bounds')
    data=path.read_bytes()
    magic,clock,n,worst,hz,uart=struct.unpack_from('<6I',data)
    if magic!=0x32585249 or clock!=268111856 or n>24576 or size!=len(data) or size!=24+n*8:
        raise ValueError('invalid IRX2 header or length')
    t=struct.unpack_from(f'<{n}I',data,24)
    widths=struct.unpack_from(f'<{n}I',data,24+n*4)
    if n and (t[0] or t[-1]>clock*6 or any(b<=a for a,b in zip(t,t[1:]))):
        raise ValueError('edge times are not monotonic or exceed 6 seconds')
    return clock,t,widths,worst,hz,uart

def inspect(path,precise=False):
    clock,t,widths,worst,hz,uart=read_trace(path)
    us=lambda ticks:ticks*1000000/clock
    gaps=[b-a for a,b in zip(t,t[1:])]
    hist=Counter(round(us(x)) for x in gaps if 15<=round(us(x))<=33)
    durations=[]
    measured=0
    if hist:
        mode=hist.most_common(1)[0][0]
        near=[x for x in gaps if abs(us(x)-mode)<=mode/5]
        step=round(sum(near)/len(near))
        measured=round(clock/step)
        if len(near)*10>=len(t)*6 and 31500<=measured<=60700:
            split=step+round(clock*40/1000000) if precise else step*7//2+1
            start=0
            for j in range(1,len(t)+1):
                if j<len(t) and gaps[j-1]<split:continue
                end=t[j-1]+step
                durations.append((round(us(end-t[start])),j-start))
                if j<len(t):durations.append((round(us(t[j]-end)),0))
                start=j
    info=dict(clock=clock,edges=len(t),low_widths=sum(x>0 for x in widths),
              worst_us=round(us(worst),2),uart=uart,reported_hz=hz,estimate_hz=measured,
              bursts=sum(k>=3 for _,k in durations),strays=sum(0<k<3 for _,k in durations))
    return info,durations

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths',type=Path,nargs='+',help='IRX2 file or a copied CTRPulse21 folder')
    parser.add_argument('--raw',action='store_true',help='split at a 40 us gap')
    parser.add_argument('--envelope',action='store_true',help='print each estimated interval in microseconds')
    args=parser.parse_args()
    failed=False
    for item in args.paths:
        files=([item] if not item.is_dir() else
            sorted(item.glob('rx-??.bin')) or [item/'last_rx.bin'])
        for path in files:
            try: info,seq=inspect(path,args.raw)
            except (OSError,ValueError,struct.error) as ex:
                print(f'{path}  {ex}');failed=True;continue
            print(path.name,' '.join(f'{k}={v}' for k,v in info.items()))
            if info['bursts']==1:
                print('  Only one usable burst. No complete button envelope demonstrated.')
            elif not seq:
                print('  Insufficient evidence of a carrier. Check the input mode in events.csv.')
            if args.envelope and seq:
                print('  mark, gap, ... in us  '+' '.join(str(d) for d,_ in seq))
    if failed: raise SystemExit(1)
if __name__=='__main__':main()
