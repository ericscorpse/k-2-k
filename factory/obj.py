import struct,sys
from collections import OrderedDict
def parse(b,p=32):
    bs=struct.unpack('>i',b[p:p+4])[0];assert bs<0;end=p-bs;q=p+4;o=[]
    while q<end:
        t,sz=struct.unpack('>HH',b[q:q+4])
        if t==0 or sz==0:break
        ofs=struct.unpack('>H',b[q+4:q+6])[0];nm=b[q+6:q+4+ofs].split(b'\0')[0].decode('latin1')
        ty,i=(t>>10,t&1023) if t&0x8000 else (t>>8,t&255)
        o.append((ty,i,nm,q,sz));q+=sz
    return o,q,end
if __name__=='__main__':
    for n in ('su1','su6'):
        b=open(n+'.bin','rb').read();o,q,e=parse(b);print(n,'objs',len(o),'stop',hex(q),'end',hex(e),'hdr',b[4:8].hex(), 'tail',b[e-8:e+24].hex())
        print([hex(i) for i in range(0,len(b)-4) if b[i:i+4]==b'SROM'])
        d=OrderedDict()
        for x in o:d.setdefault(x[0],[]).append(x)
        for t,v in d.items():print(' type',t,len(v),'ids',v[0][1],'-',v[-1][1],[x[2] for x in v[:4]],'bytes',sum(x[4] for x in v))
