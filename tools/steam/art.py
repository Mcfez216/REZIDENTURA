import sys,os
from PIL import Image,ImageDraw,ImageFont,ImageFilter,ImageEnhance
REPO,ST=sys.argv[1],sys.argv[2]; OUT=ST+"/kit"; os.makedirs(OUT+"/screenshots",exist_ok=True)
SH=ST+"/shots/"
def fnt(n,s): return ImageFont.truetype(f"{REPO}/fonts/{n}",s)
title=Image.open(SH+"00-title.png").convert("RGB")
poster=title.crop((0,0,int(title.width*0.37),title.height))
# trim the frame margin around the poster: find the red area
px=poster.load(); xs=[x for x in range(poster.width) if px[x,poster.height//2][0]>90]; ys=[y for y in range(poster.height) if px[poster.width//2,y][0]>90]
poster=poster.crop((min(xs),min(ys),max(xs)+1,max(ys)+1))
def bg(w,h,shot="15-case-board",dark=0.28):
    s=Image.open(SH+shot+".png").convert("RGB")
    r=max(w/s.width,h/s.height); s=s.resize((int(s.width*r)+1,int(s.height*r)+1),Image.BICUBIC)
    s=s.crop(((s.width-w)//2,(s.height-h)//2,(s.width-w)//2+w,(s.height-h)//2+h)).filter(ImageFilter.GaussianBlur(max(2,w/400)))
    s=ImageEnhance.Brightness(s).enhance(dark)
    red=Image.new("RGB",(w,h),(90,10,8)); return Image.blend(s,red,0.25)
def fit_text(d,text,fontname,maxw,start):
    s=start
    while s>10 and fnt(fontname,s).getlength(text)>maxw: s-=2
    return fnt(fontname,s)
def capsule(w,h,name,tag=True,vertical=False,text=True):
    im=bg(w,h)
    if vertical:
        ph=int(h*0.62); pw=int(poster.width*ph/poster.height); p=poster.resize((pw,ph),Image.LANCZOS)
        im.paste(p,((w-pw)//2,int(h*0.06)))
        d=ImageDraw.Draw(im)
        if text:
            f=fit_text(d,"РЕЗИДЕНТУРА","StalinistOne-Regular.ttf",w*0.88,int(h*0.08))
            tw=d.textlength("РЕЗИДЕНТУРА",font=f); y=int(h*0.74); d.text(((w-tw)/2,y),"РЕЗИДЕНТУРА",font=f,fill=(242,213,138))
            if tag:
                t="A KGB officer's career, 1968-1991"; g=fit_text(d,t,"IBMPlexMono-Medium.ttf",w*0.85,int(h*0.035)); tw=d.textlength(t,font=g)
                d.text(((w-tw)/2,y+f.size*1.5),t,font=g,fill=(220,210,190))
    else:
        ph=int(h*0.86); pw=int(poster.width*ph/poster.height); p=poster.resize((pw,ph),Image.LANCZOS)
        px0=int(w*0.05); im.paste(p,(px0,(h-ph)//2))
        d=ImageDraw.Draw(im); x=px0+pw+int(w*0.05)
        if text:
            f=fit_text(d,"РЕЗИДЕНТУРА","StalinistOne-Regular.ttf",w-x-w*0.05,int(h*0.2))
            y=h//2-f.size*(0.9 if tag else 0.55); d.text((x,y),"РЕЗИДЕНТУРА",font=f,fill=(242,213,138))
            if tag:
                t="A KGB officer's career, 1968-1991"; g=fit_text(d,t,"IBMPlexMono-Medium.ttf",w-x-w*0.05,int(h*0.07))
                d.text((x+2,y+f.size*1.45),t,font=g,fill=(220,210,190))
    im.save(f"{OUT}/{name}.png"); return im
capsule(920,430,"header_capsule_920x430")
capsule(462,174,"small_capsule_462x174",tag=False)
capsule(1232,706,"main_capsule_1232x706")
capsule(748,896,"vertical_capsule_748x896",vertical=True)
capsule(600,900,"library_capsule_600x900",vertical=True)
capsule(920,430,"library_header_920x430")
# library hero: art only, no text (Steam lays the logo over it)
hero=bg(3840,1240,"13-city-map",0.45); p=poster.resize((int(poster.width*1100/poster.height),1100),Image.LANCZOS)
hero.paste(p,(3840-p.width-260,70)); hero.save(OUT+"/library_hero_3840x1240.png")
# library logo: transparent
logo=Image.new("RGBA",(1280,720),(0,0,0,0)); d=ImageDraw.Draw(logo)
f=fit_text(d,"РЕЗИДЕНТУРА","StalinistOne-Regular.ttf",1180,200); tw=d.textlength("РЕЗИДЕНТУРА",font=f)
d.text(((1280-tw)/2+5,(720-f.size)/2+7),"РЕЗИДЕНТУРА",font=f,fill=(0,0,0,170))
d.text(((1280-tw)/2,(720-f.size)/2),"РЕЗИДЕНТУРА",font=f,fill=(242,213,138,255)); logo.save(OUT+"/library_logo_1280x720.png")
# page background
bg(1438,810,"08-dossier",0.22).save(OUT+"/page_background_1438x810.png")
for i,n in enumerate(["08-dossier","15-case-board","13-city-map","09-street","09-scene-agent","17-centre","14-sites","08-newspaper","10-internal-arrest","10-career-album"]):
    Image.open(SH+n+".png").convert("RGB").save(f"{OUT}/screenshots/{i+1:02d}-{n[3:]}.png")
print("ok")
