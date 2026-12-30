//
// This file is part of the Simutrans project under the Artistic License.
// (see LICENSE.txt)
//

//
// Tests for the schedule flag "vertical take off and landing" (schedule flags 1<<7).
//
// Layout on the 16x16 map:
//
//   hangar (4,7) - taxiway - (7,7) stop A
//   stop B (11,7): short dead end taxiway without runway or depot
//
// The runway tests add a runway through (6,y), and a second airport at (10,y) - (11,7).
// The flag holds for the whole schedule; pass stops and waypoints are not stops.
//

// a slow aircraft: the approach to a runway of a fast one does not fit into the 16x16 map
local AV_FLAG = 1 << 7
local AV_PASS = (1 << 14) | (1 << 2) | (1 << 3)


function _av_stop_pos(name)
{
	if (name == "a") return coord3d(7, 7, 0)
	return coord3d(11, 7, 0)
}


function _av_build_isolated_stop(pl, pos)
{
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	local next = coord3d(pos.x + 1, pos.y, pos.z)
	ASSERT_EQUAL(command_x.build_way(pl, pos, next, taxiway, true), null)
	ASSERT_EQUAL(command_x.build_station(pl, pos, building_desc_x("AirStop")), null)
}


// the public player builds runways: the active player may not build them near the map
// border, and the whole 16x16 map is near it
function _av_build_runway(x)
{
	local runway = way_desc_x.get_available_ways(wt_air, st_elevated)[0]
	ASSERT_EQUAL(command_x.build_way(player_x(1), coord3d(x, 6, 0), coord3d(x, 8, 0), runway, true), null)
}


function _av_build_base(pl)
{
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	ASSERT_EQUAL(command_x.build_way(pl, coord3d(4, 7, 0), _av_stop_pos("a"), taxiway, true), null)
	ASSERT_EQUAL(command_x.build_station(pl, _av_stop_pos("a"), building_desc_x("AirStop")), null)
	ASSERT_EQUAL(command_x.build_depot(pl, coord3d(4, 7, 0), get_depot_by_wt(wt_air)), null)
}


// removes stop (or depot) and taxiway of one tile
function _av_remove_tile(pl, pos)
{
	if (square_x(pos.x, pos.y).get_ground_tile().has_way(wt_air)) {
		command_x(tool_remover).work(pl, pos)
		command_x(tool_remove_way).work(pl, pos, pos, "" + wt_air)
		if (square_x(pos.x, pos.y).get_ground_tile().has_way(wt_air)) {
			// runway
			command_x(tool_remove_way).work(player_x(1), pos, pos, "" + wt_air)
		}
	}
}


// removes everything of the player; convoys first
function _av_cleanup(pl)
{
	debug.set_game_speed(1)
	foreach (cnv in world.get_convoy_list()) {
		cnv.destroy(pl)
	}
	sleep()
	sleep()
	for (local n = 0; n < 2; n++) {
		for (local x = 0; x < 16; x++) {
			for (local y = 0; y < 16; y++) {
				local tile = square_x(x, y).get_ground_tile()
				_av_remove_tile(pl, coord3d(x, y, tile.z))
			}
		}
	}
	RESET_ALL_PLAYER_FUNDS()
}


// a schedule of the given entries, vertical or not
function _av_flagged(entries, vertical)
{
	local schedule = schedule_x(wt_air, entries)
	if (vertical) schedule.flags = AV_FLAG
	return schedule
}


function _av_schedule(positions, vertical)
{
	local list = []
	foreach (pos in positions) {
		list.append(schedule_entry_x(pos, 0, 0))
	}
	return _av_flagged(list, vertical)
}


function _av_start(pl, positions, vertical = true)
{
	local depot = depot_x(4, 7, 0)
	depot.append_vehicle(pl, convoy_x(0), vehicle_desc_x("Hadley-Page-V1500"))
	local list = depot.get_convoy_list()
	local cnv = list[list.len() - 1]
	cnv.change_schedule(pl, _av_schedule(positions, vertical))
	depot.start_convoy(pl, cnv)
	return cnv
}


function _av_arrivals(pos)
{
	local sum = 0
	foreach (n in square_x(pos.x, pos.y).get_ground_tile().get_halt().get_convoys()) {
		sum += n
	}
	return sum
}


// taking off or landing on the runway in column x (the taxiway crosses it at y=7)
function _av_on_runway(cnv, x)
{
	local p = cnv.get_pos()
	return p.x == x && p.y != 7 && p.z == 0
}


// true, if the runway is used before the first arrival at pos
function _av_wait_runway(cnv, x, pos)
{
	local used = false
	_av_wait(function() {
		if (_av_on_runway(cnv, x)) used = true
		return _av_arrivals(pos) >= 1
	})
	return used
}


// waits until check() is true; false after too many steps or if the convoy is gone
function _av_wait(check)
{
	for (local i = 0; i < 20000; i++) {
		if (check()) return true
		sleep()
	}
	return false
}


