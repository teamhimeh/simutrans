#!/usr/bin/env python3
"""Check road connection arrows using the real Traffic tab on Airport Express.

Launch a disposable profile with -scenario airport-express -lang en -screensize
1280x800 -set_userdir ... -mcp-port ... . The test closes the in-game dialogs
and temporarily pauses and repositions the camera. --pixels also checks the
rendered PNGs (requires ffmpeg), independently of the overlay counters.
"""
import argparse
import json
from pathlib import Path
import subprocess
import time

from validate_display import CONTROL, TRAFFIC
from validate_scenarios import Game, SNAPSHOT


def frame(path):
    # The native GPU capture may be Retina-sized. Projected coordinates are
    # in logical pixels, so decode to the size of the game viewport.
    return subprocess.check_output([
        'ffmpeg', '-v', 'error', '-i', str(path), '-vf', 'scale=1280:800',
        '-f', 'rawvideo', '-pix_fmt', 'rgb24', 'pipe:1'])


def check_pixels(game, output, report):
    images = {name: frame(output / f'{name}.png') for name in ('off', 'all', 'oneway', 'off-again')}
    # The ordinary street at x=26 runs both ways. The two expressway
    # carriageways run in opposite directions, depending on driving side.
    east_y, west_y = (49, 50) if game.run('return settings.get_drive_on_left();') else (50, 49)
    street = [(26, y) for y in (47, 48, 51)]
    probes = {'north': (0, -1, (255, 144, 0), street),
              'south': (0, 1, (255, 0, 255), street),
              'east': (1, 0, (0, 255, 255), [(x, east_y) for x in (29, 30, 31)]),
              'west': (-1, 0, (255, 255, 0), [(x, west_y) for x in (29, 30, 31)])}
    counts = report['arrow_pixels'] = {}
    for direction, (dx, dy, rgb, tiles) in probes.items():
        # 0.6.5 drew pale yellow in every direction without loading the pak.
        if report['ribi_pak'] is None:
            rgb = (255, 239, 135)
        offsets = []
        for x, y in tiles:
            pos = game.run(f'local p=gui.project3d(coord3d({x},{y},0)); return p.x+","+p.y;')
            cx, cy = map(int, pos.split(','))
            if not (40 <= cx < 1240 and 80 <= cy < 730):
                raise AssertionError(f'Probe outside the visible road: {(x, y, cx, cy)}')
            # Sample only the expected half of each tile. A road tint or an
            # arrow pointing in the wrong direction must not pass this test.
            for ahead in range(5, 38):
                for side in range(-12, 13):
                    col = cx + ahead * dx - side * dy
                    row = cy + ahead * dy + side * dx
                    offsets.append((row * 1280 + col) * 3)
        counts[direction] = {name: sum(all(abs(image[i+c] - rgb[c]) < 40 for c in range(3))
                                       for i in offsets)
                             for name, image in images.items()}
        print(direction, counts[direction], flush=True)
        for name, count in counts[direction].items():
            expected = name == 'all' or (name == 'oneway' and dx != 0)
            if (expected and count < 150) or (not expected and count > 30):
                raise AssertionError(f'Unexpected {direction} arrow pixels in {name}: {count}')


def validate(game, output, report, pixels):
    def state():
        return json.loads(game.run('return gui.camera3d_state();'))

    def widget(kind, name=''):
        return game.run(f'local kind="{kind}",name={json.dumps(name)},choices=0;\n' + CONTROL)

    def wait(test):
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            time.sleep(.12)
            if test():
                return
        raise TimeoutError(f'Road display did not settle: {state()}')

    def switch(arrows, oneway):
        game.run('gui.close_all_windows();gui.open_dialog_tool(7);')
        wait(lambda: game.run('foreach(w in gui.get_windows()) if(w.top)return true;return false;'))
        widget('tab', f'tab_{TRAFFIC}_x')
        wait(lambda: int(widget('active')) == TRAFFIC)
        for label, key, desired in [
                ('show directions only for oneway roads', 'oneway_only', oneway),
                ('show connected directions', 'road_arrows', arrows)]:
            if state()[key] != desired:
                widget('button', label)
                wait(lambda: state()[key] == desired)
        if arrows and not oneway:
            game.capture(output / 'traffic-tab.png')
        game.run('gui.close_all_windows();')

    def check(name, arrows, oneway, photo=False):
        def matches():
            s = state()
            return (s['road_arrows'] == arrows and s['oneway_only'] == oneway and
                    s['photo'] == photo and bool(s[counter]) == (arrows and not photo))
        wait(matches)
        count = state()[counter]
        wait(lambda: matches() and state()[counter] == count)
        report['arrow_counts'][name] = count
        if not photo:
            game.capture(output / f'{name}.png')
        print(f'PASS {name}: {count} arrows', flush=True)
        return count

    initial = state()
    report['ribi_pak'] = initial.get('ribi_pak')
    if 'ribi_pak' in initial and initial['ribi_pak'] is not True:
        raise AssertionError('The game failed to load misc.RibiArrow.pak')
    counter = 'road_arrow_count' if 'road_arrow_count' in initial else 'arrow_count'
    report['counter'] = counter
    paused = game.run('return debug.is_paused();')
    game.run('debug.pause();gui.close_all_windows();gui.visual3d("photo",false);'
             'gui.camera3d(29,12,50,-90,-90);')
    try:
        switch(False, False)
        check('off', False, False)
        switch(True, False)
        all_roads = check('all', True, False)
        switch(True, True)
        filtered = check('oneway', True, True)
        if not 0 < filtered < all_roads:
            raise AssertionError('The filter did not isolate the one-way roads')
        game.run('gui.visual3d("photo",true);')
        check('photo', True, True, True)
        game.run('gui.visual3d("photo",false);')
        if check('photo-exit', True, True) != filtered:
            raise AssertionError('Photo mode changed the one-way arrows')
        switch(False, False)
        check('off-again', False, False)
        if pixels:
            check_pixels(game, output, report)
    finally:
        game.run('gui.visual3d("photo",false);')
        try:
            switch(initial['road_arrows'], initial['oneway_only'])
        finally:
            camera = ','.join(str(initial[k]) for k in ('x', 'y', 'z', 'yaw', 'pitch'))
            game.run(f'gui.close_all_windows();gui.visual3d("photo",{json.dumps(initial["photo"])});'
                     f'gui.camera3d({camera});' + ('' if paused else 'debug.unpause();'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', required=True, type=int)
    parser.add_argument('--output', type=Path, default=Path('artifacts/ribi'))
    parser.add_argument('--pixels', action='store_true', help='Verify pixels in the GPU screenshots')
    args = parser.parse_args()
    game = Game(args.port)
    world = json.loads(game.run(SNAPSHOT))
    s = world['render']
    if ((world['width'], world['height'], world['towns']) != (160, 120, 6)
            or (s['width'], s['height']) != (1280, 800) or not s['active']
            or s['reservations'] or s['follow_id'] or s['underground']):
        parser.error('Expected the default Airport Express 3D test profile at 1280x800')
    args.output.mkdir(parents=True, exist_ok=True)
    report = {'passed': False, 'arrow_counts': {}}
    try:
        validate(game, args.output, report, args.pixels)
        report['passed'] = True
    except Exception as exc:
        report['error'] = str(exc)
        raise
    finally:
        (args.output / 'results.json').write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
