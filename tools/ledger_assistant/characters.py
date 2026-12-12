"""Write the four rigged Ledger assistants as MODL v200 files."""
import argparse
from math import cos, sin, tau
from pathlib import Path

from model import Model
import actions
import props

INK, BLACK, WHITE = '233146', '101A2D', 'FFFEF6'
CREAM, HONEY, GOLD = 'FFF0CC', 'FFB230', 'D07824'
MINT, TEAL, DEEP = '5CE1C5', '158C91', '115768'
CORAL, ORANGE, RUST = 'FF6454', 'FF8037', 'CB4221'
SIDES = ((-1, 'left'), (1, 'right'))


def blend(a, b, axis, low, high):
    def weights(p):
        t = (p[axis] - low) / (high - low)
        if t <= 0:
            return {a: 1}
        if t >= 1:
            return {b: 1}
        return {a: 1-t, b: t}
    return weights


def eyes(m, center, y, z, spacing, size, brow_y, brow_z, pitch=0, narrow=False):
    for sign, side in SIDES:
        x = center + spacing*sign
        eye, brow = side+'_eye', side+'_brow'
        m.bone(eye, (x, y, z), 'head')
        m.bone(brow, (x, brow_y, brow_z), 'head')
        width = .59 if narrow else .84
        m.solid(eye, '090E19', (x, y, z), (size*width, size*.54, size), pitch=pitch, shape=.86)
        m.solid(eye, WHITE, (x-size*.19, y-size*.49, z+size*.29), (size*.19,)*3, sides=12, rings=8)
        m.solid(brow, INK, (x, brow_y, brow_z), (3.85, 1.15, 1.08), tilt=sign*9)


def smile(m, x, y, z, width):
    m.bone('mouth', (x, y, z), 'head')
    # The closed jaw rests inside the line of the smile.
    m.bone('jaw', (x, y, z), 'head')
    m.solid('jaw', '251426', (x, y-.34, z), (width*.72, .58, .38))
    m.solid('jaw', 'F66772', (x, y-.75, z-.19), (width*.40, .13, .12))
    for sign, side in SIDES:
        m.bone(side+'_lip', (x+sign*width, y, z+2), 'mouth')

    def lips(p):
        t = min(1, abs(p[0]-x)/width)**1.5
        return {'mouth': 1-t, 'left_lip' if p[0] < x else 'right_lip': t}

    m.tube(lips, '1F1521', [(x+i*width/6, y, z+2*(i/6)**2) for i in range(-6, 7)], .98)


def tally(m):
    m.bone('head', (0, 0, 13))
    m.bone('paper', (0, 1, 65), 'head')
    for s, side in SIDES:
        m.solid('base', INK, (s*14, -2, 5), (10, 12, 5), shape=.67)
        m.solid(blend('base', 'head', 2, 8, 15), DEEP, (s*14, 0, 10), (6, 6, 7))
        arm = side + '_arm'
        m.bone(arm, (s*28, 0, 36), 'head')
        m.bone(side+'_wrist', (s*35, 0, 23), arm)
        m.solid('head', DEEP, (s*28, 0, 36), (5, 7, 7))
        m.solid(blend(side+'_wrist', arm, 2, 20, 27), INK, (s*32, 0, 29), (3.4, 3.4, 11), tilt=-s*25)
        m.solid(side+'_wrist', MINT, (s*36, -1, 20), (6.4, 6.4, 7), tilt=-s*20)
        m.solid(side+'_wrist', MINT, (s*32, -5, 20), (3.4, 3.3, 4.3), tilt=-s*15)
    m.solid('head', TEAL, (0, 2, 38), (28, 14, 27), shape=.32)
    m.solid('head', MINT, (0, -3, 38), (28, 13, 27), shape=.32)
    eyes(m, 0, -16, 48, 11.5, 5.95, -15.6, 57, narrow=True)
    smile(m, 0, -16.3, 41.5, 4.7)
    for i in range(4):
        for j in range(2):
            color = (CORAL if j else HONEY) if i == 3 else (WHITE if j else CREAM)
            m.solid('head', color, ((i-1.5)*11, -16, 20.5+j*8), (4.45, 2.2, 3), shape=.45, sides=16, rings=10)
    m.solid('head', DEEP, (0, 1, 64.5), (16, 3, 1.5), shape=.45)
    m.solid(blend('head', 'paper', 2, 63, 71), CREAM, (0, 1, 71), (12, .95, 8.5), pitch=-14, shape=.18)
    for i, w in enumerate((6, 9, 7)):
        m.solid('paper', '988476', (w-9, -.88+i*.75, 69+i*3), (w, .35, .48), pitch=-14, shape=.4)


