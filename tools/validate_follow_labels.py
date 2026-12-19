#!/usr/bin/env python3
"""Check nearby station names and waiting bars while following a Metropolitan bus.

Record the old build with --app PATH --port PORT --output OLD. Repeat on the
new build with --output NEW --reference OLD. Uses a temporary profile, an
unused loopback port, the bundled paused save and ffmpeg for pixel checks.
"""
import argparse
import json
from pathlib import Path
import subprocess
import time

from start_bus_follow import camera, fleet
from validate_display import CONTROL, STATIONS, STYLES
from validate_gpu_vehicles import launch
from validate_scenarios import ROOT


POSE = ('x', 'y', 'z', 'yaw', 'pitch', 'fov')
COUNTS = ('station_labels', 'filtered_stops', 'text_labels', 'vehicle_labels')
BUS = 11  # Eastbound with several stops ahead at different distances.


def wait(game, matches):
    # GUI changes are queued. Require two separately rendered, stable samples.
    limit = time.monotonic() + 6
    previous = None
    while time.monotonic() < limit:
        time.sleep(.12)
        state = camera(game)
        state.setdefault('filtered_stops', 0)  # Pre-filter builds.
        if matches(state):
            if previous and state['frames'] > previous['frames'] and all(
                    state[k] == previous[k] for k in POSE + COUNTS):
                return state
            previous = state
        else:
            previous = None
    raise AssertionError(f'Unstable or unexpected state: {state}')


def follow(game):
    def bus():
        return next(v for v in fleet(game) if v['id'] == BUS and v['waytype'] == 1)

    target = bus()
    game.run('gui.close_all_windows();gui.visual3d("photo",false);gui.visual3d("help",false);'
             f'gui.camera3d({target["x"]},{target["y"] + 3.7},{target["z"]},-90,-90);')
    wait(game, lambda s: s['active'] and abs(s['x'] - target['x']) < .01)
    target = bus()
    game.run(f'gui.click({target["screen_x"]},{target["screen_y"]});')
    for _ in range(10):
        time.sleep(.2)
        if game.click_button('follow me'):
            break
    else:
        raise AssertionError('No Follow button for the Metropolitan test bus')
    wait(game, lambda s: s['follow_id'] == BUS)
    game.run('gui.close_all_windows();')


def station_settings(game, mask):
    """Operate the real name-style and waiting-bar buttons in Display settings."""
    def widget(kind, name=''):
        return game.run(f'local kind="{kind}",name={json.dumps(name)},choices=0;\n' + CONTROL)

    game.run('gui.open_dialog_tool(7);')
    time.sleep(.5)
    widget('tab', f'tab_{STATIONS}_x')
    time.sleep(.25)
    assert int(widget('active')) == STATIONS
    current = camera(game)['show_names']
    while (current & 13) != (mask & 13):
        widget('button')  # Unlabelled name-style arrow.
        style = STYLES[(STYLES.index(current & 13) + 1) % len(STYLES)]
        current = (current & 18) | style
        wait(game, lambda s: s['show_names'] == current)
    if (current ^ mask) & 2:
        widget('button', 'show waiting bars')
        wait(game, lambda s: s['show_names'] == mask)
    game.run('gui.close_all_windows();')


def capture(args):
    views = {}
    with launch(args, ROOT / 'assets/scenarios/metropolitan/base.sve', 'labels') as game:
        ticks = camera(game)['ticks']

        def record(name, *, cab=False, photo=False, mask=3, following=True, image=True):
            s = wait(game, lambda s: s['active'] and s['photo'] == photo and
                     s['first_person'] == cab and s['show_names'] == mask and
                     s['follow_id'] == s['viewport_follow_id'] == (BUS if following else 0))
            assert s['ticks'] == ticks, 'Simulation advanced during capture'
            keys = POSE + COUNTS + ('ticks', 'pixel_width', 'pixel_height', 'show_names',
                                    'follow_id', 'first_person', 'photo')
            views[name] = {k: s[k] for k in keys}
            if image:
                game.capture(args.output / f'{name}.png')
            print(name, s['station_labels'], 'shown,', s['filtered_stops'], 'filtered', flush=True)
            return views[name]

        follow(game)
        record('default', image=False)
        game.run('gui.right_drag(640,400,640,310);')  # Look farther along the street.
        exterior = record('exterior')
        game.run('gui.visual3d("first_person",true);')
        record('cab', cab=True)
        game.run('gui.visual3d("photo",true);')
        record('photo', cab=True, photo=True, image=False)
        game.run('gui.visual3d("photo",false);gui.visual3d("first_person",false);')
        assert record('restored', image=False) == exterior
        station_settings(game, 2)
        record('bars', mask=2)
        station_settings(game, 0)
        record('hidden', mask=0)
        station_settings(game, 3)
        game.run(f'gui.camera3d({",".join(str(exterior[k]) for k in POSE[:5])});')
        record('free', following=False)
    return views


def bar_pixels(output):
    # Only the waiting bars change. Exclude the toolbars and status line.
    delta = subprocess.check_output([
        'ffmpeg', '-v', 'error', '-i', str(output / 'bars.png'), '-i', str(output / 'hidden.png'),
        '-filter_complex', '[0:v]format=gbrp[a];[1:v]format=gbrp[b];'
        '[a][b]blend=all_mode=difference,crop=iw:ih*0.77:0:ih*0.15,format=gray',
        '-f', 'rawvideo', '-pix_fmt', 'gray', 'pipe:1'])
    return sum(delta.translate(bytes(int(i > 48) for i in range(256))))


def check(result, reference):
    views = result['views']
    exterior = views['exterior']
    for key in ('bars', 'hidden', 'free'):
        assert all(abs(views[key][k] - exterior[k]) < .001 for k in POSE), key
    for key in ('hidden', 'photo'):
        assert views[key]['station_labels'] == views[key]['filtered_stops'] == 0, key
    assert views['bars']['station_labels'] == 0
    assert views['bars']['filtered_stops'] == exterior['filtered_stops']
    assert views['free']['filtered_stops'] == 0
    assert views['free']['station_labels'] == exterior['station_labels'] + exterior['filtered_stops']
    assert result['bar_pixels'] > 0, 'No waiting bars visible'
    if reference:
        for key, view in views.items():
            old = reference['views'][key]
            for k in view.keys() - {'station_labels', 'filtered_stops'}:
                assert old[k] == view[k], (key, k, old[k], view[k])
            if view['show_names'] & 1:
                assert old['station_labels'] == view['station_labels'] + view['filtered_stops'], key
        for key in ('exterior', 'cab'):
            assert views[key]['station_labels'] > 0 and views[key]['filtered_stops'] > 0, key
        assert result['bar_pixels'] < reference['bar_pixels'], 'Distant waiting bars remain'


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--app', type=Path, required=True)
    p.add_argument('--port', type=int, required=True)
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--reference', type=Path)
    args = p.parse_args()
    if args.reference and args.reference.resolve() == args.output.resolve():
        p.error('Use a different output folder for comparison')
    reference = json.loads((args.reference / 'results.json').read_text()) if args.reference else None
    args.output.mkdir(parents=True, exist_ok=True)
    result = {'views': capture(args), 'bar_pixels': bar_pixels(args.output)}
    (args.output / 'results.json').write_text(json.dumps(result, indent=2) + '\n')
    check(result, reference)
    print('PASS, waiting bar pixels:', result['bar_pixels'])


if __name__ == '__main__':
    main()
