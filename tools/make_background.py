# The setup's background: your own picture (sce_sys/background.png or .jpg) if there is one, else a plain one. Usage: make_background.py <folder> <out>
import os,sys; from PIL import Image,ImageDraw,ImageFont,ImageOps
own=[p for p in (os.path.join(sys.argv[1],'background'+e) for e in ('.png','.jpg')) if os.path.exists(p)]
if own: im=ImageOps.fit(Image.open(own[0]).convert('RGB'),(1920,1080),Image.LANCZOS)
else:
    im=Image.new('RGB',(1920,1080)); d=ImageDraw.Draw(im)
    for y in range(1080): d.line((0,y,1920,y),fill=(18+y//60,24+y//45,40+y//24))
    d.rectangle((0,696,1920,1008),fill=(142,44,54)); d.rectangle((0,1028,1920,1042),fill=(142,44,54))
    d.text((500,852),'PROJECT 8',font=ImageFont.truetype('/usr/share/fonts/truetype/open-sans/OpenSans-ExtraBold.ttf',120),fill=(240,240,240),anchor='mm')
open(sys.argv[2],'wb').write(im.tobytes())
