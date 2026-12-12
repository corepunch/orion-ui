"""Author editable Scener sets and a native reel. No image processing."""
from pathlib import Path
import math, random, xml.etree.ElementTree as ET
from contextlib import contextmanager
here=Path(__file__).resolve().parent
def n(v): return str(round(v,4)) if isinstance(v,float) else str(v)
def vec(*v):return ' '.join(map(n,v))
def put(parent,tag,**attrs):
    return ET.SubElement(parent,tag,{k.rstrip('_'):n(v) for k,v in attrs.items() if v is not None})
def write(root,file):
    ET.indent(root,space='  ')
    (here/file).write_text(ET.tostring(root,encoding='unicode')+'\n')
def rgb(c):return vec(*(int(c[i:i+2],16)/255 for i in [0,2,4]))
ref=ET.parse(here.parent/'rivals.blks').getroot()
night=['101134','4E3599','FF7684','FFCA63','834590','51357A','2D255A','181738','100F30']
dawn=['22205D','794495','FF9967','FFDA78','AD4B73','683875','432960','231F4C','141333']
blue=['0F1640','214498','44D9DA','BEFFDC','367AB2','25438B','202B65','161D47','0F1136']
space=['111235','202253','363578']
def setdesign(name,pal,cast=(),H=245,Z=99,sun=960,studio=False):
    rng=random.Random(234)
    S=ET.Element('scene',up='z',duration='8',background=rgb(pal[0]),ambient='0.39 0.33 0.53')
    D=920
    put(S,'camera',name='Stage',pos=vec(0,-D,Z),look=vec(0,0,Z),fov=math.degrees(2*math.atan(.5*H/D)))
    put(S,'sun',dir='0.45 0.85 -1' if name!='loft' else '-0.45 0.85 -1',intensity=.93,castShadows=1)
    def plate(x,y,w,h,d,c,roundness=0,oval=False):
        k=H/1080*(1+d/D)
        col={'color':rgb(c)} if isinstance(c,str) else dict(color='1 1 1',gradientAxis='y',gradientFrom=rgb(c[1]),gradientTo=rgb(c[0]))
        b=put(S,'ellipse' if oval else 'rect',pos=vec((x-960)*k,d,Z+(540-y)*k),rot='90 0 0',size=vec(w*k,h*k),unlit=1,castShadow=0,sanityIgnore=1,**col)
        if roundness:put(b,'fillet',radius=roundness*k,segments=5)
        put(b,'extrude',amount=.1)
    plate(960,195,2090,480,520,pal[:2])
    plate(960,780,2090,700,515,pal[1:3])
    for i in range(90):
        x,y=rng.randrange(1920),rng.randrange(700 if cast else 1080)
        s=rng.choice([2,3,4,5,7])
        plate(x,y,s,s,500,rng.choice(['9680CC','8A89DE','F6CBDC','87CBED']),oval=True)
    if pal!=space:
        for i,col in enumerate((pal[1],pal[4],(pal[3],pal[2]))):
            w=[780,698,618][i]
            plate(sun,673,w,w,460-i*5,col,oval=True)
        for i in range(12):
            x,y=rng.randrange(-100,2030),rng.randrange(380,780)
            plate(x,y,rng.randrange(100,480),rng.randrange(7,22),435-i,pal[2] if i%2 else pal[4],3)
        for j in range(2):
            d=400-j*40
            k=H/1080*(1+d/D)
            pts=[(-110,1190)]+[(x, rng.randrange(525,745)+100*j+110*math.sin(math.pi*x/1920)) for x in range(-110,2070,96)]+[(2070,1190)]
            v=' '.join(vec((x-960)*k,(540-y)*k) for x,y in pts)
            b=put(S,'shape',closed=1,pos=vec(0,d,Z),rot='90 0 0',v=v,color=rgb(pal[4+j]),unlit=1,castShadow=0,sanityIgnore=1)
            put(b,'extrude',amount=.15)
        for j in range(2):
            x=-70
            while x<2040:
                w=rng.randrange(50,130)
                y=rng.randrange(605,860)+j*113+85*math.sin(x/1920*math.pi)
                d=320-50*j
                col=pal[6+j]
                plate(x,y+240,w,480,d,col,4)
                if rng.random()<.57:
                    plate(x,y,w*.55,45,d-1,col,3)
                    plate(x,y-38,5,65,d-2,col)
                    plate(x,y-70,9,9,d-3,pal[3],oval=True)
                for k in range(rng.randint(1,5)):
                    plate(x-w*.1,y+38+k*19,w*.48,6,d-5,rng.choice([pal[3],pal[4],pal[5]]),2)
                x+=w+5
        if studio:
            for x in [30,690,1230,1890]:
                plate(x,515,38,1200,240,pal[7])
                plate(x-11,515,7,1200,238,pal[5])
            plate(960,860,2060,460,230,pal[7])
            plate(960,634,2060,10,225,pal[5])
            for side in [0,1]:
                for j in range(3):
                    x=140+1600*side
                    plate(x,710+j*100,327,91,220,pal[8],12)
                    for i in range(7):
                        plate(x-106+i*35,710+j*100,16,16,218,rng.choice([pal[3],pal[5],pal[4]]),oval=True)
        plate(960,1075,2070,340,190,pal[8])
        plate(960,907,2060,8,186,pal[5])
        plate(960,1015,2060,127,180,(pal[6],pal[7]))
    if cast:
        for el in ref:
            if el.tag in ('pose','clip'):S.append(el)
        for who,x,yaw,clip in cast:
            m=who=='Otto'
            a=put(S,'prefab',name=who,source='characters/rivals/'+who.lower(),pos=vec((x-960)*H/1080,0,0),rot=vec(0,0,yaw))
            put(a,'layer',clip=clip,end=6.4,fadeOut=.8,mirror=int(m))
            put(a,'layer',clip='Truce',start=5.6,fadeIn=.8,mirror=int(m))
        def solid(x,y,z,w,d,h,col):
            put(S,'box',pos=vec(x,y,z),size=vec(w,d,h),color=rgb(col),shininess=0)
        solid(0,0,-3,620,340,6,'665CAA')
        height=151 if studio else 39
        solid(0,64,height/2,590,12,height,'534992' if not studio else '6457A1')
        solid(0,64,height+1.5,591,14,3,'928ADC')
        solid(0,56.5,4,590,3,8,'302953')
        if studio:
            for x in range(-225,240,45):
                solid(x,57,102,41,2,61,'534986')
                solid(x,55,123,15,2,2,'A7A0E4')
        else:
            for x in range(-240,241,40):
                solid(x,56,20,2,4,24,'38326B')
    write(S,name+'.blks')
