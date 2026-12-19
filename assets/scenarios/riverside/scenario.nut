// Native river valley with a developed city and working feeder/rail services.
map.file = "base.sve";
scenario.short_description = "Riverside / City and mountains";
scenario.author = "Simutrans 3D";
scenario.version = "0.3";
persistent.stage <- "Not started";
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
function setup() {
    local pl=player_x(0),public_pl=player_x(1);
    pl.book_cash(500000000-(pl.get_current_cash()*100).tointeger());
    pl.set_name("Riverside Transport");
    persistent.stage="Streets and railway";
    way(pl,"asphalt_road",p(28,67),p(110,67));
    way(pl,"asphalt_road",p(28,67),p(28,66));
    checked(command_x.build_depot(pl,p(28,66),building_desc_x("CarDepot")),"Bus depot");
    way(pl,"wooden_sleeper_track",p(29,93),p(107,93));
    checked(command_x.build_depot(pl,p(29,93),building_desc_x("TrainDepot")),"Rail depot");
    local supply=wayobj_desc_x.get_available_wayobjs(wt_rail);
    checked(command_x.build_wayobj(pl,p(29,93),p(107,93),supply[0]),"Rail power");
    foreach(x in [38,66,100]) {
        way(pl,"asphalt_road",p(x,67),p(x,91));
        stop(pl,"TrainStop",p(x,93));stop(pl,"TrainStop",p(x+1,93));
        stop(pl,"Eingang",p(x,92));stop(pl,"BusStop",p(x,91));
        checked(command_x(tool_merge_stop).work(pl,p(x,93),p(x,91),""),"Rail interchange");
    }
    foreach(x in [32,40,52,65,99,110])stop(pl,"BusStop",p(x,67));
    persistent.stage="Cities";
    foreach(city in [[52,65,""],[32,74,""],[106,70,""]])
        checked(command_x(tool_add_city).work(public_pl,p(city[0],city[1]),city[2]),"City");
    // The native founding tool always creates a small town. Grow it explicitly
    // through the public-service tool; a population parameter is ignored there.
    foreach(c in city_list_x()) {
        local central=c.get_pos().x>45 && c.get_pos().x<70;
        if(central)c.set_name("Riverside");
        checked(c.change_size(central?12000:2000),"City growth");
    }
    line_service(pl,wt_rail,"01 Valley Railway",p(29,93),["1Ellok","Passagierwagen","Passagierwagen"],[p(38,93),p(66,93),p(100,93)]);
    line_service(pl,wt_road,"02 West feeder",p(28,66),["Buessig"],[p(32,67),p(40,67),p(38,91)]);
    line_service(pl,wt_road,"03 City feeder",p(28,66),["Bus"],[p(52,67),p(65,67),p(66,91)]);
    line_service(pl,wt_road,"04 East feeder",p(28,66),["Doubledeck_city_bus"],[p(99,67),p(110,67),p(100,91)]);
    pl.book_cash(500000000-(pl.get_current_cash()*100).tointeger());
    gui.visual3d("photo",false);gui.visual3d("night",false);
    gui.jump(coord(55,68));gui.camera3d(74,10,90,-125,-16);
    persistent.stage="Ready";
}
// Existing saves already contain the constructed world and company balance.
function resume_game() {}
function start() {try {setup();}catch(e){persistent.error=persistent.stage+": "+e;}}
function get_info_text(pl) {
    if(persistent.error!="")return "<h1>Setup error</h1>"+persistent.error;
    return "<h1>Riverside</h1>A 192 x 144 river valley with a developed city, wooded mountains and two smaller towns. One train and three feeder buses are operating. Every building, passenger, route and operating cost belongs to the original Simutrans simulation.<br><br>W/S moves horizontally along your heading; A/D strafes horizontally, even when looking straight up or down. Q/E moves down/up; Shift moves faster. Right-drag or arrow keys rotate the view. While following a vehicle, these controls orbit without cancelling Follow. Tab enables mouse orbit; scroll adjusts the distance. WASD/QE or Esc releases Follow. The mouse wheel moves along the sight direction. Movement slows close to the ground. F6 hides the interface for photographs; F6 again restores it. F2 switches day/night.<br><br>The city centre is around (52,65). Expand the feeder buses to cover the new neighbourhoods, or develop the river banks. The Transport Lab scenario remains available to try every waytype.<br><br>Stage: "+persistent.stage;
}
function get_rule_text(pl){return "All standard Simutrans rules apply.";}
function get_goal_text(pl){return "Develop the valley and connect its neighbourhoods with a profitable transport network.";}
function get_result_text(pl){return "Passengers this month: "+player_x(pl).get_transported_pax()[0];}
function is_scenario_completed(pl){return 0;}
