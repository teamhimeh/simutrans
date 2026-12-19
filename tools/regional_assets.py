"""Original, metre-based Chuo E233 and Tokai 313 meshes (CC0).

The profiles and window spacing are estimated from the photographs listed in
docs/REGIONAL_TRAINS.md. Coordinates run from the railhead up, with +Z forward.
"""
import math

# 12/16 of a tile between coupling faces. The rail centres are at +/- .020.
SCALE = .75 / 20
DARK = '192126'
RUBBER = '25292A'
STEEL = 'C2C6C6'
GLASS = '365461'
IVORY = 'F2F0E9'
ORANGE = 'F56212'
TANGERINE = 'F17B1A'


def unit(v):
    length = math.sqrt(sum(a*a for a in v))
    return tuple(a / length for a in v)


def difference(a, b):
    return tuple(i-j for i, j in zip(a, b))


def cross(a, b):
    return (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])


def loft(m, rows, surface, sign=1):
    """Join curved sections. Average unit tangents, independent of panel spacing."""
    normals = []
    for j, row in enumerate(rows):
        line = []
        for i, point in enumerate(row):
            def tangent(before, after):
                if before is None:
                    return difference(after, point)
                if after is None:
                    return difference(point, before)
                a, b = unit(difference(point, before)), unit(difference(after, point))
                return tuple(x+y for x, y in zip(a, b))
            u = tangent(row[i-1] if i else None, row[i+1] if i+1 < len(row) else None)
            v = tangent(rows[j-1][i] if j else None, rows[j+1][i] if j+1 < len(rows) else None)
            line.append(unit(cross(u, v) if sign == 1 else cross(v, u)))
        normals.append(line)
    for j in range(len(rows)-1):
        for i in range(len(rows[j])-1):
            ids = [(j,i), (j,i+1), (j+1,i+1), (j+1,i)]
            if sign < 0:
                ids.reverse()
            m.poly([rows[y][x] for y, x in ids], *surface(i, j),
                   [normals[y][x] for y, x in ids])


def panel(m, origin, w, h, radius, color, mat='paint', side=0, steps=3):
    """Flush radiused panel. Origin is on the surface, facing +Z or +/-X."""
    x, y, z = origin
    points = []
    for i, (a, b) in enumerate(((1,1), (-1,1), (-1,-1), (1,-1))):
        for k in range(steps+1 if radius else 1):
            t = (i + k/steps)*math.pi/2
            u = a*(w/2-radius) + radius*math.cos(t)
            v = b*(h/2-radius) + radius*math.sin(t)
            points.append((x,y+v,z-side*u) if side else (x+u,y+v,z))
    m.poly(points, color, mat)


