"""Original city, station and vegetation meshes for the starter pak (CC0).

Coordinates are in tiles, about .035 per metre. The Model exporter writes
shared faces to both OBJs, detail=True only up close, and detail=-1 at distance.
"""
from math import cos, sin, tau, hypot
from random import Random


def unit(x, y, z):
    r = hypot(x, y, z)
    return x/r, y/r, z/r


def radial(p, angle, radius, height):
    return p[0]+cos(angle)*radius, p[1]+height, p[2]+sin(angle)*radius


def limb(m, a, b, r, end_radius, sides):
    """Tapered branches. Keep the ends open inside the trunk and foliage."""
    x, y, z = unit(*(v-u for u, v in zip(a, b)))
    u = unit(y, -x, 0)
    v = (-z*u[1], z*u[0], x*u[1]-y*u[0])
    ring = []
    for i in range(sides):
        t = tau*i/sides
        n = tuple(cos(t)*d+sin(t)*e for d, e in zip(u, v))
        ring.append((tuple(s+r*w for s, w in zip(a, n)),
                     tuple(s+end_radius*w for s, w in zip(b, n)), n))
    for i, (p, q, n) in enumerate(ring):
        s, t, k = ring[i-1]
        m.poly((s, p, q, t), '615342', 'bark', (k, n, n, k))


def spray(m, rng, root, angle, length, width, rise, tint):
    """A curved, tapering spray of leaves around the end of a twig."""
    bank = rng.uniform(-.66, .66)
    points, normals = [], []
    for i in range(6):
        t = i*tau/6
        u, v = .5-.5*cos(t), sin(t)
        center = radial(root, angle, u*length, u*rise)
        points.append(radial(center, angle+tau/4, width*v*rng.uniform(.77,1.14),
                             width*(v*bank-.38*v*v)))
        normals.append(unit(cos(angle)*u-sin(angle)*v, 1.12-bank*v-.44*u,
                            sin(angle)*u+cos(angle)*v))
    m.poly(points, tint, 'foliage', normals)


def crown(m, rng, center, radius, height, tint, pine=False):
    """Overlapping lobes share smoothly lit boundaries at distance."""
    sides = 14 if pine else 5
    points, normals = [], []
    for i in range(sides):
        a = i*tau/sides
        r = radius*rng.uniform(.76, 1.17)
        if pine and i%2:
            r *= .65
        points.append(radial(center, a, r, height*rng.uniform(-.32, .24)))
        normals.append(unit(cos(a), .52 if pine else .16, sin(a)))
    peak = radial(center, rng.random()*tau, .19*radius, height)
    if not pine:
        # Round the shoulders so an overlapping lobe doesn't read as a spike.
        cap = [radial(center, i*tau/sides, radius*.67, height*.71) for i in range(sides)]
        upper = [unit(x,.91,z) for x,_,z in normals]
        low = radial(center, 0, 0, -.67*height)
    for i in range(sides):
        if pine:
            m.poly((peak, points[i], points[i-1]), tint, 'foliage',
                   [(0,1,0), normals[i], normals[i-1]])
        else:
            m.poly((peak, cap[i], cap[i-1]), tint, 'foliage',
                   [(0,1,0), upper[i], upper[i-1]])
            m.poly((cap[i-1], cap[i], points[i], points[i-1]), tint, 'foliage',
                   [upper[i-1], upper[i], normals[i], normals[i-1]])
            m.poly((low, points[i-1], points[i]), tint, 'foliage',
                   [(0,-1,0), normals[i-1], normals[i]])


