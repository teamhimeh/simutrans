// The base is a developed native save, warmed up using ordinary city demand.
// There are no scripted passenger injections or synthetic financial counters.
map.file = "base.sve";
scenario.short_description = "Metropolitan / Busy passenger network";
scenario.author = "Simutrans 3D";
scenario.version = "0.4";
function view_city() {gui.camera3d(82,13,100,-125,-24);}
// The base API otherwise calls start() again when loading a saved game.
function resume_game() {}
function start() {
    local pl=player_x(0);
    pl.book_cash(1000000000-(pl.get_current_cash()*100).tointeger());
    debug.set_game_speed(1);debug.unpause();
    gui.visual3d("photo",false);gui.visual3d("night",false);
    view_city();
}
function get_info_text(pl) {
    return "<h1>Metropolitan</h1>A busy 192 x 144 river valley: seven towns with about 51,000 residents, 90 stations, 30 double-decker buses and a three-coach electric train. Ten bus lines cover the neighbourhoods; three interchanges connect to the railway. The starting balance is 10 million.<br><br>The native simulation has already been running: passengers are waiting, riding and transferring when you arrive. Demand, destinations, loading, revenue and running costs all use the original Simutrans rules. No scripted passengers are added.<br><br>Click a bus or train and press Follow for a close, smooth view. Right-drag or arrow keys orbit without releasing the vehicle; scroll changes the distance. Tab enables mouse orbit without holding a button. WASD/QE or Esc stops following. Close the vehicle window to see the road clearly; following continues.<br><br>Display settings control station names, waiting bars, vehicle states, line colours and loading bars. For a clear panorama turn station names off, or use F6 to hide all UI.<br><br>Try expanding capacity on the busy M1-M7 crosstown buses, extending the railway, or adding services to the growing outskirts. The separate Transport Lab offers every waytype.";
}
function get_rule_text(pl){return "All standard Simutrans rules apply. No recurring subsidy or scripted demand.";}
function get_goal_text(pl){return "Carry the growing city's passengers with reliable, profitable services.";}
function get_result_text(pl){return "Passengers transported this month: "+player_x(pl).get_transported_pax()[0];}
function is_scenario_completed(pl){return 0;}
