"""Generate Scener XML miniatures; the picture is always rendered by Scener."""
from pathlib import Path
from xml.etree import ElementTree as E

from pc5150 import write as write_pc5150

OUT = Path(__file__).parent
INK = "111732"
SHADE = "202849"
PLUM = "333357"
BLUE = "4A6092"
AMBER = "FFB65C"
GOLD = "FBDB9A"
TEAL = "5DE2C5"
DEEP_TEAL = "176F70"
CREAM = "FFF2DA"
PAPER = "D1B89A"
HEAD_SCALE = .90

def rgb(s):
    return " ".join(f"{int(s[i:i+2],16)/255:.4f}" for i in (0, 2, 4))

def node(p, tag, **attrs):
    return E.SubElement(p, tag, {k: " ".join(map(str,v)) if isinstance(v,tuple) else str(v) for k,v in attrs.items()})

def group(p, name, pos=(0,0,0), rot=(0,0,0)):
    return node(p,"group",name=name,pos=pos,rot=rot)

def box(p, name, pos, size, c, *, plain=False, shadow=True, rot=None):
    a = dict(name=name,pos=pos,size=size,color=rgb(c),unlit=int(plain),castShadow=int(shadow),shininess=0)
    if rot:
        a["rot"]=rot
    return node(p,"box",**a)

def disk(p,name,pos,r,h,c,plain=False,shadow=True,q=32):
    return node(p,"cylinder",name=name,pos=pos,radius=r,height=h,segments=q,rot=(90,0,0),color=rgb(c),unlit=int(plain),castShadow=int(shadow),shininess=0)

def orb(p,name,pos,r,c,plain=False,shadow=True,scale=(1,1,1)):
    return node(p,"sphere",name=name,pos=pos,radius=r,scale=scale,color=rgb(c),unlit=int(plain),castShadow=int(shadow),shininess=0)

def lighting():
    s=E.Element("scene",{"up":"z","duration":"9","ambient":"0.51 0.53 0.66","background":rgb(INK)})
    node(s,"sun",dir=(-.48,.57,-1),intensity=.87,color="1 .94 .86",castShadows=1)
    return s

def camera(s,name,start,look,end,look_end,fov,finish):
    c=node(s,"camera",name=name,pos=start,look=look,fov=fov,size=(1920,1080))
    node(c,"key",t=0)
    node(c,"key",t=8,pos=end,look=look_end,fov=finish,ease=1)

def write(s,path):
    E.indent(s,space="  ")
    E.ElementTree(s).write(OUT/path,encoding="unicode")
    with (OUT/path).open("a") as f:
        f.write("\n")

def scale_dimensions(el,*attrs):
    for attr in attrs:
        if attr in el.attrib:
            el.set(attr," ".join(f"{float(value)*HEAD_SCALE:.6g}" for value in el.get(attr).split()))

def actor_variants():
    bases = OUT.parents[3] / "prefabs/characters/rivals"
    face = E.parse(bases / "face.xml").getroot()
    for definition in face.findall("define"):
        root = definition.find("group")
        root.set("scale",root.get("scale","1 1 1"))
        scale_dimensions(root,"scale","sink")
    write(face,"face.xml")
    for name,prefix,colors in (
        ("presenter","kit",dict(ink="152036",cream="262C3C",gold="262C3C",skin="D39C7D",
          blush="AF725B",hair="55443F",curl="5D4C47",pants="364B64",cloth="262C3C",sleeve="262C3C")),
        ("gates","otto",dict(ink="253751",cream="D6E4E6",gold="BDC9CF",skin="E0AC8B",
          blush="B77E70",hair="523A31",curl="6F5044",pants="2A4760",cloth="314A62",sleeve="314A62"))
    ):
        base = E.parse(bases / f"{prefix}.blk").getroot()
        for mat in base.findall("material"):
            color = colors.get(mat.get("id").removeprefix(prefix+"_"))
            if color:
                mat.set("color",rgb(color))
        head = base.find(".//hub[@name='head']")
        if prefix == "kit":
            for extra in list(head):
                if extra.get("material")=="kit_gold":
                    head.remove(extra)
                elif extra.get("material")=="kit_curl":
                    extra.set("radii","11.5 11 5.8")
                    extra.set("sink","-2.2")
        else:
            for extra in list(head):
                if extra.get("material")=="otto_hair" and extra.get("at") in (".299","0.299"):
                    head.remove(extra)
        node(head,"round-glasses",frame=f"{prefix}_ink")
        scale_dimensions(head,"length","radius","overlap")
        for detail in head.iter():
            if detail is head:
                continue
            scale_dimensions(detail,"pos","radii","sink")
            if detail.tag != "lower-face":
                scale_dimensions(detail,"radius")
        if prefix == "otto":
            collar = base.find(".//hub[@name='ribcage']")
            for accent in list(collar):
                if accent.get("material")=="otto_gold" and accent.tag=="ellipsoid":
                    collar.remove(accent)
            node(collar,"ellipsoid",on="0 0",at=".59",sink="-.25",radii=(2.0,1.3,9.0),
                 material="otto_ink",unlit=1)
        write(base,name+".blk")

