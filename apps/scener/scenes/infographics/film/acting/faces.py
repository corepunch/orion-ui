"""Author reproducible silent speech and reactions on the two workshop takes."""
from random import Random
import xml.etree.ElementTree as ET

from direct import HERE, reel, write


def clip(scene, actor, action):
    name = actor.get('name') + action
    ET.SubElement(actor, 'layer', clip=name)
    return ET.SubElement(scene, 'clip', name=name)


def key(track, t):
    return ET.SubElement(track, 'key', t=f'{t:.4f}')


def blink(track, times):
    for t in times:
        key(track, t - .08)
        for frame in (t, t + .046):
            k = key(track, frame)
            for side in ('left', 'right'):
                ET.SubElement(k, 'joint', target=side+'_eye', scale='1.42 1 .13', pos='0 0 -.36')
        key(track, t + .17)


def brows(track, beats):
    for t, lift, asymmetry, tilt in beats:
        k = key(track, t)
        for side, sign in (('left', 1), ('right', -1)):
            height = lift + sign * asymmetry
            ET.SubElement(k, 'joint', target=side+'_brow',
                          pos=f'0 0 {height:.2f}', rot=f'0 {sign*tilt} 0')


def speak(track, seed, phrases):
    rng = Random(seed)
    for start, stop, count in phrases:
        lengths = [rng.uniform(.8, 1.24) for _ in range(count)]
        t = start
        key(track, t)
        for i, length in enumerate(lengths):
            duration = (stop - start) * length / sum(lengths)
            height = rng.uniform(1.7, 2.85) if i else 2.85
            width = rng.uniform(.53, .78) if i % 3 == 1 else rng.uniform(.92, 1.15)
            k = key(track, t + duration * rng.uniform(.36, .51))
            drop = (height - 1) * .45
            ET.SubElement(k, 'joint', target='mouth', scale=f'{width:.2f} 1 {height:.2f}',
                          pos=f'0 0 {-drop:.2f}')
            ET.SubElement(k, 'joint', target='jaw', pos=f'0 0 {-drop*.8:.2f}')
            t += duration
            k = key(track, t)
            if i + 1 < count and i % 3 == 0:
                ET.SubElement(k, 'joint', target='mouth', scale='.87 1 1.32', pos='0 0 -.13')


def take(source, name, speaker, camera, blinks, beats, phrases, seed):
    scene = ET.parse(HERE / (source + '.blks')).getroot()
    pos, look, fov = camera
    ET.SubElement(scene, 'camera', name=speaker+'Close', pos=pos, look=look, fov=fov)
    for actor in scene.findall('prefab'):
        who = actor.get('name')
        blink(clip(scene, actor, 'Blink'), blinks[who])
        brows(clip(scene, actor, 'Brows'), beats[who])
        if who == speaker:
            speak(clip(scene, actor, 'Speech'), seed, phrases)
    write(scene, name + '.blks')


def main():
    take('explain', 'proposal', 'Kit', ('65 -206 172', '-55 26 158', '19.9'),
         {'Kit': [.73, 2.68], 'Otto': [1.32, 3.64]},
         {'Kit': [(0, 0, 0, 0), (.48, .7, .35, 7), (1.3, .25, 0, 4),
                  (1.78, 1.13, -.15, 8), (2.43, -.4, 0, -13),
                  (3.4, .45, -.63, -6), (4, 0, 0, 0)],
          'Otto': [(0, 0, 0, 0), (1.7, .22, .45, 5), (3.4, .45, .6, 8)]},
         [(.21, 1.19, 3), (1.43, 2.27, 3), (2.45, 3.64, 4)], 182)
    take('counter', 'objection', 'Otto', ('-34 -111 165', '47 24 163', '24.6'),
         {'Kit': [1.28, 3.52], 'Otto': [.35, 2.54]},
         {'Kit': [(0, .45, -.63, -6), (1.4, .65, .56, 6), (3.28, 0, 0, 0)],
          'Otto': [(0, .45, .6, 8), (.62, 1.25, .42, 12), (1.2, .3, -.3, 6),
                   (1.86, -.4, 0, -10), (2.6, .25, .55, 2),
                   (3.43, 1.08, .45, 11), (4, .42, .32, 6)]},
         [(.42, 1.16, 2), (1.31, 2.1, 2), (2.31, 3.51, 4)], 198)
    cut = reel()
    previous = ET.parse(HERE / 'argument.reel')
    cut.append(previous.find('style'))
    for src, camera, duration, clock in (
        ('proposal', 'Stage', '1.5', 't'), ('proposal', 'KitClose', '2.5', 't'),
        ('objection', 'OttoClose', '1.625', 't-4'), ('objection', 'Desk', '2.375', 't-4')):
        ET.SubElement(cut, 'shot', src=src+'.blks', camera=camera, duration=duration, time=clock)
    for i, caption in enumerate(previous.findall('shot/group')):
        caption.set('from', str(i * 4))
        caption.set('to', str(i * 4 + 4))
        start = i * 4 + .08
        caption.set('motion', f'rise({start},19,.25) fadeIn({start},.2) fadeOut({i*4+3.66},.25)')
        cut.append(caption)
    write(cut, 'expressions.reel')


if __name__ == '__main__':
    main()
