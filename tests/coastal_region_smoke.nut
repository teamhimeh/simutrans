try {
    function require(ok,text){if(!ok)throw text;}
    local size=world.get_size(), towns=0, population=0, stations=0;
    require(size.x==512 && size.y==512,"Expected 512 x 512 world");
    foreach(c in city_list_x()){towns++;population+=c.get_citizens()[0];}
    foreach(h in halt_list_x())stations++;
    require(towns==6 && population>=60000,"Missing developed regional cities");
    local pl=player_x(0), buses=0,trains=0,ships=0,e233=0,j313=0;
    require(pl.get_line_list().get_count()==48,"Expected 42 bus, 4 rail and 2 ferry lines");
    foreach(l in pl.get_line_list())require(l.get_schedule().entries.len()>=2,"Missing line schedule");
    foreach(c in world.get_convoy_list()) {
        require(!c.is_in_depot() && c.get_state()!=5,"Depot or NO_ROUTE: "+c.get_name());
        if(c.get_waytype()==wt_road)buses++;
        else if(c.get_waytype()==wt_water)ships++;
        else if(c.get_waytype()==wt_rail) {
            trains++;
            local vs=c.get_vehicles(),name=vs[0].get_name();
            if(name=="S3D_E233_Leading") {e233++;require(vs.len()==6,"E233 must have 6 cars");}
            else if(name=="S3D_313_Leading") {j313++;require(vs.len()==4,"313 must have 4 cars");}
            else throw "Unexpected regional train";
            require(vs[vs.len()-1].get_name().find("Trailing")!=null,"Missing outward-facing rear cab");
        }
    }
    require(buses==90 && trains==4 && ships==5 && e233==2 && j313==2,"Incomplete service fleet");
    foreach(pair in [[coord3d(72,124,0),coord3d(72,128,0)],
                     [coord3d(216,124,0),coord3d(216,136,0)],
                     [coord3d(360,124,0),coord3d(360,131,0)],
                     [coord3d(72,244,0),coord3d(72,252,-2)],
                     [coord3d(216,244,0),coord3d(216,252,-2)],
                     [coord3d(322,372,0),coord3d(318,372,-2)]]) {
        local a=halt_x.get_halt(pair[0],pl),b=halt_x.get_halt(pair[1],pl);
        require(a && b && a.id==b.id,"Broken bus/rail/ferry interchange");
    }
    require(square_x(280,330).get_ground_tile().is_water(),"Island channel missing");
    return "PASS: 512 x 512, "+population+" residents, "+stations+" stations, 90 buses, 2 E233 sets, 2 313 sets, 5 ferries";
}catch(e){return "FAIL: "+e;}
