import random, datetime, sys
from PIL import Image, ImageDraw, ImageFont
P='/home/user/samsreader/scripts/challenge/preview/'
F='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'; FB='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
def f(sz,b=False): return ImageFont.truetype(FB if b else F, sz)
W,H=480,800; GREY=165
random.seed(7)
YEAR=2026; TODAY=datetime.date(2026,8,19); START=datetime.date(2026,1,1)
# status per day: 0 missed,1 covered,2 done,3 done+full
status={}
d=START; bal=0
while d<TODAY:
    r=random.random(); pages=0 if r<.08 else random.choice([10,15,18,20,22,25,30,35,45]) if r<.9 else random.choice([5,12])
    new=min(bal+pages-20,20)
    st=2 if pages>=20 else (1 if new>=0 else 0)
    if pages>=20 and new==20 and pages>20: st=3
    status[d]=st; bal=new; d+=datetime.timedelta(1)
def cat(name,size=160):
    return Image.open(P+f'cat_{name}.png').convert('L').resize((size,size))
def book(w,h,title):
    im=Image.new('L',(w,h),255); d=ImageDraw.Draw(im)
    for y in range(h):
        for x in range(w):
            if (x+y)%3==0: im.putpixel((x,y),60)
    d.rectangle((0,0,w-1,h-1),outline=0,width=2); d.rectangle((6,h//3,w-7,h//3+28),fill=255)
    d.text((10,h//3+6),title,font=f(11,True),fill=0)
    return im
def grid(d,x0,y0,w,h,labels_every=(1,5,10,15,20,25,30),font=10,shape='sq'):
    lab=22; cw=(w-lab)/12; ch=(h-16)/31
    for m,c in enumerate('JFMAMJJASOND'):
        tw=d.textlength(c,font=f(font,True)); d.text((x0+lab+m*cw+(cw-tw)/2,y0),c,font=f(font,True),fill=0)
    for day in range(1,32):
        cy=y0+16+(day-1)*ch
        if day in labels_every:
            t=str(day); tw=d.textlength(t,font=f(font)); d.text((x0+lab-4-tw,cy+(ch-font)/2-1),t,font=f(font),fill=0)
        for m in range(12):
            try: dt=datetime.date(YEAR,m+1,day)
            except ValueError: continue
            cx=x0+lab+m*cw; box=(cx+2,cy+1.5,cx+cw-2,cy+ch-1.5)
            if shape=='dot':
                r=min(cw,ch)/2-2; mx=cx+cw/2; my=cy+ch/2; box=(mx-r,my-r,mx+r,my+r)
            if dt>TODAY or dt<START:
                if dt>TODAY: (d.ellipse if shape=='dot' else d.rectangle)(box,outline=200,width=1)
                continue
            if dt==TODAY:
                (d.ellipse if shape=='dot' else d.rectangle)(box,outline=0,width=3); continue
            s=status[dt]; fn=d.ellipse if shape=='dot' else d.rectangle
            if s==0: fn(box,fill=255,outline=0,width=1)
            elif s==1: fn(box,fill=GREY,outline=0,width=1)
            else:
                fn(box,fill=0)
                if s==3:
                    mx=(box[0]+box[2])/2; my=(box[1]+box[3])/2; r=2.2; d.ellipse((mx-r,my-r,mx+r,my+r),fill=255)
def legend(d,y):
    items=[(255,'missed'),(GREY,'buffer'),(0,'read'),('dot','read+refill')]
    x=20
    for fill,t in items:
        if fill=='dot': d.rectangle((x,y,x+14,y+11),fill=0); d.ellipse((x+5,y+3,x+9,y+7),fill=255)
        else: d.rectangle((x,y,x+14,y+11),fill=fill,outline=0)
        d.text((x+19,y-1),t,font=f(12),fill=0); x+=19+d.textlength(t,font=f(12))+18
summary='Done today: 24 pages'
sub='Streak 23  ·  Balance +20  ·  4,632 / 7,300'
def A():
    im=Image.new('L',(W,H),255); d=ImageDraw.Draw(im)
    im.paste(cat('happy',140),(12,8)); im.paste(book(74,110,'Dune'),(W-92,24))
    d.text((165,40),'Wed 19 Aug',font=f(14),fill=0); d.text((165,64),summary,font=f(17,True),fill=0)
    d.text((165,92),'Streak 23 days',font=f(14),fill=0); d.text((165,112),'Balance +20',font=f(14),fill=0); d.text((165,132),'4,632 / 7,300',font=f(14),fill=0)
    grid(d,10,170,W-20,575); legend(d,H-34); return im
def B():
    im=Image.new('L',(W,H),255); d=ImageDraw.Draw(im)
    im.paste(cat('thriving',120),(W//2-60,6))
    for i,(t,x) in enumerate((('Dune',20),('Piranesi',W-80))): im.paste(book(60,90,t),(x,24))
    def c(y,t,fn): w=d.textlength(t,font=fn); d.text(((W-w)/2,y),t,font=fn,fill=0)
    c(132,summary,f(17,True)); c(156,sub,f(13))
    grid(d,10,184,W-20,570,shape='dot'); legend(d,H-34); return im
def C():
    im=Image.new('L',(W,H),255); d=ImageDraw.Draw(im)
    grid(d,10,10,W-20,560)
    y=585; d.line((20,y,W-20,y),fill=0)
    im.paste(cat('happy',150),(8,y+8)); im.paste(book(70,104,'Dune'),(W-88,y+22))
    d.text((160,y+30),summary,font=f(16,True),fill=0); d.text((160,y+58),'Streak 23 days',font=f(13),fill=0)
    d.text((160,y+78),'Balance +20',font=f(13),fill=0); d.text((160,y+98),'4,632 / 7,300',font=f(13),fill=0)
    legend(d,H-24); return im
shots=[A(),B(),C()]; gap=24
sheet=Image.new('L',(3*(W+gap)+gap,H+2*gap+40),235); dd=ImageDraw.Draw(sheet)
for i,(s,t) in enumerate(zip(shots,['A: cat + book on top, grid','B: cat between 2 books, round dots','C: grid on top, cat + book below'])):
    x=gap+i*(W+gap); sheet.paste(s,(x,gap)); dd.rectangle((x-1,gap-1,x+W,gap+H),outline=120)
    dd.text((x+(W-dd.textlength(t,font=f(18)))/2,gap+H+10),t,font=f(18),fill=0)
sheet.save(sys.argv[1])
