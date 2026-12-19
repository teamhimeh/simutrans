"""Original pak64 sites, in unit lot coordinates, CC0-1.0.

Bindings use native descriptor IDs. Read the Japanese/English descriptions when
assigning them, never keyword-match translated prose at runtime (RES_10_15, for
example, mentions a tennis court that the neighbours do *not* have).
"""
from math import cos, sin, tau
from random import Random

from city_assets import Wall, bench, planting, roof, terrace
from road_assets import car

WHITE = 'F6F3E7'
STEEL = '6C7479'
GLASS = '40616F'
STONE = 'BFB6A6'
RED = 'AE4835'
BARK = '72503B'


def slab(m, tint='A59F93', mat='concrete'):
    m.box(0,.008,0,.998,.024,.998,tint,mat)


def patch(m, x, y, z, w, d, tint=WHITE, mat='paint'):
    a, b = w/2, d/2
    m.poly(((x-a,y,z-b),(x-a,y,z+b),(x+a,y,z+b),(x+a,y,z-b)),tint,mat)


def revolve(m, x, z, profile, n=16):
    """Profile in ascending (height, radius, colour, material) sections."""
    def ring(y,r):
        return [(x+cos(i*tau/n)*r,y,z+sin(i*tau/n)*r) for i in range(n)]
    first = ring(*profile[0][:2])
    for (y,r,c,t), (h,s,*_) in zip(profile,profile[1:]):
        second = ring(h,s)
        for i in range(n):
            m.poly((first[i-1],second[i-1],second[i],first[i]),c,t)
        first = second
    m.poly(first[::-1],c,t)


def lamps(m,x,z,h,w):
    m.rod((x,.02,z),(x,h,z),.005,STEEL,'metal',6)
    m.box(x,h,z,w,.037,.018,'394340','metal')
    m.detail = True
    for i in (-1,0,1):
        m.box(x+i*w*.31,h,z,w*.263,.025,.019,WHITE,'emissive')
    m.detail = False


def tennis(m):
    # A pair of blue hard courts in one 2x2 lot. Keep doubles alleys, centre
    # service lines, net tape and the fence posts legible in the distant mesh.
    slab(m,'72824D','grass')
    patch(m,0,.022,0,.938,.913,'347D69','plain')
    patch(m,0,.023,.474,.993,.04,'BEAE94','gravel')
    for side in (-1,1):
        x = side*.229
        patch(m,x,.024,0,.30,.65,'356A99','plain')
        for s in (-1,1):
            for dx in (.1125,.15):
                patch(m,x+dx*s,.026,0,.0035,.65)
            patch(m,x,.0265,s*.325,.304,.005)
            patch(m,x,.0265,s*.175,.225,.0035)
            patch(m,x,.0265,s*.317,.003,.013)
            m.box(x+s*.174,.041,0,.006,.041,.006,'314748','metal')
            lamps(m,side*.462,s*.272,.212,.065)
        patch(m,x,.026,0,.0035,.35)
        m.box(x,.054,0,.346,.004,.003,WHITE,'plain')
        m.detail = True
        for i in range(-30,31):
            m.box(x+.0057*i,.039,0,.001,.026,.001,'213431')
        for y in (.029,.036,.043,.05):
            m.box(x,y,0,.344,.001,.001,'243633')
        bench(m,x+side*.199,.022,.068)
        m.detail = False
    for face in range(4):
        fence = Wall(m,.936,.91,face)
        fence.box(0,.113,0,fence.w,.003,.003,'354B46','metal')
        for i in range(10):
            fence.box((i/9-.5)*fence.w,.067,0,.004,.094,.004,'365248','metal')
        m.detail = True
        for i in range(1,8):
            fence.box(0,.023+i*.011,0,fence.w,.0009,.001,'50695C','metal')
        for i in range(64):
            fence.box((i/64-.5)*fence.w,.068,0,.001,.09,.001,'48685D','metal')
        m.detail = False


def stadium(m):
    slab(m)
    patch(m,0,.022,0,.62,.664,'548047','grass')
    for i in range(-5,6,2):
        patch(m,0,.024,i*.05,.605,.05,'608D4C','grass')
    patch(m,0,.027,0,.56,.003)
    for i in range(32):
        def point(j,r):
            return (r*cos(j*tau/32),.027,r*sin(j*tau/32)/1.5)
        m.poly((point(i,.078),point(i+1,.078),point(i+1,.082),point(i,.082)),WHITE)
    for s in (-1,1):
        for x in (-.37,.37):
            lamps(m,x,s*.375,.328,.111)
        patch(m,s*.28,.027,0,.005,.6)
        patch(m,0,.027,s*.30,.56,.0035)
        patch(m,0,.027,s*.21,.34,.0035)
        for k in (-1,1):
            patch(m,k*.17,.027,s*.255,.005,.09)
            m.box(k*.035,.039,s*.3,.004,.028,.004,WHITE)
        m.box(0,.054,s*.3,.075,.004,.004,WHITE)
        for i in range(7):
            h = .064+.019*i
            m.box(s*(.32+i*.024),h/2,0,.024,h,.653,'536575','concrete')
            m.box(0,h/2,s*(.34+i*.019),.956,h,.019,'536575','concrete')
            m.detail = True
            for j in range(-4,5):
                c = 'B24A40' if (j+i)%5 else 'D7D0B4'
                m.box(s*(.32+i*.024),h+.006,j*.072,.018,.014,.065,c,'paint')
                m.box(j*.106,h+.006,s*(.34+i*.019),.098,.014,.014,c,'paint')
            m.detail = False
        for j in range(-4,5):
            m.rod((s*.476,.021,j*.08),(s*.476,.239,j*.08),.006,STEEL,'metal',6)
            m.rod((s*.476,.194,j*.08),(s*.355,.239,j*.08),.003,STEEL,'metal',5)
        m.box(s*.408,.24,0,.164,.012,.708,'D4DADE','metal')