function test_air_vertical_between_isolated_stops()
{
	local pl = player_x(0)
	_av_build_base(pl)
	_av_build_isolated_stop(pl, _av_stop_pos("b"))
	debug.set_game_speed(20)

	_av_start(pl, [_av_stop_pos("b"), _av_stop_pos("a")])
	local b = _av_wait(@() _av_arrivals(_av_stop_pos("b")) >= 2)
	local a = _av_wait(@() _av_arrivals(_av_stop_pos("a")) >= 2)

	_av_cleanup(pl)
	ASSERT_TRUE(b)
	ASSERT_TRUE(a)
}


// a stop with a runway is used vertically too. The hangar is not a stop of the schedule,
// so the way from it to the first stop still uses the runway.
function test_air_vertical_runway_airport_is_vertical()
{
	local pl = player_x(0)
	_av_build_base(pl)
	_av_build_runway(6)
	_av_build_isolated_stop(pl, _av_stop_pos("b"))
	debug.set_game_speed(20)

	local cnv = _av_start(pl, [_av_stop_pos("b"), _av_stop_pos("a")])
	// (the taxiway from the hangar crosses the runway column at y=7)
	local from_hangar = _av_wait_runway(cnv, 6, _av_stop_pos("b"))
	local on_runway = false
	local rounds = _av_wait(function() {
		if (_av_on_runway(cnv, 6)) on_runway = true
		return _av_arrivals(_av_stop_pos("a")) >= 2
	})

	_av_cleanup(pl)
	ASSERT_TRUE(from_hangar)
	ASSERT_TRUE(rounds)
	ASSERT_FALSE(on_runway)
}


function test_air_vertical_two_aircraft_share_a_stop()
{
	local pl = player_x(0)
	_av_build_base(pl)
	_av_build_isolated_stop(pl, _av_stop_pos("b"))
	debug.set_game_speed(20)

	local first = _av_start(pl, [_av_stop_pos("b"), _av_stop_pos("a")])
	local left = _av_wait(@() first.get_pos().x > 8)
	local second = _av_start(pl, [_av_stop_pos("b"), _av_stop_pos("a")])

	local together = 0
	local done = _av_wait(function() {
		local p = first.get_pos()
		local q = second.get_pos()
		if (first.is_loading() && second.is_loading() && p.x == q.x && p.y == q.y) together++
		return _av_arrivals(_av_stop_pos("b")) >= 6
	})

	_av_cleanup(pl)
	ASSERT_TRUE(left)
	ASSERT_TRUE(done)
	ASSERT_EQUAL(together, 0)
}


function test_air_vertical_no_flag_uses_runway()
{
	local pl = player_x(0)
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	_av_build_base(pl)
	_av_build_runway(6)
	_av_build_runway(10)
	ASSERT_EQUAL(command_x.build_way(pl, coord3d(10, 7, 0), coord3d(11, 7, 0), taxiway, true), null)
	ASSERT_EQUAL(command_x.build_station(pl, coord3d(11, 7, 0), building_desc_x("AirStop")), null)
	debug.set_game_speed(20)

	local cnv = _av_start(pl, [coord3d(11, 7, 0), _av_stop_pos("a")], false)
	// the first leg starts at the hangar, so look at the legs between the stops
	local b = _av_wait(@() _av_arrivals(coord3d(11, 7, 0)) >= 1)
	local on_runway = _av_wait(@() _av_on_runway(cnv, 6))

	_av_cleanup(pl)
	ASSERT_TRUE(on_runway)
	ASSERT_TRUE(b)
}


function test_air_vertical_flag_removed_in_flight()
{
	local pl = player_x(0)
	_av_build_base(pl)
	_av_build_isolated_stop(pl, _av_stop_pos("b"))
	debug.set_game_speed(20)

	local cnv = _av_start(pl, [_av_stop_pos("b"), _av_stop_pos("a")])
	local cruising = _av_wait(@() cnv.get_pos().x >= 8 && cnv.get_pos().x <= 9)
	cnv.change_schedule(pl, _av_schedule([_av_stop_pos("b"), _av_stop_pos("a")], false))
	// the leg which is under way still ends with a vertical landing
	local b = _av_wait(@() _av_arrivals(_av_stop_pos("b")) >= 1)

	_av_cleanup(pl)
	ASSERT_TRUE(cruising)
	ASSERT_TRUE(b)
}


