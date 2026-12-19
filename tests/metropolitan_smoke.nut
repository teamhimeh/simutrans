try {
    function require(ok,text){if(!ok)throw text;}
    local towns=0,population=0,stations=0,pax=0,trains=0,buses=0;
    foreach(c in city_list_x()){towns++;population+=c.get_citizens()[0];}
    foreach(h in halt_list_x())stations++;
    foreach(n in player_x(0).get_transported_pax())pax+=n;
    require(towns==7 && population>=50000,"Expected seven developed towns");
    require(stations==90,"Expected ninety native stations");
    require(player_x(0).get_line_list().get_count()==11,"Missing scheduled lines");
    require(world.get_convoy_list().get_count()==31,"Missing in-service vehicles");
    foreach(c in world.get_convoy_list()){
        require(!c.is_in_depot() && c.get_state()!=5,"Depot or NO_ROUTE convoy");
        if(c.get_waytype()==wt_rail)trains++;
        if(c.get_waytype()==wt_road)buses++;
    }
    require(trains==1 && buses==30,"Wrong vehicle mix");
    require(pax>10000,"Missing ordinary passenger activity in the prepared save");
    foreach(x in [42,66,90]) {
        local rail=halt_x.get_halt(coord3d(x,96,0),player_x(0));
        local bus=halt_x.get_halt(coord3d(x,94,0),player_x(0));
        require(rail && bus && rail.id==bus.id,"Disconnected rail/bus interchange");
    }
    return "PASS: "+population+" residents, "+stations+" stations, 11 lines, 30 buses, 1 train, "+pax+" native passenger legs";
} catch(e){return "FAIL: "+e;}
