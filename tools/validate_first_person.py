#!/usr/bin/env python3
"""Exercise first-person tracking in a disposable 3D session with -mcp-port.

Start in starter-valley for bus and train, airport-express for aircraft or
coastal-region for a ferry.
Uses the actual convoy controls, closes dialogs, advances the simulation
and restores normal speed. Does not load a map or write a game save.
"""
import argparse
import json
import math
from pathlib import Path
import statistics
import time

from start_bus_follow import camera, fleet
from validate_scenarios import EXPECTED, Game, SNAPSHOT

WAYTYPE = {'bus': 1, 'train': 2, 'ship': 3, 'aircraft': 16}
SCENARIOS = {'starter-valley': ['bus', 'train'], 'airport-express': ['aircraft'],
             'coastal-region': ['ship']}


def wait_mode(game, cid, first_person):
    deadline = time.monotonic() + 3
    while time.monotonic() < deadline:
        time.sleep(.1)
        state = camera(game)
        if state['follow_id'] == cid and state['first_person'] == first_person:
            return state
    raise AssertionError(('Expected convoy, first person', cid, first_person, state))


def follow(game, kind, convoy_id=None):
    # Click a paused vehicle from directly above. At a station the click can
    # hit another window, so check the actual handle before using its buttons.
    for attempt in range(4):
        if attempt:
            game.run('gui.close_all_windows();debug.set_game_speed(4);debug.unpause();')
            time.sleep(1.5)
        game.run('debug.pause();gui.visual3d("photo",false);gui.close_all_windows();')
        candidates = [v for v in fleet(game) if v['waytype'] == WAYTYPE[kind]
                      and (convoy_id is None or v['id'] == convoy_id)]
        for v in sorted(candidates, key=lambda v: (not v['airborne'], v['id'])):
            game.run(f'''gui.close_all_windows();
                         gui.camera3d({v["x"]},{v["y"] + 4},{v["z"]},-90,-90);''')
            time.sleep(.4)
            target = next(p for p in fleet(game) if p['id'] == v['id'])
            game.run(f'gui.click({target["screen_x"]},{target["screen_y"]});')
            time.sleep(.35)
            if game.click_button('follow me'):
                time.sleep(.35)
                state = camera(game)
                if state['follow_id'] == v['id']:
                    assert not state['first_person'], 'Follow started in first person'
                    return state
    raise AssertionError(f'Could not select a {kind} through the Follow button')


def angle(a, b):
    return abs(math.remainder(a - b, 360))


def drive(game, cid, kind, args):
    game.run(f'gui.visual3d("photo",true);debug.set_game_speed({args.speed});debug.unpause();')
    start = time.monotonic()
    previous = None
    travel = 0
    samples, aligned, offsets = [], [], []
    captured = False
    while time.monotonic() - start < args.timeout:
        # Read both states in one frame so fast aircraft cannot outrun the test.
        frame = json.loads(game.run(
            r'return "{\"camera\":"+gui.camera3d_state()+",\"fleet\":"+gui.transport3d_state()+"}";'))
        state = frame['camera']
        v = next(p for p in frame['fleet'] if p['id'] == cid)
        assert state['first_person'] and state['follow_id'] == cid and state['active']
        assert 1 < state['fov'] < 179 and -90 <= state['pitch'] <= 90
        assert angle(state['yaw'], state['cab_heading']) < .1, 'Heading drifted without input'
        elapsed = time.monotonic() - start
        eye = [state[k] for k in ('x', 'y', 'z')]
        position = [v[k] for k in ('x', 'y', 'z')]
        offsets.append(math.dist(eye, position))
        heading = math.degrees(math.atan2(v['heading_z'], v['heading_x']))
        if previous:
            step = math.dist(previous['position'], position)
            travel += step
            # Check against the vehicle independently of cab_heading. Allow
            # the camera time to rotate through curves and terminal reversals.
            if step > .001 and angle(previous['heading'], heading) < .1:
                aligned.append(angle(state['yaw'], heading))
        previous = dict(t=round(elapsed, 3), eye=eye, position=position, heading=heading,
                        yaw=state['yaw'], pitch=state['pitch'], altitude=v['altitude'])
        samples.append(previous)
        if not captured and travel > 1 and (kind != 'aircraft' or v['altitude'] > 4):
            game.capture(args.output / f'{kind}-forward.png')
            captured = True
        if captured and elapsed >= args.seconds and travel > 3 and len(aligned) >= 12:
            break
        time.sleep(.035)
    game.run('debug.pause();gui.visual3d("photo",false);')
    (args.output / f'{kind}-samples.json').write_text(json.dumps(samples))
    assert captured and travel > 3 and len(aligned) >= 12, (kind, 'insufficient travel', travel)
    assert statistics.median(aligned) < 5, (kind, 'camera not facing forward')
    assert statistics.median(offsets) < 1.25, (kind, 'eye still outside vehicle')
    return dict(samples=len(samples), travel_tiles=round(travel, 2),
                eye_distance_median=round(statistics.median(offsets), 3),
                heading_error_median_deg=round(statistics.median(aligned), 3),
                max_altitude=max(s['altitude'] for s in samples))


