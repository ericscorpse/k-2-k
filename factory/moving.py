"""The moving programs of the K_2_K bank: everything here is rhythmic, random or slowly rotting.
The rhythm comes from the app's tempo source on Ctl A-H (mpc/tempo.h); the sampling, holding, gating and slewing are the K2000's own FUNs."""
import programs as G,json,os
B=G.B;_pd=json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'pitchdepth.json')))
Q4,Q8,Q16,TRI,BAR,DOT,BST,FIL=0x10,0x11,0x12,0x13,0x50,0x51,0x52,0x53       # quarter, eighth, sixteenth, triplet, bar ramp, dotted eighth, bursts, fill
RV,DRIFT,GR,GR2=0x6c,0x6d,0x3e,0x3f                                       # random per voice, slow random, random shared by all voices
F1,F2,F3,F4,A1,A2,L1,L2,E2,E3,ON,MW=0x70,0x71,0x76,0x77,0x6e,0x6f,0x72,0x74,0x79,0x7a,0x7f,1
STEP={3:0x14,4:0x16,5:0x18,6:0x1a,7:0x1c,8:0x1e,10:0x22,12:0x26}
def k(x):   # a constant as a source
    a=abs(x);T=[i/100 for i in range(11)]+[i/100 for i in range(12,91,2)]+[i/100 for i in range(91,100)];i=min(range(len(T)),key=lambda j:abs(T[j]-a));return 0xc0+i if x>=0 else 0xc0-i
def pit(c):
    a=min(_pd,key=lambda q:abs(_pd[q]-abs(c)));return int(a) if c>=0 else -int(a)
SH=lambda gate,src:(0x3d,gate,src); SHN=lambda gate,src:(0x3e,gate,src); TRK=lambda gate,src:(0x3f,gate,src)
SLEW=lambda r,src:(0x16,k(r),src); MUL=lambda a,b:(9,a,b); AND=lambda a,b:(0x29,a,b); OR=lambda a,b:(0x2a,a,b); GT=lambda a,b:(0x2b,a,b); INV=lambda a:(2,ON,a)
RAMP=lambda a,b=0:(0x2f,a,b); SIN=lambda a,b:(0x1f,a,b); DIO=lambda a,b:(0x40,a,b); MAX=lambda a,b:(0x13,a,b); MIN=lambda a,b:(0x12,a,b)
c=G.ct
def P(fn,adj=0,s=None,m=None,kt=0,vt=0,pad=0,tail=(0,3,0)):   # s: source, depth.  m: source, depth at rest, depth with the mod wheel up
    s=s or(0,0);m=m or(0,0,0);return B(fn,adj,0,kt,vt,s[0],s[1],MW,m[1],m[2],m[0],pad,*tail)
class LL(list):lev=0   # a layer that remembers how loud it is meant to be, against the others
def V(w,alg,F,amp=None,env=(0,.01,1,0,.25),e2=None,e3=None,xp=0,co=0,fine=0,ps=None,pm=None,lfo1=(4,1),lfo2=(.2,1),asr1=None,asr2=None,fun=(),lo=0,hi=127,kt=0x2b,lev=0,vt=14,pan=0,pans=None,ampfn=1,dly=0):
    """F: three blocks. amp: (source, dB it opens by) or None. pans: the two wires of a panner or split amp."""
    amp=amp or(0,0);tail=(0,3,((pans[1] if pans else pan)&15)<<4)
    F=list(F)+[0]*(3-len(F));F=[x or P(0) for x in F]
    if pans:F[2]=F[2][:12]+B(0,3,(pans[0]&15)<<4)
    l=G.layer(w,alg,F,amp=env,e2=e2,e3=e3,xp=xp,coarse=co,fine=fine,lo=lo,hi=hi,kt=kt)
    a=amp[2] if len(amp)>2 else None
    seg={0x53:P(ampfn,lev-amp[1],(amp[0],amp[1]),a,vt=vt,tail=tail)}
    r=lambda h:G_rate(h)
    seg[0x14]=B(0,0,r(lfo1[0]),r(lfo1[0]),lfo1[2] if len(lfo1)>2 else 0,lfo1[1],0);seg[0x15]=B(0,0,r(lfo2[0]),r(lfo2[0]),lfo2[2] if len(lfo2)>2 else 0,lfo2[1],0)
    for t,x in((0x10,asr1),(0x11,asr2)):
        if x:seg[t]=B(0,x[0],x[3] if len(x)>3 else 0,0,G.tm(x[1]),0,G.tm(x[2]))
    for i,x in enumerate(fun):
        if x:seg[0x18+i]=B(*x)
    out=LL();out.lev=lev
    for t,x in l:
        if t==0x40:
            p=ps or(0,0);q=pm or(0,0,0);y=bytearray(x);y[21],y[22],y[23],y[24],y[25],y[26]=[v&255 for v in(p[0],p[1],MW,q[1],q[2],q[0])];x=bytes(y)
        out.append((t,seg.get(t,x)))
    return out
