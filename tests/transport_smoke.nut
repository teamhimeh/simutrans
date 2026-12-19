// Run on a fresh or resumed transport-lab. Checks the real engine objects.
try {
    function require(v,m) {if(!v)throw m;}
    local modes={},convoys=0,halts=0;
    foreach(c in world.get_convoy_list()) {
        require(c.get_owner().nr==0,"Unexpected convoy owner");
        require(!c.is_in_depot(),"Convoy remained in depot");
        require(c.get_state()!=5,"Convoy has no route");
        local wt=c.get_vehicles()[0].get_waytype();
        if(!(wt in modes))modes[wt]<-0;
        modes[wt]++;convoys++;
    }
    require(convoys==10,"Expected 10 active services");
    foreach(wt in [1,2,3,5,6,7,8,16])require(wt in modes,"Missing transport mode "+wt);
    require(modes[1]==2 && modes[3]==2,"Expected two feeders and two ferries");
    require(player_x(0).get_line_list().get_count()==10,"Expected 10 lines");
    foreach(line in player_x(0).get_line_list())require(line.get_schedule().entries.len()>=2,"Incomplete schedule");
    foreach(h in halt_list_x())halts++;
    require(halts>=16,"Missing interchanges");
    foreach(r in [[2,14],[5,26],[6,38],[8,50],[2,62]])require(tile_x(80,r[1],0).has_way(r[0]),"Missing rail way "+r[0]);
    require(tile_x(80,62,0).has_way(1),"Tram must share a road");
    require(tile_x(80,14,0).get_way(2).is_electrified(),"Electric railway lacks catenary");
    require(tile_x(80,38,0).get_way(6).is_electrified(),"Maglev lacks power supply");
    foreach(x in [30,120])require(tile_x(x,78,0).has_way(16),"Missing runway");
    require(tile_x(80,88,0).has_way(3),"Missing canal");
    local wire=tile_x(55,68,0).find_object(mo_powerline);
    local farWire=tile_x(98,72,0).find_object(mo_powerline);
    require(wire!=null && farWire!=null && wire.is_connected(farWire),"Disconnected electricity line");
    return "PASS: all 8 transport modes, 10 active convoys/lines, shared tram road, both airports, canal and electrification. Stations="+halts;
}catch(e){return "FAIL: "+e;}
