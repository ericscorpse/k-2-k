"""Original sample content for the empty 8 MB factory sample space: every wave and drum is computed here."""
import numpy as np, struct
SR=48000; rng=np.random.default_rng(1961)
def hz(k): return 440*2**((k-69)/12)
def norm(x,p=.82): x=x-x.mean() if len(x)<70000 else x; return x/max(1e-9,np.abs(x).max())*p
ROOTS=list(range(18,121,6))
class Bank:
    def __init__(s): s.words=[];s.n=16;s.words.append(np.zeros(16,np.int16));s.samples=[];s.maps=[]
    def add(s,x):
        a=s.n;w=np.round(np.clip(x,-1,1)*32767).astype(np.int16);s.words.append(w);s.n+=len(w);return a
    def pcm(s):
        w=np.concatenate(s.words);assert len(w)<=4<<20,len(w);return np.concatenate([w,np.zeros((4<<20)-len(w),np.int16)])
def cyc(spec,n):
    k=np.arange(1,len(spec)+1);t=np.arange(n)/n;h=k<(n/2)*.94
    a=np.asarray(spec)[h];return norm(sum(abs(c)*np.sin(2*np.pi*kk*t+np.angle(c)) for kk,c in zip(k[h],a)))
H=np.arange(1,600)
odd=(H%2==1)
SPEC={
 'Raw Saw':1/H,'Raw Square':odd/H,'Pulse 25':np.sin(np.pi*H*.25)/H,'Pulse 8':np.sin(np.pi*H*.08)/H,
 'Triangle':odd*np.where(H%4==1,1,-1)/H**2.,'Pure Sine':(H==1)*1.,
 'Pipe Rust':sum((H==k)*v for k,v in((1,1),(2,.9),(3,.35),(4,.7),(6,.3),(8,.55),(10,.2),(12,.25),(16,.3))),
 'Hollow Tube':odd*np.exp(-H/7.),'Glass Teeth':sum((H==k)*v for k,v in((1,.8),(4,.5),(7,.45),(11,.4),(17,.3),(23,.25),(31,.18))),
 'Sheet Brass':np.exp(-((H-4)/6.)**2)+.35/H,'Sync Tear':np.abs(np.sinc((H-9.5)/5))/1+.4/H,
 'FM Grinder':np.abs(np.cos(H*1.9))*np.exp(-H/14.)+.2*(H<3),'Buzzsaw Teeth':(1/H**.45)*np.exp(-H/60.),
 'Bit Rot':(np.abs(np.sin(H*H*.37))/H**.55)*np.exp(-H/45.)}
def formant(f0,F,n):
    h=np.arange(1,int(n/2*.94)+1);f=h*f0;a=sum(g/(1+((f-c)/bw)**2) for c,bw,g in F)*1/h**.35;t=np.arange(n)/n
    return norm(sum(x*np.sin(2*np.pi*k*t+k*k*.6) for k,x in zip(h[:400],a[:400])))
VOX={'Throat Ah':((700,110,1),(1150,120,.6),(2600,200,.35),(3400,300,.15)),'Throat Oo':((320,70,1),(800,90,.35),(2300,200,.06)),
     'Throat Ee':((290,60,1),(2250,180,.5),(3000,220,.4))}
def loopnoise(n,shape):       # periodic noise with a given spectrum shape(f)
    f=np.fft.rfftfreq(n,1/32000.);p=rng.uniform(0,2*np.pi,len(f));return norm(np.fft.irfft(shape(f)*np.exp(1j*p),n))
