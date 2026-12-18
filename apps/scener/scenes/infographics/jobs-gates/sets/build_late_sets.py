#!/usr/bin/env python3
"""Build original boardroom and workstation miniatures for the episode."""
from pathlib import Path
import xml.etree.ElementTree as ET

OUT = Path(__file__).parent
INK = ".0667 .0902 .1961"
EDGE = ".185 .245 .392"
TEAL = ".3647 .8863 .7725"
AMBER = "1 .7137 .3608"
PAPER = "1 .949 .855"
WOOD = ".286 .162 .141"


def vector(items):
    return " ".join(f"{n:g}" for n in items)


def elt(p, key, **attrs):
    return ET.SubElement(p, key, {k: vector(v) if isinstance(v, tuple) else str(v) for k, v in attrs.items()})


def box(p, name, pos, size, color, *, emit=False, shadow=True, **kwargs):
    elt(p, "box", name=name, pos=pos, size=size, color=color, unlit=int(emit), castShadow=int(shadow), **kwargs)


def camera(p, name, pos, look, fov, finish, finish_look=None):
    k = elt(p, "camera", name=name, pos=pos, look=look, fov=fov, size=(1920,1080))
    elt(k,"key",t=0)
    elt(k,"key",t=8,pos=finish,look=finish_look or look,fov=fov,ease=1)


def scene():
    return ET.Element("scene", up="z", duration="9", ambient=".40 .42 .60", background=INK)


def save(root, name):
    ET.indent(root, space="  ")
    (OUT/f"{name}.blks").write_text(ET.tostring(root, encoding="unicode")+"\n")


def interior(p):
    box(p,"Carpet and slab",(0,0,-6),(960,1100,12),".14 .18 .27",shadow=False)
    box(p,"Ceiling",(0,0,296),(960,1100,12),INK,shadow=False)
    box(p,"Rear partition",(0,315,145),(754,12,290),EDGE,shadow=False)
    box(p,"East partition",(383,-120.5,145),(12,859,290),INK,shadow=False)
    box(p,"West partition",(-383,-120.5,145),(12,859,290),INK,shadow=False)
    box(p,"Rear baseboard left",(-270,306.5,5),(212,5,10),INK,shadow=False)
    box(p,"Rear baseboard right",(155.5,306.5,5),(441,5,10),INK,shadow=False)


def boardroom():
    p=scene()
    interior(p)
    camera(p,"Power",(-89,-395,143),(19,83,104),36,(-57,-318,131),(12,100,107))
    camera(p,"EmptyChair",(185,20,184),(-3,218,101),32,(155,49,163),(-7,216,99))
    box(p,"Long walnut tabletop",(0,-16,88),(171,343,9),WOOD)
    box(p,"Table inset",(0,-16,92.65),(146,319,.3),".369 .225 .183",shadow=False)
    for y in (-130,98):
        box(p,"Table pedestal",(0,y,42),(80,40,84),".17 .121 .16")
    door=elt(p,"group",name="Boardroom door assembly")
    box(door,"Far door casing",(-116,303,131),(98,12,256),INK,shadow=False)
    box(door,"Far door panel",(-116,297,128),(89,5,248),".188 .235 .37",shadow=False)
    box(door,"Light in door jamb",(-78,293,129),(3,2,239),AMBER,emit=True,shadow=False)
    box(door,"Door lever",(-88,292.2,106),(11,5,3),".65 .61 .55")
    box(p,"Window wall panel",(126,301,172),(223,13,181),INK,shadow=False)
    for x in (74,179):
        box(p,"After-hours city glass",(x,292,171),(98,5,161),".239 .331 .467",emit=True,shadow=False)
        for z in range(107,244,11):
            box(p,"Venetian blind",(x,286,z),(104,7,5),EDGE)
    for y in (-141,-23,106):
        if y != 106:
            box(p,"Pendant recess",(0,y,254),(109,36,9),INK)
            box(p,"Pendant luminous panel",(0,y,248),(97,29,2),PAPER,emit=True,shadow=False)
        elt(p,"light",pos=(5,y,231),intensity=1.5 if y==106 else .55,color=AMBER,castShadows=1)
    elt(p,"light",pos=(135,259,173),intensity=.75,color=TEAL,castShadows=0)
    for x,y,zrot in [(0,218,0),(-115,-122,89),(115,-122,-89),(-115,-25,89),(115,-25,-89),(-115,84,89),(115,84,-89)]:
        c=elt(p,"group",name="Head chair" if x==0 else "Director's chair",pos=(x,y,0),rot=(0,0,zrot))
        cushion=".40 .21 .25" if x==0 else ".133 .169 .278"
        box(c,"Seat",(0,0,52),(52,46,8),cushion)
        box(c,"Upright back",(0,21,82),(54,8,64),cushion)
        box(c,"Back seam above lumbar",(0,16.9,82),(40,.3,1),EDGE,shadow=False)
        for dx in (-20,20):
            for dy in (-17,17):
                box(c,"Chair leg",(dx,dy,25),(4,4,50),".20 .23 .32")
            box(c,"Arm post",(dx*1.35,0,61),(3,3,17),EDGE)
            box(c,"Arm rest",(dx*1.35,1,71),(5,32,4),cushion)
    for y in (-122,-25,84,135):
        for x in (-50,50) if y!=135 else (0,):
            box(p,"Agenda on walnut",(x,y,93),(23,33,.4),".65 .62 .59",shadow=False)
            for i in range(4):
                box(p,"Printed agenda line",(x-1,y-7+i*4,93.22),(15 if i<3 else 10,.4,.03),EDGE,shadow=False)
    save(p,"boardroom")