def grove(m, kind):
    slab(m,'79894D','grass')
    pond = kind == 'pond'
    forest = kind == 'plantation'
    if not forest:
        patch(m,-.29,.023,0,.07,.996,'C4AF88','gravel')
        patch(m,0,.022,.29,.996,.07,'C4AF88','gravel')
        bench(m,-.33,.022,.13)
        bench(m,-.33,.022,-.15)
    if pond:
        m.rod((.06,.018,-.08),(.06,.027,-.08),.284,'B1AD8B','gravel',24)
        m.rod((.06,.026,-.08),(.06,.031,-.08),.261,'438895','water',32)
        for i in range(4):
            x,z = .03+.041*i,-.13+.011*i
            m.ellipsoid(x,.035,z,.031,.018,.016,WHITE,'plain',7,4)
            m.ellipsoid(x+.012,.045,z,.014,.015,.013,'33574B','plain',7,4)
    if kind == 'bird-park':
        for x in (-.1,.06,.175):
            m.rod((x,.02,.14),(x,.145,.14),.004,BARK,'bark')
            m.box(x,.15,.14,.033,.045,.04,'CEAA72','bark')
            roof(m,.172,.042,.05,.021,RED,x=x,z=.14)
            m.rod((x,.155,.16),(x,.155,.164),.008,'2A2120')
    count = 5 if forest else 4
    for i in range(count):
        for j in range(count):
            x,z = (i+.5)/count-.5,(j+.5)/count-.5
            if not forest and max(abs(x-.04),abs(z+.04)) < .32:
                continue
            if forest:
                x,z = .89*x,.89*z
            planting(m,x,.02,z,i*9+j,.206+((i+3*j)%4)*.024)


def fountain(m):
    slab(m,'C0AD90','gravel')
    for s in (-1,1):
        bench(m,s*.34,.02,.08)
        for t in (-1,1):
            planting(m,s*.36,.02,t*.36,9+s+t,.258)
    for y,r in ((.059,.264),(.154,.117)):
        m.rod((0,.02,0),(0,y,0),r,STONE,'concrete',32)
        m.rod((0,y,0),(0,y+.004,0),r-.015,'519CAA','water',32)
    m.rod((0,.158,0),(0,.253,0),.022,STONE,'concrete',16)
    for i in range(9):
        a = tau*i/9
        for j in range(8):
            def jet(k):
                t = k/8
                return (.206*t*cos(a),.249+t*(.259-.45*t),.206*t*sin(a))
            m.rod(jet(j),jet(j+1),.003,'A8D7E6','water',4)


def pool(m):
    slab(m,'D1C7AA')
    patch(m,0,.022,0,.59,.88,'2785A6','water')
    for i in range(-2,3):
        patch(m,i*.112,.025,0,.009,.79,'224E6E')
        m.box(i*.112,.042,.46,.05,.039,.031,WHITE)
        for s in (-1,1):
            patch(m,i*.112,.026,s*.39,.062,.011,'224E6E')
        if i<2:
            m.rod((i*.112+.056,.029,-.44),(i*.112+.056,.029,.44),.005,'D88526')
    for i in range(-2,3):
        bench(m,.39,.02,.174*i)
        planting(m,-.39,.021,.17*i,13+i,.211)


def hall(m, w, d, floors, x=0, z=0, colour='CAAD8B', tiles='534E4D'):
    top = .02 + floors*.108
    for face in range(4):
        wall = Wall(m,w,d,face,x,z)
        wall.windows(.02,floors,.108,max(2,round(wall.w/.117)),colour,'brick',WHITE,.5)
    if tiles:
        roof(m,top,w+.032,d+.032,.096,tiles,.048,x,z)
    else:
        terrace(m,top,w,d,x,z)
    return top


def manor(m, kind):
    slab(m,'859050','grass')
    patch(m,0,.022,.247,.194,.493,'BCAC93','gravel')
    if kind == 'school':
        hall(m,.764,.42,3,0,-.144,'B88C73',None)
        m.box(0,.081,.07,.112,.118,.022,GLASS,'glass')
        m.box(0,.157,.104,.262,.016,.123,STEEL,'metal')
        for s in (-1,1):
            planting(m,s*.344,.023,.266,9+s,.268)
        return
    if kind in ('theatre','palace'):
        hall(m,.7,.54,2,0,-.074,'DECBB2','59645A')
        for i in range(-3,4):
            m.rod((.083*i,.034,.296),(.083*i,.241,.296),.015,'E3DCCC','concrete',10)
        for i in range(3):
            m.box(0,.025+.01*i,.26,.76-i*.027,.011,.284-i*.042,STONE,'concrete')
        m.box(0,.241,.265,.61,.031,.139,'E8D7B6','concrete')
        m.poly(((-.305,.254,.334),(.305,.254,.334),(0,.354,.334)),STONE,'concrete')
        if kind == 'theatre':
            for s in (-1,1):
                m.box(s*.179,.142,.205,.059,.182,.009,RED,'paint')
            m.box(0,.305,-.202,.52,.231,.354,'866657','brick')
        else:
            for s in (-1,1):
                hall(m,.167,.577,2,s*.396,.06,'D2C0AB','526961')
        return
    church = kind in ('church','cathedral','abbey')
    if church:
        hall(m,.346,.654,2,0,-.024,'C5B69C','58595D')
        m.box(0,.083,.309,.094,.121,.019,BARK,'bark')
        towers = [0] if kind != 'cathedral' else [-.139,.139]
        for x in towers:
            z = -.18 if not x else .259
            m.box(x,.281,z,.157,.534,.16,'CABEA8','concrete')
            roof(m,.548,.185,.185,.245,'415E5C',.089,x,z)
            m.box(x,.816,z,.008,.082,.008,'C6A565','metal')
            m.box(x,.832,z,.048,.007,.008,'C6A565','metal')
            for face in range(4):
                wall = Wall(m,.157,.16,face,x,z)
                for s in (-1,1):
                    wall.panel(.032*s,.46,.002,.039,.101,'363B3C','window')
        if kind == 'abbey':
            for s in (-1,1):
                hall(m,.142,.786,1,s*.39,0)
                hall(m,.721,.121,1,0,s*.4)
        else:
            for s in (-1,1):
                for i in range(3):
                    planting(m,s*.343,.023,(i-1)*.284,11+s+i,.249)
        return
    ruin = kind == 'ruins'
    if not ruin:
        hall(m,.42,.382,3,0,-.058,'E5CCAA','526569')
    for s in (-1,1):
        for t in (-1,1):
            x,z = .305*s,.288*t
            h = (.208+s*.08+t*.04) if ruin else (.45+t*.086)
            m.rod((x,.02,z),(x,h,z),.079,'B0A99B','concrete',14)
            for i in range(8):
                a = tau*i/8
                m.box(x+.067*cos(a),h,z+.067*sin(a),.028,.047,.028,STONE,'concrete')
            if not ruin:
                revolve(m,x,z,[(h,.097,'546971','roof'),(h+.216,.003)],12)
            for i in range(1,int(h/.1)):
                m.box(x,i*.1,z+t*.078,.015,.034,.004,'232422','window')
        m.box(s*.305,.089,0,.038,.149,.562,STONE,'concrete')
        m.box(s*.196,.089,.29,.233,.149,.034,STONE,'concrete')
    if not ruin:
        m.box(0,.154,.29,.17,.036,.04,STONE,'concrete')
    m.box(0,.076,-.292,.559,.113,.04,STONE,'concrete')


