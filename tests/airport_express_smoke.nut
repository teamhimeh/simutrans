// Read-only. Run with run_squirrel on Airport Express after setup, or after
// loading a save. A road tile alone does not prove the OTRP lane direction.
try {
    function require(ok, text) { if (!ok) throw text; }
    local pl = player_x(0), towns = 0;
    foreach (town in city_list_x()) towns++;
    require(towns == 6, "Expected the six airport and bayside towns");

    function road_dirs(tile, bridge = false) {
        local road = tile.find_object(mo_way), pos = "("+tile.x+","+tile.y+","+tile.z+")";
        require(road && road.get_overtaking_mode() == oneway_mode, "Missing one-way road at " + pos);
        if (bridge) require(tile.find_object(mo_bridge), "Missing expressway bridge at " + pos);
        else require(road.get_desc().get_name() == "S3D_RoadExpress", "Wrong road at " + pos);
        return tile.get_way_dirs_masked(wt_road);
    }
    local left = settings.get_drive_on_left();
    foreach (y in [49, 50]) for (local x = 27; x <= 131; x++) {
        local tile = tile_x(x,y,0), west = (y == 49) != left;
        require((road_dirs(tile) & dir.eastwest) == (west ? dir.west : dir.east), "Broken east-west road at " + tile);
    }
    foreach (x in [79, 80]) for (local y = 32; y <= 62; y++) {
        local tile = tile_x(x,y,y >= 48 && y <= 51 ? 1 : 0), south = (x == 79) != left;
        local d = road_dirs(tile, y >= 47 && y <= 52);
        require((d & dir.northsouth) == (south ? dir.south : dir.north), "Broken north-south road at " + tile);
    }

    // Follow each directed ramp all the way from its exit to its merge.
    // The through roads are checked independently above, including both decks.
    foreach (sx in [-1, 1]) foreach (sy in [-1, 1]) foreach (radius in [5, 11]) {
        local x = sx < 0 ? 79 : 80, y = sy < 0 ? 49 : 50;
        local horizontal = tile_x(x+sx*radius,y,0), vertical = tile_x(x,y+sy*radius,0);
        local fromEW = (radius == 5) != ((sx != sy) != left);
        local from = fromEW ? horizontal : vertical, to = fromEW ? vertical : horizontal;
        local exit = fromEW ? (sy < 0 ? dir.north : dir.south) : (sx < 0 ? dir.west : dir.east);
        require(road_dirs(from) & exit, "Missing ramp exit at " + from);
        local tile = from.get_neighbour(wt_road, exit);
        local length = 1;
        while (tile && (tile.x != to.x || tile.y != to.y)) {
            local d = road_dirs(tile);
            require(dir.is_single(d) && ++length <= 24, "Broken ramp at " + tile);
            tile = tile.get_neighbour(wt_road, d);
        }
        require(tile && dir.is_single(road_dirs(tile)), "Missing one-way merge at " + to);
    }

    foreach (x in [34, 124]) {
        local gate = halt_x.get_halt(coord3d(x,28,0), pl);
        local other = halt_x.get_halt(coord3d(x+4,28,0), pl);
        local bus = halt_x.get_halt(coord3d(x,31,0), pl);
        require(gate && other && bus && gate.id == other.id && gate.id == bus.id,
                "Disconnected gates or coach terminal at " + x);
        for (local i = x-12; i <= x+14; i++)
            require(tile_x(i,20,0).has_way(wt_air), "Runway gap at " + i);
    }
    foreach (x in [39, 40]) foreach (y in [32, 33]) {
        local club = tile_x(x,y,0).find_object(mo_building);
        require(club && club.get_desc().get_name() == "Tennis_Court", "Missing tennis court at " + x + "," + y);
    }

    local aircraft = 0, jumbo = 0, coach = 0;
    local northEastLoop = false, southWestLoop = false;
    require(pl.get_line_list().get_count() == 7, "Expected five bus and two airline services");
    foreach (line in pl.get_line_list()) {
        local entries = line.get_schedule().entries;
        require(entries.len() >= 2 && line.get_convoy_list().get_count() > 0,
                "Incomplete service " + line.get_name());
        foreach (at in entries) {
            if (at.x == 87 && at.y == 45) northEastLoop = true;
            if (at.x == 72 && at.y == 54) southWestLoop = true;
        }
    }
    require(northEastLoop && southWestLoop, "Missing coach waypoints through the inner loops");
    foreach (c in world.get_convoy_list()) {
        require(c.get_owner().nr == 0 && !c.is_in_depot() && c.get_state() != 5,
                "Wrong owner, depot or NO_ROUTE for " + c.get_name());
        local v = c.get_vehicles();
        if (c.get_waytype() == wt_air) aircraft++;
        else if (c.get_waytype() == wt_road && v[0].get_name() == "JumboCruiser") {
            require(v.len() == 2 && v[1].get_name() == "JumboCruiserBack1", "Incomplete articulated coach");
            jumbo++;
        }
        else if (c.get_waytype() == wt_road && v[0].get_name() == "BuessingLinie") coach++;
        else throw "Unexpected vehicle " + c.get_name();
    }
    require(aircraft == 2 && jumbo == 4 && coach == 10, "Incomplete airport fleet");
    return "PASS: six towns, tennis court, both airport interchanges, two divided expressways, twin bridges, all eight ramps, fourteen coaches and two aircraft";
} catch (e) { return "FAIL: " + e; }