def body(m, east, cab):
    # Each station is height, half width and longitudinal position of the nose.
    # Vertical subdivisions also define the colour breaks. No flat decal plates
    # over the windscreen: rubber, glass, livery and pillars share the loft.
    width = 1.475 if east else 1.489
    belt = (1.40,1.81) if east else (1.56,1.78)
    sill, lintel = (2.34,3.20) if east else (2.04,3.03)
    orange = ORANGE if east else TANGERINE
    profile = [
        (.935, width-.128, 9.55), (1.10, width-.095, 9.64),
        (1.19, width-.075, 9.69), (belt[0], width-.040, 9.735),
        (belt[1], width, 9.755), (sill-.055, width, 9.75),
        (sill, width, 9.744), (lintel, width, 9.635 if east else 9.68),
        (lintel+.045, width, 9.63 if east else 9.675),
        (3.29, width, 9.63 if east else 9.66), (3.365, width-.004, 9.62),
        (3.455, width-.031, 9.604), (3.535, width-.100, 9.57),
        (3.60, width-.227, 9.495), (3.65, width-.450, 9.36),
        (3.685, width-.78, 9.20), (3.708, width-1.105, 9.05),
    ]
    rear, join = -9.74, 8.42
    def colors(i, j):
        y = profile[j][0]
        stripe = belt[0] <= y < belt[1]
        if i == 10 or not cab:
            if stripe or (lintel+.045 if east else 3.29) <= y < 3.365:
                return orange, 'paint'
            if y >= 3.365:
                return '888D8E', 'metal'
            if y < belt[0]:
                return '9E9F9C', 'metal'
            return STEEL, 'metal'
        if stripe:
            return (IVORY if east and i < 6 else orange), 'paint'
        if i < 6 and sill-.055 <= y < lintel+.045:
            if sill <= y < lintel and i < 5:
                return GLASS, 'glass'
            return '121C23', 'paint'
        if east:
            if i < 6 and belt[1] <= y < 3.65:
                return '101417', 'paint'
            if y < belt[0]:
                return '94958D', 'metal'
        return IVORY, 'paint'

    for s in (-1, 1):
        rows = []
        for y, w, z in profile:
            if not cab:
                rows.append([(s*w,y,9.74), (s*w,y,rear)])
                continue
            # Forward corners roll around the cab. The E233 pillars lean
            # outwards above the waist. On the 313, glass wraps to the sides.
            r = min(.395, w*.38)
            a = w-r
            angle = min(.605, .065+.285*max(0, y-1.81)) if east else 1.26
            p = [(s*x,y,z-.047*x*x) for x in (0, a*.5, a)]
            angles = [angle*.32, angle*.64, angle-.05, angle]
            angles += [angle+(math.pi/2-angle)*k/3 for k in range(1,4)]
            for t in angles:
                x = a+r*math.sin(t)
                p.append((s*x, y, z-.047*x*x-.42*(1-math.cos(t))))
            p += [(s*w, y, join), (s*w, y, rear)]
            rows.append(p)
        loft(m, rows, colors, s)
        # End walls on the gangway side only. Split the roof crown along its
        # length to close the curved nose and both sides without warped quads.
        for end in ([-1] if cab else [-1, 1]):
            outline = [(0,profile[0][0],end*9.74)] + [(s*w,y,end*9.74) for y,w,z in profile]
            outline += [(0,profile[-1][0],end*9.74)]
            m.poly(outline if end*s == 1 else outline[::-1], 'AEB1AF','metal')
        crown = rows[-1]
        for p, q in zip(crown, crown[1:]):
            pts = [(0,p[1],p[2]), p, q, (0,q[1],q[2])]
            if p[0] == 0:
                pts.pop(0)
            m.poly(pts if s > 0 else pts[::-1],
                   IVORY if cab and p[2] > join else '888D8E', 'paint' if cab and p[2] > join else 'metal')
        floor = rows[0]
        pts = [(0, floor[0][1], rear)] + floor
        m.poly(pts if s < 0 else pts[::-1], '414340', 'metal')
    return width, belt