// while the stop is taken, further aircraft wait in the air, one behind the other
function test_air_vertical_waits_in_the_air()
{
	local pl = player_x(0)
	local b = _av_stop_pos("b")
	local a = _av_stop_pos("a")
	_av_build_base(pl)
	_av_build_isolated_stop(pl, b)
	debug.set_game_speed(20)

	// the first one stays at B: it waits for a load which never comes
	local stay = [b, a]
	local first = _av_start(pl, stay)
	local entries = [schedule_entry_x(b, 100, 0), schedule_entry_x(a, 0, 0)]
	first.change_schedule(pl, _av_flagged(entries, true))
	local arrived = _av_wait(@() first.is_loading() && first.get_pos().x == b.x)

	local second = _av_start(pl, stay)
	local second_waits = _av_wait(@() second.is_waiting() && second.get_pos().x > a.x + 1)
	local third = _av_start(pl, stay)
	local third_waits = _av_wait(@() third.is_waiting() && third.get_pos().x > a.x)
	for (local i = 0; i < 200; i++) sleep()
	local p = second.get_pos()
	local q = third.get_pos()
	print("  n=waiting at " + p.tostring() + " and " + q.tostring())

	// let the first one go: the second one is served before the third one
	first.change_schedule(pl, _av_schedule(stay, true))
	local third_too_early = false
	local second_lands = _av_wait(function() {
		local r = third.get_pos()
		if (r.x == b.x && r.y == b.y) third_too_early = true
		local t = second.get_pos()
		return t.x == b.x && t.y == b.y
	})
	local third_lands = _av_wait(@() third.get_pos().x == b.x && third.get_pos().y == b.y)

	_av_cleanup(pl)
	ASSERT_TRUE(arrived)
	ASSERT_TRUE(second_waits)
	ASSERT_TRUE(third_waits)
	ASSERT_TRUE(p.x != b.x)
	ASSERT_TRUE(p.x != q.x || p.y != q.y)
	ASSERT_TRUE(second_lands)
	ASSERT_FALSE(third_too_early)
	ASSERT_TRUE(third_lands)
}


// an aircraft waiting in the air does not occupy the stop tile below it
function test_air_vertical_taxi_below_waiting_aircraft()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = _av_stop_pos("b")
	// another stop on a dead end of the taxiway, exactly where aircraft wait for B
	local c = coord3d(b.x - 2, b.y, b.z)
	_av_build_base(pl)
	_av_build_isolated_stop(pl, b)
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	local corners = [coord3d(a.x - 1, a.y, a.z), coord3d(a.x - 1, a.y + 2, a.z), coord3d(c.x, a.y + 2, a.z), c]
	for (local i = 1; i < corners.len(); i++) {
		ASSERT_EQUAL(command_x.build_way(pl, corners[i - 1], corners[i], taxiway, true), null)
	}
	ASSERT_EQUAL(command_x.build_station(pl, c, building_desc_x("AirStop")), null)
	debug.set_game_speed(20)

	local stay = [b, a]
	local first = _av_start(pl, stay)
	local entries = [schedule_entry_x(b, 100, 0), schedule_entry_x(a, 0, 0)]
	first.change_schedule(pl, _av_flagged(entries, true))
	local arrived = _av_wait(@() first.is_loading() && first.get_pos().x == b.x)
	local second = _av_start(pl, stay)
	local waits = _av_wait(@() second.is_waiting() && second.get_pos().x == c.x && second.get_pos().y == c.y)

	// an aircraft without flag taxis from the hangar to the stop below the waiting one
	local third = _av_start(pl, [c, a], false)
	local taxied = _av_wait(@() _av_arrivals(c) >= 1)

	_av_cleanup(pl)
	ASSERT_TRUE(arrived)
	ASSERT_TRUE(waits)
	ASSERT_TRUE(taxied)
}


// an aircraft flies over a pass stop without runway and lands at the stops after it
function test_air_vertical_flagged_pass_stop()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = _av_stop_pos("b")
	local p = coord3d(b.x, b.y + 4, b.z)
	_av_build_base(pl)
	_av_build_isolated_stop(pl, b)
	_av_build_isolated_stop(pl, p)
	debug.set_game_speed(20)

	local cnv = _av_start(pl, [b, a])
	local entries = [schedule_entry_x(b, 100, 20), schedule_entry_x(p, 0, 0), schedule_entry_x(a, 100, 20)]
	entries[1].flags = AV_PASS
	cnv.change_schedule(pl, _av_flagged(entries, true))

	// samples above a stop before loading there: the time it takes to sink
	local function sinking(pos)
	{
		local n = 0
		for (local i = 0; i < 20000; i++) {
			local q = cnv.get_pos()
			if (q.x == pos.x && q.y == pos.y) {
				if (cnv.is_loading()) return n
				n++
			}
			sleep()
		}
		return -1
	}
	sinking(b)
	local sunk_a = sinking(a)
	local sunk_b = sinking(b)
	local passed = _av_wait(@() cnv.get_pos().y > b.y + 1)
	local sunk_a2 = sinking(a)
	print("  n=samples while sinking " + sunk_a + " " + sunk_b + " " + sunk_a2)
	local p_arrivals = _av_arrivals(p)

	_av_cleanup(pl)
	ASSERT_TRUE(passed)
	ASSERT_TRUE(sunk_a >= 12)
	ASSERT_TRUE(sunk_b >= 12)
	ASSERT_TRUE(sunk_a2 >= 12)
	ASSERT_EQUAL(p_arrivals, 0)
}


