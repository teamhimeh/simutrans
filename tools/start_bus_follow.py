#!/usr/bin/env python3
"""Select a real Metropolitan bus for validate_follow.py in an English test profile.

Uses the GUI Follow button, then orbits and resumes at normal speed. Requires
a dedicated 3D session launched with -mcp-port. Closes all in-game dialogs.
"""
import argparse
import json
import time

from validate_scenarios import Game


def camera(game):
    return json.loads(game.run('return gui.camera3d_state();'))


def fleet(game):
    return json.loads(game.run('return gui.transport3d_state();'))


def select_bus(game):
    # Start with a moving bus on a straight section near the crosstown lines.
    moving = json.loads(game.run('''
        local ids="[";
        foreach(c in world.get_convoy_list()) if(c.get_speed()>0) {
            if(ids.len()>1) ids+=",";
            ids+=c.id;
        }
        return ids+"]";
    '''))
    buses = [v for v in fleet(game) if v['waytype'] == 1 and v['direction'] in (1, 2, 4, 8)]
    buses.sort(key=lambda v: (v['id'] not in moving, -abs(v['heading_x']),
                              abs(v['tile_x'] - 58), v['tile_y'], v['id']))
    for bus in buses[:8]:
        game.run(f'''gui.close_all_windows();
            gui.camera3d({bus["x"]},{bus["y"] + 3.7},{bus["z"]},-90,-90);''')
        time.sleep(.4)
        target = next(v for v in fleet(game) if v['id'] == bus['id'])
        game.run(f'gui.click({target["screen_x"]},{target["screen_y"]});')
        # A stop or another vehicle may be under the cursor. Check the
        # resulting convoy handle before accepting a queued button press.
        for _ in range(5):
            time.sleep(.2)
            if game.click_button('follow me'):
                for _ in range(10):
                    time.sleep(.1)
                    state = camera(game)
                    if state['follow_id'] == bus['id']:
                        return state
                    if state['follow_id']:
                        break
                break
    raise AssertionError('No matching bus Follow button. Check the English UI and query tool.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, required=True)
    parser.add_argument('--load-scenario', action='store_true',
                        help='Replace the current test map by loading Metropolitan through the GUI')
    parser.add_argument('--orbit-dx', type=int, default=180, help='Horizontal drag in pixels, 0 for no orbit')
    args = parser.parse_args()
    game = Game(args.port)
    if args.load_scenario:
        game.open_scenario('metropolitan')
    metropolitan = game.run('''
        local size=world.get_size(), towns=0;
        foreach(city in city_list_x()) towns++;
        return size.x==192 && size.y==144 && towns==7;
    ''')
    if not metropolitan or not camera(game)['active']:
        parser.error('Expected Metropolitan in 3D mode. Use --load-scenario in a disposable test profile.')
    if not game.run('return debug.pause();'):
        raise RuntimeError('Could not pause the test session')
    try:
        game.run('debug.set_game_speed(1);gui.close_all_windows();gui.visual3d("photo",false);')
        before = select_bus(game)
        game.run('gui.close_all_windows();')
        if args.orbit_dx:
            x, y = before['width'] // 2, before['height'] // 2
            game.run(f'gui.right_drag({x},{y},{x + args.orbit_dx},{y});')
            time.sleep(.5)
        state = camera(game)
        assert state['follow_id'] == before['follow_id'], 'Orbit released Follow'
        assert not args.orbit_dx or state['yaw'] != before['yaw'], 'Orbit did not move'
    finally:
        game.run('debug.unpause();')
    print(json.dumps({k: state[k] for k in ('follow_id', 'yaw', 'pitch', 'follow_distance')}))


if __name__ == '__main__':
    main()