def G_rate(h):  # Hz to code, from the OS's own table
    if h<=.2:return round(h*100)
    if h<=1:return round(20+(h-.2)*20)
    if h<=10:return round(36+(h-1)*10)
    return min(186,round(126+(h-10)*5))
W=(-7,7)
# ---- engines: each a different algorithm and a different idea --------------------------------------
def seq(gate,n,dep):   # a stepped wave sampled on the beat: random notes, but always from the same few
    return dict(lfo2=({3:7.3,4:6.1,5:5.3,6:8.9,7:9.7,8:7.9,10:6.7,12:9.1}[n],STEP[n])),SH(gate,L2),(F3,pit(dep))
LONG=(BST,FIL)   # these two gates last a while: the envelope holds as long as they do
def chop(gate,rel,db=60): return dict(asr1=(gate,.004,rel,int(gate in LONG)),amp=(A1,db))
def shpan(w,cut,dep,g=Q16,pg=Q8,res=16,rel=.12,filt=2,sq=None,src=RV,open_=False,**kw):
    """2-pole into the panner: cutoff and place in the field are sampled on separate beats"""
    d={} if open_ else chop(g,rel);f=[SH(g,src),SH(pg,GR if src==RV else RV)]
    if sq:e,fn,ps=seq(*sq);d.update(e);f.append(fn);d['ps']=ps
    return V(w,2,[P(filt,cut,(F1,c(dep)),(F1,0,c(1500)),kt=20),P(0,res if filt==2 else 24),P(0x28,0,(F2,45))],pans=W,fun=f,**{**d,**kw})
