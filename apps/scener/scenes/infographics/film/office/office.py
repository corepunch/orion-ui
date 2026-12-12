"""Generate the editable office set, staff, performances and shot list for Scener."""
import math
import os
from pathlib import Path
from random import Random
import sys
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
PREFABS = HERE.parents[3] / 'prefabs'
sys.path.insert(0, str(HERE.parent / 'acting'))
import faces

DURATION = 11
ZERO = (0, 0, 0)
INK, STEEL, CREAM, BLUE = '282441', '56537B', 'FFF1D6', '335CAA'


def fmt(v):
    if isinstance(v, (list, tuple)):
        return ' '.join(map(fmt, v))
    return str(round(v, 5)) if isinstance(v, float) else str(v)


def rgb(c):
    return tuple(int(c[i:i+2],16)/255 for i in [0,2,4])


def node(parent, tag, **attrs):
    return ET.SubElement(parent,tag,{k.rstrip('_'):fmt(v) for k,v in attrs.items() if v is not None})


def save(obj, path):
    ET.indent(obj, space='  ')
    path.write_text(ET.tostring(obj,encoding='unicode')+'\n')


def prefab(obj, name):
    (PREFABS/'office').mkdir(exist_ok=True)
    save(obj, PREFABS/'office'/(name+'.blk'))


def place(parent, obj, name, x, y, z=0, angle=0, scale=1):
    return node(parent,'prefab',source='office/'+obj,name=name,pos=(x,y,z),
                rot=(0,0,angle),scale=(scale,)*3 if scale!=1 else None)


def style(c, flat=False, shadow=True):
    attrs = dict(unlit=int(flat),castShadow=int(shadow),shininess=0)
    if isinstance(c,tuple):
        attrs.update(color='1 1 1',gradientFrom=rgb(c[0]),gradientTo=rgb(c[1]),gradientAxis='y')
    else:
        attrs['color']=rgb(c)
    return attrs


def box(p,x,y,z,w,d,h,c,r=0,flat=False,shadow=True,rot=None):
    if r<.4:
        return node(p,'box',pos=(x,y,z),size=(w,d,h),rot=rot,**style(c,flat,shadow))
    obj=node(p,'rect',pos=(x,y,z),size=(w,h),rot=rot or (90,0,0),**style(c,flat,shadow))
    node(obj,'fillet',radius=r,segments=5)
    node(obj,'extrude',amount=d)
    return obj


def oval(p,x,y,z,a,b,c,color,rot=None,flat=False,shadow=True):
    return node(p,'ellipsoid',pos=(x,y,z),radii=(a,b,c),rot=rot,rings=10,slices=16,
                **style(color,flat,shadow))


def rod(p,start,end,r,c,flat=False,shadow=True):
    x,y,z=[b-a for a,b in zip(start,end)]
    length=math.sqrt(x*x+y*y+z*z)
    pos=tuple((a+b)*.5 for a,b in zip(start,end))
    rot=(math.degrees(math.asin(z/length)),0,math.degrees(math.atan2(-x,y)))
    return node(p,'cylinder',pos=pos,radius=r,height=length,rot=rot,sides=16,**style(c,flat,shadow))


def group(p,x,y,z,angle=0):
    return node(p,'group',pos=(x,y,z),rot=(0,0,angle))


