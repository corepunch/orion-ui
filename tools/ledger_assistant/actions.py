"""Choreography at 25 Hz. Positive screen Y means up."""
from math import cos, sin, tau

import props
from props import ease

DIRECTIONS = {'LEFT': (-1, 0), 'RIGHT': (1, 0), 'UP': (0, 1), 'DOWN': (0, -1),
              'UPLEFT': (-1, 1), 'UPRIGHT': (1, 1), 'DOWNLEFT': (-1, -1), 'DOWNRIGHT': (1, -1)}
CLIPS = {
    'RESTPOSE': 1, 'SHOW': 14, 'HIDE': 14, 'GREETING': 44, 'GOODBYE': 44,
    'WAVE': 42, 'ALERT': 31, 'GETATTENTION': 36, 'CONGRATULATE': 41,
    'BEGINSPEAKING': 28, 'EXPLAIN': 42, 'HEARING_1': 28, 'GESTURETOCHARACTER': 35,
    **{'GESTURE'+d: 34 for d in ('LEFT', 'RIGHT', 'UP', 'DOWN')},
    **{'LOOK'+d: 26 for d in DIRECTIONS},
    'CHECKINGSOMETHING': 48, 'WRITING': 54, 'THINKING': 52, 'SEARCHING': 53,
    'PROCESSING': 56, 'SAVE': 48, 'PRINT': 57, 'SENDMAIL': 58, 'EMPTYTRASH': 55,
    'GETARTSY': 56, 'GETTECHY': 58, 'GETWIZARDY': 59,
    'IDLE1_1': 58, 'IDLEFINGERTAP': 39, 'IDLESIDETOSIDE': 48, 'IDLEEYEBROWRAISE': 33,
    'IDLEHEADSCRATCH': 39, 'IDLEATOM': 73, 'IDLEROPEPILE': 62, 'IDLESNOOZE': 74,
    'IDLE2': 52, 'IDLE3': 69, 'IDLEHIT': 69,
}


def gesture(keys, actor, x, y, p, bend=0):
    if actor == 'dot':
        keys['stem'] = ((0, 12*x*p, 0), (0, 0, 0), (1, 1, 1))
        keys['elbow'] = ((0, (6*x+13*y)*p, 0), (0, 0, 0), (1, 1, 1))
        return
    for s, side in ((-1, 'left'), (1, 'right')):
        if x and s != x:
            continue
        angle = (67 if x else 124 if y > 0 else 8) * p
        keys[side+'_arm'] = ((-14*p, -s*angle, 0), (0, 0, 0), (1, 1, 1))
        if actor == 'pip':
            keys[side+'_elbow'] = ((-13*p, -s*(10*p+bend), 0), (0, 0, 0), (1, 1, 1))
        if actor in ('tally', 'pip'):
            keys[side+('_wrist' if actor == 'tally' else '_paw')] = (
                (0, -s*(12*p+bend), 0), (0, 0, 0), (1, 1, 1))


def gaze(keys, actor, x, y, blink=0, brow=0, roll=0, nod=0):
    keys['head'] = ((-13*y+nod, roll, 23*x), (0, 0, 0), (1, 1, 1))
    for sign, side in ((-1, 'left'), (1, 'right')):
        depth = .46 if actor in ('dot', 'pip') else 0
        keys[side+'_eye'] = ((0, 0, 0), (1.55*x, depth*y, 1.15*y), (1, 1, 1-.93*blink))
        lift = (.53 if actor == 'quill' else 1)*(brow+.65*y)
        keys[side+'_brow'] = ((0, sign*brow*6, 0), (.7*x, depth*lift, lift), (1, 1, 1))


def idle(keys, actor, clip, t, p):
    def peak(center, width):
        return .5+.5*cos(min(1, abs(t-center)/width)*tau/2)

    blink = peak(.72, .07)
    sway = sin(t*tau)*p
    tap = sin(4*tau*t)**2*p
    if clip in ('IDLE1_1', 'IDLEHIT'):
        gaze(keys, actor, -.43*sway, .21*sway, blink+peak(.20, .06),
             1.25*peak(.41, .15), -5*sway)
        if clip == 'IDLEHIT':
            gesture(keys, actor, 1, 0, .35*tap, 15*tap)
    elif clip == 'IDLEEYEBROWRAISE':
        gaze(keys, actor, .18*p, .12*p, blink, 2.45*p, 6*p)
        keys['left_brow'] = ((0, -18*p, 0), (0, 0, -.55*p), (1, 1, 1))
    elif clip == 'IDLEFINGERTAP':
        gaze(keys, actor, -.3*p, -.5*p, blink, -.75*p, 2*tap)
        gesture(keys, actor, -1, 0, .22*p+.14*tap, 22*tap)
        if actor == 'dot':
            keys['cord'] = ((0, 20*tap, 0), (0, 0, 0), (1, 1, 1))
    elif clip == 'IDLESIDETOSIDE':
        gaze(keys, actor, .65*sway, 0, blink, 0, -10*sway)
        keys['base'] = ((0, 0, 0), (8*sway, 0, 0), (1, 1, 1))
    elif clip in ('IDLE2', 'IDLE3', 'IDLESNOOZE'):
        yawn = peak(.50, .33)
        deep = clip != 'IDLE2'
        gaze(keys, actor, 0, -.85*p if deep else .7*yawn, p if deep else .84*yawn,
             -p, (12+2*cos(t*tau*3))*p if deep else -6*yawn, 3*sway)
        if deep:
            keys['head'] = (keys['head'][0], (0, 0, 0), (1, 1, 1-.09*p+.022*p*cos(3*tau*t)))
        else:
            gesture(keys, actor, 0, 1, yawn)
            if actor == 'quill':
                keys['jaw'] = ((38*yawn, 0, 0), (0, 0, -2*yawn), (1, 1, 1))
            else:
                keys['jaw'] = ((0, 0, 0), (0, -.2*yawn, 0), (1-.32*yawn, 1, 1+7*yawn))
    elif clip == 'IDLEATOM':
        gaze(keys, actor, .85*cos(2*tau*t)*p, .6*sin(2*tau*t)*p, blink, 1.3*p)
    elif clip == 'IDLEROPEPILE':
        gaze(keys, actor, .6*sway, -.65*p, blink, 1.2*p, -9*sway)


