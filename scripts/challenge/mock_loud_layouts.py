import sys, math
from PIL import Image, ImageDraw, ImageFont, ImageOps
P='/home/user/samsreader/scripts/challenge/preview/'
F='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'; FB='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
def f(sz,b=False): return ImageFont.truetype(FB if b else F, sz)
W,H=480,800; GREY=165
def cat(n,s=160): return Image.open(P+f'cat_{n}.png').convert('L').resize((s,s))
def book(w,h,title):
    im=Image.new('L',(w,h),255); d=ImageDraw.Draw(im)
    for y in range(h):
        for x in range(w):
            if (x+y)%3==0: im.putpixel((x,y),60)
    d.rectangle((0,0,w-1,h-1),outline=0,width=2); d.rectangle((5,h//3,w-6,h//3+24),fill=255)
    d.text((8,h//3+5),title,font=f(11,True),fill=0); return im
def c(d,y,t,fn,x0=0,w=W): tw=d.textlength(t,font=fn); d.text((x0+(w-tw)/2,y),t,font=fn,fill=0)
WEEK=[('M',2),('T',3),('W',1),('T',2),('F',0),('S',2),('S','today')]
def week(d,y,x0=40,w=W-80,cell=None):
    n=7; cw=w/n
    for i,(l,s) in enumerate(WEEK):
        x=x0+i*cw; c(d,y,l,f(13,True),x,cw); bx=(x+cw/2-16,y+20,x+cw/2+16,y+52)
        if s=='today': d.rectangle(bx,outline=0,width=3); continue
        d.rectangle(bx,fill={0:255,1:GREY,2:0,3:0}[s],outline=0,width=1)
        if s==3: d.ellipse((bx[0]+13,bx[1]+13,bx[0]+19,bx[1]+19),fill=255)
def ring(d,cx,cy,r,wd,frac):
    d.ellipse((cx-r,cy-r,cx+r,cy+r),outline=0,width=2)
    d.ellipse((cx-r+wd,cy-r+wd,cx+r-wd,cy+r-wd),outline=0,width=2)
    if frac>0: d.arc((cx-r+1,cy-r+1,cx+r-1,cy+r-1),-90,-90+360*frac,fill=0,width=wd)
def L1(cat_name,today,msg,sub,inv=False):
    im=Image.new('L',(W,H),255); d=ImageDraw.Draw(im)
    c(d,22,'Wed 19 Aug',f(15))
    ring(d,W//2,230,150,26,today/20); im.paste(cat(cat_name,170),(W//2-85,140))
    c(d,400,f'{today} / 20',f(46,True)); c(d,456,'pages today',f(15))
    c(d,500,msg,f(21,True)); c(d,532,sub,f(15))
    week(d,590)
    im.paste(book(56,84,'Dune'),(24,H-110)); d.text((96,H-96),'Dune',font=f(15,True),fill=0)
    d.text((96,H-72),'Chapter 7 · 64%',font=f(13),fill=0)
    d.text((W-150,H-96),'Streak 23',font=f(15,True),fill=0); d.text((W-150,H-72),'Balance +12',font=f(13),fill=0)
    return ImageOps.invert(im) if inv else im
def L2(cat_name,today,msg,sub):
    im=Image.new('L',(W,H),255); d=ImageDraw.Draw(im)
    im.paste(cat(cat_name,160),(20,40)); d.text((200,52),'Wed 19 Aug',font=f(15),fill=0)
    d.text((200,80),f'{20-today}',font=f(72,True),fill=0); d.text((200,166),'pages to go',font=f(18),fill=0)
    # horizontal 20-page bar as 20 blocks
    x0=30; bw=(W-60)/20
    for i in range(20):
        d.rectangle((x0+i*bw+2,240,x0+(i+1)*bw-2,276),fill=0 if i<today else 255,outline=0)
    c(d,290,f'{today} of 20 read today',f(15))
    c(d,340,msg,f(21,True)); c(d,372,sub,f(15))
    week(d,430)
    d.line((30,520,W-30,520),fill=0)
    im.paste(book(96,144,'Dune'),(30,545)); d.text((146,560),'Now reading',font=f(13),fill=0)
    d.text((146,580),'Dune',font=f(22,True),fill=0); d.text((146,614),'Chapter 7 ends in 14 pages',font=f(14),fill=0)
    d.text((146,650),'Streak 23  ·  Balance +12',font=f(14),fill=0)
    return im
shots=[L1('waiting',8,'12 pages to go today','Read to the end of chapter 7 (14 pages)'),
       L1('tired',8,'12 pages to go tonight','Read to the end of chapter 7 (14 pages)',inv=True),
       L2('tired',8,'Tonight: finish chapter 7','14 pages - just before bed')]
labels=['L1: cat in a progress ring + week strip','L1 at 21:00 (inverted)','L2: "pages to go" + 20 blocks + book card']
gap=24; sheet=Image.new('L',(3*(W+gap)+gap,H+2*gap+40),235); dd=ImageDraw.Draw(sheet)
for i,(s,t) in enumerate(zip(shots,labels)):
    x=gap+i*(W+gap); sheet.paste(s,(x,gap)); dd.rectangle((x-1,gap-1,x+W,gap+H),outline=120)
    dd.text((x+(W-dd.textlength(t,font=f(18)))/2,gap+H+10),t,font=f(18),fill=0)
sheet.save(sys.argv[1])
