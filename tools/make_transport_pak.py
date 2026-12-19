#!/usr/bin/env python3
"""Build CC0 gameplay definitions absent from pak64, with OBJ-derived UI thumbnails.

Uses upstream makeobj: the result is a normal, save-compatible Simutrans pak.
The RGB PNG writer and tiny orthographic rasterizer need only Python's stdlib.
"""
from pathlib import Path
import math
import struct
import subprocess
import zlib

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'assets/pak/transport'
OUT.mkdir(parents=True, exist_ok=True)
images = {}


def japanese_entries(path, base=False):
    # Legacy Simutrans translation files start with a section sign and use
    # alternating key/value lines. Only the base file has a language name.
    lines = iter(path.read_text('utf-8-sig').lstrip('§').splitlines())
    if base:
        next(lines)
    return {key: next(lines) for key in lines if key and not key.startswith('#')}


def write_otrp_translations():
    """Include upstream translations absent from both the engine and pak64."""
    texts = ROOT / 'assets/pak/text'
    sim = ROOT / 'engine/simutrans'
    existing = set(japanese_entries(sim/'text/ja.tab', base=True))
    existing.update(japanese_entries(sim/'pak/text/ja.tab'))
    existing.update(japanese_entries(texts/'ja_s3d.tab'))
    otrp = japanese_entries(ROOT/'engine/documentation/ja.OTRP.tab')
    output = ['§# Generated from engine/documentation/ja.OTRP.tab']
    for key, value in otrp.items():
        if key not in existing:
            output.extend((key, value))
    (texts/'ja_otrp.tab').write_text('\n'.join(output)+'\n', encoding='utf-8')


def write_png(name, pixels, width=64, height=64):
    raw = b''.join(b'\0'+bytes(v for rgb in pixels[y*width:(y+1)*width] for v in rgb)
                   for y in range(height))
    def chunk(kind, data):
        return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    png = b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',width,height,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b'')
    (OUT/(name+'.png')).write_bytes(png)
    if width == height == 64:
        images[name] = pixels


