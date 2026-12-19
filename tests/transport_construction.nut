// Run on transport-lab. Uses its reserved central test areas; leaves a gallery
// for visual inspection. Existing services and stations are not changed.
try {
    function require(ok,message) {if(!ok)throw message;}
    function checked(e,message) {if(e!=null && e!="" && e!=true)throw message+": "+e;}
    function p(x,y,z=0) {return coord3d(x,y,z);}
    local pl=player_x(0), count=0;
    foreach(i,wt in [1,2,3,5,6,8]) {
        local x=40+i*12;
        local bridges=bridge_desc_x.get_available_bridges(wt);
        require(bridges.len()>0,"Missing bridge "+wt);
        local d=bridges[bridges.len()-1];
        checked(command_x.build_way(pl,p(x+3,18),p(x+3,22),way_desc_x("asphalt_road"),true),"Road below bridge");
        checked(command_x.build_bridge(pl,p(x,20),p(x+(d.get_max_length()>0 && d.get_max_length()<6?d.get_max_length():6),20),d),"Bridge "+wt);
        local deck=square_x(x+3,20).get_tile_at_height(1);
        require(deck!=null && deck.is_bridge() && deck.has_way(wt),"No elevated bridge deck for "+wt);
        require(tile_x(x+3,20,0).has_way(1),"Bridge removed road below it");
        count++;
    }
    foreach(i,data in [[5,"elevated_monorail","TrainStopMaglev"],[6,"S3D_MaglevElevated","S3D_MaglevStop"],[8,"S3D_NarrowElevated","S3D_NarrowStop"]]) {
        local x=40+i*20;
        checked(command_x.build_way(pl,p(x,32),p(x+8,32),way_desc_x(data[1]),true),"Elevated "+data[1]);
        local deck=square_x(x+4,32).get_tile_at_height(1);
        require(deck!=null && deck.has_way(data[0]),"Missing elevated way "+data[0]);
        checked(command_x(tool_build_station).work(pl,p(x+4,32,1),data[2]),"Elevated station");
        require(tile_x(x+4,32,1).get_halt()!=null,"Missing elevated station");
        count++;
    }
    foreach(i,wt in [1,2,6,8]) {
        local x=40+i*12;
        foreach(y in [44,45])foreach(dx in [0,1])checked(command_x.grid_raise(pl,p(x+dx,y)),"Raise tunnel hill");
        local tunnel=tunnel_desc_x.get_available_tunnels(wt)[0];
        checked(command_x(tool_build_tunnel).work(pl,p(x,43),tunnel.get_name()),"Tunnel "+wt);
        require(tile_x(x,43,0).is_tunnel() && tile_x(x,44,0).has_way(wt),"Missing tunnel "+wt);
        count++;
    }
    // Road/rail sharing and removal must preserve the other way.
    local a=p(96,44),b=p(104,44);
    checked(command_x.build_way(pl,a,b,way_desc_x("asphalt_road"),true),"Shared road");
    checked(command_x.build_way(pl,a,b,way_desc_x("Rillenschienen"),true),"Shared tram");
    require(tile_x(100,44,0).has_way(1) && tile_x(100,44,0).has_way(2),"Tram erased road");
    checked(command_x(tool_remove_way).work(pl,a,b,"2"),"Remove only tram");
    require(tile_x(100,44,0).has_way(1) && !tile_x(100,44,0).has_way(2),"Tram removal damaged road");
    checked(command_x(tool_remove_way).work(pl,a,b,"1"),"Remove test road");
    count++;
    // Regression: four-connected open water used to reject shipyards.
    checked(command_x.build_depot(pl,p(60,108,-2),building_desc_x("ShipDepot")),"Open-sea shipyard");
    require(depot_x(60,108,-2).get_owner().nr==0,"Shipyard did not build");
    checked(command_x(tool_remover).work(pl,p(60,108,-2)),"Remove test shipyard");
    count++;
    return "PASS: "+count+" construction cases (6 bridges, 3 elevated stations, 4 tunnels, shared road/tram removal, open-sea shipyard).";
} catch(e) {return "FAIL: "+e;}
