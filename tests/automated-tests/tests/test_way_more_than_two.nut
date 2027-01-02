//
// This file is part of the Simutrans project under the Artistic License.
// (see LICENSE.txt)
//


//
// Tiles with more than two ways: tram tracks as third and fourth way.
//
// - two road legs of a closed diagonal, each with a tram track on it (four ways)
// - a one-tile build on a bend replaces the way (no additional way)
//
// Every construction step also checks that the cost preview (the estimate shown
// while dragging the tool) matches the costs really booked by the construction.
//


// player cash in 1/100 credits
function _mw_cash(pl)
{
	return (pl.get_current_cash() * 100 + 0.5).tointeger()
}


// builds a way and checks the real costs against the cost preview
function _mw_build_way(pl, from, to, desc, straight)
{
	local est = command_x.estimate_costs(pl, from, to, tool_build_way, desc.get_name() + ",1,0,0,0,1", straight)
	ASSERT_EQUAL(est.error, null)
	ASSERT_TRUE(est.buildable)
	ASSERT_TRUE(est.total > 0)

	local before = _mw_cash(pl)
	ASSERT_EQUAL(command_x.build_way(pl, from, to, desc, straight), null)
	ASSERT_EQUAL(before - _mw_cash(pl), est.total)
}


// builds a wayobj and checks the real costs against the cost preview
function _mw_build_wayobj(pl, from, to, desc)
{
	local est = command_x.estimate_costs(pl, from, to, tool_build_wayobj, desc.get_name(), false)
	ASSERT_EQUAL(est.error, null)
	ASSERT_TRUE(est.buildable)
	ASSERT_TRUE(est.total > 0)

	local before = _mw_cash(pl)
	ASSERT_EQUAL(command_x.build_wayobj(pl, from, to, desc), null)
	ASSERT_EQUAL(before - _mw_cash(pl), est.total)
}


// all ways on a tile (also the third and fourth way)
function _mw_ways(pos)
{
	local ways = []
	foreach (obj in tile_x(pos.x, pos.y, pos.z).get_objects()) {
		if (obj.get_type() == mo_way) {
			ways.append(obj)
		}
	}
	return ways
}


function _mw_is_tram(way)
{
	return way.get_waytype() == wt_rail  &&  way.get_desc().get_system_type() == st_tram
}


// the way on the tile with exactly these directions (null if there is none)
function _mw_find_way(pos, wt, tram, dirs)
{
	foreach (w in _mw_ways(pos)) {
		if (w.get_waytype() == wt  &&  _mw_is_tram(w) == tram  &&  w.get_dirs() == dirs) {
			return w
		}
	}
	return null
}


function _mw_destroy(pl, cnv)
{
	if (cnv != null  &&  cnv.is_valid()) {
		cnv.destroy(pl)
		for (local i = 0; i < 200  &&  cnv.is_valid(); i++) {
			sleep()
		}
	}
}


// ---------------------------------------------------------------------------
// two road legs of a closed diagonal with a tram track on each leg
//
//   center (7,7): road and tram leg S-E   (7,12)..(7,7)..(12,7)
//                 road and tram leg N-W   (2,7)..(7,7)..(7,2)
//   the roads end one tile before the tram tracks (room for tram depots)
// ---------------------------------------------------------------------------

function _mw_build_four_ways(pl)
{
	local road = way_desc_x("asphalt_road")
	local tram = way_desc_x("Rillenschienen")
	ASSERT_TRUE(road != null  &&  tram != null)

	// road legs: two straight pieces each, so the bend lands exactly on the center tile
	_mw_build_way(pl, coord3d(7, 11, 0), coord3d(7, 7, 0), road, true)
	_mw_build_way(pl, coord3d(7, 7, 0), coord3d(11, 7, 0), road, true)
	_mw_build_way(pl, coord3d(3, 7, 0), coord3d(7, 7, 0), road, true)
	_mw_build_way(pl, coord3d(7, 7, 0), coord3d(7, 3, 0), road, true)
	ASSERT_EQUAL(_mw_ways(coord3d(7, 7, 0)).len(), 2)

	// tram tracks on both road legs
	_mw_build_way(pl, coord3d(7, 12, 0), coord3d(7, 7, 0), tram, true)
	_mw_build_way(pl, coord3d(7, 7, 0), coord3d(12, 7, 0), tram, true)
	ASSERT_EQUAL(_mw_ways(coord3d(7, 7, 0)).len(), 3)
	_mw_build_way(pl, coord3d(2, 7, 0), coord3d(7, 7, 0), tram, true)
	_mw_build_way(pl, coord3d(7, 7, 0), coord3d(7, 2, 0), tram, true)
}


