// Independent OTRP carriageways. Each permits passing in the second
// lane, and the order of the build points sets its legal direction.
function express_road(pl, points, reverse = false) {
    if (reverse) points.reverse();
    local options = {
        overtaking_mode = oneway_mode,
        street_flag = road_avoid_cityroad | road_no_building | road_pedestrian_no_entry,
        allow_closed_diagonal = false
    };
    for (local i = 1; i < points.len(); i++) {
        local a = points[i-1], b = points[i];
        checked(command_x.build_road(pl, a, b, way_desc_x("S3D_RoadExpress"), true, options),
                "Expressway " + a + " to " + b);
    }
}

function express_interchange(pl) {
    // One quadrant of a full cloverleaf. The direct slip and the 270-degree
    // loop connect opposite movements without crossing each other at grade.
    // Mirror both curves around the two median strips, reversing their
    // traffic direction for each reflection or a change in driving side.
    local left = settings.get_drive_on_left();
    foreach (sx in [-1, 1]) foreach (sy in [-1, 1]) {
        local x = sx < 0 ? 79 : 80, y = sy < 0 ? 49 : 50;
        local pt = function(u,v) { return p(x+sx*u, y+sy*v); };
        local slip = [pt(0,11), pt(5,11), pt(11,5), pt(11,0)];
        local loop = [pt(5,0), pt(5,1), pt(7,3), pt(7,5),
                      pt(5,7), pt(3,7), pt(1,5), pt(0,5)];
        local reverse = (sx != sy) != left;
        express_road(pl, slip, reverse);
        express_road(pl, loop, reverse);
    }
    // Build the through roads across the ramp ends so the only junctions
    // are merges and diverges. The east-west expressway stays at grade.
    foreach (y in [49, 50]) {
        local westbound = (y == 49) != left;
        express_road(pl, [p(26,y), p(132,y)], westbound);
    }
    foreach (x in [79, 80]) {
        local northbound = (x == 80) != left;
        express_road(pl, [p(x,31), p(x,47)], northbound);
        express_road(pl, [p(x,52), p(x,63)], northbound);
        checked(command_x.build_bridge(pl, p(x,47), p(x,52), bridge_desc_x("ModernRoad")),
                "Expressway bridge " + x);
        // build_bridge defaults to two-way. Apply the native one-way road
        // tool over each complete deck, including both approach slopes.
        express_road(pl, [p(x,46), p(x,53)], northbound);
    }
    foreach (x in [26, 132]) way(pl, "asphalt_road", p(x,31), p(x,63));
}

function express_terminal(pl, junction, x, y, name = null) {
    local sign = x < junction ? -1 : 1;
    local at = p(x,y), yard = p(x+4*sign, y);
    way(pl, "asphalt_road", p(junction,y), yard);
    // The articulated JumboCruiser needs two consecutive loading tiles.
    stop(pl, "BusStop", at);
    stop(pl, "BusStop", p(x-sign,y));
    if (name == null) {
        stop(pl, "Eingang", p(x,30));
        checked(command_x(tool_merge_stop).work(pl, p(x,28), at, ""), "Airport concourse");
    }
    else {
        halt_x.get_halt(at, pl).set_name(name);
    }
    checked(command_x.build_depot(pl, yard, building_desc_x("CarDepot")), "Depot " + yard);
    return {stop = at, depot = depot_x(yard.x, yard.y, yard.z)};
}

// Dispatch from both ends, with one coach per terminal call. A native
// line owns the timetable so later edits apply to the entire fleet.
function express_line(pl, name, vehicles, calls) {
    persistent.stage = name;
    local before = {};
    foreach (l in pl.get_line_list()) before[l.id] <- true;
    pl.create_line(wt_road);
    local line = null;
    foreach (l in pl.get_line_list()) if (!(l.id in before)) line = l;
    if (line == null) throw "Line creation failed";
    line.set_name(name);
    local entries = [];
    foreach (call in calls) entries.append(schedule_entry_x(call.stop, 0, 0));
    local timetable = schedule_x(wt_road, entries);
    checked(line.change_schedule(pl, timetable), "Line schedule");
    local number = 0;
    foreach (i, call in calls) {
        if (!("depot" in call)) continue; // pass-through waypoint
        local depot = call.depot, bus = convoy_x(0);
        foreach (vehicle in vehicles) {
            checked(depot.append_vehicle(pl, bus, vehicle_desc_x(vehicle)), "Purchase " + vehicle);
            bus = depot.get_convoy_list()[0];
        }
        bus.set_name(name + " / " + (++number));
        checked(bus.set_line(pl, line), "Assign " + bus.get_name());
        timetable.current = i;
        checked(bus.change_schedule(pl, timetable), "Set departure");
        checked(depot.start_all_convoys(pl), "Dispatch");
        if (bus.is_in_depot()) throw "Coach remained in depot";
    }
}

function build_highway(pl) {
    persistent.stage = "Expressway and central interchange";
    express_interchange(pl);
    persistent.stage = "Coach terminals";
    local westAir = express_terminal(pl,26,34,31);
    local eastAir = express_terminal(pl,132,124,31);
    local north = express_terminal(pl,79,83,31,"North Central");
    local south = express_terminal(pl,79,83,63,"South Central");
    local west = express_terminal(pl,26,34,63,"West Terminal");
    local east = express_terminal(pl,132,124,63,"East Terminal");
    local jumbo = ["JumboCruiser", "JumboCruiserBack1"];
    express_line(pl, "X1 West Airport - East Terminal", jumbo, [westAir, east]);
    express_line(pl, "X2 East Airport - West Terminal", jumbo, [eastAir, west]);
    express_line(pl, "X3 Central Express", ["BuessingLinie"], [west, north, south, east, south, north]);
    // The trip planner can favour a U-turn at the far city over a tight
    // loop. Route the airport coaches via the two inner ramps on that leg.
    local x4 = [westAir, south, {stop = p(87,45)}];
    local x5 = [eastAir, north, {stop = p(72,54)}];
    if (settings.get_drive_on_left()) {
        x4.reverse();
        x5.reverse();
    }
    express_line(pl, "X4 West Airport - South Central", ["BuessingLinie"], x4);
    express_line(pl, "X5 East Airport - North Central", ["BuessingLinie"], x5);
}

// Prime the bus routes once. Airport-to-airport trips are left to the airline.
function seed_highway() {
    // New lines enter the halt graph in the next simulation steps.
    sleep();
    sleep();
    local count = 0;
    foreach (pair in [[34,31,124,63], [124,31,34,63], [34,63,83,31],
                      [83,31,83,63], [83,63,124,63], [34,63,124,63],
                      [34,31,83,63], [124,31,83,31]]) {
        local a = coord(pair[0],pair[1]), b = coord(pair[2],pair[3]);
        if (world.generate_goods(a,b,good_desc_x.passenger,60) == 1) count += 60;
        if (world.generate_goods(b,a,good_desc_x.passenger,60) == 1) count += 60;
    }
    return count;
}
