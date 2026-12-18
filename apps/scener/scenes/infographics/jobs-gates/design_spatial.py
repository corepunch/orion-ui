"""Stage story beats as editable .blks dioramas, with camera-projected reel type."""

from pathlib import Path
from xml.etree import ElementTree as ET
from math import cos, sin, tau

HERE = Path(__file__).parent
ACCENTS = ("F5AD61", "51E7CC", "A8A9FF", "FF739C")
POSES = {
    "versus": [(-128, 0), (128, 0)],
    "flow": [(-176, 0), (0, 3), (176, 12)],
    "loop": [(0, 71), (143, -55), (-143, -55)],
    "timeline": [(-172, 0), (0, 3), (172, 12)],
    "contracts": [(-186, 12), (-62, -3), (62, -3), (186, 12)],
    "end": [(-112, 0), (112, 0)],
}
INK, NAVY, STEEL, CREAM = "111732", "1A2442", "3A526E", "FFF2DA"


def node(p, tag, **attrs):
    return ET.SubElement(p, tag, {k: " ".join(map(str, v)) if isinstance(v, (list, tuple)) else str(v)
                                 for k, v in attrs.items()})


def rgb(c):
    return tuple(round(int(c[i:i+2], 16)/255, 4) for i in (0, 2, 4))


def block(p, pos, size, c, *, bevel=0, rot=None, luminous=False, metal=0, name=None):
    kw = dict(pos=pos, color=rgb(c), unlit=int(luminous), castShadow=int(not luminous),
              shininess=34 if metal else 14, metallic=metal)
    if name:
        kw["name"] = name
    if rot:
        kw["rot"] = rot
    if not bevel:
        return node(p, "box", size=size, **kw)
    w, d, h = size
    kw["rot"] = rot or (0, 0, 0)
    # A profile extrudes along local Z; its XY face becomes the stage floor.
    shape = node(p, "shape", closed=1, v=(-w/2,-d/2,w/2,-d/2,w/2,d/2,-w/2,d/2), **kw)
    node(shape, "extrude", amount=h)
    node(shape, "bevel", amount=bevel, bevelSegments=2)
    return shape


def orb(p, pt, r, c, scale=(1,1,1), *, lit=True):
    return node(p, "sphere", pos=pt, radius=r, color=rgb(c), scale=scale,
                rings=10, slices=16, shininess=28, unlit=int(not lit), castShadow=int(lit))


def disk(p, pt, r, h, c, *, lit=True):
    return node(p, "cylinder", pos=pt, radius=r, height=h, sides=48, rot=(90,0,0),
                color=rgb(c), shininess=28, unlit=int(not lit), castShadow=int(lit))


def wire(p, pts, c, *, radius=1.65, arrow=False, period=0, phase=0, bright=True):
    route=node(p, "route", color=rgb(c), radius=radius, arrow=int(arrow), period=period,
               pulseColor=rgb("FFF4CE"), phase=phase, travel=.46, unlit=int(bright),
               castShadow=int(not bright), sanityIgnore=1)
    for pt in pts:
        node(route, "point", pos=tuple(round(x, 3) for x in pt))
    return route


def chip(p, c):
    block(p,(0,0,4),(43,38,8),c,bevel=2,metal=.2)
    block(p,(0,0,8.5),(24,21,2.4),NAVY,bevel=.8,metal=.1)
    block(p,(-5,-4,10),(10,7,.6),c,luminous=True)
    for x in (-17,-10,-3,4,11,18):
        for side in (-1,1):
            block(p,(x,side*23,3),(3.3,9,2.1),"DCC48F",metal=.45)
    for y in (-14,-7,0,7,14):
        for side in (-1,1):
            block(p,(side*25,y,3),(8,3.3,2.1),"DCC48F",metal=.45)


