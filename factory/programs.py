"""199 original programs for the K2000, written as the OS's own program segments."""
import struct,json,os
B=lambda *v:bytes(int(x)&255 for x in v)
CT={0:0,.1:8}
OFF,MW,DATA,PRESS,ON,ASR1,LFO1,LFO2,E2,E3=0,1,6,0x21,0x7f,0x6e,0x72,0x74,0x79,0x7a
def tm(s): # seconds -> envelope time code
    if s<=0:return 0
    if s<=2:return max(1,round(3+s*50))
    if s<=5:return round(103+(s-2)*25)
    return min(228,round(178+(s-5)*10))
def rate(h): return max(1,min(250,round(26+h*10))) if h>=.5 else max(1,round(h*60-2))
def ct(c):   # filter depth in cents
    if c==0:return 0
    a=abs(c);n=a//100+28 if a>=200 else round(a/100*17+9);return int(n if c>0 else -n)
def f(fn,adj=0,kt=0,vt=0,src=0,dep=0,s2=0,mx=0,dc=MW,mn=0,pad=0,fine=0,tail=(0,3,0)): return B(fn,adj,fine,kt,vt,src,dep,dc,mn,mx,s2,pad,*tail)
def layer(key,alg,F,amp=(0,.01,1,0,.2),e2=None,e3=None,lo=0,hi=127,xp=0,coarse=0,fine=0,vib=0,vr=5.5,vsh=1,l2=.3,l2sh=1,pan=0,vt=20,lev=0,amod=None,ampfn=1,kt=0x2b,psrc=0,pdep=0,rel=None,nat=0,ptch=0x2b):
    # amp=(attack level start unused, attack s, sustain 0..1, decay s, release s)
    _,a,s,d,r=amp;sl=round(s*100)
    out=[(9,B(0,0,0,lo,hi,0,0x7f,0,4,0,0,0,0,0,0)),(0x10,B(0,0x7f,1,0x35,0x35,0,0x35)),(0x11,B(0,0x7f,2,0x35,0x35,0,0x35)),(0x18,B(1,0,0)),(0x19,B(2,0,0)),
     (0x14,B(0,0,rate(vr),0,0,vsh,0)),(0x15,B(0,0,rate(l2),0,0,l2sh,0)),(0x1a,B(3,0,0)),(0x1b,B(4,0,0)),
     (0x20,bytes.fromhex('000000000049000000480000004800')),
     (0x21,B(0,100,tm(a),sl if d else 100,tm(d),sl if d else 100,0,sl if d else 100,0,0,0,0,tm(r),0,0))]
    def ev(e):
        if not e:return B(0,100,0,0,0,0,0,0,0,0,0,0,0,0,0)
        A,D,S,R=e;q=round(S*100);return B(0,100,tm(A),q,tm(D),q,0,q,0,0,tm(R),0,0,0,0)
    out+=[(0x22,ev(e2)),(0x23,ev(e3))]
    cal=B(0x7f,xp,0,kt,0,0,0,0,0,0,0,0,key,0,0,0,0,coarse,fine,0,0,psrc,pdep,MW,vib and 3,vib and max(vib,20) or 0,LFO1 if vib or 1 else 0,0,0,alg,0)
    out.append((0x40,cal));F=list(F)
    A=amod or {};F.append(f(ampfn,lev,0,vt,A.get('src',0),A.get('dep',0),tail=(0,3,(pan&15)<<4|4)))
    for t,x in zip((0x50,0x51,0x52,0x53),F):out.append((t,x))
    return out
def program(layers,fx=1,wet=20,mono=0,porta=0):
    s=[(8,B(2,len(layers),mono,0x37,0x40 if not porta else porta,*([0]*10))),(0xf,B(0,fx,wet,0,0,0,0))]
    for l in layers:s+=l
    LEN={8:15,9:15,0xf:7,0x10:7,0x11:7,0x14:7,0x15:7,0x18:3,0x19:3,0x1a:3,0x1b:3,0x40:31};bad=[(hex(t),len(x)) for t,x in s if len(x)!=LEN.get(t,15)];assert not bad,bad
    d=b''.join(bytes([t])+x for t,x in s);return d+b'\0'
