#!/usr/bin/env python3
"""Observe real new passenger demand and paid bus/rail/ferry journeys at 8x.

Run against a disposable Coastal Region profile. No demand or revenue is
injected: all counters come from native towns and convoys.
"""
import argparse
import json
import time
from pathlib import Path
from validate_scenarios import Game
from validate_metropolitan import SNAPSHOT


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port',type=int,required=True)
    parser.add_argument('--seconds',type=float,default=240)
    parser.add_argument('--output',type=Path,default=Path('artifacts/coastal-region-validation.json'))
    args=parser.parse_args();game=Game(args.port)
    smoke=game.run((Path(__file__).resolve().parents[1]/'tests/coastal_region_smoke.nut').read_text())
    assert smoke.startswith('PASS:'),smoke
    print(smoke,flush=True)
    game.run('gui.close_all_windows();debug.set_game_speed(8);debug.unpause();')
    samples=[];start=time.monotonic()
    while time.monotonic()-start<args.seconds:
        s=json.loads(game.run(SNAPSHOT));s['elapsed']=time.monotonic()-start;samples.append(s)
        if len(samples)%10==1:print(f"{s['elapsed']:.0f}s: {s['pax']} passenger legs",flush=True)
        time.sleep(2)
    first,last=samples[0],samples[-1];errors=[]
    new_pax=last['pax']-first['pax'];new_demand=last['generated']-first['generated']
    if new_pax<1000 or new_demand<1000:errors.append('Insufficient new native passenger activity')
    by_mode={str(w):{'passengers':0,'revenue':0,'moving':0,'paid':0} for w in (1,2,3)}
    initial={c['id']:c for c in first['convoys']}
    for c in last['convoys']:
        a=initial[c['id']];mode=by_mode[str(c['waytype'])]
        mode['passengers']+=c['pax']-a['pax'];mode['revenue']+=c['revenue']-a['revenue']
        if c['distance']-a['distance']>3:mode['moving']+=1
        else:errors.append(f"Convoy {c['id']} did not travel")
        if c['pax']>a['pax'] and c['revenue']>a['revenue']:mode['paid']+=1
    for wt,mode in by_mode.items():
        if mode['passengers']<=0 or mode['revenue']<=0:errors.append(f'No paid passenger journeys for waytype {wt}')
    if any(c['state']==5 for s in samples for c in s['convoys']):errors.append('NO_ROUTE convoy')
    result={'passed':not errors,'errors':errors,'new_passenger_legs':new_pax,'new_native_demand':new_demand,
            'by_waytype':by_mode,'samples':samples}
    args.output.write_text(json.dumps(result,indent=2))
    print(json.dumps({k:v for k,v in result.items() if k!='samples'},indent=2))
    return bool(errors)


if __name__=='__main__':raise SystemExit(main())
