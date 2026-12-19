"""Airside structures for the native airport descriptors, CC0-1.0.

Unit footprints are transformed by the building's layout in the renderer.
Keep the centre of a parking stand clear for the engine's aircraft.
"""
from math import cos, pi, sin

SILVER = 'C1CBCA'
FRAME = '47565A'
GLASS = '375766'
WHITE = 'E6E6DC'
YELLOW = 'F4BD43'


def tower(m):
    m.box(0, .006, 0, 1, .025, 1, '969794', 'concrete')
    m.box(0, .12, 0, .72, .22, .56, 'D5CDC0', 'concrete')
    m.box(0, .175, 0, .73, .074, .57, GLASS, 'window')
    m.box(0, .24, 0, .77, .023, .60, SILVER, 'metal')
    m.rod((0,.22,0), (0,.98,0), .135, 'D4D3C9', 'concrete', 12)
    m.rod((0,.89,0), (0,.975,0), .19, FRAME, 'metal', 12)
    m.rod((0,.95,0), (0,.98,0), .255, SILVER, 'metal', 12)
    # Outward raked glass gives the cab a clear view down to the apron.
    def ring(i, h, r):
        return (r*cos(i*pi/6), h, r*sin(i*pi/6))
    for i in range(12):
        a, b = ring(i,.98,.183), ring(i,1.13,.234)
        m.poly([a,b,ring(i+1,1.13,.234),ring(i+1,.98,.183)], GLASS, 'window')
        m.rod(a,b,.007,FRAME,'metal',5)
    m.rod((0,1.128,0),(0,1.156,0),.255,'DCDDD2','metal',12)
    m.rod((0,1.14,0),(0,1.255,0),.044,FRAME,'metal')
    m.box(0,1.26,0,.24,.052,.065,WHITE,'metal')
    m.detail = True
    for i in range(12):
        m.rod(ring(i,.97,.25),ring(i,1.03,.25),.003,FRAME,'metal',4)
        m.rod(ring(i,1.03,.25),ring(i+1,1.03,.25),.003,FRAME,'metal',4)
        m.rod(ring(i,.246,.135),ring(i,.90,.135),.008,SILVER,'metal',4)
    for x in (-.15,.15):
        m.rod((x,1.15,0),(x,1.34,0),.004,FRAME,'metal',5)
        m.ellipsoid(x,1.34,0,.016,.022,.016,'FF2719','emissive',6,4)
    for i in range(-5,6):
        m.box(i*.066,.173,0,.009,.084,.58,SILVER,'metal')


