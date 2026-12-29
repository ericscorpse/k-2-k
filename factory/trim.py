import numpy as np,json,math,sys
import bank2
R=np.load(sys.argv[1]);p='trim.json';t=json.load(open(p))
for i in range(199):
    if i+1 in bank2.KEEP:continue
    d=min(20*math.log10(.2/max(1e-4,R[i,1])),20*math.log10(.9/max(1e-4,R[i,0]))) if R[i,1]>1e-4 else 0
    t[str(i+1)]=int(max(-40,min(30,t.get(str(i+1),0)+round(d))))
json.dump(t,open(p,'w'))
