"""Original road vehicles in metres, with the road surface at Y=0 (CC0).

Road and rail vehicles share the curved loft, flush trim and LED primitives.
Player vehicles get their final length from the pak, ambient city traffic does not.
"""
import math

from regional_assets import loft, panel, indicator

BLACK = '202426'
GLASS = '3D5B67'
ALLOY = 'C3C7C6'
CREAM = 'EEEBDD'
LIGHT = 'FFF1CE'
RED = 'C51B16'
SCALE = .035


def shell(m, levels, low):
    """Bodywork from horizontal, radiused sections in ascending height order.

    Each belt specifies Y, half-width, rear Z, front Z, corner radius and
    the finish of the strip above it. Share normals across all corner seams.
    """
    count = 1 if low else 4
    for s in (-1, 1):
        rows = []
        for y, w, rear, front, radius, color in levels:
            points = [(0,y,front)]
            for end, z in ((1,front),(-1,rear)):
                for k in range(count+1):
                    a = k*math.pi/(count*2) if end > 0 else (count-k)*math.pi/(count*2)
                    points.append((s*(w-radius+radius*math.sin(a)),y,
                                   z-end*radius*(1-math.cos(a))))
            rows.append(points+[(0,y,rear)])
        def finish(i, j):
            c = levels[j][-1]
            return (c,'glass' if c == GLASS else 'paint')
        loft(m, rows, finish, s)
        m.poly(rows[0] if s < 0 else rows[0][::-1], BLACK)
        m.poly(rows[-1] if s > 0 else rows[-1][::-1], levels[-1][-1], 'paint')


def wheels(m, w, axles, radius, low, classic=False):
    for z in axles:
        for s in (-1,1):
            def disk(x1,x2,r,c,mat='metal',segments=12):
                m.rod((s*(w+x1),radius,z),(s*(w+x2),radius,z),r*radius,c,mat,segments)
            if low:
                # Side silhouette alone is sufficient at long range.
                panel(m,(s*(w+.028),radius,z),radius*2,radius*2,radius*.96,BLACK,'plain',s,1)
                continue
            disk(-.20,.032,1,'292A2B','plain',16)
            disk(.031,.053,.687,'8F9595' if not classic else '353A3A')
            disk(.051,.068,.505,'444A4D')
            disk(.067,.080,.262,ALLOY)
            for k in range(6):
                a = k*math.pi/3
                panel(m,(s*(w+.073),radius*(1+.377*math.cos(a)),z+.377*radius*math.sin(a)),
                      radius*.15,radius*.15,radius*.055,ALLOY,'metal',s,1)


def front_trim(m, w, z, low, tall=True, vintage=False, cab_front=None):
    y = .695 if tall else .526
    for s in (-1,1):
        panel(m,(s*w*.66,y,z+.016),.431 if tall else .331,.175 if tall else .135,
              0 if low else .053,LIGHT,'emissive')
    if low:
        return
    panel(m,(0,y,z+.015),w*.774,.368 if tall else .24,.064,BLACK,'plain')
    if vintage:
        for i in range(-5,6):
            panel(m,(i*.050,y,z+.025),.019,.284,0,ALLOY,'metal')
    else:
        for i in (-1,0,1):
            panel(m,(0,y+i*.069,z+.025),w*.65,.019,0,'929796','metal')
    m.box(0,y-.24,z-.018,1.74*w,.113,.128,'939593' if vintage else '3D4143','paint')
    m.box(0,y-.218,z+.050,.473,.123,.014,CREAM,'paint')
    if tall:
        if cab_front is not None:
            z = cab_front
            w = 1.20
        for s in (-1,1):
            m.rod((s*(w-.084),2.20,z-.39),(s*(w+.174),2.155,z-.172),.026,BLACK,'plain',6)
            m.box(s*(w+.173),2.03,z-.162,.127,.274,.083,BLACK,'paint')
            m.box(s*(w+.173),2.03,z-.211,.105,.235,.015,'818C90','metal')


