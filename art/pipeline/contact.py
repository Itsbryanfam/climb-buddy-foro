import sys
from PIL import Image
R='/workspace/climb-buddy-art/v2'
P=['happy','happy_hop','okay','okay_alt','sad','sad_alt','send_climb','send_cheer']
Z=int(sys.argv[1]) if len(sys.argv)>1 else 5
sheet=Image.new('RGB',(8*72*Z,4*72*Z),(70,90,110))
for r,ch in enumerate(['gecko','goat','boulder','monkey']):
    for c,p in enumerate(P):
        im=Image.open(f'{R}/sprites/{ch}_{p}.png').resize((72*Z,72*Z),Image.NEAREST)
        sheet.paste(im,(c*72*Z,r*72*Z),im)
sheet.save(f'{R}/work/contact.png')
