import sys
from PIL import Image, ImageSequence
g=sys.argv[1]; idx=[int(i) for i in sys.argv[2].split(',')]; out=sys.argv[3]
im=Image.open(f'/workspace/climb-buddy-art/v7/gifs/{g}.gif'); fr=[f.convert('RGB') for f in ImageSequence.Iterator(im)]
print(len(fr))
cols=3; rows=(len(idx)+cols-1)//cols
S=Image.new('RGB',(cols*640,rows*480))
for k,i in enumerate(idx): S.paste(fr[min(i,len(fr)-1)],((k%cols)*640,(k//cols)*480))
S.save(out)
