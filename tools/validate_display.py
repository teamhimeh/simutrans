#!/usr/bin/env python3
"""Test the real display settings dialog in an English Starter Valley test game.

Use -mcp-port and a disposable -set_userdir at 1280x800. Closes open dialogs,
pauses the simulation and moves the camera. All clicks use live widget bounds.
"""
import argparse
import json
from pathlib import Path
import signal
import time

from validate_scenarios import Game

# Indices in color_gui_t, independent of label widths, theme and window position.
MAP, TRANSPARENCY, STATIONS, TRAFFIC = 1, 2, 3, 4
STYLES = (0, 1, 5, 9)  # No name, standard, outline, boxed. Keep the bar bits.

# Resolve each click afresh. Only the active tab contributes children. The
# building selector is the upper of two three-choice combos on Transparency.
CONTROL = r'''
local hit=null, panel=null;
function scan(c) {
    if(!c.visible) return;
    if(c.role=="tabpanel" && panel==null) panel=c;
    if(c.role=="button" && kind=="button") {
        local text=("text" in c) ? c.text : "";
        if(text.tolower()==name.tolower()) hit=c;
    }
    if(c.role=="combobox" && kind=="combo" && c.choice_count==choices)
        if(hit==null || c.screen_bounds.y < hit.screen_bounds.y) hit=c;
    foreach(child in c.children) scan(child);
}
foreach(w in gui.get_windows()) if(w.top) {
    foreach(c in gui.get_window_components(w.id)) scan(c);
    if(panel==null) throw "No tab panel in "+w.title;
    if(kind=="active") return panel.active_tab;
    local x=0,y=0;
    if(kind=="tab") {
        if(!(name in panel)) throw "Tab not visible: "+name;
        x=panel.screen_bounds.x+panel[name];
        y=panel.screen_bounds.y+panel.header_height/2;
    } else {
        if(hit==null) throw "Missing control "+kind+" "+name+" on tab "+panel.active_tab;
        local b=hit.screen_bounds;
        x=b.x+((kind=="combo") ? hit[name] : b.w/2);
        y=b.y+b.h/2;
    }
    local a=w.client_bounds;
    if(x<a.x || y<a.y || x>=a.x+a.w || y>=a.y+a.h) throw "Control clipped: "+name;
    gui.click(x,y);
    return true;
}
throw "No foreground settings dialog";
'''