// the same stop as a normal and as a pass stop: it still lands where it stops
function test_air_vertical_stop_and_pass_stop()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = _av_stop_pos("b")
	_av_build_base(pl)
	_av_build_isolated_stop(pl, b)
	debug.set_game_speed(20)

	local cnv = _av_start(pl, [b, a])
	local entries = [schedule_entry_x(b, 100, 20), schedule_entry_x(a, 100, 20), schedule_entry_x(b, 0, 0), schedule_entry_x(a, 100, 20)]
	entries[2].flags = AV_PASS
	cnv.change_schedule(pl, _av_flagged(entries, true))

	// samples above a stop before loading there: the time it takes to sink
	local function sinking(pos)
	{
		local n = 0
		for (local i = 0; i < 20000; i++) {
			local q = cnv.get_pos()
			if (q.x == pos.x && q.y == pos.y) {
				if (cnv.is_loading()) return n
				n++
			}
			else {
				n = 0
			}
			sleep()
		}
		return -1
	}
	local function leave(pos)
	{
		return _av_wait(@() cnv.get_pos().x != pos.x || cnv.get_pos().y != pos.y)
	}
	local first = sinking(b)
	leave(b)
	local second = sinking(a)
	leave(a)
	// flies over B and lands at A
	local third = sinking(a)
	leave(a)
	local fourth = sinking(b)
	print("  n=samples while sinking " + first + " " + second + " " + third + " " + fourth)

	_av_cleanup(pl)
	ASSERT_TRUE(second >= 12)
	ASSERT_TRUE(third >= 12)
	ASSERT_TRUE(fourth >= 12)
}


// from the hangar by the runway over a pass stop without runway
function test_air_vertical_runway_take_off_over_pass_stop()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = _av_stop_pos("b")
	local p = coord3d(b.x, b.y + 4, b.z)
	_av_build_base(pl)
	_av_build_runway(6)
	_av_build_isolated_stop(pl, b)
	_av_build_isolated_stop(pl, p)
	debug.set_game_speed(20)

	local entries = [schedule_entry_x(p, 0, 0), schedule_entry_x(b, 0, 0), schedule_entry_x(a, 0, 0)]
	entries[0].flags = AV_PASS
	local depot = depot_x(4, 7, 0)
	depot.append_vehicle(pl, convoy_x(0), vehicle_desc_x("Hadley-Page-V1500"))
	local cnv = depot.get_convoy_list()[0]
	cnv.change_schedule(pl, _av_flagged(entries, true))
	depot.start_convoy(pl, cnv)

	local from_hangar = _av_wait_runway(cnv, 6, b)
	local rounds = _av_wait(@() _av_arrivals(a) >= 2)
	local p_arrivals = _av_arrivals(p)

	_av_cleanup(pl)
	ASSERT_TRUE(from_hangar)
	ASSERT_TRUE(rounds)
	ASSERT_EQUAL(p_arrivals, 0)
}


// Taking off from a runway on a bend, vorfahren() puts a tile in front of the route. The position
// of the vertical landing has to move with it: otherwise it is not recognised as vertical any more
// and the aircraft cannot finish the leg, when the flag is removed in flight.
function test_air_vertical_runway_take_off_from_bend()
{
	local pl = player_x(0)
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	// stops fit only on dead ends: the bend at (9,7) is passed on the way from the stop c
	local bend = coord3d(9, 7, 0)
	local c = coord3d(9, 9, 0)
	local b = coord3d(11, 11, 0)
	local d = coord3d(11, 3, 0)
	ASSERT_EQUAL(command_x.build_way(player_x(1), coord3d(4, 7, 0), bend, taxiway, true), null)
	ASSERT_EQUAL(command_x.build_way(player_x(1), bend, c, taxiway, true), null)
	ASSERT_EQUAL(command_x.build_station(pl, c, building_desc_x("AirStop")), null)
	ASSERT_EQUAL(command_x.build_depot(pl, coord3d(4, 7, 0), get_depot_by_wt(wt_air)), null)
	_av_build_runway(6)
	_av_build_isolated_stop(pl, b)
	_av_build_isolated_stop(pl, d)
	debug.set_game_speed(2)

	// (5,7) is only a waypoint
	local cnv = _av_start(pl, [c, coord3d(5, 7, 0)], false)
	local at_bend = _av_wait(@() cnv.get_pos().x == bend.x && cnv.get_pos().y == bend.y)
	// the route is calculated anew here
	cnv.change_schedule(pl, _av_schedule([b, d], true))
	debug.set_game_speed(4)
	// in the air, far before the stop
	local in_the_air = _av_wait(@() cnv.get_pos().x == 9 && cnv.get_pos().y == 5)
	cnv.change_schedule(pl, _av_schedule([b, d], false))
	debug.set_game_speed(20)
	local landed = _av_wait(@() _av_arrivals(b) >= 1)

	_av_cleanup(pl)
	ASSERT_TRUE(at_bend)
	ASSERT_TRUE(in_the_air)
	ASSERT_TRUE(landed)
}