P='PitchThenDoubt'
W='WeighThenCounter'
setdesign('valley',night,[('Kit',374,22,P),('Otto',1546,-22,W)],269,110)
setdesign('garage',dawn,[('Kit',383,23,P)],162,135,360,True)
setdesign('loft',blue,[('Otto',1535,-23,P)],158,130,1550,True)
setdesign('circuit',space)
setdesign('sunrise',dawn)
setdesign('partners',blue,[('Kit',426,24,W),('Otto',1494,-26,P)],206,117)


setdesign('terminal',blue,sun=530,studio=True)


ink='100F32'
cream='FFF5D9'
gold='FFCE4B'
mint='53F3CA'
coral='FF6056'
rose='FF88AC'
periwinkle='9697F7'
colors=[coral,mint,gold,periwinkle,rose,'5BC8FF']
reel=ET.Element('reel',width='1920',height='1080',fps='24',poster='4.25',supersample='2',background='#'+ink)
for size in [30,36,44,50,59,68,80,96,116,140,165,190,228]:
    put(reel,'style',name='s'+str(size),font='sans-medium',size=size,weight=.023 if size>=68 else .011,tracking=-.042 if size>=68 else -.019,color='#'+cream)
put(reel,'style',name='s32',font='mono',size=32,tracking=.08,color='#'+cream)
put(reel,'check',name='Two-minute running time',value='duration',min=120,max=120)
def shot(name):
    global parent
    parent=put(reel,'shot',src=name+'.blks',camera='Stage',duration=8,time=0 if name in ['circuit','terminal','sunrise'] else None)
def el(tag,**attrs):return put(parent,tag,**attrs)
@contextmanager
def group(x=0,y=0,scale=1,**kw):
    global parent
    q=parent
    parent=el('group',x=x,y=y,scale=scale,**kw)
    yield
    parent=q
