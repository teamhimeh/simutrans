"""Original CC0 transport models. +Z forward, 1 unit per tile.

Aircraft and ships keep their authored dimensions in both the catalogue and
the world. See docs/MARINE_AIR_MODELS.md for the photo references.
"""
import math

from rail_assets import panel, shell


WHITE = 'EAEAE4'
SILVER = 'B9C3C6'
NAVY = '243C54'
TEAL = '137A82'
RED = 'BD3933'
BLACK = '292F34'
GLASS = '284656'
ROOF = '717978'
STEEL = 'A5ADAE'
SIDES = (-1,1)


def spindle(m, rings, color, material='paint', x=0, segments=24):
    """Join elliptical cross-sections. Average longitudinal derivatives for
    a continuous highlight from the cabin to the radome and tail cone."""
    n = min(10,segments) if m.far else segments
    pts, normals = [], []
    for i,(z,y,w,h) in enumerate(rings):
        za,ya,wa,ha = rings[max(0,i-1)]
        zb,yb,wb,hb = rings[min(len(rings)-1,i+1)]
        tangent = zb-za
        section, ns = [], []
        for j in range(n):
            c,s = math.cos(j*math.tau/n),math.sin(j*math.tau/n)
            section.append((x+w*c,y+h*s,z))
            a,b = c/w,s/h
            ns.append((a,b,-(a*c*(wb-wa)+b*(yb-ya+s*(hb-ha)))/tangent))
        pts.append(section)
        normals.append(ns)
    for a,b,na,nb in zip(pts,pts[1:],normals,normals[1:]):
        for j in range(n):
            m.poly([a[j-1],a[j],b[j],b[j-1]],color,material,
                   [na[j-1],na[j],nb[j],nb[j-1]])
    m.poly(pts[0][::-1],color,material)
    m.poly(pts[-1],color,material)


def wing(m, side, sections, color):
    """Tapered airfoil with thickness and a distinct trailing edge."""
    count = 6 if m.far else 14
    rings = []
    for x,y,z,chord in sections:
        ring = []
        for i in range(count):
            a = math.tau*i/count
            t = .5+.5*math.cos(a)
            lift = chord*(.065*math.sin(a)*(.36+.86*t)+.069*t*(1-t))
            ring.append((side*x,y+lift,z+chord*t))
        rings.append(ring)
    for a,b in zip(rings,rings[1:]):
        normals = []
        for i,p in enumerate(a):
            before, after = a[i-1], a[(i+1)%count]
            dy = after[1]-before[1]
            dz = after[2]-before[2]
            tangent = [(q-u)/(b[i][0]-p[0]) for q,u in zip(b[i],p)]
            n=(tangent[1]*dz-tangent[2]*dy,-dz,dy)
            length = math.hypot(*n)
            normals.append(tuple(v/length for v in n))
        for j in range(count):
            p = [a[j-1],a[j],b[j],b[j-1]]
            ns = [normals[j-1],normals[j],normals[j],normals[j-1]]
            m.poly(p[::-side],color,'paint',ns[::-side])
    m.poly(rings[-1] if side<0 else rings[-1][::-1],color,'paint')


def fin(m, y, z, h, chord, color):
    """Vertical stabilizer with a rounded leading edge."""
    shell(m,[(y,.0085,chord*.50,.006,color),
             (y+h*.66,.0055,chord*.255,.004,color),
             (y+h,.0038,chord*.196,.003,color)],z=z,rear=chord*.54)
    if not m.far:
        for s in SIDES:
            panel(m,s,.0066,z-chord*.181,y+h*.708,chord*.438,.013,WHITE)


def windshield(m, s, rings, y, h, w):
    """Find the nose surface at the corners of each windshield pane.
    Searching the same elliptical sections works with the two-storey jets,
    the short piston-engine nose and the very long supersonic radome."""
    def project(u,v):
        x = u*w
        height = y+v*h
        a,b = 0,len(rings)-1
        for _ in range(16):
            middle = (a+b)/2
            i = int(middle)
            f = middle-i
            z,c,r,t = [j+(k-j)*f for j,k in zip(rings[i],rings[i+1])]
            if (x/r)**2+((height-c)/t)**2 <= 1:
                a=middle
            else:
                b=middle
        return (s*x*1.034,height+.0015,z+.003)
    for left,right in [(.018,.435),(.461,.76),(.792,.919)]:
        for j in range(3):
            a,b = left+j*(right-left)/3,left+(j+1)*(right-left)/3
            pts = [project(a,.174),project(b,.174),project(b*.89,.526),project(a*.89,.526)]
            m.poly(pts[::s],GLASS,'glass')