def tree(m, pine):
    palette = ('334A32', '395237', '496343', '62764C') if pine else (
        '42552B', '576A35', '657D42', '799151')
    rng, leaves = Random(71 if pine else 43), Random(91)
    rings = [(0, -.018, 0), (.003, .055, -.002), (-.005, .16, .001),
             (.003, .30, .009), (.009, .46, 0), (.008, .59, .004)]
    radii = [.018, .012, .01, .007, .004, .001]
    if not pine:
        rings[3:] = [(.017, .28, .009), (.008, .43, -.013)]
    m.detail = -1
    limb(m, rings[0], rings[-1], .012, .001, 4)
    if pine:
        for i in range(8):
            center = radial((0,.089,0), i*2.4, .01, i*.061)
            crown(m, leaves, center, .174-.018*i, .117-.003*i, palette[i%3], True)
    else:
        for i in range(7):
            center = radial((0,.277,0), i*2.4, .12-.106*(i/6)**3, .029*i)
            crown(m, leaves, center, .145-.003*i, .126, palette[(i*3)%4])
    m.detail = True
    for i in range(len(rings)-1):
        limb(m, rings[i], rings[i+1], radii[i], radii[i+1], 7)
    for i in range(6):
        limb(m, rings[1], radial(rings[0], i*2.4, .046, .014), .007, .004, 4)
    count = 51 if pine else 14
    for i in range(count):
        t = i/(count-1)
        a = i*2.39996+rng.uniform(-.19, .19)
        if pine:
            b = (.007*t, .13+.445*t, .004)
            reach = (.16-.149*t)*rng.uniform(.8, 1.06)
            pitch = .022-.07*(1-t)
            end = radial(b, a, reach*.85, pitch)
            limb(m, b, end, .003*(1-t)+.001, .0008, 3)
            for j in range(5):
                f = j/6
                root = radial(b, a, f*reach, pitch*f)
                spray(m, leaves, root, a+(-1 if j%2 else 1)*(.72-.42*f),
                      reach*(.68-.38*f), reach*.23+.009, pitch*(1-f)+.012,
                      leaves.choice(palette))
        else:
            k = 2 if i < 8 else 3
            f = (t*.26+.15-rings[k][1])/(rings[k+1][1]-rings[k][1])
            b = tuple(v+(w-v)*f for v, w in zip(rings[k], rings[k+1]))
            reach = (.168-.122*t**3)*rng.uniform(.8, 1.04)
            elbow = radial(b, a-.21, .52*reach, rng.uniform(.043, .078))
            limb(m, b, elbow, .007-.003*t, .0038, 5)
            for j in (-1, 0, 1):
                direction = a+j*.69
                rise = rng.uniform(.018, .079)
                end = radial(elbow, direction, .48*reach, rise)
                limb(m, elbow, end, .0033, .0011, 3)
                for index in range(7):
                    spray(m, leaves, end, direction+index*2.4,
                          leaves.uniform(.042, .079), leaves.uniform(.027, .047),
                          leaves.uniform(-.048, .074), leaves.choice(palette))


def planting(m, x, y, z, seed, height=.28):
    """A small ornamental tree, with branches visible from the pavement."""
    rng = Random(seed)
    base, fork = (x, y, z), (x+.006, y+height*.46, z)
    limb(m, base, fork, .0065, .004, 5)
    m.detail = True
    for i in range(6):
        a = i*2.4
        end = radial(fork, a, height*(.26-.034*i), (.18+i*.048)*height)
        limb(m, fork, end, .0029, .0012, 3)
        for j in range(6):
            spray(m, rng, end, j*2.4, height*.18, height*.114, rng.uniform(-.05, .05),
                  ('536B38', '6C8037', '7C913F')[(i+j)%3])
    m.detail = -1
    crown(m, rng, radial(fork, 0, 0, .23*height), height*.39, height*.36, '657E3C')
    m.detail = False


class Wall:
    """A local elevation, with u oriented to the observer's right and d out."""
    def __init__(self, m, width, depth, face, x=0, z=0):
        self.m = m
        self.nx, self.nz = [(0, 1), (1, 0), (0, -1), (-1, 0)][face]
        self.w = width if self.nz else depth
        self.x = x+self.nx*width/2
        self.z = z+self.nz*depth/2

    def xyz(self, u, y, d):
        return self.x+self.nz*u+self.nx*d, y, self.z-self.nx*u+self.nz*d

    def rect(self, u, y, d, w, h):
        return [self.xyz(u+i*w, y+j*h, d)
                for i,j in ((-.5,-.5),(.5,-.5),(.5,.5),(-.5,.5))]

    def panel(self, u, y, d, w, h, color, mat='paint'):
        self.m.poly(self.rect(u, y, d, w, h), color, mat)

    def box(self, u, y, d, w, h, thick, color, mat='paint'):
        sx, sz = (w, thick) if self.nz else (thick, w)
        self.m.box(*self.xyz(u, y, d), sx, h, sz, color, mat)

    def windows(self, start, floors, step, cols, wall, material, frame, fraction, doors=False):
        # Wall strips leave real voids for the reveals. Flat panes on the
        # distant mesh keep exactly the same spacing and footprint.
        m = self.m
        m.detail = -1
        self.panel(0, start+floors*step/2, 0, self.w, step*floors, wall, material)
        pitch = self.w/cols
        w = pitch*fraction
        h = step*(.77 if doors else .54)
        for f in range(floors):
            base = start+f*step
            y = base+step*(.44 if doors else .56)
            m.detail = True
            for lo, hi in ((base, y-h/2), (y+h/2, base+step)):
                self.panel(0, (lo+hi)/2, 0, self.w, hi-lo, wall, material)
            for i in range(cols+1):
                a = max(-self.w/2, (i-cols*.5)*pitch-(pitch-w)*.5)
                b = min(self.w/2, (i-cols*.5)*pitch+(pitch-w)*.5)
                self.panel((a+b)*.5, y, 0, b-a, h, wall, material)
            for i in range(cols):
                u = (i+.5-cols/2)*pitch
                tint = ('33464B', '526266', '44555C', '394348', '55656A')[(3*i+f*4)%5]
                m.detail = -1
                self.panel(u, y, .0018, w, h, tint, 'window')
                m.detail = True
                front, back = self.rect(u, y, 0, w, h), self.rect(u, y, -.007, w, h)
                for j in range(4):
                    m.poly((front[j-1], front[j], back[j], back[j-1]), '847F75', 'concrete')
                self.panel(u, y, -.007, w, h, frame, 'paint')
                self.panel(u, y, -.006, w-.007, h-.007, tint, 'window')
                self.panel(u, y, -.005, .003, h-.005, frame)
                if not doors:
                    self.panel(u, y+h*.24, -.0045, w-.005, .002, frame)
                    m.poly([self.xyz(u+du, y-h/2, d) for du,d in
                            ((-w/2,.005),(w/2,.005),(w/2,-.006),(-w/2,-.006))],
                           'BDBAB0', 'metal')
        m.detail = False


