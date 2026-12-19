"""Cut existing paint, seals and glazing into sliding leaves at OBJ export.

Only near meshes need these groups. All coordinates here are final model
coordinates, including the half turn baked into some trailing cars.
"""
from dataclasses import dataclass


@dataclass(frozen=True)
class Door:
    side: int
    z: float
    width: float
    profile: tuple  # (height, distance from centre) on the inside of the leaves
    single: bool
    interior: str = ''

    def transformed(self, scale, sign):
        return Door(self.side*sign, self.z*scale*sign, self.width*scale,
                    tuple((y*scale, x*scale) for y, x in self.profile), self.single, self.interior)

    def depth(self, y):
        for (a, x), (b, u) in zip(self.profile, self.profile[1:]):
            if y <= b:
                return x + (u-x)*max(0, (y-a)/(b-a))
        return self.profile[-1][1]


def split(face, axis, boundary):
    """Split a convex face, interpolating the loft normals at each new edge."""
    pts, color, mat, normals, group = face
    if max(p[axis] for p in pts) <= boundary + 1e-9:
        return face, None
    if min(p[axis] for p in pts) >= boundary - 1e-9:
        return None, face
    halves = [[], []]
    for i, (p, n) in enumerate(zip(pts, normals)):
        a, b = pts[i-1][axis] - boundary, p[axis] - boundary
        if min(a, b) < -1e-9 and max(a, b) > 1e-9:
            t = a/(a-b)
            def lerp(u, v):
                return tuple(x+(y-x)*t for x, y in zip(u, v))
            point = (lerp(pts[i-1], p), lerp(normals[i-1], n))
            for half in halves:
                half.append(point)
        if b <= 1e-9:
            halves[0].append((p, n))
        if b >= -1e-9:
            halves[1].append((p, n))
    return [(list(ps), color, mat, list(ns), group)
            for ps, ns in (zip(*half) for half in halves)]


def cut_door(face, door):
    pts = face[0]
    lo, hi = door.z-door.width/2, door.z+door.width/2
    sill, lintel = door.profile[0][0], door.profile[-1][0]
    # The base shell and stationary door frame remain behind the opening.
    if (pts[0][0]*door.side <= 0 or max(p[1] for p in pts) <= sill or
            min(p[1] for p in pts) >= lintel or max(p[2] for p in pts) <= lo or
            min(p[2] for p in pts) >= hi or
            any(x*door.side <= door.depth(y) for x, y, z in pts)):
        yield face
        return
    # A through stripe can cross several doors. Return the parts outside
    # this aperture to the static mesh for consideration by the next door.
    for axis, boundary, outside in ((2, lo, 0), (2, hi, 1), (1, sill, 0), (1, lintel, 1)):
        parts = split(face, axis, boundary)
        if parts[outside]:
            yield parts[outside]
        face = parts[1-outside]
        if not face:
            return
    if door.single:
        leaves = [(face, -1 if door.z > 0 else 1)]
    else:
        leaves = zip(split(face, 2, door.z), (-1, 1))
    for leaf, direction in leaves:
        if leaf:
            distance = direction*door.width*(1 if door.single else .5)
            yield (*leaf[:4], f's3d-slide {distance:.7f} {lo if direction < 0 else hi:.7f}')


def sliding_faces(faces, doors):
    fixed = [(*f[:4], '') for f in faces]
    groups = {}
    for door in doors:
        remaining = []
        for face in fixed:
            for part in cut_door(face, door):
                if part[4]:
                    groups.setdefault(part[4], []).append(part)
                else:
                    remaining.append(part)
        fixed = remaining
    yield from fixed
    for group in groups.values():
        yield from group
    # Render the lining last so closed leaves can reject it on depth alone.
    for d in doors:
        a, b = d.z-d.width/2, d.z+d.width/2
        group = (f's3d-entry {a:.7f} {b:.7f} '
                 f'{d.profile[0][0]:.7f} {d.profile[-1][0]:.7f}')
        if d.interior:
            if d.interior not in ('vestibule', 'vessel', 'aircraft'):
                raise ValueError(('unknown doorway interior', d.interior))
            group += ' ' + d.interior
        for (y, x), (v, u) in zip(d.profile, d.profile[1:]):
            pts = [(d.side*x, y, a), (d.side*u, v, a),
                   (d.side*u, v, b), (d.side*x, y, b)]
            yield pts[::d.side], (.12, .14, .15), 'plain', [(d.side, 0, 0)]*4, group