def engine(m, s, x, y, z, r, prop, color):
    x *= s
    spindle(m, [(z-r*2.59,y,r*.44,r*.47),(z-r*1.67,y,r*.88,r*.89),
                (z-r*.64,y,r,r),(z+r*.71,y,r,r),(z+r*.97,y,r*.92,r*.92)],
            color,'paint',x,18)
    front=z+r
    m.rod((x,y,z+.957*r),(x,y,front),r*.877,BLACK,n=8 if m.far else 20)
    if m.far:
        return
    m.rod((x,y,z-2.79*r),(x,y,z-2.548*r),r*.392,BLACK,n=12)
    m.rod((x,y,front),(x,y,front+.411*r),r*.173,SILVER,n=10)
    if prop:
        for i in range(3):
            a = i*math.tau/3+s*.28
            u,v = math.cos(a)*r,math.sin(a)*r
            def blade(t,d=0):
                return (x+u*t-v*d,y+v*t+u*d,front+.25*r)
            m.rod(blade(.12),blade(2.265),r*.069,BLACK,n=6)
            m.rod(blade(2.265),blade(2.462),r*.066,'E9C872','paint',6)
        m.ellipsoid(x,y,front+.421*r,r*.417,r*.417,r*.638,SILVER,'metal',10,5)
    else:
        for i in range(14):
            a=i*math.tau/14
            m.poly([(x,y,front+.017*r),
                    (x+math.cos(a)*r*.834,y+math.sin(a)*r*.834,front+.017*r),
                    (x+math.cos(a+.235)*r*.834,y+math.sin(a+.235)*r*.834,front+.036*r)],
                   '586164','metal')


