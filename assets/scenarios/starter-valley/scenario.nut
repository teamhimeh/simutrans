// A ready-to-play sandbox using the original Simutrans scenario API.
map.file = "starter.sve";
scenario.short_description = "Starter Valley / 3D sandbox";
scenario.author = "Simutrans 3D";
scenario.version = "0.1";
// Do not recreate feeder lines or reset capital when resuming a saved game.
function resume_game() {}
function start() {
    local company = player_x(0);
    company.book_cash(200000000 - (company.get_current_cash()*100).tointeger());
    company.set_name("Valley Transport");
    foreach (x in [20,48,66]) {
        local e = command_x(tool_build_station).work(company, coord3d(x,31,0), "Eingang");
        if (e != null && e != "") throw e;
        e = command_x(tool_merge_stop).work(company, coord3d(x,30,0), coord3d(x,32,0), "");
        if (e != null && e != "") throw e;
    }

    // Short feeders make the railway the actual link between the three towns.
    company.create_line(wt_road);
    company.create_line(wt_road);
    local feeders=[];
    foreach(line in company.get_line_list()) if(line.get_waytype()==wt_road)feeders.append(line);
    local routes=[[[24,19],[18,29]], [[56,20],[64,29]], [[40,43],[48,29],[40,47]]];
    local names=["03 / Western feeder", "04 / Eastern feeder", "05 / Southern feeder"];
    foreach(i,line in feeders) {
        local entries=[];
        foreach(p in routes[i])entries.append(schedule_entry_x(coord3d(p[0],p[1],0),0,0));
        line.change_schedule(company,schedule_x(wt_road,entries));
        line.set_name(names[i]);
    }
    local bus=0;
    foreach(c in world.get_convoy_list())if(c.get_waytype()==wt_road){c.set_line(company,feeders[bus]);bus++;}
    company.book_cash(200000000 - (company.get_current_cash()*100).tointeger());
    gui.jump(coord(42,30));
}
function get_info_text(pl) { return "<h1>Welcome to Starter Valley</h1><br>Three towns, two rail services, and three buses are already running. Build your transport company using the original Simutrans economy.<br><br>W/S moves horizontally along your heading; A/D strafes horizontally, even when looking straight up or down. Q/E moves down/up; Shift moves faster. Right-drag or arrow keys rotate the view. While following a vehicle, these controls orbit without cancelling Follow. Tab enables mouse orbit; scroll adjusts the distance. WASD/QE or Esc releases Follow. The mouse wheel moves along the sight direction. Tab toggles free look, Escape releases it.<br><br>Use the top toolbar to build. Click a station or vehicle to inspect it. F1 displays camera controls. Save and load from the Options menu.<br><br>You start with 2,000,000 credits. Expand services to reach more houses, and add feeder buses to the railway interchanges. This is an open-ended sandbox; there are no building restrictions."; }
function get_rule_text(pl) { return "All original Simutrans construction and economy rules apply. No additional scenario restrictions."; }
function get_goal_text(pl) { return "Connect the towns, grow passenger revenue, and build the network you want."; }
function get_result_text(pl) { return "Your company has transported " + player_x(pl).get_transported_pax()[0] + " passengers this month."; }
function is_scenario_completed(pl) { return 0; }