def architecture(scene):
    rng=Random(81)
    node(scene,'sun',dir='-.55 -.42 -1',intensity=.77,castShadows=1,color='1 .965 .905')
    for x,y,z in [(0,370,208),(0,990,204)]:
        node(scene,'light',pos=(x,y,z),radius=250,range=530,intensity=.82,
             color='1 .91 .83',castShadows=0)
    shell=node(scene,'group',name='Structure')
    box(shell,0,575,-5,1500,1770,10,'81A3C5',shadow=False)
    box(shell,0,575,269,1500,1770,10,'C1D8EE',flat=True,shadow=False)
    for x in (-755,755):
        box(shell,x,575,132,10,1770,264,'B5D0E6',shadow=False)
    box(shell,0,-315,132,1500,10,264,'A1C2E2',shadow=False)
    box(shell,0,1467,30.25,1500,14,60.5,'ABCDDF',shadow=False)
    box(shell,0,1467,242,1500,14,44,'AEC8DE',flat=True,shadow=False)
    box(shell,0,1459,4,1500,2,8,'52648F',shadow=False)
    box(shell,0,1459,62,1500,16,3,'E7F5FF',shadow=False)
    box(shell,0,1459,218,1500,16,4,'E8F8FF',shadow=False)
    for i in range(-6,7):
        x=i*112
        box(shell,x+56,1463,140,6,10,153,'E0F1F6',flat=True,shadow=False)
        box(shell,x+59.5,1459,140,1,2,152,'9EC5DA',flat=True,shadow=False)
    # Lay-in ceiling and two receding banks of fluorescent diffusers.
    for i in range(-5,6):
        box(shell,i*119,690,263.55,1.1,1510,.9,'B4D0E6',flat=True,shadow=False)
    for y in range(520,1440,112):
        box(shell,0,y,263.41,1450,1.18,.7,'B6CFE3',flat=True,shadow=False)
    for x in (-118,118,-346,346,-574,574):
        for y in (675,899,1123,1347):
            box(shell,x,y,259.8,93,110,7,'89AFC7',flat=True,shadow=False)
            box(shell,x,y,255.7,91,108,1.3,'FFFFF8',flat=True,shadow=False)
    # Outside the glass, three planes of skyline and a pale morning sky.
    sky=node(scene,'group',name='City')
    def plate(x,y,z,w,h,c,r=0):
        b=box(sky,x,y,z,w,.3,h,c,r,True,False)
        return b
    plate(0,2250,205,3450,645,('F7FEFA','71CFF9'))
    for i in range(14):
        plate(rng.randrange(-950,950),2180-i*2,rng.randint(181,270),rng.randint(80,240),8,'CFF2FF',3)
    for layer,(depth,base,hue) in enumerate([(1990,196,'B2E2F3'),(1720,130,'D2EFF5')]):
        x=-1240
        while x<1240:
            w=rng.randint(46,114)
            top=base+rng.randint(-48,54)
            depth-=3
            color=rng.choice([hue,('BEDFEF','DAF5F6')[layer],('A6D8F4','C0E5F0')[layer]])
            plate(x,depth,(top-120)/2,w,top+120,color)
            if rng.random()<.54:
                plate(x,depth-1,top+6,w*.6,12,color)
                if rng.random()<.33: plate(x,depth-2,top+22,2,20,color)
            if rng.random()<.53:
                for j in range(3):
                    plate(x-w*.25+j*w*.24,depth-.5,top-46,4,72,'DFF6FF' if layer else 'C1ECF5')
            x+=w+rng.randint(-5,16)
    # The striped wordmark is built into the fascia, visible from every camera.
    for i in range(8):
        spans=[(-58,-31)] if i in (0,1,6,7) else [(-50,-39)]
        spans += [[(-27,4)],[(-27,9)],[(-20,-10),(0,10)],[(-20,6)],
                  [(-20,6)],[(-20,-10),(0,10)],[(-27,9)],[(-27,4)]][i]
        spans += [[(14,32),(44,62)],[(14,34),(42,62)],[(21,36),(40,55)],
                  [(21,55)],[(21,31),(33,43),(45,55)],[(21,31),(35,41),(45,55)],
                  [(14,31),(37,39),(45,62)],[(14,31),(45,62)]][i]
        for a,b in spans:
            box(shell,(a+b)*.5,1457,255-3.8*i,b-a,2.4,2.23,'215BAB',flat=True,shadow=False)


def part():
    return ET.Element('prefab',up='z',front='-y')


