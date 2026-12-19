#!/usr/bin/env python3
"""Load every bundled scenario through the GUI in a disposable profile.

The game must already be running with -mcp-port and a separate -set_userdir.
Checks complete worlds, scenario setup, schedules and native GPU captures after
both larger/smaller and same-sized map replacements. Never uses a user's saves.
"""
import argparse
import json
import time
from pathlib import Path

from mcp_client import connect, send, read_responses, content_text, save_capture

ROOT = Path(__file__).resolve().parents[1]
SCENARIOS = ["airport-express", "coastal-region", "metropolitan", "riverside", "starter-valley", "transport-lab",
             "anthill", "book-empire", "millionaire", "pharmacy-max"]
SMOKE = {"airport-express": "airport_express_smoke.nut",
         "coastal-region": "coastal_region_smoke.nut", "metropolitan": "metropolitan_smoke.nut", "riverside": "riverside_smoke.nut",
         "starter-valley": "game_smoke.nut", "transport-lab": "transport_smoke.nut"}
EXPECTED = {"airport-express": (160, 120, 6),
            "coastal-region": (512, 512, 6), "metropolitan": (192, 144, 7), "riverside": (192, 144, 3),
            "starter-valley": (96, 72, 3), "transport-lab": (160, 120, 12),
            "anthill": (128, 128, 2), "book-empire": (128, 128, 2),
            "millionaire": (128, 128, 2), "pharmacy-max": (64, 64, 1)}

SNAPSHOT = r'''
local towns=0,population=0,factories=0,halts=0;
foreach(c in city_list_x()){towns++;population+=c.get_citizens()[0];}
foreach(f in factory_list_x())factories++;
foreach(h in halt_list_x())halts++;
local size=world.get_size(), entries=0;
foreach(l in player_x(0).get_line_list()) {
    local n=l.get_schedule().entries.len();
    if(n<2)throw "Line without a useful schedule: "+l.get_name();
    entries+=n;
}
return "{\"width\":"+size.x+",\"height\":"+size.y+",\"towns\":"+towns+
    ",\"population\":"+population+",\"factories\":"+factories+",\"halts\":"+halts+
    ",\"cash\":"+player_x(0).get_current_cash()+
    ",\"convoys\":"+world.get_convoy_list().get_count()+",\"schedule_entries\":"+entries+
    ",\"render\":"+gui.camera3d_state()+"}";
'''


