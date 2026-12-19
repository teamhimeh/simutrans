#!/usr/bin/env python3
"""Generate original architectural/transport meshes, materials and distant LODs (CC0)."""
from pathlib import Path
import math
import random
import json

ROOT = Path(__file__).resolve().parents[1] / 'assets/pak3d/starter'
from asset_model import model_class

Model = model_class(ROOT)

from marine_air_assets import generate as generate_marine_air
from rail_assets import generate as generate_rail
from road_assets import generate as generate_road
marine_air_models=generate_marine_air(Model)
rail_models=generate_rail(Model)
road_models=generate_road(Model)
from city_assets import generate as generate_city
city_variants = generate_city(Model)
m=Model();m.box(0,.023,0,.70,.046,.7,'A7A69A','concrete');m.box(0,.13,0,.15,.22,.15,'A7AEA6','concrete');m.ellipsoid(0,.33,0,.20,.27,.15,'68726A','metal');m.save('landmark')
m=Model();m.rod((.105,0,0),(.105,.22,0),.003,'636E68');m.box(.105,.23,0,.025,.065,.018,'303734','metal');m.save('signal')
# Trackside mast, foundation, cantilever, stagger arm and ceramic insulation.
m=Model()
m.box(.122,.012,0,.024,.03,.026,'96948C','concrete')
m.rod((.122,.021,0),(.122,.304,0),.0043,'8B8A81','concrete',12)
m.rod((.122,.269,0),(-.039,.269,0),.00155,'737571')
m.rod((.122,.201,0),(.019,.269,0),.0014,'696D6A')
m.rod((.062,.269,0),(.062,.23,0),.0014,'767F7F')
m.rod((.062,.23,0),(0,.222,0),.00095,'484D4B')
m.rod((0,.269,0),(0,.257,0),.001,'696D6A')
m.detail=True
for y in (.205,.269):
    m.box(.122,y,0,.011,.007,.011,'63605B','metal')
for x in (.083,.086,.089,.092,.095,.098):
    m.rod((x,.269,0),(x+.001,.269,0),.004,'C1BDAA','paint')
m.save('catenary')
m=Model();m.rod((0,0,0),(0,.53,0),.008,'777B6A','bark');m.rod((-.13,.48,0),(.13,.48,0),.006,'8A8D83');
for x in (-.11,0,.11):m.rod((x,.47,0),(x,.53,0),.006,'ABA99A','concrete')
m.save('power')
m=Model();m.box(-.41,.38,0,.18,.76,.5,'949A94','concrete');m.box(.41,.38,0,.18,.76,.5,'949A94','concrete');m.box(0,.80,0,1,.18,.5,'949A94','concrete');m.save('tunnel')
# Ship: curved hull loft, railings, glazed bridge and realistic slender superstructure.
m=Model();sections=[(-.42,.12),(-.30,.14),(.18,.14),(.39,.08),(.46,.008)]
for (z0,w0),(z1,w1) in zip(sections,sections[1:]):
    for sign in (-1,1):
        m.poly(((sign*w0,.07,z0),(sign*w1,.07,z1),(sign*w1*.60,-.05,z1),(sign*w0*.60,-.05,z0)),'374954','paint')
    m.poly(((-w0,.071,z0),(-w1,.071,z1),(w1,.071,z1),(w0,.071,z0)),'A7AAA3','paint')
m.box(0,.115,-.08,.225,.09,.46,'CDCFCA','paint');m.box(0,.170,-.12,.22,.022,.48,'BDC7C5','paint');m.box(0,.204,.015,.16,.06,.20,'CACFCA','paint')
for sign in (-1,1):
    for z in (-.25,-.15,-.05,.05):m.box(sign*.114,.133,z,.002,.037,.06,'324E5C','glass')
    m.box(sign*.082,.214,.018,.002,.025,.17,'314B55','glass')
    for z in (-.30,-.10,.10,.30):m.rod((sign*.135,.075,z),(sign*.135,.112,z),.0015,'BBBEB5')
    m.rod((sign*.135,.112,-.32),(sign*.135,.112,.30),.0015,'BBBEB5')
m.box(0,.214,-.25,.038,.07,.07,'7A5445','paint');m.rod((0,.21,-.1),(0,.36,-.1),.003,'9BABA9');m.save('ship')
# Aircraft: elliptical fuselage and engine nacelles, swept wings with thickness.
m=Model();m.ellipsoid(0,.065,0,.102,.110,.85,'D4DAD7','paint',16,14)
for sign in (-1,1):
    for z in (-.26,-.20,-.14,-.08,-.02,.04,.10,.16,.22):m.ellipsoid(sign*.050,.085,z,.002,.018,.012,'2F4550','glass',8,4)
    m.poly(((sign*.027,.07,.15),(sign*.45,.048,-.13),(sign*.45,.042,-.21),(sign*.026,.06,-.10)),'C0C9C7','metal')
    m.poly(((sign*.026,.06,-.10),(sign*.45,.042,-.21),(sign*.45,.039,-.21),(sign*.026,.049,-.10)),'899995','metal')
    m.poly(((0,.085,-.26),(sign*.19,.105,-.39),(sign*.19,.096,-.43),(0,.065,-.40)),'607785','paint')
    m.ellipsoid(sign*.15,.021,-.035,.058,.060,.15,'BEC8C6','paint',12,8)
    m.rod((sign*.15,.021,.040),(sign*.15,.021,.044),.020,'263439','metal',12)
    m.poly(((sign*.003,.08,-.27),(sign*.003,.27,-.40),(sign*.003,.12,-.43),(sign*.003,.07,-.40)),'526C80','paint')
    m.ellipsoid(sign*.026,.100,.32,.033,.025,.079,'2C4551','glass',8,4)