def roof(m, y, w, d, height, tint, hip=0., x=0, z=0):
    """Tiled hipped or gable roof with metal flashing, fascia and closed soffit."""
    l, r, a, b = x-w/2, x+w/2, z-d/2, z+d/2
    p, q = (x, y+height, a+hip), (x, y+height, b-hip)
    m.box(x, y-.003, z, w, .01, d, '756E64', 'paint')
    for shape in [((l,y,b),(r,y,b),q), ((r,y,a),(l,y,a),p),
                  ((l,y,a),(l,y,b),q,p), ((r,y,b),(r,y,a),p,q)]:
        m.poly(shape, tint, 'roof')
    m.detail = True
    m.rod(p, q, .004, '62594E', 'metal', 6)
    for xx in (l, r):
        m.rod((xx,y,a), (xx,y,b), .004, '605A51', 'metal', 6)
        if hip:
            for zz, end in ((a,p), (b,q)):
                m.rod((xx,y,zz), end, .003, '6B6257', 'paint', 5)
    m.detail = False


def terrace(m, y, w, d, x=0, z=0):
    m.box(x, y+.006, z, w+.008, .013, d+.008, '878883', 'concrete')
    m.detail = True
    for i in range(4):
        wall = Wall(m, w, d, i, x, z)
        wall.box(0, y+.027, -.006, wall.w, .035, .011, 'B0ADA2', 'concrete')
        wall.box(0, y+.045, -.006, wall.w+.004, .003, .015, '777F81', 'metal')
    m.detail = False


def condenser(m, x, y, z):
    m.box(x, y+.032, z, .125, .064, .108, 'B1AF9F', 'paint')
    m.detail = True
    m.rod((x,y+.064,z), (x,y+.067,z), .042, '333E40', 'metal', 14)
    for i in range(-4,5):
        m.box(x+i*.009, y+.068, z, .002, .002, .084, '828D8C', 'metal')
        m.poly([(x+i*.011+u,y+v,z+.0547) for u,v in
                ((-.003,.012),(.003,.012),(.003,.05),(-.003,.05))], '454B4D', 'metal')
    m.detail = False


def balcony(m, u, y, z, width, tint):
    m.box(u, y, z+.034, width, .008, .072, tint, 'concrete')
    m.detail = True
    m.box(u, y+.043, z+.069, width+.002, .0026, .004, '747976', 'metal')
    for side in (-1,1):
        x = u+side*(width*.5-.002)
        m.box(x, y+.023, z+.034, .004, .042, .071, tint, 'concrete')
    for j in range(1,5):
        m.box(u+width*(j/5-.5), y+.021, z+.069, .0023, .042, .003, '687273', 'metal')
    m.detail = False
    face = Wall(m, width, .134, 0, u, z)
    face.panel(0, y+.022, 0, width, .035, '749494', 'glass')