def portrait(name, actor, face, background, side=False):
    s=lighting()
    s.set("background",rgb(background))
    node(s,"camera",name="Portrait",pos=(4,-113,face+3),look=(0,0,face),fov=37,size=(640,480))
    if side:
        node(s,"camera",name="Profile",pos=(116,-24,face+2),look=(0,0,face),fov=40,size=(640,480))
    figure=node(s,"prefab",source=actor,name=name,pos=(0,0,0),rot=(0,0,-3))
    if name=="gates-feed":
        clip=node(s,"clip",name="VideoFeed")
        for t,yaw,pitch in ((0,-5,0),(2.6,4,-3),(5.2,-2,3),(8,1,0)):
            key=node(clip,"key",t=t)
            node(key,"joint",target="head",rot=(pitch,0,yaw))
        node(figure,"layer",clip="VideoFeed",end=8)
    write(s,name+".blks")

def swoop(p,name,pos,rot,size,height,c):
    x,y,z=pos
    return box(p,name,(x,y,z),(size,2,height),c,plain=True,shadow=False,rot=(0,rot,0))

def floor(p):
    box(p,"Studio floor",(0,0,-6),(2800,1600,12),SHADE,shadow=False)
    for x in range(-400,401,50):
        box(p,f"Inlaid seam x{x}",(x,0,.03),(.4,730,.06),BLUE,plain=True,shadow=False)
    for y in range(-350,351,50):
        box(p,f"Inlaid seam y{y}",(0,y,.07),(800,.4,.06),BLUE,plain=True,shadow=False)

def desk(p,name,at,w,d,h,top=GOLD):
    g=group(p,name,at)
    for x in (-w/2+6,w/2-6):
        for y in (-d/2+6,d/2-6):
            box(g,f"Squared steel leg {x} {y}",(x,y,(h-5)/2),(6,6,h-5),INK)
    box(g,"Apron",(0,0,h-8),(w-10,d-10,9),PLUM)
    box(g,"Countertop",(0,0,h-2.5),(w,d,5),top)
    return g

def keys(p,position,w,d,c=PAPER,count=12):
    g=group(p,"Keyboard",position)
    box(g,"Keyboard tray",(0,0,1.8),(w,d,3.6),c)
    for y in (-d*.28,-d*.05,d*.18):
        for i in range(count):
            x=(i-(count-1)/2)*w*.83/count
            box(g,f"Cap {y} {i}",(x,y,4.1),(w*.66/count,d*.13,1),INK)
    box(g,"Space bar",(0,-d*.40,4.1),(w*.42,d*.10,1),INK)

