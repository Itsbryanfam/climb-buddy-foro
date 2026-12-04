import sys
from PIL import Image, ImageSequence
g=sys.argv[1]; idx=[int(i) for i in sys.argv[2].split(',')]; box=[int(v) for v in sys.argv[3].split(',')]; out=sys.argv[4]; Z=int(sys.argv[5]) if len(sys.argv)>5 else 4
im=Image.open(f'/workspace/climb-buddy-art/v7/gifs/{g}.gif'); fr=[f.convert('RGB') for f in ImageSequence.Iterator(im)]
x0,y0,x1,y1=[v*2 for v in box]   # box in device px (320x240); gif is 2x
w,h=(x1-x0)*Z//2,(y1-y0)*Z//2
cols=min(len(idx),4); rows=(len(idx)+cols-1)//cols
S=Image.new('RGB',(cols*w,rows*h))
for k,i in enumerate(idx):
    S.paste(fr[min(i,len(fr)-1)].crop((x0,y0,x1,y1)).resize((w,h),Image.NEAREST),((k%cols)*w,(k//cols)*h))
S.save(out); print(len(fr),S.size)
