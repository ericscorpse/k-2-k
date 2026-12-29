import sys,struct,json,os,numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import waves,krzobj as K,programs as G
def build(su6,trim=None,out='/tmp/fac'):
    from obj import parse
    b=waves.build();src=open(su6,'rb').read() if su6 else b'';o=parse(src)[0] if src else []
    keep=[src[p:p+s] for t,i,n,p,s in o if t not in(36,37,38,39)]
    objs=[]
    for i,n,h in b.samples:objs.append(K.sample(i,n,h))
    ids=dict(b.ids)
    for i,n,sid,roots in b.maps:
        ent=[]
        for e in range(128):
            note=e+12;k=min(range(len(roots)),key=lambda j:(abs(roots[j]-note) if note<=roots[j]+3 else 999+abs(roots[j]-note),j));ent.append((sid,k+1))
        objs.append(K.keymap(i,n,ent,sid))
    dsid,names=b.drum;nx=lambda s:names.index(s)+1
    base=len(b.maps)
    kits={'Scrapyard Kit':['Kick Piston','Kick Slab','Snare Plate','Clap Gang','Snare Staple','Tom Barrel','Hat Shiv','Tom Drum Oil','Hat Steam','Clang Chain','Hat Wire','Clang Pipe','Zap Relay','Crash Scrap','Clang Anvil','Ride Sawblade'],
          'Riot Kit':['Kick Rivet','Kick Piston','Snare Riot','Clap Gang','Snare Vault','Tom Drum Oil','Hat Shiv','Slam Door','Hat Steam','Zap Arc','Hat Wire','Clang Girder','Steam Vent','Crash Scrap','Clang Pipe','Ride Sawblade'],
          'Bunker Kit':['Kick Bunker','Kick Slab','Snare Vault','Clap Gang','Snare Plate','Slam Door','Hat Shiv','Tom Barrel','Hat Wire','Tom Drum Oil','Hat Steam','Clang Girder','Zap Relay','Crash Scrap','Steam Vent','Ride Sawblade'],
          'Forge Kit':['Kick Slab','Kick Rivet','Clang Anvil','Snare Staple','Snare Riot','Clang Pipe','Hat Shiv','Clang Girder','Clang Chain','Slam Door','Hat Wire','Tom Drum Oil','Zap Arc','Crash Scrap','Steam Vent','Clang Anvil']}
    # each hit is its own one-zone sample object so any key can play it at its own pitch
    hits=b.samples[dsid-1][2];per=0
    objs=[x for x in objs if x!=K.sample(dsid,'Scrapyard Hits',b.samples[dsid-1][2])]
    # one sample object per key position: root = the key, so a kit always plays at natural pitch
    sid=dsid
    for ki,(kn,seq) in enumerate(kits.items()):
        heads=[(36+j,)+tuple(hits[names.index(h)][1:]) for j,h in enumerate(seq)]
        full=[]
        for oc in range(3):full+=[(r+16*oc,)+h[1:] for r,*_ in [(x[0],) for x in heads] for h in [heads[r-36]]]
        objs.append(K.sample(sid+ki,kn,full));mp=base+1+ki;ids[kn]=mp
        objs.append(K.keymap(mp,kn,[(sid+ki,(e+12-36)%16+1+16*max(0,min(2,(e+12-36)//16))) for e in range(128)],sid+ki))
    import bank2;P=bank2.make(ids,G.make(ids,None));print('programs',len(P),'keymaps',mp,'longest name',max(len(p[0]) for p in P));assert len(P)==199 and len({p[0] for p in P})==199
    trim=trim or {}
    for i,(n,l,fx,wet,k) in enumerate(P,1):
        t=trim.get(str(i),0)
        if t:
            l=[[(tg,(x[:1]+bytes([max(-96,min(48,(x[1]^128)-128+t))&255])+x[2:]) if tg==0x53 else x) for tg,x in y] for y in l]
        objs.append(K.obj(36,i,n,G.program(l,fx,wet,**k)))
    open(out+'_sounds','wb').write(b''.join(objs));b.pcm().astype('>i2').tofile(out+'_pcm')          # ours alone: this is what ships
    if src:                                                                                            # a whole setup ROM, as the app puts it together; for testing at the desk
        body=b''.join(objs+keep);blk=struct.pack('>i',-(len(body)+4))+body
        x=bytearray(src[:32]+blk);x[4:8]=struct.pack('>I',len(x)+4);print('setup bytes',len(x));assert len(x)<len(src);x+=bytes(len(src)-len(x))
        open(out+'_hi','wb').write(x[0::2]);open(out+'_lo','wb').write(x[1::2])
    return P
if __name__=='__main__':   # build.py OUT [setup ROM, interleaved]
    t=json.load(open('trim.json')) if os.path.exists('trim.json') else None;P=build(sys.argv[2] if len(sys.argv)>2 else None,t,sys.argv[1]);json.dump([p[0] for p in P],open('names.json','w'))