def side_fittings(m, east, cab, width, belt, sliding=True):
    orange = ORANGE if east else TANGERINE
    doors = [-7.07,-2.35,2.37,7.09] if east else [-6.60,0,6.60]
    if cab:
        doors = [z-.31 for z in doors]
    intervals = [(-9.51,doors[0]-.86)]
    intervals += [(a+.93,b-.93) for a,b in zip(doors,doors[1:])]
    intervals += [(doors[-1]+.87,7.96 if cab else 9.51)]
    for s in (-1,1):
        def plate(z,y,w,h,r,depth,color,mat='paint'):
            at = (s*(width+depth),y,z)
            if sliding and not m.detail and r:
                # The rounded window corners are sub-pixel at the LOD switch.
                m.detail = -1
                panel(m,at,w,h,0,color,mat,s)
                m.detail = True
                panel(m,at,w,h,r,color,mat,s)
                m.detail = False
            else:
                panel(m,at,w,h,r,color,mat,s)
        for z in doors:
            # Recessed runners and double-leaf doors follow the lower bodyside.
            h = 3.145 if east else 3.072
            if sliding:
                # Place the lining between the stationary runner and skin,
                # following the tuck under the waist stripe.
                profile = ((1.135, width-.078), (belt[0], width-.030),
                           (belt[1], width+.010), (h, width+.010))
                m.passenger_door(s, z, 1.29, 1.135, h, profile)
            for gap, depth, color in ((.695,.006,'474B4B'), (.645,.014,'B0B4B4')):
                rows = [[(s*(width-dx+depth), y, z-s*u) for u in (-gap,gap)]
                        for y,dx in ((1.12,.091), (belt[0],.040), (belt[1],0), (h,0))]
                loft(m, rows, lambda i,j: (orange,'paint') if east and j == 1 else (color,'metal'))
            for dz in (-.32,.32):
                plate(z+dz,2.50,.457,.95,.070,.026,DARK,'plain')
                m.detail = True
                plate(z+dz,2.50,.401,.895,.047,.033,GLASS,'cabin-window')
                plate(z+dz,2.25,.155,.055,0,.039,'CBCEBD')
                m.detail = False
            m.detail = True
            for y, shift in ((3.155,.020),(1.112,-.079)):
                m.box(s*(width+shift),y,z,.035,.032,1.365,'D8D9D6','metal')
            for y1,y2,d1,d2 in ((1.135,belt[0],-.087,-.040),(belt[0],belt[1],-.040,0),(belt[1],3.125,0,0)):
                if sliding:
                    # Flush seals split with the leaves. A round rod would
                    # protrude through the lining when the door is open.
                    a, b = s*(width+d1+.027), s*(width+d2+.027)
                    m.poly([(a,y1,z-.012), (b,y2,z-.012),
                            (b,y2,z+.012), (a,y1,z+.012)][::s], RUBBER)
                else:
                    m.rod((s*(width+d1+.018),y1,z),(s*(width+d2+.018),y2,z),.012,RUBBER,'plain',5)
            plate(z-.757,1.994,.072,.132,.022,.013,'6D7474','metal')
            plate(z-.757,2.012,.048,.048,.019,.020,'F7CA56')
            m.detail = False
        for a,b in intervals:
            if b-a < .25:
                continue
            z = (a+b)/2
            w = min(2.80,b-a) if east else b-a
            h = 1.045 if east else .987
            plate(z,2.49,w,h,.123 if east else .054,.009,DARK,'plain')
            m.detail = True
            plate(z,2.49,w-.048,h-.046,.097 if east else .035,.016,'839295','metal')
            plate(z,2.49,w-.095,h-.093,.082 if east else .025,.022,GLASS,'cabin-window')
            count = 1 if w < 1.9 else 2 if east else 3
            for j in range(1,count):
                plate(a+(b-a)*j/count,2.49,.042,h-.040,0,.025,'272F32','plain')
                plate(a+(b-a)*j/count,2.49,.014,h-.036,0,.031,'AEB4B3','metal')
            plate(z,2.49-h/2+.022,w-.16,.022,0,.027,'D3D6D0','metal')
            m.detail = False
        if cab:
            z = 8.38
            plate(z,2.138,.705,2.036,.031,.011,'4B5251','metal')
            plate(z,2.138,.645,1.972,.022,.020,STEEL,'metal')
            plate(z,sum(belt)*.5,.645,belt[1]-belt[0],0,.031,orange)
            plate(z,2.624,.475,.859,.048,.031,DARK,'plain')
            plate(z,2.624,.405,.785,.035,.038,GLASS,'glass')
            plate(9.003,2.657,.464,.814,.09,.007,DARK,'plain')
            m.detail = True
            plate(9.003,2.657,.386,.731,.065,.014,GLASS,'glass')
            for dz in (-.425,.427):
                m.rod((s*(width+.032),1.346,z+dz),(s*(width+.032),2.140,z+dz),.015,'B7BBBA')
                for y in (1.346,2.140):
                    m.rod((s*(width-.05),y,z+dz),(s*(width+.032),y,z+dz),.015,'B7BBBA')
            m.box(s*(width+.021),1.035,z,.15,.047,.532,'888C8D','metal')
            plate(z+.19,1.961,.168,.035,0,.042,'6C777B','metal')
            m.detail = False
        m.detail = True
        # Continuous rain gutter, threshold, lower body ribs and side indicators.
        for y, offset in ((3.39,-.009),(1.01,-.111)):
            m.box(s*(width+offset),y,-.19,.033,.037,19.07,'C5C6C2','metal')
        if not east:
            for a,b in [(-9.72,doors[0]-.70)]+[(u+.7,v-.7) for u,v in zip(doors,doors[1:])]+[(doors[-1]+.70,8.01 if cab else 9.72)]:
                for y in (1.22,1.44):
                    m.box(s*(width-.067+(y-1.22)*.12),y,(a+b)*.5,.034,.040,b-a,'989B9A','metal')
        z = (doors[0]+doors[1])*.5
        plate(z,3.282,.875,.150,.031,.022,'192025','plain')
        for j in range(6):
            plate(z-.317+j*.127,3.282,.075,.073,0,.026,'FDD7A7' if j<4 else 'D84621','emissive')
        for z in doors:
            plate(z+.761,3.273,.078,.189,.016,.018,'8B8F8C','metal')
            plate(z+.761,3.273,.038,.119,0,.027,'B54E2B')
        m.detail = False