def house(m, variant):
    # A mix of bungalows, townhouses, stepped villas, and two-storey cottages.
    style, group = variant%4, variant//4
    wall, cladding, trim, tile = [
        ('BC8768','brick','E9E2CE','534A43'), ('D9D4C5','concrete','4C5049','71514A'),
        ('D2C0A4','concrete','644535','65574F'), ('B8ADA0','brick','524F47','404649'),
        ('B89F8E','brick','6C594A','7A4030'), ('B4AEA1','concrete','384947','515C5F')
    ][variant%6]
    w = (.48,.54,.41,.44)[style]+.028*group
    d = (.46,.42,.5,.55)[style]-.026*group
    floors = (2, 1, 2, 2 if group!=1 else 3)[style]
    top = .036+floors*.116
    m.box(0,.01,0,.994,.02,.994,'737D55','grass')
    m.box(0,.028,0,w+.012,.024,d+.012,'938E84','concrete')
    for face in range(4):
        side = Wall(m,w,d,face)
        side.windows(.036, floors, .116, 3 if face%2==0 else 4,
                     wall, cladding, trim, (.54,.66,.71,.5)[style])
    if style == 2:
        terrace(m, top, w, d)
        m.box(-.06,top+.054,-.054,w*.61,.10,d*.54,'90887D','concrete')
        terrace(m,top+.104,w*.61,d*.54,-.06,-.054)
        balcony(m,0,.152,d/2,w*.95,wall)
    else:
        roof(m,top,w+.052,d+.052,(.102,.088,.102,.121)[style],tile,
             .105 if (style==1 or group==2) else 0)
        m.box(-.12,top+.072,-.108,.039,.145,.043,'85695B','brick')
        m.detail = True
        m.box(-.12,top+.145,-.108,.05,.007,.054,'554F46','concrete')
        for s in (-1,1):
            x = (w/2+.005)*s
            m.rod((x,.024,-d/2+.015),(x,top,-d/2+.015),.003,'696358','metal',6)
        m.detail = False
    # Front porch, paving and garden. The entrance fills one full window bay.
    door = (group-1)*w/3
    m.box(door,.024,(.5+d/2)/2,.096,.01,.5-d/2,'AFAA9B','concrete')
    m.box(door,.035,d/2+.039,.128,.016,.093,'9B9286','concrete')
    m.box(door,.083,d/2+.005,w*.28,.093,.012,trim,'paint')
    m.box(door,.142,d/2+.04,.17,.009,.095,tile,'paint')
    m.detail = True
    entry = Wall(m,w,d,0)
    entry.panel(door,.084,.012,.048,.082,'684D3E')
    entry.panel(door,.103,.013,.032,.031,'4B6062','window')
    entry.box(door+.019,.081,.015,.002,.014,.004,'E0C89D','metal')
    garage = style in (1,3)
    for s in (-1,1):
        m.box(door+s*.062,.09,d/2+.071,.006,.096,.006,trim,'paint')
        # Garden wall with a gate, stepping around the path.
        a, b = (door+.06,.27 if garage else .48) if s>0 else (-.48,door-.06)
        if b-a < .024:
            continue
        m.box((a+b)/2,.04,.463,b-a,.04,.013,'9D978B','concrete')
        m.box((a+b)/2,.061,.463,b-a+.007,.004,.018,'696458','paint')
        for x in (a,b):
            m.box(x,.05,.463,.02,.06,.021,'AA9E86',cladding)
    m.detail = False
    planting(m, -.36 if garage or group>0 else .36, .02, .296, variant, .26+group*.033)
    if garage:
        m.box(.369,.084,-.055,.174,.129,.31,'BCAF97','concrete')
        m.box(.369,.154,-.055,.2,.011,.33,tile,'paint')
        m.box(.369,.022,.294,.169,.005,.39,'A9A59E','concrete')
        gate = Wall(m,.174,.31,0,.369,-.055)
        gate.panel(0,.077,.002,.145,.103,'747977','metal')
        m.detail = True
        for i in range(9):
            gate.panel(0,.035+i*.01,.003,.145,.002,'50585B')