def validate(game, records):
    def state():
        return json.loads(game.run('return gui.camera3d_state();'))

    def widget(kind, name='', choices=0):
        return game.run(f'local kind="{kind}",name={json.dumps(name)},choices={choices};\n' + CONTROL)

    def tab(index):
        widget('tab', f'tab_{index}_x')
        for _ in range(20):
            time.sleep(.1)
            if int(widget('active')) == index:
                return
        raise TimeoutError(f'Display tab {index} did not open')

    def check(label, matches):
        # Settings are changed by queued events. Wait for two complete samples
        # so a newly changed flag alone cannot pass before its geometry updates.
        deadline = time.monotonic() + 5
        consecutive = 0
        while time.monotonic() < deadline:
            time.sleep(.11)
            current = state()
            consecutive = consecutive + 1 if matches(current) else 0
            if consecutive == 2:
                records.append({'check': label, **current})
                print('PASS', label, flush=True)
                return current
        raise AssertionError(f'{label} did not take effect: {current}')

    def toggle(label, key, target, count=None):
        if state()[key] != target:
            widget('button', label)
        return check(f'{key}={target}', lambda s: s[key] == target and
                     (count is None or bool(s[count]) == target))

    def cycle(label, key):
        before = state()[key]
        toggle(label, key, not before)
        toggle(label, key, before)

    def select(key, target, choices, matches=lambda s: True):
        current = state()[key]
        if not (0 <= current < choices and 0 <= target < choices):
            raise AssertionError((key, current, target))
        step = 1 if current < target else -1
        for value in range(current + step, target + step, step):
            widget('combo', 'next_x' if step > 0 else 'previous_x', choices)
            check(f'{key}={value}', lambda s: s[key] == value)
        return check(f'{key}={target} rendered', lambda s: s[key] == target and matches(s))

    def names(target):
        initial_names = state()['show_names']
        bars = initial_names & 18
        steps = (STYLES.index(target) - STYLES.index(initial_names & 13)) % len(STYLES)
        for i in range(steps):
            widget('button')  # The unlabelled station-name style arrow.
            expected = STYLES[(STYLES.index(initial_names & 13) + i + 1) % len(STYLES)]
            check(f'station style {expected}', lambda s: s['show_names'] == bars | expected and
                  bool(s['station_labels']) == bool(expected))

    original = state()
    if not original['active'] or (original['width'], original['height']) != (1280, 800):
        raise ValueError('Expected a 1280x800 3D test profile')
    if not game.run('local k=world.get_size(); return k.x==96 && k.y==72 && '
                    'world.get_convoy_list().get_count()==5;'):
        raise ValueError('Expected Starter Valley with its five convoys')
    paused = game.run('return debug.is_paused();')
    if not game.run('return debug.pause();'):
        raise RuntimeError('Could not pause the test profile')
    try:
        game.run('gui.close_all_windows(); gui.visual3d("photo",false);'
                 'gui.camera3d(43,39,43,-90,-73); gui.open_dialog_tool(7);')
        check('display settings', lambda s: not s['photo'] and abs(s['x'] - 43) < .01)

        tab(MAP)
        for mode, label in [(1, 'underground mode'), (2, 'sliced underground mode')]:
            widget('button', label)
            check(label, lambda s: s['underground'] == mode)
            widget('button', label)
            check('surface', lambda s: s['underground'] == 0)
        toggle('show grid', 'grid', False, 'grid_tiles')
        toggle('show grid', 'grid', True, 'grid_tiles')

        tab(TRANSPARENCY)
        cycle('Smart hide objects', 'hide_cursor')
        toggle('hide trees', 'hide_trees', False, 'hidden_trees')
        toggle('hide trees', 'hide_trees', True, 'hidden_trees')
        select('hide_buildings', 0, 3, lambda s: s['hidden_buildings'] == 0)
        city = select('hide_buildings', 1, 3, lambda s: s['hidden_buildings'] > 0)
        select('hide_buildings', 2, 3, lambda s: s['hidden_buildings'] >= city['hidden_buildings'])
        cycle('hide transparent', 'hide_transparency')
        select('hide_buildings', original['hide_buildings'], 3)
        toggle('hide trees', 'hide_trees', original['hide_trees'])
        for mode in range(4):
            select('factory_mode', mode, 4)
        select('factory_mode', original['factory_mode'], 4)

        tab(STATIONS)
        toggle('show station coverage', 'coverage', False, 'coverage_tiles')
        toggle('show station coverage', 'coverage', True, 'coverage_tiles')
        cycle('transparent station coverage', 'station_transparency')
        for style in (0, 1, 5, 9, 1):
            names(style)
        for label, mask in [('show waiting bars', 2), ('show allowed players', 16)]:
            before = state()['show_names']
            for expected in (before ^ mask, before):
                widget('button', label)
                check(f'{label} mask {expected}', lambda s: s['show_names'] == expected)

        tab(TRAFFIC)
        for mode in range(5):
            select('vehicle_states', mode, 5, lambda s: mode < 3 or s['vehicle_labels'] > 0)
        for label, key in [('show only own vehicle states', 'only_own'),
                           ('Show line colors', 'line_colors'),
                           ('Show convoy loading level', 'loading_bars'),
                           ('show way offset label', 'way_offsets')]:
            cycle(label, key)
        arrows, oneway = 'show connected directions', 'show directions only for oneway roads'
        reservation, owner = 'show/hide block reservations', 'show/hide object owner'
        toggle(reservation, 'reservations', True)
        toggle(reservation, 'reservations', False)
        toggle(owner, 'show_owner', False, 'owner_tiles')
        toggle(owner, 'show_owner', True, 'owner_tiles')
        toggle(oneway, 'oneway_only', False)
        toggle(arrows, 'road_arrows', False, 'arrow_count')
        all_roads = toggle(arrows, 'road_arrows', True, 'arrow_count')
        toggle(oneway, 'oneway_only', True)
        check('one-way filter', lambda s: s['arrow_count'] < all_roads['arrow_count'])
        toggle(oneway, 'oneway_only', False)

        counters = ('grid_tiles', 'coverage_tiles', 'arrow_count', 'owner_tiles',
                    'station_labels', 'vehicle_labels')
        visible = check('combined overlays', lambda s: all(s[k] > 0 for k in counters))
        game.run('gui.visual3d("photo",true);')
        check('photo', lambda s: s['photo'] and all(s[k] == 0 for k in counters))
        game.run('gui.visual3d("photo",false);')
        check('exit photo', lambda s: not s['photo'] and all(s[k] == visible[k] for k in counters))

        toggle(oneway, 'oneway_only', original['oneway_only'])
        toggle(arrows, 'road_arrows', original['road_arrows'])
        toggle(owner, 'show_owner', original['show_owner'])
        toggle(reservation, 'reservations', original['reservations'])
        select('vehicle_states', original['vehicle_states'], 5)
        tab(STATIONS)
        names(original['show_names'] & 13)
        toggle('show station coverage', 'coverage', original['coverage'])
        tab(MAP)
        toggle('show grid', 'grid', original['grid'])
    finally:
        photo = 'true' if original['photo'] else 'false'
        camera = ','.join(str(original[k]) for k in ('x', 'y', 'z', 'yaw', 'pitch'))
        game.run(f'gui.close_all_windows(); gui.visual3d("photo",{photo}); gui.camera3d({camera});'
                 + ('' if paused else 'debug.unpause();'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, required=True)
    parser.add_argument('--output', type=Path, default=Path('artifacts/display-validation.json'))
    parser.add_argument('--timeout', type=int, default=120, help='Overall timeout in seconds')
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error('Timeout must be positive')

    def deadline(*_):
        raise RuntimeError(f'Display validation exceeded {args.timeout}s')

    report = {'passed': False, 'records': []}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    signal.signal(signal.SIGALRM, deadline)
    signal.alarm(args.timeout)
    try:
        validate(Game(args.port), report['records'])
        report['passed'] = True
    except Exception as exc:
        report['error'] = str(exc)
        raise
    finally:
        signal.alarm(0)
        args.output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
