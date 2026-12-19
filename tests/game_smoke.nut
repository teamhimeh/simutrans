// Run against a fresh starter-valley scenario with tools/mcp_client.py.
// This verifies actual engine objects and passenger services, not render props.
try {
    function require(ok, message) { if (!ok) throw message; }
    require(world.get_convoy_list().get_count() == 5, "Expected two trains and three buses");
    require(player_x(0).get_line_list().get_count() == 5, "Expected five real lines");
    local rails=0, buses=0, stations=0;
    foreach(c in world.get_convoy_list()) {
        require(c.get_owner().nr == 0, "Vehicle belongs to the wrong company");
        require(!c.is_in_depot(), "Vehicle has not entered service");
        if(c.get_waytype()==wt_rail)rails++;
        if(c.get_waytype()==wt_road)buses++;
    }
    foreach(h in halt_list_x())stations++;
    require(rails==2 && buses==3, "Wrong mix of services");
    require(stations==7, "The railway platforms should be merged into three interchanges");
    require(player_x(0).get_current_cash()>1000000, "Starter capital is too low");
    foreach(line in player_x(0).get_line_list()) {
        require(line.get_schedule().entries.len()>=2, "A line has no useful schedule");
    }
    return "PASS: 2 trains, 3 buses in service; 5 scheduled lines; 7 stations; healthy capital. Camera: "+gui.camera3d_state();
} catch(e) {return "FAIL: "+e;}
