import sys, random, datetime, calendar
from PIL import Image, ImageDraw, ImageFont
F='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'; FB='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
def f(sz,b=False): return ImageFont.truetype(FB if b else F, sz)
W,H=480,800
random.seed(3); Y=2026; TODAY=datetime.date(2026,8,19)
pages={}; d=datetime.date(Y,1,1)
while d<TODAY:
    r=random.random(); pages[d]=0 if r<.1 else random.choice([6,12,18,20,22,26,31,40,55]); d+=datetime.timedelta(1)
books=[('Piranesi',(1,1),(1,24)),('Dune',(1,25),(3,10)),('Circe',(3,11),(4,2)),('Klara and the Sun',(4,3),(4,30)),
       ('The Overstory',(5,1),(6,18)),('Stoner',(6,19),(7,8)),('Project Hail Mary',(7,9),(8,1)),('Dune Messiah',(8,2),(8,19))]
def shade(p): return 255 if p==0 else 215 if p<10 else 165 if p<20 else 90 if p<30 else 0
def c(d,y,t,fn,x0=0,w=W): tw=d.textlength(t,font=fn); d.text((x0+(w-tw)/2,y),t,font=fn,fill=0)
def header(d,title,tabs,active):
    d.text((20,16),title,font=f(20,True),fill=0); d.text((W-70,20),'< 2026 >',font=f(13),fill=0)
    x=20
    for i,t in enumerate(tabs):
        w=d.textlength(t,font=f(13,True))+20
        if i==active: d.rounded_rectangle((x,52,x+w,76),radius=12,fill=0); d.text((x+10,56),t,font=f(13,True),fill=255)
        else: d.rounded_rectangle((x,52,x+w,76),radius=12,outline=0); d.text((x+10,56),t,font=f(13,True),fill=0)
        x+=w+8
    d.line((0,88,W,88),fill=0)
TABS=['Status','Pages','Books']
def V2():
    im=Image.new('L',(W,H),255); d=ImageDraw.Draw(im); header(d,'Year 2026',TABS,1)
    lab=26; x0=10; y0=100; cw=(W-20-lab)/12; ch=19
    for m,cc in enumerate('JFMAMJJASOND'): c(d,y0,cc,f(12,True),x0+lab+m*cw,cw)
    for day in range(1,32):
        cy=y0+18+(day-1)*ch; t=str(day); d.text((x0+lab-4-d.textlength(t,font=f(10)),cy+3),t,font=f(10),fill=0)
        for m in range(12):
            try: dt=datetime.date(Y,m+1,day)
            except ValueError: continue
            bx=(x0+lab+m*cw+2,cy+2,x0+lab+(m+1)*cw-2,cy+ch-2)
            if dt>TODAY: d.rectangle(bx,outline=210); continue
            if dt==TODAY: d.rectangle(bx,outline=0,width=3); continue
            d.rectangle(bx,fill=shade(pages[dt]),outline=0)
    y=y0+18+31*ch+6
    for m in range(12):
        tot=sum(p for dt,p in pages.items() if dt.month==m+1)
        if tot: c(d,y,str(tot),f(9),x0+lab+m*cw,cw)
    y+=22; x=20
    for s,t in ((255,'0'),(215,'1-9'),(165,'10-19'),(90,'20-29'),(0,'30+')):
        d.rectangle((x,y,x+14,y+12),fill=s,outline=0); d.text((x+18,y-1),t,font=f(12),fill=0); x+=36+d.textlength(t,font=f(12))
    d.text((20,y+24),'pages per day (like GitHub); month totals under the grid',font=f(11),fill=0)
    return im
def V3():
    im=Image.new('L',(W,H),255); d=ImageDraw.Draw(im); header(d,'Year 2026',TABS,2)
    lab=0; x0=20; xw=W-40; y0=100
    for m,cc in enumerate('JFMAMJJASOND'): c(d,y0,cc,f(12,True),x0+m*xw/12,xw/12)
    for m in range(13): d.line((x0+m*xw/12,y0+18,x0+m*xw/12,y0+18+len(books)*62),fill=200)
    def xpos(mo,da): return x0+((datetime.date(Y,mo,da)-datetime.date(Y,1,1)).days/365)*xw
    for i,(t,a,b) in enumerate(books):
        y=y0+26+i*62; xa=xpos(*a); xb=xpos(*b)
        d.rounded_rectangle((xa,y+20,max(xb,xa+8),y+36),radius=6,fill=0)
        tx=min(xa,W-20-d.textlength(t,font=f(13,True))); d.text((tx,y),t,font=f(13,True),fill=0)
        n=(datetime.date(Y,*b)-datetime.date(Y,*a)).days+1
        d.text((tx,y+40),f'{a[1]}/{a[0]} - {b[1]}/{b[0]}  ·  {n} days',font=f(10),fill=0)
    d.text((20,H-40),'Book timeline: each book as a bar over the year',font=f(11),fill=0)
    return im
def V4():
    im=Image.new('L',(W,H),255); d=ImageDraw.Draw(im); header(d,'July 2026',['Status','Pages','Books','Month'],3)
    cal=calendar.Calendar(0).monthdatescalendar(Y,7); x0=14; cw=(W-28)/7; ch=104; y0=100
    for i,t in enumerate('MTWTFSS'): c(d,y0,t,f(13,True),x0+i*cw,cw)
    def bookon(dt):
        for t,a,b in books:
            if datetime.date(Y,*a)<=dt<=datetime.date(Y,*b): return t
    for r,wk in enumerate(cal):
        for i,dt in enumerate(wk):
            x=x0+i*cw; y=y0+20+r*ch
            if dt.month!=7: continue
            d.rectangle((x+2,y+2,x+cw-2,y+ch-2),outline=0)
            d.text((x+6,y+5),str(dt.day),font=f(11,True),fill=0)
            t=bookon(dt); p=pages.get(dt,0)
            if t and p:
                bx=(x+cw/2-18,y+22,x+cw/2+18,y+76)
                im.paste(Image.new('L',(int(bx[2]-bx[0]),int(bx[3]-bx[1])),0 if t=='Stoner' else 70),(int(bx[0]),int(bx[1])))
                d.rectangle(bx,outline=0)
                d.text((bx[0]+3,bx[1]+20),t[:5],font=f(8,True),fill=255)
                c(d,y+80,f'{p}p',f(10),x,cw)
    d.text((20,H-40),'Month calendar: cover of the book read that day + pages',font=f(11),fill=0)
    return im
shots=[V2(),V3(),V4()]; labels=['Pages view (GitHub-style shades)','Books view (timeline)','Month view (book calendar)']
gap=24; sheet=Image.new('L',(3*(W+gap)+gap,H+2*gap+40),235); dd=ImageDraw.Draw(sheet)
for i,(s,t) in enumerate(zip(shots,labels)):
    x=gap+i*(W+gap); sheet.paste(s,(x,gap)); dd.rectangle((x-1,gap-1,x+W,gap+H),outline=120)
    dd.text((x+(W-dd.textlength(t,font=f(18)))/2,gap+H+10),t,font=f(18),fill=0)
sheet.save(sys.argv[1])
