#!/usr/bin/env python3
"""Run the same local save in all three startup modes using a disposable profile."""
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import shutil
import signal
import socket
import subprocess
from tempfile import TemporaryDirectory
import time

from package_pak_migration_sample import sample_files
from start_bus_follow import camera
from validate_scenarios import Game, ROOT


def sample(game):
    # Use simulation statistics in all modes, including a classic run with
    # no 3D renderer. The odometer continues to advance in the viewer.
    data = game.run('''
        local pax=0, mail=0, carried=0, waiting=0, distance=0;
        foreach(c in city_list_x()) {
            pax+=c.get_generated_pax()[0];
            mail+=c.get_generated_mail()[0];
        }
        foreach(h in halt_list_x()) waiting+=h.get_waiting()[0];
        foreach(c in world.get_convoy_list()) distance+=c.get_distance_traveled_total();
        carried=player_x(0).get_transported_pax()[0];
        return world.get_time().ticks+","+distance+","+pax+","+mail+","+carried+","+waiting;
    ''')
    return dict(zip(('ticks', 'distance', 'pax', 'mail', 'carried', 'waiting'), map(int, data.split(','))))


@contextmanager
def session(launcher, profile, mode, log, *options):
    with socket.socket(socket.AF_INET6, socket.SOCK_STREAM) as sock:
        sock.bind(('::1', 0))
        port = sock.getsockname()[1]
    # Exercise the single-user default without a path override.
    assert launcher.resolve().is_relative_to(profile.resolve())
    cmd = [launcher, '--mode', mode, '-lang', 'ja', '-mcp-port', str(port),
           '-nomidi', '-nosound', '-screensize', '1100x700', *options]
    with log.open('w') as stream:
        proc = subprocess.Popen(cmd, stdout=stream, stderr=subprocess.STDOUT)
        try:
            game = Game(port)
            game.run('debug.pause(); gui.close_all_windows();')
            # The debug socket accepts requests before the first world
            # frame. Neither a loading screen nor a zero-sized view is ready.
            deadline = time.monotonic()+25
            while True:
                view = camera(game)
                if view['ticks'] and (view['classic_2d'] or (view['active'] and view['sprite_uploads'])):
                    break
                if time.monotonic() >= deadline:
                    raise TimeoutError(f'No world rendered in {mode}: {view}')
                time.sleep(.1)
            yield game
            if os.name == 'nt':
                # A Windows GUI process has no console to receive SIGINT.
                # Go through the regular quit action so autosave is tested.
                game.run('gui.close_all_windows();gui.open_dialog_tool(1);')
                time.sleep(.7)
                assert game.click_button('Beenden')
                proc.wait(timeout=45)
        finally:
            if proc.poll() is None:
                if os.name == 'nt':
                    proc.terminate()
                else:
                    proc.send_signal(signal.SIGINT)
                try:
                    proc.wait(timeout=25)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                    raise
        assert proc.returncode == 0, (proc.returncode, log)


def advance(game):
    start = sample(game)
    deadline = time.monotonic()+30
    game.run('debug.set_game_speed(6); debug.unpause();')
    try:
        while sample(game)['ticks'] - start['ticks'] < 24000:
            if time.monotonic() >= deadline:
                raise TimeoutError('Clock did not advance')
            time.sleep(.15)
    finally:
        game.run('debug.set_game_speed(1); debug.pause();')
    end = sample(game)
    return {k: end[k]-start[k] for k in start}


def check(game, mode, out):
    classic, viewer = mode == '2d', mode == 'viewer'
    game.run('gui.camera3d(47,2.32,68.15,-35,-17);')
    time.sleep(.3)
    initial = sample(game)
    state = camera(game)
    assert state['classic_2d'] == classic and state['renderer_3d'] != classic, state
    assert state['pak_viewer'] == state['traffic_viewer'] == viewer, state
    assert state['pak_sprites'] == state['active'] == (not classic), state
    if classic:
        game.run('gui.visual3d("enabled",true);')
        state = camera(game)
        assert not state['active'] and not state['renderer_3d']
        assert not any(state[k] for k in ('models','model_generation','sprite_uploads','preview_renders'))
    else:
        assert state['models'] == 2 and state['sprite_uploads'] and not state['model_errors']
    game.capture(out/(mode+'.png'))
    delta = advance(game)
    print(mode, 'models', state['models'], 'changes', delta, flush=True)
    assert delta['distance'] > 0, delta
    if viewer:
        assert all(delta[k] == 0 for k in ('pax','mail','carried','waiting')), delta
    else:
        assert delta['pax'] > 0 and delta['carried'] > 0, delta
    if viewer:
        # F10 switches presentation only. The simulation must remain read-only.
        game.run('gui.visual3d("enabled",false);')
        assert not camera(game)['active'] and camera(game)['traffic_viewer']
        again = advance(game)
        assert again['distance'] > 0 and not any(again[k] for k in ('pax','mail','carried','waiting'))
    saved = game.run('return world.save_game("mode-check") == null;')
    assert saved == (not viewer), (mode, saved)
    return dict(initial=initial, delta=delta, render=state)


def validate(launcher, profile, out, pak):
    save = ROOT / 'assets/scenarios/metropolitan/base.sve'
    source = save.read_bytes()
    models = profile/'pak3d'/'Test models'
    for name, contents in sample_files().items():
        path = models/name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(contents)
    results = {}
    # Existing models must not affect classic startup. The preview shares the
    # same profile so any change to a regular session's files is observable.
    for mode in ('2d','viewer','3d'):
        log = out/(mode+'.log')
        with session(launcher, profile, mode, log, '--pak', pak, '--save', save) as game:
            results[mode] = check(game, mode, out)
        if mode == '2d':
            text = log.read_text(encoding='utf-8', errors='replace')
            assert 'pak3d:' not in text and 'pak-sprites:' not in text
            protected = {p:p.read_bytes() for p in (profile/f'autosave-{pak.name}.sve', profile/'settings.xml',
                         profile/'save/mode-check.sve', profile/'save/.pak-3d-import.sve')}
        if mode == 'viewer':
            assert all(p.read_bytes() == data for p,data in protected.items())
            with session(launcher, profile, mode, out/'resume.log', '--pak', pak, '-pause') as game:
                assert sample(game)['ticks'] == results['2d']['initial']['ticks'] + results['2d']['delta']['ticks']
                assert camera(game)['traffic_viewer']
            assert all(p.read_bytes() == data for p,data in protected.items())
    assert results['2d']['initial'] == results['3d']['initial'] == results['viewer']['initial']
    assert save.read_bytes() == source
    (out/'results.json').write_text(json.dumps(results, indent=2)+'\n')
    print('PASS: three modes, traffic, save protection and read-only resume', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app', type=Path, default=ROOT/'build/Simutrans Pak 3D.app')
    parser.add_argument('--output', type=Path, default=ROOT/'artifacts/pak-modes')
    parser.add_argument('--pak', type=Path, default=ROOT/'engine/simutrans/pak',
                        help='External test pak compatible with the Metropolitan save')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix='pak-modes-', dir=ROOT/'build') as scratch:
        # A real portable installation, separate from the developer's saves.
        root = Path(scratch)
        app = root/args.app.name
        shutil.copytree(args.app, app, symlinks=True)
        test_set = root/args.pak.resolve().name
        test_set.symlink_to(args.pak.resolve(), target_is_directory=True)
        validate(app/'Contents/MacOS/launch-pak-3d', root, args.output, test_set)
        subprocess.run(['codesign','--verify','--strict','--deep',app], check=True)