# Original LED stencil. Show a static line name rather than a station name.
GLYPHS = {
    '0': (14,17,19,21,25,17,14),
    '2': (14,17,1,2,4,8,31),
    '3': (30,1,1,14,1,1,30),
    '1': (4,12,4,4,4,4,14),
    'H': (17,17,17,31,17,17,17),
    '快': (0x24,0x2E,0x6A,0xBF,0x24,0x2A,0x31),
    '速': (0x44,0x3F,0x1F,0x55,0x5F,0x6A,0xBF),
    '普': (0x22,0x7F,0x36,0x7F,0x3E,0x22,0x3E),
    '通': (0x5F,0x0C,0x1F,0x55,0x5F,0x55,0xBF),
    '中': (0x08,0x7F,0x49,0x49,0x7F,0x08,0x08),
    '央': (0x08,0x3E,0x2A,0x7F,0x14,0x22,0x41),
    '線': (0x44,0x9F,0x51,0x9F,0xED,0x56,0xAD),
    '東': (0x08,0x7F,0x3E,0x2A,0x3E,0x1C,0x6B),
    '海': (0x50,0x3F,0x9E,0x16,0x3F,0x52,0xBE),
    '道': (0x52,0x1F,0x0E,0x4A,0x4E,0x40,0xBF)
}


def indicator(m, x, y, z, text, color, pitch=.019):
    widths = [8 if ord(c)>127 else 5 for c in text]
    x -= (sum(widths)+len(widths)-2)*pitch/2
    for c, width in zip(text,widths):
        for j, bits in enumerate(GLYPHS[c]):
            for i in range(width):
                if bits & (1<<(width-1-i)):
                    panel(m,(x+i*pitch,y+(3-j)*pitch,z),pitch*.86,pitch*.86,0,color,'emissive')
        x += (width+1)*pitch


def coupler(m, end, cab):
    m.box(0,.772,end*9.64,.268,.238,.565,'303333','metal')
    m.box(0,.772,end*9.931,.348,.341,.138,'464848','metal')
    if not cab:
        # Convolutions of the gangway rubber extend to the coupling plane.
        m.box(0,2.098,end*9.853,1.17,2.31,.222,RUBBER)
        m.box(0,2.098,end*9.971,.87,2.04,.045,'8C9391','metal')
        m.box(0,2.521,end*9.995,.68,.83,.007,GLASS,'glass')
        m.detail = True
        for z in (9.79,9.874,9.955):
            m.box(0,2.098,end*z,1.224,2.37,.040,'414444')
    else:
        m.detail = True
        m.box(0,.77,9.968,.28,.25,.078,'242727','plain')
        for y in (.635,.913):
            m.rod((0,y,9.977),(0,y,10.018),.047,'A08959','metal',10)
            m.rod((0,y,10.018),(0,y,10.023),.027,'181F21','plain',10)
        m.box(-.054,.77,10.014,.114,.142,.107,'575957','metal')
        m.box(0,.497,9.834,.347,.16,.29,'4C5352','metal')
        for y in (.424,.572):
            m.box(0,y,9.90,.356,.031,.199,'7B8181','metal')
    m.detail = False


