#!/usr/bin/env python3
"""Check prepare_diagonal_test.nut in a disposable, running native game.

Loads live native ways, exercises a construction/removal update, captures GPU
frames, and observes a real scheduled train in both directions. No vehicle
position, heading, route, or rendering flag is assigned by this test.
"""
import argparse
import json
import math
import time
from pathlib import Path

from validate_scenarios import Game
from validate_transport import SNAPSHOT

TOPOLOGY = r'''
local out="[",sep="";
for(local y=18;y<50;y++)for(local x=16;x<140;x++) {
    local t=square_x(x,y).get_ground_tile();
    foreach(wt in [2,5,6,8]) {
        local w=t.get_way(wt);
        if(w) {
            out+=sep+"{\"x\":"+x+",\"y\":"+y+",\"wt\":"+wt+
                ",\"ribi\":"+w.get_dirs()+",\"diagonal\":"+(w.is_diagonal()?"true":"false")+
                ",\"name\":\""+w.get_desc().get_name()+"\"}";
            sep=",";
        }
    }
}
return out+"]";
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', required=True, type=int)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--seconds', type=float, default=60)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    game = Game(args.port)
    game.run('debug.pause();gui.close_all_windows();gui.visual3d("photo",true);return true;')
    topology = json.loads(game.run(TOPOLOGY))
    ways = {(w['x'], w['y']): w for w in topology if w['wt'] == 2}
    assert {w['ribi'] for w in topology if w['diagonal']} == {3, 6, 9, 12}
    assert ways[26, 42]['ribi'] == 12 and not ways[26, 42]['diagonal']
    assert ways[46, 42]['ribi'] == 15 and not ways[46, 42]['diagonal']
    assert not ways[35, 43]['diagonal'] and not ways[36, 43]['diagonal']
    families = {w['name']: sum(v['diagonal'] for v in topology if v['name'] == w['name'])
                for w in topology}
    assert len(families) == 5 and min(families.values()) >= 19, families

    def capture(name, x, height, z, yaw=-90, pitch=-90):
        game.run(f'gui.close_all_windows();gui.camera3d({x},{height},{z},{yaw},{pitch});return true;')
        time.sleep(.8)  # Includes a static geometry rebuild, even while paused.
        game.capture(args.output / (name + '.png'))

    capture('diagonal', 33, 7, 27)
    capture('transition', 27, 5, 20.5)
    capture('opposite', 61, 7, 28)
    capture('ordinary-corner', 26, 5, 42)
    capture('s-bend', 35.5, 5, 42.5)
    capture('crossing', 46.5, 5, 42.5)
    for name, x in [('monorail', 85), ('maglev', 101), ('narrow', 117), ('tram', 133)]:
        capture(name, x, 6, 25)

    # A branch invalidates a diagonal; removing it restores the original
    # topology. This catches stale flags and stale static meshes after edits.
    assert ways[60, 29]['diagonal']
    result = game.run('return command_x.build_way(player_x(0),coord3d(60,29,0),'
                      'coord3d(58,29,0),way_desc_x("wooden_sleeper_track"),true);')
    assert result in (None, '', True), result
    assert not game.run('return square_x(60,29).get_ground_tile().get_way(2).is_diagonal();')
    capture('added-branch', 60, 5, 29)
    for x in (58, 59):
        result = game.run(f'return command_x(tool_remover).work(player_x(0),coord3d({x},29,0));')
        assert result in (None, '', True), result
    assert game.run('return square_x(60,29).get_ground_tile().get_way(2).is_diagonal();')
    capture('removed-branch', 60, 5, 29)

    # Click the actual diagonal way and inspect the information preview.
    game.run('gui.visual3d("photo",false);local p=gui.project3d(coord3d(60,29,0));'
             'gui.click(p.x,p.y);return true;')
    time.sleep(1)
    assert int(game.run('return gui.get_windows().len();')) > 0
    preview = json.loads(game.run('return gui.camera3d_state();'))
    assert preview['preview_cache_entries'] > 0
    game.capture(args.output / 'way-information.png')
    game.run('gui.close_all_windows();gui.visual3d("photo",true);'
             'debug.set_game_speed(4);debug.unpause();return true;')
    start = time.monotonic()
    samples, errors, directions, captured, tiles = [], [], set(), set(), set()
    max_error = 0
    while time.monotonic() - start < args.seconds:
        data = json.loads(game.run(SNAPSHOT))
        data['elapsed'] = round(time.monotonic() - start, 3)
        samples.append(data)
        for c in data['convoys']:
            if c['state'] == 5:
                errors.append('NO_ROUTE')
        for v in data['render']:
            w = ways.get((v['tile_x'], v['tile_y']))
            if not w or not w['diagonal'] or v['direction'] not in (3, 6, 9, 12):
                continue
            directions.add(v['direction'])
            tiles.add((w['x'], w['y']))
            edges = [(.5, 0), (1, .5), (.5, 1), (0, .5)]
            a, b = [edges[k] for k in range(4) if w['ribi'] & (1 << k)]
            dx, dz = b[0] - a[0], b[1] - a[1]
            x, z = v['x'] - w['x'] - a[0], v['z'] - w['y'] - a[1]
            error = abs(x * dz - z * dx) / math.hypot(dx, dz)
            max_error = max(error, max_error)
            if error > .025:
                errors.append({'off_track': error, 'vehicle': v})
            if abs(v['heading_x'] * dz - v['heading_z'] * dx) > .001:
                errors.append({'heading': v})
            if v['direction'] not in captured:
                game.run('debug.pause();return true;')
                frozen = json.loads(game.run('return gui.transport3d_state();'))[0]
                capture('train-' + str(v['direction']), frozen['x'], frozen['y'] + 2.6, frozen['z'])
                captured.add(v['direction'])
                game.run('debug.unpause();return true;')
        time.sleep(.08)
    game.run('debug.pause();return true;')
    if directions != {6, 9} or len(tiles) < 20:
        errors.append({'coverage': sorted(directions), 'tiles': len(tiles)})
    report = {'passed': not errors, 'families': families, 'diagonal_tiles_visited': len(tiles),
              'directions': sorted(directions), 'max_lateral_error': max_error,
              'preview': preview, 'topology': topology, 'errors': errors, 'samples': samples}
    (args.output / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k not in ('samples', 'topology', 'preview')}, indent=2))
    return bool(errors)


if __name__ == '__main__':
    raise SystemExit(main())