m.save('aircraft')
m=Model();m.box(.44,.09,0,.12,.18,1,'92948A','concrete');m.box(.44,.186,0,.14,.012,1,'9D9A8E','concrete')
for z in (-.35,.35):m.rod((.44,.19,z),(.44,.22,z),.009,'3C4341')
m.save('dock')
m=Model();m.box(.30,.08,0,.12,.16,.25,'B8B8AE','concrete');m.box(.30,.22,0,.07,.16,.09,'98A5A4','metal');m.box(.15,.30,0,.35,.065,.075,'8D9D9E','metal');m.save('air-stop')
m=Model();m.box(0,.015,0,.97,.03,.96,'A4A59E','concrete');m.box(0,.20,0,.90,.37,.70,'B7BDB9','concrete');m.box(0,.25,.354,.84,.22,.007,'5A7580','glass');m.box(0,.395,0,.97,.024,.77,'A3ACA7','metal')
for x in (-.35,-.175,0,.175,.35):m.box(x,.25,.362,.008,.22,.01,'ACB5B0','metal')
m.box(.24,.52,-.14,.11,.28,.11,'B9BEB6','concrete');m.box(.24,.68,-.14,.20,.09,.19,'546D77','glass');m.box(.24,.73,-.14,.23,.012,.22,'B0BBB8','metal');m.save('terminal')

# Roadside details remain replaceable pak assets.
m=Model();m.rod((.279,.032,0),(.279,.33,0),.0035,'858A82','metal',10)
m.rod((.279,.33,0),(.24,.365,0),.0033,'858A82','metal',10)
m.rod((.24,.365,0),(.17,.365,0),.003,'858A82','metal',10)
m.ellipsoid(.165,.364,0,.065,.014,.022,'848D89','metal',10,5)
m.box(.165,.357,0,.043,.003,.015,'F5E6C2','emissive')
m.rod((.279,.031,0),(.279,.063,0),.006,'505451','metal',10)
m.save('streetlight')
m=Model()
for z in (-.19,-.13):
    for i in range(3):m.box(.27+i*.008,.067,z,.006,.007,.08,'81745D','roof')
    for x in (.26,.30):m.rod((x,.035,z-.025),(x,.064,z-.025),.002,'54605A')
m.rod((-.29,.035,.25),(-.29,.091,.25),.017,'52675D','paint',12)
m.rod((-.29,.092,.25),(-.29,.098,.25),.019,'394943','metal',12)
m.save('street-furniture')

from regional_assets import generate as generate_regional_trains
regional_models = generate_regional_trains(Model)
names=['house','office','apartment','factory','townhall','depot','station','station-building','bus-stop','landmark','tree','pine','signal','power','catenary','tunnel','bus','truck','train','car','person','ship','aircraft','tram','monorail','maglev','narrowgauge','dock','shipyard','hangar','air-stop','terminal']
names += ['streetlight','street-furniture']
names += city_variants + [f'person-{i}' for i in range(1,8)]
manifest=['# descriptor or @category   OBJ   scale   yaw-degrees   [footprint]','@materials materials-v1.png 1 0']
manifest += [f'@{n}\t{n}.obj\t1\t0' for n in names]
defaults=[('1Diesellokomotive','train-local'),('Passagierwagen','coach'),('S3D_Maglev_120','maglev'),('S3D_Narrow_70','narrowgauge')]
mappings=defaults+regional_models+rail_models+road_models+marine_air_models
assert len(dict(mappings))==len(mappings), "duplicate vehicle mapping"
for desc,model in mappings:
    if ' ' in desc:desc=json.dumps(desc,ensure_ascii=False)
    manifest.append(f'{desc}\t{model}.obj\t1\t0')
from place_assets import generate as generate_places
from airport_assets import generate as generate_airports
places = generate_places(Model) + generate_airports(Model)
assert len(dict(mappings+places)) == len(mappings)+len(places), "duplicate building mapping"
manifest.extend(f'{desc}\t{name}.obj\t1\t0\tfootprint' for desc,name in places)
(ROOT/'models.tab').write_text('\n'.join(manifest)+'\n')
materials=[]
for name,rough,metal in [('plain',.85,0),('grass',.98,0),('asphalt',.93,0),('gravel',.97,0),('concrete',.88,0),('brick',.92,0),('roof',.82,0),('glass',.12,.25),('window',.12,.25),('cabin-window',.12,.25),('metal',.28,.85),('water',.1,0),('foliage',.95,0),('bark',.98,0),('paint',.32,.12),('emissive',.5,0),('snow',.88,0),('soil',.98,0)]:
    materials += [f'newmtl {name}',f'Kd 0.8 0.8 0.8',f'Pr {rough}',f'Pm {metal}',f's3d_surface {name}','']
for folder in (ROOT,ROOT/'lod'):(folder/'materials.mtl').write_text('\n'.join(materials))
(ROOT/'LICENSE.txt').write_text('Simutrans 3D original architectural and transport models, materials and LODs\nDedicated to the public domain under CC0-1.0.\nModels generated by tools/make_starter_assets.py with city_assets, place_assets, airport_assets, rail_assets, regional_assets, road_assets and marine_air_assets. materials-v1.png generated with OpenAI imagegen; prompt in docs/MATERIAL_TEXTURES.md.\nhttps://creativecommons.org/publicdomain/zero/1.0/\n')
print(f'Wrote {len(list(ROOT.glob("*.obj")))} detailed models and matching LODs to {ROOT}')