def skirt(m, east):
    # The recess is open in front of the coupler, with a low, blackened lip.
    m.box(0,.566,9.263,1.92,.723,.47,'232729')
    m.box(0,.227,9.590,1.528,.163,.39,'262928' if east else '686F72','metal')
    for s in (-1,1):
        sections = [(.112,.36,1.08,9.71),(.16,.365,1.18,9.79),
                    (.242,.394,1.265,9.816),(.575,.724,1.288,9.795)]
        if not east:
            sections = [(.103,.51,1.015,9.53),(.14,.565,1.127,9.608),
                        (.246,.586,1.223,9.661),(.388,.586,1.293,9.665),
                        (.876,.586,1.338,9.666)]
        rows = [[(s*l,y,z), (s*(w-.175),y,z-.039), (s*(w-.044),y,z-.087),
                 (s*w,y,z-.17), (s*(w+.018),y,8.85)] for y,l,w,z in sections]
        loft(m, rows, lambda i,j: ('B0B3AE' if east else '747B7F','paint'), s)
        for i in (0,-1):
            inner = [(p[i][0],p[i][1],8.83) for p in rows]
            loft(m, list(map(list,zip(inner,[p[i] for p in rows]))),
                 lambda i,j: ('565F61','metal'), s if i==0 else -s)
        top = rows[-1]
        m.poly([(top[0][0],top[0][1],8.85)]+top if s>0 else
               top[::-1]+[(top[0][0],top[0][1],8.85)], '797F7C','metal')
        m.detail = True
        if east:
            if s > 0:
                for y in (.403,.485):
                    panel(m,(.936,y,9.79),.204,.032,.013,'171F23','plain')
            m.box(.937*s, .779,9.38,.126,.456,.156,'444748','metal')
        else:
            m.box(.91*s,.911,9.44,.57,.046,.286,'23282A')
        m.detail = False


