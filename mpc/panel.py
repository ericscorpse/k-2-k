"""Draws the keys, lamps and lettering over the background plate, and writes the touch map the app is built with."""
import struct,sys
from PIL import Image,ImageDraw,ImageFont,ImageFilter
bg=Image.open(sys.argv[1]).convert('RGBA');assert bg.size==(1280,800);bg.putalpha(255);S=3
def font(sz,w=700,wd=85):
    f=ImageFont.truetype('/usr/share/fonts/truetype/google-fonts/ofl/roboto/Roboto[wdth,wght].ttf',sz*S)
    ax=[a['name'] if isinstance(a['name'],str) else a['name'].decode() for a in f.get_variation_axes()]
    f.set_variation_by_axes([w if 'eight' in a else wd for a in ax]);return f
WHITE=(226,230,234,255);GREEN=(104,170,130,255);LINE=(120,128,134,150);GL=(62,128,92,255)
K=[];add=lambda code,x,y,w,h,face='',sub='',above='',below='',green='',lamp=-1,glyph='',kind='KEY':K.append(dict(code=code,x=x,y=y,w=w,h=h,face=face,sub=sub,above=above,below=below,green=green,lamp=lamp,glyph=glyph,kind=kind))
add('ChanUp',62,54,88,66,glyph='u');add('ChanDown',62,176,88,66,glyph='d')
add('Sample',1130,54,88,66,above='SAMPLE',glyph='o',kind='SAMPLE')
add('Edit',62,284,88,56,above='EDIT');add('Exit',1130,284,88,56,above='EXIT')
for i in range(6):add('Soft%d'%(i+1),160+i*161,284,155,56)
for i,(c,n,g,l) in enumerate((('Program','PROGRAM','Mute 1',0),('Setup','SETUP','Mute 2',1),('QuickAccess','Q ACCESS','',2),('Effects','EFFECTS','FX Bypass',7),
        ('Midi','MIDI','Previous Pg','4'),('Master','MASTER','Mark',3),('Song','SONG','Jump',6),('Disk','DISK','Compare',5))):
    add(c,76+i%4*122,390+i//4*164,108,70,below=n,green=g,lamp=int(l))
add('Up',672,370,78,66,glyph='u');add('Left',588,444,78,66,glyph='l');add('Right',756,444,78,66,glyph='r');add('Down',672,518,78,66,glyph='d')
add('Minus',588,622,118,68,glyph='-');add('Plus',716,622,118,68,glyph='+')
L=['ABC','DEF','GHI','JKL','MNO','PQR','STU','VWX','YZ']
for i in range(9):add('Digit%d'%(i+1),870+i%3*116,366+i//3*67,106,60,face=str(i+1),sub=L[i])
add('PlusMinus',870,567,106,60,face='+/-',sub='UPPER/lower');add('Digit0',986,567,106,60,face='0');add('Clear',1102,567,106,60,face='CLR',sub='Space')
add('Cancel',870,634,164,60,face='CANCEL');add('Enter',1044,634,164,60,face='ENTER')
lamps={k['lamp']:(k['x']+k['w']//2,k['y']-14) for k in K if k['lamp']>=0}
def draw(down=False,lit=False):
    o=Image.new('RGBA',(1280*S,800*S),(0,0,0,0));sh=Image.new('RGBA',o.size,(0,0,0,0));ds=ImageDraw.Draw(sh);d=ImageDraw.Draw(o)
    R=lambda x,y,w,h:(x*S,y*S,(x+w)*S-1,(y+h)*S-1)
    for k in K:ds.rounded_rectangle(R(k['x']-1,k['y']+1,k['w']+2,k['h']+4),8*S,fill=(0,0,0,200))
    sh=sh.filter(ImageFilter.GaussianBlur(3*S))
    for x in(569,852):d.line((x*S,372*S,x*S,692*S),fill=LINE,width=S)
    T=lambda x,y,s,f,c,a='mm':d.text((x*S,y*S),s,font=f,fill=c,anchor=a)
    T(106,138,'CHAN/BANK',font(15),WHITE);T(106,157,'Layer/Zone',font(14,500),GREEN)
    for k in K:
        x,y,w,h=k['x'],k['y'],k['w'],k['h'];t=2 if down else 0
        g=Image.new('RGBA',(w*S,h*S));gd=ImageDraw.Draw(g)
        a,b=((26,29,32),(38,42,46)) if down else ((62,67,71),(32,35,38))
        for j in range(h*S):
            q=j/(h*S);gd.line((0,j,w*S,j),fill=tuple(int(a[c]+(b[c]-a[c])*q) for c in range(3))+(255,))
        m=Image.new('L',g.size,0);ImageDraw.Draw(m).rounded_rectangle((0,0,w*S-1,h*S-1),7*S,fill=255);o.paste(g,(x*S,y*S),m)
        d.rounded_rectangle(R(x,y,w,h),7*S,outline=(8,9,10,255),width=2*S)
        if not down:d.line(((x+8)*S,(y+2.5)*S,(x+w-8)*S,(y+2.5)*S),fill=(120,127,132,200),width=S)
        cx,cy=x+w/2,y+h/2+t;col=(150,175,255,255) if down else WHITE
        if k['glyph'] in('u','d','l','r'):
            p={'u':((0,-9),(-13,8),(13,8)),'d':((0,9),(-13,-8),(13,-8)),'l':((-9,0),(8,-13),(8,13)),'r':((9,0),(-8,-13),(-8,13))}[k['glyph']]
            d.polygon([((cx+u)*S,(cy+v)*S) for u,v in p],fill=col)
        elif k['glyph']=='o':d.ellipse(((cx-10)*S,(cy-10)*S,(cx+10)*S,(cy+10)*S),fill=(255,90,80,255) if down else (214,48,40,255))
        elif k['glyph']:
            d.rectangle(((cx-11)*S,(cy-2)*S,(cx+11)*S,(cy+2)*S),fill=col)
            if k['glyph']=='+':d.rectangle(((cx-2)*S,(cy-11)*S,(cx+2)*S,(cy+11)*S),fill=col)
        elif k['face']:
            if k['sub']:T(cx,cy-9,k['face'],font(25),col);T(cx,cy+15,k['sub'],font(14,500),GREEN)
            else:T(cx,cy,k['face'],font(25 if len(k['face'])==1 else 20),col)
        if k['above']:T(cx,y-9,k['above'],font(15),WHITE)
        if k['below']:T(cx,y+h+16,k['below'],font(17),WHITE)
        if k['green']:T(cx,y+h+36,k['green'],font(15,500),GREEN)
    if lit:
        gl=Image.new('RGBA',o.size,(0,0,0,0));e=ImageDraw.Draw(gl)
        for x,y in lamps.values():e.ellipse(((x-10)*S,(y-10)*S,(x+10)*S,(y+10)*S),fill=(255,30,20,190))
        o=Image.alpha_composite(o,gl.filter(ImageFilter.GaussianBlur(4*S)));d=ImageDraw.Draw(o)
    for x,y in lamps.values():
        d.ellipse(((x-6)*S,(y-6)*S,(x+6)*S,(y+6)*S),fill=(255,70,55,255) if lit else (74,16,14,255),outline=(12,8,8,255),width=S)
        d.ellipse(((x-3)*S,(y-4)*S,(x)*S,(y-1)*S),fill=(255,210,200,255) if lit else (130,60,56,255))
    z=lambda i:i.resize((1280,800),Image.LANCZOS)
    return Image.alpha_composite(Image.alpha_composite(bg,z(sh)),z(o))
with open(sys.argv[2],'wb') as fh:
    for n,i in(('bg',draw()),('down',draw(down=True)),('lit',draw(lit=True))):fh.write(n.encode().ljust(32,b'\0')+struct.pack('<III',1280,800,1)+Image.merge('RGBA',(i.split()[2],i.split()[1],i.split()[0],i.split()[3])).tobytes())
with open(sys.argv[3],'w') as fh:
    fh.write('// written by panel.py: the keys on the background, and the lamps (bit of the panel lights, centre)\n')
    fh.write('static const Ctl CTLS[] = {\n'+''.join('    {%s, Button::%s, "%s", %d, %d, %d, %d},\n'%(k['kind'],'Master' if k['kind']=='SAMPLE' else k['code'],k['code'],k['x'],k['y'],k['w'],k['h']) for k in K)+'};\n')
    fh.write('static const int LAMPS[][3] = {'+', '.join('{%d, %d, %d}'%(b,x,y) for b,(x,y) in sorted(lamps.items()))+'};\n')
