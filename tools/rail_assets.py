"""Original CC0 rail models for the starter pak. References in docs/RAIL_MODELS.md.

Y is measured from the rail head and +Z points towards the front of the train.
Work in metres, then convert once at export. Simutrans controls length per car.
"""
import math

SCALE = .035
CONTACT = .180 / SCALE
GAUGE = .020 / SCALE  # Distance from centre to either rail in the game's track mesh.
ENDS = (-1, 1)
FRAME = '303436'
STEEL = 'A6ABAA'
RUBBER = '202526'
ROOF = '666D70'
CREAM = 'E7D9B7'
SILVER = 'C5C9C7'
RED = 'B22E27'
GLASS = '28424D'
WHITE = 'E4E6E0'


def outline(w, h, r, steps):
    """Rounded rectangle and its outward normals, counterclockwise."""
    if not r:
        return [(a*w, b*h, a, b) for a, b in [(1, 1), (-1, 1), (-1, -1), (1, -1)]]
    for_corner = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
    points = []
    for k, (a, b) in enumerate(for_corner):
        for j in range(steps + 1):
            t = (k + j / steps) * math.pi / 2
            u, v = math.cos(t), math.sin(t)
            points.append((a*(w-r) + r*u, b*(h-r) + r*v, u, v))
    return points


def shell(m, rows, z=0, rear=None, smooth=()):
    """Loft horizontal rings with true corner normals. Each row gives height,
    half-width, half-length, corner radius and finish of the band above."""
    rings = []
    for y, w, l, r, *_ in rows:
        ring = outline(w, l, r, 1 if m.far else 5)
        rings.append([(x, y, d+z+(l-rear if d<0 and rear is not None else 0))
                      for x,d,_,_ in ring])
    bands = []
    for a, b in zip(rings, rings[1:]):
        normals = []
        for p, q, (_, _, nx, nz) in zip(a, b, ring):
            slope = ((p[0]-q[0])*nx + (p[2]-q[2])*nz) / (q[1]-p[1])
            k = 1/math.hypot(1,slope)
            normals.append((nx*k,slope*k,nz*k))
        bands.append(normals)
    # Average only at the rings forming the roof fillet. Keep sharp seams
    # between the skirt and the body even where their paint happens to match.
    bands.append([(0,1,0)]*len(ring))
    blends = {i:[tuple((a+b)/2 for a,b in zip(p,q)) for p,q in zip(bands[i-1], bands[i])]
              for i in smooth}
    for j, (row, a, b) in enumerate(zip(rows, rings, rings[1:])):
        lower, upper = blends.get(j,bands[j]), blends.get(j+1,bands[j])
        for i in range(len(a)):
            m.poly([a[i-1], b[i-1], b[i], a[i]], row[4], row[5] if len(row)>5 else 'paint',
                   [lower[i-1], upper[i-1], upper[i], lower[i]])
    m.poly(rings[0], FRAME, 'metal')
    m.poly(rings[-1][::-1], rows[-1][4], 'paint')


def vault(m, w, bottom, rise, length, color=ROOF, z=0):
    """Rolled roof sheet with elliptical eaves and smooth highlights."""
    count = 8 if m.far else 24
    curve, normals = [], []
    for i in range(count+1):
        a = i*math.pi/count
        curve.append((w*math.cos(a), bottom + rise*math.sin(a)))
        normals.append((rise*math.cos(a), w*math.sin(a), 0))
    front, back = [[(x, y, z+s*length/2) for x, y in curve] for s in (1, -1)]
    for i in range(count):
        a, b = normals[i:i+2]
        m.poly([back[i], back[i+1], front[i+1], front[i]], color, 'paint', [a,b,b,a])
    m.poly(front, color, 'paint')
    m.poly(back[::-1], color, 'paint')


def panel(m, side, depth, u, y, width, height, color, mat='paint', r=0, end=False, slope=0):
    """A single outward facing panel, optionally raked with a windscreen."""
    points = []
    radius = min(r, .49*width, .49*height) if not m.far else 0
    for x, dy, *_ in outline(width/2, height/2, radius, 3):
        d = side*(depth - slope*dy)
        points.append((u+x,y+dy,d) if end else (d,y+dy,u+x))
    if (side > 0) != end:
        points.reverse()
    m.poly(points, color, mat)


def window(m, side, depth, z, y, w, h, end=False, slope=0, divided=False):
    if not m.far:
        panel(m, side, depth+.010, z, y, w, h, FRAME, 'plain', .105, end, slope)
        panel(m, side, depth+.022, z, y, w-.052, h-.052, STEEL, 'metal', .087, end, slope)
    panel(m, side, depth+.035, z, y, w-.105, h-.105, GLASS, 'glass', .072, end, slope)
    if not m.far and divided:
        panel(m, side, depth+.048, z, y+.14, w-.065, .043, STEEL, 'metal', end=end)


def lamp(m, s, x, y, depth, r=.12, active=True):
    if m.far:
        return
    z = s*depth
    m.rod((x,y,z-s*.025), (x,y,z+s*.08), r*1.32, FRAME, n=12)
    m.rod((x,y,z+s*.077), (x,y,z+s*.095), r*1.13, STEEL, n=12)
    m.rod((x,y,z+s*.094), (x,y,z+s*.108), r,
          ('FFF3CD' if s>0 else 'BF2416') if active else '535857',
          'emissive' if active else 'glass', 12)


def digits(m, text, side, depth, y, h, color, offset=0, end=False):
    if m.far:
        return
    segments = {'0':'abcdef','1':'bc','2':'abged','3':'abgcd','4':'fgbc',
                '5':'afgcd','6':'afgcde','7':'abc','8':'abcdefg','9':'abcdfg'}
    bars = {'a':(0,.45,.46,.10),'b':(.20,.22,.10,.42),'c':(.20,-.22,.10,.42),
            'd':(0,-.45,.46,.10),'e':(-.20,-.22,.10,.42),'f':(-.20,.22,.10,.42),
            'g':(0,0,.46,.10)}
    for i, ch in enumerate(text):
        for bar in segments[ch]:
            x, dy, w, dh = bars[bar]
            u = ((i-(len(text)-1)/2)*.693+x)*h*side*(1 if end else -1)
            panel(m,side,depth,offset+u,y+dy*h,w*h,dh*h,color,end=end)


