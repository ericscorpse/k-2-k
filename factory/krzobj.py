import struct,numpy as np,math
def obj(t,i,name,data):
    if t<64: tid=t<<10|i
    else: tid=t<<8|i
    nm=name.encode()[:16]+b'\0';nm+=b'\0'*(len(nm)%2);ofs=2+len(nm);d=struct.pack('>H',ofs)+nm+data
    d+=b'\0'*(len(d)%2);return struct.pack('>HH',tid,len(d)+4)+d
def sample(i,name,heads):
    n=len(heads);d=struct.pack('>HHHHHH',1,n-1,8,0,0,0)
    for k,(root,a,lp,end,per) in enumerate(heads):
        mp=int(round(root*100+1200*math.log2(48000*per/1e9)));eo=(n-k)*32-8
        d+=struct.pack('>BBBBHH',root,0,0,0,mp,0)+struct.pack('>IIII',a,a,lp,end)+struct.pack('>HHI',eo,eo-2,int(round(per)))
    return obj(38,i,name,d+bytes.fromhex('000f4240f1280000f1280000'))
def keymap(i,name,entries,sid):   # entries for keys 12..: (sample, sub) or None
    multi=any(e and e[0]!=sid for e in entries);es=3 if multi else 1
    d=struct.pack('>HHhhHH',sid,17 if multi else 1,0,100,127,es)+struct.pack('>8H',*range(16,0,-2))
    for e in entries:
        s,k=e or (0,0);d+=(struct.pack('>HB',s,k) if multi else bytes([k]))
    return obj(37,i,name,d)