def monitor(p, kind, c):
    if kind=="pc":
        node(p,"prefab",source="../scenes/infographics/jobs-gates/sets/pc5150",name="IBM PC 5150")
        return
    if kind=="terminal":
        chip(p,c)
        return
    if kind=="altair":
        block(p,(0,0,10),(59,42,19),"49618C",bevel=2)
        block(p,(0,-21.5,10),(53,2,15),"161E34")
        for i in range(10):
            block(p,(-22+5*i,-22.6,13),(2.3,.5,1.7),c,luminous=i%3!=1)
            block(p,(-22+5*i,-23,7),(1.2,2,3),"CED4E8",rot=(14,0,0))
        return
    if kind=="apple2":
        block(p,(0,0,8),(60,44,13),"D7B89A",bevel=1.2)
        block(p,(0,-10,11),(54,25,2),"53454D")
        for y in (-17,-13,-9,-5,-1):
            for x in range(-23,25,5):
                block(p,(x,y,13),(4.1,3.3,1.3),"272C3B")
        for i in range(7):
            block(p,(-23+i*7,16,15),(4.5,6,.2),"766665")
        return
    mac=kind in ("mac","alto")
    w,d,h=(47,32,55) if mac else (52,35,34)
    if not mac:
        block(p,(0,0,7),(59,48,13),"AAA59B",bevel=1.5)
        for x in (-15,13):
            block(p,(x,-24,8),(23,1.7,7),"1B2431")
            block(p,(x,-25,8),(16,1,.6),"62778E")
    base=1 if mac else 14
    block(p,(0,0,base+h/2),(w,d,h),"D4BD9D",bevel=2.2)
    block(p,(0,-d/2-1,base+h*.6),(w*.81,2.5,h*.65),"101D2D")
    block(p,(0,-d/2-2.4,base+h*.6),(w*.72,.45,h*.55),"2B4965",luminous=True)
    for j in range(3):
        block(p,(-3-j*2,-d/2-2.7,base+h*.72-j*4),(w*(.47-.08*j),.18,1.5),c,luminous=True)
    if mac:
        block(p,(8,-d/2-.2,base+8),(14,.7,1.2),"2F3842")
    block(p,(0,-35,2.9),(w,18,4.6),"AC9B8C",bevel=1)
    for row in range(4):
        for x in range(-int(w/2)+4,int(w/2)-1,4):
            block(p,(x,-40+row*3.4,5.75),(3.2,2.7,1.1),"353C4D")


