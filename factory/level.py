"""Measure every layer of the moving programs alone and write levels.json. WORK: a scratch folder with play (play.cpp) in it, ROMS: a folder of ROMs, SETUP: an interleaved setup ROM."""
import os,sys,json,subprocess,glob,numpy as np
here=os.path.dirname(os.path.abspath(__file__));F=here+'/levels.json'
roms=sorted(glob.glob(os.environ['ROMS']+'/*'));W=os.environ['WORK']
import moving,bank2
class I(dict):
    def __missing__(s,k):return 1
N=bank2.new(I());cor=json.load(open(F)) if os.path.exists(F) else {str(i):[0]*len(v[1]) for i,v in N.items()}
os.rename('trim.json','trim.keep') if os.path.exists('trim.json') else None
try:
    ps=[]
    for L in range(3):subprocess.run([sys.executable,'build.py',W+'/solo%d'%L,os.environ['SETUP']],env={**os.environ,'SOLO':str(L)},check=True,stdout=subprocess.DEVNULL)
finally:os.rename('trim.keep','trim.json')
for L in range(3):
    ps=[subprocess.Popen([W+'/play',W+'/solo%d'%L,W+'/s%d_%d.f32'%(L,h)]+roms,stdout=subprocess.DEVNULL,env={**os.environ,'A':str(1+100*h),'N':str(100+99*h if h else 100),'LEN':'4','BPM':'120','NOTES':'0.01 48 110 3.9;0.01 36 110 3.9'}) for h in(0,1)];[p.wait() for p in ps]
    x=np.concatenate([np.fromfile(W+'/s%d_%d.f32'%(L,h),'<f4') for h in(0,1)]).reshape(199,-1,2)
    for i,v in N.items():
        if L>=len(v[1]):continue
        y=x[i-1];b=y[:len(y)//1440*1440].reshape(-1,1440,2);q=np.sqrt((b**2).mean((1,2)));m=max(np.percentile(q,97),q.max()*.7)
        want=.2*10**(v[1][L].lev/20);d=20*np.log10(want/max(m,1e-5));c=cor[str(i)];
        if m<1e-4:print('silent',i,v[0],L)
        if 'v' in sys.argv and abs(d)>6:print(i,v[0],L,'%+.1f'%d)
        c[L]=int(max(-40,min(60,c[L]+round(d))))
json.dump(cor,open(F,'w'))