// only the flag of the line schedule changes: its convoys take it over
function test_air_vertical_flag_changed_on_line()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = _av_stop_pos("b")
	_av_build_base(pl)
	_av_build_runway(6)
	_av_build_runway(10)
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	ASSERT_EQUAL(command_x.build_way(pl, coord3d(10, 7, 0), b, taxiway, true), null)
	ASSERT_EQUAL(command_x.build_station(pl, b, building_desc_x("AirStop")), null)

	pl.create_line(wt_air)
	local line = pl.get_line_list()[0]
	line.change_schedule(pl, _av_schedule([b, a], false))
	local depot = depot_x(4, 7, 0)
	depot.append_vehicle(pl, convoy_x(0), vehicle_desc_x("Hadley-Page-V1500"))
	local cnv = depot.get_convoy_list()[0]
	cnv.set_line(pl, line)
	sleep()
	local before = cnv.get_schedule().flags

	line.change_schedule(pl, _av_schedule([b, a], true))
	sleep()
	local after = cnv.get_schedule().flags
	debug.set_game_speed(20)
	depot.start_convoy(pl, cnv)
	local first = _av_wait(@() _av_arrivals(b) >= 1)
	local on_runway = false
	local rounds = _av_wait(function() {
		if (_av_on_runway(cnv, 6) || _av_on_runway(cnv, 10)) on_runway = true
		return _av_arrivals(a) >= 2
	})

	cnv.destroy(pl)
	sleep()
	sleep()
	line.destroy(pl)
	_av_cleanup(pl)
	ASSERT_EQUAL(before & AV_FLAG, 0)
	ASSERT_EQUAL(after & AV_FLAG, AV_FLAG)
	ASSERT_TRUE(first)
	ASSERT_TRUE(rounds)
	ASSERT_FALSE(on_runway)
}


// the stop and the taxiway below a climbing or sinking aircraft are removed
function test_air_vertical_remove_way_and_stop_below()
{
	local pl = player_x(0)
	local b = _av_stop_pos("b")
	_av_build_base(pl)
	_av_build_isolated_stop(pl, b)

	for (local n = 0; n < 2; n++) {
		debug.set_game_speed(20)
		local cnv = _av_start(pl, [b, _av_stop_pos("a")])
		// n == 0: while sinking to B, n == 1: while climbing from B
		if (n == 1) {
			ASSERT_TRUE(_av_wait(@() _av_arrivals(b) >= 1))
		}
		local above = _av_wait(function() {
			local p = cnv.get_pos()
			return p.x == b.x && p.y == b.y && p.z > 0 || (p.x == b.x && p.y == b.y && !cnv.is_loading() && (n == 0 || _av_arrivals(b) >= 1))
		})
		local stop_error = command_x(tool_remover).work(pl, b)
		local way_error = command_x(tool_remove_way).work(pl, b, b, "" + wt_air)
		print("  n=" + n + " pos=" + cnv.get_pos().tostring() + " stop removal: " + stop_error + " way removal: " + way_error)
		for (local i = 0; i < 1000; i++) {
			sleep()
		}
		cnv.destroy(pl)
		sleep()
		sleep()
		ASSERT_TRUE(above)
		ASSERT_EQUAL(stop_error, null)
		ASSERT_EQUAL(way_error, null)

		// the stop tile is free again for the next aircraft
		_av_remove_tile(pl, b)
		_av_remove_tile(pl, coord3d(b.x + 1, b.y, b.z))
		_av_build_isolated_stop(pl, b)
		local next = _av_start(pl, [b, _av_stop_pos("a")])
		local used = _av_wait(@() _av_arrivals(b) >= 1)
		next.destroy(pl)
		sleep()
		sleep()
		ASSERT_TRUE(used)
	}

	_av_cleanup(pl)
}

// Convoys of several aircraft. The test pak set has two made for these tests, which may be
// coupled: of length 8, 4 and 2 (sources in tests/test-aircraft).
local AV_HALF = "TestCopter-Length8"
local AV_QUARTER = "TestCopter-Length4"
local AV_EIGHTH = "TestCopter-Length2"


function _av_start_convoy(pl, names, positions)
{
	local depot = depot_x(4, 7, 0)
	depot.append_vehicle(pl, convoy_x(0), vehicle_desc_x(names[0]))
	local list = depot.get_convoy_list()
	local cnv = list[list.len() - 1]
	for (local i = 1; i < names.len(); i++) {
		depot.append_vehicle(pl, cnv, vehicle_desc_x(names[i]))
	}
	cnv.change_schedule(pl, _av_schedule(positions, true))
	depot.start_convoy(pl, cnv)
	return cnv
}


function _av_aircraft_on(pos)
{
	local n = 0
	foreach (obj in tile_x(pos.x, pos.y, pos.z).get_objects()) {
		if (obj.get_type() == mo_airplane) n++
	}
	return n
}