def stones(m, kind):
    slab(m,'7D874B','grass')
    rng = Random(78)
    if kind == 'megaliths':
        for count,r,h in [(18,.314,.225),(9,.173,.156)]:
            def point(i,y):
                return (r*cos(tau*i/count),y,r*sin(tau*i/count))
            for i in range(count):
                m.rod(point(i,.018),point(i,h+rng.uniform(-.023,.008)),.046,'958E80','concrete',5)
                if i%5 < 3:
                    m.rod(point(i,h),point(i+1,h),.033,'A09B92','concrete',5)
    else:
        for x in range(-3,4):
            for z in range(-3,4):
                d = x*x+z*z
                if d > 11: continue
                h = (.53-.038*d)*rng.uniform(.77,1.11)
                px,pz = x*.113,z*.118+.05*(x%2)
                m.rod((px,.02,pz),(px+.032,h,pz),.079,
                      rng.choice(('5F5E60','75726A','726C60','635D56')),'concrete',6)


def tower(m, kind):
    slab(m,'7B8749','grass')
    patch(m,0,.023,.245,.113,.498,'BCB9A6','gravel')
    if kind == 'lighthouse':
        revolve(m,0,0,[(.024,.166,STONE,'concrete'),(.087,.15,WHITE,'concrete'),
                       (.244,.123,RED,'paint'),(.393,.1,WHITE,'concrete'),(.538,.087)])
        m.rod((0,.535,0),(0,.567,0),.119,'413D39','metal',24)
        m.rod((0,.567,0),(0,.653,0),.079,'F7E6AB','emissive',16)
        revolve(m,0,0,[(.652,.103,RED,'roof'),(.719,.008)])
        for i in range(10):
            a = tau*i/10
            m.box(.078*cos(a),.611,.078*sin(a),.007,.091,.007,'354645','metal')
        m.rod((0,.716,0),(0,.784,0),.004,STEEL)
        for y,r in ((.16,.139),(.308,.114),(.461,.095)):
            m.box(0,y,r,.032,.048,.01,GLASS,'glass')
        hall(m,.229,.284,1,-.275,-.066,tiles=RED)
    elif kind == 'windmill':
        revolve(m,0,0,[(.022,.187,'C7B99E','brick'),(.434,.117)])
        revolve(m,0,0,[(.432,.145,'684735','roof'),(.554,.029)])
        m.rod((0,.359,0),(0,.359,.212),.022,BARK,'bark')
    else:
        revolve(m,0,0,[(.02,.041,WHITE,'paint'),(1.018,.016)])
        m.ellipsoid(0,1,0,.076,.068,.133,WHITE,'paint')
    m.box(0,.076,.164 if kind=='windmill' else .035,.059,.111,.044,BARK,'bark')
    old = kind == 'windmill'
    count,cy,z = (4,.359,.207) if old else (3,1,.066)
    for i in range(count):
        a = i*tau/count+.73
        def blade(u,v):
            return (u*cos(a)-v*sin(a),cy+u*sin(a)+v*cos(a),z)
        r = .349 if old else .465
        m.rod(blade(0,0),blade(r,0),.006,BARK if old else WHITE)
        m.poly([blade(u,v) for u,v in ((.058,-.012),(.118,-.071 if old else -.036),
                                       (r,-.068 if old else -.006),(r,.003),(.095,.006))],
               'D2C3A4' if old else WHITE,'paint')
        if old:
            for j in range(6):
                m.rod(blade(.126+j*.041,-.072),blade(.126+j*.041,0),.002,BARK,'bark',4)


def parking(m, showroom=False):
    slab(m,'5C6060','asphalt')
    for s in (-1,1):
        if showroom and s == -1:
            hall(m,.774,.292,1,0,-.241,WHITE,None)
            m.box(0,.085,-.088,.743,.082,.018,GLASS,'window')
            m.box(0,.149,-.09,.77,.031,.032,RED,'paint')
            continue
        for j in range(9):
            patch(m,(j-4)*.109,.023,s*.302,.005,.223)
        patch(m,0,.023,s*.413,.876,.005)
        for i,c in enumerate(['E6E3D7','343C41','7B9AB1','C0472D']):
            # Reuse the native traffic silhouette in parking bays.
            car_mesh = type(m)()
            car(car_mesh,True,'sedan',c)
            x = ((i*5+s)%8-3.5)*.109
            for pts,tint,mat,normals,_ in car_mesh.faces:
                points = [(x+u*.036,.021+y*.036,s*.307+v*.036) for u,y,v in pts]
                m.faces.append((points,tint,mat,normals,True))
            m.detail = -1
            m.box(x,.038,s*.307,.063,.033,.147,c,'paint')
            m.box(x,.064,s*.307,.057,.019,.079,GLASS,'glass')
            m.detail = False
        lamps(m,s*.454,s*.427,.219,.058)


