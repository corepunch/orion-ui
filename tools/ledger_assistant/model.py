"""Small Z-up, -Y-facing authoring kit for Among the Heavens MODL v200."""

from math import cos, sin, tau, radians, copysign, sqrt
from struct import pack

VIEW_YAW = -14  # degrees
VIEW_PITCH = .17  # radians


def chunk(tag, data, container=False):
    return tag.encode() + pack('<i', -len(data) if container else len(data)) + data


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def cross(a, b):
    x, y, z = a
    u, v, w = b
    return y*w - z*v, z*u - x*w, x*v - y*u


def unit(v):
    length = sqrt(sum(x*x for x in v))
    return tuple(x / length for x in v)


def power(x, exponent):
    return copysign(abs(x)**exponent, x) if abs(x) > 1e-10 else 0


def transform(position, angles=(0, 0, 0), scale=(1, 1, 1)):
    """Local XYZ Euler angles in degrees to a translation, XYZW quaternion and scale."""
    x, y, z = (radians(a) / 2 for a in angles)
    a, b, c = cos(x), cos(y), cos(z)
    i, j, k = sin(x), sin(y), sin(z)
    return pack('<10f', *position, i*b*c - a*j*k, a*j*c + i*b*k,
                a*b*k - i*j*c, a*b*c + i*j*k, *scale)