// Flies the convoy to A and then to B and lets it wait there for a load which never comes.
// Returns the numbers of aircraft on the two stop tiles.
// With B east of A it heads west at A and east at B; with B south of A north and south.
function _av_aircraft_at_stops(names, b = null)
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	if (b == null) b = _av_stop_pos("b")
	_av_build_base(pl)
	_av_build_isolated_stop(pl, b)
	debug.set_game_speed(20)

	local cnv = _av_start_convoy(pl, names, [b, a])
	cnv.change_schedule(pl, _av_flagged([schedule_entry_x(b, 0, 0), schedule_entry_x(a, 100, 0)], true))
	local at_a = _av_wait(@() cnv.is_loading() && cnv.get_pos().x == a.x && cnv.get_pos().y == a.y)
	local on_a = _av_aircraft_on(a)
	cnv.change_schedule(pl, _av_flagged([schedule_entry_x(b, 100, 0), schedule_entry_x(a, 0, 0)], true))
	local at_b = _av_wait(@() cnv.is_loading() && cnv.get_pos().x == b.x && cnv.get_pos().y == b.y)
	local on_b = _av_aircraft_on(b)

	_av_cleanup(pl)
	ASSERT_TRUE(at_a)
	ASSERT_TRUE(at_b)
	return [on_a, on_b]
}


function test_air_vertical_convoy_of_two()
{
	local n = _av_aircraft_at_stops([AV_HALF, AV_HALF])
	ASSERT_EQUAL(n[0], 2)
	ASSERT_EQUAL(n[1], 2)
}


// all of them stop on the one tile, also the last one of four heading west
function test_air_vertical_convoy_of_four()
{
	local n = _av_aircraft_at_stops([AV_QUARTER, AV_QUARTER, AV_QUARTER, AV_QUARTER])
	ASSERT_EQUAL(n[0], 4)
	ASSERT_EQUAL(n[1], 4)
}


// different lengths, together one tile
function test_air_vertical_convoy_of_mixed_lengths()
{
	local n = _av_aircraft_at_stops([AV_HALF, AV_QUARTER, AV_QUARTER])
	ASSERT_EQUAL(n[0], 3)
	ASSERT_EQUAL(n[1], 3)
}


// four of different lengths, the longest first and the longest last, in all four directions
function test_air_vertical_convoy_of_mixed_lengths_all_directions()
{
	local south = coord3d(_av_stop_pos("a").x, _av_stop_pos("a").y + 4, 0)
	foreach (names in [[AV_HALF, AV_QUARTER, AV_EIGHTH, AV_EIGHTH], [AV_EIGHTH, AV_EIGHTH, AV_QUARTER, AV_HALF]]) {
		foreach (b in [_av_stop_pos("b"), south]) {
			local n = _av_aircraft_at_stops(names, b)
			ASSERT_EQUAL(n[0], 4)
			ASSERT_EQUAL(n[1], 4)
		}
	}
}


// the flag of a convoy of several aircraft is removed and set again while it flies
function test_air_vertical_convoy_flag_changed_in_flight()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = _av_stop_pos("b")
	_av_build_base(pl)
	_av_build_isolated_stop(pl, b)
	debug.set_game_speed(20)

	local stay = [b, a]
	local cnv = _av_start_convoy(pl, [AV_HALF, AV_QUARTER, AV_QUARTER], stay)
	local cruising = _av_wait(@() cnv.get_pos().x >= 8 && cnv.get_pos().x <= 9)
	// removed: it waits at B for a load which never comes
	local entries = [schedule_entry_x(b, 100, 0), schedule_entry_x(a, 0, 0)]
	cnv.change_schedule(pl, _av_flagged(entries, false))
	// the leg which is under way still ends with a vertical landing
	local at_b = _av_wait(@() cnv.is_loading() && cnv.get_pos().x == b.x)
	local on_b = _av_aircraft_on(b)

	// set again: it takes off vertically
	cnv.change_schedule(pl, _av_schedule(stay, true))
	local left_b = _av_wait(@() cnv.get_pos().x < b.x - 1)
	// removed and set again while it flies
	cnv.change_schedule(pl, _av_schedule(stay, false))
	sleep()
	cnv.change_schedule(pl, _av_schedule(stay, true))
	local at_a = _av_wait(@() _av_arrivals(a) >= 1)
	local again = _av_wait(@() _av_arrivals(b) >= 2)

	_av_cleanup(pl)
	ASSERT_TRUE(cruising)
	ASSERT_TRUE(at_b)
	ASSERT_EQUAL(on_b, 3)
	ASSERT_TRUE(left_b)
	ASSERT_TRUE(at_a)
	ASSERT_TRUE(again)
}