# ---- building blocks -------------------------------------------------------------------------------
def lp4(cut,res=0,env=0,vt=0,kt=25,sep=0,s=E2,mw=0,pad=0): return [f(0x32,cut,kt,ct(vt),s if env else 0,ct(env),s2=ON if mw else 0,mx=ct(mw),pad=pad),f(0,res),f(0,sep)]
def lp2d(cut,res,drive,env=0,vt=0,kt=25,pad=0): return [f(2,cut,kt,ct(vt),E2 if env else 0,ct(env),pad=pad),f(0,res),f(0x14,drive)]
def lp2x(cut,res,cut2,env=0,vt=0,kt=25,s=E2): return [f(2,cut,kt,0,s if env else 0,ct(env)),f(0,res),f(0x49,cut2,kt,ct(vt),s if env else 0,ct(env))]
def pwm(w,drive,cut,env=0,vt=0,mod=30): return [f(0x16,w,0,0,LFO2,mod),f(0x14,drive),f(0x25,cut,25,ct(vt),E2 if env else 0,ct(env))]
def saws(d1,d2,cut,env=0,vt=0,o1=0,o2=0): return [f(0x1a,o1,0x2b,fine=d1),f(0x1a,o2,0x2b,fine=d2),f(0x25,cut,25,ct(vt),E2 if env else 0,ct(env))]
def shp(hp,amt,cut,env=0,vt=0): return [f(0x10,hp,0),f(0x13,amt,0,0,E3,0),f(0x25,cut,25,ct(vt),E2 if env else 0,ct(env))]
def sync(slave,env,cut,fe=0,res_env=E3): return [f(0x21,0,0x2b),f(0x22,slave,0x2b,0,res_env,pt(env)),f(0x49,cut,25,0,E2 if fe else 0,ct(fe))]
def band(cut,wid,env=0,src=E2): return [f(3,cut,25,0,src if env else 0,ct(env)),f(0,wid),f(0x24,30,0)]
def pt(c): # pitch depth cents: known points
    P=((0,0),(16,16),(50,35),(100,43),(320,61),(800,73),(2400,91));a=abs(c)
    for (x0,y0),(x1,y1) in zip(P,P[1:]):
        if a<=x1:v=y0+(y1-y0)*(a-x0)/(x1-x0);return int(round(v if c>0 else -v))
    return 91 if c>0 else -91