def front(m, east, leading, dynamic_lamps=False):
    skirt(m, east)
    if east:
        # The white centre of the band continues into two swept-back pillars.
        # The lights sit beside the indicator under an arched brow.
        m.box(0,3.387,9.598,1.48,.287,.069,'141A1C')
        for s in (-1,1):
            x, z = s*.923, 9.592
            m.rod((x,3.406,z-.037),(x,3.406,z+.018),.097,'353C3F','metal',12)
            m.rod((x,3.406,z+.018),(x,3.406,z+.035),.068,
                  'FFFBE6' if leading else '3E4447','rail-head' if dynamic_lamps else 'emissive' if leading else 'glass',12)
            if not leading or dynamic_lamps:
                panel(m,(s*.68,3.403,9.638),.102,.135,.015,'FF1D0C','rail-tail' if dynamic_lamps else 'emissive')
        m.detail = True
        panel(m,(-.040,3.401,9.638),.342,.18,0,'D04419','emissive')
        indicator(m,-.431,3.401,9.645,'233H','FFE7D4',.016)
        indicator(m,-.040,3.401,9.646,'快速','FFFDEF',.018)
        indicator(m,.37,3.401,9.646,'中央線','FFDFB5',.017)
        for i in range(-5,5):
            def brow(k):
                return (.228*k,3.623-.0044*k*k,9.565-.00048*k*k)
            m.rod(brow(i),brow(i+1),.012,'B0B4AF','metal',5)
        for x in (-.03,.64):
            m.rod((x,2.111,9.785),(x-.496,2.288,9.777),.013,'42484C','metal',6)
            m.rod((x-.77,2.29,9.784),(x-.227,2.29,9.784),.011,'373B3F','metal',6)
            m.rod((x,2.111,9.748),(x,2.111,9.807),.034,'222729','metal',8)
        m.rod((.751,2.118,9.754),(1.05,2.798,9.673),.016,'202529','plain',6)
        m.rod((.96,2.476,9.724),(1.156,3.074,9.619),.012,'202529','plain',6)
        m.box(0,2.091,9.726,2.034,.037,.046,'313332','metal')
        m.box(0,1.17,9.676,2.026,.031,.054,'BFC3C4','metal')
    else:
        # Centre passage, two high beams, two lower head/tail-light pairs.
        panel(m,(0,3.33,9.692),.602,.170,.042,'484B4A','metal')
        for s in (-1,1):
            for x,y,z,h,w in ((.122*s,3.33,9.706,.121,.201),
                              (.847*s,1.67,9.748,.156,.191)):
                if y < 2:
                    panel(m,(s*.951,y,9.734),.486,.193,.041,'2D3235','metal')
                    panel(m,(s*1.055,y,z),w,h,.025,'4F5150' if leading else 'FF2514',
                          'rail-tail' if dynamic_lamps else 'glass' if leading else 'emissive')
                panel(m,(x,y,z),w,h,.03,'FFF4C8' if leading else '606B69',
                      'rail-head' if dynamic_lamps else 'emissive' if leading else 'glass')
            panel(m,(s*.910,3.266,9.663),.586,.211,.039,DARK,'plain')
            m.detail = True
            indicator(m,s*.910,3.266,9.672,'普通' if s<0 else '東海道','FFF2CC',.020)
            for dx in (-.015,.015):
                m.rod((s*(.786+dx),1.951,9.745),(s*(.668+dx),2.48,9.725),.011,'171C1F','plain',6)
            m.rod((s*.726,2.236,9.738),(s*.572,2.852,9.693),.012,'1D2224','plain',6)
            m.rod((s*.786,1.951,9.701),(s*.786,1.951,9.77),.032,'313737','metal')
            # Rounded forward fairings with a recessed step beside the gangway.
            rows = []
            for y,z,dx in ((.94,9.632,.035),(1.11,9.712,.012),(1.252,9.766,0),
                           (1.285,9.771,.006),(1.308,9.744,.026),(1.319,9.667,.041)):
                rows.append([(s*x,y,z-d) for x,d in
                             ((.562+dx,.119),(.577+dx,.029),(.613+dx,0),
                              (1.065,.042),(1.196-dx,.096),(1.295-dx,.242),
                              (1.328-dx,.422),(1.326-dx,.701))])
            loft(m, rows, lambda i,j: (IVORY,'paint'), s)
            m.box(s*.887,1.312,9.674,.427,.013,.048,'747F7C','metal')
            m.detail = False
        m.box(0,2.154,9.716,.883,1.967,.168,'585A59','metal')
        for z,w,h,r,c,mat in [(9.813,1.002,2.103,.143,RUBBER,'plain'),
                             (9.842,.950,2.071,.127,'C0C3BF','metal'),
                             (9.852,.872,1.996,.099,'4B4D4C','plain'),
                             (9.863,.732,1.91,.074,IVORY,'paint')]:
            panel(m,(0,2.144,z),w,h,r,c,mat)
        panel(m,(0,1.67,9.871),.733,.22,0,TANGERINE)
        panel(m,(0,2.527,9.871),.732,1.042,.062,'161B1E','plain')
        panel(m,(0,2.539,9.882),.605,.921,.041,GLASS,'glass')
        m.detail = True
        panel(m,(0,1.283,9.875),.606,.226,.079,'9DA09C','metal')
        for s in (-1,1):
            m.rod((s*.422,1.231,9.88),(s*.422,3.045,9.88),.022,'CACECF','metal',8)
            for y in (1.31,2.119,2.908):
                m.box(s*.356,y,9.898,.161,.018,.022,'B4B8B8','metal')
            for y in (1.809,2.411):
                m.box(s*.426,y,9.895,.045,.146,.024,'777972','metal')
        m.box(-.25,1.916,9.891,.118,.022,.043,'747D7F','metal')
    m.detail = False