function _mw_remove_four_ways(pl)
{
	local remover = command_x(tool_remove_way)
	ASSERT_EQUAL(remover.work(pl, coord3d(7, 12, 0), coord3d(12, 7, 0), "" + wt_rail), null)
	ASSERT_EQUAL(remover.work(pl, coord3d(2, 7, 0), coord3d(7, 2, 0), "" + wt_rail), null)
	ASSERT_EQUAL(remover.work(pl, coord3d(7, 11, 0), coord3d(11, 7, 0), "" + wt_road), null)
	ASSERT_EQUAL(remover.work(pl, coord3d(3, 7, 0), coord3d(7, 3, 0), "" + wt_road), null)
	ASSERT_EQUAL(_mw_ways(coord3d(7, 7, 0)).len(), 0)
}


function test_way_more_than_two_closed_diagonal_trams_build()
{
	local pl = player_x(0)
	local catenary = wayobj_desc_x("SlowOverheadpower")
	ASSERT_TRUE(catenary != null)
	local c = coord3d(7, 7, 0)

	_mw_build_four_ways(pl)

	// four ways: two road legs and a tram track on each of them, no crossing
	ASSERT_EQUAL(_mw_ways(c).len(), 4)
	ASSERT_TRUE(_mw_find_way(c, wt_road, false, dir.south | dir.east) != null)
	ASSERT_TRUE(_mw_find_way(c, wt_road, false, dir.north | dir.west) != null)
	ASSERT_TRUE(_mw_find_way(c, wt_rail, true,  dir.south | dir.east) != null)
	ASSERT_TRUE(_mw_find_way(c, wt_rail, true,  dir.north | dir.west) != null)
	foreach (w in _mw_ways(c)) {
		ASSERT_FALSE(w.is_crossing())
	}
	// the tram tracks continue on the neighbours, each one on its own leg only
	ASSERT_EQUAL(tile_x(7, 8, 0).get_way_dirs(wt_rail), dir.north | dir.south)
	ASSERT_EQUAL(tile_x(8, 7, 0).get_way_dirs(wt_rail), dir.east | dir.west)
	ASSERT_EQUAL(tile_x(6, 7, 0).get_way_dirs(wt_rail), dir.east | dir.west)
	ASSERT_EQUAL(tile_x(7, 6, 0).get_way_dirs(wt_rail), dir.north | dir.south)

	// electrify both tram legs: the catenary follows each leg through the center
	_mw_build_wayobj(pl, coord3d(7, 12, 0), coord3d(12, 7, 0), catenary)
	ASSERT_TRUE(_mw_find_way(c, wt_rail, true, dir.south | dir.east).is_electrified())
	_mw_build_wayobj(pl, coord3d(2, 7, 0), coord3d(7, 2, 0), catenary)
	ASSERT_TRUE(_mw_find_way(c, wt_rail, true, dir.south | dir.east).is_electrified())
	ASSERT_TRUE(_mw_find_way(c, wt_rail, true, dir.north | dir.west).is_electrified())
	foreach (pos in [coord3d(7, 12, 0), coord3d(7, 8, 0), coord3d(12, 7, 0), coord3d(2, 7, 0), coord3d(6, 7, 0), coord3d(7, 2, 0)]) {
		ASSERT_TRUE(tile_x(pos.x, pos.y, pos.z).get_way(wt_rail).is_electrified())
	}
	// the roads are not affected
	ASSERT_EQUAL(_mw_ways(c).len(), 4)

	_mw_remove_four_ways(pl)
	RESET_ALL_PLAYER_FUNDS()
}