def quill(m):
    m.bone('head', (0, 0, 39))
    m.solid(blend('base', 'head', 2, 28, 44), DEEP, (0, 1, 29), (26, 20, 25), taper=.13)
    m.solid('base', CREAM, (0, -8, 25), (20, 14, 18))
    for z, xs in ((16, [-4, 4]), (23, [-8, 0, 8])):
        for x in xs:
            m.solid('base', 'DF9B58', (x, -21.7+(x*x+(z-25)**2)*.019, z), (2, 1, 3), taper=-.28)
    for s, side in SIDES:
        m.bone(side+'_arm', (s*24, 0, 36), 'base')
        m.solid(side+'_arm', TEAL, (s*27, -3, 25), (8, 12, 17), tilt=-s*24, taper=-.27)
        m.solid('base', GOLD, (s*12, -4, 7), (5, 6, 6))
        for i in (-1, 0, 1):
            m.solid('base', HONEY, (s*13+3.9*i, -8, 4), (3.5, 8, 4))
        m.solid('head', DEEP, (s*20, 1, 66), (8, 9, 15), tilt=s*29, taper=.59)
    m.solid('head', DEEP, (0, 0, 51), (31, 21, 23), shape=.81)
    for s, _ in SIDES:
        m.solid('head', CREAM, (s*11.4, -12, 51), (16.6, 11, 17), tilt=s*13)
        m.solid('head', 'F49B76', (s*19, -20.6, 44), (4, 1.5, 2))
        m.tube('head', 'AC5726', [(s*12+11*cos(t*tau/40), -24, 53+11*sin(t*tau/40))
                                  for t in range(40)], 1.65, True)
        m.tube('head', HONEY, [(s*12+11*cos(t*tau/40), -24.9, 53+11*sin(t*tau/40))
                               for t in range(40)], 1.05, True)
    eyes(m, 0, -22.8, 53, 12, 6.2, -25.5, 60.5)
    m.bone('jaw', (0, -22, 45), 'head')
    m.solid('jaw', GOLD, (0, -23.6, 42), (3.9, 4.4, 4.9), taper=-.45)
    m.solid('head', HONEY, (0, -24.4, 46), (4.3, 5, 4.4), taper=-.54)
    for x in (-5, 0, 5):
        m.solid('head', TEAL, (x, -14, 69-abs(x)*.25), (2.2, 2.1, 4), tilt=x*4)


def pip(m):
    m.bone('head', (-4, 0, 39))
    m.bone('tail', (13, 10, 8))
    m.bone('tip', (34, 10, 30), 'tail')
    m.solid(blend('tail', 'tip', 2, 20, 36), ORANGE, (28, 10, 23), (13, 12, 25), tilt=41, taper=-.23)
    m.solid('tip', CREAM, (41, 10, 39), (10, 10, 17), tilt=21, taper=.56, lean=-3)
    m.solid(blend('base', 'head', 2, 27, 43), RUST, (-4, 2, 24), (20, 16, 22), taper=.23)
    for s, side in SIDES:
        m.solid('base', '57323B', (-4+s*14, -10, 6), (9, 11, 6))
        m.bone(side+'_ear', (-4+s*17, 0, 60), 'head')
        m.solid(side+'_ear', RUST, (-4+s*19, 0, 65), (10, 9, 16), tilt=s*17, taper=.52)
        m.solid(side+'_ear', '642D38', (-4+s*19, -5, 66), (6.9, 5.1, 11), tilt=s*17, taper=.52)
    m.solid('head', ORANGE, (-4, 0, 50), (28, 20, 21), taper=.12)
    for s, _ in SIDES:
        m.solid('head', CREAM, (-4+s*12, -9.5, 41.5), (10, 10, 18), tilt=s*66, taper=.38)
    m.solid('head', CREAM, (-4, -18, 42), (11, 8, 8))
    m.solid('head', INK, (-4, -25, 45), (4.8, 3.4, 3.6), taper=-.29)
    m.solid('head', WHITE, (-5, -27.9, 46.5), (1.3, .52, .68))
    smile(m, -4, -25.8, 39, 3.6)
    eyes(m, -4, -18.4, 51, 10.8, 5.35, -17.25, 58.6)
    m.solid('base', CREAM, (-4, -7, 21), (13, 10.5, 14), taper=.24)
    for s, side in SIDES:
        arm, elbow, paw = side+'_arm', side+'_elbow', side+'_paw'
        m.bone(arm, (-4+s*15, -7, 29))
        m.bone(elbow, (-4+s*19, -11, 21), arm)
        m.bone(paw, (-4+s*20, -15, 15), elbow)
        m.solid(arm, ORANGE, (-4+s*17, -9, 25), (5.8, 6, 9.5), tilt=-s*24, pitch=-26)
        m.solid(blend(paw, elbow, 2, 14, 19), RUST, (-4+s*19.5, -13, 18),
                (5.25, 5.2, 7.8), tilt=-s*9, pitch=-31)
        m.solid(paw, '57323B', (-4+s*20, -16, 13), (5.7, 5.4, 6.4), taper=-.08)
        m.solid(paw, '57323B', (-4+s*16, -18, 14), (3.2, 3.2, 3.7))