def bogies(m, offset, wheelbase=1.94, r=.435, gauge=GAUGE, axles=2):
    for z in (-offset, offset):
        m.box(0, .68, z, 1.78, .50, wheelbase+.53, FRAME, 'metal')
        if m.far:
            continue
        for i in range(axles):
            d = z + wheelbase*(i/(axles-1)-.5)
            m.rod((-.99,r,d), (.99,r,d), .126, FRAME, n=8)
            for s in ENDS:
                m.rod((s*(gauge-.103),r,d), (s*(gauge+.103),r,d), r, '737879', n=16)
                m.rod((s*(gauge+.104),r,d), (s*(gauge+.128),r,d), r*.87, FRAME, n=16)
                m.box(s*1.02, r+.03, d, .22,.30,.38,'3E4343','metal')
                m.rod((s*1.13,r+.03,d), (s*1.16,r+.03,d), .107,'707776',n=8)
        for s in ENDS:
            m.box(s*.98, .666, z, .19,.16,wheelbase+.48,'4E5354','metal')
            for d in (-.45,.45):
                m.rod((s*1.04,.69,z+d), (s*1.04,.983,z+d), .145, '50595A', n=8)
                for y in (.73,.82,.91):
                    m.rod((s*1.04,y,z+d), (s*1.04,y+.035,z+d), .165, FRAME, n=6)


def chassis(m, half, offset, wheelbase=1.94, gauge=GAUGE, axles=2, buffers=True):
    m.box(0,.933,0,2.49,.245,half*2-.31,FRAME,'metal')
    bogies(m, offset, wheelbase, .435, gauge, axles)
    for s in ENDS:
        m.box(0,.903,s*(half-.26),.33,.269,.52,FRAME,'metal')
        if m.far or not buffers:
            continue
        m.box(0,.99,s*(half-.58),2.74,.34,.235,'373C40','metal')
        for x in (-.87, .87):
            m.rod((x,.98,s*(half-.49)),(x,.98,s*(half-.066)),.135,FRAME,n=10)
            m.rod((x,.98,s*(half-.066)),(x,.98,s*(half-.01)),.225,'455054',n=12)
            a = (x*.52,.88,s*(half-.49))
            b = (x*.59,.48,s*(half-.34))
            m.rod(a,b,.04,RUBBER,n=6)
            m.rod(b,(x*.41,.58,s*(half-.25)),.04,RUBBER,n=6)


def power_boxes(m, space=2.8):
    m.box(0,.68,0,1.93,.47,space*1.84,'515658','metal')
    if m.far:
        return
    for s in ENDS:
        for i in (-1,0,1):
            z = space*.638*i
            m.box(s*.973,.612,z,.226,.57,.594*space,ROOF,'metal')
            panel(m,s,1.10,z,.636,.49*space,.4,'3D4242','metal',.02)
            for j in range(4):
                panel(m,s,1.116,z,.54+j*.064,.45*space,.03,ROOF,'metal')


def collector(m, z, base, raised=True):
    """Scissor frame with isolators and a level collector shoe."""
    y = base+.207
    top = CONTACT-.025 if raised else y+.21
    color = '733F35'
    m.box(0,y-.04,z,1.19,.08,1.40,FRAME,'metal')
    for side in ENDS:
        if m.far and side<0:
            continue
        x = .46 * side
        for s in ENDS:
            hinge = (x, (y+top)*.5, z+s*(1.19 if raised else 1.53))
            m.rod((x,y,z+.45*s), hinge, .042, color, n=5)
            m.rod(hinge, (x,top,z), .032, color, n=5)
            if not m.far:
                # Seat the insulator in the underside of the frame. A cap
                # flush with the frame's top fights the metal as the train moves.
                m.rod((x,base-.07,z+s*.57), (x,y-.045,z+s*.57), .11,'AB957A','plain',7)
    m.rod((-.89,top,z),(.89,top,z),.025,FRAME,n=6)
    if not m.far:
        for s in ENDS:
            m.rod((s*.89,top,z),(s*1.06,top-.14,z),.023,FRAME,n=5)