def rear_trim(m, w, z, low, y=.714):
    for s in (-1,1):
        m.box(s*w*.662,y,z,.293,.113,.053,RED,'emissive')
        if not low:
            m.box(s*w*.662,y+.095,z,.293,.066,.053,'E39822','paint')
    if not low:
        m.box(0,y-.193,z,w*1.73,.117,.115,'616464','paint')
        m.box(0,y-.184,z-.065,.412,.105,.021,CREAM,'paint')


def bus(m, low, livery, style, length):
    w = 1.218
    deck = style in ('double','jumbo','jumbo-tail')
    classic = style in ('classic','vintage')
    articulated = style in ('joined','jumbo')
    tail = style in ('tail','jumbo-tail')
    rear, nose = -length/2, length/2
    front = nose-1.475 if style == 'vintage' else nose
    edge = 1.175 if deck else 1.269
    ceiling = 2.32 if deck else 2.456
    top = 4.27 if deck else (3.24 if style=='coach' else 2.947)
    paint = CREAM if classic else 'E2E6E5'
    body_start = rear+.49 if articulated else rear
    def ring(y, c, inset=0, rounding=.207, rake=0):
        return (y,w-inset,body_start+inset,front-inset-rake,rounding,c)
    sections = [ring(.34,'3D4241',.078),ring(.47,livery),ring(.962,paint),
                ring(edge-.092,livery),ring(edge,BLACK),ring(edge+.048,GLASS),
                ring(ceiling,BLACK,.007,rake=.062),ring(ceiling+.08,paint,.008,rake=.073)]
    if deck:
        sections += [ring(2.714,livery,.014,rake=.094),ring(2.824,GLASS,.020,rake=.133),
                     ring(3.85,BLACK,.036,rake=.194),ring(3.939,livery,.047,rake=.213)]
    else:
        sections.append(ring(top-.267,livery if classic else paint,.045,rake=.101))
    sections += [ring(top-.128,paint,.095,rake=.141),ring(top-.038,paint,.216,rake=.18),
                 ring(top,paint,.381,rake=.247)]
    shell(m, sections, low)
    if style == 'vintage':
        shell(m,[(.467,.735,front-.20,nose-.05,.107,livery),(.789,.736,front-.21,nose,.119,livery),
                 (1.271,.593,front-.234,nose-.108,.151,livery)],low)
    if articulated:
        m.box(0,top*.483,rear+.136,2.18,top-.51,.701,'303436')
        if not low:
            for j in range(7):
                m.box(0,top*.483,rear-.161+j*.101,2.265,top-.465,.037,'585C5D')
    if not tail:
        front_trim(m,w if style!='vintage' else .718,nose,low,True,classic,front)
        panel(m,(0,2.571,front-.065),1.51,.263,0 if low else .047,BLACK,'plain')
        if not low:
            if not classic:
                indicator(m,-.371,2.565,front-.042,'102H','FFBF45',.023)
                indicator(m,.364,2.565,front-.042,'普通','FFBF45',.021)
            else:
                panel(m,(0,2.571,front-.042),1.39,.198,0,'DAD6B8')
                indicator(m,0,2.565,front-.029,'12',BLACK,.024)
            for s in (-1,1):
                m.rod((s*.522,edge+.058,front+.028),(s*.522-.491,edge+.677,front-.017),.021,BLACK,'plain',5)
                m.rod((s*.522-.64,edge+.525,front-.016),(s*.522-.148,edge+.805,front-.016),.016,BLACK,'plain',5)
            if classic:
                m.rod((0,edge,front+.026),(0,ceiling,front-.038),.031,ALLOY)
    if not articulated:
        rear_trim(m,w,rear,low)
    front_axle = nose-(1.16 if style=='vintage' else 2.25)
    axles = [] if tail else [front_axle]
    axles += [rear+(length*.48 if tail else 2.62)]
    if style in ('coach','jumbo') or (deck and not tail):
        axles.append(rear+3.8)
    wheels(m,w,axles,.466,low,classic)
    if low:
        return
    for s in (-1,1):
        for h,y in [(ceiling-edge,edge)] + ([(1.017,2.827)] if deck else []):
            first, last = body_start+.53, front-.416
            count = max(3,round((last-first)/(1.086 if classic else 1.454)))
            for j in range(count+1):
                z = first+(last-first)*j/count
                panel(m,(s*(w+.009 if y<2 else w-.009),y+h/2,z),.072,h+.027,0,BLACK,'paint',s)
            if classic:
                panel(m,(s*(w+.012),ceiling-.238,(first+last)/2),last-first,.028,0,ALLOY,'metal',s)
        sliding = s == -1 and getattr(m, 'sliding', False)
        if sliding:
            # Keep the trim flush with the leaves, with no fixed edges across the opening.
            panel(m,(s*(w+.023),1.041,(front+body_start)/2),front-body_start-.58,.029,0,ALLOY,'metal',s)
        else:
            m.box(s*(w+.006),1.041,(front+body_start)/2,.034,.029,front-body_start-.58,ALLOY,'metal')
        if not tail:
            for i in range(4):
                panel(m,(s*(w+.010),.587+i*.069,body_start+.974),1.115,.035,0,'3F4547','plain',s)
        if s == -1:
            # Two flush door leaves, with thresholds below the wheel centres.
            for door in ([body_start+.886] if tail else [front-1.024, (body_start+front)*.5]):
                if sliding:
                    m.passenger_door(s, door, 1.045, .377, 2.339, w+.012)
                panel(m,(-w-.014,1.358,door),1.115,2.037,.072,BLACK,'paint',s)
                for dz in (-.269,.269):
                    panel(m,(-w-.024,1.451,door+dz),.444,1.584,.034,GLASS,'glass',s)
                m.box(-w, .344,door,.111,.066,1.19,ALLOY,'metal')
        for z in axles:
            panel(m,(s*(w+.011),1.035,z),.142,.071,.027,'D6802A','paint',s)
    if not classic:
        m.box(0,top+.052,0,1.464,.143,2.433,'CFD2D0','paint')
        for z in (-.596,.596):
            m.rod((0,top+.11,z),(0,top+.137,z),.448,'686F71','metal',14)
            for i in range(-3,4):
                m.box(i*.102,top+.145,z,.034,.023,.611,'AAAEAD','metal')
    else:
        for s in (-1,1):
            m.rod((s*.623,top+.074,rear+1),(s*.623,top+.074,front-1),.024,'838989')
            for z in (rear+1,(rear+front)/2,front-1):
                m.rod((s*.623,top,z),(s*.623,top+.074,z),.027,'888E8D')