def airplane(m, kind, flying):
    # Fuselage half length, cross section, half span and airline stripe.
    l,w,h,span,accent = {
        'dc3': (.367,.045,.046,.511,'285479'),
        'turboprop': (.393,.046,.047,.443,TEAL),
        'wide': (.547,.054,.068,.596,'284470'),
        'jumbo': (.531,.051,.055,.481,'30567E'),
        'regional': (.426,.046,.048,.376,'A5353A'),
        'supersonic': (.586,.031,.032,.286,'273C62'),
        'freighter': (.481,.059,.062,.522,'3A6485'),
    }[kind]
    prop = kind in ('dc3','turboprop')
    high = kind in ('turboprop','freighter')
    double = kind in ('wide','jumbo')
    delta = kind=='supersonic'
    y = .088 if not prop else .072
    metal = kind=='dc3'
    skin = SILVER if metal else WHITE
    # Additional crown height near the cockpit gives the jumbo its hump.
    def ring(t,r,dy=0):
        hump = .012 if kind=='jumbo' and .28<=t<=.835 else 0
        return (l*t,y+dy*h+hump,w*r,h*r+hump)
    end = .595 if delta else .72
    rings = [ring(-1,.054,.534),ring(-.939,.248,.473),ring(-.844,.48,.361),
             ring(-.734,.696,.222),ring(-.562,.918,.071),ring(-.438,1),ring(.18,1),
             ring(.325,1),ring(end,1)]
    if delta:
        rings += [ring(.678,.927),ring(.766,.682,-.054),ring(.915,.269,-.287),ring(1,.039,-.47)]
    else:
        rings += [ring(.815,.943,-.043),ring(.864,.855,-.136),ring(.93,.676,-.277),
                  ring(.974,.449,-.289),ring(1,.106,-.313)]
    spindle(m,rings,skin,'metal' if metal else 'paint')
    wy = y+h*(.545 if high else -.517)
    if delta:
        plan = [(.005,wy,-.561*l,1.072*l),(.094,wy,-.544*l,.733*l),
                (.207,wy,-.58*l,.519*l),(span,wy+.005,-.602*l,.312*l)]
    else:
        sweep = 0 if prop else -.391*l
        plan = [(.012,wy,-.3*l,.541*l),(.258*span,wy,-.228*l,.415*l),
                (.921*span,wy+.038,sweep-.074*l,.179*l),(span,wy+.046,sweep-.059*l,.089*l)]
    for s in SIDES:
        wing(m,s,plan,skin if prop else SILVER)
        if not delta:
            ty = y+(.183 if kind=='freighter' else .548*h)
            wing(m,s,[(.002,ty,-.965*l,.288*l),(.396*span,ty+.016,-1.024*l,.073*l)],skin)
        if delta:
            for x in (.079,.127):
                engine(m,s,x,wy-.018,-.238,.019,False,SILVER)
        else:
            places = [.322,.618] if double or kind=='freighter' else [.313]
            for f in places:
                r = (.033 if double else .029) if not prop else .026
                z = (.103 if prop else (.196-.416*(f-.26))*l)
                mount_y = wy+.038*(f-.258)/(.921-.258)
                ey = mount_y-r*1.187 if not prop else .063
                m.box(s*f*span,(ey+mount_y)/2,z-.055,.016,abs(ey-mount_y)+.011,.084,ROOF,'metal')
                engine(m,s,f*span,ey,z,r,prop,accent if double or kind=='regional' else skin)
        panel(m,s,w+.001,0,y,.977*l,.013 if prop else .006,accent)
        # Cabin windows sit close to the curved surface. Suppress sub-pixel
        # apertures at a distance rather than oversizing them for the LOD.
        if not m.far and kind!='freighter':
            count = 8 if prop else (19 if double else 14)
            for i in range(count):
                z=(-.338+i*.909/(count-1))*l
                panel(m,s,w+.002,z,y+.005,.019 if prop else .009,.016 if prop else .011,
                      GLASS,'glass',.004)
                if double and (kind=='wide' or z>.312*l):
                    panel(m,s,w*(.927 if kind=='wide' else .989),z,y+.035,.009,.011,GLASS,'glass',.004)
            for z in (-.398*l,.64*l):
                panel(m,s,w+.002,z,y,.028,.047,'959C9F','metal',.005)
                panel(m,s,w+.003,z,y,.025,.044,skin,'paint',.004)
                panel(m,s,w+.004,z,y+.009,.009,.011,GLASS,'glass',.004)
        windshield(m,s,rings,y+(.009 if kind=='jumbo' else 0),h,w)
        if not m.far:
            tx,ty,tz,chord = plan[-1]
            m.ellipsoid(s*tx,ty,tz+chord*.62,.006,.006,.017,
                        '459B6E' if s<0 else 'E34431','emissive',6,4)
        if not flying:
            # At the gate the tires rest .035 below the aircraft origin.
            gx = span*(.313 if prop else .16)
            gz = .061 if metal else -.057
            if m.far:
                m.box(s*gx,(wy-.035)/2,gz,.016,wy+.035,.023,BLACK,'metal')
                continue
            m.rod((s*gx,wy,gz),(s*gx,-.012,gz),.0042,ROOF,n=7)
            m.rod((s*gx,wy,gz-.031),(s*gx,-.007,gz),.0024,SILVER,n=6)
            m.rod((s*gx-.009,-.014,gz),(s*gx+.009,-.014,gz),.021,BLACK,'plain',14)
            m.rod((s*gx-.01,-.014,gz),(s*gx+.01,-.014,gz),.009,STEEL,'metal',10)
    fin(m,y+.017,-.798*l,.146 if prop else .202,l*.329,accent)
    if not flying:
        z = -.854*l if metal else .661*l
        if m.far:
            m.box(0,(y-.035)/2,z,.01,y+.035,.014,BLACK,'metal')
        else:
            m.rod((0,y+(.025 if metal else 0),z),(0,-.021,z),.0037,ROOF,n=7)
            m.rod((-.006,-.021,z),(.006,-.021,z),.014,BLACK,'plain',12)