def box(x,y,w,h,r,c,**kw):el('rect',x=x,y=y,width=w,height=h,radius=r,color='#'+c,origin='center',**kw)
def disk(x,y,r,c,**kw):el('circle',x=x,y=y,radius=r,color='#'+c,**kw)
def line(a,b,w,c,**kw):el('line',x1=a[0],y1=a[1],x2=b[0],y2=b[1],width=w,color='#'+c,**kw)
def poly(pts,w,c,**kw):
    p=el('polyline',width=w,color='#'+c,**kw)
    for x,y in pts:put(p,'pt',x=x,y=y)
def label(words,x,y,size,c=cream,at=None,**kw):
    if at is not None:kw.update(reveal='rise',at=at,stagger=.065)
    el('text',x=x,y=y,style='s'+str(size),color='#'+c,align='center',valign='middle',**kw).text=words
def pop(at):return f'pop({at},.51,.7) fadeIn({at},.15)'
def show(at):return f'rise({at},38,.52) fadeIn({at},.32)'
def change(t,d=.85):return f'inOutCubic(progress(st,{t},{n(t+d)}))'
def glints():
    rng=random.Random(384)
    for i in range(18):
        x=rng.choice([rng.randrange(40,212),rng.randrange(1720,1880)])
        y=rng.randrange(32,880)
        with group(x,y,f'.65+.42*sin(st*3+{i})',alpha=.8):
            box(0,0,6,25,3,cream)
            box(0,0,25,6,3,cream)
def ring(x,y,r,c=gold):
    for i in range(3):
        disk(x,y,f'{r}+100*fract(st*.38+{i}/3)',c,stroke=4,alpha=f'.42*(1-fract(st*.38+{i}/3))')
def burst(x,y,r,at,c=gold):
    with group(x,y,rotation='st*6',motion=f'fadeIn({at},.16) fadeOut({at+.45},.55)'):
        for i in range(12):
            with group(rotation=i*30):
                box(0,f'{r}*(.5+.8*{change(at,.72)})',10,48,5,c)
def star(x,y,s=1,at=0,glitch=False):
    with group(x,y,s,motion=pop(at) if at else None):
        for j,w in enumerate([1,3,3,5,13,11,9,7,9,9,4,2]):
            dx=f'{(j%3-1)*50}*sin(st*18+{j})' if glitch else '0'
            shade=coral if glitch and j%2 else ('FFA43C' if j>8 else gold)
            if j<10:box(dx,(j-5)*12,w*12,12.6,1,shade)
            else:
                for side in (-1,1):box(dx+'+'+str(side*(42 if j==11 else 36)),(j-5)*12,w*6,12.6,1,shade)
        if not glitch:
            for a in [-1,1]:
                box(a*21,8,10,'5+16*smoothstep(.02,.07,abs(fract(st*.39)-.55))',4,ink)
                box(a*34,19,10,5,2,coral)
            poly([(-6,18),(0,22),(6,18)],4,ink)
def pc(x,y,s,c,at=0,mode='on',event=1.5,v=0,**kw):
    with group(x,y,s,motion=pop(at) if at else None,**kw):
        box(0,175,300,65,16,ink)
        box(0,166,272,48,12,'52427D')
        box(0,0,392,360,45,ink)
        box(0,-6,365,333,36,c)
        box(0,-24,341,293,28,cream,alpha=.27)
        box(0,-24,326,254,36,ink)
        box(0,-24,304,231,32,'1D214B')
        box(0,-24,283,210,29,'222C5A')
        for i in range(9):box(0,-111+i*22,260,2,1,'5365AF',alpha=.26)
        disk(-130,128,12,ink)
        disk(-130,128,6,mint,alpha='fract(st*2)>.14')
        box(83,128,125,14,7,ink)
        for i in range(4):box(-87+i*12,128,5,18,2,ink)
        if v%2:
            for side in [-1,1]:
                line((0,-175),(side*70,-230),9,ink)
                disk(side*70,-230,12,c)
        if mode=='boot':
            with group(motion=f'fadeOut({event-.25},.23)'):
                poly([(-104,-42),(-85,-24),(-104,-6)],10,mint)
                box(-54,-4,30,8,2,mint,alpha='fract(st*2)<.65')
        if mode=='error':
            star(0,-29,1,glitch=True)
        if mode in ['boot','on']:star(0,'-28+6*sin(3*st)',1.05,event)
