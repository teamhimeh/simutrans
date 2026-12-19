#!/usr/bin/env python3
"""Compare GPU screenshots on the same paused saves, without using a player's profile.

Pass --app "path/to/Simutrans Pak 3D.app" --port PORT --output baseline. Repeat with
another build, a fresh output folder and --reference baseline. The Metropolitan
fixture uses a separate test pak. Optionally pass --flight-save airport-express.sve to both
runs using a native Airport Express save with a plane at altitude >2 tiles.
Use --meadow-only with this save for three low-level views of the runway verge.
Comparison requires ffmpeg. The specified loopback port must be unused.
"""
import argparse
from contextlib import contextmanager
from hashlib import sha256
import json
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import time

from start_bus_follow import camera, fleet
from validate_scenarios import Game, ROOT


@contextmanager
def launch(args, save, name):
    # Refuse to connect to a game already using this debug port.
    for family, host in ((socket.AF_INET, '127.0.0.1'), (socket.AF_INET6, '::1')):
        with socket.socket(family) as test:
            test.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            test.bind((host, args.port))
    with tempfile.TemporaryDirectory(dir=args.output) as folder, \
            (args.output / (name + '.log')).open('wb') as log:
        profile = Path(folder).resolve()
        (profile / 'save').mkdir()
        shutil.copyfile(save, profile / 'save/fixture.sve')
        test_pak = profile / 'simutrans/pak'
        test_pak.parent.mkdir()
        test_pak.symlink_to(args.pak.resolve(), target_is_directory=True)
        exe = args.app / 'Contents/MacOS/launch-pak-3d'
        cmd = [str(exe), '--mode', '3d', '--pak', str(test_pak), '-lang', 'en', '-set_userdir', str(profile) + '/',
               '-nomidi', '-nosound', '-screensize', '1280x800', '-mcp-port',
               str(args.port), '-load', 'fixture', '-pause']
        process = subprocess.Popen(cmd, stdout=log, stderr=log)
        game = Game(args.port)
        try:
            if not game.run('return debug.is_paused();') or process.poll() is not None:
                raise RuntimeError('Expected a paused test game')
            yield game
            game.run('gui.visual3d("photo",false);gui.close_all_windows();gui.open_dialog_tool(1);')
            time.sleep(.6)
            if not game.click_button('Beenden') or process.wait(timeout=20):
                raise RuntimeError('Test game failed to quit normally')
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)


def difference(image, reference, width, height):
    # Subtract decoded RGB channels without resizing or subsampling chroma.
    delta = subprocess.check_output([
        'ffmpeg', '-v', 'error', '-i', str(image), '-i', str(reference),
        '-filter_complex', '[0:v]format=gbrp[a];[1:v]format=gbrp[b];[a][b]blend=all_mode=difference',
        '-f', 'rawvideo', '-pix_fmt', 'rgb24', 'pipe:1'])
    if len(delta) != width * height * 3:
        raise ValueError(f'Unexpected capture size for {image}')
    changed = delta.translate(bytes(int(i > 8) for i in range(256)))
    return {'mean_abs_error_8bit': sum(delta) / len(delta), 'peak_error_8bit': max(delta),
            'channels_over_8_fraction': sum(changed) / len(delta)}


def views(name, vehicles):
    if name == 'meadow':
        # Airport Express has level grass beside the west runway at y=.90.
        # Set the eye just above the grass, facing away from the map edge.
        yield 'meadow-close', (42.53, .968, 22.15, 13, -15), False, True
        yield 'meadow-wide', (45.7, 1.13, 22.31, -163, -9), False, True
        yield 'meadow-no-shadows', (42.53, .968, 22.15, 13, -15), False, False
    elif name == 'metropolitan':
        # Fixed positions in the native, pre-populated Metropolitan save.
        if len(vehicles) != 31:
            raise RuntimeError('Expected 30 buses and one train')
        stop = (89.72, 1.35, 76, -58, -12)
        rail = (81.6, 1.6, 98.1, -55, -15)
        yield 'buses', stop, False, True
        yield 'buses-night', stop, True, True
        yield 'crossing', (90.3, 2.6, 79.6, -85, -34), False, True
        yield 'train', rail, False, True
        yield 'train-night', rail, True, True
        yield 'train-no-shadows', rail, False, False
    else:
        plane = next((v for v in vehicles if v['waytype'] == 16 and v['altitude'] > 2), None)
        if not plane:
            raise RuntimeError('Expected an Airport Express save with a plane above 2 tiles')
        pose = (plane['x'] - 1.15, plane['y'] + .60, plane['z'] - .375, 18, -24)
        yield 'aircraft', pose, False, True
        yield 'aircraft-night', pose, True, True
        ground = next((v for v in vehicles if v['waytype'] == 16 and not v['airborne']), None)
        if ground:
            taxi = (ground['x'] + .98, ground['y'] + .49, ground['z'] - 1.13, 131, -15)
            yield 'runway', taxi, False, True