def truck(m, low, cargo, trailer=False):
    w = 1.20
    tractor = cargo in ('tractor','longnose')
    nose = 3.313 if tractor else 5.30
    rear = -nose
    start = nose-.56 if trailer else nose-2.58
    z, length = (rear+start)*.5, start-rear
    cab = {'tanker':'C2C9CD','box':'48778E','mail':'D8A136','logs':'365D45',
           'steel':'8A5842','tractor':'F1EEE5','longnose':'A03123','waste':'479061'}.get(cargo,'C27231')
    m.box(0,.774,0,1.951,.458,2*nose-.486,'373B3B','metal')
    if not trailer:
        front = nose-1.239 if cargo=='longnose' else nose
        back = front-2.27
        shell(m,[(.431,1.104,back,front-.051,.135,'5F6262'),
                 (.679,w,back,front,.114,cab),(1.74,w,back,front,.119,BLACK),
                 (1.793,w,back,front,.119,GLASS),(2.66,w-.034,back,front-.18,.183,cab),
                 (2.91,w-.118,back+.035,front-.245,.214,cab),
                 (3.046,w-.284,back+.108,front-.399,.281,cab)],low)
        if cargo == 'longnose':
            shell(m,[(.448,.781,front-.151,nose,.137,cab),
                     (1.501,.686,front-.169,nose-.117,.168,cab)],low)
        if not low:
            for s in (-1,1):
                m.box(s*(w-.011),2.229,back+.341,.043,.901,.436,cab,'paint')
                m.box(s*(w-.022),.56,back+.358,.142,.117,.487,ALLOY,'metal')
                m.box(s*w,1.401,back+.728,.035,.073,.24,BLACK,'paint')
                m.rod((s*.905,.806,back-.25),(s*.905,3.02,back-.25),.081,'8F908E')
                m.box(s*w*.761,.631,back-.931,.597,.604,1.302,'767E80','metal')
            panel(m,(0,1.357,front+.021),1.365,.553,.036,BLACK,'plain')
            for j in range(4):
                panel(m,(0,1.204+.109*j,front+.032),1.272,.044,0,ALLOY,'metal')
        front_trim(m,w,nose,low,cab_front=front)
    axles = [rear+1.30,rear+2.537]
    if not trailer:
        axles.append(nose-1.156)
    wheels(m,w,axles,.509,low)
    rear_trim(m,w,rear,low)
    if tractor:
        m.rod((0,.965,rear+1.903),(0,1.216,rear+1.903),.628,'484C4B','metal',8)
        return
    m.box(0,1.061,z,2.461,.168,length,'686B69','metal')
    if cargo == 'tanker':
        m.rod((0,2.13,rear+.204),(0,2.13,start-.203),1.097,'B1B9BC','metal',10 if low else 22)
        if not low:
            for dz in (-.403,0,.403):
                mid = z+length*dz
                m.rod((0,2.13,mid-.067),(0,2.13,mid+.067),1.114,'AE452E','paint',20)
                m.rod((0,3.17,mid),(0,3.29,mid),.253,'686F72','metal',12)
            m.box(0,3.202,z,.392,.104,length-.39,'797E7F','metal')
    elif cargo in ('logs','steel'):
        for s in (-1,1):
            for fraction in (-.414,-.15,.15,.414):
                m.box(s*1.147,1.975,z+length*fraction,.10,1.762,.108,'585F62','metal')
        # Empty stake beds can carry different loads without displaying a
        # permanent stack of cargo when the player runs an empty service.
        if cargo=='steel':
            m.box(0,1.371,z,2.251,.464,length-.086,'6D7F85','metal')
    elif cargo in ('dump','waste'):
        tint = '568570' if cargo=='waste' else 'BA7937'
        for s in (-1,1):
            m.box(s*1.153,1.89,z,.141,1.466,length,tint,'paint')
            m.box(0,1.89,z+s*(length*.5-.08),2.28,1.466,.135,tint,'paint')
            if not low:
                for i in range(8):
                    m.box(s*1.237,1.888,z+length*(i-3.5)/8,.079,1.375,.105,'78705D','metal')
                m.box(s*1.19,2.609,z,.18,.088,length,'6E726E','metal')
        if cargo == 'waste':
            m.box(0,2.633,z,2.34,.166,length,'687F71','paint')
    else:
        tint = 'E3B336' if cargo=='mail' else 'DDE1DD'
        m.box(0,2.32,z,2.447,2.386,length,tint,'paint')
        if not low:
            for s in (-1,1):
                for y in (1.27,3.432):
                    m.box(s*1.223,y,z,.042,.099,length,'8B9494','metal')
                for i in range(15):
                    m.box(s*1.229,2.32,z+(i-7)*length/15,.032,2.068,.036,'C6C5BC','metal')
                m.box(s*1.231,1.712,z,.056,.167,length,cab,'paint')
                m.box(s*.366,2.30,rear-.057,.038,2.243,.06,'686D6C','metal')
            m.box(0,2.305,rear-.036,.031,2.361,.045,'616863','metal')