def dot(m):
    m.bone('stem', (1, 0, 12))
    m.bone('elbow', (15, 0, 30), 'stem')
    m.bone('head', (0, 0, 48), 'elbow')
    m.bone('cord', (23, 0, 39), 'head')
    m.solid('base', INK, (0, 1, 4), (25, 19, 4), shape=.65)
    m.solid('base', HONEY, (0, 1, 8), (24.5, 18.5, 6), shape=.75)
    m.solid('base', CORAL, (-11, -8, 13), (4.2, 4.2, 2.5), shape=.53)
    for x in (-3, 3):
        m.solid('stem', GOLD, (x+8, 2, 21), (2, 3, 16), tilt=34, shape=.72)
        m.solid('elbow', TEAL, (x+8, 2, 39), (2, 3, 15), tilt=-40, shape=.72)
    for x, z in ((1, 12), (15, 30)):
        m.solid('stem', INK, (x, 0, z), (7, 5, 7))
        m.solid('stem', HONEY, (x, -4, z), (4, 2, 4))
    m.solid('head', GOLD, (0, 0, 70), (11, 10, 6), shape=.6)
    m.solid('head', TEAL, (0, 0, 75), (5, 5, 4), shape=.55)
    m.solid('head', HONEY, (0, 0, 56), (27, 19, 18), taper=.37, shape=.63)
    m.solid('head', GOLD, (0, 0, 43), (33, 23, 4), shape=.56)
    m.solid('head', 'FFE99C', (0, 0, 40.2), (32, 22, 3.7), shape=.62)
    eyes(m, 0, -18.4, 56, 10.5, 5.25, -14.8, 64.3, pitch=-23, narrow=True)
    smile(m, 0, -21.2, 50.5, 4.2)
    m.solid(blend('cord', 'head', 2, 36, 41), GOLD, (23, 0, 30), (1, 1, 11), shape=.45)
    m.solid('cord', CORAL, (23, 0, 19), (4, 4, 5), taper=.25)


