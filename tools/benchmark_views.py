#!/usr/bin/env python3
"""Compare native 2D, 3D and cab CPU usage while following one bus at 1x.

Run against a disposable -mcp-port profile (e.g. -scenario airport-express
or -scenario metropolitan). Closes in-game dialogs and advances the simulation.
CPU is process time per wall second, with 100% representing one logical core.
Draw and mesh times are main-thread CPU only. Mesh time is included in draw.
"""
import argparse
import json
import math
from pathlib import Path
import time

from start_bus_follow import camera
from validate_first_person import follow
from validate_scenarios import EXPECTED, Game, SNAPSHOT

MODES = ('2d', '3d', 'first-person', 'no-shadows')
COUNTERS = ('wall_seconds', 'cpu_seconds', 'draw_cpu_seconds', 'mesh_cpu_seconds', 'frames', 'ticks')
RESOLUTION = ('width', 'height', 'pixel_width', 'pixel_height')


def sequence(modes, repeats):
    # Run adjacent pairs in alternating order (ABBA by default) so that the
    # primary 2D/3D comparison is complete before testing the optional modes.
    for i in range(0, len(modes), 2):
        pair = modes[i:i + 2]
        for n in range(repeats):
            yield from (reversed(pair) if n % 2 else pair)


def rates(delta):
    seconds, frames = delta['wall_seconds'], delta['frames']
    result = {'fps': frames / seconds, 'ticks_per_second': delta['ticks'] / seconds}
    for name in ('cpu', 'draw_cpu', 'mesh_cpu'):
        cpu = delta[name + '_seconds']
        result[name + '_percent'] = cpu * 100 / seconds
        result[name + '_ms_per_frame'] = cpu * 1000 / frames
    return {k: round(v, 4) for k, v in result.items()}


def selected(s, mode, cid):
    return (s['active'] == (mode != '2d') and s['viewport_follow_id'] == cid and
            (mode == '2d' or s['follow_id'] == cid) and s['time_multiplier'] == 16 and
            s['first_person'] == (mode == 'first-person') and s['cab_interior'] and
            s['shadows'] == (mode != 'no-shadows') and not s['photo'])


def switch(game, mode, cid):
    game.run(f'gui.visual3d("enabled",{json.dumps(mode != "2d")});'
             f'gui.visual3d("shadows",{json.dumps(mode != "no-shadows")});'
             f'gui.visual3d("first_person",{json.dumps(mode == "first-person")});')
    deadline = time.monotonic() + 6
    while time.monotonic() < deadline:
        time.sleep(.12)
        s = camera(game)
        if selected(s, mode, cid):
            return
    raise RuntimeError(f'Failed to follow bus {cid} in {mode}: {s}')


def sample(game, mode, cid, resolution):
    # Read the vehicle and CPU counters in the same call. Do not poll at all
    # during the timed interval, since RPC handling itself consumes game CPU.
    s = json.loads(game.run(f'local bus={cid};' + r'''
        foreach(c in world.get_convoy_list()) if(c.id==bus) {
            local p=c.get_pos();
            return "{\"state\":"+gui.camera3d_state()+",\"bus\":{\"x\":"+p.x+
                   ",\"y\":"+p.y+",\"z\":"+p.z+",\"kmh\":"+c.get_speed()+"}}";
        }
        throw "Followed bus disappeared";
    '''))
    view = s['state']
    if not selected(view, mode, cid) or any(view[k] != v for k, v in resolution.items()):
        raise RuntimeError(f'View, tracking, speed or resolution changed in {mode}: {view}')
    keys = COUNTERS + ('viewport_follow_id', 'follow_id', 'active', 'first_person', 'shadows',
                       'time_multiplier', 'night', 'triangles')
    keys += tuple(k for k in ('moving_instances', 'moving_instance_vertices', 'streamed_vertices',
                              'static_instances', 'meadow_tiles', 'instance_draws',
                              'model_buffer_bytes', 'scenery_cpu_seconds', 'station_labels')
                  if k in view)
    return {'bus': s['bus'], **{k: view[k] for k in keys}}


def measure(game, mode, cid, args, resolution):
    switch(game, mode, cid)
    time.sleep(args.warmup)
    start = sample(game, mode, cid, resolution)
    time.sleep(args.seconds)
    end = sample(game, mode, cid, resolution)
    delta = {k: end[k] - start[k] for k in COUNTERS}
    delta['ticks'] %= 2**32  # Native world ticks wrap at uint32.
    if (min(delta.values()) < 0 or delta['wall_seconds'] <= 0 or not delta['frames']
            or not delta['ticks'] or not delta['cpu_seconds']):
        raise RuntimeError(f'Counters stalled or reset in {mode}: {delta}')
    return dict(mode=mode, start=start, end=end, delta=delta, **rates(delta))


