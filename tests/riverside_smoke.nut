try {
    function require(ok,text){if(!ok)throw text;}
    local cities=0,population=0;foreach(c in city_list_x()){cities++;population+=c.get_citizens()[0];}
    require(cities==3,"Expected three real towns");
    require(population>12000,"Cities did not develop");
    require(player_x(0).get_line_list().get_count()==4,"Expected four scheduled lines");
    require(world.get_convoy_list().get_count()==4,"Expected a train and three buses");
    local trains=0,buses=0;
    foreach(c in world.get_convoy_list()) {
        require(!c.is_in_depot(),"Vehicle has not entered service");
        if(c.get_waytype()==wt_rail)trains++;
        if(c.get_waytype()==wt_road)buses++;
    }
    require(trains==1&&buses==3,"Wrong vehicle mix");
    foreach(x in [38,66,100]) {
        require(tile_x(x,93,0).has_way(wt_rail),"Missing railway");
        require(tile_x(x,91,0).has_way(wt_road),"Missing feeder road");
    }
    require(player_x(0).get_current_cash()>4000000,"Unhealthy starter funds");
    return "PASS: Riverside has 3 native towns, 4 lines, 1 train, 3 buses and working infrastructure";
} catch(e){return "FAIL: "+e;}
