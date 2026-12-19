#!/usr/bin/env python3
"""Observe a real aircraft from taxi to landing on Airport Express.

Use a dedicated English game with -scenario airport-express and -mcp-port.
This selects the aircraft via its Follow button and advances the simulation.
"""
import argparse
import json
import math
from pathlib import Path
import time

from start_bus_follow import camera, fleet
from validate_scenarios import Game


def follow_aircraft(game, aircraft_id, retries=3):
    game.run('gui.visual3d("photo",false);gui.close_all_windows();debug.pause();')
    aircraft = [v for v in fleet(game) if v['waytype'] == 16 and
                (not aircraft_id or v['id'] == aircraft_id)]
    for v in aircraft:
        game.run(f'''gui.close_all_windows();
                     gui.camera3d({v["x"]},{v["y"] + 5},{v["z"]},-90,-90);''')
        time.sleep(.4)
        target = next(p for p in fleet(game) if p['id'] == v['id'])
        game.run(f'gui.click({target["screen_x"]},{target["screen_y"]});')
        for _ in range(6):
            time.sleep(.2)
            if game.click_button('follow me'):
                for _ in range(10):
                    time.sleep(.1)
                    state = camera(game)
                    if state['follow_id'] == v['id']:
                        game.run('gui.close_all_windows();')
                        return v['id']
                break
    if retries and aircraft:
        # A gate or another plane can cover the requested aircraft. Move out
        # of the stand before retrying the native click.
        game.run('gui.close_all_windows();debug.set_game_speed(4);debug.unpause();')
        time.sleep(2)
        return follow_aircraft(game, aircraft_id, retries - 1)
    raise AssertionError('No matching aircraft Follow button. Check the English UI and query tool.')


def flight_phase(previous, vehicle):
    if vehicle['airborne'] != previous['airborne']:
        return 'takeoff' if vehicle['airborne'] else 'landing'
    if vehicle['direction'] != previous['direction']:
        return 'air-turn' if vehicle['airborne'] else 'taxi-turn'
    if vehicle['airborne'] and vehicle['altitude'] > 4:
        return 'flight'
    if not vehicle['airborne'] and any(vehicle[k] != previous[k] for k in ('x', 'z')):
        return 'taxi'
    return None


def observe(game, aircraft_id, seconds, speed, output, capture):
    cid = follow_aircraft(game, aircraft_id)
    game.run(f'debug.set_game_speed({speed});debug.unpause();')
    print(f'Following aircraft {cid} at {speed}x', flush=True)
    samples = []
    start = time.monotonic()
    last_capture = set()
    while time.monotonic() - start < seconds:
        data = json.loads(game.run(
            r'return "{\"camera\":"+gui.camera3d_state()+",\"vehicles\":"+gui.transport3d_state()+"}";'))
        state = data['camera']
        vehicle = next((v for v in data['vehicles'] if v['id'] == cid), None)
        if state['follow_id'] != cid or vehicle is None:
            raise AssertionError('Aircraft disappeared or Follow was released')
        elapsed = round(time.monotonic() - start, 4)
        previous = samples[-1]['vehicle'] if samples else vehicle
        samples.append(dict(elapsed=elapsed, camera={k: state[k] for k in (
            'x', 'y', 'z', 'yaw', 'pitch', 'width', 'height', 'follow_id', 'follow_distance', 'fps')},
                            vehicle=vehicle))
        phase = flight_phase(previous, vehicle)
        if phase and phase not in last_capture:
            print(f'{elapsed:.1f}s {phase}, {vehicle["x"]:.2f},{vehicle["z"]:.2f}', flush=True)
            if capture:
                game.capture(output / f'{phase}.png')
            last_capture.add(phase)
        time.sleep(.01)
    return samples