def burst(w,drv=30,fn=0x14,g=BST,cut=60,rel=.03,lev=-8,sq=None,**kw):
    """silent until the burst: then driven by a random amount, somewhere random"""
    dep={0x14:34,0x13:60,0x1f:50}[fn];d=dict(asr1=(g,.002,rel,int(g in LONG)),amp=(A1,78));f=[SH(g,RV),SH(g,GR)]
    if sq:e,fx,ps=seq(*sq);d.update(e);f.append(fx);d['ps']=ps
    return V(w,13,[P(fn,drv,(F2,dep//2),(F2,0,dep)),P(0x0f,cut,(F2,c(1200)),kt=10),P(0x28,0,(F1,50))],pans=W,fun=f,lev=lev,**{**d,**kw})
def poly(w,cut,g1=DOT,g2=Q8,wid=24,dep=2400,rel=.08,db=60,src=RV,sq=None,filt=3,**kw):
    """two beats, one thrown left and the other right; where they meet it hits in the middle"""
    f=[SH(g1,src),MAX(A1,A2)];d=dict(asr1=(g1,.004,rel),asr2=(g2,.004,rel),amp=(F2,db))
    if sq:e,fx,ps=seq(*sq);d.update(e);f.append(fx);d['ps']=ps
    return V(w,2,[P(filt,cut,(F1,c(dep)),(F1,0,c(1200)),kt=20),P(0,wid),P(0x28,0,(A2,50),(A1,-50,-50))],pans=W,fun=f,**{**d,**kw})
def wrapseq(w,amt=20,wr=20,cut=30,g=Q8,rise=1800,rel=.2,**kw):
    """the wave folds back on itself: how far is drawn again on every beat, the filter climbs through the bar, the folds scatter"""
    return V(w,13,[P(0x1f,wr-16,(F1,20+amt),(DRIFT,30,60)),P(0x0f,cut,(BAR,c(rise)),(F2,c(900),c(2400)),kt=20),P(0x28,0,(F2,30))],pans=W,fun=[SH(g,RV),SH(Q16,GR)],**{**chop(g,rel,46),**kw})
def sync(slave=7,dep=1900,cut=20,g=Q8,w=1,rel=.16,sq=None,**kw):
    """hard sync, no sample at all: the slave jumps on the beat"""
    d=chop(g,rel);f=[SH(g,RV),SH(DOT,GR)]
    if sq:e,fx,ps=seq(*sq);d.update(e);f.append(fx);p=ps
    else:p=None
    return V(w,28,[P(0x21,0,p,kt=0x2b),P(0x22,slave,(F1,pit(dep)),(p[0],p[1],p[1]) if p else (L1,0,pit(1200)),kt=0x2b),P(0x49,cut,(F2,c(2000)),kt=20)],fun=f,**{**d,**kw})
def am(w,co=7,dep=1900,drv=0,cut=50,g=Q16,rel=.1,**kw):
    """the sample ring-modulated by an oscillator that is re-tuned on every beat"""
    return V(w,17,[P(0x0f,cut,(L2,c(1400)),kt=20),P(0x48,co,(F1,pit(dep)),(F1,0,pit(2400)),kt=0x2b),P(0x3c,drv,(F2,30))],fun=[SH(g,RV),SH(Q4,GR)],**{**chop(g,rel),**kw})
def shposc(w,co=12,dep=1200,amt=8,g=Q8,g2=DOT,rel=.15,**kw):
    """sine times a wave-shaping oscillator"""
    return V(w,18,[P(0x17,-12,(DRIFT,pit(60)),kt=0x2b),P(0x42,co,(F1,pit(dep)),kt=0x2b),P(0x26,amt-16,(F2,14),(F2,0,20))],fun=[SH(g,RV),SH(g2,GR)],pan=kw.pop('pan',0),**{**chop(g,rel),**kw})
def shape(w,cut=30,co=0,dep=700,amt=6,g=DOT,rel=.22,**kw):
    return V(w,19,[P(0x45,cut,(F2,c(2200)),kt=20),P(0x44,co,(F1,pit(dep)),kt=0x2b),P(0x0f,amt-20,(BAR,18),(F1,0,20))],fun=[SH(g,RV),SH(Q8,GR)],**{**chop(g,rel),**kw})
def xf(w,co=-12,g=DOT,first=0x17,rate=.3,sp=1.,**kw):
    """the sample and an oscillator trade places on one beat while the whole thing wanders left and right"""
    f1=P(0x17,co,(F1,pit(500)),kt=0x2b) if first==0x17 else P(0x1f,24,(F1,40))
    return V(w,24,[f1,P(0x2b,0,(F2,50)),P(0x28,0,(L2,48),(F1,0,50))],pans=W,fun=[SH(Q4,RV),(2,g,Q16)],lfo2=(rate,1),**kw)
def ring(w,a=7,b=13,dep=900,g=Q4,rel=.5,**kw):
    return V(w,23,[P(0x17,a,(F1,pit(dep)),kt=0x2b),P(0x29,4,(A2,18)),P(0x17,b,(F2,pit(dep)),kt=0x2b)],ampfn=0x31,fun=[SH(g,RV),SH(DOT,GR)],asr2=(Q8,.004,.1),**{**chop(g,rel,30),**kw})
def saws(w,cut=6,n=5,dep=600,g=Q16,rel=.12,d1=6,o2=-12,fe=2600,**kw):
    """a random sequence that only knows a few notes, through two more saws and a filter"""
    e,fx,ps=seq(g,n,dep);x=lambda o,d:(lambda y:y[:2]+B(d)+y[3:])(P(0x1a,o,ps,kt=0x2b))
    return V(w,9,[x(0,d1),x(o2,-d1),P(0x25,cut,(A1,c(fe)),(F1,0,c(2400)),kt=20)],ps=ps,fun=[SH(DOT,GR),None,fx],**{**chop(g,rel,50),**e,**kw})
def pwmd(w,wid=20,drv=26,cut=4,g=Q8,rel=.14,fe=2400,gd=BST,**kw):
    """pulse width and distortion jump; the drive kicks hard on the bursts"""
    return V(w,9,[P(0x16,wid,(F1,30)),P(0x14,drv,(gd,24),(F1,0,20)),P(0x25,cut,(A1,c(fe)),(F2,c(900),c(2400)),kt=20)],fun=[SH(g,RV),SH(DOT,GR)],**{**chop(g,rel,46),**kw})
def shp2(w,ev=6,od=8,cut=40,g=Q8,rel=.2,**kw):
    """even and odd harmonics rot separately, behind a notch that never sits still"""
    return V(w,5,[P(0x40,ev-26,(F1,16)),P(0,od-26,(F2,16)),P(0x24,cut,(L2,c(3000)),(F1,0,c(2400)))],fun=[SH(g,RV),SH(DOT,GR)],**{**chop(g,rel,36),**kw})
def lpg(w,cut=20,res=10,g=DOT,rel=.35,gc=-30,fe=6000,sq=None,**kw):
    """a low-pass gate struck by the beat"""
    d=dict(asr1=(g,.002,rel),amp=(A1,50));f=[SH(g,RV),SH(Q4,GR)]
    if sq:e,fx,ps=seq(*sq);d.update(e);f.append(fx);d['ps']=ps
    return V(w,5,[P(2,cut,(F1,c(2400)),kt=20),P(0,res),P(0x39,gc,(A1,c(fe)),kt=25)],fun=f,**{**d,**kw})
def rot(w,cut=20,mode=0x37,d1=2400,d2=2000,sl=.05,g=Q4,wid=30,sep=10,**kw):
    """slow: sampled randoms smeared until they crawl"""
    return V(w,1,[P(mode,cut,(F2,c(d1)),(L1,c(300),c(1800)),kt=20),P(0,wid if mode!=0x32 else 14,(DRIFT,20)),P(0,sep,(L2,c(d2)))],fun=[SH(g,RV),SLEW(sl,F1)],**kw)
def crawl(w,cut=20,filt=2,d1=2200,sl=.06,g=Q4,res=12,pr=.1,**kw):
    """the same, with the place in the field crawling too"""
    return V(w,2,[P(filt,cut,(F2,c(d1)),(L1,0,c(1500)),kt=20),P(0,res if filt==2 else 26,(L2,16)),P(0x28,0,(F4,50))],pans=W,fun=[SH(g,RV),SLEW(sl,F1),SH(Q8,GR),SLEW(pr,F3)],**kw)
def dice(w,cut=30,filt=2,odds=.1,g=Q16,rel=.08,res=14,dep=2000,drv=None,sq=None,**kw):
    """on every beat the dice are rolled: some hits come, some don't, and each lands somewhere else"""
    d=dict(asr1=(F3,.002,rel),amp=(A1,72));f=[SH(g,GR),GT(k(odds),F1),AND(g,F2),SHN(g,RV)]
    if drv is None:F=[P(filt,cut,(F4,c(dep)),kt=20),P(0,res if filt==2 else 22),P(0x28,0,(F4,50))];a=2
    else:F=[P(0x14,drv,(F4,16)),P(0x0f,cut,(F4,c(dep)),kt=20),P(0x28,0,(F4,50))];a=13
    if sq:n,dp=sq;d.update(ps=(F4,pit(dp)))
    return V(w,a,F,pans=W,fun=f,**{**d,**kw})
def phase(w,cut=40,co=12,g=Q8,rel=.3,**kw):
    return V(w,6,[P(5,cut,(L2,c(3600)),kt=20),P(0,40,(DRIFT,30)),P(0x47,co,(F1,pit(700)),kt=0x2b)],ampfn=0x30,fun=[SH(g,RV)],**{**chop(g,rel,24),**kw})
def climb(w,cut=-10,rise=6000,res=20,filt=2,kill=True,**kw):
    """a bar-long climb that falls off the edge; the fill beat cuts it dead"""
    return V(w,2,[P(filt,cut,(BAR,c(rise)),(F1,c(600),c(3600)),kt=20),P(0,res if filt==2 else 20),P(0x28,0,(F2,45))],pans=W,fun=[SH(Q16,RV),SIN(BAR,L1),INV(FIL)],**{**(dict(amp=(F3,70)) if kill else {}),**kw})
def hold(w,cut=20,g=FIL,dive=-2400,**kw):
    """plays straight until the fill, then the pitch falls through the floor"""
    return V(w,2,[P(2,cut,(F1,c(1500)),kt=20),P(0,12),P(0x28,0,(F2,40))],pans=W,asr2=(g,.35,.02,1),ps=(A2,pit(dive)),fun=[SH(Q8,RV),SH(DOT,GR)],**kw)
