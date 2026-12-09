import sys
from PIL import Image; import colorsys
for f in sys.argv[1:]:
    raw=open(f,'rb').read(); im=Image.frombytes('P',(800,480),raw); pal=[0,0,0]
    for i in range(1,256):
        r,g,b=colorsys.hsv_to_rgb((i*0.618)%1,0.7,1); pal+=[int(r*255),int(g*255),int(b*255)]
    im.putpalette(pal); im.convert('RGB').save(f.replace('.bin','.png'))