def airship(m):
    m.ellipsoid(0,.155,0,.256,.254,1.041,SILVER,'paint',9 if m.far else 24,7 if m.far else 18)
    m.box(0,.025,.093,.068,.063,.223,NAVY,'paint')
    for s in SIDES:
        wing(m,s,[(.005,.155,-.492,.236),(.185,.155,-.502,.096)],NAVY)
        if not m.far:
            for j in range(6):
                panel(m,s,.035,.011+j*.032,.029,.024,.025,GLASS,'glass',.006)
            engine(m,s,.079,.029,.068,.017,True,NAVY)
            m.rod((s*.033,.017,.032),(s*.079,.029,.042),.004,ROOF,n=7)
    fin(m,.178,-.382,.164,.218,NAVY)


def hull(m, x, width, length, top, color, stripe):
    """Open-water draft below -0.035, canal water near zero. Interpolate
    outward normals along the curved stem without softening the chines."""
    profile = [(-.941,.687),(-.912,.853),(-.812,.976),(-.673,1),
               (.286,1),(.518,.928),(.721,.732),(.868,.437),(.981,.025)]
    bands = [(-.091,.48,'713B35'),(-.028,.87,color),(.001,.94,stripe),
             (.012,.961,color),(top,1,WHITE)]
    lengths = [a*length for a,_ in profile]
    widths = [r*width for _,r in profile]
    def point(i,s,j):
        y,k,_ = bands[j]
        return (x+s*k*widths[i],y,lengths[i])
    for s in SIDES:
        for j,(y,k,coat) in enumerate(bands[:-1]):
            dy = bands[j+1][0]-y
            dk = bands[j+1][1]-k
            normals = []
            for i,w in enumerate(widths):
                a,b = max(i-1,0),min(i+1,len(widths)-1)
                normals.append((s,-w*dk/dy,-k*(widths[b]-widths[a])/(lengths[b]-lengths[a])))
            for i in range(1,len(profile)):
                p = [point(i-1,s,j),point(i-1,s,j+1),point(i,s,j+1),point(i,s,j)]
                a,b = normals[i-1],normals[i]
                m.poly(p[::s],coat,'paint',[a,a,b,b][::s])
    for i in range(1,len(profile)):
        m.poly([point(i-1,-1,-1),point(i,-1,-1),point(i,1,-1),point(i-1,1,-1)],'AEA99A','paint')
    for i,s in [(0,-1),(-1,1)]:
        for j,(_,_,coat) in enumerate(bands[:-1]):
            p = [point(i,-1,j),point(i,1,j),point(i,1,j+1),point(i,-1,j+1)]
            m.poly(p[::s],coat,'paint')


def cabin(m, z, y, width, length, height, trim, panes):
    """An enclosed deck with sloped pilothouse, glazed ribbon and mullions."""
    w,l,h = width/2,length/2,height
    r = min(w*.18,l*.21)
    shell(m,[(y,w,l,r,WHITE),(y+h*.17,w,l,r,trim),
             (y+h*.269,w,l,r,WHITE),(y+h*.908,w,l,r,WHITE),
             (y+h,w-.003,l-.003,r,WHITE)],z,smooth=(3,4))
    for s in SIDES:
        for direction,count,span,distance in [(False,panes,l-r,w),(True,5,w-r,l+s*z)]:
            step = 2*span/count
            if m.far:
                panel(m,s,distance+.001,0 if direction else z,y+.623*h,
                      2*span,.437*h,GLASS,'glass',end=direction)
                continue
            for i in range(count):
                u = step*(i-(count-1)/2)+(0 if direction else z)
                panel(m,s,distance+.0006,u,y+.623*h,step*.974,.51*h,
                      ROOF,'paint',.002,direction)
                panel(m,s,distance+.0012,u,y+.623*h,step*.897,.452*h,
                      GLASS,'glass',.002,direction)


def railing(m, x, y, start, end, n):
    if m.far:
        return
    for i in range(n+1):
        z = start + i*(end-start)/n
        m.rod((x,y,z),(x,y+.03,z),.0011,WHITE,'paint',5)
    for h in (.016,.03):
        m.rod((x,y+h,start),(x,y+h,end),.0009,WHITE,'paint',5)


