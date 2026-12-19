// The developed native save contains ordinary passenger demand and services.
map.file="base.sve";
scenario.short_description="Coastal Region / 512 x 512 regional transport";
scenario.author="Simutrans 3D";
scenario.version="0.5";
function resume_game() {} // Never rebuild or reset finances on saved-game load.
function start() {
    local pl=player_x(0);
    pl.book_cash(2000000000-(pl.get_current_cash()*100).tointeger());
    debug.set_game_speed(1);debug.unpause();
    gui.visual3d("photo",false);gui.visual3d("night",false);
    gui.jump(coord(216,120));gui.camera3d(227,10,141,-135,-24);
}
function get_info_text(pl) {
    return "<h1>Coastal Region</h1>A 512 x 512 coastal world with six separate cities and about 97,000 residents. Start with 20 million and an operating passenger network.<br><br>90 buses on 42 local lines cover the cities. Four electric rail lines connect the mainland: two 6-car E233 Chuo-orange trains and two 4-car JR Central 313 trains. Five ferries operate two routes; Harushima is an island and relies on its ferry for intercity travel.<br><br>Rail stations, city buses and ports share native transfer stations. Passengers choose destinations, transfer, board and pay through the ordinary Simutrans simulation. There is no recurring subsidy or passenger injection.<br><br>R1: Westhaven - Midvale (E233)<br>R2: Midvale - Eastgate (E233)<br>R3: Westhaven - Southport (313)<br>R4: Midvale - Port Union (313)<br>F1: Southport - Port Union<br>F2: Port Union - Harushima<br><br>Open the map (upper toolbar) or city list to visit the other cities. The region leaves countryside, coast and mountains available for expansion. Each railway initially has one train on its own track; add passing loops or double track and signals before adding trains.<br><br>Click a vehicle and press Follow for a close travelling view. Right-drag, arrows or Tab mouse-look rotate without cancelling Follow. Wheel changes following distance. WASD/QE or Esc releases Follow. F6 hides the interface for a clear view.<br><br>E233 and 313 cab/middle/end cars are also available in electric rail depots. These are original game models inspired by the real trains, with simplified capacities and formations.";
}
function get_rule_text(pl){return "Normal Simutrans rules. Electric trains need catenary. Save before switching scenarios.";}
function get_goal_text(pl){return "Carry passengers between all six cities, improve frequency and expand the regional network.";}
function get_result_text(pl){return "Passengers transported this month: "+player_x(pl).get_transported_pax()[0];}
function is_scenario_completed(pl){return 0;}
