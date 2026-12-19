#!/usr/bin/env python3
"""Observe real convoys in transport-lab through the local MCP debugger.

Does not synthesize movement, goods or income. Run with the simulation unpaused.
"""
import argparse
import json
import time
from pathlib import Path
from mcp_client import connect, send, read_responses, content_text

SNAPSHOT = r'''
local s="{\"render\":"+gui.transport3d_state()+",\"convoys\":[",first=true;
foreach(c in world.get_convoy_list()) {
    if(!first)s+=",";first=false;
    local pax=0,revenue=0;foreach(n in c.get_transported_goods())pax+=n;foreach(n in c.get_revenue())revenue+=n;
    s+="{\"id\":"+c.id+",\"waytype\":"+c.get_vehicles()[0].get_waytype()+
       ",\"speed\":"+c.get_speed()+",\"state\":"+c.get_state()+
       ",\"pax\":"+pax+",\"revenue\":"+revenue+",\"distance\":"+c.get_distance_traveled_total()+"}";
}
return s+"]}";
'''


def run(port, code):
    with connect(['::1','127.0.0.1'],port,10) as sock:
        send(sock, {'jsonrpc':'2.0','id':1,'method':'tools/call','params':{
            'name':'run_squirrel','arguments':{'code':code,'player_nr':0}}})
        response=read_responses(sock,{1},10)[1]
    result=json.loads(content_text(response))
    if 'error' in result:
        raise RuntimeError(result['error'])
    return result.get('result')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port',type=int,default=19484)
    parser.add_argument('--seconds',type=int,default=180)
    parser.add_argument('--output',type=Path,default=Path('artifacts/transport-observations.json'))
    args=parser.parse_args()
    start=time.monotonic();samples=[]
    while time.monotonic()-start<args.seconds:
        data=json.loads(run(args.port,SNAPSHOT));data['elapsed']=round(time.monotonic()-start,2)
        samples.append(data)
        if len(samples)%10==1:
            flying=[v['altitude'] for v in data['render'] if v['waytype']==16]
            print(f"{data['elapsed']:.0f}s: {len(data['convoys'])} convoys, aircraft altitude {flying}, transported {sum(v['pax'] for v in data['convoys'])}",flush=True)
        time.sleep(1)
    errors=[];summary=[]
    modes={v['waytype'] for v in samples[-1]['convoys']}
    if modes!={1,2,3,5,6,7,8,16}:errors.append(f'Missing waytypes: {modes}')
    for convoy in samples[-1]['convoys']:
        cid=convoy['id']
        history=[v for s in samples for v in s['convoys'] if v['id']==cid]
        poses=[v for s in samples for v in s['render'] if v['id']==cid]
        distance=max(v['distance'] for v in history)-min(v['distance'] for v in history)
        if distance<5:errors.append(f'Convoy {cid} moved only {distance} tiles')
        if any(v['state']==5 for v in history):errors.append(f'Convoy {cid} entered NO_ROUTE')
        if convoy['pax']<=0 or convoy['revenue']<=0:errors.append(f'Convoy {cid} has not completed a paid passenger journey')
        item={**convoy,'observed_distance':distance}
        if convoy['waytype']==16:
            airports={('west' if v['x']<70 else 'east') for v in poses if not v['airborne'] and 76<=v['z']<=86}
            item['airports']=sorted(airports)
            item['max_altitude']=max(v['altitude'] for v in poses)
            if airports!={'west','east'}:errors.append('Aircraft did not land at both airports')
            if item['max_altitude']<.4:errors.append('Aircraft never took off')
            if any(v['altitude']<-.01 for v in poses):errors.append('Aircraft has negative physical altitude')
        summary.append(item)
    result={'passed':not errors,'errors':errors,'summary':summary,'samples':samples}
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(result,indent=2))
    print(json.dumps({k:v for k,v in result.items() if k!='samples'},indent=2))
    return bool(errors)


if __name__=='__main__':
    raise SystemExit(main())