def radar(m, z, y):
    m.rod((0,y,z),(0,y+.093,z),.0035,WHITE,'paint',7)
    m.box(0,y+.068,z,.079,.005,.011,ROOF,'metal')
    if m.far:
        return
    for s in SIDES:
        m.rod((s*.033,y,z),(0,y+.056,z),.002,WHITE,'paint',6)
    m.ellipsoid(0,y+.102,z,.025,.025,.025,WHITE,'paint',10,5)


def ferry(m, kind):
    fast = kind=='cat'
    steamer = kind=='steamer'
    trim = TEAL if fast else (RED if steamer else NAVY)
    if fast:
        for s in SIDES:
            hull(m,.092*s,.044,.473,.049,WHITE,trim)
        shell(m,[(.019,.122,.333,.053,trim),(.048,.134,.354,.063,WHITE),
                 (.057,.134,.354,.063,WHITE)],z=-.048)
        cabin(m,-.049,.057,.253,.636,.068,trim,14)
        cabin(m,-.018,.125,.221,.495,.062,trim,11)
        cabin(m,.126,.187,.152,.14,.044,NAVY,4)
        radar(m,.095,.231)
    else:
        hull(m,0,.127,.461,.05,NAVY,WHITE)
        cabin(m,-.063,.05,.215,.591,.07,trim,13)
        cabin(m,-.036,.12,.195,.463,.057,trim,10)
        cabin(m,.124,.177,.165,.117,.046,trim,3)
        radar(m,.116,.223)
        for i in range(2 if steamer else 1):
            z = -.157+i*.134
            m.rod((0,.174,z),(0,.264,z),.042,'D4A338' if steamer else trim,'paint',14)
            m.rod((0,.233,z),(0,.244,z),.0425,WHITE,'paint',14)
            m.rod((0,.263,z),(0,.283,z),.043,BLACK,n=14)
        for s in SIDES:
            if not m.far:
                for i in range(10):
                    z = -.281+i*.047
                    m.rod((s*.125,.031,z),(s*.129,.031,z),.007,GLASS,'glass',8)
            railing(m,s*.113,.05,-.347,.224,12)
    if m.far:
        return
    for s in SIDES:
        x = .121 if fast else .106
        y = .126 if fast else .122
        railing(m,s*x,y,-.284,.192,10)
        for z in (-.19,-.066):
            m.ellipsoid(s*(x+.013),y+.018,z,.027,.029,.099,'D97932','paint',10,6)
            m.ellipsoid(s*(x+.013),y+.025,z,.024,.022,.091,WHITE,'paint',10,5)
        m.ellipsoid(s*.076,.222,.142,.006,.007,.011,
                    '46AA6B' if s<0 else 'DB483E','emissive',6,4)


def cargo(m, kind):
    container = kind=='container'
    tanker = kind=='tanker'
    length = .578
    hull(m,0,.108,length,.055,'283F4E','9A4D36')
    cabin(m,-.411,.055,.166,.141,.082,TEAL,5)
    cabin(m,-.39,.137,.176,.095,.041,TEAL,3)
    m.box(0,.187,-.449,.069,.069,.045,RED,'paint')
    m.box(0,.223,-.449,.07,.012,.046,BLACK,'metal')
    radar(m,-.364,.178)
    if container:
        colors = ['A04030','285775','E2D9C4','48716C','B86929','913931']
        for i in range(4):
            z = -.252+i*.168
            for j in range(3):
                for k in range(1+(i+j)%3):
                    x = (j-1)*.061
                    y = .086+k*.061
                    color=colors[(i+2*j+3*k)%len(colors)]
                    m.box(x,y,z,.059,.059,.161,color,'paint')
                    if m.far:
                        continue
                    for rib in range(7):
                        m.box(x,y,z+(rib-3)*.021,.061,.056,.004,color,'metal')
    elif tanker:
        for i in range(3):
            z = -.223+i*.216
            m.rod((0,.051,z),(0,.082,z),.058,ROOF,n=14)
            m.rod((0,.082,z),(0,.098,z),.022,RED,'paint',10)
        for s in SIDES:
            for x in (.057,.071):
                m.rod((s*x,.077,-.331),(s*x,.077,.326),.005,STEEL,n=7)
    else:
        for i in range(3):
            z = -.234+i*.213
            m.box(0,.073,z,.184,.04,.179,'8F6952','metal')
            if not m.far:
                for j in range(4):
                    m.box(0,.095,z+(j-1.5)*.042,.181,.007,.007,ROOF,'metal')
            if i<2:
                m.rod((0,.053,z+.103),(0,.191,z+.103),.008,'D79539','paint',7)
                m.rod((0,.171,z+.103),(0,.206,z-.062),.005,'D79539','paint',7)
    for s in SIDES:
        railing(m,s*.103,.055,-.367,.221,12)


