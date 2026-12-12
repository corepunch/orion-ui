"""Build the paired motion studies as native Scener clips on the existing workshop set."""
import copy
import hashlib
from pathlib import Path
import urllib.request
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
CACHE = HERE.parents[3] / 'mocap' / 'cmu'
SOURCE = 'https://raw.githubusercontent.com/una-dinosauria/cmu-mocap/master/data'
FILES = {
    '18_08': 'b57e6ba15cf2bde4e6e4233da53425dde6d91952fb2bff17a89c5fce18a1a0ce',
    '19_08': 'ec71249b3b3315325a57268e3d26b8b06fc895007573d60b78a9805e3295b845',
    '18_10': '5dd2d8c4985e0b56c352f1276a428bf10f81f698baa791840ef10528b7d093a8',
    '19_10': '12634f85d73a5790752a94f3d8112d14971dae88405fce792436696aff7dd63c',
}

def captures():
    CACHE.mkdir(parents=True, exist_ok=True)
    for name, digest in FILES.items():
        path = CACHE / (name + '.bvh')
        if path.exists():
            data = path.read_bytes()
        else:
            with urllib.request.urlopen(f'{SOURCE}/0{name[:2]}/{path.name}', timeout=40) as response:
                data = response.read(4000000)
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f'Unexpected capture contents in {path}')
        if not path.exists():
            with path.open('xb') as f:
                f.write(data)

def write(root, file):
    ET.indent(root, space='  ')
    (HERE / file).write_text(ET.tostring(root, encoding='unicode') + '\n')

def stage(name, trial, start, duration, speed, cast):
    scene = ET.parse(HERE.parent / 'studio.blks').getroot()
    scene.set('duration', str(duration))
    for node in list(scene):
        if node.tag in ('clip', 'pose'):
            scene.remove(node)
    for actor in scene.findall('prefab'):
        who = actor.get('name')
        subject, x, y, yaw, keys = cast[who]
        actor[:] = []
        actor.set('pos', f'{x} {y} 0')
        actor.set('rot', f'0 0 {yaw}')
        ET.SubElement(actor, 'layer', profile='cmu', mocap=f'mocap/cmu/{subject}_{trial}.bvh',
                      hands='fk', speed=str(speed), **{'from':str(start), 'to':str(start + speed * duration)})
        if keys:
            look = ET.SubElement(scene, 'clip', name=who+'Look')
            for t, pitch, roll, turn in keys:
                key = ET.SubElement(look, 'key', t=str(t))
                ET.SubElement(key, 'joint', target='head', rot=f'{pitch} {roll} {turn}')
            ET.SubElement(actor, 'layer', mode='additive', clip=who+'Look', mask='head')
    write(scene, name+'.blks')

def reel():
    return ET.Element('reel', width='1920', height='1080', fps='24', supersample='2',
                      poster='2.62', duration='8', background='#131232')

def screens(shot, index):
    sunrise = ET.parse(HERE.parent/'film.reel').find("shot[@src='sunrise.blks']")
    computers = sunrise.findall(".//group[@scale='0.83']")
    for i, x, at in ([(0, 966, .37)] if index == 0 else [(0, 958, .11), (1, 770, .62), (2, 1146, .84)]):
        pc = copy.deepcopy(computers[i])
        size = .51 if not index else .39
        pc.attrib.update(x=str(x), y=f'{150 if index else 206}+6*sin(3*st+{i})', scale=str(size),
                         motion=f'pop({at},.53,.76) fadeIn({at},.17) fadeOut(3.62,.28)')
        for g in pc.findall('group'):
            if g.find('polyline') is not None and g.get('scale')=='1.05':
                g.set('motion', f'pop({at+.36},.35,.76)')
            else:
                pc.remove(g)
        shot.append(pc)

