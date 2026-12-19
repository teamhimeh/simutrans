// Load assets/scenarios/transport-lab/base.sve directly into a disposable profile.
// Run once through tools/mcp_client.py --script, then tools/validate_diagonal.py.
function checked(result, context) {
    if (result != null && result != "" && result != true) throw context+": "+result;
}
function p(x,y,z=0) { return coord3d(x,y,z); }
function way(pl,name,a,b) {checked(command_x.build_way(pl,a,b,way_desc_x(name),true),"Way "+a+" to "+b);}
function stop(pl,name,at) {checked(command_x(tool_build_station).work(pl,at,name),"Stop "+at);if(!halt_x.get_halt(at,pl))throw "Missing stop "+name+" at "+at;}
function service(pl,wt,name,depot_pos,vehicles,stops,count) {
    local before={};foreach(l in pl.get_line_list())before[l.id]<-true;
    pl.create_line(wt);
    local line=null;foreach(l in pl.get_line_list())if(!(l.id in before))line=l;
    if(line==null)throw "Line creation failed: "+name;
    line.set_name(name);
    local entries=[];foreach(at in stops)entries.append(schedule_entry_x(at,0,0));
    // Visit intermediate stops in both directions on this out-and-back line.
    for(local i=stops.len()-2;i>0;i--)entries.append(schedule_entry_x(stops[i],0,0));
    local schedule=schedule_x(wt,entries);
    checked(line.change_schedule(pl,schedule),"Schedule "+name);
    local depot=depot_x(depot_pos.x,depot_pos.y,depot_pos.z);
    for(local i=0;i<count;i++) {
        local c=convoy_x(0);
        foreach(v in vehicles) {
            checked(depot.append_vehicle(pl,c,vehicle_desc_x(v)),"Purchase "+v);
            c=depot.get_convoy_list()[0];
        }
        c.set_name(name+" / "+(i+1));
        checked(c.set_line(pl,line),"Assign "+name);
        schedule.current=(i*entries.len()/count).tointeger();
        checked(c.change_schedule(pl,schedule),"Distribute departures "+name);
        checked(depot.start_all_convoys(pl),"Start "+name);
        if(c.is_in_depot())throw "Still in depot: "+name;
    }
}

debug.pause(); gui.close_all_windows();
if(world.get_size().x!=160 || world.get_size().y!=120 || world.get_convoy_list().get_count()!=0)
    throw "Use an empty transport-lab base in a disposable test profile";
local pl=player_x(0);
function route(points,name="wooden_sleeper_track") {
    local pl=player_x(0);
    for(local i=1;i<points.len();i++)way(pl,name,points[i-1],points[i]);
}
// Straight approach, a long staircase diagonal, and a straight exit.
route([p(18,20),p(26,20),p(40,34),p(49,34)]);
local supply=wayobj_desc_x.get_available_wayobjs(wt_rail)[0];
checked(command_x.build_wayobj(pl,p(18,20),p(49,34),supply),"Catenary");
// Opposite diagonal, isolated right-angle bend, S-bend, and junction.
route([p(55,34),p(69,20)]);
route([p(18,42),p(26,42),p(26,48)]);
route([p(34,42),p(35,42),p(35,43),p(36,43),p(36,42),p(37,42)]);
route([p(44,42),p(48,42)]); route([p(46,40),p(46,44)]);
// Rail family with custom pak descriptors that have no 2D diagonal images.
route([p(80,20),p(90,30)],"monorail");
route([p(96,20),p(106,30)],"S3D_MaglevTrack");
route([p(112,20),p(122,30)],"S3D_NarrowTrack");
route([p(128,20),p(138,30)],"Rillenschienen");
foreach(x in [20,21,22,46,47,48])stop(pl,"TrainStop",p(x,x<30?20:34));
checked(command_x.build_depot(pl,p(18,20),building_desc_x("TrainDepot")),"Depot");
service(pl,wt_rail,"Diagonal shuttle",p(18,20),["1Ellok","Passagierwagen"],[p(22,20),p(48,34)],1);
gui.visual3d("photo",true);gui.camera3d(33,7,27,-90,-90);
return "built";
