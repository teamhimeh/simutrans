#!/usr/bin/env python3
"""Measure genuine new demand, delivered passengers and revenue in Metropolitan.

Run the native simulation at 8x speed before this read-only observation.
"""
import argparse
import json
import time
from pathlib import Path
from validate_transport import run

SNAPSHOT=r'''
local population=0,generated=0,towns=0,stations=0,pax=0,revenue=0;
foreach(c in city_list_x()){towns++;population+=c.get_citizens()[0];foreach(n in c.get_generated_pax())generated+=n;}
foreach(h in halt_list_x())stations++;
foreach(n in player_x(0).get_transported_pax())pax+=n;
local s="{\"towns\":"+towns+",\"population\":"+population+",\"stations\":"+stations+",\"generated\":"+generated+",\"pax\":"+pax+",\"convoys\":[",first=true;
foreach(c in world.get_convoy_list()){
    local delivered=0,earned=0;foreach(n in c.get_transported_goods())delivered+=n;foreach(n in c.get_revenue())earned+=n;
    if(!first)s+=",";first=false;
    s+="{\"id\":"+c.id+",\"waytype\":"+c.get_waytype()+",\"state\":"+c.get_state()+",\"pax\":"+delivered+",\"revenue\":"+earned+",\"loading\":"+c.get_loading_level()+",\"distance\":"+c.get_distance_traveled_total()+"}";
}
return s+"]}";
'''

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port',type=int,required=True);p.add_argument('--seconds',type=float,default=120)
    p.add_argument('--output',type=Path,default=Path('artifacts/metropolitan-validation.json'))
    args=p.parse_args();samples=[];start=time.monotonic()
    while time.monotonic()-start<args.seconds:
        s=json.loads(run(args.port,SNAPSHOT));s['elapsed']=time.monotonic()-start;samples.append(s)
        if len(samples)%10==1:print(f"{s['elapsed']:.0f}s: {s['population']} residents; {s['pax']} delivered passengers",flush=True)
        time.sleep(1)
    first,last=samples[0],samples[-1];errors=[]
    new_pax=last['pax']-first['pax'];new_demand=last['generated']-first['generated']
    if new_pax<500:errors.append(f'Only {new_pax} new passenger legs delivered')
    if new_demand<500:errors.append('Insufficient newly generated native demand')
    if last['towns']!=7 or last['population']<50000 or len(last['convoys'])!=31:errors.append('Incomplete sample map')
    revenue=0;rail_pax=0
    for a,b in zip(first['convoys'],last['convoys']):
        if b['distance']-a['distance']<3:errors.append(f"Convoy {b['id']} made insufficient progress")
        revenue+=b['revenue']-a['revenue']
        if b['waytype']==2:rail_pax=b['pax']-a['pax']
    if revenue<=0:errors.append('No new transport revenue')
    if any(c['state']==5 for s in samples for c in s['convoys']):errors.append('NO_ROUTE convoy')
    result={'passed':not errors,'errors':errors,'new_passenger_legs':new_pax,'new_native_demand':new_demand,
            'new_revenue':revenue,'new_rail_passenger_legs':rail_pax,'samples':samples}
    args.output.write_text(json.dumps(result,indent=2))
    print(json.dumps({k:v for k,v in result.items() if k!='samples'},indent=2))
    return bool(errors)
if __name__=='__main__':raise SystemExit(main())