def crt(p,position,compact=False):
    g=group(p,"Compact Macintosh" if compact else "PC monochrome monitor",position)
    w,d,h=(47,31,52) if compact else (50,35,36)
    face=-d/2
    box(g,"Case feet",(0,1,1),(w*.83,d*.78,2),INK)
    box(g,"Moulded CRT housing",(0,0,h/2+3),(w,d,h+2),PAPER)
    box(g,"Front face",(0,face-.7,h/2+3),(w*.98,1.4,h*.98),CREAM)
    z=h*.64 if compact else h*.54
    box(g,"Inset bezel",(0,face-1.6,z),(w*.79,.42,h*.58 if compact else h*.80),INK,plain=True)
    box(g,"CRT glass",(0,face-1.86,z),(w*.69,.09,h*.49 if compact else h*.69),BLUE if compact else DEEP_TEAL,plain=True,shadow=False)
    if compact:
        box(g,"Disk drive slot",(10,face-1.48,10),(19,.14,1.2),INK,plain=True,shadow=False)
        box(g,"Drive indicator",(19,face-1.49,8),(2,.16,1.1),AMBER,plain=True,shadow=False)
        box(g,"Menu bar",(0,face-1.92,z+10.5),(w*.68,.03,2.1),CREAM,plain=True,shadow=False)
        for i in range(2):
            box(g,f"Window border {i}",(i*10-5,face-1.96-i*.02,z+i*3-2),(17,.04,13),INK,plain=True,shadow=False)
            box(g,f"Window {i}",(i*10-5,face-2.01-i*.02,z+i*3-2),(16.4,.03,12.4),CREAM,plain=True,shadow=False)
            box(g,f"Title bar {i}",(i*10-5,face-2.05-i*.02,z+i*3+2),(16,.03,1.3),BLUE,plain=True,shadow=False)
    else:
        for i,w0 in enumerate((16,21,8,15,12)):
            box(g,f"Phosphor row {i}",(-14+w0/2,face-1.93,z+8-3.1*i),(w0,.09,.75),TEAL,plain=True,shadow=False)
    return g

def altair(p,position,rot=(0,0,0)):
    g=group(p,"Altair-style microcomputer",position,rot)
    box(g,"Ventilated metal housing",(0,1,11),(64,44,22),BLUE)
    box(g,"Dark faceplate",(0,-21.5,11),(63,1.0,20),INK)
    box(g,"Faceplate top stripe",(0,-22.12,19),(59,.27,2),BLUE,plain=True,shadow=False)
    for i in range(12):
        x=(i-5.5)*4.65
        box(g,f"Status lamp {i}",(x,-22.17,14),(1.72,.35,1.3),AMBER if i%4 in (0,3) else "906659",plain=True,shadow=False)
        box(g,f"Switch {i}",(x,-22.2,7),(1.22,.55,2.4),CREAM,plain=True)
        box(g,f"Cooling fin {i}",(x,7,22.07),(1.65,20,.13),INK,plain=True,shadow=False)

s=lighting()
camera(s,"Stage",(133,-505,208),(0,43,96),(111,-484,193),(3,45,91),28,28)
camera(s,"Workbench",(103,-173,177),(0,43,103),(77,-157,162),(0,42,99),29,28)
camera(s,"BoardOverhead",(-66,-20,242),(0,41,85),(-39,1,207),(2,43,84),30,29)
camera(s,"Doorway",(-260,-441,172),(-31,46,99),(-164,-379,160),(-5,47,94),28,27)
floor(s)
box(s,"Back wall",(0,155,126),(736,10,252),PLUM,shadow=False)
for x in range(-340,350,34):
    box(s,f"Vertical wall join {x}",(x,149.8,123),(.7,.19,241),SHADE,plain=True,shadow=False)
box(s,"Left wall",(-365,-17.5,125),(10,335,250),SHADE,shadow=False)
box(s,"Back kickboard",(0,148,5),(720,4,10),INK,shadow=False)
box(s,"Entry-side door jamb",(-223,-96,124),(11,16,248),INK)
box(s,"Pegboard",(20,145,145),(212,5,85),"56516A")
for y in range(113,184,8):
    for x in range(-74,122,10):
        box(s,f"Peg hole {x},{y}",(x,142.38,y),(.8,.22,.85),INK,plain=True,shadow=False)