def running_gear(m, powered, front=9.4875):
    m.box(0,.895,(front-9.4875)*.5,2.55,.16,front+9.4875,'3D4344','metal')
    for z in (-6.9,6.9):
        m.box(0,.56,z,1.852,.32,2.425,'303433','metal')
        m.detail = True
        for dz in (-1.05,1.05):
            m.rod((-1.08,.43,z+dz),(1.08,.43,z+dz),.123,'45494A','metal')
            for s in (-1,1):
                # Tyre, flange, wheel web and the visible axlebox sit on
                # separate planes. Centre of the rolling tread is over the rail.
                for x,r,t,c in ((.468,.453,.025,'343638'),(.546,.43,.13,'7B7D7B'),
                                (.621,.365,.027,'343635'),(.666,.246,.058,'4C5150'),
                                (1.109,.134,.126,'53534E'),(1.19,.087,.042,'777970')):
                    m.rod((s*(x-t/2),.43,z+dz),(s*(x+t/2),.43,z+dz),r,c,
                          'metal',(14 if m.doors else 16) if r>.28 else 8)
                m.box(s*1.028,.505,z+dz,.219,.260,.426,'434946','metal')
                m.rod((s*1.113,.61,z+dz*.84),(s*1.104,.796,z+dz*.49),.041,'727572')
        for s in (-1,1):
            m.box(s*.993,.609,z,.196,.170,2.706,'555C59','metal')
            m.box(s*1.014,.656,z,.209,.063,2.406,'747572','metal')
            for y, r in ((.69,.241),(.75,.255),(.818,.247)):
                m.rod((s*.977,y-.028,z),(s*.977,y+.028,z),r,'303332','plain',10)
        m.detail = False

    # Compressor, battery enclosure, control cabinets and paired reservoirs.
    for z, length, h, color in [(-4.44,1.74,.53,'676865'),(-2.975,.945,.43,'5E625D'),
                               (-.95,2.70,.59,'7B807B'),(1.47,1.76,.52,'686960'),
                               (4.633,1.03,.425,'63655F')]:
        m.box(0,.852-h/2,z,2.17,h,length,color,'metal')
        m.detail = True
        for s in (-1,1):
            for dz in (-.45,.45):
                m.box(s*1.095,.853-h/2,z+length*dz,.045,h-.024,.028,'424747','metal')
            if powered and length > 1.2:
                for i in range(9):
                    m.box(s*1.104,.773-i*.041,z,.051,.026,length*.71,'444947','metal')
            else:
                m.box(s*1.10,.843-h/2,z,.032,h-.105,length*.772,'797E79','metal')
                m.box(s*1.13,.596,z+.191,.041,.108,.027,'414642','metal')
        m.detail = False
    m.detail = True
    for s in (-1,1):
        for y in (.434,.696):
            m.rod((s*.824,y,2.58),(s*.824,y,3.94),.123,'5B5D59','metal',10)
            for z in (2.706,3.82):
                m.rod((s*.824,y,z),(s*.824,y,z+.035),.131,'393D3C')
        m.rod((s*1.176,.80,-5.34),(s*1.176,.80,5.34),.033,'413F3B')
    m.detail = False


