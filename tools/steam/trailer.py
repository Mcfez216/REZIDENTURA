import subprocess,sys,math
from PIL import Image,ImageDraw,ImageFont,ImageFilter
REPO,ST=sys.argv[1],sys.argv[2]
SH=ST+"/shots/"; W,H,FPS=1920,1080,30
F=lambda n,s: ImageFont.truetype(f"{REPO}/fonts/{n}",s)
MONO=F("IBMPlexMono-Medium.ttf",54); MONO_S=F("IBMPlexMono-Regular.ttf",34)
CAP=F("Oswald-Medium.ttf",58); TITLE=F("StalinistOne-Regular.ttf",120); SMALL=F("PT_Sans-Web-Regular.ttf",30)
def load(n): return Image.open(SH+n+".png").convert("RGB")
def ease(t): return t*t*(3-2*t)
def card(lines,t,dur,font=MONO,sub=None):
    """typed text on black, a few characters a frame, fading out at the end"""
    im=Image.new("RGB",(W,H),(8,6,5)); d=ImageDraw.Draw(im)
    total=sum(len(l) for l in lines); shown=int(min(total,t*28))
    y=H//2-len(lines)*42
    for l in lines:
        k=max(0,min(len(l),shown)); shown-=len(l)
        tw=d.textlength(l,font=font); d.text(((W-tw)/2,y),l[:k],font=font,fill=(232,220,196)); y+=84
    if sub and t>1.2:
        a=min(1,(t-1.2)/0.6); tw=d.textlength(sub,font=MONO_S); d.text(((W-tw)/2,y+20),sub,font=MONO_S,fill=tuple(int(c*a) for c in (190,60,40)))
    return fade(im,t,dur)
def fade(im,t,dur,fi=0.35,fo=0.45):
    a=min(1,t/fi,(dur-t)/fo) if dur>0 else 1
    a=max(0,a)
    return Image.blend(Image.new("RGB",(W,H)),im,a) if a<1 else im
def pan(name,t,dur,fx,fy,z0=1.0,z1=1.18,caption=None):
    src=load(name); sw,sh=src.size
    z=z0+(z1-z0)*ease(t/dur)
    cw,ch=sw/z,sh/z
    cx=sw/2+(fx*sw-sw/2)*(z-1)/(z1-1+1e-6)*ease(t/dur) if z1!=z0 else sw/2
    cy=sh/2+(fy*sh-sh/2)*(z-1)/(z1-1+1e-6)*ease(t/dur) if z1!=z0 else sh/2
    x0=min(max(0,cx-cw/2),sw-cw); y0=min(max(0,cy-ch/2),sh-ch)
    im=src.resize((W,H),Image.BICUBIC,box=(x0,y0,x0+cw,y0+ch))
    if caption:
        d=ImageDraw.Draw(im,"RGBA")
        d.rectangle((0,H-170,W,H),fill=(0,0,0,170))
        a=min(1,max(0,(t-0.3)/0.5))
        d.text((90,H-140),caption,font=CAP,fill=(242,213,138,int(255*a)))
    return fade(im,t,dur)
def titlecard(t,dur,tag="A KGB officer's career, 1968-1991",end=False):
    src=load("00-title"); sw,sh=src.size
    # the poster panel on the left of the title screen
    pa=src.crop((0,0,int(sw*0.37),sh))
    ph=int(H*0.86); pw=int(pa.width*ph/pa.height); pa=pa.resize((pw,ph),Image.BICUBIC)
    im=Image.new("RGB",(W,H),(10,8,7)); im.paste(pa,(110,(H-ph)//2))
    d=ImageDraw.Draw(im)
    x=110+pw+90
    size=120
    while size>40 and ImageFont.truetype(f"{REPO}/fonts/StalinistOne-Regular.ttf",size).getlength("РЕЗИДЕНТУРА")>W-x-90: size-=4
    d.text((x,H//2-40-size),"РЕЗИДЕНТУРА",font=ImageFont.truetype(f"{REPO}/fonts/StalinistOne-Regular.ttf",size),fill=(242,213,138))
    d.text((x+6,H//2+10),tag,font=MONO_S,fill=(200,190,170))
    if end:
        d.text((x+6,H//2+90),"Wishlist now on Steam",font=CAP,fill=(232,220,196))
        d.text((x+6,H-120),"Music: \"Soviet March\", Shane Ivers, silvermansound.com (CC BY 4.0)",font=SMALL,fill=(140,130,115))
    return fade(im,t,dur,0.6,0.8)
SEQ=[ (3.2, lambda t,d: card(["MOSCOW, 1968."],t,d)),
      (4.2, lambda t,d: card(["The First Chief Directorate","is sending you abroad."],t,d)),
      (5.0, lambda t,d: titlecard(t,d)),
      (4.2, lambda t,d: pan("08-dossier",t,d,0.72,0.35,caption="Spot. Assess. Recruit.")),
      (4.2, lambda t,d: pan("09-scene-agent",t,d,0.48,0.45,caption="Run your agents in person.")),
      (4.2, lambda t,d: pan("13-city-map",t,d,0.55,0.45,caption="Plan every route across the city.")),
      (4.2, lambda t,d: pan("09-street",t,d,0.35,0.35,caption="Was that man on the tram yesterday?")),
      (2.6, lambda t,d: card(["Line KR is watching."],t,d,sub="Every habit you have, they learn.")),
      (4.2, lambda t,d: pan("15-case-board",t,d,0.5,0.45,caption="Every thread on the board.")),
      (4.2, lambda t,d: pan("14-sites",t,d,0.78,0.38,caption="Real streets of the period.")),
      (4.2, lambda t,d: pan("17-centre",t,d,0.7,0.7,caption="Centre wants results. Centre always wants results.")),
      (4.2, lambda t,d: pan("08-newspaper",t,d,0.6,0.3,caption="One expulsion, and it is in the papers.")),
      (4.2, lambda t,d: pan("10-internal-arrest",t,d,0.4,0.4,caption="Or stay home, and hunt the traitors.")),
      (3.6, lambda t,d: card(["London. Vienna. Washington. Delhi.","Bonn. Berlin. Helsinki. Paris. Rome."],t,d,font=MONO_S)),
      (3.4, lambda t,d: card(["Twenty-three years.","One career."],t,d)),
      (7.0, lambda t,d: titlecard(t,d,"Cold War espionage strategy. Windows and Linux.",end=True)),
]
total=sum(s[0] for s in SEQ)
ff=subprocess.Popen(["ffmpeg","-y","-loglevel","error","-f","rawvideo","-pix_fmt","rgb24","-s",f"{W}x{H}","-r",str(FPS),"-i","-",
    "-i",REPO+"/music/title.mp3","-filter_complex",f"[1:a]atrim=0:{total},afade=t=in:d=1.5,afade=t=out:st={total-3}:d=3[a]",
    "-map","0:v","-map","[a]","-c:v","libx264","-preset","medium","-crf","18","-pix_fmt","yuv420p","-c:a","aac","-b:a","192k","-shortest",ST+"/Rezidentura-trailer.mp4"],stdin=subprocess.PIPE)
for dur,fn in SEQ:
    n=int(round(dur*FPS))
    for i in range(n):
        ff.stdin.write(fn(i/FPS,dur).tobytes())
ff.stdin.close(); ff.wait(); print("done",total)