def prop(p, kind, c):
    if kind in {"altair","pc","crt","mac","terminal","apple2","alto"}:
        monitor(p,kind,c)
    elif kind in {"crowd","people"}:
        for i,(x,y,sz) in enumerate(((-20,-2,15),(0,9,20),(20,-2,15))):
            shade=c if i==1 else "49A4A7"
            orb(p,(x,y,sz*.64),sz*.69,shade,(1,.72,1.06))
            orb(p,(x,y,sz*1.68),sz*.43,c)
    elif kind in {"code","files","apps"}:
        for i in range(3):
            block(p,(i*4-4,i*4,i*8+5),(49,39,7),c if i==2 else STEEL,bevel=1.3)
        face=25
        for sign in (-1,1):
            x=sign*9
            wire(p,[(x+sign*3,-7,face),(x-sign*4,0,face),(x+sign*3,7,face)],INK,radius=1.25)
        wire(p,[(-2,-8,face),(3,8,face)],INK,radius=1.15)
    elif kind=="cube":
        block(p,(0,0,23),(44,44,45),"263749",bevel=1.5,metal=.28)
        block(p,(5,-22.5,29),(25,1.1,1.3),CREAM)
        block(p,(-15,-22.6,11),(4.5,1.2,4.5),c,luminous=True,rot=(0,35,0))
    elif kind=="disk":
        plate=node(p,"group",pos=(0,0,3.8),rot=(18,0,-12))
        block(plate,(0,0,9),(43,43,9),c,bevel=1.2)
        block(plate,(0,12,14),(28,15,2.2),STEEL,metal=.5,bevel=.5)
        block(plate,(4,12,15),(9,9,1),INK)
        block(plate,(0,-11,14),(33,15,1),CREAM)
        for i in range(3):
            block(plate,(-2,-7-i*4,14.7),(19-i*2,.8,.25),STEEL)
    elif kind=="doc":
        for i in range(3):
            block(p,(i*3-3,i*2,4+i*4),(41,47,3),c if i==0 else CREAM,bevel=.7)
        for i in range(4):
            block(p,(-1,-10+i*6,13.8),(25-(i%2)*7,1.3,.5),STEEL)
        block(p,(13,17,14.5),(8,8,1.2),c,bevel=.5)
    elif kind=="patent":
        for x,y,z,angle in ((-10,3,3,-15),(12,0,6,18)):
            deed=node(p,"group",pos=(x,y,z),rot=(0,0,angle))
            block(deed,(0,0,3),(29,36,3),CREAM,bevel=.6)
            for i in range(4):
                block(deed,(-2,9-i*5,4.8),(16-(i%2)*3,1,.4),STEEL)
            disk(deed,(3,-11,5.1),4.4,1.5,c)
    elif kind=="shares":
        for x,y,h in ((-13,-7,7),(1,4,13),(15,12,17)):
            for j in range(h//2):
                disk(p,(x,y,1.1+2*j),10,1.65,c if j%2==0 else "BA668F")
        block(p,(3,-16,3),(36,12,3),CREAM,bevel=.8,rot=(0,0,10))
        for i in range(3):
            block(p,(-7+i*9,-16,4.8),(4,1.2,.4),"7D557E",rot=(0,0,10))
    elif kind=="web":
        orb(p,(0,0,21),20,"364D98",(1,1,1))
        for angle in (0,60,120):
            node(p,"torus",pos=(0,0,21),rot=(0,0,angle),majorRadius=20.15,minorRadius=.68,
                 majorSegments=32,minorSegments=8,color=rgb(c),unlit=1,castShadow=0)
        node(p,"torus",pos=(0,0,21),rot=(90,0,0),majorRadius=20.15,minorRadius=.73,
             majorSegments=32,minorSegments=8,color=rgb(c),unlit=1,castShadow=0)
    elif kind=="win":
        for i in range(4):
            shade=("FF7895","FFA85A","9EADFF","50DECB")[i]
            block(p,((i%2-.5)*23,(i//2-.5)*23,9+4*i),(21,21,8),shade,bevel=1.7)
    else:
        chip(p,c)


def stage(mode):
    s=ET.Element("scene",up="z",ambient="0.43 0.48 0.62",background=" ".join(map(str,rgb(INK))))
    if mode=="loop":
        eye,look,fov=(58,-480,425),(0,0,20),22.5
    elif mode in ("sheet","desktop"):
        eye,look,fov=(94,-465,230),(0,3,55),20
    else:
        eye,look,fov=(56,-517,306),(0,0,21),23 if mode!="end" else 21
    cam=node(s,"camera",name="Dolly",pos=eye,look=look,fov=fov)
    node(cam,"key",t=0)
    node(cam,"key",t=14,pos=(-eye[0]*.63,eye[1]+24,eye[2]-14),look=look,fov=fov-.3,ease=1)
    # The desktop's upright panels need a more frontal key than the floor diagrams.
    direction, power = ((.24,.88,-.36), .89) if mode=="desktop" else ((-.6,.38,-1), 1.23)
    node(s,"sun",dir=direction,intensity=power,color=(1,.90,.76),castShadows=1)
    node(s,"light",pos=(140,45,190),color=(.42,.65,1),intensity=1.1,castShadows=0)
    floor=block(s,(0,0,-26),(4200,4000,15),"19223A",name="Seamless cyclorama")
    floor.set("castShadow","0")
    floor.set("specular",".09")
    for x in range(-360,361,30):
        block(s,(x,0,-18.48),(.34,580,.04),"28344F",luminous=True)
    for y in range(-285,286,30):
        block(s,(0,y,-18.40),(720,.34,.04),"28344F",luminous=True)
    return s


def plinth(g,c,r=45):
    disk(g,(0,0,-14),r+1,8,NAVY)
    disk(g,(0,0,-7.8),r-.4,4.2,"24334E")
    disk(g,(0,0,-5),r+.2,1.25,c,lit=False)
    disk(g,(0,0,-2.8),r-1.3,3.8,STEEL)
    # The rim emits light, but the deck must participate in the shadowed light pass.
    deck=disk(g,(0,0,-.7),r-4.2,.35,"5A6D8B")
    deck.set("name","Shadow-receiving deck")
    deck.set("castShadow","0")
    deck.set("specular",".16")
    for i in range(12):
        t=tau*i/12
        block(g,((r-5.8)*cos(t),(r-5.8)*sin(t),-.44),(1.2,2,.21),c,luminous=True,
              rot=(0,0,30*i))


def station(s,index,xy,kind,c,r=45):
    x,y=xy
    g=node(s,"group",name=f"Station {index+1}: {kind}",pos=(x,y,0))
    plinth(g,c,r)
    actor=node(g,"group",pos=(0,0,.2),rot=(0,0,-13+index*11))
    if kind not in ("jobs","gates"):
        at=index*.24
        node(actor,"transform-key",t=0,pos=(0,0,9),rot=(0,0,-15),scale=(.84,.84,.84))
        if at:
            node(actor,"transform-key",t=at)
        node(actor,"transform-key",t=at+1.15,pos=(0,0,0),rot=(0,0,0),scale=(1,1,1),ease="outCubic")
    if kind in ("jobs","gates"):
        source="jobs-portrait.blks" if kind=="jobs" else "gates-portrait.blks"
        block(actor,(0,5,45),(92,5,72),c,name="Display frame")
        node(actor,"screen",name="Live character portrait",pos=(0,1.9,45),rot=(90,0,0),size=(86,64,.6),
             scene=source,camera="Portrait",resolution=(720,540))
    else:
        prop(actor,kind,c)
    node(g,"locator",name=f"station{index}",pos=(0,-r-12,-12))
    return g


def ui_stage(s,mode,c,ch):
    if mode=="desktop":
        node(s,"include",src="../../../os-windows.xml")
    s=node(s,"group",name="Spreadsheet stage" if mode=="sheet" else "Desktop stage")

    def panel(x,y,z,w,h,color,th=4):
        return block(s,(x,y,z),(w,th,h),color,metal=.1 if th>1 else 0)

    def decal(name, value, x, y, z, w, h, em=7.6, tint=CREAM, later=None):
        d=node(s,"decal",name=name,text=value,pos=(x,y,z),rot=(90,0,0),size=(w,h),
               font="sans-medium",fontSize=em,align="center",color=rgb(tint),
               resolution=(round(128*w/h),128))
        if later:
            node(d,"variant",at=6,text=later)

    if mode=="sheet":
        panel(0,20,61,237,117,STEEL,8)
        panel(0,15,67,228,104,"233351",2)
        panel(0,14,109,228,18,c,1)
        for j in range(4):
            for i in range(4):
                panel(-81+i*54,13.3,91-j*17,51,14,"3C5677" if j else "51698C",.7)
        panel(27,12.5,57,51,14,"298578",1)
        decal("Spreadsheet title","VISICALC",-76,13.4,109,77,16,em=8.5,tint=INK)
        for label,x in (("UNITS",-27),("PRICE",27),("TOTAL",81)):
            decal(label,label,x,12.85,91,49,13)
        decal("Order row","Orders",-81,12.85,57,49,13)
        decal("Order count","12",-27,12.85,57,49,13)
        decal("Unit price","$25",27,11.9,57,49,13,later="$35")
        decal("Order total","$300",81,12.85,57,49,13,later="$420")
        for x in (-63,63):
            block(s,(x,19,4),(12,18,29),NAVY,bevel=1)
    else:
        back=node(s,"os-window",name="Workspace window",title="Canvas" if ch==6 else "A window",
                  pos=(-31,29,61),width=208,height=112,depth=7,barHeight=16,
                  bodyColor=rgb("DFE2DA"),barColor=rgb("6072A5"),ink=rgb(CREAM))
        for j,w in enumerate((92,71,104,59)):
            block(back,(-84+w/2,-.18,19-13*j),(w,.18,2), "8A9AB3",luminous=True)
        front=node(s,"os-window",name="Document window",title="Files" if ch==6 else "Your documents",
                   pos=(62,-19,42),width=119,height=69,depth=6,barHeight=13,barColor=rgb(c))
        for i,(kind,shade) in enumerate((("doc","FFF2DA"),("disk","65D9CC"),("code","AAADFF"))):
            x=-37+i*37
            mini=node(front,"group",name=f"File icon: {kind}",pos=(x,-.4,-1),
                      scale=(.39,.39,.17),rot=(90,0,0))
            prop(mini,kind,shade)
        node(front,"decal",name="File count",text="3 items",pos=(-28,-.09,-27),rot=(90,0,0),
             size=(49,8),font="sans-medium",fontSize=4.5,align="left",color=rgb("DDE4F0"))
        mover=node(s,"group",name="Pointer track",pos=(-96,26,80))
        node(mover,"transform-key",t=0)
        node(mover,"transform-key",t=2.2,pos=(62,0,-13),ease="inOutCubic")
        node(mover,"transform-key",t=3.0)
        node(mover,"transform-key",t=5.1,pos=(126,-51,-37),ease="inOutCubic")
        node(mover,"transform-key",t=5.45)
        node(mover,"transform-key",t=7.6,pos=(195,-51,-37),ease="inOutCubic")
        node(mover,"os-pointer",scale=(.83,.83,.83))
        for x in (-75,31,96):
            block(s,(x,40 if x<35 else -7,4),(8,14,27),NAVY,bevel=1)



def labels_for(p, sid, labels, start, end, mode, ch):
    from design import add, label, CREAM
    def checked(key):
        gate=f"t >= {start} && t < {end}"
        add(p,"check",name=f"{key}_in_stage_x",value=f"{gate} ? {key}.sx : 640",min=80,max=1200)
        add(p,"check",name=f"{key}_in_stage_y",value=f"{gate} ? {key}.sy : 370",min=146,max=601)
    if mode in ("sheet","desktop"):
        return
    for i, word in enumerate(labels):
        main,_,detail=word.partition("|")
        key=f"{sid}_p{i}"
        add(p,"point",name=key,scene=sid,node=f"station{i}")
        checked(key)
        if mode in ("timeline","contracts"):
            label(p,main,f"{key}.sx",f"{key}.sy-7","label","#"+ACCENTS[i],"center").set("scale",".64")
            label(p,detail,f"{key}.sx",f"{key}.sy+16","tag",CREAM,"center").set("scale",".70")
        else:
            style="label" if mode=="end" else "tag"
            label(p,main,f"{key}.sx",f"{key}.sy","label" if mode=="end" else "body",
                  "#"+ACCENTS[i],"center").set("scale",".68" if style=="label" else ".76")


def build_stage(mode, labels, chapter):
    s=stage(mode)
    if mode in ("desktop","sheet"):
        ui_stage(s,mode,ACCENTS[(chapter-1)%4],chapter)
        return s
    poses=POSES[mode]
    for i,((x,y),word) in enumerate(zip(poses,labels)):
        kind=word.partition("|")[2]
        if mode=="timeline":
            kind=("pc","crt","win")[i]
        elif mode=="contracts":
            kind=("doc","patent","web","shares")[i]
        elif mode=="end":
            kind=("jobs","gates")[i]
        if chapter==4 and word.startswith("Outside parts"):
            kind="chip"
        g=station(s,i,(x,y),kind,ACCENTS[i],39 if mode=="contracts" else 52 if mode=="loop" and not i else 47 if mode=="loop" else 48)
        if mode=="loop":
            g.find("locator").set("pos","0 0 86" if not i else "0 -52 -8")
    if mode=="loop":
        # Arrowheads clear the plinth edge and are visible from the dolly at both ends.
        arcs=[[(47,49,-7),(97,52,-7),(147,24,-7),(149,-7,-7)],
              [(100,-74,-7),(48,-112,-7),(-48,-112,-7),(-100,-74,-7)],
              [(-149,-7,-7),(-147,24,-7),(-97,52,-7),(-47,49,-7)]]
        for i,(start,outgoing,incoming,end) in enumerate(arcs):
            route=wire(s,[start,end],ACCENTS[i],radius=1.65,arrow=True,period=4.5,phase=1.5*i)
            route[0].set("out"," ".join(map(str,outgoing)))
            route[1].set("in"," ".join(map(str,incoming)))
    elif mode in ("flow","timeline"):
        for i,((ax,ay),(bx,by)) in enumerate(zip(poses,poses[1:])):
            wire(s,[(ax+49,ay,-7),(ax+60,ay-14,-7),(bx-63,by-14,-7),(bx-49,by,-7)],
                 ACCENTS[i],radius=1.35,arrow=True,period=4.5,phase=1.5*i)
    elif mode in ("versus","end","contracts"):
        wire(s,[(poses[0][0],18,-11),(poses[-1][0],18,-11)],STEEL,radius=1.35)
    return s


def spatial_diagram(parent,mode,labels,start,end,chapter,index):
    from design import add
    sid=f"spatial{index:02d}"
    s=build_stage(mode,labels,chapter)
    s.set("duration",str(end-start))
    ET.indent(s,space="  ")
    path=HERE/"sets"/f"{sid}.blks"
    path.write_text(ET.tostring(s,encoding="unicode")+"\n")
    # Keep the stage and its projected labels in native 1280px coordinates together.
    native=add(parent,"group",scale=1.5)
    add(native,"scene",id=sid,src=f"sets/{path.name}",camera="Dolly",x=0,y=143,width=1280,height=464,
        time=f"t-{start}",**{"from":start,"to":end})
    labels_for(native,sid,labels,start,end,mode,chapter)