def terminal():
    p=part()
    # Local +Y is the operating side.
    box(p,0,0,7,50,42,14,'E3D7C5',1.4)
    box(p,0,21,7,48,1,11,'BAAEB0',.8)
    for x in (4,17):
        box(p,x,21.6,7,12,1,8,'423D55',.3)
        box(p,x,22.2,7,9,.4,.7,INK)
        box(p,x,22.4,6,1,.6,3,'9892A0')
    box(p,-19,21.65,7,6,.6,3,BLUE)
    box(p,-12,21.65,7,1,.5,.7,'8AFFBD',flat=True)
    box(p,0,0,15,32,28,2,STEEL,.8)
    box(p,0,-3,31,37,29,30,'D6C6BD',3)
    box(p,0,13,31.5,43,10,33,'FAEAD2',2.4)
    box(p,0,18,32,37,1,27,'8E8086',2.6)
    box(p,0,18.6,32,34,.5,24,'132D3F',3,True)
    rng=Random(81)
    for row in range(10):
        for start,width in [(-14,rng.randint(3,8)),(-5,rng.randint(4,17))]:
            box(p,start+width/2,19,41-row*1.78,width,.15,.55,'68E8C3',flat=True)
    box(p,-12,19,23,4,.2,.9,'8FFFC9',flat=True)
    for i in range(9):
        box(p,0,-17.55,39-i*.92,25,.35,.42,'786D7C')
    for s in (-1,1):
        for i in range(6):
            box(p,s*18.5,-11+i*2,36,.4,.87,10,'8E8086')
    box(p,0,-17.6,23,13,.4,4,'B1A2A8',.5)
    box(p,0,-17.9,23,7,.2,2.4,BLUE)
    for i in range(4): box(p,0,-18.05,22.4+i*.4,5,.1,.15,CREAM)
    for x in (-17,17):
        for i in range(4): box(p,x,-21.1,5+i*1.3,9,.4,.6,STEEL)
    prefab(p,'terminal')
    p=part()
    box(p,0,0,1.3,46,16,2.6,'E6D9C1',.8)
    box(p,0,0,2.6,43,13,.3,STEEL)
    for j in range(4):
        for i in range(14):
            if j==3 and 3<=i<=8: continue
            box(p,i*3-19.5,j*3-4.5,3.15,2.72,2.62,1.2,CREAM if i<10 else 'ABA7B7')
    box(p,-3,4.5,3.15,17.7,2.62,1.2,CREAM)
    prefab(p,'keyboard')


def chair():
    p=part()
    for i in range(5):
        g=group(p,0,0,0,i*72)
        rod(g,(0,0,12),(0,28,6),2.3,INK)
        rod(g,(-2,28,3.5),(2,28,3.5),3.5,INK)
    rod(p,(0,0,8),(0,0,40),4,STEEL)
    box(p,0,0,36,48,42,7,'A64758',4)
    box(p,0,0,42,49,43,5,'F5835D',3.3)
    box(p,0,25,60,8,4,50,STEEL,1)
    box(p,0,23,80,48,11,45,'D56053',10)
    box(p,0,18,80,46,4,42,'FF9570',9)
    prefab(p,'chair')


def plant():
    p=part()
    rod(p,(0,0,0),(0,0,27),15,'FFE2B8')
    rod(p,(0,0,25),(0,0,30),16,CREAM)
    rod(p,(0,0,29),(0,0,30.5),13,INK)
    for i in range(12):
        g=group(p,0,0,30,i*137)
        a=23+i*4
        reach=33-i%4*3
        x=reach*math.sin(math.radians(a))
        z=reach*math.cos(math.radians(a))
        color=['137979','31B19A','6BCC90','147378'][i%4]
        rod(g,(0,0,0),(x,0,z),.75,'126669')
        oval(g,x,0,z,7,3.6,reach*.75,color,(0,a,0))
    prefab(p,'plant')


def folders(p,x,y,z,n):
    for i in range(n):
        g=group(p,x,y,z+i*3,(i*7)%13-6)
        c=['E75845','475897','F5AF48','419394'][i%4]
        box(g,0,0,.3,30,22,.6,c)
        box(g,0,0,1.5,29,21,1.8,CREAM)
        box(g,0,0,2.7,30,22,.6,c)
        box(g,0,-10.7,1.5,30,.6,3,c,.27)


