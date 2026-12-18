"""Original editorial model of a dual-drive IBM 5150 with 5151 and 83-key keyboard."""
from math import cos, sin, tau
from pathlib import Path
from xml.etree import ElementTree as E

CASE = "D9C7A9"
CAP = "E7DEC8"
RIM = "B09E81"
SHADE = "746653"
INK = "1B211F"
DARK = "343A38"
SAND = "AD9D7E"
GLASS = "183C30"
GREEN = "97E4A1"
MUTED_GREEN = "6CA781"
DIM_GREEN = "4B6752"
BLUE = "143E5B"
RUBY = "DA5842"


def vec(items):
    return " ".join(f"{n:.5g}" for n in items)


def node(parent, tag, **attrs):
    return E.SubElement(parent,tag,{k:vec(v) if isinstance(v,(tuple,list)) else str(v) for k,v in attrs.items()})


def color(value):
    return vec(int(value[i:i+2],16)/255 for i in (0,2,4))


def group(parent,name,pos=(0,0,0)):
    return node(parent,"group",name=name,pos=pos)


def box(parent,name,pos,size,tint,*,plain=False,shadows=True,tilt=None):
    item=node(parent,"box",name=name,pos=pos,size=size,color=color(tint),unlit=int(plain),
              castShadow=int(shadows),shininess=0)
    if tilt is not None:
        item.set("rot",vec(tilt))
    return item


def octagon(w,h,r,z=0):
    x=w/2
    b=z-h/2
    t=z+h/2
    return ((-x+r,b),(x-r,b),(x,b+r),(x,t-r),(x-r,t),(-x+r,t),(-x,t-r),(-x,b+r))


def profile_shell(parent,name,sections,tint,*,plain=False,shadows=True,cap=True):
    points=[(x,y,z) for y,w,h,r,center in sections for x,z in octagon(w,h,r,center)]
    faces=[]
    if cap:
        faces.extend([tuple(range(8)),tuple(range(len(points)-1,len(points)-9,-1))])
    for n in range(len(sections)-1):
        for i in range(8):
            a=8*n+i
            b=8*n+(i+1)%8
            faces.append((b,a,a+8,b+8))
    return node(parent,"mesh",name=name,v=vec(n for p in points for n in p),
                f=", ".join(" ".join(map(str,f)) for f in faces),color=color(tint),
                unlit=int(plain),castShadow=int(shadows),shininess=0)


def panel_text(parent,label,x,z,y,pitch,tint):
    letters={
        "I":("111","010","010","010","111"),
        "B":("110","101","110","101","110"),
        "M":("10001","11011","10101","10001","10001"),
        "A":("010","101","111","101","101"),
    }
    origin=x
    for ch in label:
        rows=letters[ch]
        for j,row in enumerate(rows):
            i=0
            while i<len(row):
                if row[i]=="0":
                    i+=1
                    continue
                end=i+1
                while end<len(row) and row[end]=="1":
                    end+=1
                n=end-i
                box(parent,"Badge stroke",(origin+(i+(n-1)/2)*pitch,y,z-j*pitch),
                    (n*pitch*.83,.065,pitch*.68),tint,plain=True,shadows=False)
                i=end
        origin+=(len(rows[0])+1)*pitch