def app(x,y,s,i,at=0,**kw):
    with group(x,y,s,motion=pop(at) if at else None,**kw):
        box(0,8,150,150,36,ink)
        box(0,0,140,140,32,[gold,rose,mint,periwinkle,coral][i])
        if i==0:
            with group(rotation=39):
                box(0,0,23,82,6,ink)
                box(0,-27,23,9,1,cream)
                disk(0,42,11,cream)
        if i==1:
            poly([(-22,25),(-22,-24),(30,-35),(30,14)],11,ink)
            for a in [-1,1]:disk(26*a-6,21-a*6,16,ink)
        if i==2:
            for j,h in enumerate([35,55,83]):box(-30+30*j,39-h/2,19,h,6,ink)
        if i==3:
            box(0,0,68,87,9,cream)
            for j in range(3):box(0,j*20-21,43,9,4,ink)
        if i==4:
            box(0,0,95,52,21,ink)
            box(-20,0,26,8,4,cream)
            box(-20,0,8,26,4,cream)
            disk(25,0,8,gold)
def cable(a,b,at,d=.5,c=mint,w=8):
    def interp(l,r,p):return f'{l}+({r-l})*{p}'
    p=change(at,d)
    q=f'fract((st-{at})*.62)'
    line(a,(interp(a[0],b[0],p),interp(a[1],b[1],p)),w,c,from_=at)
    disk(interp(a[0],b[0],q),interp(a[1],b[1],q),w*1.35,cream,from_=at+d)
def ribbon(x,y,txt,c,at,w):
    with group(x,y,motion=show(at)):
        box(0,0,w,88,44,ink)
        label(txt,0,-2,44,c)
def title(txt,at=.15,size=80):label(txt,960,110,size,cream,at)


shot('valley')
glints()
with group(960,217,'1+.04*sin(st*.7)',motion='fadeOut(5.1,.38)'):
    for j,(word,c) in enumerate([('BYTE',cream),('RIVALS',gold)]):
        with group(0,-84+j*161,motion=show(.06+j*.33)):
            label(word,5,12,190,ink)
            label(word,0,0,190,c)
with group(960,'639+14*sin(st*3)',f'1+0.12*{change(4)}'):
    ring(0,0,173,cream)
    pc(0,0,.91,coral,.7,'boot',1.8)
    burst(0,0,212,1.8,cream)
label('Who owns',960,133,116,cream,5.25)
label('the screen?',960,253,116,gold,5.55)
shot('garage')
label('Kit built',1255,135,96,gold,.12)
label('a computer.',1255,241,96,cream,.6)
with group(1250,'620+9*sin(st*2)'):
    for i in range(3):
        with group(0,0,rotation=f'st*12+{i*120}',motion='fadeIn(.7,.5) fadeOut(3.2,.36)'):
            disk(0,248,23,colors[i])
            disk(0,248,11,ink)
    ring(0,0,249)
    pc(0,0,1.29,coral,.9,'boot',9)
    with group(0,293,motion=show(3.3)):
        box(0,0,580,105,24,ink)
        box(0,-7,556,78,16,coral)
        for j in range(3):
            for i in range(15):box((i-7)*34,-28+21*j,27,15,4,cream)
        box('90*sin(st*5)',-7,35,18,4,gold)
shot('loft')
label('Otto wrote',660,135,96,mint,.12)
label('a paint program.',660,241,96,cream,.5)
with group(660,639,rotation='3*sin(2*st)'):
    ring(0,0,278,mint)
    with group(motion=pop(.8)):
        box(0,0,514,520,39,ink)
        box(0,-3,481,486,26,mint)
        box(0,-160,305,163,9,ink)
        box(0,-165,269,153,9,periwinkle)
        box(64,-164,54,112,4,ink)
        box(0,97,389,280,13,cream)
        box(0,205,389,44,4,coral)
        for i in range(5):disk(-104+52*i,205,12,colors[i])
        star(0,43,1.31,2.4)
        burst(0,43,149,2.35)
    app(f'-287+80*{change(2)}',f'249-105*{change(2)}',1.05,0,1.5)
ribbon(660,973,'Its first drawing? A star.',gold,4.35,640)
shot('terminal')
title('It worked on Kit’s machine.')
with group(f'960-453*{change(2.6)}',586,f'1.7-.46*{change(2.6)}'):
    pc(0,0,1,coral,0,'boot',.77)
    burst(0,0,222,.8)