for x,span in ((-54,29),(-36,22),(-12,33),(21,19),(40,27),(68,36),(96,18)):
    box(s,f"Hung handle {x}",(x,140,146-span/2),(2.6,3.5,span),GOLD if x < 40 else TEAL,plain=True)
    box(s,f"Hung hook {x}",(x,140,149),(6.1,3.5,7.7),PAPER)
box(s,"Fluorescent trough",(1,101,198),(166,14,5),BLUE)
box(s,"Lit tube",(1,101,195.2),(151,6,.47),AMBER,plain=True,shadow=False)
node(s,"light",pos=(1,94,189),intensity=1.18,color=rgb(AMBER),castShadows=1)
desk(s,"Workbench",(0,44,0),208,92,83,AMBER)
g=group(s,"Apple I-inspired exposed board",(4,44,83),(0,0,-11))
box(g,"Green printed board",(0,0,1),(73,49,2),DEEP_TEAL,plain=True)
for axis in (-18,-9,0,9,18):
    box(g,f"Printed trace {axis}",(0,axis,2.04),(56,.55,.08),TEAL,plain=True,shadow=False)
for y in (-17,-6,5,16):
    for x in (-25,-15,15,25):
        box(g,f"DIP chip {x} {y}",(x,y,3.31),(6.5,7.5,2.6),INK)
        for a in (-1,1):
            box(g,f"Leg strip {x} {y} {a}",(x+a*3.8,y,2.43),(1.35,6.8,.72),PAPER)
box(g,"Processor",(0,2,4.7),(15,19,5.3),INK)
box(g,"Processor ceramic lid",(0,2,7.38),(10,12,.14),GOLD,plain=True,shadow=False)
box(g,"Edge connector",(0,-23,2.53),(43,3.6,1),GOLD)
for x in range(-19,20,3):
    box(g,f"Gold finger {x}",(x,-23,3.07),(1.3,3.5,.15),PAPER,plain=True,shadow=False)
keys(s,(-49,15,83),45,17,count=10)
box(s,"Binder on bench",(72,49,84),(34,22,2),BLUE,rot=(0,0,16))
box(s,"Paper label on binder",(72,49,85.04),(14,7,.08),CREAM,plain=True,shadow=False,rot=(0,0,16))
for x,d,h in ((-145,37,29),(127,38,32),(160,40,49)):
    box(s,f"Storage crate {x}",(x,116,h/2),(33,d,h),BLUE)
    box(s,f"Crate handle {x}",(x,116-d/2-.2,h-7),(12,.3,2),INK,plain=True,shadow=False)
write(s,"garage.blks")

s=lighting()
camera(s,"Altair",(-234,-397,151),(-95,8,93),(-212,-380,142),(-98,8,89),26,25)
camera(s,"PC",(244,-394,160),(101,9,99),(223,-382,150),(101,9,94),26,25)
camera(s,"AltairDetail",(-171,-105,107),(-103,-7,91),(-154,-95,103),(-105,-8,91),34,32)
camera(s,"PCDetail",(199,-176,145),(100,-4,105),(171,-164,135),(102,-5,103),32,36)
camera(s,"Stage",(0,-505,177),(0,24,94),(11,-480,166),(0,22,90),28,28)
floor(s)
box(s,"Workshop wall",(0,189,136),(710,10,272),PLUM,shadow=False)
for x in range(-360,380,30):
    box(s,f"Wall channel {x}",(x,183.9,136),(2.5,.2,267),SHADE,plain=True,shadow=False)
for x,col in ((-109,AMBER),(109,TEAL)):
    box(s,f"Set light strip {x}",(x,137,168),(135,5,3),col,plain=True)
    node(s,"light",pos=(x,126,161),intensity=.96,color=rgb(col),castShadows=0)
for i in range(7):
    box(s,f"Centre divider fin {i}",(0,119+i*10,111),(4.5,3,222),BLUE,shadow=False)