def diesel(m):
    """BR 212. The asymmetric hoods leave room for walkways either side."""
    red = '9B2924'
    chassis(m,7.1,3.19,2.17)
    power_boxes(m,1.67)
    m.box(0,1.244,0,2.87,.31,12.98,FRAME,'metal')
    # Continuous white pinstripe follows the curved nose of the long hood.
    for s, inner in [(1,.8),(-1,2.06)]:
        half = (6.18-inner)/2
        mid = s*(6.18+inner)/2
        shell(m, [(1.37,.986,half,.19,red),(1.49,.986,half,.19,CREAM),
                  (1.56,.986,half,.19,red),(2.666,.986,half,.19,CREAM),
                  (2.742,.986,half,.19,red),(2.82,.958,half-.02,.2,red),
                  (2.89,.895,half-.083,.185,red)], mid, smooth=(5,6))
        if s>0:
            panel(m,s,6.197,0,2.112,1.55,1.047,'3B3634','plain',.066,True)
            if not m.far:
                for j in range(15):
                    panel(m,s,6.22,0,1.64+.067*j,1.49,.029,'79554A','metal',end=True)
        lamp(m,s,0,2.93,6.035,active=s>0)
        for d in ENDS:
            lamp(m,s,d*1.14,1.62,6.17,active=s>0)
            if m.far:
                continue
            m.box(d*1.14,1.587,s*6.086,.318,.38,.202,red,'paint')
            for j in range(3):
                m.box(d*1.24,.47+j*.247,s*6.247,.43,.057,.456,ROOF,'metal')
            for dz in (-.205,.205):
                m.box(d*1.073,.804,s*(6.247+dz),.073,.757,.059,FRAME,'metal')
            for x in (.74,1.315):
                m.rod((d*x,1.364,s*6.322),(d*x,2.39,s*6.322),.026,CREAM,'paint',6)
            m.rod((d*.74,2.39,s*6.322),(d*1.315,2.39,s*6.322),.026,CREAM,'paint',6)
            for j in range(5 if s>0 else 4):
                z = mid + s*(j-(2 if s>0 else 1.5))*(.976 if s>0 else .94)
                panel(m,d,.999,z,2.119,.9,1.022,'6C261D',r=.038)
                panel(m,d,1.011,z,2.119,.857,.978,red,r=.022)
                if j in (1,3,4):
                    panel(m,d,1.023,z,2.136,.72,.716,'422523')
                    for k in range(9):
                        panel(m,d,1.036,z,1.828+k*.077,.735,.042,red)
                panel(m,d,1.042,z-.318,2.355,.045,.184,STEEL,'metal')
            m.rod((d*1.03,2.682,s*(inner+.18)),(d*1.03,2.682,s*5.92),.021,CREAM,'paint',6)
    shell(m, [(1.37,1.46,1.488,.14,red),(1.49,1.46,1.488,.14,CREAM),
              (1.56,1.46,1.488,.14,red),(2.666,1.46,1.488,.14,CREAM),
              (2.742,1.46,1.488,.14,red),(3.886,1.46,1.488,.14,red)],-.63)
    vault(m,1.54,3.868,.26,3.16,'918E85',-.63)
    for s in ENDS:
        for x in (-1.08,0,1.08):
            window(m,s,1.488-.63*s,x,3.34,.53 if x else 1.43,.876,True)
        panel(m,s,1.472,-1.518,2.62,.91,2.335,'582624',r=.075)
        panel(m,s,1.485,-1.518,2.62,.842,2.269,red,r=.061)
        for z in (-1.518,-.596,.291):
            window(m,s,1.49,z,3.29,.743,.98)
        if not m.far:
            m.rod((1.53*s,1.31,-2.039),(1.53*s,2.671,-2.039),.028,STEEL)
            digits(m,'212',s,1.49,2.095,.211,WHITE,-.178)
    m.box(0,3.458,1.183,.514,1.497,.494,'594E46','metal')
    m.rod((0,4.167,1.183),(0,4.259,1.183),.209,FRAME,n=14)
    if not m.far:
        m.rod((0,2.876,4.376),(0,2.932,4.376),.716,FRAME,n=22)
        for j in range(-8,9):
            m.box(j*.078,2.94,4.376,.023,.022,2*math.sqrt(.505-(j*.078)**2),ROOF,'metal')


def locomotive(m, family):
    """Double-cab locomotive. Rake and corner radius follow each type's nose."""
    color, apron, rake, radius, axles = {
        'gale': (RED, '62696B', .38, .28, 2),
        'tee': (CREAM, '8A2826', .45, .60, 3),
        'classic': ('385D4D', '3D4543', .07, .31, 2),
        'diesel': (CREAM, '175263', .18, .39, 2),
    }[family]
    electric = family != 'diesel'
    chassis(m,7.15,3.62,3.5 if axles==3 else 2.11,axles=axles)
    power_boxes(m,1.61)
    w, l = 1.485, 6.603
    shell(m,[(1.,1.33,l-.16,radius,FRAME),(1.31,w,l,radius,apron),
             (2.057,w,l,radius,color),(2.34,w,l,radius,color),
             (3.502,w,l-1.162*rake,radius,color),
             (3.679,1.451,l-1.162*rake-.081,radius,ROOF),
             (3.91,1.255,l-1.162*rake-.264,radius,ROOF),
             (4.014,.928,l-1.162*rake-.39,radius,ROOF)],smooth=(4,5,6,7))
    if electric:
        collector(m,-3.435,4.002)
        collector(m,3.435,4.002,False)
        if not m.far:
            for i in range(5):
                x = (-1)**i*.313
                z = (i-2)*.704
                m.rod((x,4.,z),(x,4.207,z),.11,'A08F78','plain',8)
                m.rod((x,4.18,z),(x,4.18,z+.71),.033,'794B3B',n=6)
                m.rod((x,4.18,z+.71),(-x,4.18,z+.71),.033,'794B3B',n=6)
    else:
        for z in (-1.78,-.47,.84):
            m.rod((0,4.,z),(0,4.042,z),.567,FRAME,n=16)
            if not m.far:
                for i in range(-5,6):
                    m.box(i*.09,4.05,z,.03,.03,.957,ROOF,'metal')
        m.box(0,4.148,2.613,1.145,.332,.64,FRAME,'metal')
    for s in ENDS:
        face = l-.56*rake
        mask = family == 'gale'
        if mask:
            panel(m,s,face+.012,0,2.90,2.38,1.105,FRAME,'paint',.104,True,rake)
            panel(m,s,l+.016,0,1.689,1.91,.438,WHITE,end=True)
        for d in ENDS:
            span = w-radius-.048
            window(m,s,face+.021,d*span*.501,2.90,span*.971,.924,True,rake)
            lamp(m,s,d*.863,1.607,l-.035 if family=='tee' else l,active=s>0)
            window(m,s,w,5.123*d,2.852,.84,.964)
            panel(m,s,w+.009,4.191*d,2.373,.805,2.178,FRAME,r=.055)
            panel(m,s,w+.022,4.191*d,2.373,.745,2.112,color,r=.044)
            window(m,s,w+.026,4.191*d,2.865,.559,.729)
            if not m.far:
                m.rod((d*.68,2.404,s*(l+.033)), (d*.18,3.062,s*(l-.722*rake+.066)),
                      .024,RUBBER,'plain',5)
                for dz in (-.456,.456):
                    m.rod((s*1.53,1.146,4.191*d+dz),(s*1.53,2.43,4.191*d+dz),.026,STEEL,n=5)
                for k in range(3):
                    m.box(s*1.38,.578+k*.245,4.191*d,.217,.062,.601,ROOF,'metal')
        lamp(m,s,0,3.486,l-1.105*rake,.103,s>0)
        if not mask:
            panel(m,s,l+.021,0,1.837,.927,.218,FRAME,end=True)
        # Split louvers on the TEE below its continuous roof intake band.
        for i in range(6):
            z = (i-2.5)*1.202
            for y in ([2.42,3.134] if family=='tee' else [3.132]):
                panel(m,s,w+.016,z,y,1.147,.554,'414646','metal',.033)
                if not m.far:
                    for j in range(6):
                        panel(m,s,w+.03,z,y-.227+j*.09,1.13,.049,'787E7D','metal')
        number = {'gale':'120','tee':'103','diesel':'218','classic':'140'}[family]
        digits(m,number,s,w+.023,1.697,.204,WHITE)
        digits(m,number,s,l+.039,1.841,.123,FRAME if mask else WHITE,end=True)
        if not m.far:
            for j in range(2):
                panel(m,s,w+.021,0,1.365+j*.085,7.304,.04,STEEL,'metal')