label('Then they tried another.',960,222,68,gold,2.65)
pc(1407,586,1.24,periwinkle,3.2,'error',v=1)
with group(1407,565,motion=pop(4.5)):
    for i in range(9):box(f'{80 if i%2 else -80}+100*sin({i}+st*25)',i*26-132,130,10,2,coral if i%3 else mint,alpha=f'.4+.4*sin({i}+st*22)')
ribbon(507,933,'Perfect.',mint,3.5,351)
ribbon(1407,933,'Scrambled.',rose,4.75,378)
shot('circuit')
glints()
title('Same picture. Different instructions.')
app(960,308,1.25,0,.4)
for i,x in enumerate([490,1430]):
    c=[coral,periwinkle][i]
    cable((960,393),(x,545),1+i*.36,.67,c)
    pc(x,781,.81,c,1.4+i*.36,'on',3.3+i*2.35,i)
    with group(x,520,motion=show(2.1+i*2.2)):
        box(0,0,423,90,25,c)
        label(['SET DOT','PLOT POINT'][i],0,-2,32,ink)
    burst(x,743,153,3.35+i*2.35,c)
label('Each machine needed its own code.',960,1003,50,gold,5.97)
shot('circuit')
title('What if they made four apps?')
def row(count,offset=0):
    return [960+(i-(count-1)/2)*(295 if count==4 else 248)+offset for i in range(count)]
def nodes(count=4,appear=False):
    for i,x in enumerate(row(count)):app(x,300,.96,i,.44+.25*i if appear else 0)
    for i,x in enumerate(row(6)):pc(x,792,.44,colors[i],2.7+.23*i if appear else 0,'blank',v=i)
def direct(full=True):
    for i,x in enumerate(row(4)):
        if not full and i>0:break
        for j,y in enumerate(row(6)):
            cable((x,366),(y,735),(.25+i*1.03+j*.16 if full else 4.65+j*.25),.61,colors[[2,4,1,3][i]],6)
direct(False)
nodes(appear=True)
label('For six computers?',960,510,68,mint,2.35,exit=4.05)
label('Just the paint app needs six versions.',960,978,59,gold,5.45)
shot('circuit')
title('One version for every pair.')
direct()
nodes()
with group(960,532,motion=pop(4.95)):
    box(0,0,735,180,90,ink)
    box(0,0,705,150,75,gold)
    label('4 × 6 = 24',0,-7,116,ink)
label('24 versions to keep working.',960,975,59,gold,5.1)
shot('partners')
title('Otto had an idea.',.15,80)
with group(960,520):
    ring(0,0,165,mint)
    for i in range(4):
        with group(rotation=f'{90*i}+90*{change(1.7)}',motion=f'{pop(.43+i*.2)} fadeOut(2.65,.42)'):
            box(0,'-112+73*'+change(1.65),105,105,27,colors[i])
    with group(motion=pop(2.64)):
        box(0,0,435,270,66,ink)
        box(0,0,400,236,48,mint)
        poly([(-86,-44),(-132,0),(-86,44)],24,ink)
        poly([(86,-44),(132,0),(86,44)],24,ink)
        line((-23,63),(23,-63),24,ink)
    burst(0,0,258,2.82,cream)
ribbon(960,911,'“Let’s give every app the same commands.”',cream,3.35,1158)
def bridge(at=0):
    with group(960,514,motion=pop(at) if at else None):
        box(0,9,1530,136,68,ink)
        box(0,0,1512,124,62,mint)
        for side in (-1,1):
            for j in range(3):disk(side*(638-37*j),0,11,ink,alpha=f'.53+.44*sin(5*st+{j})')
        label('OPERATING SYSTEM',0,-1,50,ink)
def network(count=4,animate=False):
    for i,x in enumerate(row(count)):cable((x,360),(x,461),1+i*.26 if animate else -.8,.45,gold,10)
    for i,x in enumerate(row(6)):cable((x,570),(x,735),3.7+i*.23 if animate else -.8,.45,periwinkle,10)
    nodes(count)
    bridge(.22 if animate else 0)