def chassis(parent):
    g=group(parent,"IBM 5150 system unit")
    box(g,"Stamped underside",(0,2,2.4),(65.2,58,4.2),DARK)
    for x in (-29,29):
        for y in (-24,25):
            box(g,f"Rubber foot {x} {y}",(x,y,.6),(6.1,5,1.2),INK)
    profile_shell(g,"Folded steel housing",[
        (-26.5,65,16.9,.8,11.25),(-25.5,67.1,18.3,1.2,11.3),
        (29,67.1,18.3,1.2,11.3),(30.0,65.6,17.4,.85,11.1)],CASE)
    profile_shell(g,"Moulded surround",[
        (-31,65.5,17.5,1.1,11.1),(-30.4,67.6,18.6,1.4,11.2),
        (-26.6,67.6,18.8,1.4,11.2),(-25.9,65,17.1,1.1,11.1)],CAP)
    profile_shell(g,"Bezel undercut",[
        (-31.45,64,15.1,.78,11),(-30.96,63.8,14.9,.74,11)],RIM)
    box(g,"Drive bay recess",(10,-31.72,11.3),(42.7,.58,11.3),DARK)
    box(g,"Front badge rail",(-21.75,-31.61,15.12),(18.7,.33,3.98),BLUE,plain=True)
    panel_text(g,"IBM",-28.5,16.5,-31.85,.59,CAP)
    for i,w in enumerate((5.5,4.65)):
        box(g,f"Badge fine legend {i}",(-18.05,-31.86,15.6-i*.9),(w,.07,.29),CAP,plain=True,shadows=False)
    for i in range(12):
        box(g,f"Front cooling slit {i}",(-29.5+i*1.52,-31.51,8),(0.55,.18,4.2),SHADE,plain=True,shadows=False)
    for i,x in enumerate((-.4,20.55)):
        box(g,f"Tandon {i+1} body",(x,-32.04,11.2),(20.2,.7,10.6),DARK)
        box(g,f"Tandon {i+1} bezel",(x,-32.45,11.65),(18.35,.17,7.88),INK,plain=True)
        box(g,f"Tandon {i+1} slot guide",(x,-32.59,13.50),(17.2,.12,1.4),SHADE,plain=True,shadows=False)
        box(g,f"Tandon {i+1} slot",(x,-32.67,13.48),(15.8,.046,.68),"080C0C",plain=True,shadows=False)
        box(g,f"Tandon {i+1} hinged door",(x+.9,-32.80,10.68),(11.3,.24,2.6),"555855")
        box(g,f"Tandon {i+1} door rim",(x+.9,-32.97,11.9),(11,.16,.3),SAND,plain=True,shadows=False)
        box(g,f"Tandon {i+1} status light",(x-7.5,-32.57,8.35),(.8,.16,.58),
            RUBY if i==0 else "764639",plain=True,shadows=False)
    for i in range(14):
        box(g,f"Power supply air slots {i}",(33.58,5.75+i*1.23,9.3),(.22,.6,6),SHADE,plain=True,shadows=False)
    box(g,"Power rocker cutout",(33.69,23,10.5),(.34,4.9,8.2),DARK)
    box(g,"Red side power rocker",(34.03,23,10.7),(.72,3.5,6.1),RUBY)


def monitor(parent):
    g=group(parent,"IBM 5151 monochrome display",(0,4.4,20.42))
    box(g,"Foot and riser",(0,1.65,1.8),(32.4,28.6,3.6),RIM)
    profile_shell(g,"Tapered CRT shell",[
        (-23.3,52.4,37.1,2.7,23.1),(-21.5,53.5,39.4,3.2,23.3),
        (9,46.6,34.4,2.5,22.7),(27,37.2,28.1,2.2,21.3),
        (29,34.4,25.9,2,21.3)],CASE)
    profile_shell(g,"Rounded front moulding",[
        (-24.63,49.5,35,2.25,22.64),(-24.13,52.5,37.8,2.6,23.1),
        (-23.1,52.5,37.8,2.6,23.1)],CAP)
    for i in range(11):
        y=-3.6+2.35*i
        for sign in (-1,1):
            box(g,f"Top shell vent {sign}/{i}",(sign*12.7,y,42.01-(y+5)*.11),
                (5.7,.63,.1),RIM,plain=True,shadows=False,tilt=(-6.3,0,0))
    profile_shell(g,"Deep monitor surround",[
        (-25.08,42.5,29.3,3.88,24.25),(-24.59,41.65,28.4,3.5,24.25)],RIM)
    profile_shell(g,"Inner screen shroud",[
        (-25.32,38.85,26.1,3.1,24.25),(-25.03,40.5,27.7,3.7,24.25)],INK,plain=True)
    profile_shell(g,"Shallow-bulge green phosphor",[
        (-26.04,33.5,21.8,2.8,24.29),(-25.38,36.8,24.4,3.4,24.25)],GLASS,plain=True,shadows=False)
    for j in range(11):
        box(g,f"Faint horizontal phosphor line {j}",(0,-26.097,15.4+j*1.68),(31.5,.07,.12),
            "225140",plain=True,shadows=False)
    for j,parts in enumerate(((8,3,7,3),(10,4,4),(4,7,3,4),(9,5),(2,2,2))):
        x=-13.6
        for i,width in enumerate(parts):
            w=.83*width
            box(g,f"Terminal reading {j}.{i}",(x+w/2,-26.18,30.2-j*2.15),(w,.08,.51),
                GREEN if j in (0,4) else MUTED_GREEN,plain=True,shadows=False)
            x+=w+1.15
    box(g,"Block cursor",(-3.55,-26.19,21.60),(1.24,.095,.85),GREEN,plain=True,shadows=False)
    box(g,"Bottom monitor model tag",(-19,-24.86,6.97),(8,.16,2),BLUE,plain=True,shadows=False)
    panel_text(g,"IBM",-22.2,7.62,-24.98,.33,CAP)
    box(g,"Display status LED",(15.2,-25.03,7.3),(1.24,.35,.74),GREEN,plain=True,shadows=False)
    for x in (19.9,23):
        profile_shell(g,f"Analog knob {x}",[(-26.1,2.2,2.2,.65,7.3),
                                           (-24.8,2.38,2.38,.73,7.3)],DARK).set("pos",vec((x,0,0)))
        box(g,f"Contrast mark {x}",(x,-26.15,7.78),(.2,.07,.51),CAP,plain=True,shadows=False)