def car(m, low, kind, color):
    w = .908
    classic = kind == 'veteran'
    pickup = kind == 'pickup'
    ambulance = kind == 'ambulance'
    short = kind == 'roadster'
    top = 2.316 if ambulance else 1.975 if classic else 1.679 if pickup else 1.212 if short else 1.475
    rear, nose = (-2.618,2.618) if pickup or ambulance else (-2.183,2.183)
    back = -.584 if pickup else rear+.064 if ambulance else rear+.664
    sill = .955 if pickup or classic or ambulance else .752
    shell(m,[(.233,w-.114,rear+.079,nose-.151,.167,'343939'),
             (.368,w-.024,rear+.008,nose,.141,color),
             (sill-.123,w,rear,nose-.061,.193,color),
             (sill,w-.051,rear+.065,nose-.213,.215,color),
             (sill+.033,w-.064,back,1.134,.169,GLASS),
             (top-.124,w-.136,back+(.063 if classic or ambulance else .463),
              .946 if classic else .676 if ambulance else .441,.183,color),
             (top-.034,w-.218,back+(.152 if classic or ambulance else .566),
              .827 if classic else .621 if ambulance else .339,.201,color),
             (top,w-.348,back+(.28 if classic or ambulance else .670),
              .712 if classic else .531 if ambulance else .202,.14,color)],low)
    if ambulance:
        m.box(0,1.55,-1.32,1.897,1.631,2.58,'F2F2EF','paint')
        m.box(0,2.39,.326,1.13,.137,.18,'2A78CA','emissive')
        for s in (-1,1):
            m.box(s*.949,1.024,-1.32,.022,.194,2.534,RED,'paint')
            if not low:
                m.box(s*.96,1.71,-1.48,.021,.417,.564,'338476','paint')
                m.box(s*.984,1.71,-1.48,.013,.092,.314,CREAM,'paint')
                m.box(s*.984,1.71,-1.48,.013,.315,.092,CREAM,'paint')
    if pickup:
        m.box(0,.981,-1.581,1.524,.112,1.797,'343838')
        for s in (-1,1):
            m.box(s*.804,1.02,-1.566,.123,.202,1.836,color,'paint')
        m.box(0,1.032,-2.481,1.731,.183,.135,color,'paint')
    if classic:
        m.box(0,.801,1.57,1.034,.754,1.123,color,'paint')
        m.box(0,top-.031,-.102,1.689,.11,2.492,'252622','plain')
        m.box(0,.885,2.147,.738,.54,.091,'4C4C42','metal')
    front_trim(m,w,nose-.063,low,False,classic)
    rear_trim(m,w,rear,low,.561)
    wheels(m,w,[rear+.869,nose-.835],.361 if classic else .316,low,classic)
    if not low:
        for s in (-1,1):
            if not short and not ambulance and not pickup:
                m.rod((s*.848,sill,-.14),(s*.778,top-.074,-.14),.044,BLACK,'paint',6)
            m.rod((s*.862,sill,.83),(s*.990,sill+.146,.771),.029,color,'paint',5)
            m.ellipsoid(s*1.019,sill+.16,.756,.208,.126,.117,color,'paint',7,4)
            m.box(s*w,sill-.125,.106,.027,.037,.174,ALLOY,'metal')
            m.box(s*w,.366,0,.036,.046,1.807,'686967','metal')