def phone(p,x,y,z,hook=True):
    g=group(p,x,y,z,12)
    box(g,0,0,3.5,21,19,7,INK,2)
    for i in range(3):
        for j in range(4):
            box(g,i*3-3,j*2.35-1,7.5,2.6,1.8,1,CREAM)
    if hook:
        box(g,0,-5,11.5,23,5,4,STEEL,1.7)
        for s in (-1,1):
            box(g,s*10,-5,10,7,7,6,STEEL,2)


def table(p,w,d):
    box(p,0,0,69.75,w,d,4.5,'E5E1E9',1.6)
    box(p,0,0,66.25,w-3,d-2,2.5,STEEL,1)
    box(p,0,-d/2+2,43,w-12,2,44,'928DAF',1)
    for s in (-1,1):
        for y in (-d/2+6,d/2-6):
            box(p,s*(w/2-7),y,32.5,5,5,65,STEEL,.5)
    box(p,w/2-22,0,37.5,32,d-18,55,'8785A4',1)
    for j in range(3):
        box(p,w/2-22,d/2-9,19+j*17,31,2,16,'B3B7D1',1)
        box(p,w/2-22,d/2-7,23+j*17,12,2,1.5,STEEL,.5)


def workspace():
    terminal()
    plant()
    chair()
    for call in (False,True):
        p=part()
        table(group(p,0,-67,0),144,82)
        place(p,'terminal','CRT',0,-81,72)
        place(p,'keyboard','Keyboard',0,-42,72)
        place(p,'chair','Seat',0,3)
        folders(p,46,-84,72,3 if call else 2)
        phone(p,-44,-51,72,not call)
        place(p,'plant','Fern',-49,-86,72,25,.39)
        rod(p,(40,-46,72),(40,-46,83),5.4,'FFAE45')
        for i in range(4):
            rod(p,(40,-46,80),(36+i*3,-45+i,91+i),.6,[BLUE,'E54541',INK,STEEL][i])
        points=[(8,-102,80),(9,-109,77),(11,-112,69),(14,-112,42),(21,-112,31),
                (30,-112,28),(39,-112,33),(44,-111,48),(45,-106,61)]
        for a,b in zip(points,points[1:]): rod(p,a,b,.85,INK)
        prefab(p,'support' if call else 'station')
    p=part()
    table(p,161,70)
    folders(p,17,5,72,2)
    phone(p,56,-6,72)
    rod(p,(-55,0,72),(-55,0,75),10,INK)
    rod(p,(-55,0,75),(-69,0,104),1.4,INK)
    rod(p,(-69,0,104),(-43,0,122),1.4,STEEL)
    oval(p,-69,0,104,3,3,3,INK)
    rod(p,(-43,0,122),(-37,0,114),7,'FFAB41')
    rod(p,(-37,0,114),(-36,0,113),7.4,CREAM,True)
    prefab(p,'review-desk')


