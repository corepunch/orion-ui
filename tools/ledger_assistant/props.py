"""Small stage props. Geometry is local to the pivot of each moving part."""
from math import atan2, cos, degrees, hypot, radians, sin, tau

from model import VIEW_PITCH, VIEW_YAW

NAVY, INK, SLATE = '233559', '131D32', '567497'
PAPER, IVORY, WOOD = 'FFFEF3', 'FFE5AB', 'AB5934'
TEAL, AQUA, BLUE = '087E86', '41DEBF', '3972DA'
RED, PINK, GOLD, LEMON = 'E83547', 'FF8998', 'FF9D15', 'FFE754'
PURPLE, LILAC, GREEN = '6742B8', 'BC9FFF', '14BE74'


def build(m):
    def group(name, *parts):
        m.mesh(name)
        m.bone(name, (0, 0, 0), None)
        for part in parts:
            m.bone(part, (0, 0, 0), name)

    def form(bone, color, x, y, z, w, d, h, **kwargs):
        m.solid(bone, color, (x, y, z), (w, d, h), sides=12, rings=8, **kwargs)

    def box(bone, color, x, y, z, w, d, h, tilt=0):
        form(bone, color, x, y, z, w, d, h, shape=.29, tilt=tilt)

    def line(bone, color, y, points, r=1):
        m.tube(bone, color, [(x, y, z) for x, z in points], r, sides=8)

    def ring(bone, color, radius, thickness, y=0):
        m.tube(bone, color, [(radius*cos(i*tau/32), y, radius*sin(i*tau/32))
                             for i in range(32)], thickness, closed=True, sides=8)

    def sheet(bone, x, y, z, width, height):
        box(bone, PAPER, x, y, z, width, .75, height)
        for j in range(3):
            box(bone, SLATE, x-(j%2)*2, y-.8, z+height*.55-3*j, width-3-(j%2)*2, .28, .55)

    group('drive', 'disk')
    box('drive', NAVY, 0, 0, 0, 19, 8, 7)
    box('drive', SLATE, 0, -6, 0, 18, 3, 5.8)
    box('drive', INK, 0, -9, 1, 15, 1, 1.7)
    form('drive', AQUA, 13, -9.5, -3, 1.6, .7, 1.2)
    box('disk', BLUE, 0, 0, 0, 12, 1.7, 12)
    box('disk', NAVY, 0, -1.6, 7, 7, .55, 5)
    box('disk', PAPER, 1, -2.1, 7, 5, .42, 4)
    box('disk', INK, 3, -2.6, 7, 1.3, .26, 3)
    box('disk', IVORY, 0, -1.6, -6, 9.5, .56, 5.5)
    box('disk', RED, 0, -2.1, -2, 9, .3, 1.25)

    group('printer', 'feed', 'printout')
    box('printer', NAVY, 0, 0, 0, 19, 9, 10)
    box('printer', SLATE, 0, 1, 8, 16, 5, 6)
    box('printer', TEAL, 0, -4, 1, 20, 7, 8)
    box('printer', INK, 0, -11, -2, 15, 1, 3.2)
    form('printer', LEMON, 14, -11, 5, 1.6, .7, 1.6)
    box('feed', PAPER, 0, 0, 0, 12, .8, 10)
    sheet('printout', 0, 0, 0, 12, 9)
    box('printout', BLUE, 0, -.85, -4, 8, .35, 1.4)

    group('mailbox', 'flag', 'letter')
    box('mailbox', WOOD, 0, 0, -11, 3, 3, 13)
    box('mailbox', BLUE, 0, 0, 0, 18, 7, 12)
    box('mailbox', NAVY, 0, -7, 2, 14, 1, 2.1)
    box('flag', RED, 0, 0, 8, 1.6, 1, 9)
    box('flag', RED, 4, 0, 16, 5, 1.2, 3.4)
    form('flag', GOLD, 0, -1, 0, 2.5, 1, 2.5)
    box('letter', IVORY, 0, 0, 0, 12, 1, 8)
    line('letter', WOOD, -1, [(-11, 7), (0, -1), (11, 7)], .78)
    form('letter', RED, 0, -1.6, -1, 2.3, 1, 2.3)

    group('bin', 'lid', 'scrap')
    form('bin', TEAL, 0, 0, 0, 13, 10, 14, taper=-.15, shape=.38)
    for x in (-7, 0, 7):
        box('bin', AQUA, x, -9.6, -1, 1.1, .9, 9, x*.9)
    box('lid', NAVY, 14, 0, 0, 16.5, 11, 2.4)
    box('lid', TEAL, 14, 0, 3.3, 5, 4, 2.1)
    for x, z in ((-3, 1), (2, 3), (3, -2), (-2, -3)):
        form('scrap', PAPER, x, 0, z, 5, 4.5, 4.6, shape=.55, tilt=35*x)

    group('clipboard', 'tick_a', 'tick_b')
    box('clipboard', WOOD, 0, 0, 0, 16, 2, 21)
    sheet('clipboard', 0, -2.2, -.5, 13, 18)
    box('clipboard', NAVY, 0, -3.1, 18, 7, 1.2, 3.5)
    line('tick_a', GREEN, 0, [(0, 0), (6, -6)], 2.1)
    line('tick_b', GREEN, 0, [(0, 0), (12, 15)], 2.1)

    group('pad', 'pencil', 'ink')
    box('pad', TEAL, 0, 0, 0, 15, 2, 19)
    box('pad', PAPER, 0, -2.2, 0, 13, .7, 17)
    for x in (-9, -3, 3, 9):
        box('pad', NAVY, x, -3, 17, 1.4, 1, 3.5)
    line('ink', BLUE, 0, [(0, 0), (4, 4), (6, -2), (10, 1), (12, -3), (18, 0)], 1.1)
    form('pencil', NAVY, 0, 0, 1.6, 1.25, 1.25, 2, taper=-.68)
    form('pencil', IVORY, 0, 0, 4.3, 2.1, 2, 3.1, taper=-.5)
    box('pencil', GOLD, 0, 0, 16, 2.6, 2.5, 10.6)
    box('pencil', SLATE, 0, 0, 26, 2.7, 2.6, 1.8)
    box('pencil', PINK, 0, 0, 29, 2.5, 2.4, 2)

    group('glass')
    box('glass', WOOD, 0, 0, -19, 3, 3, 9)
    box('glass', GOLD, 0, 0, -13.6, 3.4, 3.4, 2)
    ring('glass', NAVY, 12, 2.4)
    ring('glass', AQUA, 11, 1, -1.9)
    line('glass', PAPER, -2, [(-7, 3), (-5, 6), (-2, 7)], 1.1)

    group('workbench', 'hammer', 'nail')
    box('workbench', WOOD, 0, 0, 0, 18, 7, 6)
    box('workbench', IVORY, 0, 0, 5, 19, 8, 2)
    box('nail', INK, 0, 0, -7, 1.6, 1.6, 7)
    box('nail', SLATE, 0, 0, 0, 4, 3, 1.5)
    box('hammer', GOLD, 11, 0, 0, 12, 2, 2.3)
    box('hammer', SLATE, 0, 0, 0, 5, 4, 7.5)
    box('hammer', NAVY, 0, 0, -6, 6, 4.5, 2.1)

    group('bulb', 'glow')
    form('bulb', LEMON, 0, 0, 0, 10, 9, 12, taper=-.19)
    for z in (-12, -15):
        box('bulb', SLATE, 0, 0, z, 5, 4, 1.5)
    line('bulb', GOLD, -8, [(-4, 1), (0, -5), (4, 1)], 1.25)
    for i in range(-2, 3):
        a = i*.77
        box('glow', GOLD, 18*sin(a), 0, 18*cos(a), 1.4, 1.4, 3.4, i*44)

    group('laptop', 'screen')
    m.bone('cursor', (0, 0, 0), 'screen')
    box('laptop', SLATE, 0, 0, 0, 21, 12, 2.4)
    box('laptop', INK, 0, -2, 2.3, 16, 8, .5)
    box('screen', NAVY, 0, 0, 13, 20, 1.8, 13.5)
    box('screen', INK, 0, -1.8, 13, 17, .45, 11)
    line('screen', AQUA, -2.5, [(-12, 18), (-6, 13), (-12, 8)], 1.45)
    box('cursor', AQUA, 0, 0, 0, 5, .8, 1.25)

    group('palette', 'brush')
    form('palette', IVORY, 0, 0, 0, 18, 3, 14, tilt=-18)
    form('palette', WOOD, 7, -2.5, -4, 3.3, .9, 3.5)
    for x, z, color in ((-11, -4, BLUE), (-8, 4, GREEN), (0, 8, GOLD), (9, 7, RED)):
        form('palette', color, x, -3.2, z, 3.8, 1.6, 3.5)
    box('brush', WOOD, 0, 0, 17, 2, 2, 10.5)
    box('brush', SLATE, 0, 0, 8, 3.5, 3, 3)
    form('brush', RED, 0, 0, 3, 4, 3.5, 5, taper=-.52)

    group('hat')
    form('hat', PURPLE, 0, 0, 0, 23, 18, 3.2)
    form('hat', PURPLE, 0, 0, 11, 9, 8, 13, taper=.98, lean=-5)
    form('hat', GOLD, -2.7, 0, 4, 14, 12, 2.6)
    for x, z in ((-4, 13), (2, 9)):
        form('hat', LILAC, x, -9, z, 1.7, 1.4, 1.7)
    group('wand', 'star')
    box('wand', PURPLE, 0, 0, 14, 1.65, 1.65, 15)
    for i in range(5):
        a = tau*i/5
        form('star', LEMON, 4*sin(a), 0, 4*cos(a), 3.4, 2.7, 5.8, taper=.65, tilt=i*72)

    group('orbit', 'electron')
    for i in range(3):
        points = []
        a = i*tau/6
        for j in range(40):
            u = tau*j/40
            x, z = 45*cos(u), 15*sin(u)
            points.append((x*cos(a)-z*sin(a), 42*sin(u), z*cos(a)+x*sin(a)))
        m.tube('orbit', ('FFD553','54E8E3','BD9AFE')[i], points, 1.15, True, 8)
    form('electron', RED, 0, 0, 0, 4.8, 4.8, 4.8)

    group('coil')
    points = []
    for i in range(97):
        a = i*tau/24
        r = 28-14*i/96
        points.append((r*cos(a), r*sin(a), 18*i/96))
    m.tube('coil', GOLD, points, 2.6, sides=8)

    group('sleep', 'dream')
    for name in ('sleep', 'dream'):
        line(name, BLUE, 0, [(-4, 5), (4, 5), (-4, -5), (4, -5)], 1.55)