def benchmark(game, args, report):
    original = report['world']['render']
    paused = game.run('return debug.is_paused();')
    try:
        game.run('gui.visual3d("enabled",true);gui.visual3d("first_person",false);'
                 'gui.visual3d("cab_interior",true);gui.close_all_windows();')
        time.sleep(.3)
        orbit = follow(game, 'bus', args.bus_id)
        cid = report['bus_id'] = orbit['follow_id']
        resolution = report['resolution'] = {k: orbit[k] for k in RESOLUTION}
        game.run('gui.close_all_windows();debug.set_game_speed(1);debug.unpause();')
        print(f'{report["scenario"]} | bus {cid} | {orbit["pixel_width"]}x{orbit["pixel_height"]} px'
              ' | 1x | CPU 100% = one core', flush=True)
        for index, mode in enumerate(report['order'], 1):
            row = measure(game, mode, cid, args, resolution)
            report['samples'].append(row)
            print(f'{index}/{len(report["order"])} {mode:12} {row["cpu_percent"]:6.1f}% CPU'
                  f' {row["fps"]:5.1f} FPS  {row["ticks_per_second"]:6.1f} ticks/s', flush=True)
        # 2D clears the renderer's follow_id but retains the viewport selection.
        # Check that the 3D camera actually reacquires it before stopping.
        switch(game, '3d', cid)
        print('Weighted totals          CPU%      FPS  CPU ms/f  draw ms/f  mesh ms/f   ticks/s')
        for mode in args.modes:
            rows = [r['delta'] for r in report['samples'] if r['mode'] == mode]
            total = {key: sum(r[key] for r in rows) for key in COUNTERS}
            r = report['summary'][mode] = dict(samples=len(rows), **total, **rates(total))
            print(f'{mode:21} {r["cpu_percent"]:7.1f} {r["fps"]:8.1f} {r["cpu_ms_per_frame"]:9.2f}'
                  f' {r["draw_cpu_ms_per_frame"]:10.2f} {r["mesh_cpu_ms_per_frame"]:10.2f}'
                  f' {r["ticks_per_second"]:9.1f}')
    finally:
        pose = ','.join(str(original[k]) for k in ('x', 'y', 'z', 'yaw', 'pitch'))
        game.run('gui.close_all_windows();gui.visual3d("enabled",true);'
                 f'gui.camera3d({pose});gui.visual3d("shadows",{json.dumps(original["shadows"])});'
                 f'gui.visual3d("cab_interior",{json.dumps(original["cab_interior"])});'
                 f'gui.visual3d("photo",{json.dumps(original["photo"])});'
                 f'gui.visual3d("enabled",{json.dumps(original["active"])});'
                 'debug.set_game_speed(1);' + ('debug.pause();' if paused else 'debug.unpause();'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, required=True)
    parser.add_argument('--output', type=Path, required=True, help='Path to the JSON report')
    parser.add_argument('--bus-id', type=int, help='Select a particular bus for repeated runs')
    parser.add_argument('--warmup', type=float, default=3, help='Warm-up seconds per sample')
    parser.add_argument('--seconds', type=float, default=8, help='Measurement seconds per sample')
    parser.add_argument('--repeats', type=int, default=2, help='Samples per mode')
    parser.add_argument('--modes', nargs='+', choices=MODES, default=MODES)
    args = parser.parse_args()
    if (not math.isfinite(args.warmup) or args.warmup < 0 or not math.isfinite(args.seconds)
            or args.seconds <= 0 or args.repeats < 1 or len(set(args.modes)) != len(args.modes)):
        parser.error('Use nonnegative warmup, positive duration/repeats and distinct modes')
    game = Game(args.port)
    world = json.loads(game.run(SNAPSHOT))
    size = tuple(world[k] for k in ('width', 'height', 'towns'))
    scenario = next((k for k, v in EXPECTED.items() if v == size), str(size))
    required = COUNTERS + RESOLUTION + ('viewport_follow_id', 'time_multiplier', 'shadows')
    missing = set(required) - world['render'].keys()
    if missing:
        parser.error(f'Missing benchmark counters: {sorted(missing)}')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    report = dict(passed=False, scenario=scenario, world=world, warmup_seconds=args.warmup,
                  measurement_seconds=args.seconds, repeats=args.repeats,
                  order=list(sequence(args.modes, args.repeats)), samples=[], summary={})
    try:
        benchmark(game, args, report)
        report['passed'] = True
    except Exception as exc:
        report['error'] = str(exc)
        raise
    finally:
        args.output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