class Game:
    def __init__(self, port):
        self.port = port

    def request(self, name, arguments):
        with connect(['::1', '127.0.0.1'], self.port, 10) as sock:
            send(sock, {'jsonrpc': '2.0', 'id': 1, 'method': 'tools/call',
                        'params': {'name': name, 'arguments': arguments}})
            responses = read_responses(sock, {1}, 45)
        if 1 not in responses:
            raise TimeoutError(f'Game did not finish {name}')
        return responses[1]

    def run(self, code):
        result = json.loads(content_text(self.request('run_squirrel', {'code': code, 'player_nr': 0})))
        if 'error' in result:
            raise RuntimeError(result['error'])
        value = result.get('result')
        # run_squirrel returns scalar values as text, including booleans.
        if value in ('true', 'false'):
            return value == 'true'
        return value

    def capture(self, path):
        save_capture(self.request('capture_screen', {}), path)

    def click_button(self, text):
        return self.run(r'''
function hit(c) {
    if(c.role=="button" && "text" in c && c.text==''' + json.dumps(text) + r''') {
        local b=c.screen_bounds;
        gui.click(b.x+b.w/2,b.y+b.h/2);return true;
    }
    foreach(k in c.children)if(hit(k))return true;
    return false;
}
foreach(w in gui.get_windows())if(w.top)
    foreach(c in gui.get_window_components(w.id))if(hit(c))return true;
return false;
''')

    def dialog_action(self, tool, button):
        self.run(f'gui.close_all_windows();gui.visual3d("photo",false);gui.open_dialog_tool({tool});')
        time.sleep(1)
        self.finish_dialog(button)

    def finish_dialog(self, button):
        title = self.run('foreach(w in gui.get_windows())if(w.top)return w.title;return "";')
        assert title, f'Dialog did not open for button: {button}'
        self.click_button(button)
        deadline = time.monotonic() + 45
        next_click = time.monotonic() + 5
        while time.monotonic() < deadline:
            time.sleep(2)
            # GUI events are queued; scenario setup and its first full render
            # must finish before inspecting the new world's objects.
            if not self.run('foreach(w in gui.get_windows())if(w.title==' + json.dumps(title) + ')return true;return false;'):
                break
            if time.monotonic() >= next_click:
                # Re-read bounds after the dialog's size/position settles.
                # A file list can briefly rebuild its rows after a world or
                # directory change. Missing rows here are retried to deadline.
                self.click_button(button)
                next_click = time.monotonic() + 5
        else:
            raise AssertionError(f'Dialog did not close: {title}, {button}')
        time.sleep(1)

    def open_scenario(self, name, via_overview=False):
        # Opening tool 30 directly would miss a disconnected menu button.
        # The accessibility API returns translation keys even in Japanese.
        self.run('gui.close_all_windows();gui.visual3d("photo",false);gui.open_dialog_tool(1);')
        time.sleep(0.5)
        if via_overview:
            if not self.click_button('Scenario information'):
                raise AssertionError('Missing scenario overview in settings')
            time.sleep(0.5)
            assert self.run('''
                foreach(w in gui.get_windows()) if(w.top)
                    foreach(c in gui.get_window_components(w.id))
                        if(c.role=="tabpanel") return true;
                return false;
            '''), 'Overview did not open'
        if not self.click_button('Load scenario'):
            raise AssertionError('Missing scenario picker button')
        time.sleep(1)
        self.finish_dialog(name)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port', type=int, required=True)
    p.add_argument('--output', type=Path, default=Path('artifacts/scenario-validation'))
    p.add_argument('--rounds', type=int, default=2)
    p.add_argument('--scenarios', nargs='+', choices=SCENARIOS, default=SCENARIOS)
    p.add_argument('--save-reload', action='store_true', help='Also save and reload each scenario through the GUI')
    p.add_argument('--profile', type=Path, help='The disposable -set_userdir, required for --save-reload')
    args = p.parse_args()
    if args.save_reload and not args.profile:
        p.error('--save-reload requires the disposable --profile')
    args.output.mkdir(parents=True, exist_ok=True)
    game = Game(args.port)
    records = []
    for cycle in range(args.rounds):
        for name in args.scenarios:
            game.open_scenario(name, via_overview=bool(len(records) % 2))
            game.run('debug.set_game_speed(1);debug.pause();')
            s = json.loads(game.run(SNAPSHOT))
            assert (s['width'], s['height'], s['towns']) == EXPECTED[name], (name, s)
            assert s['population'] > 0 and s['render']['active'] and s['render']['triangles'] > 0, (name, s)
            assert s['render']['follow_id'] == 0, (name, 'stale follow handle')
            if name in SMOKE:
                result = game.run((ROOT / 'tests' / SMOKE[name]).read_text())
                assert result.startswith('PASS:'), (name, result)
            elif name == 'book-empire':
                assert game.run('return factory_x(20,50).input.Buecher!=null;')
            elif name == 'pharmacy-max':
                assert game.run('return factory_x(42,37).input.Medicine!=null;')
            game.capture(args.output / f'{cycle+1}-{name}.png')
            if args.save_reload:
                marker = 'Reload check / ' + name
                game.run('player_x(0).set_name(' + json.dumps(marker) + ');')
                time.sleep(1)
                assert game.run('return player_x(0).get_name();') == marker
                before = json.loads(game.run(SNAPSHOT))
                game.dialog_action(13, 'Ok')
                saved = args.profile / 'save' / (name + '.sve')
                assert saved.is_file() and saved.stat().st_size > 1000, saved
                game.dialog_action(12, name)
                game.run('debug.pause();')
                after = json.loads(game.run(SNAPSHOT))
                assert game.run('return player_x(0).get_name();') == marker, 'Company was reset on resume'
                for key in ('width', 'height', 'towns', 'population', 'factories', 'halts', 'convoys', 'schedule_entries'):
                    assert before[key] == after[key], (name, key, before[key], after[key])
                assert abs(before['cash']-after['cash']) < 20, (name, 'Balance was reset', before, after)
                assert after['render']['active'] and after['render']['follow_id'] == 0
                if name == 'airport-express':
                    # Counts alone cannot detect a ramp converted to a city road.
                    result = game.run((ROOT / 'tests' / SMOKE[name]).read_text())
                    assert result.startswith('PASS:'), (name, result)
                s['save_reload'] = {'before': before, 'after': after}
                game.capture(args.output / f'{cycle+1}-{name}-reloaded.png')
            game.run('gui.close_all_windows();debug.unpause();')
            time.sleep(2)
            assert json.loads(game.run('return gui.camera3d_state();'))['active']
            records.append({'cycle': cycle+1, 'scenario': name, **s})
            (args.output / 'results.json').write_text(json.dumps({'passed': False, 'records': records}, indent=2))
            print(f'PASS round {cycle+1}: {name}, {s["towns"]} towns, {s["convoys"]} convoys', flush=True)
    (args.output / 'results.json').write_text(json.dumps({'passed': True, 'records': records}, indent=2))


if __name__ == '__main__':
    main()