# Each entry lists only the meshes the action can use, in addition to the body.
SETS = {
    'SAVE': ('drive',), 'PRINT': ('printer',), 'SENDMAIL': ('mailbox',),
    'EMPTYTRASH': ('bin',), 'CHECKINGSOMETHING': ('clipboard',), 'WRITING': ('pad',),
    'SEARCHING': ('glass',), 'PROCESSING': ('workbench',), 'THINKING': ('bulb',),
    'GETTECHY': ('laptop',), 'GETARTSY': ('palette',), 'GETWIZARDY': ('hat', 'wand'),
    'IDLEATOM': ('orbit',), 'IDLEROPEPILE': ('coil',), 'IDLESNOOZE': ('sleep',),
}


def ease(t, start, end):
    v = min(1, max(0, (t-start)/(end-start)))
    return v*v*(3-2*v)


SOCKETS = {
    'pip': ('left_paw', (-24, -16, 13)), 'quill': ('left_arm', (-32, -5, 16)),
    'tally': ('left_wrist', (-36, -1, 20)), 'dot': ('head', (-29, -7, 42)),
}


def pose(model, keys, actor, clip, t):
    """Prop roots are staged in the view plane. Moving parts inherit their root."""
    p = ease(t, 0, .23)*ease(t, 1, .80)
    swing = sin(t*tau*2)*p
    u = ease(t, .21, .79)
    x, y, z = model.world_point(keys, *SOCKETS[actor])
    a = radians(-VIEW_YAW)
    front = sin(a)*x-cos(a)*y
    grip_x = cos(a)*x+sin(a)*y
    grip_z = cos(VIEW_PITCH)*z-sin(VIEW_PITCH)*front
    grip_depth = sin(VIEW_PITCH)*z+cos(VIEW_PITCH)*front

    def stage(name, x, height, size, roll=0, depth=28, pitch=0, yaw=0):
        front = cos(VIEW_PITCH)*depth-sin(VIEW_PITCH)*height
        position = (cos(a)*x+sin(a)*front, sin(a)*x-cos(a)*front,
                    cos(VIEW_PITCH)*height+sin(VIEW_PITCH)*depth)
        keys[name] = ((pitch-degrees(VIEW_PITCH), roll, yaw-VIEW_YAW), position, (size,)*3)

    def part(name, x, y, z, roll=0, pitch=0, scale=(1, 1, 1)):
        # Collapse subpixel details before their inverse normal scales diverge.
        scale = tuple(s if s >= .001 else 0 for s in scale)
        keys[name] = ((pitch, roll, 0), (x, y, z), scale)

    def aim(name, root, x, z, length, horizontal=False):
        # Match the tip to its work surface and the handle to the projected grip.
        (pitch, roll, yaw), (rx, ry, rz), _ = keys[root]
        center_x = cos(a)*rx+sin(a)*ry
        center_z = cos(VIEW_PITCH)*rz-sin(VIEW_PITCH)*(sin(a)*rx-cos(a)*ry)
        b = radians(roll)
        dx, dz = grip_x-center_x, grip_z-center_z
        dx, dz = dx*cos(b)-dz*sin(b)-x, dx*sin(b)+dz*cos(b)-z
        angle = degrees(atan2(dx, dz))-(90 if horizontal else 0)
        stretch = max(.7, min(1.65, hypot(dx, dz)/length))
        size = (stretch, 1, 1) if horizontal else (1, 1, stretch)
        part(name, x, -5, z, angle, scale=size)

    if clip == 'SAVE':
        down = ease(t, .36, .69)
        stage('drive', -57, 13, p, pitch=13)
        part('disk', 0, 0, 32-32*down, -14*(1-ease(t, .2, .4)), scale=(1-.36*down, 1, 1-.85*down))
    elif clip == 'PRINT':
        stage('printer', -57, 24, p, pitch=6)
        part('feed', 0, 0, 24-23*ease(t, .22, .58))
        output = ease(t, .4, .76)
        part('printout', 0, -13, -2-8*output, pitch=18, scale=(1, 1, output))
    elif clip == 'SENDMAIL':
        stage('mailbox', -57, 30, p)
        part('flag', 12, -9, 0, -90*(1-ease(t, .63, .78)))
        fly = ease(t, .17, .65)
        post = ease(t, .55, .68)
        part('letter', 39*(1-fly), -14+12*post, 2+25*sin(fly*tau/2),
             19*sin(fly*tau), pitch=80*post, scale=(1, 1, 1-.9*post))
    elif clip == 'EMPTYTRASH':
        stage('bin', -57, 18, p, pitch=6)
        lid = ease(t, .15, .31)*ease(t, .8, .61)
        part('lid', -14, 0, 15, -87*lid)
        toss = ease(t, .28, .63)
        part('scrap', 42*(1-toss), -3, 26*(1-toss)+25*sin(toss*tau/2), 310*toss)
    elif clip == 'CHECKINGSOMETHING':
        stage('clipboard', -52, 28, p, -8+4*swing)
        start = ease(t, .3, .46)
        finish = ease(t, .46, .71)
        part('tick_a', -9, -4, -5, scale=(start, start, start))
        part('tick_b', -3, -4, -11, scale=(finish, finish, finish))
    elif clip == 'WRITING':
        stage('pad', -52, 24, p, -6)
        part('ink', -9, -4, 1, scale=(u, u, u))
        aim('pencil', 'pad', -9+18*u, 1, 21)
    elif clip == 'SEARCHING':
        angle = -23+21*swing
        stage('glass', grip_x+23*p*sin(radians(angle)), grip_z+23*p*cos(radians(angle)),
              p, angle, depth=grip_depth+3)
    elif clip == 'PROCESSING':
        stage('workbench', -52, 10, p)
        hit = 0
        for at in (.32, .51, .70):
            hit += ease(t, at-.04, at)
        z = 20-4*hit
        part('nail', -6, 0, z)
        lift = 1-min(1, sum(ease(t, at-.09, at)*ease(t, at+.09, at) for at in (.32, .51, .70)))
        aim('hammer', 'workbench', -6+7*lift, z+9+14*lift, 21, True)
    elif clip == 'THINKING':
        amount = ease(t, .32, .51)
        stage('bulb', -52, 55, p*amount, -8+7*swing)
        rays = ease(t, .46, .56)*(.92+.09*sin(tau*5*t))
        part('glow', 0, 0, 0, scale=(rays,)*3)
    elif clip == 'GETTECHY':
        stage('laptop', -57, 11, p, pitch=22)
        opened = ease(t, .18, .38)*ease(t, .86, .73)
        part('screen', 0, 9, 3, pitch=83*(1-opened)-18*opened)
        part('cursor', 4, -2.5, 8, scale=(.6+.4*cos(4*tau*t), 1, 1))
    elif clip == 'GETARTSY':
        stage('palette', -52, 21, p, -7*swing)
        aim('brush', 'palette', -9*cos(tau*u), 7+11*sin(tau*u)**2, 20)
    elif clip == 'GETWIZARDY':
        top = {'tally': 63, 'quill': 69, 'pip': 67, 'dot': 69}[actor]
        stage('hat', -4 if actor == 'pip' else 0, top+3, p*.92, -7, depth=13)
        stage('wand', grip_x, grip_z-3*p, p, -24+17*swing, depth=grip_depth+3)
        part('star', 0, 0, 31, 144*u, scale=(1+.2*swing,)*3)
    elif clip == 'IDLEATOM':
        stage('orbit', 0, 44, p*.97, 120*u, depth=8)
        part('electron', 45*cos(2*tau*u), 42*sin(2*tau*u), 15*sin(2*tau*u))
    elif clip == 'IDLEROPEPILE':
        stage('coil', 0, 9, p*1.8, depth=5, pitch=22, yaw=720*u)
    elif clip == 'IDLESNOOZE':
        stage('sleep', -42-6*u, 52+17*u, p*(.75+.2*u), 12*swing)
        part('dream', -11, 0, 15, -15, scale=(.65*ease(t, .30, .58),)*3)