// short enough to lift off, but not flagged: from a stop it rolls to the runway as before
function test_air_vertical_short_convoy_without_flag_uses_runway()
{
	local pl = player_x(0)
	local b = _av_stop_pos("b")
	local a = _av_stop_pos("a")
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	_av_build_base(pl)
	_av_build_runway(6)
	_av_build_runway(10)
	ASSERT_EQUAL(command_x.build_way(pl, coord3d(10, 7, 0), b, taxiway, true), null)
	ASSERT_EQUAL(command_x.build_station(pl, b, building_desc_x("AirStop")), null)
	debug.set_game_speed(20)

	local cnv = _av_start_convoy(pl, [AV_QUARTER, AV_QUARTER, AV_QUARTER, AV_QUARTER], [b, a])
	cnv.change_schedule(pl, _av_schedule([b, a], false))
	local arrived = _av_wait(@() _av_arrivals(b) >= 1)
	local round = _av_wait(@() _av_arrivals(a) >= 2)

	_av_cleanup(pl)
	ASSERT_TRUE(arrived)
	ASSERT_TRUE(round)
}


// longer than one tile: uses the runways
function test_air_vertical_long_convoy_uses_runway()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = _av_stop_pos("b")
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	_av_build_base(pl)
	_av_build_runway(6)
	_av_build_runway(10)
	ASSERT_EQUAL(command_x.build_way(pl, coord3d(10, 7, 0), b, taxiway, true), null)
	ASSERT_EQUAL(command_x.build_station(pl, b, building_desc_x("AirStop")), null)
	debug.set_game_speed(20)

	local cnv = _av_start_convoy(pl, [AV_HALF, AV_HALF, AV_QUARTER], [b, a])
	// the first leg starts at the hangar, so look at the legs between the stops
	local arrived = _av_wait(@() _av_arrivals(b) >= 1)
	local on_runway = _av_wait(@() _av_on_runway(cnv, 6))

	_av_cleanup(pl)
	ASSERT_TRUE(arrived)
	ASSERT_TRUE(on_runway)
}


// while the stop is taken, further convoys wait in the air, one behind the other
function test_air_vertical_convoys_wait_in_the_air()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = _av_stop_pos("b")
	_av_build_base(pl)
	_av_build_isolated_stop(pl, b)
	debug.set_game_speed(20)

	local stay = [b, a]
	local names = [AV_HALF, AV_HALF]
	local first = _av_start_convoy(pl, names, stay)
	local entries = [schedule_entry_x(b, 100, 0), schedule_entry_x(a, 0, 0)]
	first.change_schedule(pl, _av_flagged(entries, true))
	local arrived = _av_wait(@() first.is_loading() && first.get_pos().x == b.x)

	local second = _av_start_convoy(pl, names, stay)
	local second_waits = _av_wait(@() second.is_waiting() && second.get_pos().x > a.x + 1)
	local third = _av_start_convoy(pl, names, stay)
	local third_waits = _av_wait(@() third.is_waiting() && third.get_pos().x > a.x)
	for (local i = 0; i < 200; i++) sleep()
	local p = second.get_pos()
	local q = third.get_pos()

	first.change_schedule(pl, _av_schedule(stay, true))
	local second_lands = _av_wait(@() second.get_pos().x == b.x && second.get_pos().y == b.y)
	local third_lands = _av_wait(@() third.get_pos().x == b.x && third.get_pos().y == b.y)

	_av_cleanup(pl)
	ASSERT_TRUE(arrived)
	ASSERT_TRUE(second_waits)
	ASSERT_TRUE(third_waits)
	ASSERT_TRUE(p.x != b.x)
	ASSERT_TRUE(p.x != q.x || p.y != q.y)
	ASSERT_TRUE(second_lands)
	ASSERT_TRUE(third_lands)
}


// no aircraft of a convoy waiting in the air occupies the tiles below it
function test_air_vertical_taxi_below_waiting_convoy()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = _av_stop_pos("b")
	local c = coord3d(b.x - 2, b.y, b.z)
	_av_build_base(pl)
	_av_build_isolated_stop(pl, b)
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	local corners = [coord3d(a.x - 1, a.y, a.z), coord3d(a.x - 1, a.y + 2, a.z), coord3d(c.x, a.y + 2, a.z), c]
	for (local i = 1; i < corners.len(); i++) {
		ASSERT_EQUAL(command_x.build_way(pl, corners[i - 1], corners[i], taxiway, true), null)
	}
	ASSERT_EQUAL(command_x.build_station(pl, c, building_desc_x("AirStop")), null)
	debug.set_game_speed(20)

	local stay = [b, a]
	local names = [AV_QUARTER, AV_QUARTER, AV_QUARTER, AV_QUARTER]
	local first = _av_start_convoy(pl, names, stay)
	local entries = [schedule_entry_x(b, 100, 0), schedule_entry_x(a, 0, 0)]
	first.change_schedule(pl, _av_flagged(entries, true))
	local arrived = _av_wait(@() first.is_loading() && first.get_pos().x == b.x)
	local second = _av_start_convoy(pl, names, stay)
	local waits = _av_wait(@() second.is_waiting() && second.get_pos().x == c.x && second.get_pos().y == c.y)

	local third = _av_start(pl, [c, a], false)
	local taxied = _av_wait(@() _av_arrivals(c) >= 1)

	_av_cleanup(pl)
	ASSERT_TRUE(arrived)
	ASSERT_TRUE(waits)
	ASSERT_TRUE(taxied)
}