def terminal(m, style):
    wide = style == 'concourse'
    classic = style in ('early','main')
    bays = 28 if wide else 10
    m.box(0,.003,0,1,.024,1,'9B9A90','concrete')
    m.box(0,.071,0,.928,.119,.701,'B7ADA1' if classic else 'BEC0BA','concrete')
    m.box(0,.086,0,.939,.062,.708,GLASS,'window')
    m.box(0,.208,0,.904,.154,.64,GLASS,'window')
    for y in (.137,.28):
        m.box(0,y,0,.951,.022,.715,WHITE,'metal')
    # Passenger drop-off canopies on both long elevations.
    for s in (-1,1):
        m.box(0,.132,s*.4,.88,.013,.177,'879598','metal')
        for i in range(9):
            x=(i-4)*.101
            m.box(x,.073,s*.46,.009,.129,.014,FRAME,'metal')
            m.box(x,.125,s*.40,.008,.009,.146,WHITE,'metal')
    if style in ('concourse','modern'):
        # Curved vaults with daylight strips and exposed steel ribs.
        count = 3 if wide else 1
        for section in range(count):
            def point(i,z):
                t = i/12
                return ((section+t)/count*.976-.488, .299+sin(pi*t)*.078, z)
            for i in range(12):
                a,b,c,d = point(i,-.399),point(i,.399),point(i+1,.399),point(i+1,-.399)
                m.poly([a,b,c,d], '708F98' if i in (5,6) else SILVER,
                       'glass' if i in (5,6) else 'roof')
                for z in (-.398,.398):
                    left,right=point(i,z),point(i+1,z)
                    m.poly([left,right,(right[0],.277,z),(left[0],.277,z)][::1 if z<0 else -1],
                           '9DB7BF','glass')
                    m.rod(left,right,.0055,WHITE,'metal',5)
            m.detail=True
            for i in range(1,12):
                m.rod(point(i,-.40),point(i,.40),.0028,WHITE,'metal',5)
            m.detail=False
    else:
        m.box(0,.3,0,.97,.031,.741,'B0A595','roof')
        if classic:
            m.box(0,.246,0,.31,.282,.734,'DBCEAD','concrete')
            m.box(0,.369,0,.318,.047,.74,GLASS,'window')
            m.box(0,.405,0,.34,.026,.758,'B1A188','roof')
        if style=='main':
            m.rod((0,.413,0),(0,.58,0),.104,'DDCEB8','concrete',8)
            m.rod((0,.529,0),(0,.596,0),.112,GLASS,'window',8)
            m.rod((0,.595,0),(0,.612,0),.14,WHITE,'metal',8)
    m.detail=True
    for i in range(bays+1):
        x=.90*(i/bays-.5)
        m.box(x,.209,0,.004,.14,.651,FRAME,'metal')
        m.box(x,.081,0,.005,.088,.716,SILVER,'metal')
    for s in (-1,1):
        m.box(0,.223,s*.326,.923,.008,.008,WHITE,'metal')
        for x in (-.345,0,.345):
            m.box(x,.060,s*.359,.083,.088,.012,GLASS,'glass')
            m.box(x,.114,s*.358,.085,.015,.011,'137C8B','paint')
            m.box(x,.124,s*.424,.046,.006,.009,'FFE9B6','emissive')
    if not classic:
        m.lettering('TERMINAL',0,.171,.334,.042,WHITE)


def stand(m, bridge):
    m.box(0,.009,0,.997,.023,.997,'93928C','concrete')
    m.box(0,.022,0,.012,.002,.83,YELLOW,'paint')
    m.box(0,.022,.11,.189,.002,.014,YELLOW,'paint')
    for s in (-1,1):
        m.box(s*.44,.022,0,.009,.002,.865,'C25741','paint')
        m.box(s*.458,.022,0,.009,.002,.865,WHITE,'paint')
    if not bridge:
        return
    m.rod((.32,.016,.392),(.32,.245,.392),.046,FRAME,'metal')
    m.box(.32,.224,.392,.17,.122,.215,SILVER,'metal')
    m.box(.32,.177,.272,.101,.115,.23,WHITE,'metal')
    m.box(.21,.178,.16,.269,.098,.107,GLASS,'window')
    m.box(.21,.228,.16,.273,.011,.117,WHITE,'metal')
    m.box(.21,.13,.16,.273,.012,.117,FRAME,'metal')
    m.box(.082,.18,.16,.068,.106,.127,'41474C','metal')
    m.detail=True
    for i in range(9):
        m.box(.108+i*.023,.177,.16,.004,.095,.112,SILVER,'metal')
    for x in (.142,.18):
        m.rod((x,.045,.162),(x,.135,.162),.008,FRAME,'metal')
        m.rod((x,.042,.125),(x,.042,.198),.021,'303436','plain',12)


AIRPORTS = {
    'Tower1930': 'airport-control-tower', 'TowerMoistboy': 'airport-control-tower',
    'BigTerminal477': 'airport-concourse', 'AirTerminal477': 'airport-midcentury',
    'ModernAirTerminal477': 'airport-modern', 'Terminal1930': 'airport-early',
    'MainTerminal1930': 'airport-main', 'AirStop': 'airport-jetway',
    'PlainAirStop': 'airport-apron', 'AirportShed1930': 'post',
}


def generate(Model):
    for model in dict.fromkeys(AIRPORTS.values()):
        if model == 'post':  # Shared with the main post office in place_assets.
            continue
        m = Model()
        name = model[len('airport-'):]
        if name == 'control-tower':
            tower(m)
        elif name in ('jetway', 'apron'):
            stand(m, name == 'jetway')
        else:
            terminal(m, name)
        m.save(model)
    return list(AIRPORTS.items())