def motorbike(m, low):
    for z in (-.71,.71):
        m.rod((-.078,.32,z),(.078,.32,z),.32,'262626','plain',8 if low else 14)
        if not low:
            m.rod((-.097,.32,z),(.097,.32,z),.212,'777C7D','metal',10)
    m.box(0,.592,-.06,.398,.483,.941,'30363A','metal')
    m.ellipsoid(0,.784,.157,.507,.353,.675,'9B392C','paint',8,4)
    m.rod((0,.314,.71),(0,.988,.433),.071,ALLOY,'metal',6)
    m.rod((0,.788,-.231),(0,1.242,.055),.184,'54595A','plain',6)
    m.ellipsoid(0,1.437,.115,.273,.296,.28,'CACAC1','paint',8,4)
    if not low:
        for s in (-1,1):
            m.rod((s*.142,1.119,.04),(s*.343,.963,.481),.061,'515655','plain',5)
            m.rod((s*.18,.792,-.235),(s*.229,.622,.117),.072,'353944','plain',5)
            m.rod((s*.229,.622,.117),(s*.254,.293,-.035),.064,'353944','plain',5)
        m.rod((-.356,.959,.457),(.356,.959,.457),.027,BLACK)
        m.rod((0,.896,.423),(0,.896,.618),.116,LIGHT,'emissive',8)