def gangway(m, s, half):
    m.box(0,2.153,s*(half-.337),1.42,2.304,.599,RUBBER)
    panel(m,s,half-.023,0,2.15,1.096,2.066,'757C79','metal',.086,True)
    if m.far:
        return
    panel(m,s,half-.009,0,2.49,.812,.782,GLASS,'glass',.062,True)
    for j in range(4):
        m.box(0,2.153,s*(half-.401+j*.107),1.518,2.365,.043,'464A4C')


def doors(m, s, w, x, width, color, paired=False, bottom=1.075):
    h = 3.168-bottom
    panel(m,s,w+.012,x,bottom+h/2,width,h,FRAME,r=.042)
    if not m.far and getattr(m, 'sliding', False):
        m.passenger_door(s, x, width-.087, bottom+.038, 3.130, w+.020, single=not paired)
    sections = 2 if paired else 1
    d = (width-.06)/sections
    for i in range(sections):
        u = x+(i-(sections-1)/2)*d
        panel(m,s,w+.027,u,bottom+h/2,d-.027,h-.076,color,r=.034)
        window(m,s,w+.031,u,2.554,d*.764,.935)
        if not m.far:
            panel(m,s,w+.041,u+d*.292,1.807,.046,.187,STEEL,'metal')
    if not m.far:
        m.box(s*w,bottom-.058,x,.133,.084,width,STEEL,'metal')


def coach(m, family):
    """Local, express, double-deck and mail cars share a structural underframe."""
    wall, waist, roof = {
        'local': (SILVER, '476473', '737D7F'),
        'express': (WHITE, RED, 'AEB6B6'),
        'green': ('46604B', '364835', '666865'),
        'double': (RED, 'D9D7CF', '828C8E'),
        'mail': ('D4AF46', '405458', '707473'),
        'blue': ('334763', 'D8D9D2', '7F8383'),
        'dmu': ('E0CCAD', '3B736F', '6E7779'),
    }[family]
    high = family == 'double'
    w, t, l = 1.414, 4.001 if high else 3.394, 6.655
    chassis(m,7.15,4.49,1.937)
    power_boxes(m)
    if high:
        m.box(0,.722,0,w*2,.619,6.806,wall,'paint')
    shell(m,[(.914,w-.083,l-.072,.15,waist),(1.079,w,l,.166,waist),
             (1.333,w,l,.166,wall),(t,w,l,.166,roof)])
    vault(m,w+.009,t,.452,2*l-.133,roof)
    for s in ENDS:
        gangway(m,s,7.15)
        if family=='local':
            panel(m,s,w+.008,0,1.427,12.952,.065,CREAM)
            for d in ENDS:
                doors(m,s,w,d*3.618,1.612,'ADB5B4',True)
            openings = [(i*1.083,1.014) for i in range(-2,3)]
            openings += [(d*5.93,.74) for d in ENDS]
            openings += [(d*4.973,.86) for d in ENDS]
        elif high:
            for d in ENDS:
                doors(m,s,w,d*4.087,1.591,'DDDDDA',True)
                window(m,s,w,d*5.64,2.263,1.135,.959)
            for i in range(-2,3):
                window(m,s,w,i*1.205,1.634,1.126,.792)
            openings = [(i*1.211,1.132) for i in range(-2,3)]
        elif family=='mail':
            for d in ENDS:
                doors(m,s,w,3.336*d,2.194,waist,True)
            openings = [(i*1.298,.788) for i in (-4,-1,0,1,4)]
        else:
            panel(m,s,w+.012,0,1.625,12.983,.158 if family!='dmu' else .562,waist)
            for d in ENDS:
                doors(m,s,w,d*5.813,.985,wall)
            openings = [(i*1.146,1.023) for i in range(-4,5)]
        for z, width in openings:
            window(m,s,w,z,3.213 if high else 2.552,width,1.035,
                   divided=family in ('local','green','blue'))
        if not m.far:
            m.box(s*w,t-.028,0,.044,.066,12.968,STEEL,'metal')
            if not high:
                if family=='local':
                    digits(m,'2',s,w+.021,2.451,.19,FRAME,-2.742)
                digits(m,'80235',s,w+.038,1.479,.087,FRAME)
            for d in ENDS:
                lamp(m,s,d*1.077,2.894,l,.08,False)
        if family=='dmu':
            window(m,s,l,s*1.035,2.594,.528,.809,True)
    for i in range(-3,4):
        if not m.far:
            m.box(0,t+.446,i*1.59,.417,.111,.319,ROOF,'metal')