def make(ids,drum):
    I=ids;P=[];add=lambda name,layers,fx=1,wet=20,**k:P.append((name[:16].strip(),layers,fx,wet,k))
    A=lambda a,d,s,r:(0,a,s,d,r)
    saw,sq,p25,p8,tri,sn=[I[k] for k in('Raw Saw','Raw Square','Pulse 25','Pulse 8','Triangle','Pure Sine')]
    L=layer
    # ---- 1-40 basses
    bn=['Corpse Bass','Rust Bucket','Slag Heap','Boiler Sub','Diesel Growl','Oil Drum Bass','Rebar','Concrete Boots','Coal Chute','Forklift',
        'Hydraulic','Black Lung','Pit Boss','Grease Trap','Sump Pump','Low Voltage','Ground Fault','Iron Maw','Tar Pit','Piledriver']
    w=[saw,sq,I['Buzzsaw Teeth'],tri,I['FM Grinder'],p25,I['Bit Rot'],sq,I['Sync Tear'],p8,saw,I['Pipe Rust'],sq,I['FM Grinder'],tri,sn,p25,I['Buzzsaw Teeth'],I['Hollow Tube'],saw]
    for i,n in enumerate(bn):
        cut=[-16,-22,-10,-28,-14,-20,-8,-24,-12,-18][i%10];e=[2800,3600,2200,900,3000,2400,4200,1500,3300,2700][i%10];d=[.35,.6,.25,1.2,.8,.18,.45,.9,.3,.5][i%10]
        k=dict(amp=A(0,1.6 if i%3 else 0,.6 if i%3 else 1,.12),e2=(0,d,[.1,.3,0][i%3],.1),xp=-12 if i%2==0 else 0)
        if i%4==0:ls=[L(w[i],1,lp4(cut,[8,14,5,11,17][i%5],e,900,mw=1500),**k)]
        elif i%4==1:ls=[L(w[i],4,lp2d(cut+6,[6,10,4,12,8][i%5],[18,26,34,22,30][i%5],e,600),lev=-10,**k)]
        elif i%4==2:ls=[L(w[i],9,saws(6,-7,cut+4,e,900,-12,0),lev=-6,**k)]
        else:ls=[L(w[i],5,lp2x(cut+10,8,cut+14,e,600),**k)]
        if i in(3,7,15,19):ls.append(L(sn,1,lp4(40),amp=A(0,0,1,.1),xp=-12,lev=-3))
        add(n,ls,[1,37,2,1][i%4],[4,10,8,0][i%4],mono=0)
    b2=['Sync Gutter','Nail Gun Bass','Torn Speaker','Acid Drain','Mud Flap','Bone Saw Bass','Fuse Box','Dead Battery','Low Rider Rot','Trench',
        'Sub Basement','Chain Hoist','Ripper Bass','Exhaust Note','Lead Pipe','Scab','Oxide','Pressure Bass','Swarm Low','Undertow']
    for i,n in enumerate(b2):
        k=dict(amp=A(0,0 if i%2 else 1.2,1 if i%2 else .5,.1),e2=(0,[.2,.4,.7,.3][i%4],[0,.2,.4][i%3],.1),e3=(0,[.5,.25,.9,.15][i%4],0,.1))
        if i in(0,5,12):ls=[L(sn,28,sync([0,7,12][i%3],[2400,1600,800][i%3],14,2400),xp=-12,lev=-4,**k)]
        elif i in(18,):ls=[L(I['Swarm Saw'],1,lp4(-6,6,2400,900),xp=-12,**k)]
        elif i in(10,19):ls=[L(sn,1,lp4(30),xp=-12,**k),L(tri,1,lp4(-10,4,1800),lev=-8,**k)]
        elif i%2:ls=[L([saw,sq,p25,I['Chug Amp']][i//2%4],9,shp(-30,[10,18,26,14][i//2%4],-2+i%7,2400,900),xp=-12 if i%3 else 0,lev=-6,**k)]
        else:ls=[L([p8,saw,sq][i//2%3],9,pwm(30+i,20+i,-10+i%9,3000,600),xp=-12,lev=-8,**k)]
        add(n,ls,[1,2,37][i%3],[6,12,4][i%3])
    # ---- 41-75 leads
    ld=['Arc Welder','Plasma Cutter','Siren 13','Razor Line','Hot Wire','Tin Snips','Dentist','Feedback Saint','Cathode Scream','Blowtorch','Grinder Lead','Voltage Whip',
        'Broken Neon','Shrapnel','Sheet Metal Solo','Chrome Teeth','Wasp Nest','Air Raid','Sync Banshee','Live Rail','Barbed Wire','Iron Lung','Needle Lead','Red Alarm','Radio Tower',
        'Steel Whistle','Overload','Glass Cutter','Panic Line','Strobe Lead','Soldering Iron','Hacksaw Hymn','Spark Gap','Klaxon','Bleeding Tube']
    lw=[saw,sq,sn,p25,I['Buzzsaw Teeth'],p8,I['Sync Tear'],I['Chug Amp'],I['FM Grinder'],saw,I['Bit Rot'],sq]
    for i,n in enumerate(ld):
        k=dict(amp=A([0,.03,.01][i%3],0,1,[.2,.35,.5][i%3]),e2=(0,[.6,1.1,.35][i%3],[.4,.2,.6][i%3],.3),e3=([0,.4][i%2],[.8,1.5,.5][i%3],[0,.3][i%2],.2),vib=[24,32,18][i%3],vr=[5.2,6.1,4.7][i%3],l2=[.4,1.1,.2][i%3])
        q=i%5
        if q==0:ls=[L(lw[i%12],4,lp2d(20,[8,12,5][i%3],[24,30,20][i%3],1800,600),lev=-10,**k)]
        elif q==1:ls=[L(sn,28,sync([7,12,19,5][i%4],[2400,1400,2000][i%3],30,1500),lev=-4,**k)]
        elif q==2:ls=[L(lw[i%12],9,saws(9,-10,16+i%9,2000,800,0,[7,12,0][i%3]),lev=-7,**k)]
        elif q==3:ls=[L(lw[i%12],9,pwm(28,24,18+i%8,1600,600,40),lev=-9,**k)]
        else:ls=[L(lw[i%12],1,lp4(12+i%10,[10,16][i%2],2600,900,mw=1800),pan=-3,**k),L(lw[(i+3)%12],1,lp4(10+i%10,8,2200),fine=9,pan=3,**k)]
        if n in('Siren 13','Air Raid','Klaxon','Red Alarm'):
            k.update(vib=0);ls=[L([sn,I['Hollow Tube'],sq,p25][('Siren 13','Air Raid','Klaxon','Red Alarm').index(n)],1,lp4(24,8),psrc=[LFO2,E2,LFO2,LFO2][('Siren 13','Air Raid','Klaxon','Red Alarm').index(n)],pdep=[pt(2400),pt(2400),pt(800),pt(320)][('Siren 13','Air Raid','Klaxon','Red Alarm').index(n)],
              **{**k,'l2':[.35,.2,2.2,4][('Siren 13','Air Raid','Klaxon','Red Alarm').index(n)],'l2sh':[1,1,3,3][('Siren 13','Air Raid','Klaxon','Red Alarm').index(n)],'e2':(2.5,3,.2,1.5)})]
        add(n,ls,[14,12,37,20][i%4],[18,26,22,30][i%4])
    # ---- 76-110 pads and drones
    pd=['Dead Cathedral','Ash Choir','Reactor Four','Cold Furnace','Fog Machine','Grave Swell','Pripyat Dawn','Slow Corrosion','Mourning Shift','Black Snow','Cooling Tower','Empty Hangar','Grey Matter','Nerve Gas',
        'Sleeping Turbine','Tunnel Choir','Mercury Pool','Bone Orchard','Night Freight','Static Prayer','Hollow Saints','Asbestos Sky','Wire Strings','Low Mass','Decay Field','Last Factory','Morgue Light','Drowned Organ',
        'Half Life','Iron Curtain','Sulphur Rain','Abandoned Ward','Geiger Garden','Smoke Stack','Exhumed']
    pw=['Swarm Saw','Choir Ash','Bowed Steel','Swarm Square','Throat Oo','Bell Ore','Hollow Tube','Throat Ah']
    tx=['Wind Shaft','Transformer Hum','Furnace','Dead Air','Geiger']
    for i,n in enumerate(pd):
        a=[1.2,.6,2.2,.9,1.6][i%5];r=[1.8,2.4,3.5,1.4,2.8][i%5]
        k=dict(amp=A(a,0,1,r),e2=([2,3.5,1.5][i%3],3,.4,2),l2=[.12,.25,.4][i%3],vib=0,vt=10)
        ls=[L(I[pw[i%8]],1,lp4([4,10,-2,14][i%4],[4,8,2][i%3],[2000,1400,2600][i%3]),pan=-4,**k),
            L(I[pw[(i*3+2)%8]],2 if i%4==0 else 1,([f(3,8+i%12,25,0,LFO2,ct(1800)),f(0,20),f(0x28,0,0,0,LFO2,60)] if i%4==0 else lp4([8,2,16][i%3],6,1200,s=LFO2)),fine=[7,-8][i%2],xp=[0,-12,12,0][i%4],pan=4,lev=-4,**k)]
        if i%3!=1 or 'Geiger' in n:ls.append(L(I[tx[4 if 'Geiger' in n else i%4]],1,lp4([10,20,0][i%3],3,1000,s=LFO2),kt=0,lev=-14 if 'Geiger' not in n else -8,**k))
        add(n,ls,[4,8,5,10,3][i%5],[45,60,38,52,66][i%5])
    # ---- 111-135 keys, plucks and organs
    ky=['Scrap Piano','Tin Clav','Wire Harp','Rusted Rhodes','Prison Organ','Funeral Home','Broken Musicbox','Dulcimer Rot','Pawn Shop Keys','Gutter Clav','Electric Chair Ep','Barrel Organ','Zither Wire','Cracked Vibes','Pipe Organ Fire',
        'Coin Op','Toy From Hell','Muted Chain','Chapel Basement','Reed Rust','Plucked Nerve','Glass Harmonics','Saloon Ghost','Short Circuit Ep','Tine And Bone']
    kw=['Wire Pluck','Pulse 8','Wire Pluck','Glass Teeth','Pipe Rust','Pipe Rust','Bell Ore','Wire Pluck','FM Grinder','Pulse 25']
    for i,n in enumerate(ky):
        org=any(x in n for x in('Organ','Funeral','Chapel','Reed'))
        k=dict(amp=A(.01,0,1,.15) if org else A(0,[2.2,1.4,3][i%3],0,.3),e2=(0,[.7,.4,1.1][i%3],0,.2),vib=16,vr=5.8,vt=8 if org else 28)
        ls=[L(I['Pipe Rust' if org else kw[i%10]],1,lp4([18,24,12][i%3] if not org else 34,[2,7,4][i%3],[2600,1800,3400][i%3] if not org else 0,1500 if not org else 0),**k)]
        if org:ls.append(L(I[['Hollow Tube','Throat Oo','Pulse 25'][i%3]],1,lp4(24,2),xp=12,fine=5,lev=-8,**k))
        elif i%2:ls.append(L(I[['Pure Sine','Glass Teeth','Triangle'][i%3]],1,lp4(40),xp=[12,24,0][i%3],lev=-9,**{**k,'amp':A(0,.8,0,.3)}))
        add(n,ls,[2,13,6,37,1][i%5],[14,24,30,18][i%4])
    # ---- 136-160 bells, metal and hits
    be=['Clang Church','Anvil Choir','Foundry Bell','Manhole','Railroad Spike','Pipe Bomb','Gong Of Rust','Sawblade Chime','Tuning Forks','Hammer Forge','Boxcar','Scaffold','Hubcap','Steel Drum Oil','Ice Pick',
        'Tubular Hell','Wrecking Ball','Glass Factory','Iron Rain','Crowbar','Ship Hull','Ball Bearing','Meat Hook','Tin Roof','Death Knell']
    for i,n in enumerate(be):
        k=dict(amp=A(0,[3,1.2,4.5,.6,2][i%5],0,[1.5,.6,2.5][i%3]),e2=(0,[.4,.9,.2][i%3],0,.3),vt=26)
        s1=I[['Clang Tone','Bell Ore','Glass Teeth','Clang Tone'][i%4]]
        if i%3==2:ls=[L(s1,6,[f(2,24,25),f(0,3),f(0x47,[7,-5,13][i//3%3],0x2b,fine=30)],ampfn=0x30,lev=0,**k)]
        else:ls=[L(s1,1,lp4([20,30,14][i%3],[3,9][i%2],2200,1200),xp=[0,-12,12][i%3],**k)]
        if i%2==0:ls.append(L(I['White Static'],1,lp4(20,4,2400),kt=0,lev=-8,**{**k,'amp':A(0,.06,0,.05)}))
        add(n,ls,[6,8,5,3][i%4],[34,48,28,56][i%4])
    # ---- 161-180 machines and effects
    fxn=['Conveyor Belt','Steam Press','Engine Room','Short Wave','Meltdown','Data Rot','Power Down','Loading Dock','Sub Station','Alarm Fatigue','Broken Robot','Vent Shaft','Static Burst','Warp Core Leak','Assembly Line',
         'Hard Drive Death','Quarantine','Turbine Spin Up','Bad Signal','Evacuate']
    for i,n in enumerate(fxn):
        src=I[(tx+['Clang Tone','Bit Rot','FM Grinder','Sync Tear'])[i%9]];noise=i%9<5
        k=dict(amp=A([.05,.4,0][i%3],0,1,[.4,1.5,.8][i%3]),l2=[6,2.2,.3,9,1.3][i%5],l2sh=[3,1,5,3][i%4],e2=([.01,2.5][i%2],2,.3,1),vt=8)
        ls=[L(src,1,lp4([8,16,0,22][i%4],[14,18,9][i%3],[2800,3600,2000][i%3],s=[LFO2,E2][i%2]),kt=0x2b,psrc=0 if noise else [LFO2,E2][i%2],pdep=pt([800,2400,320][i%3]),**k)]
        ls.append(L(I[['Clang Tone','Transformer Hum','Buzzsaw Teeth','Furnace'][i%4]],9,shp(-20,[12,22,30][i%3],10+i%8,2400),lev=-12,**{**k,'l2':[.2,4,8][i%3]}))
        add(n,ls,[14,4,37,16,10][i%5],[30,44,24,50][i%4])
    # ---- 181-198 rhythm: kits and single-key machines
    kits=['Scrapyard Kit','Riot Kit','Bunker Kit','Forge Kit'];km={k:I[k] for k in kits}
    var=[('',{}),(' Room',dict(fx=8,wet=30)),(' Crushed',dict(dr=30)),(' Down',dict(xp=-7))]
    for kn in kits:
        for suf,v in var:
            nm=(kn.replace(' Kit','')+suf) if suf else kn
            F=lp2d(60,0,v['dr'],pad=0) if 'dr' in v else [f(0x3e),f(0),f(0x28)]
            add(nm,[L(km[kn],4 if 'dr' in v else 1,F,amp=A(0,0,1,1.5),vt=24,kt=0x2b,xp=v.get('xp',0),lev=-12 if 'dr' in v else 0)],v.get('fx',1),v.get('wet',6))
    add('Kick And Bass',[L(km['Bunker Kit'],1,[f(0x3e),f(0),f(0x28)],amp=A(0,0,1,1),hi=47),L(sq,4,lp2d(-6,9,28,3200),lo=48,xp=-24,lev=-10,amp=A(0,0,1,.1),e2=(0,.3,.1,.1))],1,8)
    add('Bass Vs Siren',[L(I['Buzzsaw Teeth'],4,lp2d(-8,10,30,3000),hi=59,lev=-10,amp=A(0,0,1,.1),e2=(0,.3,.1,.1)),L(sn,28,sync(12,2400,26,1200),lo=60,lev=-4,e2=(0,.8,.3,.2),e3=(0,1,.1,.2),vib=28)],14,18)
    add('Init Saw',[L(saw,1,[f(0x3e),f(0),f(0x28)],amp=A(0,0,1,.1))],1,0)   # no filter: the OS copies program 199 for every new sample's Preview
    return P
