// Start from the native -3d-airport terrain, with no pre-existing company.
map.file = "base.sve";
scenario.short_description = "Airport Express / Two airports and a cloverleaf interchange";
scenario.author = "Simutrans 3D";
scenario.version = "1.0";
persistent.stage <- "Initialising";
persistent.error <- "";
function checked(result, context) {
    if (result != null && result != "" && result != true) throw context+": "+result;
}
function p(x,y,z=0) { return coord3d(x,y,z); }
function way(pl,name,a,b) {checked(command_x.build_way(pl,a,b,way_desc_x(name),true),"Way "+name+" "+a+" to "+b);}
function stop(pl,name,at) {checked(command_x(tool_build_station).work(pl,at,name),"Stop "+name+" "+at);}
function line_service(pl,wt,name,depot_pos,vehicle_names,stops) {
    persistent.stage="Service "+name;
    local before={};foreach(l in pl.get_line_list())before[l.id]<-true;
    pl.create_line(wt);
    local line=null;foreach(l in pl.get_line_list())if(!(l.id in before))line=l;
    if(line==null)throw "Line creation failed: "+name;
    line.set_name(name);
    local entries=[];foreach(at in stops)entries.append(schedule_entry_x(at,0,0));
    checked(line.change_schedule(pl,schedule_x(wt,entries)),"Schedule "+name);
    local depot=depot_x(depot_pos.x,depot_pos.y,depot_pos.z);
    local convoy=convoy_x(0);
    foreach(v in vehicle_names) {
        checked(depot.append_vehicle(pl,convoy,vehicle_desc_x(v)),"Purchase "+v);
        convoy=depot.get_convoy_list()[0];
    }
    convoy.set_name(name);
    checked(convoy.set_line(pl,line),"Assign "+name);
    checked(depot.start_all_convoys(pl),"Start "+name);
    if(convoy.is_in_depot())throw "Convoy remained in depot: "+name;
    return convoy;
}
include("highway");

function airport(pl, x) {
    // One uninterrupted runway and separate taxiway branches for two stands.
    persistent.stage = "Airport at "+x;
    way(pl, "runway_modern", p(x-12,20), p(x+14,20));
    way(pl, "taxiway", p(x-7,20), p(x-7,26));
    way(pl, "taxiway", p(x-7,26), p(x+4,26));
    way(pl, "taxiway", p(x-3,26), p(x-3,24));
    checked(command_x.build_depot(pl,p(x-3,24),building_desc_x("AirDepot")), "Hangar");
    foreach (gate in [x,x+4]) {
        way(pl, "taxiway", p(gate,26), p(gate,28));
        stop(pl, "AirStop", p(gate,28));
    }
    stop(pl, "Tower1930", p(x,29));
    stop(pl, "ModernAirTerminal477", p(x+1,29));
    stop(pl, "BigTerminal477,0", p(x+2,29));
    checked(command_x(tool_merge_stop).work(pl,p(x,28),p(x+4,28),""),"Airport gates");
}
function build_towns(pub) {
    persistent.stage="Six towns";
    // Give the two central town halls local streets on the far side of
    // the terminals, so a move cannot turn the expressway into their driveway.
    foreach (y in [31,63]) {
        local side = y==31 ? -1 : 1;
        foreach (x in [82,86]) way(pub,"city_road",p(x,y),p(x,y+6*side));
        way(pub,"city_road",p(82,y+6*side),p(86,y+6*side));
    }
    foreach (at in [p(34,35),p(34,67),p(84,27),p(84,67),p(124,35),p(124,67)])
        checked(command_x(tool_add_city).work(pub,at,""),"Town at "+at);
    persistent.stage="Airport tennis club";
    checked(command_x(tool_build_house).work(pub,p(39,32),"10Tennis_Court"),"Tennis club");
    foreach (c in city_list_x()) {
        local pos=c.get_pos();
        c.set_name((pos.x<50 ? "West" : pos.x>100 ? "East" : "Central")+
                   (pos.y<50 ? " Heights" : " Bay"));
        checked(c.change_size(pos.y<50 ? 2400 : 4500),"Population");
    }
}
function setup() {
    local pl=player_x(0), pub=player_x(1);
    pl.book_cash(2000000000-(pl.get_current_cash()*100).tointeger());
    pl.set_name("Airport Express");
    foreach (x in [34,124]) airport(pl,x);
    build_highway(pl);
    // Small groves inside the four loops leave the ramps in clear view.
    foreach (x in [76,83]) foreach (y in [46,53])
        foreach (d in [[0,0],[-1,1],[1,0],[0,-1],[1,1]])
            command_x(tool_plant_tree).work(pub,p(x+d[0],y+d[1]));
    foreach (x in [34,124]) {
        local at = halt_x.get_halt(p(x,28),pl);
        at.set_name(x==34 ? "West Airport" : "East Airport");
    }
    line_service(pl,16,"A1 Jet",p(31,24),["Comet"],[p(34,28),p(124,28)]);
    line_service(pl,16,"A2 Sky Link",p(121,24),["Fokker_F27"],[p(128,28),p(38,28)]);
    // The ordinary map builder also suspends industry growth while seeding
    // towns. Large randomly placed mines can block the approach to a runway.
    local industry=settings.get_industry_increase_every();
    settings.set_industry_increase_every(0);
    try { build_towns(pub); }
    catch (e) { settings.set_industry_increase_every(industry); throw e; }
    settings.set_industry_increase_every(industry);
    // Only create launch-day demand. The game owns all subsequent trips.
    persistent.stage="Initial demand";
    debug.set_game_speed(1);
    debug.unpause();
    persistent.seeded <- seed_highway();
    foreach (x in [34,124]) {
        if (world.generate_goods(coord(x,28),coord(158-x,28),good_desc_x.passenger,100)==1)
            persistent.seeded+=100;
    }
    pl.book_cash(2000000000-(pl.get_current_cash()*100).tointeger());
    gui.visual3d("photo",false);
    gui.visual3d("night",false);
    gui.jump(coord(34,28));
    jump_to_link_executed(p(34,28));
    persistent.stage="Ready";
}
// The saved world already owns the roads, buildings, lines and balance.
function resume_game() {}
function start() {
    try { setup(); }
    catch(e) { persistent.error=persistent.stage+" / "+e; }
}
// The coordinate links use the ordinary Scenario Information window.
function jump_to_link_executed(at) {
    if (at.x==79) gui.camera3d(88,16,70,-111,-36);
    else if (at.x==39) gui.camera3d(40,2.8,35,-90,-52);
    else if (at.x==34 || at.x==124) gui.camera3d(at.x+9,4,24,144,-19);
    return null;
}
function get_info_text(pl) {
    if (persistent.error!="") return "<h1>Setup error</h1>"+persistent.error;
    return load_language_file("info.txt");
}
function get_rule_text(pl) { return load_language_file("rules.txt"); }
function get_goal_text(pl) { return load_language_file("goal.txt"); }
function get_result_text(pl) { return load_language_file("progress.txt")+player_x(pl).get_transported_pax()[0]; }
function is_scenario_completed(pl) { return 0; }