class Model:
    def __init__(self):
        self.bones = {}
        self.bone('base', (0, 0, 0), None)
        self.clips = bytearray()
        self.frames = bytearray()
        self.meshes = {}
        self.mesh('body')

    def mesh(self, name):
        if name in self.meshes or len(self.meshes) >= 32:
            raise ValueError(name)
        self.vertices, self.weights, self.colors, self.faces = self.meshes[name] = (
            bytearray(), bytearray(), bytearray(), bytearray())

    def bone(self, name, pivot, parent='base'):
        if name in self.bones or len(name.encode()) > 32:
            raise ValueError(name)
        index, origin = self.bones[parent][:2] if parent else (-1, (0, 0, 0))
        self.bones[name] = len(self.bones), pivot, index, sub(pivot, origin)

    def world_point(self, keys, bone, position):
        """Forward kinematics for a prop socket, supplied in the bind pose."""
        position = sub(position, self.bones[bone][1])
        names = list(self.bones)
        while bone:
            _, _, parent, origin = self.bones[bone]
            angles, move, scale = keys.get(bone, ((0, 0, 0), (0, 0, 0), (1, 1, 1)))
            xyz = [a*b for a, b in zip(position, scale)]
            for axis, angle in enumerate(angles):
                j, k = (axis+1)%3, (axis+2)%3
                c, s = cos(radians(angle)), sin(radians(angle))
                xyz[j], xyz[k] = c*xyz[j]-s*xyz[k], s*xyz[j]+c*xyz[k]
            position = tuple(a+b+c for a, b, c in zip(xyz, move, origin))
            bone = names[parent] if parent >= 0 else None
        return position

    def clip(self, name, count, fps, pose, props=()):
        mask = 1
        for mesh in props:
            mask |= 1 << list(self.meshes).index(mesh)
        first = len(self.frames) // (40 * len(self.bones))
        self.clips.extend(pack('<32s4I', name.encode(), first, first + count, mask, fps))
        for frame in range(count):
            keys = pose(frame / max(1, count-1))
            if keys.keys() - self.bones.keys():
                raise ValueError(keys.keys() - self.bones.keys())
            for key, (_, _, _, origin) in self.bones.items():
                angles, offset, scale = keys.get(key, ((0, 0, 0), (0, 0, 0), (1, 1, 1)))
                self.frames.extend(transform(tuple(a+b for a, b in zip(origin, offset)), angles, scale))

    def vertex(self, point, normal, color, skin):
        weights = skin(point) if callable(skin) else {skin: 1.0}
        if abs(sum(weights.values()) - 1) > 1e-6 or min(weights.values()) < 0:
            raise ValueError(weights)
        self.vertices.extend(pack('<ffII', .5, .5, len(self.weights)//32, len(weights)))
        self.colors.extend(bytes.fromhex(color))
        for key, weight in weights.items():
            index, pivot, _, _ = self.bones[key]
            self.weights.extend(pack('<6fIf', *sub(point, pivot), *normal, index, weight))

    def solid(self, skin, color, center, radii, *, tilt=0, pitch=0, taper=0,
              shape=1, lean=0, sides=24, rings=16):
        """Rounded box or tapered ellipsoid. One vertex at each pole."""
        ca, sa = cos(radians(tilt)), sin(radians(tilt))
        cb, sb = cos(radians(pitch)), sin(radians(pitch))

        def surface(u, v):
            h = power(sin(v), shape)
            r = power(cos(v), shape) * (1 - taper*h)
            x = radii[0] * r * power(cos(u), shape) + lean*h*h
            y = radii[1] * r * power(sin(u), shape)
            z = radii[2] * h
            y, z = cb*y - sb*z, sb*y + cb*z
            return center[0] + ca*x + sa*z, center[1] + y, center[2] + ca*z - sa*x

        start = len(self.vertices)//16
        for row in range(rings + 1):
            v = tau * (row / rings - .5) / 2
            for col in range(1 if row in (0, rings) else sides):
                u = tau * col / sides
                p = surface(u, v)
                if row in (0, rings):
                    sign = 1 if row else -1
                    n = (sa*cb*sign, -sb*sign, ca*cb*sign)
                else:
                    du = sub(surface(u+.001, v), surface(u-.001, v))
                    dv = sub(surface(u, v+.001), surface(u, v-.001))
                    n = unit(cross(du, dv))
                self.vertex(p, n, color, skin)

        def at(row, col):
            if row == 0:
                return start
            return start + 1 + (row-1)*sides + (col % sides if row < rings else 0)

        for row in range(rings):
            for col in range(sides):
                a, b = at(row, col), at(row, col+1)
                c, d = at(row+1, col+1), at(row+1, col)
                if a != b:
                    self.faces.extend(pack('<3H', a, b, d))
                if c != d:
                    self.faces.extend(pack('<3H', b, c, d))

    def tube(self, skin, color, points, radius, closed=False, sides=10):
        """Sweep a circular profile along a path with a nonzero XZ tangent."""
        start = len(self.vertices)//16
        count = len(points)
        for i, p in enumerate(points):
            prev = points[i-1] if i or closed else p
            nxt = points[(i+1) % count] if closed or i+1 < count else p
            tangent = unit(sub(nxt, prev))
            axis = unit(cross((0, 1, 0), tangent))
            transverse = cross(tangent, axis)
            for j in range(sides):
                a = tau*j/sides
                n = tuple(x*cos(a)+y*sin(a) for x, y in zip(axis, transverse))
                self.vertex(tuple(v + radius*w for v, w in zip(p, n)), n, color, skin)
                if closed or i+1 < count:
                    k = start + i*sides
                    l = start + (i+1) % count * sides
                    t = (j+1) % sides
                    self.faces.extend(pack('<6H', k+j, k+t, l+j, k+t, l+t, l+j))
        if not closed:
            for p in (points[0], points[-1]):
                self.solid(skin, color, p, (radius,)*3, rings=6, sides=10)

    def encode(self):
        bones = b''.join(pack('<32sii', name.encode(), index, parent) + transform(origin)
                         for name, (index, _, parent, origin) in self.bones.items())
        white = pack('<BBB5xHHHHBB3B', 0, 0, 2, 0, 0, 1, 1, 24, 32, 255, 255, 255)
        material = chunk('NAME', b'porcelain') + chunk('BTMP', white)
        meshes = bytearray()
        for name, (vertices, weights, colors, faces) in self.meshes.items():
            body = (chunk('NAME', name.encode()) + chunk('TXID', bytes(4)) +
                    chunk('VRTX', vertices) + chunk('VCOL', colors) +
                    chunk('WGHT', weights) + chunk('FACE', faces))
            meshes.extend(chunk('MESH', body, True))
        return chunk('MODL', chunk('VERS', pack('<I', 200)) + chunk('BONE', bones) +
                     chunk('VIEW', pack('<HH4f', 180, 116, 90, 109, radians(VIEW_YAW), VIEW_PITCH)) +
                     chunk('FRAM', self.frames) + chunk('ANIM', self.clips) +
                     chunk('TXTR', material, True) + meshes, True)