// two electric trams on the two tram legs of the closed diagonal: the legs are separate ways,
// so the trams do not block each other at the center tile
function test_way_more_than_two_closed_diagonal_trams_passing()
{
	local pl = player_x(0)
	local catenary = wayobj_desc_x("SlowOverheadpower")
	local depot_desc = get_depot_by_wt(wt_tram)
	ASSERT_TRUE(depot_desc != null)
	local c = coord3d(7, 7, 0)

	_mw_build_four_ways(pl)
	_mw_build_wayobj(pl, coord3d(7, 12, 0), coord3d(12, 7, 0), catenary)
	_mw_build_wayobj(pl, coord3d(2, 7, 0), coord3d(7, 2, 0), catenary)
	ASSERT_EQUAL(command_x.build_depot(pl, coord3d(7, 12, 0), depot_desc), null)
	ASSERT_EQUAL(command_x.build_depot(pl, coord3d(2, 7, 0), depot_desc), null)

	// tram a: S-E leg, from the depot in the south to the east end
	local depot_a = depot_x(7, 12, 0)
	depot_a.append_vehicle(pl, convoy_x(0), vehicle_desc_x("Lowa"))
	local cnv_a = depot_a.get_convoy_list()[0]
	cnv_a.change_schedule(pl, schedule_x(wt_tram, [ schedule_entry_x(coord3d(12, 7, 0), 0, 0), schedule_entry_x(coord3d(7, 11, 0), 0, 0) ]))
	// tram b: N-W leg, from the depot in the west to the north end
	local depot_b = depot_x(2, 7, 0)
	depot_b.append_vehicle(pl, convoy_x(0), vehicle_desc_x("Lowa"))
	local cnv_b = depot_b.get_convoy_list()[0]
	cnv_b.change_schedule(pl, schedule_x(wt_tram, [ schedule_entry_x(coord3d(7, 2, 0), 0, 0), schedule_entry_x(coord3d(3, 7, 0), 0, 0) ]))

	// both trams start at the same time with the same distance to the center
	depot_a.start_all_convoys(pl)
	depot_b.start_all_convoys(pl)

	// A convoy can move more than one tile in one step, so the two trams are not
	// always seen on the center tile in the same step. Instead check that while one
	// of them is on the center tile, the other one is still moving.
	local at_center_a = -1, at_center_b = -1, arrived_a = -1, arrived_b = -1
	local stopped_while_a_at_center = false, stopped_while_b_at_center = false
	for (local i = 0; i < 4000  &&  (arrived_a < 0  ||  arrived_b < 0); i++) {
		sleep()
		local pa = cnv_a.get_pos(), pb = cnv_b.get_pos()
		local a_at_center = pa.x == c.x  &&  pa.y == c.y
		local b_at_center = pb.x == c.x  &&  pb.y == c.y
		if (a_at_center  &&  at_center_a < 0) at_center_a = i
		if (b_at_center  &&  at_center_b < 0) at_center_b = i
		if (a_at_center  &&  arrived_b < 0  &&  cnv_b.get_speed() == 0) stopped_while_a_at_center = true
		if (b_at_center  &&  arrived_a < 0  &&  cnv_a.get_speed() == 0) stopped_while_b_at_center = true
		if (pa.x == 12  &&  pa.y == 7  &&  arrived_a < 0) arrived_a = i
		if (pb.x == 7  &&  pb.y == 2  &&  arrived_b < 0) arrived_b = i
	}
	// both trams ran over their leg of the center tile to the end of their line
	ASSERT_TRUE(at_center_a >= 0)
	ASSERT_TRUE(at_center_b >= 0)
	ASSERT_TRUE(arrived_a >= 0)
	ASSERT_TRUE(arrived_b >= 0)
	// ... without waiting for each other: neither stopped while the other one was on
	// the center tile
	ASSERT_FALSE(stopped_while_a_at_center)
	ASSERT_FALSE(stopped_while_b_at_center)
	// both lines are equally long, so both trams arrive at nearly the same time
	// (waiting for the other tram to leave the center tile would take longer)
	local diff = arrived_a - arrived_b
	ASSERT_TRUE(diff >= -10  &&  diff <= 10)

	_mw_destroy(pl, cnv_a)
	_mw_destroy(pl, cnv_b)
	// the remover takes the catenary on the depot tile first, then the depot
	foreach (pos in [coord3d(7, 12, 0), coord3d(2, 7, 0)]) {
		for (local i = 0; i < 3  &&  tile_x(pos.x, pos.y, pos.z).get_depot() != null; i++) {
			ASSERT_EQUAL(command_x(tool_remover).work(pl, pos), null)
		}
		ASSERT_TRUE(tile_x(pos.x, pos.y, pos.z).get_depot() == null)
	}
	_mw_remove_four_ways(pl)
	RESET_ALL_PLAYER_FUNDS()
}