def next_cube():
    p=scene()
    box(p,"Exhibit floor",(0,0,-7),(900,900,14),".102 .14 .226",shadow=False)
    box(p,"Dark stage backdrop",(0,210,158),(790,10,316),INK,shadow=False)
    camera(p,"Reveal",(-182,-252,125),(0,0,94),25,(-143,-219,114),(-4,-2,94))
    camera(p,"Ports",(100,-91,80),(2,-21,94),25,(72,-88,83),(2,-20,96))
    elt(p,"sun",dir=(-.34,.66,-1),intensity=.65,color=".67 .75 1",castShadows=1)
    for x in (-97,97):
        box(p,"Tall stage rib",(x,203,118),(8,4,202),EDGE,shadow=False)
        box(p,"Cold vertical practical",(x,200,118),(2,2,128),TEAL,emit=True,shadow=False)
    elt(p,"light",pos=(114,-3,149),intensity=1.2,color=TEAL,castShadows=1)
    elt(p,"light",pos=(-103,-90,165),intensity=.83,color=AMBER,castShadows=1)
    box(p,"Square exhibition riser",(0,3,36),(118,103,72),".104 .137 .23")
    box(p,"Recessed pedestal trim",(0,-48.7,62),(112,.4,.9),TEAL,emit=True,shadow=False)
    box(p,"Workstation base feet",(0,0,72.7),(39,40,1.4),".113 .126 .158")
    box(p,"Magnesium workstation cube",(0,0,95),(44,44,43.2),".10 .105 .143",shininess=14)
    box(p,"Removable front plate",(0,-22.3,95),(42.5,.7,41.5),".138 .151 .185",shininess=11)
    box(p,"Optical drive slit",(7,-22.68,105),(17,.12,1.45),".025 .032 .056",emit=True,shadow=False)
    box(p,"Drive bezel lip",(7,-22.76,106),(17,.25,.28),".32 .37 .42",shadow=False)
    box(p,"Disk eject light",(16.5,-22.75,102),(.9,.2,.9),TEAL,emit=True,shadow=False)
    box(p,"Inset silver maker badge",(-12,-22.72,84),(10,.25,6),".55 .60 .67",rot=(0,22,0))
    for y in range(-13,15,4):
        box(p,"Side cooling vent",(22.03,y,80),(.1,2.1,8),".035 .047 .066",emit=True,shadow=False)
    box(p,"Surface highlight reveal seam",(-21.7,-22.75,95),(.45,.16,39),".35 .40 .50",shadow=False)
    for x,y in [(-48,-24),(45,-29)]:
        box(p,"Workstation sheet",(x,y,72.11),(15,19,.22),".38 .46 .54",shadow=False)
    save(p,"next")


if __name__=="__main__":
    boardroom()
    next_cube()