def ens(spec,f0,fs,n,voices,cents):  # a loop of detuned copies: every partial falls on a bin of the loop
    X=np.zeros(n//2+1,complex)
    for v in range(voices):
        d=2**((cents*(v-(voices-1)/2)/max(1,(voices-1)/2))/1200)
        for k,a in enumerate(spec[:200],1):
            f=f0*k*d
            if f>fs*.46:break
            X[int(round(f*n/fs))]+=a*np.exp(1j*rng.uniform(0,2*np.pi))
    return norm(np.fft.irfft(X,n))
def partials(rat,amp,f0,fs,n):
    X=np.zeros(n//2+1,complex)
    for r,a in zip(rat,amp):
        f=f0*r
        if f<fs*.46:X[int(round(f*n/fs))]+=a*np.exp(1j*rng.uniform(0,2*np.pi))
    return norm(np.fft.irfft(X,n))
def ks(f0,fs,secs,bright,dist=0):
    n=int(fs*secs);L=int(fs/f0);b=rng.uniform(-1,1,L)
    for _ in range(int(3-2*bright)):b=.5*(b+np.roll(b,1))
    y=np.empty(n);b=list(b)
    for i in range(n):
        v=b[i%L];y[i]=v;b[i%L]=.4985*(v+b[(i+1)%L]) if dist==0 else .4995*(v+b[(i+1)%L])
    if dist:y=np.tanh(y/np.abs(y).max()*dist);y=np.convolve(y,np.ones(5)/5,'same')
    return norm(y*np.minimum(1,np.arange(n,0,-1)/(fs*.05))),fs/L
def env(n,d): return np.exp(-np.arange(n)/SR/d)
def T(s): return np.arange(int(SR*s))/SR
def sweep(f0,f1,d,s): t=T(s);return np.sin(2*np.pi*np.cumsum(f1+(f0-f1)*np.exp(-t/d))/SR)
def bp(x,lo,hi):
    X=np.fft.rfft(x);f=np.fft.rfftfreq(len(x),1/SR);return np.fft.irfft(X/(1+(lo/np.maximum(f,1))**4)/(1+(f/hi)**4),len(x))
def nz(s): return rng.normal(0,1,int(SR*s))
def met(rat,f,s,d): t=T(s);return sum(np.sin(2*np.pi*f*r*t+i)*np.exp(-t/(d/(1+.25*i))) for i,r in enumerate(rat))
IN=(1,1.47,2.09,2.56,3.39,4.08,5.2,6.7)
def drums():
    c=lambda x,g:np.tanh(x*g);D={}
    D['Kick Piston']=c(sweep(420,46,.018,.5)*env(24000,.14)+.25*bp(nz(.5),1500,6000)*env(24000,.006),3)
    D['Kick Bunker']=c(sweep(230,38,.035,.8)*env(38400,.26),2.2)
    D['Kick Rivet']=c(sweep(1800,58,.007,.35)*env(16800,.09)+.5*bp(nz(.35),2500,9000)*env(16800,.004),5)
    D['Kick Slab']=c(sweep(160,50,.03,.6)*env(28800,.17)+.3*bp(nz(.6),60,400)*env(28800,.12),4)
    D['Snare Plate']=c(.7*sweep(320,185,.02,.4)*env(19200,.07)+bp(nz(.4),900,9500)*env(19200,.1),2.5)
    D['Snare Riot']=c(bp(nz(.6),500,7000)*(env(28800,.05)+.35*env(28800,.2))+.6*sweep(260,150,.02,.6)*env(28800,.09),4)
    D['Snare Staple']=c(bp(nz(.25),2200,12000)*env(12000,.035)+.5*sweep(700,310,.008,.25)*env(12000,.03),3)
    D['Snare Vault']=c(bp(nz(1.1),350,6000)*(env(52800,.04)+.3*env(52800,.38)),3)
    x=nz(.4);cl=np.zeros(len(x))
    for o in(0,480,1010,1500):cl[o:]+=env(len(x)-o,.007 if o<1500 else .09)
    D['Clap Gang']=c(bp(x,900,5500)*cl,2.5)
    D['Hat Shiv']=bp(nz(.12),7000,16000)*env(5760,.02);D['Hat Wire']=bp(nz(.7),6500,15000)*env(33600,.18)
    D['Hat Steam']=bp(nz(.5),4500,12000)*env(24000,.12)*(1+.6*np.sin(2*np.pi*43*T(.5)))
    D['Clang Pipe']=c(met(IN,410,1.2,.35),.9);D['Clang Girder']=c(met(IN,173,1.8,.6)+.4*bp(nz(1.8),800,5000)*env(86400,.02),1.1)
    D['Clang Anvil']=c(met((1,1.51,2.33,2.97,4.4,5.9),930,1.3,.4),1.2)
    D['Clang Chain']=c(sum(np.roll(met(IN,1300+170*i,.7,.05),900*i+i*i*130)*(.9**i) for i in range(6)),1.1)
    D['Tom Barrel']=c(sweep(210,88,.05,.7)*env(33600,.2),2.2);D['Tom Drum Oil']=c(sweep(150,62,.06,.9)*env(43200,.26)+.3*met(IN,130,.9,.2),2)
    D['Zap Relay']=c(sweep(6000,120,.03,.3)*env(14400,.08),2);D['Zap Arc']=c(bp(nz(.4),1000,14000)*(rng.uniform(0,1,19200)>.93).repeat(1)*env(19200,.15)*4,2)
    D['Steam Vent']=bp(nz(1.4),1800,9000)*np.minimum(1,T(1.4)/.05)*env(67200,.4)
    D['Crash Scrap']=c(bp(nz(2.2),2500,14000)*env(105600,.55)+.35*met(IN,620,2.2,.5),1.4)
    D['Ride Sawblade']=c(.6*met((1,1.34,1.79,2.41,3.17,4.03),1710,1.5,.55)+.25*bp(nz(1.5),6000,15000)*env(72000,.3),1)
    D['Slam Door']=c(bp(nz(1.3),40,900)*env(62400,.12)*2+met(IN,97,1.3,.4),1.6)
    return {k:norm(v)*np.minimum(1,np.arange(len(v),0,-1)/200) for k,v in D.items()}
def build():
    B=Bank();mid=0
    def multi(name,mk,roots):
        heads=[]
        for r in roots:
            x,fs,loop=mk(r);
            x=np.concatenate([x,x[loop:loop+4] if len(x)-loop>4 else x[:4]]) if loop>=0 else np.concatenate([x,np.zeros(16)])
            L=len(x)-4 if loop>=0 else len(x)
            a=B.add(x);lp=a+loop if loop>=0 else a+L-9
            heads.append((r,a,lp,a+L-1,1e9/fs))
        B.samples.append((len(B.samples)+1,name,heads));B.maps.append((len(B.maps)+1,name,len(B.samples),roots));return len(B.maps)
    def one(f): # single-cycle maker
        def mk(r):
            n=max(10,int(47000/hz(r+3)));n+=n%2
            x=f(hz(r),n);reps=max(1,-(-64//n));return np.tile(x,reps),hz(r)*n,0
        return mk
    ids={}
    for k,sp in SPEC.items():ids[k]=multi(k,one(lambda f,n,sp=sp:cyc(sp,n)),ROOTS)
    for k,F in VOX.items():ids[k]=multi(k,one(lambda f,n,F=F:formant(f,F,n)),ROOTS)
    R12=list(range(24,110,12))
    def big(fn,n=32768):return lambda r:(fn(hz(r),32000.,n),32000.,0)
    ids['Swarm Saw']=multi('Swarm Saw',big(lambda f,fs,n:ens(1/H,f,fs,n,7,19)),R12)
    ids['Swarm Square']=multi('Swarm Square',big(lambda f,fs,n:ens(odd/H,f,fs,n,5,14)),R12)
    ids['Choir Ash']=multi('Choir Ash',big(lambda f,fs,n:ens(np.array([sum(g/(1+((h*f-c)/b)**2) for c,b,g in VOX['Throat Ah']) for h in range(1,200)]),f,fs,n,6,16)),R12)
    ids['Bowed Steel']=multi('Bowed Steel',big(lambda f,fs,n:ens((1/H**.8)*(1+.8*np.cos(H*1.3)),f,fs,n,4,9)),R12)
    ids['Clang Tone']=multi('Clang Tone',big(lambda f,fs,n:partials(IN,1/np.arange(1,9)**.7,f,fs,n)),R12)
    ids['Bell Ore']=multi('Bell Ore',big(lambda f,fs,n:partials((.5,1,1.19,1.5,2,2.74,3.76,5.4),(.5,1,.7,.35,.6,.4,.3,.2),f,fs,n)),R12)
    noi={'White Static':lambda f:np.ones(len(f)),'Furnace':lambda f:1/(1+(f/220)**2)**.8,'Wind Shaft':lambda f:np.exp(-((np.log2(np.maximum(f,1)/900))/.5)**2),
         'Dead Air':lambda f:np.exp(-((f-5200)/2200)**2)+.1}
    for k,s in noi.items():
        x=loopnoise(65536,s);ids[k]=multi(k,lambda r,x=x:(x,32000.,0),[60])
    m=np.zeros(65536);
    for h in range(1,60):m+=np.sin(2*np.pi*np.arange(65536)*round(50*h*65536/32000)/65536+h*h)/h**(.7 if h%2 else 1.3)
    m=norm(np.tanh(norm(m)*2)+.12*loopnoise(65536,noi['Furnace'])*(1+np.sin(2*np.pi*np.arange(65536)*6/65536)));ids['Transformer Hum']=multi('Transformer Hum',lambda r:(m,32000.,0),[60])
    g=loopnoise(65536,lambda f:np.ones(len(f)))*(rng.uniform(0,1,65536)>.992);g=norm(np.convolve(g,np.exp(-np.arange(60)/9),'same'));ids['Geiger']=multi('Geiger',lambda r:(g,32000.,0),[60])
    def ksm(sec,br,d):
        def mk(r):
            y,f=ks(hz(r),30000.,sec,br,d);return y,30000.*hz(r)/f,-1
        return mk
    ids['Wire Pluck']=multi('Wire Pluck',ksm(2.2,1,0),list(range(28,101,8)));ids['Chug Amp']=multi('Chug Amp',ksm(2.0,.5,14),list(range(28,85,8)))
    D=drums();names=list(D);dsid=len(B.samples)+1;heads=[]
    for k in names:
        x=np.concatenate([D[k],np.zeros(16)]);a=B.add(x);heads.append((60,a,a+len(x)-9,a+len(x)-1,1e9/SR))
    B.samples.append((dsid,'Scrapyard Hits',heads));B.drum=(dsid,names);B.ids=ids
    return B
