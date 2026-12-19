#!/usr/bin/env python3
"""Exercise minimap clicks, a drag and release of a live bus Follow in Starter Valley.

Use an English test session with -scenario starter-valley, -mcp-port and an
empty -set_userdir (default rectangular 1:1 minimap). Closes in-game dialogs,
moves the camera and briefly resumes the simulation.
"""
import argparse
import json
import math
from pathlib import Path
import time

from start_bus_follow import camera, select_bus
from validate_scenarios import Game, SNAPSHOT


def open_map(game):
    game.run('gui.close_all_windows();gui.open_dialog_tool(2);')
    # The map is a child of a scrollpane. Read its screen coordinates after
    # layout rather than assuming a window position, font or titlebar size.
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        time.sleep(.15)
        origin = game.run('''
            foreach(w in gui.get_windows()) if(w.top && w.title=="Map") {
                foreach(c in gui.get_window_components(w.id)) if(c.role=="scrollpane")
                    foreach(child in c.children) {
                        local b=child.screen_bounds;
                        if(b.w==96 && b.h==72)return "["+b.x+","+b.y+"]";
                    }
            }
            return "";
        ''')
        if origin:
            return json.loads(origin)
    raise AssertionError('Expected the default rectangular Starter Valley minimap')


def view(state):
    return {k: state[k] for k in ('x', 'y', 'z', 'yaw', 'pitch', 'follow_id')}


def validate(game, output, report):
    game.run('gui.visual3d("photo",false);debug.pause();')
    ox, oy = open_map(game)
    # The starter map's river gives the renderer's height datum. All aim
    # points here are the centres of flat, ordinary ground tiles.
    water = int(game.run('return square_x(78,30).get_ground_tile().z;'))

    def centre(tile):
        x, z = tile
        height = int(game.run(f'''
            local g=square_x({x},{z}).get_ground_tile();
            if(g.get_slope()!=0) throw "Expected flat ground";
            return g.z;
        '''))
        return x + .5, (height - water) * .45, z + .5

    def gesture(name, tile, distance, start=None, follow_id=0):
        before = camera(game)
        assert before['follow_id'] == follow_id, (name, 'unexpected follow state', before)
        yaw, pitch = (math.radians(before[k]) for k in ('yaw', 'pitch'))
        forward = (math.cos(pitch) * math.cos(yaw), math.sin(pitch), math.cos(pitch) * math.sin(yaw))
        expected = [v - f * distance for v, f in zip(centre(tile), forward)]
        x, y = ox + tile[0], oy + tile[1]
        if start:
            game.run(f'gui.drag({ox + start[0]},{oy + start[1]},{x},{y});')
        else:
            game.run(f'gui.click({x},{y});')
        deadline = time.monotonic() + 4
        while time.monotonic() < deadline:
            time.sleep(.15)
            after = camera(game)
            error = math.dist(expected, [after[k] for k in ('x', 'y', 'z')])
            if error < .002 and not after['follow_id']:
                break
        else:
            raise AssertionError((name, 'expected', expected, 'actual', view(after)))
        assert all(abs(after[k] - before[k]) < .001 for k in ('yaw', 'pitch')), (name, view(after))
        report['checks'][name] = dict(before=view(before), after=view(after), tile=tile,
                                      distance=distance, eye_error_tiles=error)
        game.capture(output / f'{name}.png')
        print(f'PASS {name} at {tile}, camera error {error:.5f} tiles', flush=True)

    # Aim at the plain, then click the eastern hill. A 2D height adjustment
    # applied to either map axis or a reset to the default pose fails here.
    floor = centre((38, 46))[1]
    game.run(f'gui.camera3d(32.5,{floor + 7},41.5,36,-42);')
    time.sleep(.35)
    distance = 7 / math.sin(math.radians(42))
    gesture('hill-click', (90, 30), distance)
    gesture('drag', (50, 30), distance, start=(22, 20))
    # The press must shorten a 36-tile view to keep the eye within the world
    # margin. The final drag position must restore the original full range.
    game.run(f'gui.camera3d(25.5,{floor + 18},32.5,0,-30);')
    time.sleep(.35)
    gesture('edge-drag', (59, 30), 36, start=(2, 21))
    game.run(f'gui.camera3d(30.5,{floor + 4},32.5,-63,-90);')
    time.sleep(.35)
    gesture('top-down', (42, 4), 4)

    follow = select_bus(game)
    ox, oy = open_map(game)
    gesture('release-follow', (34, 30), follow['follow_distance'], follow_id=follow['follow_id'])
    game.run('debug.unpause();')
    time.sleep(1)
    assert view(camera(game)) == report['checks']['release-follow']['after'], 'Camera resumed Follow'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', required=True, type=int)
    parser.add_argument('--output', type=Path, default=Path('artifacts/minimap'))
    args = parser.parse_args()
    game = Game(args.port)
    world = json.loads(game.run(SNAPSHOT))
    if (world['width'], world['height'], world['towns']) != (96, 72, 3) or not world['render']['active']:
        parser.error('Expected Starter Valley in 3D mode')
    args.output.mkdir(parents=True, exist_ok=True)
    paused = game.run('return debug.is_paused();')
    report = {'passed': False, 'checks': {}}
    try:
        validate(game, args.output, report)
        report['passed'] = True
    except Exception as error:
        report['error'] = str(error)
        game.capture(args.output / 'failure.png')
        raise
    finally:
        (args.output / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
        game.run('gui.close_all_windows();'
                 f'gui.visual3d("photo",{json.dumps(world["render"]["photo"])});'
                 + ('debug.pause();' if paused else 'debug.unpause();'))


if __name__ == '__main__':
    main()