def generate(Model, *, sliding_only=None):
    mappings = []
    def make(name, keys, draw, *args, scale=SCALE):
        if sliding_only is not None and name not in sliding_only:
            return
        mesh = Model()
        for low in (False, True):
            part = Model()
            part.sliding = sliding_only is not None and not low
            draw(part, low, *args)
            if part.sliding:
                mesh.transform_doors(part, scale)
            mesh.faces.extend(([(x*scale,y*scale,z*scale) for x,y,z in pts],
                               color,material,normals,-1 if low else 1)
                              for pts,color,material,normals,_ in part.faces)
        mesh.save(name)
        mappings.extend((key,name) for key in keys.split())
    for name, keys, paint, style, length in [
            ('bus','Bus','1E737C','city',12.1),
            ('bus-city','Buessig','9B3F34','classic',10.5),
            ('bus-express','Doubledeck_city_bus','A22D24','double',12.4),
            ('bus-vintage','T21_bus DaimlerStoll','355B49','vintage',9.5),
            ('bus-coach','setra_S10 BuessingLinie','496F9A','coach',12),
            ('bus-mini','Serj-Mini','809748','city',8.6),
            ('bus-articulated','Gelenkbus_Front','2E6A8E','joined',10.75),
            ('bus-tail','Gelenkbus_Ende','2E6A8E','tail',6.98),
            ('bus-jumbo','JumboCruiser','354C69','jumbo',14.72),
            ('bus-jumbo-tail','JumboCruiserBack1 JumboCruiserBack2','354C69','jumbo-tail',5.6),
            ('bus-orange','@citycar-orange_bus','D87425','city',10.6)]:
        make(name,keys,bus,paint,style,length)
    for kind, powered, trailers in [
            ('box','Buchtransporter Papiertransporter Kunststofftransporter',
             'Buchanhaenger Buchtrailer Buchtrailer2 Papieranhaenger Kunststofanhaenger TIRpaper TIRPlastikContainer TIRMoebelContainer'),
            ('mail','HVPosttransporter Posttransporter','Mailtrailer'),
            ('tanker','SMPoiltruck Tanklastzug','Cementtrailer Oelanhaenger Oiltrailer TIROelContainer'),
            ('waste','GarbageTruck Deponielaster Deponielaster2',''),
            ('dump','Kohletransporter Erztransporter Heavy_ore_truck Sandtransporter Stonetransporter',
             'Kohleanhaenger Erzanhaenger Erztrailer Sandanhaenger Stoneanhaenger'),
            ('logs','Holztransporter Brettertransporter','Holzanhaenger Holztrailer Bretteranhaenger'),
            ('steel','Stahltransporter Autotransporter','Stahlanhaenger TIRsteel Autotrailer Autotransportanhaenger'),
            ('tractor','RenaultTH5 VolvoFH12 HJMAvia',''),
            ('longnose','FordZugmaschine Mack_Truck_01','')]:
        make('truck' if kind=='box' else 'truck-'+kind,powered,truck,kind)
        if trailers:
            make('trailer-'+kind,trailers,truck,kind,True)
    make('car','',car,'saloon','607688')
    make('car-green','@citycar-green_car',car,'saloon','33604C')
    make('car-yellow','@citycar-yellow_car',car,'saloon','E0AE2D')
    make('car-veteran','@citycar-FordT',car,'veteran','343834')
    make('car-pickup','@citycar-Pickup',car,'pickup','734136')
    make('car-roadster','@citycar-Roadster',car,'roadster','962D20')
    make('car-ambulance','@citycar-Ambulanz',car,'ambulance','F1F1ED')
    make('motorbike','@citycar-Motorrad',motorbike)
    for index, person in enumerate(PEOPLE):
        make('person' if index == 0 else f'person-{index}','',pedestrian,index,scale=.04*person[0]/1.77)
    return mappings


