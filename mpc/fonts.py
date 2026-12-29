import struct,sys
from PIL import Image,ImageDraw,ImageFont
with open(sys.argv[1],'wb') as fh:
    for name,size,W,H in(('font_big',20,12,24),('font_small',13,8,16)):
        f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf',size);s=Image.new('L',(W,H*95),0);d=ImageDraw.Draw(s)
        for i in range(95):d.text((0,i*H+1),chr(32+i),font=f,fill=255)
        w=Image.new('L',s.size,255);fh.write(name.encode().ljust(32,b'\0')+struct.pack('<III',W,H,95)+Image.merge('RGBA',(w,w,w,s)).tobytes())