desk(s,"Homebrew worktable",(-108,4,0),157,75,79,AMBER)
desk(s,"IBM mock showroom",(108,-2,0),157,92,79,"7D9DB1")
altair(s,(-105,10,79))
box(s,"Altair manual",(-148,2,80),(18,24,2),CREAM,rot=(0,0,13))
box(s,"Spare device",(-59,14,86),(20,21,14),SHADE)
write_pc5150(OUT / "pc5150.blk")
node(s,"prefab",name="IBM Personal Computer 5150",
     source="../scenes/infographics/jobs-gates/sets/pc5150",pos=(101,14,79))
node(s,"light",pos=(138,-49,173),intensity=.54,color=rgb(GOLD),castShadows=1)
write(s,"terminal.blks")

s=lighting()
camera(s,"Stage",(-112,-452,163),(0,9,91),(-87,-421,151),(0,9,88),25,25)
camera(s,"Detail",(71,-359,159),(0,0,119),(54,-325,148),(0,0,115),20,20)
camera(s,"Reveal",(-100,-285,85),(2,9,96),(-73,-252,91),(1,8,98),26,24)
camera(s,"Screen",(37,-166,139),(1,-2,104),(26,-151,131),(0,-3,104),22,20)
floor(s)
box(s,"Backdrop",(0,204,154),(738,6,308),SHADE,plain=True,shadow=False)
for i,x in enumerate((-232,-156,161,237)):
    swoop(s,f"Upright blade {i}",(x,196,98),21 if x<0 else -21,28,149,PLUM if i%2 else BLUE)
    swoop(s,f"Trim inlay {i}",(x-12,194.65,97),21 if x<0 else -21,1.5,142,AMBER if x<0 else TEAL)
disk(s,"Plinth base",(0,12,4),88,8,INK)
disk(s,"Plinth inset stripe",(0,12,9),83,2,AMBER,plain=True)
disk(s,"Plinth riser",(0,12,37),82,54,PLUM)
disk(s,"Display platter",(0,12,66),87,4,BLUE)
crt(s,(0,14,68),True)
keys(s,(0,-30,68),52,18,c=CREAM,count=11)
g=group(s,"One-button mouse",(42,-29,68),(0,0,-10))
box(g,"Mouse case",(0,0,2.5),(9,14,5),PAPER)
box(g,"Mouse button",(0,1.5,5.1),(8,5,.25),CREAM)
node(s,"light",pos=(-24,-30,167),intensity=1.1,color=rgb(GOLD),castShadows=1)
write(s,"mac.blks")

s=lighting()
camera(s,"Stage",(0,-625,174),(0,43,130),(0,-586,162),(0,43,127),27,27)
camera(s,"AudienceAisle",(-39,-520,104),(-20,36,125),(-29,-445,123),(-18,37,126),30,29)
camera(s,"Dais",(-163,-222,138),(-104,38,137),(-140,-202,141),(-104,37,138),35,33)
camera(s,"VideoWall",(18,-497,150),(45,72,140),(22,-450,146),(45,72,140),27,27)
camera(s,"StageReverse",(-158,100,168),(-84,-100,87),(-139,86,162),(-82,-106,85),48,46)
floor(s)
box(s,"Cyclorama",(0,126,147),(760,6,294),INK,plain=True,shadow=False)
for i,x in enumerate((-350,-301,-254,-216,216,254,301,350)):
    box(s,f"Side wing {i}",(x,118,124),(23,11,245),BLUE if i in (2,5) else PLUM)
    box(s,f"Wing light {i}",(x,111.99,124),(1.4,.45,210),TEAL if i in (3,4) else BLUE,plain=True,shadow=False)