// ---------------------------------------------------------------------------
// a one-tile build on a bend replaces the way, it does not add a second leg
// (a one-tile build has no direction, so it must not count as a disjoint leg)
// ---------------------------------------------------------------------------

function test_way_more_than_two_one_tile_rebuild_on_bend()
{
	local pl = player_x(0)
	local road = way_desc_x("asphalt_road")
	local road_new = way_desc_x("gavel_road")
	local tram = way_desc_x("Rillenschienen")
	local rail = way_desc_x("sand_track")
	local rail_new = way_desc_x("concrete_sleeper_track")
	ASSERT_TRUE(road != null  &&  road_new != null  &&  tram != null  &&  rail != null  &&  rail_new != null)
	local c = coord3d(7, 7, 0)
	local south = coord3d(7, 10, 0)
	local east = coord3d(10, 7, 0)

	// road bend: a tram track on it and the road itself
	_mw_build_way(pl, south, c, road, true)
	_mw_build_way(pl, c, east, road, true)
	_mw_build_way(pl, south, c, tram, true)
	_mw_build_way(pl, c, east, tram, true)
	ASSERT_EQUAL(_mw_ways(c).len(), 2)
	// same tram track again: nothing changes, nothing to pay
	local before = _mw_cash(pl)
	ASSERT_EQUAL(command_x.build_way(pl, c, c, tram, true), null)
	ASSERT_EQUAL(_mw_cash(pl), before)
	ASSERT_EQUAL(_mw_ways(c).len(), 2)
	ASSERT_TRUE(_mw_find_way(c, wt_rail, true, dir.south | dir.east) != null)
	_mw_build_way(pl, c, c, road_new, true)
	ASSERT_EQUAL(_mw_ways(c).len(), 2)
	ASSERT_EQUAL(_mw_find_way(c, wt_road, false, dir.south | dir.east).get_desc().get_name(), road_new.get_name())

	local remover = command_x(tool_remove_way)
	ASSERT_EQUAL(remover.work(pl, south, east, "" + wt_rail), null)
	ASSERT_EQUAL(remover.work(pl, south, east, "" + wt_road), null)
	ASSERT_EQUAL(_mw_ways(c).len(), 0)

	// track bend without a road
	_mw_build_way(pl, south, c, rail, true)
	_mw_build_way(pl, c, east, rail, true)
	_mw_build_way(pl, c, c, rail_new, true)
	ASSERT_EQUAL(_mw_ways(c).len(), 1)
	ASSERT_EQUAL(_mw_find_way(c, wt_rail, false, dir.south | dir.east).get_desc().get_name(), rail_new.get_name())

	ASSERT_EQUAL(remover.work(pl, south, east, "" + wt_rail), null)
	ASSERT_EQUAL(_mw_ways(c).len(), 0)
	RESET_ALL_PLAYER_FUNDS()
}
