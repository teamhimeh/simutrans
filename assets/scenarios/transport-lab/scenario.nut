// A reproducible, playable integration map. All construction uses upstream tools.
map.file = "base.sve";
scenario.short_description = "Transport Lab / Every waytype";
scenario.author = "Simutrans 3D";
scenario.version = "0.2";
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
    local pl=player_x(0), public_pl=player_x(1);
    pl.book_cash(1000000000-(pl.get_current_cash()*100).tointeger());
    pl.set_name("All Ways Transport");
    persistent.stage="Railways";
    local routes=[
        [2,14,"wooden_sleeper_track","TrainDepot","TrainStop",["1Ellok","Passagierwagen","Passagierwagen"],"01 Railway"],
        [5,26,"monorail","MonorailDepot","TrainStopMaglev",["XTest"],"02 Monorail"],
        [6,38,"S3D_MaglevTrack","S3D_MaglevDepot","S3D_MaglevStop",["S3D_Maglev_120"],"03 Maglev"],
        [8,50,"S3D_NarrowTrack","S3D_NarrowDepot","S3D_NarrowStop",["S3D_Narrow_70"],"04 Narrow gauge"],
        [7,62,"Rillenschienen","TramDepot","TrainStop",["T13"],"05 Tram"]
    ];
    foreach(r in routes) {
        local wt=r[0],y=r[1];
        if(wt==7)way(pl,"asphalt_road",p(15,y),p(142,y));
        way(pl,r[2],p(14,y),p(142,y));
        foreach(x in [28,29,30,122,123,124])stop(pl,r[4],p(x,y));
        checked(command_x.build_depot(pl,p(14,y),building_desc_x(r[3])),"Depot "+r[3]);
        local vd=vehicle_desc_x(r[5][0]);
        if(vd.needs_electrification()) {
            local supply=wayobj_desc_x.get_available_wayobjs(wt);
            // Tram electrification is registered against the shared railway way.
            if(supply.len()==0 && wt==7)supply=wayobj_desc_x.get_available_wayobjs(2);
            if(supply.len()==0)throw "No power supply for "+r[6];
            checked(command_x.build_wayobj(pl,p(14,y),p(142,y),supply[0]),"Power "+r[6]);
        }
        line_service(pl,wt,r[6],p(14,y),r[5],[p(30,y),p(124,y)]);
    }
    persistent.stage="Airport construction";
    foreach(x in [22,112]) {
        way(pl,"runway_modern",p(x,78),p(x+26,78));
        way(pl,"taxiway",p(x+5,78),p(x+5,84));
        way(pl,"taxiway",p(x+5,84),p(x+12,84));
        way(pl,"taxiway",p(x+10,84),p(x+10,82));
        stop(pl,"AirStop",p(x+12,84));
        stop(pl,"Tower1930",p(x+12,85));
        checked(command_x.build_depot(pl,p(x+10,82),building_desc_x("AirDepot")),"Hangar");
    }
    line_service(pl,16,"06 Regional Air",p(32,82),["DC-3"],[p(34,84),p(124,84)]);
    persistent.stage="Harbours";
    foreach(x in [30,124])stop(pl,"ShipStop",p(x,95,-2));
    checked(command_x.build_depot(pl,p(20,102,-2),building_desc_x("ShipDepot")),"Shipyard");
    line_service(pl,3,"07 Coastal Ferry",p(20,102,-2),["SlowFerry"],[p(30,96,-2),p(124,96,-2)]);
    persistent.stage="Canal";
    way(pl,"Kanal",p(60,88),p(91,88));
    way(pl,"Kanal",p(76,88),p(76,96,-2));
    stop(pl,"S3D_CanalStop",p(61,88));
    stop(pl,"S3D_CanalStop",p(90,88));
    checked(command_x.build_depot(pl,p(60,88),building_desc_x("ShipDepot")),"Canal shipyard");
    line_service(pl,3,"10 Canal Ferry",p(60,88),["FastFerry"],[p(61,88),p(90,88),p(124,96,-2)]);
    persistent.stage="Feeder roads";
    foreach(x in [8,148])way(pl,"asphalt_road",p(x,10),p(x,92));
    // Build across the junction in one pass. Extending the finished bend
    // westwards in OTRP v64 replaces its east and south connections.
    way(pl,"asphalt_road",p(6,10),p(148,10));
    way(pl,"asphalt_road",p(8,92),p(74,92));
    way(pl,"asphalt_road",p(78,92),p(148,92));
    checked(command_x.build_bridge(pl,p(74,92),p(78,92),bridge_desc_x("ModernRoad")),"Road bridge over canal");
    local west=[],east=[];
    foreach(y in [14,26,38,50,62]) {
        foreach(x in [30,124]) {
            way(pl,"asphalt_road",p(x==30?8:148,y+2),p(x==30?x:x-2,y+2));
            stop(pl,"BusStop",p(x-1,y+2));
            stop(pl,"Eingang",p(x-1,y+1));
            checked(command_x(tool_merge_stop).work(pl,p(x,y),p(x-1,y+2),""),"Interchange");
            (x==30?west:east).append(p(x-1,y+2));
        }
    }
    foreach(x in [34,124]) {
        way(pl,"asphalt_road",p(x==34?8:148,87),p(x==34?x:x-2,87));
        stop(pl,"BusStop",p(x-1,87));
        stop(pl,"Eingang",p(x,86));
        checked(command_x(tool_merge_stop).work(pl,p(x,84),p(x-1,87),""),"Airport bus interchange");
        (x==34?west:east).append(p(x-1,87));
    }
    foreach(x in [30,124]) {
        stop(pl,"BusStop",p(x,92));
        stop(pl,"Eingang",p(x,93));
        stop(pl,"Eingang",p(x,94,-1));
        checked(command_x(tool_merge_stop).work(pl,p(x,95,-2),p(x,92),""),"Harbour bus interchange");
        (x==30?west:east).append(p(x,92));
    }
    checked(command_x.build_depot(pl,p(6,10),building_desc_x("CarDepot")),"Bus depot");
    line_service(pl,1,"08 West feeder",p(6,10),["Buessig"],west);
    line_service(pl,1,"09 East feeder",p(6,10),["Bus"],east);
    persistent.stage="Power grid";
    way(pl,"Powerline",p(55,68),p(98,68));
    way(pl,"Powerline",p(98,68),p(98,72));
    persistent.stage="Towns";
    foreach(at in [p(28,18),p(125,18),p(28,30),p(125,30),p(28,42),p(125,42),p(28,54),p(125,54),p(28,66),p(125,66),p(30,90),p(124,90)]) {
        checked(command_x(tool_add_city).work(public_pl,at,"700"),"Town "+at);
    }
    persistent.stage="Woodland";
    // A small woodland keeps the scenery legible while leaving construction room.
    foreach(x in [4,48,72,100,154])for(local y=8;y<94;y+=4)
        command_x(tool_plant_tree).work(public_pl,p(x,y));
    pl.book_cash(1000000000-(pl.get_current_cash()*100).tointeger());
    // Initial passengers make each service immediately useful. This is a one-time
    // scenario seed; subsequent demand and all transport/revenue use the engine.
    persistent.stage="Initial passengers";
    persistent.seeded <- 0;
    foreach(y in [14,26,38,50,62]) {
        persistent.seeded += world.generate_goods(coord(30,y),coord(124,y),good_desc_x.passenger,40)==1 ? 40 : 0;
        persistent.seeded += world.generate_goods(coord(124,y),coord(30,y),good_desc_x.passenger,40)==1 ? 40 : 0;
    }
    foreach(pair in [[[34,84],[124,84]],[[30,95],[124,95]],[[61,88],[90,88]],[[29,16],[29,64]],[[123,16],[123,64]]]) {
        local a=coord(pair[0][0],pair[0][1]),b=coord(pair[1][0],pair[1][1]);
        persistent.seeded += world.generate_goods(a,b,good_desc_x.passenger,30)==1 ? 30 : 0;
        persistent.seeded += world.generate_goods(b,a,good_desc_x.passenger,30)==1 ? 30 : 0;
    }
    persistent.stage="Ready";
    gui.jump(coord(75,52));
}
// The setup builds infrastructure and vehicles only for a new scenario.
function resume_game() {}
function start() {
    try {setup();}
    catch(e) {persistent.error=persistent.stage+": "+e;}
}
function get_info_text(pl) {
    if(persistent.error!="")return "<h1>Setup error</h1>"+persistent.error;
    return "<h1>Every waytype</h1>Railway, monorail, maglev, narrow gauge and street-running trams cross the map from west to east. Two local buses connect their stations, the two airports and the coastal ports.<br><br>Watch the aircraft taxi, take off and land. Follow the ferry along the coast. A canal and a connected electricity line are available for further construction.<br><br>All services use the original engine's routing, schedules, loading, costs and revenue. W/S moves horizontally along your heading; A/D strafes horizontally, even when looking straight up or down. Q/E moves down/up; Shift moves faster. Right-drag or arrow keys rotate the view. While following a vehicle, these controls orbit without cancelling Follow. Tab enables mouse orbit; scroll adjusts the distance. WASD/QE or Esc releases Follow. The mouse wheel moves along the sight direction. Open any depot to buy more vehicles. Save normally to keep your changes.<br><br>Stage: "+persistent.stage+" / initial passengers: "+persistent.seeded;
}
function get_rule_text(pl) {return "All standard construction rules apply. This is an unrestricted transport sandbox.";}
function get_goal_text(pl) {return "Build and operate every mode, connect the towns and grow a profitable network.";}
function get_result_text(pl) {return "Passengers this month: "+player_x(pl).get_transported_pax()[0];}
function is_scenario_completed(pl) {return 0;}