def roof(m, east, powered, cab, front=9.3895):
    for z in ([0] if east else [-3.45,3.45]):
        length = 4.67 if east else 3.58
        m.box(0,3.754,z,1.902,.213,length+.177,'757975','metal')
        m.box(0,3.890,z,1.956,.23,length,'B7BAB9','metal')
        m.detail = True
        for s in (-1,1):
            m.box(s*.933,3.984,z,.123,.069,length-.086,'C9CCC9','metal')
            for j in range(3):
                m.box(s*.975,3.83+j*.049,z,.028,.03,length*.725,'54595A','metal')
            fan = z+s*length*.227
            m.rod((0,4.003,fan),(0,4.029,fan),.654,'6C6D68','metal',22)
            m.rod((0,4.029,fan),(0,4.034,fan),.587,'363B3B','metal',22)
            m.rod((0,4.034,fan),(0,4.048,fan),.168,'707775','metal',12)
            for j in range(-6,7):
                m.box(j*.084,4.053,fan,.027,.018,2*math.sqrt(.378-(j*.084)**2),'999C9B','metal')
        m.detail = False
    m.detail = True
    if cab:
        for x in (-.656,.656):
            m.rod((x,3.651,8.115),(x,3.781,8.115),.085,'A9AEAB')
        m.box(0,3.762,7.23,.251,.169,.306,'898D88','metal')
        m.rod((0,3.83,7.23),(0,4.057,7.23),.057,'C8CBC6','paint')
    for x in (-1.192,1.192):
        m.box(x,3.595,(front-9.5435)*.5,.066,.087,front+9.5435,'B6BCBB','metal')
    m.detail = False
    if not powered:
        return
    # Cantilever arm and articulated linkage. The contact strip just touches
    # the overhead wire (.222 above ground minus .042 of track construction).
    z, top = -6.66, .180/SCALE
    m.box(0,3.731,z,1.789,.128,1.504,'676E70','metal')
    for s in (-1,1):
        m.rod((s*.509,3.767,z),(s*.509,4.008,z),.089,'A69676','plain',8)
        m.rod((s*.166,4.383,z+.798),(s*.063,top-.089,z-.062),.024,'484E4C','metal',6)
        m.rod((s*.682,top-.038,z),(s*.942,top-.244,z),.022,'444B4B','metal',6)
    m.rod((-.593,4.02,z),(.593,4.02,z),.049,'505756')
    m.rod((0,4.02,z),(0,4.383,z+.798),.048,'42484A')
    m.rod((-.194,4.383,z+.798),(.194,4.383,z+.798),.048,'535453')
    m.box(0,top-.056,z,1.461,.062,.104,'5B5A50','metal')
    m.box(0,top-.016,z,1.332,.032,.078,'292D2D','plain')
    m.detail = True
    for s in (-1,1):
        m.rod((s*.35,3.963,z-.175),(s*.108,4.341,z+.728),.018,'474D4D','metal',6)
        m.rod((s*.805,3.721,z),(s*.805,3.721,z-2.7),.037,'707671')
        for y in (3.812,3.893,3.961):
            m.rod((s*.509,y,z),(s*.509,y+.033,z),.125,'C4C5B2','paint',8)
    m.detail = False


def generate(Model, dynamic_lamps=False, sliding=False):
    mappings = []
    for series, roles in [('E233', ['Leading', 'Motor', 'Trailer', 'Trailing']),
                          ('313', ['Leading', 'Motor', 'Trailing'])]:
        for role in roles:
            m = Model()
            east = series == 'E233'
            cab = role in ('Leading','Trailing')
            powered = role == 'Motor' or (not east and role == 'Leading')
            width, belt = body(m, east, cab)
            side_fittings(m, east, cab, width, belt, sliding=sliding)
            coupler(m, -1, False)
            coupler(m, 1, cab)
            if cab:
                front(m, east, role == 'Leading', dynamic_lamps)
            running_gear(m, powered)
            roof(m, east, powered, cab)
            sign = -1 if role == 'Trailing' else 1
            m.transform_doors(m, SCALE, sign)
            m.faces = [([(x*SCALE*sign,y*SCALE,z*SCALE*sign) for x,y,z in pts],
                        col,mat,[(x*sign,y,z*sign) for x,y,z in normals],detail)
                       for pts,col,mat,normals,detail in m.faces]
            name = 'emu-'+series.lower()+'-'+role.lower()
            m.save(name)
            mappings.append(('S3D_'+series+'_'+role,name))
    return mappings