def capture(args, name, save):
    with launch(args, save, name) as game:
        vehicles = fleet(game)
        for v in vehicles:
            v.pop('screen_x')
            v.pop('screen_y')
        scene = dict(save_sha256=sha256(save.read_bytes()).hexdigest(), vehicles=vehicles,
                     ticks=camera(game)['ticks'], views={})
        for key, pose, night, shadows in views(name, vehicles):
            game.run('gui.close_all_windows();gui.visual3d("photo",true);'
                     f'gui.visual3d("night",{json.dumps(night)});'
                     f'gui.visual3d("shadows",{json.dumps(shadows)});'
                     f'gui.camera3d({",".join(map(str, pose))});')
            time.sleep(.75)
            s = camera(game)
            if (not s['active'] or s['ticks'] != scene['ticks'] or not s['photo']
                    or s['night'] != night or s['shadows'] != shadows):
                raise RuntimeError(f'Unstable or wrong camera state in {key}')
            scene['views'][key] = {k: s[k] for k in ('x', 'y', 'z', 'yaw', 'pitch', 'night',
                                                       'shadows', 'pixel_width', 'pixel_height',
                                                       'fov', 'msaa')}
            game.capture(args.output / (key + '.png'))
            print('Captured', key, flush=True)
        return scene


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--app', type=Path, required=True)
    p.add_argument('--pak', type=Path, default=ROOT / 'engine/simutrans/pak')
    p.add_argument('--port', type=int, required=True)
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--reference', type=Path)
    p.add_argument('--flight-save', type=Path)
    p.add_argument('--meadow-only', action='store_true', help='Test the grass near the runway')
    args = p.parse_args()
    if args.meadow_only and not args.flight_save:
        p.error('--meadow-only needs the Airport Express --flight-save')
    if args.reference and args.output.resolve() == args.reference.resolve():
        p.error('Use a fresh output directory for comparison')
    saves = {'metropolitan': ROOT / 'assets/scenarios/metropolitan/base.sve'}
    if args.meadow_only:
        saves = {'meadow': args.flight_save}
    elif args.flight_save:
        saves['airport-express'] = args.flight_save
    args.output.mkdir(parents=True, exist_ok=True)
    scenes = {name: capture(args, name, path) for name, path in saves.items()}
    (args.output / 'scenes.json').write_text(json.dumps(scenes, indent=2) + '\n')
    if not args.reference:
        return
    reference = json.loads((args.reference / 'scenes.json').read_text())
    if reference != scenes:
        raise AssertionError('Save, vehicle poses, ticks, resolution or camera mismatch')
    results = {}
    for scene in scenes.values():
        for key, view in scene['views'].items():
            filename = key + '.png'
            stats = difference(args.output / filename, args.reference / filename,
                               view['pixel_width'], view['pixel_height'])
            results[key] = stats
            print(key, stats, flush=True)
    (args.output / 'comparison.json').write_text(json.dumps(results, indent=2) + '\n')
    # Allow numerical rounding at geometric edges and animated distant water.
    for key, stats in results.items():
        if stats['mean_abs_error_8bit'] > .1 or stats['channels_over_8_fraction'] > .001:
            raise AssertionError(f'Visible changes in {key}: {stats}')


if __name__ == '__main__':
    main()