def toolbar_icon(name, source, badge):
    # makeobj preserves image offsets: icons must occupy the TOP LEFT 32x32
    # of a PAK64 cell, unlike world sprites whose baseline is near its bottom.
    transparent = [231,255,255]
    src = images[source]
    visible = [(i%64,i//64) for i,c in enumerate(src) if c!=transparent]
    x0=min(x for x,y in visible); x1=max(x for x,y in visible)+1
    y0=min(y for x,y in visible); y1=max(y for x,y in visible)+1
    scale=min(25/(x1-x0),24/(y1-y0)); w=max(1,int((x1-x0)*scale)); h=max(1,int((y1-y0)*scale))
    pixels=[transparent[:] for _ in range(4096)]
    for y in range(32):
        for x in range(32):
            v=225 if x==0 or y==0 else 113 if x==31 or y==31 else 175+(31-y)//3
            pixels[y*64+x]=[v,v+3,v+3]
    for y in range(h):
        for x in range(w):
            c=src[(y0+int(y/scale))*64+x0+int(x/scale)]
            if c!=transparent:pixels[(3+y)*64+(32-w)//2+x]=c
    glyphs={'W':['101','101','111','111','101'],'E':['111','100','110','100','111'],
            'B':['110','101','110','101','110'],'T':['111','010','010','010','010'],
            'P':['110','101','110','100','100'],'S':['111','100','111','001','111'],
            'C':['111','100','100','100','111']}
    if badge in glyphs:
        for y in range(7):
            for x in range(5):pixels[(24+y)*64+25+x]=[32,59,72]
        for y,row in enumerate(glyphs[badge]):
            for x,c in enumerate(row):
                if c=='1':pixels[(25+y)*64+26+x]=[245,239,194]
    write_png(name,pixels)


def thumbnail(name, model):
    points, faces = [], []
    for line in (ROOT / 'assets/pak3d/starter' / (model + '.obj')).read_text().splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == 'v':
            points.append(tuple(map(float, parts[1:])))
        if parts[0] == 'f':
            ids = [int(i.split("/")[0]) - 1 for i in parts[1:]]
            faces += [(ids[0], ids[i], ids[i+1]) for i in range(1, len(ids)-1)]
    projected = [(32+(p[0]-p[2])*24, 49+(p[0]+p[2])*12-p[1]*30, p[0]+p[2]+p[1]*2) for p in points]
    pixels = [[231,255,255] for _ in range(64*64)]  # native transparent palette key
    depths = [-math.inf] * (64*64)
    for ids in faces:
        a,b,c = [projected[i] for i in ids]
        area = (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
        if abs(area) < 1e-6:
            continue
        for y in range(max(0,int(min(a[1],b[1],c[1]))), min(64,math.ceil(max(a[1],b[1],c[1])))):
            for x in range(max(0,int(min(a[0],b[0],c[0]))), min(64,math.ceil(max(a[0],b[0],c[0])))):
                u = ((x+.5-a[0])*(c[1]-a[1])-(y+.5-a[1])*(c[0]-a[0]))/area
                v = ((b[0]-a[0])*(y+.5-a[1])-(b[1]-a[1])*(x+.5-a[0]))/area
                if u < 0 or v < 0 or u+v > 1:
                    continue
                d = a[2]*(1-u-v)+b[2]*u+c[2]*v
                index = y*64+x
                if d > depths[index]:
                    depths[index] = d
                    pixels[index] = [min(255,int(n*245)) for n in points[ids[0]][3:6]]
    write_png(name,pixels)


def menu_icon(name, drawing, catalogue=False):
    """A 12x12 pictogram on a native 32px toolbar button in a 64px pak cell."""
    colors = {'#': [42,54,63], 'w': [245,245,232], 'a': [145,92,60],
              'r': [196,62,36], 'g': [63,123,82], 'y': [255,198,68],
              'b': [51,99,153], 'c': [112,181,203]}
    pixels = [[231,255,255] for _ in range(64*64)]
    for y in range(32):
        for x in range(32):
            grey = 225 if x==0 or y==0 else 113 if x==31 or y==31 else 175+(31-y)//3
            pixels[y*64+x] = [grey,grey+3,grey+3]
    for y, row in enumerate(drawing.split()):
        assert y < 12 and len(row) == 12, (name, row)
        for x, c in enumerate(row):
            if c != '.':
                for dy in (0,1):
                    i = (4+2*y+dy)*64+4+2*x
                    pixels[i:i+2] = [colors[c]]*2
    if catalogue:
        for y in range(18,30):
            for x in range(17,30):
                line = y in (21,24,27) and (x==19 or 22<=x<=27)
                pixels[y*64+x] = colors['#' if line or x in (17,29) or y in (18,29) else 'w']
    write_png(name,pixels)
    objects.append({'obj':'menu','name':name,'copyright':'Simutrans 3D / CC0',
                    'image[0]':name+'.0.0'})


def stop_symbol(name, tint, rows):
    # Optional in pak64, used by the OTRP departure board and depot picker.
    pixels = [(231,255,255)] * 4096
    palette = {'#': (41,56,64), 'w': (235,239,233), 'c': tint, 'y': (255,221,121)}
    for y,row in enumerate(rows.split()):
        assert len(row)==14 and y<14
        for x,colour in enumerate(row):
            if colour!='.':
                pixels[y*64+x]=palette[colour]
    write_png(name,pixels)
    objects.append({'obj':'symbol','name':name,'copyright':'Simutrans 3D / CC0',
                    'image[0]':name+'.0.0'})


objects = []
stop_symbol('MaglevStop', (60,151,182), """
...########... ..#wwwwwwww#.. .#cccccccccc#. .#c########c#.
.#c########c#. .#wwwwwwwwww#. .#ccyccccycc#. ..#cccccccc#..
..##########.. .............. .############. ......##......
......##...... ....######....
""")
stop_symbol('NarrowgaugeStop', (185,78,46), """
...########... ..#cccccccc#.. ..#wwwwwwww#.. ..#w##ww##w#..
..#w##ww##w#.. ..#w##ww##w#.. ..#cccccccc#.. ..#yccccccy#..
..##########.. ....#....#.... ...########... ...#......#...
..##########.. ..#........#..
""")
# Named skins leave pak64's built-in icon tables and cursor numbers untouched.
menu_icon('S3DMenuTrack', """
    ....#..#.... ...a#aa#a... ....#..#.... ..a#aaaa#a..
    ...#....#... .aa#aaaa#aa. ..#......#.. aa#aaaaaa#aa
    .#........#. a#aaaaaaaa#a #..........# ............
""", True)
menu_icon('S3DMenuWires', """
    .##......... .##########. .##..#..##.. .##.#...#...
    .###...###.. .##.....#... .##.....#... .##...#####.
    .##......... .##......... .##......... ####........
""", True)
menu_icon('S3DMenuStop', """
    ....####.... ...#wwww#... ..#ww#www#.. .#www##www#.
    #bbbbbbbbbb# .#wwwwwwww#. .#w###wwcw#. .#w#c#wwcw#.
    .#w#c#wwww#. .#w#c#wwww#. ############ ............
""", True)
menu_icon('S3DMenuSignal', """
    .####....... #rrrr#...... #rrrr#...... ######......
    #gggg#...... #gggg#...... .####....... ..##........
    ..##........ ..##........ ..##........ ######......
""", True)
menu_icon('S3DMenuRoute', """
    ........###. .......#rrr# .......#rwr# .......#rrr#
    ...#####.##. ..##........ ..######.... .......##...
    .###...##... #ggg####.... #gwg#....... .###........
""")
menu_icon('S3DMenuMapPNG', """
    ###########. #gggwgcccc#. #ggwwwwccc#. #cgwwgwwcc#.
    #ccwgggwww#. #ccwwggggg#. #cccwwgw##w. #ccccwww##w.
    ######w####w ......w####w .......w##w. ........ww..
""")
menu_icon('S3DMenuPrevious', """
    ........###. .......#yyy# .......#yyy# ...#....###.
    ..##........ .###...bbbb. #######bbbb# .###..#bbbb#
    ..##..#bbbb# ...#..#bbbb# ......###### ............
""")
menu_icon('S3DMenuScript', """
    .#########.. .#wwwwwww##. .#wwwwwww##. .#wwwwbwww#.
    .#wbwwbwbw#. .#bwwbwwwb#. .#wbwbwwbw#. .#wwbwwwww#.
    .#wwwwwwww#. .#wwwwwwww#. .##########. ............
""")
menu_icon('S3DMenuScenery', """
    ........g... .......ggg.. ......ggggg. .......ggg..
    ......ggggg. ..###ggggggg .#www#..a... #wwwwc#.a...
    #wwccc#.a... #######gaagg .gggggggggg. ............
""")
menu_icon('S3DMenuSpeed', """
    ....####.... ..##wwww##.. .#wwwwwwww#. .#www#wwww#.
    #wwww#wwwww# #wwww#wwwww# #wwww####ww# #wwwwwwwwww#
    .#wwwwwwww#. .#wwwwwwww#. ..##wwww##.. ....####....
""")


def add(obj, name, image, **values):
    badge={'way':'E' if values.get('system_type') else 'W','bridge':'B','tunnel':'T','way-object':'P','roadsign':'C' if values.get('free_route') else 'S'}.get(obj,'')
    toolbar_icon(name+'_icon',image,badge)
    data = dict(obj=obj, name=name, copyright='Simutrans 3D / CC0', intro_year=1900,
                icon=name+'_icon.0.0', cursor=image+'.0.0', **values)
    objects.append(data)
    return data


ribis = ['-','n','e','ne','s','ns','se','nse','w','nw','ew','new','sw','nsw','sew','nsew']

# Base colours and lane treatments follow roadStyle() in graphics3d/streets.h.
# Costs use the same units as pak64's gravel (4000/200) and asphalt (10000/800).
# Keep the stock city and intercity road descriptors and their timeline intact.
# Design, km/h, introduction, construction, maintenance, load, surface colour.
roads = [
    ('Garden',    60, 1945, 8500, 520, 100, (85, 86, 83)),
    ('Brick',     30, 1870, 5000, 240,  40, (160, 97, 72)),
    ('Concrete',  80, 1950, 8500, 600, 100, (151, 149, 137)),
    ('Express',  120, 1963, 9800, 760, 100, (52, 54, 56)),
    ('Local',     40, 1936, 5500, 250,  40, (99, 100, 99)),
    ('Coast',     70, 1955, 8800, 680, 100, (84, 89, 96)),
]
clear = (231, 255, 255)
paint = (236, 230, 211)
amber = (238, 170, 68)


def road_colour(kind, base, distance, along, u, v, junction=False):
    """Sample lane paint, paving and shoulders in road coordinates."""
    d = distance
    if d > .69:
        return (86, 82, 73)
    if d > .53:
        if kind == 'Garden' and d > .61:
            return (102, 137, 68)
        if kind == 'Coast' and d > .62:
            return (66, 118, 132) if d > .65 else (161, 202, 201)
        if kind == 'Express':
            return (188, 193, 190) if .60 < d < .66 else (105, 103, 95)
        if kind == 'Concrete':
            return (140, 125, 101)
        if d < .58:
            return paint
        return (194, 174, 138) if kind == 'Brick' else (170, 166, 154)
    if kind == 'Brick':
        row = math.floor(v * 6)
        column = u * 3 + (row % 2) * .5
        if v * 6 % 1 < .23 or column % 1 < .13:
            return (117, 67, 48)
        shade = (row * 13 + math.floor(column) * 7) % 31 - 12
    else:
        shade = (int(u * 79) ^ int(v * 113)) % 12 - 6
        if kind == 'Concrete' and along % .5 < .06:
            shade -= 39
        if not junction:
            if kind == 'Local':
                if .33 < d < .39:
                    return paint
                if .39 <= d < .51:
                    return (77, 135, 100)
            elif .425 < d < .486:
                return paint
            elif kind == 'Express' and .029 < d < .09:
                return amber
            elif kind == 'Coast' and d < .049:
                return amber
            elif kind in ('Concrete', 'Garden') and d < .053 and .11 < along % .5 < .41:
                return paint
        elif kind in ('Garden', 'Coast') and .68 < along < .87 and d % .15 < .08:
            return paint
    return tuple(c + shade for c in base)


def street_tree(pixels, x, y):
    """Small sunlit crown, shaded trunk and planting pit."""
    colours = {'g': (45, 86, 45), 't': (92, 65, 38), 'm': (84, 136, 52),
               'h': (163, 193, 79), 's': (58, 72, 51)}
    for j, row in enumerate(('..hmm..', '.hhmmm.', 'hhmmmmg', 'hmmmggg', 'mmgmmgg',
                             '.mgggg.', '..gtg..', '...t...', '...t...', '..sss..')):
        for i, code in enumerate(row):
            if code != '.':
                pixels[(y+j-9)*64+x+i-3] = colours[code]


def road_tile(kind, base, mask, rise=0, axis=(0, 0)):
    """Project a connected road onto a 64x32 diamond with 16px height steps."""
    pixels = [clear] * 4096
    # For u east and v south, x=32+16(u-v), y=48+8(u+v)-height.
    a, b = 1-rise*axis[0], 1-rise*axis[1]
    if a+b == 0:  # The two steep slopes seen edge on have zero projected area.
        return pixels
    turn = mask in (3, 6, 9, 12)
    junction = mask in (7, 11, 13, 14, 15)
    for y in range(max(0, 32-16*rise), 64):
        for x in range(64):
            dx = (x+.5-32)/16
            v = ((y+.5-48)/8 + rise - a*dx)/(a+b)
            u = v + dx
            if max(abs(u), abs(v)) > 1:
                continue
            if turn:
                # A quarter-circle joins both arms tangentially at the tile edges.
                du = 1-u if mask & 2 else 1+u
                dv = 1-v if mask & 4 else 1+v
                distance = abs(math.hypot(du, dv)-1)
                along = math.atan2(du, dv)*4/math.pi
            else:
                # Distance to the nearest connected half-axis, with a round cap.
                along = max(0, -v if mask&1 else 0, u if mask&2 else 0,
                            v if mask&4 else 0, -u if mask&8 else 0)
                distance = math.sqrt(max(0, u*u + v*v - along*along))
            if distance <= .73:
                pixels[y*64+x] = road_colour(kind, base, distance, along, u, v, junction)
    if kind == 'Garden' and not rise and mask in (5, 10):
        street_tree(pixels, 21 if mask == 5 else 43, 43)
    return pixels


def road_icon(kind, speed, base):
    """Draw a perspective street scene with a speed badge in the 32px button."""
    pixels = [clear] * 4096
    for y in range(32):
        for x in range(32):
            rgb = (145+y*6, 193+y*4, 220+y*2)
            if y >= 9:
                rgb = (128, 158, 85)
                if kind == 'Coast':
                    rgb = (77, 164, 192) if (3*y+x//4)%7 else (173, 220, 217)
                width = 5 + (y-9)*1.12
                u, v = (x-15.5)/width, 1 - 18/width
                if abs(u) <= .73:
                    rgb = road_colour(kind, base, abs(u), v, u, v)
            if kind == 'Local' and (x < 10 or x > 21):
                dx = abs(min(x, 31-x)-5)
                if 3+dx <= y < 9:
                    rgb = (165, 75, 51)
                if 9 <= y <= 13 and dx < 4:
                    rgb = (73, 100, 117) if dx == 2 and y in (10, 11) else (233, 209, 167)
            if x == 0 or y == 0:
                rgb = (231, 235, 235)
            elif x == 31 or y == 31:
                rgb = (94, 97, 97)
            pixels[y*64+x] = rgb
    if kind == 'Garden':
        for x, y in ((10, 12), (21, 12), (5, 17), (26, 17)):
            street_tree(pixels, x, y)
    digits = {'0': '75557', '1': '26227', '2': '71747', '3': '71717',
              '4': '55711', '6': '74757', '7': '71122', '8': '75757'}
    start = 30 - len(str(speed))*4
    for y in range(22, 30):
        for x in range(start-2, 30):
            pixels[y*64+x] = (22, 47, 63)
    for n, digit in enumerate(str(speed)):
        for y, row in enumerate(digits[digit]):
            for x in range(3):
                if int(row) & (4 >> x):
                    pixels[(23+y)*64+start+n*4+x] = (250, 249, 225)
    return pixels


def add_road(kind, speed, year, cost, maintenance, weight, base):
    name = 'S3D_Road'+kind
    data = dict(obj='way', name=name, copyright='Simutrans 3D / CC0',
                waytype='road', system_type=0, topspeed=speed, max_weight=weight,
                cost=cost, maintenance=maintenance, intro_year=year, retire_year=2999)
    # A 5x5 sheet holds all sixteen connection masks, eight grades and the icon.
    tiles = [road_tile(kind, base, mask) for mask in range(16)]
    labels = [f'image[{r}]' for r in ribis]
    for rise, prefix in ((1, 'imageup'), (2, 'imageup2')):
        for slope, axis in ((3, (0, 1)), (6, (1, 0)), (9, (-1, 0)), (12, (0, -1))):
            labels.append(f'{prefix}[{slope}]')
            tiles.append(road_tile(kind, base, 10 if axis[0] else 5, rise, axis))
    tiles.append(road_icon(kind, speed, base))
    labels.append('icon')
    sheet = [clear] * (320*320)
    for index, (label, tile) in enumerate(zip(labels, tiles)):
        row, column = divmod(index, 5)
        data[label] = f'{name}.{row}.{column}' if tile.count(clear) < 4096 else '-'
        for y in range(64):
            start = (row*64+y)*320 + column*64
            sheet[start:start+64] = tile[y*64:y*64+64]
    data['cursor'] = data['image[ns]']
    write_png(name, sheet, 320, 320)
    objects.append(data)


for road in roads:
    add_road(*road)

for kind, wt, speed, model in [('Maglev','maglev_track',300,'maglev'),('Narrow','narrowgauge_track',90,'narrowgauge')]:
    thumbnail(kind,model)
    thumbnail(kind+'Depot','depot')
    thumbnail(kind+'Stop','station')
    thumbnail(kind+'Signal','signal')
    for elevated in (0,1):
        d=add('way','S3D_'+kind+('Elevated' if elevated else 'Track'),kind,
              waytype=wt, system_type=elevated, topspeed=speed,cost=12000 if elevated else 3000,maintenance=60)
        for r in ribis:d['image['+r+']']=kind+'.0.0'
        for r in (3,6,9,12):d[f'imageup[{r}]']=kind+'.0.0'
    for category, modelname, layouts in [('depot','Depot',4),('stop','Stop',16)]:
        d=add('building','S3D_'+kind+modelname,kind+modelname, type=category,waytype=wt,
              dims=f'1,1,{layouts}',enables_pax=1,enables_post=1,enables_ware=1,level=4,
              cost=25000,maintenance=150,allow_underground=2,needs_ground=0)
        for i in range(layouts):d[f'backimage[{i}][0][0][0][0]']=kind+modelname+'.0.0'
    d=add('vehicle','S3D_Maglev_120' if kind=='Maglev' else 'S3D_Narrow_70',kind,
          waytype=wt,engine_type='electric' if kind=='Maglev' else 'diesel',
          freight='Passagiere',payload=120 if kind=='Maglev' else 70,
          speed=240 if kind=='Maglev' else 70,power=1800 if kind=='Maglev' else 350,
          weight=35 if kind=='Maglev' else 18,length=12,cost=2400000 if kind=='Maglev' else 500000,
          runningcost=45 if kind=='Maglev' else 18,gear=100)
    for direction in ['s','w','sw','se','n','e','ne','nw']:d[f'emptyimage[{direction}]']=kind+'.0.0'
    d=add('way-object','S3D_'+kind+'Power',kind,waytype=wt,own_waytype='electrified_track',topspeed=speed,cost=400,maintenance=10)
    for r in ribis:d['backimage['+r+']']=kind+'.0.0'
    for choose in (0,1):
        d=add('roadsign','S3D_'+kind+('ChooseSignal' if choose else 'Signal'),kind+'Signal',waytype=wt,is_signal=1,free_route=choose,cost=800)
        for n in range(8):d[f'image[{n}]']=kind+'Signal.0.0'
    d=add('bridge','S3D_'+kind+'Bridge',kind,waytype=wt,topspeed=speed,cost=18000,maintenance=100,pillar_distance=3,max_length=0,max_height=0)
    for prefix,dirs in [('image',['ns','ew']),('start',['n','s','e','w']),('ramp',['n','s','e','w']),('pillar',['s','w'])]:
        for r in dirs:d[f'back{prefix}[{r}]']=kind+'.0.0'
    d=add('tunnel','S3D_'+kind+'Tunnel',kind,waytype=wt,topspeed=speed,cost=20000,maintenance=120)
    for r in ['n','s','e','w']:d[f'backimage[{r}]']=kind+'.0.0'

thumbnail('CanalStop','dock')
d=add('building','S3D_CanalStop','CanalStop',type='stop',waytype='water',dims='1,1,16',enables_pax=1,enables_post=1,level=4,cost=15000,maintenance=100)
for i in range(16):d[f'backimage[{i}][0][0][0][0]']='CanalStop.0.0'

# Purchasable electric multiple units. Capacity/cost are gameplay values;
# exterior dimensions, door layouts and cab silhouettes follow the prototypes.
for series, roles, year in [('E233',['Leading','Motor','Trailer','Trailing'],2006),
                            ('313',['Leading','Motor','Trailing'],1999)]:
    for role in roles:
        name='S3D_'+series+'_'+role
        thumbnail(name,'emu-'+series.lower()+'-'+role.lower())
        powered=role=='Motor' or (series=='313' and role=='Leading')
        d=add('vehicle',name,name,waytype='track',engine_type='electric',
              freight='Passagiere',payload=(130 if series=='E233' else 110) - (10 if role in ('Leading','Trailing') else 0),
              speed=120,power=560 if powered else 0,weight=33 if powered else 28,
              length=12,cost=1800000 if powered else 1200000,runningcost=30 if powered else 16,gear=100)
        d['intro_year']=year
        for direction in ['s','w','sw','se','n','e','ne','nw']:d[f'emptyimage[{direction}]']=name+'.0.0'
        # Avoid accidental mixed-series sets and backward-facing cabs in a set.
        prev=['none'] if role=='Leading' else ['S3D_'+series+'_'+r for r in roles if r!='Trailing']
        following=['none'] if role=='Trailing' else ['S3D_'+series+'_'+r for r in roles if r!='Leading']
        for i,v in enumerate(prev):d[f'constraint[prev][{i}]']=v
        for i,v in enumerate(following):d[f'constraint[next][{i}]']=v

dat='\n---\n'.join('\n'.join(f'{k}={v}' for k,v in obj.items()) for obj in objects)+'\n'
write_otrp_translations()
(OUT/'transport.dat').write_text(dat)
(OUT/'LICENSE.txt').write_text('Simutrans 3D transport definitions and generated thumbnails: CC0-1.0.\n')
subprocess.run([str(ROOT/'build/makeobj'),'QUIET','PAK64',str(OUT/'transport.pak'),'transport.dat'],cwd=OUT,check=True)
print(f'Built {len(objects)} native pak objects: {OUT / "transport.pak"}')