def scene_pair(name, a, b, text):
    root = reel()
    ET.SubElement(root, 'style', name='words', font='sans-medium', size='46', color='#FFF8DD',
                  weight='.012', tracking='-.018')
    for i, (src, cam) in enumerate([(a, 'Stage'), (b, 'Desk')]):
        shot = ET.SubElement(root, 'shot', src=src+'.blks', camera=cam, duration='4',
                             time='t' if a==b or i==0 else 't-4')
        if text:
            if name=='pitch':
                screens(shot, i)
            phrase = text[i]
            w = (1028, 835)[i]
            g = ET.SubElement(shot,'group', x='960', y='969', motion='rise(.08,19,.25) fadeIn(.08,.2) fadeOut(3.66,.25)')
            ET.SubElement(g,'rect', width=str(w), height='99', origin='center', radius='50', color='#121233')
            ET.SubElement(g,'circle', x=str(40-w//2), radius='11', color=['#FF6056','#53F3CA'][i])
            ET.SubElement(g,'text', style='words', x='14', y='-2', align='center', valign='middle').text=phrase
    write(root, name+'.reel')

def comparison():
    root = reel()
    ET.SubElement(root,'style', name='title', font='sans-medium', size='72', weight='.018', tracking='-.035')
    ET.SubElement(root,'style', name='name', font='sans-medium', size='43', weight='.012', tracking='-.015')
    def label(words,x,y,style,color):
        ET.SubElement(root,'text',x=str(x),y=str(y),align='center',valign='middle',style=style,color=color).text=words
    label('The workshop',960,112,'title','#FFF5D9')
    for column, (name, tint, srcs) in enumerate([
        ('Keyframed poses', '#FFAE7F', ['../studio','../studio']),
        ('Paired motion capture', '#53F3CA', ['continuous','continuous'])]):
        center = 488 + column*944
        label(name,center,231,'name',tint)
        for i, src in enumerate(srcs):
            ET.SubElement(root,'scene',src=src+'.blks',camera=('Stage','Desk')[i], x=str(center-464),
                y='284',width='928',height='522',time='t',
                **{'from':str(i*4),'to':str(4+i*4)})
    for t, caption in enumerate(['Kit makes her case','Otto pushes back']):
        ET.SubElement(root,'text',x='960',y='899',style='name',color='#FFF5D9',valign='middle',align='center',
                      **{'from':str(4*t),'to':str(4*t+4)}).text=caption
    ET.SubElement(root,'rect',x='266',y='984',width='1388',height='6',radius='3',color='#46436C')
    ET.SubElement(root,'rect',x='266',y='984',width='1388*t/8',height='6',radius='3',color='#53F3CA')
    write(root,'comparison.reel')

def main():
    captures()
    stage('explain','08',.87,4,1,{
        'Kit': (19,-78,18,70,[(0,-2,0,10),(.72,-5,0,24),(1.6,-2,0,32),(2.43,-3,1,18),(3.17,-6,0,22),(4,1,0,9)]),
        'Otto':(18,96,16,134,[(0,1,0,-6),(.87,-2,2,-14),(1.71,0,1,-9),(2.2,-4,-1,-11),(2.5,4,0,-12),(3.32,0,-1,-14),(4,2,1,-10)])})
    stage('counter','10',.16,4,.79,{
        'Kit': (19,-67,16,76,[(0,0,0,-5),(.92,-3,0,-10),(2,1,0,1),(3.11,-2,3,12),(4,-4,1,16)]),
        'Otto':(18,66,34,132,[(0,-3,1,-8),(.55,0,1,-14),(.88,-1,0,1),(1.17,0,0,-15),(1.52,-2,0,-4),(2.22,0,-2,-6),(3.17,-3,0,-12),(4,0,-1,-14)])})
    stage('continuous','08',5.72,8,1,{
        'Kit': (19,-76,16,58,[(0,0,0,18),(1,0,0,16),(2.66,5,0,-24),(3.5,0,0,-5),(4.1,-3,0,14),(5.5,-4,0,12),(6.64,-3,0,21),(8,-3,0,14)]),
        'Otto':(18,93,26,127,[(0,0,0,-4),(2,1,1,-5),(4,0,0,-9),(5.16,-3,0,1),(6.4,0,1,-7),(8,0,0,-11)])})
    lines = ('Your app ships only on my machine.', 'Why stop at one computer?')
    scene_pair('pitch','continuous','continuous',lines)
    scene_pair('argument','explain','counter',lines)
    scene_pair('uncut','continuous','continuous',None)
    comparison()
    test = reel()
    ET.SubElement(test, 'scene', src='continuous.blks', camera='Stage')
    for who in ('Kit', 'Otto'):
        ET.SubElement(test,'check',name=who+' shifts weight',over='max',min='2',
                      value=f'dist({who}.pelvis,{who}.pelvis@0)')
        ET.SubElement(test,'check',name=who+' gestures',over='max',min='25',
                      value=f'max(dist({who}.left_palm,{who}.left_palm@0),dist({who}.right_palm,{who}.right_palm@0))')
        ET.SubElement(test,'check',name=who+' clears desk',min='0',
                      value=f'min({who}.left_palm.z,{who}.right_palm.z) - 89.5')
        ET.SubElement(test,'check',name=who+' head in frame',min='90',max='1830',value=f'{who}.head.sx')
    write(test, 'verify.reel')

if __name__ == '__main__':
    main()