# Height, shoulder width factor, jacket, trousers, hair, skin, cut, outfit.
PEOPLE = (
    (1.78, 1.00,'344150','323C49','282323','D9A688','short','suit'),
    (1.64,  .92,'B07A5A','444149','362D29','B67B52','long', 'coat'),
    (1.72, 1.05,'546E75','444F60','292629','E1AE8D','cap',  'pack'),
    (1.83,  .98,'DEDCD4','51483F','594038','A46C48','short','shirt'),
    (1.60,  .90,'995256','4E5661','292426','ECC19C','bun',  'scarf'),
    (1.69, 1.08,'737956','4A433D','ACA49B','C48D6F','crop', 'coat'),
    (1.86, 1.00,'894632','3D4C56','251D1E','84503B','crop', 'pack'),
    (1.68,  .94,'ECE5D9','565F6A','5E4236','DBA783','bob',  'jacket')
)


def pedestrian(m, low, index):
    _, build, jacket, trousers, hair, skin, haircut, outfit = PEOPLE[index]
    # Heights below refer to a 1.77 m adult and are rescaled when saved.
    # Rings are (Y, centre X, centre Z, transverse radius, sagittal radius).
    def form(rows, color, n=9):
        count = 5 if low else n
        rings = [[(x+rx*math.sin(i*math.tau/count),y,z+rz*math.cos(i*math.tau/count))
                  for i in range(count+1)] for y,x,z,rx,rz in rows]
        loft(m,rings,lambda i,j: (color,'plain'))
        m.poly(rings[0][:-1][::-1],color)
        m.poly(rings[-1][:-1],color)
    coat = outfit == 'coat'
    half = .185*build
    swing = (.146,.11,-.206,.168,-.131,-.102,.172,.123)[index]
    sole = '28292A' if outfit in ('suit','coat') else 'D4CDC1'
    for side in (-1,1):
        dz = swing*side
        ankle = side*.089
        foot = .023 if dz<0 else 0
        knee = dz*.53+.041
        leg = [(.086+foot,ankle,dz,.059,.068),
               (.468,side*.086,knee,.066,.070),(.945,side*.086,0,.091,.106)]
        if not low:
            leg[1:1] = [(.151,ankle,dz,.058,.072),(.318,ankle,dz*.72,.071,.074)]
            leg.insert(-1,(.72,side*.091,dz*.296,.089,.097))
            form([(foot,ankle,dz+.05,.058,.129),
                  (foot+.025,ankle,dz+.05,.062,.136)],sole,8)
        form(leg,trousers)
        form([(foot+(.019 if not low else 0),ankle,dz+.05,.061,.135),
              (foot+.12,ankle,dz+.004,.052,.072)],'3B3633' if coat else '343538',8)
        shoulder = side*(half+.015)
        wrist = side*(half+.088)
        elbow = side*(half+.077)
        cuff = .91 if outfit!='shirt' else 1.168
        arm = [(cuff,wrist,.062-dz*.73,.049,.049),
               (1.148,elbow,-.015-dz*.51,.052,.056),
               (1.399,shoulder,.020,.067,.077),
               (1.46,shoulder*.941,.018,.047,.05)]
        if outfit=='shirt':
            arm[1] = (1.228,elbow,-.013-dz*.45,.060,.071)
            arm[0] = (1.158,elbow,-.015-dz*.51,.062,.063)
            form([(.904,wrist,.062-dz*.73,.032,.038),
                  (1.171,elbow,-.015-dz*.51,.044,.047)],skin,7)
        form(arm if not low else [arm[0],arm[2]],jacket,8)
        if not low:
            m.ellipsoid(wrist,.851,.076-dz*.73,.068,.149,.087,skin,'plain',8,5)
            m.ellipsoid(wrist-side*.017,.86,.116-dz*.73,.036,.064,.035,skin,'plain',6,4)
            if outfit == 'suit':
                m.rod((wrist,.892,.062-dz*.73),(wrist,.914,.062-dz*.73),.045,'EDE7DC','plain')
    torso = [(.70 if coat else .867,0,-.015,half+.024 if coat else half,.141),
             (1.096,0,.006,half-.012,.108),
             (1.334,0,.017,half+.008,.128),
             (1.429,0,.018,half+.018,.108),
             (1.486,0,.022,.092,.082)]
    form(torso if not low else [torso[0],torso[3],torso[4]],jacket,12)
    form([(1.449,0,.021,.068,.069),(1.558,0,.044,.058,.063)],skin)
    # A projecting chin, brow and cranium define the face even in silhouette.
    face = [(1.515,0,.087,.042,.047),(1.555,0,.064,.074,.091),
            (1.616,0,.057,.084,.105),(1.693,0,.053,.084,.101),
            (1.746,0,.044,.052,.057)]
    form(face if not low else [face[0],face[2],face[4]],skin,12)
    hairline = {'long':1.33,'bob':1.48,'crop':1.57,'short':1.536,'bun':1.53,'cap':1.55}[haircut]
    form([(hairline,0,-.048,.098 if haircut=='long' else .072,.048),
          (1.642,0,-.008,.093,.066),(1.703,0,.044,.098,.119),
          (1.747,0,.045,.078,.097),(1.771,0,.046,.033,.052)],hair,12)
    if low:
        return
    if haircut == 'cap':
        m.ellipsoid(0,1.722,.045,.204,.118,.23,'264054','plain',10,5)
        m.ellipsoid(0,1.70,.154,.195,.024,.159,'284459','plain',9,4)
    elif haircut == 'bun':
        m.ellipsoid(0,1.695,-.071,.132,.129,.149,hair,'plain',9,5)
    elif haircut in ('long','bob'):
        for s in (-1,1):
            form([(hairline,s*.098,.018,.031,.056),(1.63,s*.085,.054,.025,.081),
                  (1.717,s*.067,.068,.029,.072)],hair,7)
    for s in (-1,1):
        m.ellipsoid(s*.082,1.602,.042,.027,.061,.037,skin,'plain',7,4)
        m.ellipsoid(s*.034,1.637,.15,.028,.009,.011,'4B3B35','plain',6,4)
        m.rod((s*.019,1.654,.156),(s*.054,1.653,.137),.004,hair,'plain',5)
    m.ellipsoid(0,1.609,.159,.029,.047,.033,skin,'plain',7,4)
    m.ellipsoid(0,1.568,.154,.046,.009,.008,'92594C','plain',6,4)
    if outfit in ('suit','shirt'):
        m.poly(((0,1.252,.148),(.082,1.475,.118),(-.082,1.475,.118)),'EDE8DE')
        m.poly(((-.019,1.303,.157),(.019,1.303,.157),(.012,1.461,.126),(-.012,1.461,.126)),'803A34')
        for s in (-1,1):
            m.rod((s*.082,1.47,.112),(0,1.248,.145),.009,'58636A','plain',5)
    if outfit in ('coat','scarf'):
        m.ellipsoid(0,1.478,.006,.257,.115,.234,'BAA57D','plain',10,5)
        m.box(.075,1.311,.152,.078,.31,.021,'AE936B')
    if outfit == 'pack':
        form([(1.013,0,-.167,.124,.073),(1.081,0,-.176,.169,.102),
              (1.355,0,-.147,.141,.085),(1.412,0,-.14,.094,.066)],'36393D')
        for s in (-1,1):
            m.rod((s*.127,1.461,-.111),(s*.126,1.464,.118),.022,'35383A','plain',6)
            m.rod((s*.126,1.464,.118),(s*.162,1.113,.082),.022,'35383A','plain',6)
    elif outfit not in ('suit','shirt'):
        for y,z in ((1.096,.119),(1.207,.136),(1.299,.144)):
            m.ellipsoid(0,y,z,.022,.022,.014,'564842','plain',6,4)