def uniform(base,name,cloth,sleeve,hair,curl,skin,blush,accent,call=0):
    source=PREFABS/'characters/rivals'/(base+'.blk')
    actor=ET.parse(source).getroot()
    for lib in actor.findall('include'):
        lib.set('src',os.path.relpath(source.parent/lib.get('src'),PREFABS/'office'))
    colors=dict(cloth=cloth,sleeve=sleeve,hair=hair,curl=curl,skin=skin,blush=blush,
                pants='302E51',gold=accent)
    for m in actor.findall('material'):
        key=m.get('id').split('_')[1]
        m.set('id',name+'_'+key)
        if key in colors: m.set('color',fmt(rgb(colors[key])))
    for item in actor.iter():
        if item.get('palette')==base: item.set('palette',name)
        if 'material' in item.attrib:
            item.set('material',item.get('material').replace(base+'_',name+'_'))
    for pose in actor.findall('pose'): actor.remove(pose)
    rib=actor.find('.//hub[@name="ribcage"]')
    head=actor.find('.//hub[@name="head"]')
    if name=='analyst':
        node(head,'round-glasses',name='glasses',frame=name+'_ink')
    if base=='otto':
        for item in rib.findall('ellipsoid'):
            if item.get('on')!='180 0': rib.remove(item)
        for at,sink,radii,color in [(.99,1,(7,3.8,5.6),'cream'),(.58,-.6,(2.25,2,10),'gold'),
                                   (.96,-2,(3.4,2.4,3.3),'gold')]:
            node(rib,'ellipsoid',on='0 0',at=at,sink=sink,radii=radii,
                 material=name+'_'+color,unlit=1)
        if name!='director':
            for e in head.findall('ellipsoid'):
                if e.get('at')=='0.299': head.remove(e)
    elif name!='lead':
        for e in head.findall('ellipsoid'):
            if e.get('on')=='180 65': head.remove(e)
        oval(head,0,9,10,16,12,17,hair,flat=True)
    if call:
        g=group(head,17*call,-3,8)
        rod(g,(0,5,7),(0,-10,-6),2.6,INK,True)
        for y,z in ((5,7),(-10,-6)):
            rod(g,(-3,y,z),(3,y,z),4.6,INK,True)
    prefab(actor,name)


def perimeter(scene):
    # The long walls behind the reverse angles face inward across the aisle.
    rng=Random(72)
    p=part()
    box(p,0,0,124,310,9,248,'9BB9D9')
    box(p,0,0,256,310,9,16,'879EC8')
    for x in (-150,-50,50,150):
        box(p,x,-6,127,5,4,230,'BDD1E4')
    box(p,0,-9,91,308,6,5,'586591')
    box(p,0,-7.25,6,308,5.5,12,STEEL)
    # File credenza and sliding doors.
    box(p,0,-33,41,270,45,82,'566186',2)
    box(p,0,-32,84,274,49,4,'E1B091',1)
    for i in range(6):
        x=-110+i*44
        box(p,x,-56,45,43,3,68,'827CA0',1)
        for z in (29,61):
            box(p,x,-58.5,z,16,2,2,INK)
        box(p,x,-58,45,41,.5,1,STEEL)
    for start,count in [(-120,6),(72,6)]:
        for i in range(count):
            x=start+i*8
            h=rng.randint(30,39)
            c=rng.choice(['3A4B79','487A9B','E88261','3B4068','46A4B3','595381'])
            box(p,x,-31,86+h*.5,7.8,27,h,c,1)
            box(p,x,-44.75,96+rng.uniform(-.6,.6),5.4,.5,3.8,CREAM,.45)
    folders(p,40,-32,86,3)
    prefab(p,'files')
    for s in (-1,1):
        for i in range(5):
            place(scene,'files',f'Files{s}_{i}',465*s,1290-i*310,0,-90*s)
        g=group(scene,465*s,1290,0,-90*s)
        # A quarter to ten on the wall clock.
        rod(g,(0,-4.5,175),(0,-13,175),29,'384574')
        rod(g,(0,-13,175),(0,-14,175),26,CREAM)
        for i in range(12):
            a=math.radians(30*i)
            oval(g,22*math.sin(a),-14.5,175+22*math.cos(a),1.25,1,1.25,STEEL)
        rod(g,(0,-16,175),(-18,-16,175),1.25,INK)
        rod(g,(0,-16,175),(-11,-16,180),1.8,INK)
        oval(g,0,-17,175,2.4,1.2,2.4,'ED5545')
        place(scene,'plant',f'Palm{s}',325*s,1195,0,35,1.9)
    p=part()
    box(p,0,0,18,53,43,36,'B37C69',2)
    box(p,0,0,36,55,45,6,'E6A46F',1)
    box(p,0,-21.6,20,20,.6,11,CREAM,.8)
    box(p,0,-22.1,22,13,.4,1,STEEL)
    box(p,-2,-22.1,19,9,.4,1,STEEL)
    prefab(p,'archive')
    place(scene,'archive','Records',97,309,0,-17)
    place(scene,'archive','Incoming',97,309,39,-6)
    place(scene,'archive','Outbox',162,275,0,15)