def local_car(m, family, cab=True, powered=False):
    tram = family.startswith('tram')
    narrow = family=='rural'
    suburban = family=='jnr'
    w = 1.163 if tram else (1.24 if narrow else 1.416)
    l = 10.071 if narrow else 6.734
    body = 'CE5126' if (narrow or suburban) else ('AE2F2A' if family in ('tram','railbus') else '327170')
    upper = body if (suburban or narrow) else CREAM
    y = .663 if tram else 1.027
    roof = 3.273 if tram else 3.503
    chassis(m,l+.388,l*.652,1.875,.015/SCALE if narrow else GAUGE,buffers=False)
    power_boxes(m,l*.36)
    shell(m,[(y,w-.116,l-.12,.26,body),(y+.194,w,l,.32,body),
             (1.857,w,l,.32,upper),(roof,w,l,.32,ROOF)])
    vault(m,w+.015,roof,.308,2*l-.332,'888E8B')
    if powered:
        collector(m,-2.441,roof+.308)
    for s in ENDS:
        is_cab = cab and (s>0 or not suburban)
        if not is_cab:
            gangway(m,s,l+.388)
        elif narrow or family=='railbus':
            panel(m,s,l+.011,0,2.174,.689,2.277,FRAME,r=.04,end=True)
            panel(m,s,l+.026,0,2.19,.612,2.14,body,r=.038,end=True)
            window(m,s,l+.037,0,2.621,.55,.974,True)
            for d in ENDS:
                window(m,s,l,d*.653,2.621,.547,.974,True)
                lamp(m,s,d*.805,3.293,l,.122)
                lamp(m,s,d*.86,1.577,l,.094,False)
            panel(m,s,l+.016,0,3.42,.624,.235,'413F3B',end=True)
        elif suburban:
            for i in (-1,0,1):
                window(m,s,l,i*.721,2.575,.687,1.049,True)
            lamp(m,s,0,3.53,l-.105,.172)
            for d in ENDS:
                lamp(m,s,d*.89,1.711,l,.104,False)
                panel(m,s,l+.015,d*.573,3.295,.692,.217,FRAME,end=True)
        else:
            window(m,s,l,0,2.495,1.48,1.039,True)
            panel(m,s,l+.029,0,3.13,.834,.201,FRAME,end=True)
            lamp(m,s,0,1.474,l,.163)
            if not m.far:
                m.box(0,.617,s*l,1.94,.277,.128,FRAME,'metal')
        if suburban:
            z_doors = [-4.983,-1.775,1.433,4.641]
            for z in z_doors:
                doors(m,s,w,z,1.217,body,True)
            for z in (-3.379,-.171,3.037):
                for d in ENDS:
                    window(m,s,w,z+.455*d,2.546,.86,1.027,divided=True)
            window(m,s,w,5.876,2.61,.795,.983)
            window(m,s,w,-5.997,2.61,.631,.983)
        else:
            for d in ENDS:
                doors(m,s,w,d*(l-1.776),1.275,body,tram,y+.091)
                window(m,s,w,d*(l-.726),2.546,.639,.989)
            n = 6 if narrow else 3
            step = (l-2.485)/n
            for i in range(2*n):
                window(m,s,w,(i-n+.5)*step,2.546,step-.14,1.075,divided=True)
        if not m.far:
            m.box(s*w,roof-.011,0,.041,.057,2*l-.526,ROOF,'metal')
            if is_cab:
                m.rod((s*.596,2.055,s*(l+.064)),(s*.37,2.712,s*(l+.064)),.022,RUBBER,n=5)
    if not m.far:
        for i in range(-3,4):
            if not powered or abs(i+1.5)>1:
                m.rod((0,roof+.295,i*1.604),(0,roof+.41,i*1.604),.237,STEEL,n=10)


def streamlined(m, family, cab=True):
    """Taper the upper body into a sloping windscreen. End cars have a flat
    gangway at the rear, the stand-alone guideway vehicles have two cabs."""
    mono, mag = family=='monorail', family=='maglev'
    guided = mag or mono
    half = 10.702 if mag else 7.14
    l = half - (.07 if guided else .295)
    w = 1.636 if mag else 1.481
    accent = '147B87' if mag else ('2475A2' if mono else ('395166' if family=='speed' else RED))
    base = .256 if guided else .848
    r = .451
    slope = 1.71 if mag else (.62 if mono else 1.29)
    slope = slope if cab else 0
    if guided:
        for s in ENDS:
            # Side skirts flank the beam with a clear recess between them.
            m.box(s*1.286,.192,0,.382,.674,2*l-1.27,ROOF,'metal')
            m.box(s*1.288,.381,0,.415,.091,2*l-1.13,accent,'paint')
    else:
        chassis(m,half,3.807,buffers=False)
        m.box(0,.73,0,2.692,.452,l*2-.817,ROOF,'paint')
        gangway(m,-1,half)
        if not cab:
            gangway(m,1,half)
    # Work around the front origin for each slice so one end remains vertical.
    rows = [(base,w-.193,l-.387,.41,ROOF),
            (base+.261,w-.062,l-.182,.443,WHITE),
            (1.561,w,l,r,accent),(1.772,w,l,r,WHITE),
            (1.942,w,l,r,WHITE),(3.259,w,l-1.317*slope,r,WHITE),
            (3.427,w-.032,l-1.531*slope-.094,r,WHITE),
            (3.589,w-.195,l-1.531*slope-.371,.324,SILVER),
            (3.703,w-.526,l-1.531*slope-.518,.288,SILVER)]
    shell(m,rows,rear=None if guided else l,smooth=(1,2,5,6,7,8))
    for s in ENDS:
        end_extent = l-1.531*slope-.792
        start = -end_extent if guided else -l+.53
        panel(m,s,w+.008,(end_extent+start)/2,2.586,end_extent-start,1.218,FRAME,r=.126)
        panel(m,s,w+.014,0,1.42,2*l-1.065,.053,'E27937' if mag else '56A476' if mono else accent)
        if guided:
            for i in ENDS:
                doors(m,s,w,(end_extent-.736)*i,1.136,WHITE,True)
            start += 1.41
            end_extent -= 1.41
        else:
            doors(m,s,w,start+.658,1.139,WHITE)
            start += 1.401
        count = max(2,round((end_extent-start)/1.203))
        step = (end_extent-start)/count
        for i in range(count):
            window(m,s,w+.009,start+step*(i+.5),2.604,step-.087,.977)
        if not (guided or (s>0 and cab)):
            continue
        z = l-.685*slope
        panel(m,s,z+.021,0,2.627,2.033,1.061,FRAME,'paint',.172,True,slope)
        panel(m,s,z+.046,0,2.627,1.883,.956,GLASS,'glass',.145,True,slope)
        for h in ENDS:
            panel(m,s,l+.017,h*.848,1.821,.46,.232,FRAME,r=.078,end=True)
            panel(m,s,l+.031,h*.848,1.821,.324,.094,'FFEFCD' if s>0 else 'A82920',
                  'emissive',.046,True)
            if not m.far:
                m.rod((h*.661,2.211,s*(l-.269*slope+.084)),
                      (h*.216,2.679,s*(l-.737*slope+.084)),.022,RUBBER,n=6)
        panel(m,s,l-.011,0,1.151,1.033,.334,FRAME,r=.117,end=True,
              slope=-.182/(1.561-base-.261))
    if mono:
        m.box(0,3.769,0,1.803,.207,4.122,STEEL,'metal')
        for z in (-1.,1.):
            m.rod((0,3.873,z),(0,3.902,z),.515,FRAME,n=12)


