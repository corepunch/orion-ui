#!/usr/bin/env python3
"""Author native Scener reel XML from the episode's editorial beats."""
from pathlib import Path
import math
import argparse
import json
import xml.etree.ElementTree as ET

from beats import CHAPTERS

HERE = Path(__file__).parent
W, H, DURATION = 1920, 1080, 900
INK, CREAM, MUTED = "#111732", "#FFF2DA", "#B6BDDA"
AMBER, TEAL, VIOLET, PINK = "#FFB65C", "#5DE2C5", "#9E9BFF", "#F56C8A"
SLATE, EDGE = "#212A50", "#3B4876"
COLORS = (AMBER, TEAL, VIOLET, PINK)

def s(value):
    return f"{value:.4f}".rstrip("0").rstrip(".") if isinstance(value, float) else str(value)

def add(parent, kind, **attrs):
    return ET.SubElement(parent, kind, {k: s(v) for k, v in attrs.items()})

def rect(p, x, y, w, h, color, radius=0, **kw):
    return add(p, "rect", x=x, y=y, width=w, height=h, radius=radius, color=color, **kw)

def circle(p, x, y, r, color, **kw):
    return add(p, "circle", x=x, y=y, radius=r, color=color, **kw)

def line(p, x1, y1, x2, y2, color, width=4, **kw):
    return add(p, "line", x1=x1, y1=y1, x2=x2, y2=y2, color=color, width=width, **kw)

def path(p, points, color, width=4):
    q = add(p, "polyline", width=width, color=color)
    for x, y in points:
        add(q, "pt", x=x, y=y)

def arrow(p, x1, y1, x2, y2, color):
    a = math.atan2(y2-y1, x2-x1)
    line(p,x1,y1,x2,y2,color,5)
    path(p,[(x2-19*math.cos(a-.62),y2-19*math.sin(a-.62)),(x2,y2),
            (x2-19*math.cos(a+.62),y2-19*math.sin(a+.62))],color,5)

def label(p, value, x, y, style="body", color=CREAM, align="left"):
    q = add(p, "text", x=x,y=y, style=style,color=color,align=align,valign="middle")
    q.text = value.replace("{","{{").replace("}","}}")
    return q

def key(word):
    a, _, b = word.partition("|")
    return a, b or a.lower()

def arrive(p, start, x=0, y=0, scale=1, delay=0, **kw):
    at = start+delay
    return add(p, "group",x=x,y=y,scale=scale,
               motion=f"rise({at},24,.56) fadeIn({at},.36)",**kw)

def star(p, x, y, r, c, opacity):
    line(p,x-r,y,x+r,y,c,2,alpha=opacity)
    line(p,x,y-r,x,y+r,c,2,alpha=opacity)