def fuel(m):
    slab(m)
    hall(m,.588,.186,1,0,-.335,'C3B79C',None)
    m.box(0,.093,-.236,.498,.062,.016,GLASS,'glass')
    m.box(0,.208,.105,.774,.027,.405,RED,'paint')
    m.box(0,.193,.105,.769,.009,.399,WHITE,'paint')
    for s in (-1,1):
        x = s*.211
        m.box(x,.029,.106,.113,.018,.355,STONE,'concrete')
        m.box(x,.108,.104,.034,.173,.043,WHITE,'paint')
        for t in (-1,1):
            z = .104+t*.103
            m.box(x,.069,z,.061,.071,.039,RED,'paint')
            m.box(x,.089,z,.063,.022,.04,'292F34','glass')
            m.detail = True
            m.rod((x+.03,.091,z),(x+.056,.042,z),.003,'222629')
            m.rod((x+.056,.042,z),(x+.028,.061,z),.003,'222629')
            m.box(x,.102,z,.066,.005,.043,WHITE)
            m.detail = False
    m.box(-.429,.131,.373,.016,.222,.016,STEEL,'metal')
    m.box(-.429,.239,.373,.117,.128,.024,RED,'paint')
    for j in range(3):
        m.box(-.429,.21+j*.028,.373,.094,.015,.026,WHITE,'emissive')


def retail(m, kind):
    slab(m)
    cafe = kind == 'cafe'
    top = hall(m,.745,.472,2 if kind in ('cinema','post','bank') else 1,
               0,-.139,'CFB492' if cafe else 'C1A896','7E5045' if cafe else None)
    m.box(0,.079,.101,.675,.102,.01,GLASS,'window')
    for j in range(-4,5):
        m.box(.082*j,.079,.109,.005,.103,.006,WHITE,'metal')
    m.box(0,.124,.167,.753,.022,.133,STEEL,'metal')
    c = {'pharmacy':'258357','post':'B9362B','cafe':'947045','shop':'406E73',
         'bank':'37527D','cinema':'83334A'}[kind]
    m.box(0,.154,.227,.734,.064,.024,c,'paint')
    if kind == 'pharmacy':
        m.box(0,.154,.243,.016,.054,.006,WHITE,'emissive')
        m.box(0,.154,.243,.054,.016,.006,WHITE,'emissive')
    elif kind == 'post':
        for i in (-1,1):
            m.box(0,.161+i*.012,.241,.074,.008,.005,WHITE,'emissive')
        m.box(0,.14,.241,.008,.023,.005,WHITE,'emissive')
        m.box(.289,.065,.339,.044,.088,.044,RED,'paint')
        m.box(.289,.092,.359,.031,.006,.006,'1F2524')
    elif kind == 'bank':
        for i in range(-3,4):
            m.rod((i*.11,.02,.206),(i*.11,.121,.206),.012,'D0C9B9','concrete')
    else:
        m.lettering({'cinema':'CINEMA','shop':'MART','cafe':'CAFE'}[kind],0,.134,.242,.037)
    if cafe:
        for x in (-.246,0,.246):
            m.rod((x,.02,.336),(x,.193,.336),.004,STEEL)
            m.rod((x,.068,.336),(x,.073,.336),.048,STONE)
            revolve(m,x,.336,[(.175,.097,RED,'roof'),(.212,.004)],8)
            for s in (-1,1): bench(m,x+s*.069,.02,.336)
    elif kind == 'cinema':
        m.box(-.299,top+.075,.102,.076,.342,.047,RED,'paint')
        for i in range(11):
            m.box(-.299,top-.074+i*.029,.129,.053,.012,.009,'FCDE94','emissive')
    else:
        planting(m,-.39,.02,.321,1,.215)


