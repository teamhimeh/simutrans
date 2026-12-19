#!/usr/bin/env python3
"""Check a running Simutrans Pak 3D test profile on the local debug port.

Do not point this at a player's session. All windows are closed for captures.
"""
import argparse
import json
import time
from pathlib import Path

from start_bus_follow import camera
from validate_scenarios import Game


def check(game, output):
    output.mkdir(parents=True, exist_ok=True)
    initial = camera(game)
    assert initial['active'] and initial['pak_sprites'] and not initial['models']
    assert not initial['follow_id'], 'Start with a free camera'
    paused = game.run('return debug.is_paused();')
    game.run('debug.pause(); gui.close_all_windows();')
    frames = {}

    def capture(label, active=True, night=False):
        until = time.monotonic() + 12
        while True:
            current = camera(game)
            if current['active'] == active and (not active or current['night'] == night):
                break
            if time.monotonic() >= until:
                raise TimeoutError(label)
            time.sleep(.10)
        assert not current['models'] and current['pak_sprites']
        if active:
            for k in ('sprite_uploads', 'sprite_ground', 'sprite_buildings', 'triangles'):
                assert current[k] > 0, (label, k)
            assert not current['sprite_dropped'] and 0 < current['sprite_pages'] <= 64
        path = output / (label + '.png')
        game.capture(path)
        assert path.stat().st_size > 1000
        frames[label] = current

    def option(name, value):
        game.run(f'gui.visual3d("{name}",{str(value).lower()});')

    try:
        option('photo', True)
        option('night', False)
        capture('day')
        option('night', True)
        capture('night', night=True)
        assert (output/'day.png').read_bytes() != (output/'night.png').read_bytes()
        option('photo', False)
        option('night', False)
        option('enabled', False)
        capture('2d', active=False)
        option('enabled', True)
        capture('3d')
        assert len({v['ticks'] for v in frames.values()}) == 1, 'Display changes advanced the simulation'
        assert frames['day']['sprite_uploads'] == frames['night']['sprite_uploads']
        (output/'frames.json').write_text(json.dumps(frames, indent=2))
    finally:
        option('enabled', True)
        option('night', initial['night'])
        option('photo', initial['photo'])
        game.run('debug.pause();' if paused else 'debug.unpause();')
    print(f"PASS: day/night, 2D/3D, {frames['day']['sprite_uploads']} textures, "
          f"{frames['day']['sprite_pages']} pages, zero dropped, zero OBJ models")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, required=True)
    parser.add_argument('--output', type=Path, default=Path('artifacts/pak-sprites/validation'))
    args = parser.parse_args()
    check(Game(args.port), args.output)