def cast():
    uniform('kit','lead','D54146','B82B41','281F42','432547','CA704A','973C34','FFBD36')
    uniform('otto','director','273768','182750','8F381F','B34B29','FFAC70','DF6140','F44037')
    uniform('otto','analyst','386696','284978','27213E','43314C','FFC091','E77762','F4AA43')
    uniform('kit','clerk','79518B','543767','8D333D','A54A39','FFA47A','D95547','FFC658')
    uniform('otto','agent','3B3559','2D254A','40243D','532F3D','B46542','954034','52CED2',-1)
    uniform('kit','dispatch','1B9496','136877','211E40','342647','F88B64','BC4240','FFC33D',1)


def exchange(scene):
    stage=ET.parse(HERE.parent/'acting/continuous.blks').getroot()
    for c in stage.findall('clip'): scene.append(c)
    for actor in stage.findall('prefab'):
        kit=actor.get('name')=='Kit'
        actor.set('source','office/'+('lead' if kit else 'director'))
        x,y,z=map(float,actor.get('pos').split())
        actor.set('pos',fmt((x,y+1200,z+(1.35 if kit else 2.7))))
        actor.find('layer').set('to',str(5.72+DURATION))
        scene.append(actor)
        faces.blink(faces.clip(scene,actor,'Blink'),[1.2,3.9,5.75,8.48] if kit else [2.4,4.6,6.6,9.3])
        faces.brows(faces.clip(scene,actor,'Brows'),[
            (0,0,0,0),(3.9,.2,0,0),(4.36,1,.25,7),(4.95,.1,.25,-6),
            (5.53,.68,.5,6),(6.1,0,0,0),(6.92,-.34,.4,-8),(7.41,.84,.16,8),
            (8.22,.04,.05,-2),(9.3,.57,.24,7),(10,0,0,0)])
        phrases=[(.5,1.3,4),(3.6,4.9,6),(5.13,6.28,5),(9.05,9.71,3)] if kit else [
            (1.55,3.3,8),(6.48,7.44,4),(7.72,8.95,6)]
        faces.speak(faces.clip(scene,actor,'Speech'),64+kit,phrases)


def operator(scene,i,x,y,angle,outfit):
    rng=Random(601+i)
    kit=outfit in ('dispatch','clerk')
    call={'agent':'right','dispatch':'left'}.get(outfit)
    place(scene,'support' if call else 'station','Desk'+str(i),x,y,0,angle)
    actor=place(scene,outfit,'Staff'+str(i),x,y,0,angle,.96)
    pose=node(scene,'pose',name='Seat'+str(i))
    actor.set('pose',pose.get('name'))
    node(pose,'joint',target='pelvis',pos=(0,0,-46 if kit else -45))
    node(pose,'joint',target='spine',rot=(5,0,0))
    for side,sign in [('left',1),('right',-1)]:
        for joint,rot in [('thigh',(-90,0,0)),('calf',(90,0,0)),('upperarm',(-30 if kit else -33,17*sign,0)),
                          ('forearm',(-81 if kit else -72,8*sign,-14*sign)),('palm',(26,0,0))]:
            if side==call:
                rot=dict(upperarm=(-57,20*sign,0),forearm=(-147,0,0),palm=(-12,0,0)).get(joint,rot)
            node(pose,'joint',target=side+'_'+joint,rot=rot)
    faces.blink(faces.clip(scene,actor,'Blink'),[rng.uniform(.5,2.4)+k*3.35 for k in range(3)])
    if call: faces.speak(faces.clip(scene,actor,'Speech'),i,[(.32,1.86,7),(2.3,3.8,6),(6.1,8.27,10)])
    look=faces.clip(scene,actor,'Attention')
    for t,pitch,turn in [(0,13,0),(1.2,3,2),(2.4,2,-3),(3.1,19,0),(4,6,0),
                         (5,4,16),(5.82,1,16),(6.5,4,0),(8,15,0),(9,2,1),(10,4,0)]:
        key=faces.key(look,t+rng.random()*.38)
        node(key,'joint',target='head',rot=(pitch*(.38 if call else 1),0,turn*(1 if i%2 else -1)))
    track=faces.clip(scene,actor,'Keys')
    actor[-1].set('mode','additive')
    period=round(rng.uniform(1.7,2.4),3)
    track.attrib.update(loop='1',length=str(period))
    for j in range(17):
        key=faces.key(track,j*period/16)
        for side in ['left','right']:
            if side==call: continue
            lift=0 if j in (0,16) else rng.uniform(-5,-1) if j%2 else rng.uniform(0,2)
            node(key,'joint',target=side+'_forearm',rot=(lift,0,0))
            node(key,'joint',target=side+'_palm',rot=(lift*1.6,0,0))