def farm(m, kind):
    slab(m,'7E8A50','grass')
    if kind == 'balloon':
        patch(m,0,.024,0,.428,.428,'B2B9A3','concrete')
        m.box(0,.106,0,.079,.081,.077,'B98648','bark')
        for s in (-1,1):
            for t in (-1,1):
                m.rod((s*.034,.14,t*.034),(s*.049,.229,t*.049),.002,'544E48')
        for i in range(24):
            def point(k,j):
                a = k*tau/24
                y,r = [(.214,.076),(.29,.112),(.443,.246),(.565,.274),(.687,.247),
                       (.786,.174),(.818,.093),(.829,0)][j]
                return (r*cos(a),y,r*sin(a))
            for j in range(7):
                m.poly([point(i,j),point(i,j+1),point(i+1,j+1),point(i+1,j)],
                       ['BF3E2D','F2B635','F1E2BB','46748A'][(i//2+j//3)%4])
    else:
        hall(m,.293,.486,1,-.248,-.094,'AC7961','66584D')
        if kind == 'orchard':
            for i in range(6):
                x = .009+i*.081
                patch(m,x,.025,0,.065,.811,'7C6445','soil')
                for j in range(-5,6):
                    m.ellipsoid(x,.039,j*.07,.048,.038,.052,
                                '5D803B' if i%2 else '6D8132','foliage',6,3,i+j)
        else:
            for i in range(2):
                for j in range(-1,2):
                    z = .229*j
                    m.rod((.143+i*.187,.079,z),(.143+i*.187,.079,z+.128),
                          .061,'D2B370','soil',14)
    for s in (-1,1):
        planting(m,-.391,.02,s*.368,9+s,.216)


def flats(m):
    slab(m)
    profile = [(.02,.292,STONE,'concrete')]
    for i in range(12):
        y = .058+i*.109
        profile += [(y,.292,WHITE,'concrete'),(y+.013,.292,WHITE,'concrete'),
                    (y+.017,.265,GLASS,'window'),(y+.098,.265,STONE,'concrete')]
    profile += [(1.369,.292)]
    revolve(m,0,0,profile,24)
    m.detail = True
    for i in range(36):
        a = tau*i/36
        m.box(.266*cos(a),.688,.266*sin(a),.008,1.299,.008,'BAAF9B','metal')
    m.detail = False
    m.rod((0,1.368,0),(0,1.444,0),.107,STONE,'concrete',16)
    for s in (-1,1): planting(m,s*.328,.022,.337,14+s,.261)


def tanks(m, kind):
    slab(m)
    if kind == 'gas-holder':
        m.ellipsoid(0,.286,0,.57,.566,.57,'BFC9C6','metal',24,12)
        m.rod((0,.27,0),(0,.283,0),.289,'8D968E','metal',28)
        for i in range(8):
            a = tau*i/8
            m.box(.238*cos(a),.126,.238*sin(a),.017,.218,.017,STEEL,'metal')
    elif kind == 'reservoir':
        m.rod((0,.021,0),(0,.439,0),.089,STONE,'concrete',20)
        revolve(m,0,0,[(.329,.095,STONE,'concrete'),(.426,.208,'A0B1BC','paint'),
                       (.588,.208,'5B6669','metal'),(.643,.051)],24)
    else:
        for x in (-.204,.204):
            for z in (-.204,.204):
                tank(m,x,z,.168,.288)
        for z in (-.112,.112):
            m.rod((-.211,.077,z),(.316,.077,z),.012,'AD8471')
    for s in (-1,1):
        m.box(s*.446,.045,0,.019,.053,.911,STONE,'concrete')
        m.box(0,.045,s*.446,.876,.053,.019,STONE,'concrete')


def tank(m,x,z,r,h):
    revolve(m,x,z,[(.022,r,STONE,'metal'),(h*.89,r,'AF6143','paint'),
                   (h,r,'888C87','metal'),(h+.025,.03)],18)
    m.detail = True
    for s in (-1,1):
        m.box(x+s*.012,h*.5,z+r+.003,.003,h,.005,STEEL,'metal')
    for i in range(1,11):
        m.box(x,i*h/10,z+r+.004,.025,.003,.005,STEEL,'metal')
    m.detail = False


def warehouse(m, kind):
    slab(m)
    if kind == 'arched-shed':
        for i in range(16):
            def point(j,z):
                return (.354*cos(j*tau/32),.02+.354*sin(j*tau/32),z)
            m.poly([point(i,-.327),point(i+1,-.327),point(i+1,.327),point(i,.327)],STEEL,'metal')
            for z in (-.326,.326):
                m.poly([(0,.02,z),point(i,z),point(i+1,z)],STONE,'concrete')
        m.box(0,.098,.33,.282,.162,.009,'757C78','metal')
    elif kind != 'yard':
        m.box(0,.131,-.139,.823,.222,.516,'A99C8D','concrete')
        roof(m,.242,.85,.552,.094,'62666C',x=0,z=-.139)
        for i in range(-1,2):
            m.box(.266*i,.093,.125,.182,.154,.018,STEEL,'metal')
            m.box(.266*i,.203,.125,.186,.043,.018,GLASS,'window')
            m.detail = True
            for j in range(6):
                m.box(.266*i,.053+j*.02,.135,.182,.004,.004,STONE,'metal')
            m.detail = False
    if kind == 'sawmill':
        for i in range(3):
            for j in range(4-i):
                z = .203+.061*j+i*.03
                m.rod((-.341,.052+.049*i,z),(.304,.052+.049*i,z),.028,BARK,'bark')
                m.rod((.303,.052+.049*i,z),(.307,.052+.049*i,z),.024,'DAB589','soil')
    else:
        for row in ([-.35,-.18,0,.179,.35] if kind=='yard' else [.393]):
            for i,c in enumerate(('8E5545','4C6674','BD8755')):
                x = (i-1)*.267
                m.box(x,.09,row,.237,.14,.117,c,'metal')
                m.detail = True
                for j in range(-6,7):
                    m.box(x+j*.017,.091,row,.005,.125,.121,c,'metal')
                m.detail = False


def oil(m, kind):
    rig = kind == 'oil-rig'
    if rig:
        for s in (-1,1):
            for t in (-1,1):
                x,z = s*.293,t*.293
                m.rod((x,-.023,z),(x,.169,z),.052,RED,'metal',10)
        m.box(0,.159,0,.87,.054,.87,'6A6F6F','metal')
        m.box(-.246,.276,-.186,.274,.18,.36,WHITE,'concrete')
        m.box(-.246,.306,-.186,.278,.046,.363,GLASS,'window')
        m.box(-.246,.383,-.186,.296,.024,.378,'B36337','metal')
    else:
        slab(m,'B6AA94','gravel')
    if kind in ('oil-field','pumpjack'):
        for x in ([0] if kind=='pumpjack' else [-.209,.209]):
            for sign in (-1,1):
                m.rod((x+.061*sign,.023,.01),(x,.33,0),.012,'444B4F','metal',6)
                m.rod((x+.045*sign,.023,-.2),(x+.045*sign,.156,-.214),.009,'544D48')
                m.rod((x+.045*sign,.156,-.214),(x,.382,-.246),.008,'B4A99B')
            m.rod((x,.394,-.294),(x,.251,.308),.026,RED,'metal',5)
            m.box(x,.251,.316,.061,.148,.059,RED,'metal')
            m.rod((x,.02,.352),(x,.296,.352),.003,STEEL)
            m.box(x,.064,-.204,.146,.093,.173,STEEL,'metal')
    else:
        for s in (-1,1):
            for t in (-1,1):
                def leg(i,j,y):
                    return (.126+i*(.136-.132*y),y,j*(.136-.132*y))
                m.rod(leg(s,t,.185),leg(s,t,.792),.009,'AB5937','metal',6)
                m.detail = True
                for i in range(6):
                    y = .186+i*.096
                    m.rod(leg(s,t,y),leg(-t,s,y+.096),.005,STONE,'metal',5)
                m.detail = False
        m.box(.126,.778,0,.149,.043,.139,RED,'metal')
        for z in (-.316,.308):
            m.box(.086,.229,z,.39,.087,.117,'CC9543','metal')


def quarry(m, kind):
    sand = kind == 'sandpit'
    tint = 'C9B181' if sand else '89867E'
    slab(m,tint,'soil')
    for j in range(4):
        y,r = .039+.046*j,.227+.061*j
        for i in range(14):
            def point(k,offset,h):
                a = k*tau/14
                return ((r+offset)*cos(a),h,(r+offset)*sin(a))
            m.poly((point(i,0,y),point(i+1,0,y),point(i+1,-.036,y-.047),
                    point(i,-.036,y-.047)),tint,'gravel')
            m.poly((point(i,0,y),point(i,.026,y),point(i+1,.026,y),point(i+1,0,y)),
                   'DBBF8A' if sand else 'A09781','soil')
    if kind == 'mine':
        for x in (-.065,.065):
            m.rod((x,.022,0),(x,.534,0),.011,STEEL,'metal',6)
            m.rod((x,.02,.314),(x,.492,0),.013,STEEL,'metal',6)
        m.rod((-.042,.493,0),(.042,.493,0),.074,'503B34','metal',16)
        m.box(0,.574,0,.174,.031,.207,RED,'metal')
    else:
        m.rod((0,.064,0),(.359,.242,.282),.024,STEEL,'metal',5)
        m.box(.367,.142,.287,.065,.263,.094,'CF8E34','paint')


def plant(m, kind):
    slab(m)
    if kind == 'substation':
        for i in range(-1,2):
            x = i*.293
            for s in (-1,1):
                m.box(x,.117,s*.315,.029,.194,.029,STEEL,'metal')
                for k in range(4):
                    m.rod((x,.197+.018*k,s*.315),(x,.207+.018*k,s*.315),.024,'607868')
            m.rod((x,.264,-.318),(x,.264,.318),.004,'453B29','metal',6)
            m.box(x,.079,0,.198,.128,.319,STEEL,'metal')
            for k in range(-4,5):
                m.box(x,.079,k*.031,.221,.108,.013,'5F635F','metal')
        return
    if kind == 'refinery':
        for s in (-1,1):
            tank(m,s*.21,.237,.166,.244)
            for i in range(3):
                x = s*.21+.104*(i-1)
                h = .498-i*.103
                m.rod((x,.02,-.211),(x,h,-.211),.042,'A2A39C','metal',12)
                for j in range(3):
                    y = h-.122*j-.024
                    m.rod((x,y,-.211),(x,y+.013,-.211),.05,RED,'metal',12)
                m.rod((x,.22,-.211),(x,.22,.214),.013,'BF895F','metal',8)
        return
    m.box(0,.122,.164,.773,.204,.417,'97918B','concrete')
    m.box(0,.231,.164,.786,.017,.428,STEEL,'metal')
    for j in range(-3,4):
        m.box(j*.105,.148,.377,.088,.078,.008,GLASS,'window')
    if kind == 'power-plant':
        revolve(m,-.182,-.217,[(.02,.194,STONE,'concrete'),(.216,.137,STONE,'concrete'),
                 (.326,.121,STONE,'concrete'),(.402,.126,STONE,'concrete'),(.471,.136)],24)
        m.rod((-.182,.471,-.217),(-.182,.474,-.217),.123,'48423B','plain',24)
        for x in (.164,.278):
            for i in range(6):
                m.rod((x,.02+i*.111,-.206),(x,.131+i*.111,-.206),.027,
                      RED if i%2==1 else WHITE,'paint',12)
    else:
        for j in range(-1,2):
            revolve(m,j*.261,-.212,[(.02,.067,STONE,'metal'),(.159,.114,STONE,'metal'),
                                    (.383,.114,'666E68','metal'),(.425,.03)],16)
        m.box(0,.422,-.21,.699,.034,.058,STEEL,'metal')


def solar(m, kind):
    slab(m,'85825B','grass')
    for i in range(-2,3):
        for j in range(-2,3):
            x,z = .188*i,.188*j
            if kind == 'solar-tower' and not (i or j): continue
            m.box(x,.054,z,.017,.074,.017,STEEL,'metal')
            for k in (-1,1):
                px = x+k*.044
                m.poly(((px-.042,.114,z-.075),(px-.042,.063,z+.075),
                        (px+.042,.063,z+.075),(px+.042,.114,z-.075)),'364D69','glass')
                m.detail = True
                for s in (-1,1):
                    m.rod((px+s*.042,.115,z-.075),(px+s*.042,.064,z+.075),.002,STEEL,'metal',4)
                m.detail = False
    if kind == 'solar-tower':
        revolve(m,0,0,[(.021,.065,STONE,'concrete'),(.667,.035,'FDB768','emissive'),(.784,.042)])



def roadside(m, kind):
    if kind == 'monorail-base':
        m.box(0,.024,0,.556,.048,.677,STONE,'concrete')
        m.box(0,.194,0,.186,.308,.31,'9F9C92','concrete')
        m.box(0,.37,0,.332,.05,.437,'888C8D','metal')
        for s in (-1,1):
            m.box(s*.132,.415,0,.042,.045,.428,STEEL,'metal')
        return
    if kind == 'postbox':
        m.box(.273,.02,0,.076,.04,.102,STONE,'concrete')
        m.box(.273,.053,0,.024,.042,.032,STEEL,'metal')
        m.box(.273,.086,0,.036,.052,.057,'BB3528','paint')
        m.box(.273,.112,0,.041,.006,.061,'CD4534','paint')
        m.box(.254,.094,0,.003,.006,.04,'2D2723')
        m.box(.254,.08,0,.003,.013,.016,WHITE,'paint')
        return
    if kind in ('goods-platform','truck-yard'):
        width = .265 if kind=='goods-platform' else .155
        x = .347 if kind=='goods-platform' else .395
        m.box(x,.037,0,width,.074,.995,STONE,'concrete')
        for i,c in enumerate(('763C2C','486472','9E7F4F')):
            z = .264*(i-1)
            m.box(x,.129,z,.1,.11,.227,c,'metal')
            m.detail = True
            for j in range(-5,6):
                m.box(x,.13,z+.018*j,.105,.106,.006,c,'metal')
            m.detail = False
        if kind == 'goods-platform':
            m.box(.145,.035,0,.142,.07,.999,STONE,'concrete')
            patch(m,.092,.072,0,.012,.991,'D9B75D')
        return
    if kind == 'flag-stop':
        m.box(.184,.019,0,.153,.03,.985,'B69E7F','gravel')
        bench(m,.196,.034,.14)
    elif kind == 'bus-hall':
        for s in (-1,1):
            m.box(s*.291,.024,0,.145,.036,.771,STONE,'concrete')
            m.box(s*.344,.123,0,.009,.182,.703,GLASS,'glass')
            for j in range(-2,3):
                m.box(s*.34,.126,j*.177,.018,.192,.018,STEEL,'metal')
            for j in (-1,1):
                bench(m,s*.299,.042,j*.116)
        for j in range(8):
            def arch(i,z):
                a = (i-4)*tau/48
                return (.72*sin(a),.208+.72*(cos(a)-.866),z)
            m.poly([arch(j,-.375),arch(j,.375),arch(j+1,.375),arch(j+1,-.375)],
                   '91A7AA' if j in (3,4) else '718181','glass' if j in (3,4) else 'metal')
            for s in (-1,1):
                m.rod(arch(j,s*.373),arch(j+1,s*.373),.004,STEEL,'metal',5)
    else:
        m.box(.273,.019,0,.139,.038,.871,'948F86','concrete')
        for j in (-2,-1,0,1,2): bench(m,.301,.038,j*.112)
    x = .149 if kind == 'flag-stop' else .251
    m.rod((x,.031,-.319),(x,.162,-.319),.0031,STEEL)
    m.box(x,.146,-.319,.006,.035,.058,'278152','paint')
    m.box(x,.152,-.319,.008,.004,.046,WHITE,'paint')


def pier(m, kind):
    # Keep the centreline clear of static furniture throughout the navigable
    # stretch. A single gantry or beacon sits towards the seaward end.
    m.box(.39,.047,0,.193,.102,.996,'888380','concrete')
    m.box(.39,.103,0,.201,.016,.996,'B6AEA1','concrete')
    for i in range(-4,5):
        m.box(.308,.118,i*.112,.017,.022,.006,'474944','metal')
    if kind == 'beacon-pier':
        for i in range(5):
            y = .112+i*.071
            m.box(.39,y+.036,.407,.126,.072,.025,WHITE if i%2==0 else RED,'paint')
        m.box(.39,.48,.407,.161,.028,.032,'465358','metal')
        m.box(.39,.53,.407,.097,.073,.019,'F7ECAC','emissive')
        m.box(.39,.572,.407,.122,.018,.025,RED,'paint')
    if kind == 'crane-pier':
        for s in (-1,1):
            m.rod((.322,.114,.283+s*.031),(.394,.478,.283),.012,'BF6A34','metal',6)
            m.rod((.466,.114,.283+s*.031),(.394,.478,.283),.012,'BF6A34','metal',6)
        m.box(.39,.476,.283,.19,.057,.058,'DC9342','paint')
        m.box(.329,.536,.27,.079,.073,.025,GLASS,'glass')
        m.rod((.44,.512,.283),(.077,.699,.283),.018,'BD6837','metal',6)
        m.rod((.44,.596,.283),(.077,.699,.283),.004,'435158','metal',6)
        m.rod((.44,.596,.283),(.44,.504,.283),.006,'435158','metal',6)
        m.rod((.077,.699,.283),(.077,.512,.283),.004,'435158','metal',6)
        m.box(.077,.51,.283,.033,.023,.008,'D49230','metal')


# Descriptor -> mesh. Aliases may share the same geometry. Each row addresses
# a complete building unless explicitly registered as a platform or quay.
LOTS = {
    'postbox': 'PostStop',
    'bus-hall': 'HallBusStop',
    'bus-benches': 'LongBusStop',
    'truck-yard': 'CarStop',
    'goods-platform': 'FreightTrainStop PSFreightTrainStop',
    'flag-stop': 'SandStationMHz',
    'monorail-base': 'MonorailFoundation MonorailGround',
    'beacon-pier': 'LeuchtturmShipStop',
    'crane-pier': 'LargeShipStop leftShipStop',
    'cargo-pier': 'rightShipStop',
    'tennis-court': 'Tennis_Court',
    'stadium': 'STADIUM2',
    'church': '10_WOHN A1_ALTE_KIRCHE Raven_Kirche',
    'abbey': 'KingsbridgeMonastry',
    'cathedral': 'A6_DOME',
    'castle': 'A2_SCHLOSS1 A4_SCHLOSS2 Feste',
    'ruins': 'A3_BURG1 RUIN_0',
    'palace': 'Residenz',
    'megaliths': 'A5_STONEHENGE',
    'basalt': 'Patricks_Rock',
    'school': 'Gymnasium COM_02_19',
    'theatre': 'Theatre',
    'windmill': 'Windmill',
    'lighthouse': 'Lighthouse',
    'townhall': 'OldTownhall 00_01_CITY 01_CITY 02_CITY 03_CITY 03_CITY_A 03_CITY_B 03_CITY_C '
                '04_CITY 04_CITY_A 04_CITY_B 04_CITY_C',
    'landmark': 'DenkDirk DenkFlor DenkHajo DenkMHz DenkOwen DenkSeth DenkTomas DenkTrikky DenkVM DenkVolker',
    'pond': 'RES_00_09',
    'fountain': 'RES_00_06 COM_12_04',
    'pool': 'RES_01_09',
    'bird-park': 'COM_01_04',
    'park': 'COM_02_04',
    'parking': 'IND_01_01 COM_02_02 Car_StationBlg',
    'fuel': 'COM_00_02 TANKE',
    'showroom': 'Autohaus',
    'pharmacy': 'COM_03_14 CHEMIST',
    'cinema': 'COM_01_09',
    'post': 'BigPostOffice PostOffice',
    'bank': 'COM_03_15 COM_00_05',
    'shop': 'COM_00_01 COM_00_11 COM_11_10 COM_11_12 Buchgrosshandel Moebelhaus',
    'cafe': 'COM_00_06 COM_02_13 COM_10_07',
    'orchard': 'COM_10_02 COM_10_05',
    'hay': 'COM_10_01 COM_10_10',
    'balloon': 'COM_01_01',
    'round-flats': 'RES_00_23',
    'tanks': 'IND_00_03 IND_01_09 IND_02_09 Fluid_StationBlg',
    'gas-holder': 'IND_01_03 Gas_StationBlg',
    'reservoir': 'IND_00_05',
    'silos': 'IND_00_09 IND_02_02 Cementmill Concretefactory',
    'arched-shed': 'IND_00_04',
    'warehouse': 'IND_00_01 IND_00_02 Goods_StationBlg Avila_Warehouse_StationBlg',
    'yard': 'IND_02_01 Materialswholesale scrap_yard Bulk_StationBlg',
    'sawmill': 'Saegewerk SaegewerkMHz',
    'substation': 'IND_01_07',
    'power-plant': 'IND_00_18 Geokraftwerk Kohlekraftwerk Oelkraftwerk Muellkraftwerk Incinerator',
    'refinery': 'Raffinerie 2Raffinerie 3Raffinerie ChemicalPlant',
    'oil-rig': 'Oelbohrinsel',
    'pumpjack': 'Oelpumpe',
    'oil-field': 'Oelfeld',
    'sandpit': 'Sandquarry',
    'mine': 'Erzbergwerk Kohlegrube',
    'quarry': 'Stonequarry',
    'plantation': 'Nutzwald',
    'solar-field': 'PVkraftwerk Rinnenkraftwerk thermisches_Solarkraftwerk',
    'solar-tower': 'Turmkraftwerk Aufwindkraftwerk',
    'turbine': 'Windkraftwerk',
    'station-building': 'VictorianStation Avila_Small_StationBlg MHzSmallStation',
    'station-building-1': 'Avila_Big_StationBlg',
    'station-building-2': 'Eingang',
    'station-building-3': 'Control_StationBlg Vorplatz',
    'factory': 'IND_00_12 IND_00_16 IND_01_13 IND_01_15 Stahlwerk',
    'factory-1': 'IND_00_06 IND_01_04 IND_01_10 IND_02_06 Moebelfabrik',
    'factory-2': 'IND_00_10 IND_01_06 IND_01_11 Autohersteller Druckerei',
    'factory-3': 'IND_00_14 IND_01_08 IND_01_12 Papierfabrik',
    'factory-4': 'IND_00_17 IND_02_10 COM_10_12',
    'factory-5': 'IND_01_16 Pharmaceutics',
    'office': 'COM_00_10 COM_01_10 1headquarter',
    'office-1': 'COM_00_12 COM_01_17 2headquarter',
    'office-2': 'COM_00_14 COM_04_15',
    'office-3': 'COM_00_18 COM_01_21 3headquarter',
    'office-4': 'COM_03_20 COM_02_17 4headquarter',
    'office-5': 'COM_04_13',
    'office-6': 'COM_03_17',
    'office-7': 'COM_03_19',
    'office-8': 'COM_02_16 COM_01_18',
    'office-9': 'COM_00_22 COM_01_22 5headquarter',
    'office-10': 'COM_04_14',
    'office-11': 'COM_01_20',
    'apartment': 'RES_00_10 RES_01_08 RES_10_15',
    'apartment-1': 'RES_00_17 RES_01_16 RES_12_15',
    'apartment-2': 'RES_00_19 RES_01_15',
    'apartment-3': 'RES_00_11 RES_01_12',
    'apartment-4': 'RES_00_18 RES_01_17',
    'apartment-5': 'RES_00_21 RES_01_21',
    'apartment-6': 'RES_00_12 RES_12_11',
    'apartment-7': 'RES_01_23',
    'apartment-8': 'RES_01_18 COM_00_08',
    'apartment-9': 'RES_02_16',
    'apartment-10': 'RES_01_22',
    'apartment-11': 'RES_02_20',
    'house': 'RES_00_03 RES_01_01 RES_10_02 RES_11_03 RES_11_08 RES_12_10',
    'house-1': 'RES_00_01 RES_00_08 RES_02_01 COM_00_03',
    'house-2': 'RES_00_04 RES_01_10 RES_12_03',
    'house-3': 'RES_00_07 RES_01_07 RES_10_03 RES_10_13 RES_11_02',
    'house-4': 'RES_00_02 RES_01_05 RES_10_05 RES_11_01 RES_12_07',
    'house-5': 'RES_10_04 RES_10_08 RES_11_04',
    'house-6': 'RES_00_13 RES_12_08',
    'house-7': 'RES_10_10 RES_10_14 RES_11_14 COM_10_11 COM_11_11',
    'house-8': 'RES_01_02 RES_02_07 RES_10_11 RES_10_12 COM_10_08',
    'house-9': 'RES_10_01 RES_12_05',
    'house-10': 'RES_12_12',
    'house-11': 'RES_00_16 RES_11_12 RES_11_13',
}


def generate(Model):
    templates = {
        roadside: ['monorail-base','bus-hall','bus-benches','truck-yard','goods-platform',
                   'flag-stop','postbox'],
        pier: ['beacon-pier','crane-pier','cargo-pier'],
        tennis: ['tennis-court'], stadium: ['stadium'], fountain: ['fountain'],
        pool: ['pool'], flats: ['round-flats'], fuel: ['fuel'],
        parking: ['parking','showroom'], grove: ['pond','bird-park','park','plantation'],
        manor: ['church','cathedral','abbey','castle','ruins','school','theatre','palace'],
        stones: ['megaliths','basalt'], tower: ['windmill','turbine','lighthouse'],
        retail: ['pharmacy','post','shop','bank','cinema','cafe'],
        farm: ['orchard','hay','balloon'], tanks: ['tanks','gas-holder','reservoir'],
        warehouse: ['warehouse','yard','sawmill','arched-shed'],
        oil: ['oil-rig','pumpjack','oil-field'], quarry: ['mine','quarry','sandpit'],
        plant: ['refinery','power-plant','silos','substation'],
        solar: ['solar-field','solar-tower'],
    }
    for build, kinds in templates.items():
        for name in kinds:
            m = Model()
            if build is parking:
                build(m,name == 'showroom')
            elif len(kinds) > 1:
                build(m,name)
            else:
                build(m)
            assert name in LOTS
            m.save(name)
    return [(desc, name) for name, ids in LOTS.items() for desc in ids.split()]