shot('circuit')
title('Every app talks to one system.')
network(animate=True)
label('It translates for each computer.',960,972,59,mint,3.18)
shot('circuit')
title('How many connections now?')
network()
with group(960,514,motion=pop(1.31)):
    box(0,0,1000,123,53,mint)
    label('4 apps',-356,-2,59,ink,1.42)
    label('+',-181,-2,59,ink,2.2)
    label('6 machines',32,-2,59,ink,2.53)
    label('= 10',380,-2,80,ink,3.95)
burst(1340,514,126,4.1)
label('10 connections instead of 24.',960,970,59,gold,4.6)
shot('circuit')
title('Now add a game.')
app(960,277,1.2,4,.34)
for k,x in enumerate([498,1422]):
    with group(x,0):
        label(['Direct','Shared system'][k],0,373,50,cream,.82)
        cable((0,442),(0,542),1.4+k*2,.4,colors[k],10)
        if k:box(0,538,657,43,21,mint,motion=pop(3.78))
        for i in range(6):
            xx=(i-2.5)*122
            if k:line((xx,559),(xx,706),7,'535790')
            else:cable((0,539),(xx,706),1.9+i*.16,.51,coral)
            pc(xx,741,.27,colors[i],1.22,'blank',v=i)
        label(['6 versions','1 version'][k],0,914,80,[rose,mint][k],2.78+k*1.94)
    burst(x,906,182,2.92+k*1.94,colors[k])
shot('sunrise')
glints()
title('One program. Six screens.')
for j in range(2):
    for i in range(3):
        ix=j*3+i
        x=402+i*558
        y=388+j*399
        with group(x,f'{y}+9*sin(st*3+{ix})',rotation=f'2*sin(st*2+{ix})'):
            pc(0,0,.83,colors[ix],.25+.17*ix,'boot',1.86+ix*.57,ix)
            burst(0,-20,193,1.88+ix*.57)
ribbon(960,976,'The star was back.',gold,5.56,572)
for camera,phrase,accent,w in [('Stage','Kit wanted an exclusive deal.',cream,837),('Desk','Only her computer would come with the software.',gold,1300)]:
    parent=put(reel,'shot',src='studio.blks',camera=camera,duration=4,time='t-96')
    ribbon(960,948,phrase,accent,.19,w)
shot('circuit')
glints()
title('Otto wanted to license it to everyone.',.15,68)
for i,x in enumerate(row(6)):
    cable((960,490),(x,787),1.45+i*.36,.76,mint,8)
    pc(x,840,.5,colors[i],1.05+i*.13,'boot',2.52+i*.36,i)
    burst(x,809,101,2.52+i*.36,cream)
with group(960,347,motion=pop(.43)):
    box(0,0,428,253,42,mint)
    star(0,-34,.82)
    label('LICENSE',0,77,32,ink)
ribbon(960,617,'Every new maker could be a customer.',gold,4.86,1024)
shot('valley')
glints()
label('They shared a star.',960,113,80,cream,.1,exit=3.36)
label('Who would set',960,112,96,cream,3.66)
label('the rules?',960,221,96,gold,4.01)
with group(960,'595+15*sin(3*st)',f'1+.17*{change(3.33)}'):
    ring(0,0,184,cream)
    disk(0,0,172,ink,motion=pop(.26))
    star(0,0,1.68,.7)
    burst(0,0,198,.81,cream)
with group(960,922,motion=show(5.21)):
    box(0,0,469,90,45,ink)
    label('BYTE RIVALS',0,-3,50,gold)
box(960,540,2000,1100,0,ink,motion='fadeIn(7.43,.54)')
write(reel,'film.reel')


