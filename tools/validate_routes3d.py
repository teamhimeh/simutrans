#!/usr/bin/env python3
"""Test OTRP route overlays with real widgets in an English Starter Valley session.

Use -mcp-port and a disposable -set_userdir with the default font and theme.
This closes dialogs, advances the simulation and temporarily enables route caching.
"""
import argparse
import json
from pathlib import Path
import time

from start_bus_follow import camera, fleet, select_bus
from validate_scenarios import Game, SNAPSHOT


def convoy_controls(game):
    # The assigned line button is the sibling of the hidden promote action.
    return json.loads(game.run(r'''
        local route=null, line=null;
        function find_controls(c) {
            if(c.role=="button" && "text" in c && c.text=="show route")
                route=c.screen_bounds;
            foreach(k in c.children) {
                if(k.role=="button" && "text" in k && k.text=="promote to line")
                    foreach(b in c.children) if(b.role=="button" && b.visible && b!=k)
                        line=b.screen_bounds;
                find_controls(k);
            }
        }
        foreach(w in gui.get_windows()) if(w.top) {
            foreach(c in gui.get_window_components(w.id)) find_controls(c);
            if(route==null || line==null) throw "Missing convoy route or assigned line";
            local b=w.bounds;
            return "["+b.x+","+b.y+","+b.w+","+(route.y+route.h)+","+
                (line.x+line.w/2)+","+(line.y+line.h/2)+"]";
        }
        throw "No convoy window";
    '''))


def validate(game, output, report):
    def click(x, y):
        game.run(f'gui.click({x},{y});')
        time.sleep(.35)

    def button(label):
        if not game.click_button(label):
            raise AssertionError(f'Missing button in foreground window: {label}')
        time.sleep(.35)

    def check(name, visible, photo=False, capture=False):
        # The whole schedule is routed one leg per simulation step. Wait for
        # the queued click and consecutive rendered states before measuring.
        deadline = time.monotonic() + 10
        previous = None
        while time.monotonic() < deadline:
            time.sleep(.15)
            state = camera(game)
            count = state['route_tiles']
            if (state['active'] and state['photo'] == photo and
                    (count > 0) == visible and count == previous):
                break
            previous = count
        else:
            raise AssertionError((name, 'expected visible', visible, 'photo', photo, state))
        report['checks'][name] = {'route_tiles': count, 'photo': photo}
        if capture:
            game.capture(output / f'{name}.png')
        print(f'PASS {name}: {count} route tiles', flush=True)
        return count

    game.run('gui.close_all_windows();gui.visual3d("photo",false);debug.set_game_speed(1);debug.pause();')
    follow = select_bus(game)
    bus = next(v for v in fleet(game) if v['id'] == follow['follow_id'])
    report['convoy_id'] = bus['id']
    # Keep the information window open. Move it away from the vehicle so
    # the screenshots show both the actual button and the highlighted road.
    x, y, w, *_ = convoy_controls(game)
    game.run(f'gui.drag({x+w//2},{y+7},{follow["width"]-w//2-12},60);')
    time.sleep(.35)
    game.run(f'gui.camera3d({bus["x"]+5},{bus["y"]+12},{bus["z"]+3},-90,-76);')
    check('convoy-initial', False, capture=True)
    button('show route')
    before = check('convoy-on', True, capture=True)
    game.run('gui.visual3d("photo",true);')
    check('photo', False, photo=True, capture=True)
    game.run('gui.visual3d("photo",false);')
    restored = check('photo-exit', True)
    if before != restored:
        raise AssertionError('Photo mode lost part of the paused route')
    button('show route')
    check('convoy-off', False)

    # English Stops tab, then its Show Whole Route button. The native
    # scheduler needs an unpaused world to calculate the individual legs.
    game.run("""
        function open_stops(c) {
            if(c.role=="tabpanel" && "tab_3_x" in c) {
                gui.click(c.screen_bounds.x+c.tab_3_x,c.screen_bounds.y+c.header_height/2);
                return true;
            }
            foreach(child in c.children) if(open_stops(child))return true;
            return false;
        }
        foreach(w in gui.get_windows())if(w.top)
            foreach(c in gui.get_window_components(w.id))if(open_stops(c))return true;
        throw "No Stops tab";
    """)
    time.sleep(.45)
    game.capture(output / 'stops-tab.png')
    # The bus may still be travelling from its depot to the first stop.
    # Frame the timetable itself in the unobstructed half of the window.
    game.run(f'local target={bus["id"]};' + """
        foreach(c in world.get_convoy_list()) if(c.id==target) {
            local x=0.0,y=0.0,n=0;
            foreach(e in c.get_schedule().entries) {x+=e.x;y+=e.y;n++;}
            gui.camera3d(x/n+7,19,y/n+8,-90,-69); break;
        }
        debug.unpause();
    """)
    button('Show Whole Route')
    # Starter Valley feeders have two or three legs. Allow all of them to
    # finish before comparing with the result of clicking a disabled button.
    time.sleep(1.5)
    whole = check('whole-route', True, capture=True)
    button('show route')  # disabled while the schedule overlay owns the route
    if check('whole-route-priority', True) != whole:
        raise AssertionError('Individual route displaced the schedule overlay')
    button('Show Whole Route')
    check('whole-route-off', False)

    game.run('settings.set_use_route_cache(true);')
    if not game.run('return settings.is_using_route_cache();'):
        raise AssertionError('Could not enable route cache in the test profile')
    *_, line_x, line_y = convoy_controls(game)
    click(line_x, line_y)
    game.run(f'gui.camera3d({bus["x"]-10},25,{bus["z"]+8},-90,-72);')
    button('Show Route Cache')
    check('line-cache', True, capture=True)
    button('Show Route Cache')
    check('line-cache-off', False)
    button('Update Line')
    game.run(f'local target={bus["id"]};' + """
        foreach(c in world.get_convoy_list()) if(c.id==target) {
            local e=c.get_schedule().entries[0];
            gui.camera3d(e.x+11,26,e.y+16,-90,-70); break;
        }
    """)
    button('Show Line Route')
    time.sleep(1.5)
    check('line-schedule', True, capture=True)
    game.run('gui.close_all_windows();')
    check('windows-closed', False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', required=True, type=int)
    parser.add_argument('--output', type=Path, default=Path('artifacts/routes3d'))
    args = parser.parse_args()
    game = Game(args.port)
    world = json.loads(game.run(SNAPSHOT))
    if (world['width'], world['height'], world['towns']) != (96, 72, 3) or not world['render']['active']:
        parser.error('Expected Starter Valley in 3D mode')
    if 'route_tiles' not in world['render']:
        parser.error('This build has no route_tiles diagnostic')
    args.output.mkdir(parents=True, exist_ok=True)
    cache = game.run('return settings.is_using_route_cache();')
    paused = game.run('return debug.is_paused();')
    photo = world['render']['photo']
    report = {'passed': False, 'checks': {}}
    try:
        validate(game, args.output, report)
        report['passed'] = True
    except Exception as error:
        report['error'] = str(error)
        game.capture(args.output / 'failure.png')
        raise
    finally:
        (args.output / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
        game.run('gui.close_all_windows();'
                 f'gui.visual3d("photo",{json.dumps(photo)});'
                 f'settings.set_use_route_cache({json.dumps(cache)});'
                 + ('debug.pause();' if paused else 'debug.unpause();'))


if __name__ == '__main__':
    main()