def reaction(build, clip, t):
    if t == 0 or t == 1:
        return {}
    keys = {}

    def key(name, roll=0, pitch=0, yaw=0, move=(0, 0, 0), scale=(1, 1, 1)):
        keys[name] = ((pitch, roll, yaw), move, scale)

    def peak(center, half_width):
        return .5 + .5*cos(min(1, abs(t-center)/half_width)*tau/2)

    # Anticipate, hold and settle. Eyes lead head turns and accessories follow.
    p = min(1, 1.75*sin(t*tau/2)**2)
    lead = peak(.30, .30) + .75*peak(.71, .29)
    follow = sin(2*tau*(t-.09))*p
    beat = peak(.29, .20) + peak(.68, .21)
    wave = clip == 'WAVE'
    point = clip == 'EXPLAIN'
    read = clip == 'CHECKINGSOMETHING'
    listen = clip == 'HEARING_1'
    puzzle = clip == 'IDLEHEADSCRATCH'
    surprise = clip in ('ALERT', 'GETATTENTION')
    cheer = clip == 'CONGRATULATE'
    speak = clip == 'EXPLAIN'
    blink = peak(.77, .078)
    roll = (7 if wave else -11 if read or point else 15 if puzzle else -9 if listen else 0)*p
    pitch = (11*p if read else -8*p if listen or point else -9*lead if surprise else
             12*beat-4*p if cheer or speak else -4*p)
    yaw = (-19*p if point else -12*p+9*follow if read else 6*follow)
    key('head', roll, pitch, yaw)
    look = -1.35*lead if point or read else .7*follow
    wide = 1+.17*lead*surprise-.22*p*read-.31*beat*cheer
    for s, side in SIDES:
        squint = .32*p if puzzle and s == 1 else 0
        key(side+'_eye', move=(look, 0, -.72*p if read else .6*lead),
            scale=(1, 1, (wide-squint)*(1-.91*blink)))
        raise_by = (1.7*lead if surprise else -s*1.6*p if puzzle else
                    -.85*p if read else .96*beat if speak or cheer else .55*p)
        if build == quill:
            raise_by *= .55
        depth = (.52 if build == dot else .42 if build == pip else 0)*raise_by
        key(side+'_brow', s*(-19*p if read else 14*p if puzzle or surprise else -10*beat),
            move=(look*.45, depth, raise_by), scale=(1, 1, 1+.17*surprise*lead))
    opening = (beat if speak else lead if surprise else .95*p if cheer else 0)
    if build == quill:
        key('jaw', pitch=28*opening, move=(0, 0, -1.25*opening))
    else:
        width = 1 + .26*cheer*beat - .61*surprise*lead - .25*puzzle*p
        key('mouth', move=(0, 0, -.48*opening), scale=(width, 1, 1+.40*opening))
        spread = 1+opening*(-.34 if surprise else .15 if cheer else -.06)
        gape = (.58 if build == pip else 1)*opening
        key('jaw', move=(0, -.25*opening, .28*opening), scale=(spread, 1, 1+6*gape))
        for s, side in SIDES:
            dz = -3.4*p if puzzle else -2*p if read else .75*beat if cheer else -1.25*opening
            key(side+'_lip', move=(0, 0, dz + s*.55*p*puzzle))
    if build in (tally, quill):
        swing = sin(3*tau*t)*p
        right = (103*p+16*swing if wave or clip == 'GETATTENTION' else
                 66*beat if cheer else 35*lead if surprise else 18*p if puzzle else 0)
        left = (84*p+8*follow if point else 55*p if read else 66*beat if cheer else 27*lead if surprise else 0)
        key('right_arm', -right, pitch=-9*p)
        key('left_arm', left, pitch=-8*p)
        if build == tally:
            key('right_wrist', -24*swing if wave else -right*.12)
            key('left_wrist', left*.19)
            key('paper', 5*follow, pitch=8*follow, move=(0, 0, 2*lead if cheer else 0))
    elif build == pip:
        key('tail', -13*p-6*follow)
        key('tip', -13*sin(2*tau*(t-.17))*p)
        for s, side in SIDES:
            key(side+'_ear', s*(12*p if puzzle else -8*lead if surprise else 7*follow))
            if s == 1 and puzzle:
                key('right_arm', pitch=-55*p, yaw=-42*p)
                key('right_elbow', pitch=-54*p)
                key('right_paw', 10*follow)
                continue
            reach = s == -1 and (wave or clip == 'GETATTENTION')
            guide = s == -1 and (point or read)
            lift = (92*p if reach else 64*p if guide else 72*beat if cheer else
                    24*lead if surprise else 9*p)
            bend = (38*p+15*sin(3*tau*t)*p if reach else 14*p if guide else 24*beat if cheer else 0)
            key(side+'_arm', -s*lift, pitch=-12*p)
            key(side+'_elbow', -s*bend, pitch=-9*lead)
            key(side+'_paw', 23*follow if reach else -s*8*lead)
    else:
        key('stem', -8*p+3*follow)
        key('elbow', 12*p if listen or read else 6*follow)
        key('cord', 22*follow+5*p)
    return keys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--check', action='store_true', help='verify the existing models without writing')
    args = parser.parse_args()
    if not args.check:
        args.output.mkdir(parents=True, exist_ok=True)
    for build in (tally, quill, pip, dot):
        m = Model()
        build(m)
        props.build(m)

        def sample(clip, t):
            keys = actions.animate(m, build.__name__, clip, t, lambda name, u: reaction(build, name, u))
            if clip in props.SETS and 'base' in keys:
                raise ValueError(f'{clip} must keep the actor anchored at its original size')
            return keys

        for clip, frames in actions.CLIPS.items():
            m.clip(clip, frames, 25, lambda t: sample(clip, t), props.SETS.get(clip, ()))
        path = args.output / (build.__name__ + '.mdl')
        data = m.encode()
        if len(data) > 8 * 1024 * 1024:
            parser.error(f'{path} exceeds the 8 MiB sprite limit')
        if args.check:
            if not path.is_file() or path.read_bytes() != data:
                parser.error(f'{path} is missing or stale')
        else:
            path.write_bytes(data)
        print(path.name, len(m.bones), 'bones,', len(m.meshes), 'meshes,',
              len(actions.CLIPS), 'clips,', len(data), 'bytes')


if __name__ == '__main__':
    main()
