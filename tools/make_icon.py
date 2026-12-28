# The home screen icon: your own picture (sce_sys/icon.png or icon.jpg) if there is one, else a plain one. Usage: make_icon.py <folder> <out>
import os,sys; from PIL import Image,ImageDraw,ImageFont,ImageOps
own=[os.path.join(sys.argv[1],n) for n in ('icon.png','icon.jpg') if os.path.exists(os.path.join(sys.argv[1],n))]
if own: im=ImageOps.fit(Image.open(own[0]).convert('RGB'),(512,512),Image.LANCZOS)
else:
    im=Image.new('RGB',(512,512),(22,25,33)); d=ImageDraw.Draw(im); d.rectangle((0,170,512,342),fill=(196,62,52))
    d.text((256,256),'P8',font=ImageFont.truetype('/usr/share/fonts/truetype/open-sans/OpenSans-ExtraBold.ttf',150),fill=(245,245,245),anchor='mm')
im.save(sys.argv[2])