def keyboard(parent):
    g=group(parent,"IBM Model F 83-key keyboard",(0,-42.8,.08))
    profile_shell(g,"Front-to-back wedge enclosure",[
        (-12.7,61.3,1.8,0.65,1.42),(-11.5,62.4,2.4,.75,1.54),
        (8.5,62.4,4.9,.78,2.77),(10.1,59.7,4.5,.78,2.61)],CASE)
    box(g,"Recessed plate",(0,.1,3.5),(58.5,17.3,.68),DARK,tilt=(6.1,0,0))

    def key(x,y,w,d,label,modifier=False):
        z=3.63+(y+8)*.111
        tint="A4977B" if modifier else "DBD5C2"
        profile_shell(g,label,[(-d/2,w*.9,1.32,.23,0),(d/2,w,1.33,.23,.08)],tint
                    ).set("pos",vec((x,y,z+1.04)))
        box(g,label+" legend",(x-w*.25,y+.11,z+1.75),(min(.64,w*.4),.23,.09),BLUE,
            plain=True,shadows=False)

    for row,y in enumerate((-6.88,-3.67,-.46,2.75,5.96)):
        for col,x in enumerate((-27.1,-24.04)):
            key(x,y,2.72,2.72,f"F{row*2+col+1}",True)
        sizes=((3.75,17.42,3.34,3.47,3.17),(4.1,2.61,2.61,2.61,2.61,2.61,2.61,2.61,2.61,2.61,2.61,5.2),
               (3.1,2.66,2.66,2.66,2.66,2.66,2.66,2.66,2.66,2.66,2.66,2.66,3.1),
               (4.25,2.46,2.46,2.46,2.46,2.46,2.46,2.46,2.46,2.46,2.46,2.46,2.46,3.45),
               (2.43,2.43,2.43,2.43,2.43,2.43,2.43,2.43,2.43,2.43,2.43,2.43,2.43,3.36))[row]
        start=-19.73
        for j,w in enumerate(sizes):
            key(start+w/2,y,w-.22,2.72,f"Type row {row} cap {j}",j==0 or j==len(sizes)-1)
            start+=w
        for j,x in enumerate((19.14,22.10,25.06,28.02)):
            if (row,j) not in ((0,1),(2,3)):
                key(x,y,2.71,2.72,f"Numeric {row}.{j}",j==3 or row==4)
    for i in range(3):
        box(g,f"Keyboard readout {i}",(20.3+i*2.35,8.6,5.34),(1.29,.43,.13),DIM_GREEN if i else MUTED_GREEN,plain=True,shadows=False)
    for i in range(27):
        t=i/26
        a=tau*4*t
        x=-22-1.6*t+.66*cos(a)
        y=10.6+10.2*t
        z=.80+.50*sin(a)
        box(g,f"Coiled cable segment {i}",(x,y,z),(.46,.79,.43),INK,shadows=False)


def write(destination):
    asset=E.Element("prefab",{"up":"z","front":"-y"})
    chassis(asset)
    monitor(asset)
    keyboard(asset)
    E.indent(asset,space="  ")
    Path(destination).write_text(E.tostring(asset,encoding="unicode")+"\n")

if __name__=="__main__":
    write(Path(__file__).with_suffix(".blk"))