def check(game, kind, args):
    orbit = follow(game, kind)
    cid = orbit['follow_id']

    def button(key, expected_id, first_person):
        if not game.click_button(key):
            raise AssertionError(f'Missing convoy control: {key}')
        return wait_mode(game, expected_id, first_person)

    button('First person', cid, True)
    game.capture(args.output / f'{kind}-controls.png')
    button('First person', cid, False)
    button('follow me', 0, False)
    button('First person', cid, True)  # direct entry without an existing Follow
    button('follow me', 0, False)
    button('follow me', cid, False)
    game.run('gui.close_all_windows();')
    time.sleep(.2)
    # Restore a user-adjusted orbit, not just the default follow angle.
    x, y = orbit['width'] // 2, orbit['height'] // 2
    game.run(f'gui.right_drag({x},{y},{x + 120},{y + 40});')
    time.sleep(.3)
    adjusted = wait_mode(game, cid, False)
    assert angle(adjusted['yaw'], orbit['yaw']) > 5, 'Exterior orbit did not move'
    game.run('gui.visual3d("first_person",true);')
    cab = wait_mode(game, cid, True)
    result = drive(game, cid, kind, args)

    game.run(f'gui.right_drag({x},{y},{x + 100},{y});')
    time.sleep(.3)
    looked = wait_mode(game, cid, True)
    look_angle = angle(looked['yaw'], looked['cab_heading'])
    assert look_angle > 5, 'Right drag did not turn the view'
    game.run('gui.visual3d("first_person",false);')
    restored = wait_mode(game, cid, False)
    assert angle(restored['yaw'], adjusted['yaw']) < .01, (kind, 'orbit yaw not restored')
    for key in ('pitch', 'follow_distance', 'fov'):
        assert abs(restored[key] - adjusted[key]) < .01, (kind, 'orbit not restored', key)
    game.capture(args.output / f'{kind}-orbit.png')
    return dict(convoy=cid, cab_fov=cab['fov'], look_angle_deg=round(look_angle, 2), **result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, required=True)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--vehicles', nargs='+', choices=WAYTYPE)
    parser.add_argument('--speed', type=int, choices=range(1, 5))
    parser.add_argument('--seconds', type=float, default=6, help='Minimum observation per vehicle')
    parser.add_argument('--timeout', type=float, default=75, help='Allow for stops and taxiing')
    args = parser.parse_args()
    if not 0 < args.seconds < args.timeout:
        parser.error('Require 0 < --seconds < --timeout')
    game = Game(args.port)
    world = json.loads(game.run(SNAPSHOT))
    size = tuple(world[k] for k in ('width', 'height', 'towns'))
    scenario = next((name for name in SCENARIOS if EXPECTED[name] == size), None)
    if not scenario or not world['render']['active'] or 'first_person' not in world['render']:
        parser.error('Expected first-person support on Starter Valley, Airport Express or Coastal Region')
    args.output = args.output or Path('artifacts/first-person') / scenario
    args.output.mkdir(parents=True, exist_ok=True)
    vehicles = args.vehicles or SCENARIOS[scenario]
    args.speed = args.speed or (4 if 'aircraft' in vehicles else 1)
    paused = game.run('return debug.is_paused();')
    report = dict(passed=False, scenario=scenario, speed=args.speed, results={})
    try:
        for kind in vehicles:
            result = check(game, kind, args)
            report['results'][kind] = result
            print(f'PASS {kind}: {result}', flush=True)
        report['passed'] = True
    except Exception as error:
        report['error'] = str(error)
        game.capture(args.output / 'failure.png')
        raise
    finally:
        (args.output / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
        game.run('gui.close_all_windows();debug.set_game_speed(1);'
                 f'gui.visual3d("photo",{json.dumps(world["render"]["photo"])});'
                 + ('debug.pause();' if paused else 'debug.unpause();'))


if __name__ == '__main__':
    main()