def sailboat(m):
    hull(m,0,.093,.453,.047,'503F36','D9C49A')
    m.box(0,.068,-.289,.143,.056,.172,'8B6C48','paint')
    for z,h in [(-.143,.434),(.113,.362)]:
        m.rod((0,.046,z),(0,h,z),.005,'926E49','plain',8)
        for s in SIDES:
            m.rod((s*.08,.047,z),(0,h-.011,z),.0016,'776049',n=5)
        # Each sail is bowed across its chord and visible from both sides.
        for top in (h-.021,h-.146):
            m.rod((-.127,top,z),(.127,top,z),.0033,'816944','plain',7)
            n = 3 if m.far else 10
            for i in range(n):
                pts=[]
                for k in (i,i+1):
                    t = 2*k/n-1
                    d = z+.039*(1-t*t)
                    pts.extend([(.121*t,top-.005,d),(.111*t,top-.113,d+.012)])
                p = [pts[j] for j in (0,1,3,2)]
                for s in SIDES:
                    m.poly(p[::s],'E8DEBF')
    m.rod((0,.043,.24),(0,.113,.479),.004,'936B41','plain',6)


def generate(Model):
    models = {
        'air-dc3': (airplane,'dc3','DC-3 Lockheed10-Electra Ju52 Hadley-Page-V1500 MailExpress'),
        'air-turboprop': (airplane,'turboprop','Fokker_F27 Guppy SuperConstellation'),
        'air-widebody': (airplane,'wide','A380'),
        'air-jumbo': (airplane,'jumbo','JumboJet 707'),
        'air-freighter': (airplane,'freighter','IL-76'),
        'air-regional': (airplane,'regional','Lockhead_Tristar Comet'),
        'air-supersonic': (airplane,'supersonic','Concorde'),
        'airship': (airship,None,'Blimp Zeppelin'),
        'ferry-cat': (ferry,'cat','FastFerry'),
        'ferry-coastal': (ferry,'coastal','SlowFerry Postschiff Viggen Tugboat'),
        'ferry-steamer': (ferry,'steamer','Steamer'),
        'ship-container': (cargo,'container','EnCo_Container_Ship EnCo_Paper_Ship Moebelschiff'),
        'ship-tanker': (cargo,'tanker','EnCo_Oil_Ship Oilbarge EnCo_Cement_Ship'),
        'ship-bulk': (cargo,'bulk','EnCo_Car_Ship EnCo_Steel_Ship EnCo_Wood_Ship EnCo_Bulk_Ship Muellschiff logs'),
        'ship-sail': (sailboat,None,'Godm_Spitz Schooner_Bark Turgot schooner teaclipper'),
    }
    mappings = []
    for name, (fn,kind,descriptors) in models.items():
        names = descriptors.split()
        if name=='air-regional':
            names.append('FDA_01 Embraer170')
        states = (False,True) if fn is airplane else (False,)
        for flying in states:
            model = name+'-flying' if flying else name
            prefix = '@airborne/' if flying else ''
            args = (kind,flying) if fn is airplane else (() if kind is None else (kind,))
            m=Model()
            for far in (False,True):
                m.far=far
                m.detail=-1 if far else True
                fn(m,*args)
            m.save(model)
            mappings.extend((prefix+d,model) for d in names)
    return mappings