def steam(m, tank=False):
    """Spoked drivers, connecting rods and running boards on a steam chassis."""
    red = '9E2C23'
    black = '282B2C'
    half = 7.067
    m.box(0,1.108,0,1.287,.622,13.066,red,'paint')
    m.box(0,1.689,0,2.828,.194,12.98,black,'metal')
    m.box(0,.941,0,.384,.318,2*half,FRAME,'metal')
    for z in (-4.73,-1.93,0,1.93,4.34,5.603):
        r = .913 if abs(z)<3 else .488
        for s in ENDS:
            x = s*GAUGE
            m.rod((x-.12,r,z),(x+.12,r,z),r,'635B53',n=8 if m.far else 20)
            if m.far:
                continue
            m.rod((x+s*.123,r,z),(x+s*.15,r,z),.901*r,'422D26',n=20)
            m.rod((x+s*.151,r,z),(x+s*.224,r,z),.242*r,red,n=10)
            for j in range(6):
                t = j*math.pi/6
                y1, z1 = .904*r*math.cos(t), .904*r*math.sin(t)
                m.rod((x+s*.174,r-y1,z-z1),(x+s*.174,r+y1,z+z1),.053,red,'paint',4)
    for s in ENDS:
        m.box(s*.882,.718,.808,.121,.187,5.751,red,'paint')
        m.box(s*1.063,.882,3.536,.659,.734,1.381,black,'metal')
        m.rod((s*1.054,.725,2.998),(s*1.054,1.188,-.329),.088,STEEL,n=6)
        m.box(s*1.093,1.258,0,.496,.229,8.908,red,'paint')
        if tank:
            m.box(s*.899,2.346,-.764,.895,1.403,7.985,black,'paint')
        else:
            m.box(s*1.194,2.761,4.647,.047,1.639,2.441,'34383A','metal')
        lamp(m,1,s*.978,1.937,6.314)
    for s in ENDS:
        m.box(0,.994,s*6.393,2.773,.38,.307,red,'paint')
        if not m.far:
            for x in ENDS:
                m.rod((x*.887,.994,s*6.45),(x*.887,.994,s*6.937),.117,FRAME,n=8)
                m.rod((x*.887,.994,s*6.936),(x*.887,.994,s*7.034),.211,FRAME,n=12)
    m.rod((0,2.645,-4.112),(0,2.645,5.643),1.029,black,n=12 if m.far else 28)
    m.rod((0,2.645,5.632),(0,2.645,5.797),.846,'3A3C3A',n=18)
    m.rod((0,3.534,4.516),(0,4.296,4.516),.35,black,n=16)
    m.rod((0,4.18,4.516),(0,4.331,4.516),.428,FRAME,n=16)
    for d in (-2.092,.335,2.407):
        m.rod((0,3.56,d),(0,3.872,d),.449,'34373A',n=12)
        m.ellipsoid(0,3.869,d,.898,.498,.898,black,n=10,rings=4)
    if not m.far:
        for j in range(-3,6):
            m.rod((0,2.645,j-.044),(0,2.645,j+.044),1.045,'474C4F',n=20)
        for s in ENDS:
            for h in (2.3,2.61,2.91):
                m.rod((s*1.082,h,-3.969),(s*1.082,h,4.676),.043,'68645E',n=6)
    m.box(0,2.683,-4.91,2.79,2.414,3.148,black,'paint')
    vault(m,1.462,3.884,.355,3.346,black,-4.91)
    for s in ENDS:
        window(m,s,1.4,-4.998,3.225,1.271,1.003,divided=True)
        panel(m,s,1.424,-4.805,2.286,1.044,.383,red,r=.033)
        window(m,s,4.91*(-s)+1.579,s*1.065,3.445,.544,.613,True)


def freight(m, kind):
    """Unpowered stock. Load state is not passed to the model lookup."""
    chassis(m,7.095,4.426)
    rust = '8A4936'
    m.box(0,1.119,0,2.879,.247,13.023,rust,'paint')
    if kind in ('tank','silo'):
        if kind=='tank':
            m.rod((0,2.475,-5.628),(0,2.475,5.628),1.288,'909A98',n=12 if m.far else 28)
            for s in ENDS:
                m.ellipsoid(0,2.475,s*5.612,2.572,2.572,1.134,'909A98','paint',14,8)
                m.box(0,1.367,s*4.651,2.43,.367,1.088,FRAME,'metal')
                m.rod((0,3.677,s*1.807),(0,3.967,s*1.807),.36,ROOF,n=12)
                panel(m,s,1.298,0,2.475,10.998,.213,'BF6424')
        else:
            for j in (-1,0,1):
                z = 3.931*j
                m.rod((0,1.234,z),(0,3.368,z),1.329,STEEL,n=14)
                m.ellipsoid(0,3.356,z,2.657,.811,2.657,STEEL,'metal',12,5)
                m.rod((0,3.718,z),(0,3.946,z),.384,FRAME,n=10)
        if not m.far:
            for s in ENDS:
                m.rod((1.421,1.248,.244*s),(1.421,3.879,.244*s),.031,FRAME,n=6)
                m.rod((1.421,3.879,.244*s),(0,3.879,.244*s),.031,FRAME,n=6)
            for i in range(9):
                m.rod((1.421,1.418+.287*i,-.244),(1.421,1.418+.287*i,.244),.029,FRAME,n=5)
    elif kind in ('container','box'):
        container = kind=='container'
        if container:
            for i, c in enumerate(('235067','813336','DBDACE')):
                m.box(0,2.475,(i-1)*4.166,2.599,2.448,4.059,c,'paint')
        else:
            m.box(0,2.475,0,2.615,2.448,12.562,rust,'paint')
            vault(m,1.36,3.699,.216,12.71)
        if m.far:
            return
        for s in ENDS:
            for j in range(-22,23):
                m.box(s*1.317,2.475,j*.274,.061,2.396,.064,'4F4F4A','metal')
            if not container:
                panel(m,s,1.356,0,2.436,3.291,2.271,'582F2A')
                panel(m,s,1.372,0,2.436,3.198,2.184,'A4634B')
                m.box(s*1.395,2.436,.084,.071,2.184,.098,ROOF,'metal')
            for x in (-.855,-.527,.527,.855):
                m.rod((x,1.335,6.316*s),(x,3.644,6.316*s),.043,STEEL,n=6)
    elif kind in ('open','hopper','tender'):
        h = {'open':1.298,'hopper':2.392,'tender':2.436}[kind]
        color = FRAME if kind=='tender' else rust
        for s in ENDS:
            m.box(s*1.349,1.225+h/2,0,.125,h,12.961,color,'paint')
            m.box(0,1.225+h/2,s*6.414,2.694,h,.145,color,'paint')
            if not m.far:
                for j in range(-6,7):
                    m.box(s*1.443,1.225+h/2,j*1.028,.084,h,.132,color,'metal')
                m.box(s*1.376,1.225+h,0,.166,.07,12.991,FRAME,'metal')
        if kind=='tender':
            m.box(0,3.442,0,2.549,.341,12.614,'181919','gravel')
            if not m.far:
                for j in range(5):
                    m.ellipsoid(0,3.583,(j-2)*2.435,2.618,.83,3.528,FRAME,'gravel',9,5)
    elif kind=='carrier':
        for s in ENDS:
            m.box(s*1.303,2.687,0,.436,.124,12.768,'A35938','metal')
            for i in range(-3,4):
                m.box(s*1.401,2.035,i*1.994,.103,1.771,.106,'9D4830','metal')
    elif kind=='stake':
        for s in ENDS:
            for i in range(-3,4):
                m.box(s*1.337,2.112,i*1.983,.136,2.013,.106,'7E4132','metal')