box(s,"Upper stage",(0,29,14),(531,156,28),PLUM)
box(s,"Middle stair",(0,-58,8.5),(420,18,17),BLUE)
box(s,"Lower stair",(0,-74.5,4.5),(385,15,9),SHADE)
box(s,"Stage neon strip",(0,-50,20),(529,1,1.2),TEAL,plain=True,shadow=False)
box(s,"Video wall stand",(64,74,45.25),(17,24,34.5),INK)
box(s,"Video wall outer frame",(64,79,139),(220,13,153),BLUE)
box(s,"Video wall recess",(64,72.3,139),(207,.35,141),INK,plain=True)
box(s,"Video wall display",(64,72.08,139),(198,.06,132),"273D60",plain=True,shadow=False)
for i in range(21):
    box(s,f"Scan line {i}",(64,72.03,76+i*6),(194,.035,.43),BLUE,plain=True,shadow=False)
for x in (-231,-175,167,228):
    g=group(s,f"Stage spot {x}",(x,27,28))
    box(g,"Luminaire footing",(0,0,2),(22,18,4),INK)
    box(g,"Luminaire case",(0,0,8),(16,14,8),SHADE,rot=(19,0,0))
    box(g,"Luminaire aperture",(0,-6.9,10),(13,1.2,4),TEAL,plain=True,shadow=False,rot=(19,0,0))
g=group(s,"Lectern",(-105,10,28))
box(g,"Footplate",(0,0,2),(39,25,4),INK)
box(g,"Stand",(0,0,47),(29,19,88),BLUE)
box(g,"Front shadow",(0,-9.62,46),(23,.2,67),PLUM,plain=True,shadow=False)
box(g,"Top shell",(0,1,92),(43,27,6),SHADE,rot=(11,0,0))
box(g,"Notes",(0,-1.7,95.3),(25,12,.3),CREAM,plain=True,shadow=False,rot=(11,0,0))
box(g,"Mic stem",(13,1.3,103),(1.2,1.2,17),INK,rot=(16,0,0))
box(g,"Mic capsule",(13,-1,111.2),(2.2,6,2.4),INK)
node(s,"light",pos=(-128,-25,192),intensity=.97,color=rgb(GOLD),castShadows=1)

present = node(s,"pose",name="Present")
node(present,"joint",target="left_forearm",rot=(-33,0,0))
node(present,"joint",target="right_forearm",rot=(-47,0,0))
node(present,"joint",target="head",rot=(-2,0,-12))
clip = node(s,"clip",name="Glance")
for t,pitch,yaw in ((0,-3,-9),(2.5,-4,1),(3.8,7,23),(5.6,6,18),(8,-3,-6)):
    key = node(clip,"key",t=t)
    node(key,"joint",target="head",rot=(pitch,0,yaw))
actor_variants()
relative = "../scenes/infographics/jobs-gates/sets/"
portrait("jobs-portrait",relative+"presenter",171,"212A50",True)
portrait("gates-portrait",relative+"gates",165,"212A50",True)
portrait("gates-feed",relative+"gates",165,"273D60")
presenter=node(s,"prefab",source="../scenes/infographics/jobs-gates/sets/presenter",name="Stage presenter",pos=(-105,51,28),rot=(0,0,-7),scale=(.87,.87,.87),pose="Present")
node(presenter,"layer",clip="Glance",end=8)
for i,(y,n) in enumerate(((-162,13),(-209,15),(-261,16))):
    for j in range(n):
        x=(j-(n-1)/2)*28+(i%2)*10
        g=group(s,f"Audience seat {i}-{j}",(x,y,0))
        box(g,"Padded back",(0,-6,21),(17,5,42),INK)
        orb(g,"Silhouette torso",(0,1,34+(j%3)),8,INK,True,False,(1,0.65,1.26))
        orb(g,"Silhouette head",(0,1,47+(j%3)),6.1,PLUM if j%4 else BLUE,True,False)
write(s,"boston.blks")
for child in list(s):
    if child.get("name")=="Video wall display" or child.get("name","").startswith("Scan line "):
        s.remove(child)
node(s,"screen",name="Video wall display",pos=(64,72.02,139),rot=(90,0,0),
     size=(198,132,.13),radius=1.2,scene="gates-feed.blks",camera="Portrait",resolution=(720,480))
write(s,"boston-live.blks")