def validate(samples):
    if len(samples) < 2:
        raise ValueError('Need at least two observations')
    first = samples[0]['camera']
    phases = dict.fromkeys(('taxi', 'taxi-turn', 'takeoff', 'flight', 'air-turn', 'landing'), 0)
    errors = set()
    vehicles = [s['vehicle'] for s in samples]
    axes = ('screen_x', 'screen_y')
    spans = [max(v[k] for v in vehicles) - min(v[k] for v in vehicles) for k in axes]
    max_jump = max_turn = travel = backsteps = 0
    intervals = []
    cardinal = {1: (0, -1), 2: (1, 0), 4: (0, 1), 8: (-1, 0)}
    for a, b in zip(samples, samples[1:]):
        prev, v, c = a['vehicle'], b['vehicle'], b['camera']
        if c['follow_id'] != first['follow_id'] or v['id'] != c['follow_id'] or v['waytype'] != 16:
            errors.add('Aircraft selection changed')
        if any(abs(c[k] - first[k]) > .001 for k in ('yaw', 'pitch', 'follow_distance')):
            errors.add('Orbit or zoom changed without input')
        phase = flight_phase(prev, v)
        if phase:
            phases[phase] += 1
        dt = b['elapsed'] - a['elapsed']
        intervals.append(dt * 1000)
        max_jump = max(max_jump, *(abs(v[k] - prev[k]) for k in axes))
        travel += math.hypot(v['x'] - prev['x'], v['z'] - prev['z'])
        # The heading takes time to come around after a runway reversal.
        # Check forward travel only on established straight runs.
        if prev['direction'] == v['direction'] and v['direction'] in cardinal:
            dx, dz = cardinal[v['direction']]
            if v['heading_x'] * dx + v['heading_z'] * dz > .99:
                backsteps += (v['x'] - prev['x']) * dx + (v['z'] - prev['z']) * dz < -.001
        # Detect abrupt turns across the angular wrap as well as 90/180
        # degree turns on one runway tile. A screenshot can skip many frames.
        if dt < .1:
            x0, z0 = prev['heading_x'], prev['heading_z']
            x1, z1 = v['heading_x'], v['heading_z']
            angle = math.atan2(z0 * x1 - x0 * z1, x0 * x1 + z0 * z1)
            max_turn = max(max_turn, abs(math.degrees(angle)))
    for phase, count in phases.items():
        if not count:
            errors.add(f'Missing {phase}. Record a longer flight.')
    if travel < 80:
        errors.add('The aircraft did not travel between the airports')
    if max_turn > 35:
        errors.add('Aircraft snapped to a new heading')
    if backsteps:
        errors.add('Aircraft moved backwards on a straight run')
    # Projection truncates screen coordinates to integer pixels.
    if max(spans) > 1:
        errors.add('Aircraft drifted relative to the camera')
    if any(abs(v['screen_x'] - first['width']/2) > first['width']*.1 or
           abs(v['screen_y'] - first['height']/2) > first['height']*.1 for v in vehicles):
        errors.add('Aircraft is not framed near the screen centre')
    intervals.sort()
    return dict(passed=not errors, errors=sorted(errors), aircraft_id=first['follow_id'],
                samples=len(samples), seconds=samples[-1]['elapsed'], phases=phases,
                screen=[first['width'], first['height']],
                travel_tiles=round(travel, 2), straight_backsteps=backsteps,
                max_altitude=max(v['altitude'] for v in vehicles), span_x_px=spans[0], span_y_px=spans[1],
                max_screen_jump_px=max_jump, max_turn_under_100ms_deg=round(max_turn, 2),
                p95_interval_ms=round(intervals[math.ceil(.95 * len(intervals)) - 1], 1),
                max_interval_ms=round(intervals[-1], 1))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--port', type=int)
    source.add_argument('--samples', type=Path, help='Recheck a saved samples.json')
    parser.add_argument('--aircraft-id', type=int)
    parser.add_argument('--speed', type=int, default=1)
    parser.add_argument('--seconds', type=float, default=120)
    parser.add_argument('--capture', action='store_true',
                        help='Capture each phase once. PNG encoding can delay frame sampling.')
    parser.add_argument('--output', type=Path, default=Path('artifacts/air-follow'))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    if args.samples:
        samples = json.loads(args.samples.read_text())
    else:
        game = Game(args.port)
        paused = game.run('return debug.is_paused();')
        try:
            samples = observe(game, args.aircraft_id, args.seconds, args.speed, args.output, args.capture)
            (args.output / 'samples.json').write_text(json.dumps(samples))
        finally:
            game.run('debug.set_game_speed(1);' + ('debug.pause();' if paused else 'debug.unpause();'))
    report = validate(samples)
    (args.output / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return not report['passed']


if __name__ == '__main__':
    raise SystemExit(main())