def podium(m, w, d, tint, style):
    """Shop or lobby occupying the bottom storey, recessed between columns."""
    m.box(0, .011, 0, .995, .022, .995, 'AAA69D', 'concrete')
    m.box(0, .10, 0, w-.024, .16, d-.024, '405356', 'window')
    m.box(0, .169, 0, w+.012, .022, d+.012, 'B8B7AE', 'concrete')
    for i in range(4):
        side = Wall(m, w, d, i)
        side.box(-side.w/2+.012,.091,-.012,.026,.143,.025,tint,'concrete')
        m.detail = True
        bays = 6 if i%2 else 8
        for j in range(1, bays):
            u = (j/bays-.5)*side.w
            side.box(u,.089,-.007,.004,.134,.012,'84887F','metal')
        side.box(0,.119,-.006,side.w,.004,.012,'9B988E','metal')
        side.panel(0,.036,-.005,side.w,.028,'6B706A','metal')
        side.panel(0,.072,-.004,.115,.091,'576464','window')
        side.box(0,.071,-.001,.004,.095,.006,'B2B4B6','metal')
        for sign in (-1,1):
            side.box(sign*.009,.073,.003,.002,.024,.003,'C9B99E','metal')
        m.detail = False

    canopy = ['55473F','3B5953','904F34','40546B','685446','7D8169'][style%6]
    if style%3 == 0:
        m.box(0,.141,d/2+.039,.25,.007,.109,canopy,'paint')
        m.detail = True
        for sign in (-1,1):
            m.rod((sign*.105,.143,d/2+.085),(sign*.105,.195,d/2),.0015,'A4A49C','metal',5)
    elif style%3 == 1:
        m.box(0,.145,d/2+.003,w*.83,.035,.029,canopy,'paint')
        m.lettering(('CAFE','CENTRAL','METRO','ARCO')[style//3],0,.136,d/2+.019,.018)
    else:
        # Sloping canvas awning, with valance and returns.
        span = w*.41
        z = d/2
        m.poly(((-span,.16,z),(-span,.126,z+.076),(span,.126,z+.076),(span,.16,z)),canopy,'paint')
        m.box(0,.12,z+.076,2*span,.014,.002,canopy,'paint')
        m.detail = True
        for sign in (-1,1):
            x = sign*span
            m.poly(((x,.16,z),(x,.12,z),(x,.12,z+.076)),canopy,'paint',[(sign,0,0)]*3)
    m.detail = False
    sign = 1 if style%2 else -1
    m.box(sign*.41,.042,.316,.12,.045,.16,'998D7B','concrete')
    planting(m,sign*.41,.065,.316,style+17,.34)


def apartment(m, variant):
    style, group = variant%4, variant//4
    w = [.605,.681,.683,.579][style]+group*.022
    d = [.55,.575,.485,.59][style]+group*.019
    floors = [3,4,6,3,5,7,4,6,4,5,8,5][variant]
    wall, trim = [
        ('C7B397','726354'), ('A66D55','CBC3AC'), ('D6D6CB','5D6D75'), ('B1AEA6','4D5D5E'),
        ('B5806C','E3D7CE'), ('C6C5C1','445D67'), ('B4A991','686052'), ('A06C4F','E7DED1'),
        ('C6C1AE','495259'), ('8E7965','D7CBB6'), ('CCC0AE','C69870'), ('DDD9D6','849599')
    ][variant]
    mat = 'brick' if variant in (1,4,7,9) else 'concrete'
    step, start = .126, .18
    podium(m,w,d,wall,variant)
    for i in range(4):
        side = Wall(m,w,d,i)
        cols = (3 if group<2 else 4) if not i%2 else 3
        side.windows(start,floors,step,cols,wall,mat,trim,.7 if i==0 else .54,i==0)
    for i in range(floors):
        y = start+i*step
        if style in (0,2):
            balcony(m,0,y,d/2,w*.97,wall)
            m.detail = True
            for sign in (-1,1):
                m.box(sign*w*.163,y+.05,d/2+.035,.004,.101,.063,trim,'paint')
            m.detail = False
        else:
            for sign in (-1,1):
                balcony(m,sign*w*(.33 if group<2 else .375),y,d/2,w*.22,wall)
    top = start+floors*step
    if style == 2:
        # Exposed concrete end fins shelter the stacked balconies.
        for sign in (-1,1):
            m.box(sign*(w/2-.006), (top+start)/2, d/2+.035, .02, top-start, .083, trim, 'concrete')
    if style == 3 and group != 1:
        roof(m,top,w+.04,d+.04,.111,'695040',.19)
    else:
        terrace(m,top,w,d)
        m.box(-w*.21,top+.057,-.093,w*.3,.11,d*.37,wall,mat)
        m.box(-w*.21,top+.115,-.093,w*.3+.018,.011,d*.37+.018,trim,'paint')
        condenser(m,w*.21,top+.013,-.14)
        if group==1:
            condenser(m,w*.21,top+.013,.02)


def office(m, variant):
    # Curtain walls, ribbon glazing, solid masonry piers or a brise-soleil.
    style = variant%4
    w = [.64,.74,.695,.625][style]+.022*(variant//4)
    d = [.565,.63,.57,.665][style]+.02*(variant//4)
    floors = [6,8,5,11,12,4,7,6,9,14,4,8][variant]
    frame, glass = [
        ('8C9898','475E66'), ('C6C1B5','426265'), ('99644E','38474D'), ('C1B299','39505B'),
        ('595F62','48636C'), ('AA9887','50554F'), ('A8997A','3C4246'), ('7C8285','48575D'),
        ('AEAEA9','50605D'), ('7C786E','47505C'), ('836253','4B5557'), ('BEBAB1','475955')
    ][variant]
    podium(m,w,d,frame,variant)
    # A setback changes the skyline as well as the material.
    levels = [floors]
    if variant in (3,4,6,8,9,11):
        levels = [floors//2, floors-floors//2]
    bottom, step = .18,.139
    for level,n in enumerate(levels):
        if level:
            w, d = w-.15, d-.123
        top = bottom+n*step
        if style == 2:
            for i in range(4):
                side = Wall(m,w,d,i)
                side.windows(bottom,n,step,4,frame,'brick','CDC4B6',.56)
                m.detail = True
                for j in range(1,4):
                    side.box((j/4-.5)*side.w, (top+bottom)/2,.006,.026,top-bottom,.012,frame,'brick')
                m.detail = False
        else:
            m.box(0,(top+bottom)/2,0,w,top-bottom,d,glass,'window')
            for i in range(4):
                side = Wall(m,w,d,i)
                bays = 6 if style==1 else 8
                for f in range(n):
                    y = bottom+f*step
                    band = [.028,.061,.04,.034][style]
                    side.panel(0,y+band/2,.002,side.w,band,frame,'metal' if style==0 else 'concrete')
                    m.detail = True
                    side.box(0,y+.006,.006,side.w,.009,.014,frame,'metal')
                    for j in range(bays):
                        u = ((j+.5)/bays-.5)*side.w
                        # Blinds behind the transom, varied by floor and bay.
                        if (j*7+f*5+i)%6<2:
                            shade = [.018,.049,.031][(j+f)%3]
                            side.panel(u,y+step-shade/2,.0015,side.w/bays-.003,shade,'6B7674','glass')
                    m.detail = False
                m.detail = True
                for j in range(bays):
                    u = (j/bays-.5)*side.w
                    depth = [.013,.009,.012,.039][style]
                    side.box(u,(top+bottom)/2,depth*.45,.007,top-bottom,depth,frame,'metal')
                m.detail = False
                if style==1:
                    side.box(-side.w*.4,(top+bottom)/2,.004,.064,top-bottom,.017,frame,'concrete')
        terrace(m,top,w,d)
        bottom = top+.012
    if style in (0,3):
        m.box(0,bottom+.061,-.054,w*.56,.12,d*.40,'7C8384','metal')
        m.box(0,bottom+.122,-.054,w*.58,.009,d*.41,'BAC0B9','paint')
        m.detail = True
        z = -.054+d*.20
        for i in range(9):
            m.box(0,bottom+.014+i*.011,z,w*.525,.004,.006,'464D4D','metal')
        m.rod((0,bottom+.122,-.063),(0,bottom+.28,-.063),.0027,'B8B6AE','metal',6)
        m.detail = False
    for x in (-.104,.104):
        condenser(m,x,bottom,.126)


def factory(m, style):
    w, d = [.79,.68,.76,.712,.645,.69][style], [.614,.628,.56,.64,.51,.72][style]
    h = [.293,.249,.241,.222,.354,.263][style]
    wall = ['B6ABA1','A69784','BAA597','8C999B','9D6D5B','C8C8C1'][style]
    m.box(0,.01,0,.998,.02,.998,'969691','concrete')
    m.box(0,(h+.02)/2,0,w,h-.02,d,wall,'brick' if style in (1,4) else 'concrete')
    if style in (0,4):
        roof(m,h,w+.021,d+.02,.092,'717C80')
        for j in range(1 if style else 2):
            x = .124+j*.144
            m.rod((x,h,-.13),(x,.646,-.13),.026,'785F4D','brick',10)
            m.detail = True
            for y in (.605,.64):
                m.rod((x,y,-.13),(x,y+.008,-.13),.028,'B0AFA1','concrete',10)
            m.detail = False
    elif style in (1,2):
        # North-light sawtooth sheds.
        count = 3 if style==1 else 4
        for i in range(count):
            x = (i/count-.5)*w
            ridge = x+w/count*.82
            end = x+w/count
            for s in (-1,1):
                z = s*d/2
                m.poly(((x,h,z),(ridge,h+.078,z),(end,h,z)),wall,'concrete',[(0,0,s)]*3)
            m.poly(((x,h,-d/2),(x,h,d/2),(ridge,h+.078,d/2),(ridge,h+.078,-d/2)),'667074','metal')
            m.poly(((ridge,h+.078,-d/2),(ridge,h+.078,d/2),(end,h,d/2),(end,h,-d/2)),
                   '6A8D95','window')
    else:
        terrace(m,h,w,d)
        condenser(m,-.13,h+.013,-.13)
        condenser(m,.13,h+.013,-.13)
        if style==3:
            for z in (-.175,.045):
                m.rod((.387,.02,z),(.387,.373,z),.08,'A5B1B1','metal',14)
                m.detail = True
                for y in (.065,.338):
                    m.rod((.387,y,z),(.387,y+.007,z),.083,'667375','metal',14)
                m.detail = False
        else:
            m.box(.153,h+.06,.104,.21,.115,.25,wall,'concrete')
            terrace(m,h+.117,.21,.25,.153,.104)
    for i in range(4):
        side = Wall(m,w,d,i)
        if i in (0,2):
            for u in (-w*.31, 0, w*.31):
                side.panel(u,.088,.003,.153,.136,'656866','metal')
                m.detail = True
                for j in range(9):
                    side.panel(u,.033+j*.013,.004,.152,.002,'454848')
                side.box(u,.157,.017,.168,.007,.044,'90918B','metal')
                m.detail = False
        side.panel(0,h-.036,.002,side.w*.93,.05,'51646C','window')
        m.detail = True
        for j in range(-5,6):
            side.box(side.w*j/11,h-.036,.005,.005,.053,.009,'9B9E93','paint')
        m.detail = False


def bench(m, x, y, z):
    for sign in (-1,1):
        m.box(x,y+.009,z+sign*.032,.019,.018,.004,'4A5157','metal')
    m.box(x,y+.018,z,.02,.003,.095,'B08966','paint')
    m.box(x+.009,y+.028,z,.003,.015,.095,'976F4B','paint')


def station(m):
    # The entire building is placed .01 above terrain. With a .042 rail head
    # the platform top is .039 above the rails, matching the commuter car floor.
    m.box(.177,.029,0,.194,.058,1,'827D73','concrete')
    m.box(.167,.064,0,.218,.014,1,'B2AA99','concrete')
    m.box(.076,.0714,0,.035,.001,1,'C8C4B7','concrete')
    m.box(.101,.0714,0,.013,.001,1,'DAAF49','paint')
    m.detail = True
    for i in range(20):
        z = i*.05-.475
        m.box(.076,.072,z,.033,.0005,.002,'746F66','paint')
        m.box(.101,.072,z,.012,.0005,.002,'9C7B31','paint')
    for j in range(6):
        m.box(.076,.038,(j+.5)/6-.5,.015,.045,.022,'8F8D84','concrete')
    m.detail = False
    # Two half-bays leave space for the catenary mast at tile centre.
    for sign in (-1,1):
        z = sign*.262
        m.box(.206,.141,z,.011,.143,.012,'657271','paint')
        m.box(.206,.082,z,.022,.022,.021,'9D9A91','concrete')
        m.box(.166,.21,z,.224,.008,.016,'6D756E','metal')
        for side in (-1,1):
            x = .166+side*.058
            a, b = z-.231,z+.231
            roof_end = x+side*.058
            p, q = (.166,.216,a),(.166,.216,b)
            m.poly((p,q,(roof_end,.23,b),(roof_end,.23,a)), '879694','paint',
                   [unit(-side*.014,.116,0)]*4)
            m.box(roof_end,.227,z,.004,.01,.462,'ABB2B0','metal')
            m.detail = True
            for i in range(-6,7):
                m.rod((.166,.216,z+i*.035),(roof_end,.23,z+i*.035),.001,'9CA7A4','metal',4)
            m.detail = False
        m.detail = True
        for x in (.091,.267):
            m.rod((.206,.166,z),(x,.21,z),.003,'6E7976','metal',6)
            m.box(x,.211,z,.005,.008,.462,'6E7976','metal')
            m.box(x,.205,z+.099,.006,.003,.078,'E3E4D3','emissive')
        bench(m,.211,.071,z-.094)
        m.detail = False
    m.detail = True
    # Hanging wayfinding panels with a route-colour stripe and directional arrows.
    for z in (-.137,.137):
        m.box(.231,.164,z,.005,.031,.112,'E7E7D8','paint')
        m.box(.228,.158,z,.002,.006,.112,'3E8064','paint')
        for sign in (-1,1):
            m.box(.231,.198,z+sign*.041,.002,.041,.002,'6D7273','metal')
            m.poly(((.226,.154,z+sign*.042),(.226,.162,z+sign*.042),(.226,.158,z+sign*.054)),
                   'DBDED3','paint',[(-1,0,0)]*3)
    for i in range(-3,4):
        m.box(.265,.09,i*.154,.003,.043,.003,'777C79','metal')
    for y in (.089,.111):
        m.box(.265,y,0,.003,.003,1,'808685','metal')


def bus_stop(m):
    m.box(.273,.017,0,.139,.034,.61,'908F85','concrete')
    m.box(.308,.094,.026,.003,.115,.23,'526E6C','glass')
    m.box(.273,.155,.026,.092,.007,.248,'74807D','paint')
    for z in (-.086,.138):
        m.box(.308,.093,z,.005,.123,.006,'9EA5A2','metal')
    m.rod((.244,.034,-.15),(.244,.162,-.15),.0024,'727F81','metal',6)
    m.box(.244,.149,-.15,.005,.031,.038,'487863','paint')
    m.detail = True
    m.box(.244,.116,-.15,.006,.028,.024,'C3C3AC','concrete')
    m.box(.274,.15,.026,.008,.003,.129,'F3EEDC','emissive')
    bench(m,.284,.034,.018)


def shed(m, name):
    h = .303 if name=='depot' else .468
    for sign in (-1,1):
        m.box(sign*.443,h/2,0,.018,h,.929,'B5B5AD','concrete')
        wall = Wall(m,.904,.929,sign)
        wall.panel(0,h-.073,.001,.851,.071,'4B5D61','window')
        m.detail = True
        for i in range(-6,7):
            wall.box(i*.07,h/2,.005,.007,h,.011,'7A807D','metal')
        m.detail = False
    m.box(0,h/2,-.46,.89,h,.015,'A7A7A5','concrete')
    m.box(0,h-.02,.461,.887,.041,.02,'647476','paint')
    roof(m,h,.947,.961,.079,'65696B')
    m.detail = True
    for z in (-.369,-.123,.123,.369):
        for sign in (-1,1):
            m.box(sign*.423,h/2,z,.022,h,.011,'747D7A','metal')
            m.rod((sign*.418,h-.085,z),(sign*.32,h,z),.005,'838886','metal',4)
        m.box(0,h-.016,z,.87,.019,.011,'6A756F','metal')
        m.box(0,h-.028,z,.22,.004,.007,'EDEADC','emissive')


def civic(m, townhall):
    w, d = (.69,.50) if townhall else (.617,.467)
    top = .303
    m.box(0,.014,0,.998,.028,.998,'ADABA4','concrete')
    for i in range(4):
        wall = Wall(m,w,d,i)
        wall.windows(.025,2,.139,5 if i%2==0 else 3,'B49479','brick','E7E3D4',.47)
    roof(m,top,w+.038,d+.04,.098,'566364',.113)
    m.box(0,.081,d/2,.115,.104,.021,'475853','window')
    m.box(0,.152,d/2+.055,.249,.014,.124,'57615F','paint')
    for x in (-.104,.104):
        m.rod((x,.026,d/2+.1),(x,.148,d/2+.1),.008,'DED7C5','concrete',8)
    if townhall:
        m.box(0,.427,0,.18,.252,.18,'C8C0AD','concrete')
        roof(m,.55,.21,.21,.112,'566364',.099)
        m.rod((0,.478,.09),(0,.478,.094),.046,'E1DFCD','paint',18)
        m.detail = True
        for x,y in ((-.011,.504),(.017,.493)):
            m.rod((0,.478,.095),(x,y,.095),.002,'393A37','paint',5)
        m.detail = False
    else:
        m.box(0,.206,d/2+.008,.238,.049,.018,'416C63','paint')
        m.lettering('IN',0,.192,d/2+.018,.029)
    for sign in (-1,1):
        planting(m,sign*.36,.028,.32,9+sign,.319)


def concourse(m, variant):
    if variant == 0:
        civic(m, False)
        return
    m.box(0,.014,0,.998,.028,.998,'A6A49B','concrete')
    if variant == 1:
        # Light steel and glass hall, oversailing roof, strip skylights.
        w, d = .68, .501
        m.box(0,.119,0,w,.185,d,'465C64','window')
        m.box(0,.213,0,.783,.019,.801,'CFCCC1','concrete')
        m.box(0,.199,0,.751,.012,.772,'4D6066','metal')
        for sign in (-1,1):
            m.box(sign*.18,.227,0,.116,.017,.731,'537481','glass')
            for x in (-.301,.301):
                m.box(x,.112,sign*.351,.013,.17,.014,'85928D','metal')
        m.detail = True
        for i in range(4):
            side = Wall(m,w,d,i)
            for j in range(-4,5):
                side.box(j*side.w/8,.11,.005,.005,.169,.01,'CBC6B7','metal')
            side.box(0,.113,.006,side.w,.008,.012,'B0B1AE','metal')
        for sign in (-1,1):
            for j in range(-4,5):
                m.box(sign*.18,.233,j*.079,.12,.007,.006,'79848A','metal')
        m.detail = False
    elif variant == 2:
        # A small tiled ticket office with an open waiting area.
        w, d = .416, .403
        m.box(-.145,.103,0,w,.151,d,'D2C8AD','concrete')
        roof(m,.18,w+.062,d+.096,.106,'894B35',0,-.145)
        for i in range(4):
            side = Wall(m,w,d,i,-.145)
            side.panel(0,.113,.002,.336,.056,'3D4A51','window')
            m.detail = True
            for j in range(-3,4):
                side.box(j*.056,.112,.004,.004,.059,.005,'4B3E32')
            side.box(0,.081,.009,.366,.005,.024,'937252')
            m.detail = False
        m.box(.212,.152,0,.318,.011,.438,'686257','paint')
        for z in (-.171,.171):
            for x in (.096,.333):
                m.box(x,.088,z,.009,.121,.009,'6B5845','paint')
        m.detail = True
        for z in (-.094,.04):
            bench(m,.324,.028,z)
        m.detail = False
        planting(m,.354,.028,.348,34,.339)
    else:
        # An urban interchange with an upper office and stair tower.
        w, d = .702, .538
        m.box(0,.094,0,w,.14,d,'46565D','window')
        m.box(0,.164,0,.765,.025,.746,'9F9E99','concrete')
        for i in range(4):
            side = Wall(m,w,d,i)
            side.windows(.176,1,.132,5,'C5B8A4','concrete','5A635C',.794)
            for j in (-2,-1,1,2):
                side.box(j*side.w*.222,.09,.014,.014,.122,.032,'BCADA0','concrete')
        terrace(m,.308,w,d)
        m.box(-.314,.25,-.156,.16,.45,.195,'927D6F','brick')
        m.box(-.314,.48,-.156,.17,.014,.206,'BDBBB4','paint')
        m.box(-.396,.252,-.156,.005,.399,.068,'4A5A5C','window')
        condenser(m,.105,.322,-.104)
        planting(m,.396,.028,.343,21,.46)


def generate(Model):
    variants = []
    for category, make, count in [('house',house,12),('apartment',apartment,12),
                                  ('office',office,12),('factory',factory,6),
                                  ('station-building',concourse,4)]:
        for i in range(count):
            m = Model()
            make(m,i)
            name = category if i==0 else f'{category}-{i}'
            m.save(name)
            if i:
                variants.append(name)
    for name in ('townhall','station','bus-stop',
                 'depot','hangar','shipyard','tree','pine'):
        m = Model()
        if name in ('tree','pine'):
            tree(m,name=='pine')
        elif name in ('depot','hangar','shipyard'):
            shed(m,name)
        elif name=='station':
            station(m)
        elif name=='bus-stop':
            bus_stop(m)
        else:
            civic(m,name=='townhall')
        m.save(name)
    return variants
