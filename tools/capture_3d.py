#!/usr/bin/env python3
"""Photograph live convoys and the built environment on a disposable Coastal Region."""
import argparse
import json
import math
from pathlib import Path
import time
from validate_scenarios import Game


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port', type=int, required=True)
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--cameras', nargs='+', default=['e233', '313', 'city', 'coast', 'night'])
    args = p.parse_args()
    args.output.mkdir(exist_ok=True, parents=True)
    game = Game(args.port)
    game.run('debug.pause();gui.close_all_windows();gui.visual3d("photo",true);')
    state = json.loads(game.run('return gui.camera3d_state();'))
    assert state['active']
    fleet = json.loads(game.run('return gui.transport3d_state();'))
    trains = [v for v in fleet if v['waytype']==2]
    print(trains,flush=True)
    def shot(name, x, y, z, yaw, pitch):
        dark='true' if name.startswith('night') else 'false'
        game.run(f'gui.visual3d("night",{dark});gui.camera3d({x},{y},{z},{yaw},{pitch});')
        time.sleep(1.1)
        view = json.loads(game.run('return gui.camera3d_state();'))
        print(name,view['fps'],view['triangles'],flush=True)
        game.capture(args.output / (name+'.png'))
        (args.output / (name+'.json')).write_text(json.dumps(view,indent=2)+'\n')
    for camera in args.cameras:
        if camera in ('e233','313','close','express','local','night-train'):
            idx={'e233':1,'313':3,'close':1,'express':2,'local':4,'night-train':1}[camera]
            v=next(t for t in trains if t['id']==idx)
            # Three-quarter perspective from a spot ahead of the front coupler.
            dx,dz=v['heading_x'],v['heading_z']
            side=.19 if camera=='close' else .355
            sign=1 if dx+dz>0 else -1
            ahead=.55 if camera=='close' else .76
            ax,az=dx*ahead-dz*side*sign,dz*ahead+dx*side*sign
            pitch=-5 if camera=='close' else -10
            yaw=math.degrees(math.atan2(-az+dz*.13,-ax+dx*.13))
            shot(camera,v['x']+ax,v['y']+(.111 if camera=='close' else .193),v['z']+az,yaw,pitch)
        elif camera in ('bus','night-bus'):
            buses = [v for v in fleet if v['waytype']==1
                     and abs(v['heading_x'])+abs(v['heading_z'])==1]
            v = min(buses, key=lambda v: (v['x']-218)**2+(v['z']-106)**2)
            dx,dz = v['heading_x'], v['heading_z']
            ax,az = dx*.58+dz*.18, dz*.58-dx*.18
            yaw = math.degrees(math.atan2(-az+dz*.08,-ax+dx*.08))
            shot(camera,v['x']+ax,v['y']+.115,v['z']+az,yaw,-5)
        else:
            presets={'city':(206,3.3,110, -36,-17),'night':(205,1.52,106.5,0,-6),
                     'coast':(217,2.5,260,-110,-10),'aerial':(198,15,126,-46,-32),
                     'street':(205.5,1.045,106.5,0,4)}
            shot(camera,*presets[camera])
    game.run('gui.visual3d("night",false);')


if __name__ == '__main__':
    main()