# Camera, entry time, vertical FOV, entry and exit marks (eye, target).
SHOTS=[
    ('Aisle',0,33,(-47,12,76),(0,1190,130),(23,258,109),(0,1190,126)),
    ('Keys',2.5,40,(126,322,165),(126,438,104),(169,313,117),(138,444,106)),
    ('Pitch',4,25,(118,1060,134),(-34,1216,153),(105,1098,143),(-41,1216,155)),
    ('Reply',6.5,28,(-158,1142,165),(54,1226,149),(-143,1156,150),(55,1226,149)),
    ('Review',9,32,(-123,806,100),(2,1220,126),(-63,882,117),(4,1220,132))
]


def main():
    workspace()
    cast()
    scene=ET.Element('scene',up='z',duration=str(DURATION),ambient='.57 .57 .72',background='.57 .78 .97')
    reel=ET.Element('reel',width='1920',height='900',fps='24',duration=str(DURATION),supersample='2',poster='.65')
    for i,(name,start,fov,pos,look,end_pos,end_look) in enumerate(SHOTS):
        end=SHOTS[i+1][1] if i+1<len(SHOTS) else DURATION
        cam=node(scene,'camera',name=name,pos=pos,look=look,fov=fov,size=(1920,900))
        if start: node(cam,'key',t=start)
        node(cam,'key',t=end,pos=end_pos,look=end_look)
        node(reel,'shot',src='office.blks',camera=name,duration=end-start,time='t')
    architecture(scene)
    perimeter(scene)
    place(scene,'review-desk','ReviewDesk',0,1100)
    place(scene,'chair','Supervisor',133,1170,0,-32)
    place(scene,'plant','WindowPalm',-171,1340,0,10,1.6)
    place(scene,'plant','NearPalm',-128,306,0,25,1.05)
    for i,station in enumerate([(-170,450,67,'clerk'),(164,450,-64,'analyst'),
                                (-207,727,72,'agent'),(198,732,-70,'dispatch'),
                                (-255,965,61,'analyst'),(252,967,-67,'clerk')]):
        operator(scene,i,*station)
    exchange(scene)
    save(scene,HERE/'office.blks')
    save(reel,HERE/'office.reel')
    verify=ET.Element('reel',width='1920',height='900',fps='24',duration=str(DURATION))
    node(verify,'scene',src='office.blks',camera='Aisle')
    for actor in ['Kit','Otto']:
        node(verify,'check',name=actor+' gestures',over='max',min=24,
             value=f'max(dist({actor}.left_palm,{actor}.left_palm@0),dist({actor}.right_palm,{actor}.right_palm@0))')
        node(verify,'check',name=actor+' stays in the aisle frame',min=520,max=1400,value=actor+'.head.sx')
    node(verify,'check',name='Camera passes the near desk',over='min',max=130,value='Staff0.head.sx')
    node(verify,'check',name='Clerk raises wrist',over='max',min=1.5,
         value='dist(Staff0.left_palm,Staff0.left_palm@0)')
    save(verify,HERE/'verify.reel')


if __name__=='__main__':
    main()