def animate(model, actor, clip, t, reaction):
    if clip in ('SHOW', 'HIDE', 'GREETING', 'GOODBYE'):
        entering = clip in ('SHOW', 'GREETING')
        long = clip in ('GREETING', 'GOODBYE')
        u = t if entering else 1-t
        phase = ease(u, 0, .35 if long else 1)
        scale = phase + .10*sin(phase*tau/2)
        keys = reaction('WAVE', t) if long else {}
        keys['base'] = ((0, 0, (1-phase)*(140 if long else -35)),
                        (0, 0, 4*sin(tau/2*phase)), (scale, scale, phase))
        return keys
    if t == 0 or t == 1:
        keys = {}
    elif clip == 'BEGINSPEAKING':
        keys = reaction('EXPLAIN', t)
        for bone in list(keys):
            if bone.endswith(('_arm', '_elbow', '_wrist', '_paw')):
                del keys[bone]
        keys['head'] = ((5*sin(t*tau), 0, 0), (0, 0, 0), (1, 1, 1))
    elif clip == 'THINKING':
        keys = reaction('IDLEHEADSCRATCH', t)
    elif clip in props.SETS:
        keys = {} if clip.startswith('IDLE') else reaction('CHECKINGSOMETHING', t)
    elif clip.startswith(('LOOK', 'GESTURE', 'IDLE')) and clip != 'IDLEHEADSCRATCH':
        keys = {}
    else:
        return reaction(clip, t)

    p = ease(t, 0, .28)*ease(t, 1, .72)
    sway = sin(2*tau*t)*p
    if clip.startswith('LOOK') or clip.startswith('GESTURE'):
        if clip == 'GESTURETOCHARACTER':
            gaze(keys, actor, 0, -.66*p, 0, 1.45*p, 4*sway)
            gesture(keys, actor, 0, -1, p, -31*p)
            if actor != 'dot':
                pitch, roll, yaw = {'tally': (-70, -8, 45), 'quill': (-65, 12, 49),
                                    'pip': (-47, 19, 38)}[actor]
                for sign, side in ((-1, 'left'), (1, 'right')):
                    angles = (pitch*p, roll*sign*p, -sign*yaw*p)
                    keys[side+'_arm'] = (angles, (0, 0, 0), (1, 1, 1))
        else:
            look = clip.startswith('LOOK')
            x, y = DIRECTIONS[clip[4 if look else 7:]]
            gaze(keys, actor, p*x, p*y, 0, .72*p, 4*p*x)
            if not look:
                gesture(keys, actor, x, y, p, 6*sway)
                if actor == 'pip' and x == 1:
                    keys['right_arm'] = ((-8*p, -68*p, 38*p), (0, 0, 0), (1, 1, 1))
                    keys['tail'] = ((0, -41*p, 22*p), (0, 0, 0), (1, 1, 1))
    elif clip.startswith('IDLE') and clip != 'IDLEHEADSCRATCH':
        idle(keys, actor, clip, t, p)
    elif clip in props.SETS:
        if clip == 'THINKING':
            gaze(keys, actor, -.57*p, .68*p, 0, 1.6*p, 9*p)
        else:
            up = clip == 'GETWIZARDY'
            gaze(keys, actor, -.67*p+.17*sway, (.19 if up else -.5)*p, 0, .2*p,
                 -2*p if up else -7*p, 4*sway)
            reach = {'GETWIZARDY': .98, 'SEARCHING': 1, 'GETARTSY': .74,
                     'WRITING': .68, 'PROCESSING': .73, 'SENDMAIL': .72}.get(clip, .49)
            if clip == 'PROCESSING':
                strike = max(0, 1-min(abs(t-hit) for hit in (.32, .51, .70))/.085)
                reach = 1.04-.62*strike
            gesture(keys, actor, -1, 0, reach*p+.12*sway, 10*sway)
            if clip == 'GETWIZARDY' and actor == 'tally':
                keys['paper'] = ((0, 0, 0), (0, 0, -16*p), (1, 1, 1))
    if clip in props.SETS:
        props.pose(model, keys, actor, clip, t)
    return keys