def icon(p, x, y, size, kind, c, start=None):
    g = add(p, "group",x=x,y=y,scale=size/200) if start is None else arrive(p,start,x,y,size/200)
    if kind in {"altair","pc","crt","mac","terminal","apple2","alto"}:
        rect(g,-94,77,188,12,"#090D21",6)
        if kind == "altair":
            rect(g,-94,-62,188,118,EDGE,10); rect(g,-85,-52,170,99,INK,7)
            for i in range(10):
                circle(g,-71+i*15,-25,4,PINK,alpha=f".36+.62*step(fract(t*1.1+{i}/10)-.45)")
                line(g,-71+i*15,11,-68+i*15,28,c,4)
            rect(g,68,-20,8,48,TEAL,2)
            return
        if kind == "apple2":
            rect(g,-90,-43,180,116,"#B77C56",12)
            rect(g,-90,-48,180,103,CREAM,12)
            rect(g,-75,2,150,35,"#8A5652",6)
            for row in range(3):
                for i in range(12):
                    rect(g,-70+i*11,6+row*9,8,6,INK,2)
            for i in range(5): rect(g,35+i*6,-31,3,17,"#B77C56",1)
            return
        portrait = kind=="alto"
        compact = kind=="mac"
        bw,bh = (114,158) if portrait else ((143,166) if compact else (168,120))
        sx,sy = (-bw/2,-bh/2-9)
        rect(g,sx+8,sy+8,bw,bh,"#BD956E",16)
        rect(g,sx,sy,bw,bh,CREAM,12)
        screenh = bh-36 if not compact else 85
        rect(g,sx+12,sy+12,bw-24,screenh,INK,10)
        rect(g,sx+19,sy+19,bw-38,screenh-14,SLATE,5)
        if compact or portrait:
            ww=bw-54
            rect(g,sx+27,sy+28,ww,screenh-31,c,4)
            rect(g,sx+32,sy+33,ww-10,screenh-42,SLATE,3)
            rect(g,sx+36,sy+37,ww-27,3,CREAM,1)
            if compact: rect(g,13,39,43,6,INK,3)
        else:
            for j in range(3): rect(g,-52,-42+j*17,63-j*11,5,c,2)
            rect(g,-52,-42+52,9,10,c,2,alpha=".45+.55*step(fract(t*1.65)-.5)")
            rect(g,-60,54,120,14,c,4)
        return
    if kind == "code":
        rect(g,-88,-61,176,122,c,18); rect(g,-81,-54,162,108,SLATE,15)
        path(g,[(-31,-22),(-56,0),(-31,22)],c,8)
        path(g,[(31,-22),(56,0),(31,22)],c,8); line(g,-11,30,11,-30,CREAM,7)
    elif kind == "disk":
        rect(g,-78,-78,156,156,c,12); rect(g,-45,-78,95,57,EDGE,5)
        rect(g,-20,-78,41,49,INK,3); rect(g,-58,7,116,53,CREAM,7)
        for j in range(3): rect(g,-45,17+12*j,82-j*19,3,EDGE,1)
    elif kind == "doc":
        rect(g,-59,-74,118,148,c,13); rect(g,22,-74,37,35,CREAM,6)
        for j in range(4): rect(g,-42,-23+j*20,64+(j%2)*14,6,INK,3)
    elif kind == "win":
        for i,col in enumerate((PINK,AMBER,TEAL,VIOLET)):
            rect(g,-76+i%2*81,-76+i//2*81,71,71,col,8)
    elif kind == "crowd":
        for k,h in [(-58,7),(58,7),(0,-14)]:
            circle(g,k,-25+h,21,c); rect(g,k-28,3+h,56,52,c,21)
    elif kind == "cube":
        rect(g,-74,-74,148,148,EDGE,9); rect(g,-67,-67,134,134,INK,9)
        for j in range(3): line(g,-45,33+8*j,37,33+8*j,c,3)
        rect(g,-39,-44,74,15,c,5)
    elif kind == "lamp":
        rect(g,-62,59,124,13,EDGE,6)
        path(g,[(-5,58),(14,10),(-27,-41),(-7,-55)],CREAM,10)
        circle(g,14,10,8,c)
        z=add(g,"group",x=-7,y=-55,rotation=-25)
        rect(z,-3,-18,57,36,c,12); rect(z,42,-23,14,46,CREAM,7)
    elif kind == "chart":
        path(g,[(-68,-54),(-68,65),(77,65)],EDGE,6)
        for i,hh in enumerate((84,103,81,60)):
            rect(g,-55+i*32,60-hh,22,hh,c,5)
        path(g,[(-44,-36),(-12,-54),(20,-32),(52,-11)],PINK,5)
    elif kind == "web":
        circle(g,0,0,67,c,stroke=8)
        path(g,[(0,-65),(-33,-39),(-37,0),(-33,39),(0,65),(33,39),(37,0),(33,-39),(0,-65)],c,5)
        line(g,-61,-21,61,-21,c,5); line(g,-61,21,61,21,c,5)
    else:
        circle(g,0,0,63,c); circle(g,0,0,47,SLATE)
    return g

def portrait(p, start, x, y, w, h, person, border=EDGE):
    layer=add(p,"group",**{"from":start})
    asset=f"{person}-portrait"
    add(layer,"scene",src=f"sets/{asset}.blks",camera="Portrait",
        x=x,y=y,width=w,height=h,time="0")
    if border:
        rect(layer,x,y,w,h,border,0,stroke=3)
    return layer

def grid(p, accent):
    for i in range(11):
        line(p,96+i*173,238,96+i*173,899,EDGE,1,alpha=.27)
    for y in range(240,900,80):
        line(p,96,y,1824,y,EDGE,1,alpha=.27)
    for i,x in enumerate((85,201,420,1488,1631,1774)):
        star(p,x,279+(119*i)%550,5+i%2*4,accent,f".35+.25*sin(t*1.35+{i})")

def tile(p,x,y,w,h,word,kind,c,start):
    g=arrive(p,start,x,y)
    rect(g,-w/2,-h/2+12,w,h,"#0C1126",28)
    rect(g,-w/2,-h/2,w,h,SLATE,28)
    rect(g,-w/2,-h/2,w,h,EDGE,28,stroke=2)
    icon(g,0,-16,min(h*.61,w*.53),kind,c)
    label(g,word,0,h*.36,"tag",c,"center")
    return g

def diagram(p, mode, labels, start, end, chapter, index):
    cc = COLORS[(chapter-1)%4]
    if mode=="hero":
        name,kind=key(labels[0])
        for r in (155,228,302): circle(p,1000,550,r,EDGE,stroke=2,alpha=.67)
        orbit = add(p,"group",x=1000,y=550,rotation=f"(t-{start})*7")
        circle(orbit,230,0,9,cc); circle(orbit,-303,0,6,TEAL)
        g=arrive(p,start,1000,f"544+9*sin((t-{start})*.85)",delay=.16)
        if kind in ("jobs","gates"):
            portrait(p,start+.2,664,301,672,480,kind,cc)
        else:
            icon(g,0,0,470,kind,cc)
        label(p,name,1000,805,"hero",CREAM,"center")
        label(p,labels[1],1000,867,"meta",cc,"center")
    elif mode in ("versus","split"):
        a,ka=key(labels[0]); b,kb=key(labels[1])
        if ka=="apple": ka="mac"
        if kb=="microsoft": kb="code"
        rect(p,96,264,1728,548,"#192141",38)
        line(p,960,295,960,786,EDGE,2)
        for i,(word,kind,c) in enumerate(((a,ka,AMBER),(b,kb,TEAL))):
            x=520+i*880
            g=arrive(p,start+.18+i*2.9,x,525)
            circle(g,0,-14,195,c,alpha=.09); circle(g,0,-14,191,c,stroke=2,alpha=.58)
            if kind in ("jobs","gates"):
                portrait(p,start+.18+i*2.9,x-210,355,420,308,kind,c)
            else:
                icon(g,0,-26,326,kind,c)
            label(g,word,0,212,"label",c,"center")
        circle(p,960,512,44,INK)
        label(p,"VS" if mode=="versus" else "+",960,513,"tag",MUTED,"center")
    elif mode=="paired":
        for i, item in enumerate(labels):
            title, detail=key(item); c=(AMBER,TEAL)[i]
            g=arrive(p,start+i*.54,100,315+i*243)
            rect(g,0,0,1718,194,SLATE,24); rect(g,0,28,10,138,c,5)
            label(g,title,52,66,"label",c)
            label(g,detail,52,133,"body")
            for j in range(3):
                circle(g,1396+j*108,97,28,c,stroke=4)
                if j<2: arrow(g,1434+j*108,97,1466+j*108,97,c)
                circle(g,1396+j*108,97,13,c,alpha=f".35+.65*step(fract((t-{start})*.5-{j}/3)-.6)")
    elif mode=="flow":
        for i,item in enumerate(labels):
            word,kind=key(item)
            tile(p,380+i*580,535,438,340,word,kind,COLORS[i],start+i*2.35)
            if i<2:
                g=arrive(p,start+2.35*(i+1),0,0)
                arrow(g,620+i*580,535,710+i*580,535,COLORS[i+1])
                circle(g,f"{620+i*580}+90*fract((t-{start})*.75)",535,8,CREAM)
    elif mode in ("loop","network"):
        if mode=="network":
            word,kind=key(labels[0])
            spots=[(1440,349),(1440,554),(1440,759)]
            for i,(x,y) in enumerate(spots):
                g=arrive(p,start+.65+i*1.7,0,0)
                bend=768+100*i
                path(g,[(492,560),(bend,560),(bend,y),(x-175,y)],COLORS[i+1],4)
                circle(g,f"{bend}+({x-175-bend})*fract((t-{start})*.68+{i}/3)",y,7,CREAM)
            tile(p,340,560,310,309,word,kind,AMBER,start)
            for i,item in enumerate(labels[1:]):
                x,y=spots[i]; word,kind=key(item)
                tile(p,x,y,350,163,word,kind,COLORS[i+1],start+.7+i*1.7)
        else:
            points=((960,357),(1418,704),(502,704))
            for i,(x,y) in enumerate(points):
                xx,yy=points[(i+1)%3]
                dx,dy=xx-x,yy-y
                arrow(p,x+dx*.32,y+dy*.32,x+dx*.69,y+dy*.69,COLORS[i])
                circle(p,f"{x+dx*.32}+({dx*.37})*fract((t-{start})*.68+{i}/3)",
                       f"{y+dy*.32}+({dy*.37})*fract((t-{start})*.68+{i}/3)",7,CREAM)
            for i,item in enumerate(labels):
                word,kind=key(item)
                tile(p,*points[i],360,211,word,kind,COLORS[i],start+i*.6)
    elif mode=="timeline":
        count=len(labels); pts=[264+i*1392/(count-1) for i in range(count)]
        line(p,pts[0],550,pts[-1],550,EDGE,7)
        rewind=index==3
        a,b=(pts[-1],pts[0]) if rewind else (pts[0],pts[-1])
        line(p,a,550,f"mix({a},{b},inOutCubic(progress(t,{start+.4},{end-3})))",550,cc,7)
        for i,item in enumerate(labels):
            x=pts[i]; year,event=key(item)
            g=arrive(p,start+.26+i*.25,x,550)
            circle(g,0,0,29,INK); circle(g,0,0,20,COLORS[i%4])
            label(g,year,0,-95,"hero",COLORS[i%4],"center")
            label(g,event,0,87,"tag",CREAM,"center")
    elif mode in ("desktop","sheet"):
        g=arrive(p,start,960,548,delay=.1)
        rect(g,-677,-282,1354,564,"#0A102A",25)
        rect(g,-657,-267,1314,534,CREAM,17)
        rect(g,-642,-252,1284,502,"#212E55",9)
        rect(g,-642,-252,1284,59,cc,8)
        label(g,labels[0],-612,-223,"tag",INK)
        for x in (560,581,602): circle(g,x,-222,5,INK,alpha=.65)
        if mode=="sheet":
            for y in range(-153,160,52):
                for x in range(-584,510,178):
                    rect(g,x,y,168,41,EDGE,3)
            for j,val in enumerate(("ITEM","UNITS","PRICE","TOTAL")):
                label(g,val,-558+j*178,-133,"meta",MUTED)
            sheet_at=start+6
            label(g,"Orders",-556,-29,"tag")
            label(g,"12",-378,-29,"tag")
            rect(g,-248,-52,154,48,TEAL,6,stroke=3)
            for lower,upper,vals in [(start,sheet_at,("$25","$300")),(sheet_at,end,("$35","$420"))]:
                result=add(g,"group",**{"from":lower,"to":upper})
                label(result,vals[0],-200,-29,"tag",TEAL)
                label(result,vals[1],-20,-29,"tag",TEAL)
            label(g,"Illustrative example   /   12 × price",601,211,"meta",MUTED,"right")
        elif chapter==7:
            for j in range(2):
                k=arrive(g,start+.6+j*.4,-600+600*j,-157)
                rect(k,0,0,599,367,CREAM,2)
                rect(k,0,0,599,54,EDGE,2)
                label(k,("Notepad","Calculator")[j],26,27,"tag")
                if j==0:
                    for m,w in enumerate((380,286,404,217)):
                        rect(k,34,93+m*37,w,8,EDGE,4)
                else:
                    rect(k,37,77,525,59,SLATE,4)
                    label(k,"1985",538,106,"tag",TEAL,"right")
                    for row in range(3):
                        for col in range(6):
                            rect(k,37+col*87,151+row*58,75,47,EDGE,4)
                            label(k,str(row*6+col+1),74+col*87,175+row*58,"meta",CREAM,"center")
        elif chapter==9 and index in (32,34):
            win95=index==34
            if win95:
                rect(g,-642,-193,1284,439,"#156D78",6)
                rect(g,-642,196,1284,50,"#C5CDDC",2)
                rect(g,-624,204,128,34,"#E1E7EF",3)
                label(g,"Start",-558,221,"tag",INK,"center")
                pulse_at=start+5
                menu=arrive(g,pulse_at,-624,-154,**{"from":pulse_at})
                rect(menu,0,0,338,350,"#D6DEE9",4)
                rect(menu,0,0,34,350,EDGE,2)
                for k,word in enumerate(("Programs","Documents","Settings","Find","Help","Shut Down")):
                    label(menu,word,64,35+k*53,"tag",INK)
            else:
                for k,(x,y) in enumerate(((-520,-132),(76,-79))):
                    pm=arrive(g,start+k*.75,x,y)
                    rect(pm,0,0,452,258,CREAM,6)
                    rect(pm,0,0,452,42,EDGE,5)
                    label(pm,("Main","Accessories")[k],20,22,"tag")
                    for j,word in enumerate(("Files","Tools","Setup") if k==0 else ("Paint","Write","Clock")):
                        icon(pm,82+j*143,120,67,("doc","disk","code")[j],EDGE)
                        label(pm,word,82+j*143,184,"meta",INK,"center")
        else:
            at=start+2
            mac=chapter==6
            one=arrive(g,start+.6,-527,-117)
            rect(one,0,0,700,283,CREAM,9)
            rect(one,0,0,700,48,EDGE,8)
            label(one,"Canvas" if mac else "A window",24,24,"tag")
            if mac:
                points=[(87,190),(201,109),(284,186),(349,125),(533,218)]
                for k in range(4):
                    move_at=at+1.5*k
                    pen=add(one,"group",**{"from":move_at})
                    line(pen,*points[k],*points[k+1],INK,9)
            else:
                for j,w in enumerate((370,490,318,440)):
                    rect(one,32,89+40*j,w,8,EDGE,3)
            two=arrive(g,start+1.6,100,-18)
            rect(two,0,0,474,239,SLATE,10)
            rect(two,0,0,474,239,cc,10,stroke=3)
            rect(two,0,0,474,49,cc,9)
            label(two,"Files" if mac else "Your documents",23,24,"tag",INK)
            for j in range(3):
                rect(two,30+j*142,83,115,91,EDGE,7)
                drag=f"{89+j*142}+84*inOutCubic(progress(t,{at+5},{at+8}))" if j==0 else 89+j*142
                icon(two,drag,125,49,("doc","disk","code")[j],cc)
            cx=f"mix(-500,498,inOutCubic(progress(t,{at},{min(end-2,at+10)})))"
            cursor=add(g,"group",x=cx,y=f"112-80*sin(pi*progress(t,{at},{min(end-2,at+10)}))")
            path(cursor,[(0,27),(0,0),(21,15),(10,17),(17,31)],INK,9)
            path(cursor,[(0,27),(0,0),(21,15),(10,17),(17,31)],CREAM,4)
    elif mode=="contracts":
        for i,item in enumerate(labels):
            word,detail=key(item); c=COLORS[i]
            x,y=306+(i%2)*690,325+(i//2)*254
            g=arrive(p,start+.45+i*4.05,x,y)
            rect(g,0,0,610,204,SLATE,22); rect(g,0,0,610,204,EDGE,22,stroke=2)
            icon(g,109,102,122,("doc","code","web","disk")[i],c)
            label(g,word,219,72,"label",c)
            label(g,detail,221,128,"body")
    elif mode=="end":
        for i,(x,c,kind) in enumerate(((557,AMBER,"jobs"),(1363,TEAL,"gates"))):
            g=arrive(p,start+.35+i*.25,x,512)
            circle(g,0,0,211,c,stroke=3)
            circle(g,0,0,202,c,alpha=.12)
            portrait(p,start+.35+i*.25,x-225,333,450,332,kind,c)
            label(g,labels[i],0,279,"label",c,"center")
        table=arrive(p,start+8,960,760,**{"from":start+8})
        rect(table,-248,-44,496,126,INK,18)
        icon(table,-103,8,105,"mac",AMBER)
        icon(table,103,8,91,"disk",TEAL)
        line(table,-23,9,23,9,EDGE,3)
        for r in (50,76,108):
            circle(p,960,527,r,CREAM,stroke=2,alpha=f".2+.22*sin(t*1.2+{r})")
        label(p,"?",960,527,"hero",CREAM,"center")

def cinema(root, start, end, title, labels, accent, clips, reveal=False):
    for i,(delta,name,cam) in enumerate(clips):
        t0=start+delta
        if t0>=end:
            break
        t1=min(end,start+clips[i+1][0] if i+1<len(clips) else end)
        p=add(root,"group",**{"from":t0,"to":t1})
        source=f"{name}-live" if name=="boston" and reveal else name
        add(p,"scene",src=f"sets/{source}.blks",camera=cam,
            x=0,y=0,width=W,height=H,time=f"max(0,t-{t0})")
        rect(p,0,0,W,119,"#080C1D")
        rect(p,0,961,W,119,"#080C1D")
        rect(p,96,999,44,3,accent,1)
        label(p,labels[0],158,1000,"tag",CREAM)
        label(p,labels[1].upper(),1825,1000,"meta",MUTED,"right")
        if cam=="Stage" and start==0:
            mast=arrive(p,t0,1153,413,delay=1.1)
            label(mast,"STEVE JOBS",0,0,"hero",CREAM,"center")
            label(mast,"vs. BILL GATES",0,74,"hero",AMBER,"center")
            label(mast,"WHO GETS TO SET THE RULES?",0,139,"meta",CREAM,"center")
        elif start in (60,94,205,365) and i==0:
            label(arrive(p,t0,97,294,delay=.58),title,0,0,"label")
        if start==755 and i==0:
            label(arrive(p,t0,98,293,delay=.65),"BACK TO BOSTON",0,0,"label")

CINEMATIC = {
    0: ([(0,"boston","Stage"),(7,"boston","AudienceAisle"),(10,"boston","Dais")], ["Boston, Massachusetts","August 1997"], False),
    14: ([(0,"boston","Stage"),(6,"boston","VideoWall")], ["Bill Gates  /  Satellite feed","Macworld Boston"], True),
    60: ([(0,"terminal","Altair"),(8,"terminal","AltairDetail")], ["Altair 8800","MITS  /  1975"], False),
    94: ([(0,"garage","Doorway"),(7,"garage","Workbench"),(13,"garage","BoardOverhead")], ["Apple I","Homebrew era  /  1976"], False),
    205: ([(0,"terminal","PC"),(9,"terminal","PCDetail")], ["IBM PC","Model 5150  /  1981"], False),
    365: ([(0,"mac","Reveal"),(7,"mac","Stage"),(13,"mac","Detail")], ["Macintosh","January 1984"], False),
    568: ([(0,"boardroom","Power"),(9,"boardroom","EmptyChair")], ["The board backs Sculley","Apple  /  1985"], False),
    702: ([(0,"next","Reveal"),(9,"next","Ports")], ["Apple buys NeXT","Completed February 1997"], False),
    755: ([(0,"boston","StageReverse"),(7,"boston","Dais"),(13,"boston","Stage")], ["Macworld Boston","August 1997"], True),
}

def generate(output, stop):
    root=ET.Element("reel",width=str(W),height=str(H),fps="24",duration=str(stop),
                    poster=str(min(21, stop-1)),background=INK,supersample="1")
    for name,font,size,weight,tracking in [
        ("mast","sans-medium",79,.018,-.028),("hero","sans-medium",65,.016,-.025),
        ("label","sans-medium",52,.014,-.018),("body","sans-medium",36,.006,-.013),
        ("tag","sans-medium",28,.008,-.01),("meta","mono",22,.004,.034)
    ]:
        add(root,"style",name=name,font=font,size=size,color=CREAM,weight=weight,tracking=tracking)
    flat=[(ch+1,era,*row) for ch,(era,_,rows) in enumerate(CHAPTERS) for row in rows]
    timing=json.loads((HERE/"timeline.json").read_text())
    cues=[beat for ch in timing["chapters"] for beat in ch["beats"]]
    assert timing["duration"]==DURATION and len(cues)==len(flat)==48
    assert [cue["start"] for cue in cues]==[row[2] for row in flat]
    assert [cue["end"] for cue in cues]==[row[2] for row in flat[1:]]+[DURATION]
    for i,(ch,era,start,title,mode,labels,note) in enumerate(flat):
        if start>=stop:
            break
        end=min(stop,flat[i+1][2] if i+1<len(flat) else DURATION)
        assert end>start
        if start in CINEMATIC:
            clips,caption,reveal=CINEMATIC[start]
            cinema(root,start,end,title,caption,COLORS[(ch-1)%4],clips,reveal)
            continue
        p=add(root,"group",**{"from":start,"to":end})
        bg=("#111732","#141A35","#171A38")[((ch-1)//4)%3]
        accent=COLORS[(ch-1)%4]
        rect(p,0,0,W,H,bg)
        grid(p,accent)
        rect(p,92,81,74,42,accent,10)
        label(p,f"{ch:02d}",129,102,"meta",INK,"center")
        label(p,era,187,102,"meta",accent)
        label(p,"WHO SETS THE RULES?",1824,102,"meta",MUTED,"right")
        label(arrive(p,start),title,92,173,"mast")
        diagram(p,mode,labels,start,end,ch,i)
        rect(p,96,916,1728,93,"#0B1127",18)
        rect(p,117,942,6,40,accent,3)
        label(p,note,146,961,"body")
        for j in range(12):
            rect(p,96+j*144,1040,127,4,accent if j==ch-1 else EDGE,2)
    ET.indent(root,space="  ")
    ET.ElementTree(root).write(output,encoding="unicode")
    with output.open("a") as out:
        out.write("\n")

if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--opening",action="store_true",help="Write the 29-second opening preview reel")
    args=cli.parse_args()
    generate(HERE/(".opening.reel" if args.opening else "jobs-gates.reel"),29 if args.opening else DURATION)