def workshop():
    S=ET.parse(here/'partners.blks').getroot()
    S.set('ambient','0.59 0.53 0.73')
    S.find('sun').attrib.update(dir='0.58 0.76 -0.91',intensity='0.96',color='1 0.91 0.81')
    put(S,'light',pos='125 70 238',intensity=2.35,radius=163,range=450,castShadows=0,color='0.37 0.8 1')
    put(S,'light',pos='0 -99 142',intensity=.97,radius=189,range=400,castShadows=0,color='0.97 0.84 1')
    cam=S.find('camera')
    cam.attrib.update(pos='0 -375 158',look='0 0 133',fov='23.9')
    put(S,'camera',name='Desk',pos='-126 -310 175',look='-10 0 131',fov='26')
    put(S,'camera',name='Shelf',pos='108 -33 159',look='157 80 159',fov='45')
    for actor,x in zip(S.findall('prefab'),(-68,68)):
        actor.set('pos',vec(x,0,0))

    for b in list(S):
        if b.tag=='box':S.remove(b)
        elif b.tag=='rect' and b.get('gradientAxis'):
            _,h=b.get('size').split()
            b.set('size','1260 '+h)
    def prop(x,y,z,w,d,h,c,r=0,glow=False,angle=0):
        mat=glow
        b=put(S,'rect' if r else 'box',pos=vec(x,y,z),rot=vec(90 if r else 0,0,angle),size=vec(w,h) if r else vec(w,d,h),color=rgb(c),unlit=int(mat),castShadow=int(not mat),sanityIgnore=1,shininess=0)
        if r:
            put(b,'fillet',radius=r,segments=6)
            put(b,'extrude',amount=d)
            put(b,'bevel',amount=min(r*.65,d*.25),bevelSegments=3)
    def paper(x,y,z,w,h,tilt,c):
        put(S,'surface',segments='1 1',pos=vec(x,y-.018,z),rot=vec(0,tilt,0),
            x=f'(u-.5)*{n(w)}',y='0',z=f'(v-.5)*{n(h)}',color=rgb(c),castShadow=0,shininess=0)
    rng=random.Random(236)
    prop(0,0,-4,600,520,8,'41366B')
    for side in (-1,1):
        prop(205*side,100,122,195,14,244,'5C4883')
        prop(105*side,99,125,6,9,250,'9786BC')
        for j in range(3):
            z=67+j*49
            prop(189*side,79,z,158,33,5,'CAA18C')
            edge=114
            while edge<247:
                w=rng.uniform(5.3,10.8)
                h=rng.uniform(24,40)
                depth=rng.uniform(18,24)
                front=92-depth
                x=(edge+w/2)*side
                base=z+2.5
                color=rng.choice([coral,'5764A4','3FB7C0',gold,'AD82B4','443770','714A8C','374089'])
                prop(x,front+depth/2,base+h/2,w,depth,h,color,.48)
                wide=w*.70
                tall=1.42
                offset=7.6+rng.uniform(-.45,.45)
                tilt=rng.uniform(-2.2,2.2)
                paper(x+rng.uniform(-.18,.18),front,base+offset,wide,tall,tilt,'FFE2B5')
                edge+=w+rng.choice([.2,.35,.5,1.3,2.8])
    for x in [-101,101]:prop(x,99,130,6,6,235,'433369')
    prop(0,102,60,220,16,120,'514784')
    prop(0,91,119,220,12,6,'AB8CAE')
    for j in range(4):prop(0,93,217+j*9,217,7,5,'65578F')
    prop(0,-62,86,352,74,7,'DE9570',3)
    prop(0,-61,78,349,69,9,'563950',2)
    prop(0,-51,93,51,29,7,'493753',3)
    prop(0,-51,117,60,32,45,'FFCE91',5)
    prop(0,-68,119,53,4,34,'894E59',3)
    prop(0,-70,119,49,3,31,'182047',3,True)
    for j,w in enumerate([1,3,9,7,5,7,3]):
        if j==6:
            for a in [-1,1]:prop(6*a,-72,112,4,1,2.1,gold,glow=True)
        else:prop(0,-72,124-2*j,w*2,1,2.12,gold,glow=True)
    for a in [-1,1]:prop(a*2.2,-73,118,1.3,1,2.6,ink,glow=True)
    prop(18,-68,99,13,3,1.7,'4C3751')
    prop(-20,-68,99,3,3,2,mint,glow=True)
    prop(0,-83,91,49,16,3,'EBC997',1)
    for j in range(4):
        for i in range(12):prop(i*3.6-20,-78-j*3.1,93,3,2.6,1.5,'60446D',.38)
    for side in [-1,1]:
        for i in range(4):
            prop(side*94,-66,92+i*5,34,21,5,['473464','CF5662','299799','F8AC59'][i],1.2,angle=(i-2)*6)
    write(S,'studio.blks')
workshop()
look=ET.Element('reel',width='1920',height='1080',fps='24',supersample='2',poster='2.25')
for camera in ('Stage','Desk','Shelf'):
    detail=camera=='Shelf'
    put(look,'shot',src='studio.blks',camera=camera,duration=2 if detail else 4,time=0 if detail else 't')
write(look,'workshop.reel')