// hangar - taxiway - dead end stop A, and an isolated stop B behind the hangar: at A the
// route turns back the way the aircraft came. dir is the direction from the hangar to A.
function _av_build_dead_end(pl, dir, stop_b)
{
	local hangar = coord3d(8, 8, 0)
	local stop_a = coord3d(8 + 3 * dir, 8, 0)
	local taxiway = way_desc_x.get_available_ways(wt_air, st_flat)[0]
	ASSERT_EQUAL(command_x.build_way(pl, hangar, stop_a, taxiway, true), null)
	ASSERT_EQUAL(command_x.build_station(pl, stop_a, building_desc_x("AirStop")), null)
	ASSERT_EQUAL(command_x.build_depot(pl, hangar, get_depot_by_wt(wt_air)), null)
	_av_build_isolated_stop(pl, stop_b)
	return stop_a
}


function _av_start_at(pl, hangar, positions)
{
	local depot = depot_x(hangar.x, hangar.y, hangar.z)
	depot.append_vehicle(pl, convoy_x(0), vehicle_desc_x("Hadley-Page-V1500"))
	local list = depot.get_convoy_list()
	local cnv = list[list.len() - 1]
	cnv.change_schedule(pl, _av_schedule(positions, true))
	depot.start_convoy(pl, cnv)
	return cnv
}


// the aircraft must take off at A and not roll over the stop tile
function test_air_vertical_take_off_back_from_dead_end()
{
	local pl = player_x(0)
	local arrived = []
	foreach (dir in [-1, 1]) {
		local stop_b = dir < 0 ? coord3d(12, 8, 0) : coord3d(3, 8, 0)
		local stop_a = _av_build_dead_end(pl, dir, stop_b)
		debug.set_game_speed(20)
		_av_start_at(pl, coord3d(8, 8, 0), [stop_b, stop_a])
		// a direct flight takes less than 200 steps of the script, rolling over A far more
		local ok = false
		for (local i = 0; i < 400 && !ok; i++) {
			ok = _av_arrivals(stop_b) >= 1
			sleep()
		}
		arrived.append(ok)
		_av_cleanup(pl)
	}
	ASSERT_TRUE(arrived[0])
	ASSERT_TRUE(arrived[1])
}


// the same when landing: at A the route to the hangar turns back. The aircraft must sink
// on A, which takes much longer than rolling over the tile.
function test_air_vertical_land_and_taxi_back_from_dead_end()
{
	local pl = player_x(0)
	local samples = []
	foreach (dir in [-1, 1]) {
		local stop_b = dir < 0 ? coord3d(12, 8, 0) : coord3d(3, 8, 0)
		local hangar = coord3d(8, 8, 0)
		local stop_a = _av_build_dead_end(pl, dir, stop_b)
		debug.set_game_speed(20)
		// from B to the hangar over the stop tile A
		local cnv = _av_start_at(pl, hangar, [stop_a, stop_b, hangar])
		local on_a = 0
		local from_b = false
		for (local i = 0; i < 1500 && !(from_b && cnv.is_in_depot()); i++) {
			from_b = from_b || _av_arrivals(stop_b) >= 1
			local p = cnv.get_pos()
			if (from_b && p.x == stop_a.x && p.y == stop_a.y) on_a++
			sleep()
		}
		samples.append(on_a)
		_av_cleanup(pl)
	}
	ASSERT_TRUE(samples[0] > 3)
	ASSERT_TRUE(samples[1] > 3)
}


// the same with several aircraft: while the first one stands on A, all of them get there
function test_air_vertical_convoy_take_off_back_from_dead_end()
{
	local pl = player_x(0)
	local a = _av_stop_pos("a")
	local b = coord3d(1, 7, 0)
	local arrived = []
	foreach (names in [[AV_HALF, AV_HALF], [AV_QUARTER, AV_QUARTER, AV_QUARTER, AV_QUARTER]]) {
		_av_build_base(pl)
		_av_build_isolated_stop(pl, b)
		debug.set_game_speed(20)
		local cnv = _av_start_convoy(pl, names, [b, a])
		cnv.change_schedule(pl, _av_flagged([schedule_entry_x(b, 100, 0), schedule_entry_x(a, 0, 0)], true))
		local on_a = 0
		local ok = _av_wait(function() {
			local p = cnv.get_pos()
			if (p.x == a.x && p.y == a.y) on_a = max(on_a, _av_aircraft_on(a))
			return cnv.is_loading() && p.x == b.x && p.y == b.y
		})
		arrived.append([ok, on_a == names.len()])
		_av_cleanup(pl)
	}
	foreach (r in arrived) {
		ASSERT_TRUE(r[0])
		ASSERT_TRUE(r[1])
	}
}