def sprinter(m):
    """Low freight power car with cab over the forward truck."""
    chassis(m,7.095,4.426)
    m.box(0,1.119,0,2.879,.247,13.023,'A84126','paint')
    power_boxes(m)
    shell(m,[(1.175,1.354,1.346,.21,RED),(1.386,1.474,1.431,.24,'D55126'),
             (2.145,1.474,1.431,.24,'D55126'),(3.427,1.474,1.001,.24,'D55126'),
             (3.678,1.26,.843,.19,ROOF)],z=5.024,rear=1.431,smooth=(3,4))
    window(m,1,6.241,0,2.79,2.349,1.074,True,.3354)
    for s in ENDS:
        lamp(m,1,s*.952,1.676,6.467)
        doors(m,s,1.474,4.454,.988,'C63A23')
        window(m,s,1.474,5.343,2.814,.682,.901)
        if not m.far:
            for j in range(6):
                m.box(s*1.355,1.283,-5.843+j*1.803,.137,.101,.165,STEEL,'metal')


def horse_pair(m):
    """The harness and alternating legs use a static walking pose."""
    m.box(0,.847,-1.472,2.147,.117,.113,'503A27','plain')
    for side in ENDS:
        x = side*.596
        coat = '81452C' if side>0 else '55362B'
        dark = '35261F'
        n = 4 if m.far else 10
        def oval(dx,y,z,a,b,c,col):
            m.ellipsoid(x+dx,y,z,a,b,c,col,n=n,rings=n//2+1)
        oval(0,1.317,0,.72,.873,1.958,coat)
        oval(0,1.363,-.659,.785,.84,.843,coat)
        m.rod((x,1.371,.534),(x,2.025,1.051),.263,coat,'plain',n)
        oval(0,2.021,1.191,.461,.552,.57,coat)
        m.rod((x,2.033,1.259),(x,1.669,1.63),.179,coat,'plain',n)
        oval(0,1.657,1.63,.353,.319,.355,dark)
        m.rod((x,1.557,-.909),(x,.489,-1.308),.092,dark,'plain',n)
        for d in ENDS:
            if m.far:
                m.rod((x,1.12,d*.66),(x,.053,d*.65),.152,dark,'plain',n)
                continue
            for z in (-.67,.651):
                fore = z>0
                dx = d*.215
                step = .163*d*side*(1 if fore else -1)
                knee = z + (-.188 if not fore else .053) + step*.46
                oval(dx,1.122,z,.319,.704,.455,coat)
                m.rod((x+dx,1.133,z),(x+dx,.552,knee),.108,coat,'plain',n)
                m.rod((x+dx,.58,knee),(x+dx,.116,z+step),.067,dark,'plain',n)
                oval(dx,.105,z+step+.04,.191,.212,.269,dark)
            oval(d*.112,2.316,1.152,.1,.277,.128,coat)
            oval(d*.208,2.056,1.311,.058,.075,.094,'171717')
            m.rod((x+d*.364,1.284,.61),(x+d*.364,.877,-1.463),.028,dark,'plain',5)
            m.rod((x+d*.364,1.284,.61),(x+d*.234,1.812,.612),.062,dark,'plain',6)
            m.rod((x+d*.22,2.047,1.166),(x+d*.171,1.73,1.587),.035,dark,'plain',6)


def horses(m):
    # The pak reserves a whole car length for the separately purchased team.
    m.box(0,.854,-.58,.129,.123,11.28,'674835','plain')
    start = len(m.faces)
    horse_pair(m)
    pair = m.faces[start:]
    del m.faces[start:]
    for offset in (-.89,4.415):
        m.faces.extend(([(x,y,z+offset) for x,y,z in points],rgb,mat,normals,detail)
                       for points,rgb,mat,normals,detail in pair)


def generate(Model, *, sliding_only=None):
    """Write detailed and distant geometry, returning extra pak64 bindings.

    The main generator already binds the starter diesel and coach, both custom
    transport pak descriptors, and the five general railway categories.
    """
    mappings = []

    def build(name, fn, *args, reverse=False):
        if sliding_only is not None and name not in sliding_only:
            return
        m = Model()
        m.sliding = sliding_only is not None
        for far in (False, True):
            m.far = far
            m.detail = -1 if far else True
            fn(m, *args)
        sign = -1 if reverse else 1
        if m.sliding:
            m.transform_doors(m, SCALE, sign)
        m.faces = [([(x*SCALE*sign,y*SCALE,z*SCALE*sign) for x,y,z in points], rgb, mat,
                    [(x*sign,y,z*sign) for x,y,z in normals], detail)
                   for points,rgb,mat,normals,detail in m.faces]
        m.save(name)

    build('train-local', diesel)
    build('train', locomotive, 'gale')
    build('loco-tee', locomotive, 'tee')
    build('loco-electric', locomotive, 'classic')
    build('loco-diesel', locomotive, 'diesel')
    build('loco-steam', steam)
    build('loco-tank', steam, True)
    build('cargo-leading', sprinter)
    build('cargo-trailing', sprinter, reverse=True)
    build('tram-team', horses)
    build('coach', coach, 'local')
    for family in ('express','blue','mail','green','double','dmu'):
        build('coach-'+family, coach, family)
    build('tram', local_car, 'tram', True, True)
    build('tram-green', local_car, 'tram-green', True, True)
    build('tram-trailer', local_car, 'tram', False)
    build('narrowgauge', local_car, 'rural')
    build('railbus', local_car, 'railbus')
    build('commuter', local_car, 'jnr', True, True)
    build('commuter-rear', local_car, 'jnr', True, False, reverse=True)
    build('commuter-motor', local_car, 'jnr', False, True)
    build('commuter-car', local_car, 'jnr', False)
    build('monorail', streamlined, 'monorail')
    build('maglev', streamlined, 'maglev')
    for family in ('express','speed'):
        build('train-'+family, streamlined, family)
        build('train-'+family+'-rear', streamlined, family, reverse=True)
        build('train-'+family+'-car', streamlined, family, False)
    for kind in ('box','tank','silo','container','hopper','open','flat','carrier','stake','tender'):
        build('wagon-'+kind, freight, kind)

    # Unrelated descriptors of the same class share a mesh. Matching by
    # descriptor also works in the depot and catalogue without a live convoy.
    groups = {
        'train': '1Ellok 3Ben185 NS1600',
        'train-local': '3Diesellokomotive BRV36 SD40-2-back SD40-2-front',
        'loco-tee': '0Ben103',
        'loco-electric': '1Ben140 2Ben155 BB1280 BB200 Be5-7 CC7100 Class86 E44 NS1000',
        'loco-diesel': '2Diesellokomotive Br118DR Br234 1TPEllok F7back',
        'loco-steam': '221A A3-5 BR01 BR38 BR39 BR45 JR_9600 kkStB110 Borsig 2Garrat Adler',
        'loco-tank': '1Dampflokomotive BR85 Eb3-5 Ed2x2 Hunslet JNR_C11 kkStB91 1Garrat 3Garrat',
        'coach': 'TPPassagierwagen',
        'coach-blue': 'JR-OHA35 SlamdoorExpress',
        'coach-green': 'PrPersonenwagen AdlerPersonenwagen Pferdebahnwagen',
        'coach-mail': 'Postwagen PrPostwagen Mailwagon',
        'coach-double': 'DoubleDecker',
        'coach-express': 'Grossraumwagen',
        'coach-dmu': 'Br614car TPBeiwagen',
        'railbus': 'TPSchienenbus Br614front Br614back',
        'tram': 'T13 Lowa Tatra-T4',
        'tram-team': 'Pferdebahn',
        'tram-green': 'T24 Tram_GT6_Kopf Tram_GT6_Ende CombinoShortA(Mc) CombinoShortB(Mc)',
        'tram-trailer': 'TB13 TB24 Lowa_Anhaenger Tatra-T4_Wagon CombinoShort(T) CombinoShortE(T)',
        'commuter': 'JNR-Mc101',
        'commuter-rear': 'JNR-Mtc100 JNR-Tc100',
        'commuter-motor': 'JNR-Mt100',
        'commuter-car': 'JNR-M101',
        'emu-e233-leading': 'JRE-Tcf233',
        'emu-e233-motor': 'JRE-Mp233 JRE-Mpp233',
        'emu-e233-trailer': 'JRE-T233',
        'emu-e233-trailing': 'JRE-T233cb',
        'monorail': 'XTest XMail',
        'train-express': 'ICE_TD-front Concept1Front H-Trans-Tigress-II-Front 2Ellok',
        'train-express-rear': 'ICE_TD-back Concept1Rear H-Trans-Tigress-II-Back',
        'train-express-car': 'ICE_TD-car Concept1Mail Concept1Pass H-Trans-Tiger-Car H-Trans-Tiger-Mail-Car',
        'train-speed': 'X2000front Concept2Front H-Trans-Pantheress',
        'train-speed-rear': 'X2000back Concept2Rear H-Trans-Pantheress-Back',
        'train-speed-car': 'X2000car Concept2Mail Concept2Pass',
        'wagon-box': 'Boxcar Buchwagen Moebelwagen Papierwagen',
        'wagon-container': 'Mailcontainerwagon MoebelContainer PlastikContainer OelContainer Cargosprinter-Mittel',
        'cargo-leading': 'Cargosprinter-Front',
        'cargo-trailing': 'Cargosprinter-Steuer',
        'wagon-tank': 'NeuOelwagen Oelwagen OldOil',
        'wagon-silo': 'Staubkesselwagen Ucy',
        'wagon-carrier': 'Autotransportwagen Laaekks553_a Laaekks553_b',
        'wagon-open': 'Hochbordwagen Klappdeckelwagen old_open_car wastewagon',
        'wagon-hopper': 'Erzwagen Kohlewagen',
        'wagon-stake': 'Holzwagen Bretterwagen Stahlwagen',
        'wagon-flat': 'Flachwagen CarFlat',
        'wagon-tender': 'EinheitsTender JR_9600_tender 221A_tender A3-5_tender BR38-Tender kkStB_tender',
    }
    for model, names in groups.items():
        mappings.extend((desc,model) for desc in names.split())
    mappings.extend((desc,'wagon-tender') for desc in ('Borsig Tender','Crampton 80 Tender','General Tender'))
    mappings.extend((desc,'loco-steam') for desc in ('Crampton No80','The General'))
    return mappings
