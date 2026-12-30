//
// This file is part of the Simutrans project under the Artistic License.
// (see LICENSE.txt)
//

//
// Tests for adding, removing and deleting cities
//


function test_city_add_invalid()
{
	ASSERT_EQUAL(command_x(tool_add_city).work(player_x(1), coord3d(-1, -1, 0)), "")
}


function test_city_add_cannot_afford()
{
	ASSERT_EQUAL(command_x(tool_add_city).work(player_x(0), coord3d(7, 8, 0)), "Insufficient funds!")

	// clean up
	RESET_ALL_PLAYER_FUNDS()
}


function test_city_add_by_public_player()
{
	{
		ASSERT_EQUAL(command_x(tool_add_city).work(player_x(1), coord3d(7, 8, 0)), null)

		ASSERT_TRUE(tile_x(7, 8, 0).find_object(mo_building) != null)
		ASSERT_TRUE(tile_x(7, 9, 0).get_way(wt_road) != null)
	}

	// clean up
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(7, 8, 0)), null)
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(7, 9, 0)), null)
	RESET_ALL_PLAYER_FUNDS()
}


function test_city_add_on_existing_townhall()
{
	ASSERT_EQUAL(command_x(tool_add_city).work(player_x(1), coord3d(7, 8, 0)), null)

	{
		ASSERT_EQUAL(command_x(tool_add_city).work(player_x(1), coord3d(7, 8, 0)), "No suitable ground!")
	}

	// clean up
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(7, 8, 0)), null)
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(7, 9, 0)), null)
	RESET_ALL_PLAYER_FUNDS()
}


function test_city_add_near_map_border()
{
	{
		ASSERT_EQUAL(command_x(tool_add_city).work(player_x(1), coord3d(0, 15, 0)), null)

		ASSERT_TRUE(tile_x(0, 14, 0).find_object(mo_building) != null)
		ASSERT_TRUE(tile_x(0, 15, 0).get_way(wt_road) != null)
	}

	// clean up
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(0, 14, 0)), null)
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(0, 15, 0)), null)
	RESET_ALL_PLAYER_FUNDS()
}

function test_city_change_size_invalid_params()
{
	local pl = player_x(0)

	// not a city
	{
		ASSERT_EQUAL(command_x(tool_change_city_size).work(pl, coord3d(1, 1, 0), "100"), "")
	}

	ASSERT_EQUAL(command_x(tool_add_city).work(player_x(1), coord3d(1, 1, 0)), null)

	// invalid pos
	{
		ASSERT_EQUAL(command_x(tool_change_city_size).work(pl, coord3d(-1,-1,-1), "100"), "")
	}

	// Null default_param
	{
		local error_caught = false
		try {
			ASSERT_EQUAL(command_x(tool_change_city_size).work(pl, coord3d(1, 1, 0), null), "")
		}
		catch (e) {
			error_caught = true
			ASSERT_EQUAL(e, "Error during initializing tool")
		}
		ASSERT_TRUE(error_caught)
	}

	// Empty default_param
	{
		local error_caught = false
		try {
			ASSERT_EQUAL(command_x(tool_change_city_size).work(pl, coord3d(1, 1, 0), ""), "")
		}
		catch (e) {
			error_caught = true
			ASSERT_EQUAL(e, "Error during initializing tool")
		}
		ASSERT_TRUE(error_caught)
	}

	// Wrong default_param
	{
		local error_caught = false
		try {
			ASSERT_EQUAL(command_x(tool_change_city_size).work(pl, coord3d(1, 1, 0), "bla"), "")
		}
		catch (e) {
			error_caught = true
			ASSERT_EQUAL(e, "Error during initializing tool")
		}
		ASSERT_TRUE(error_caught)
	}

	// clean up
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(1, 1, 0)), null)
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(1, 2, 0)), null)
	RESET_ALL_PLAYER_FUNDS()
}


function test_city_change_size_to_minimum()
{
	ASSERT_EQUAL(command_x(tool_add_city).work(player_x(1), coord3d(1, 1, 0)), null)
	ASSERT_EQUAL(city_x(1, 1).get_citizens()[0], 126)

	{
		ASSERT_EQUAL(command_x(tool_change_city_size).work(player_x(0),  coord3d(1, 1, 0), "-100"), null)
		ASSERT_EQUAL(city_x(1, 1).get_citizens()[0], 126)
	}

	// clean up
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(1, 1, 0)), null)
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(1, 2, 0)), null)
	RESET_ALL_PLAYER_FUNDS()
}


// The townhall is in the corner (0, 0): the tiles on its far side are outside of the map.
// When its road is gone and the city grows, the townhall is rebuilt and the search for the old road
// must not look at tiles outside of the map.
function test_city_townhall_rebuild_without_road_at_map_border()
{
	ASSERT_EQUAL(command_x(tool_add_city).work(player_x(1), coord3d(0, 0, 0)), null)
	ASSERT_TRUE(tile_x(0, 0, 0).find_object(mo_building) != null)
	ASSERT_TRUE(tile_x(0, 1, 0).get_way(wt_road) != null)

	// the road next to the townhall disappears
	ASSERT_EQUAL(command_x(tool_remover).work(player_x(1), coord3d(0, 1, 0)), null)

	// a big city needs a bigger townhall
	ASSERT_EQUAL(command_x(tool_change_city_size).work(player_x(0), coord3d(0, 0, 0), "1500"), null)
	sleep()
	ASSERT_TRUE(tile_x(0, 0, 0).find_object(mo_building) != null)

	// clean up: remove everything the city has built
	for (local pass = 0; pass < 3; ++pass) {
		for (local x = 0; x < 16; ++x) {
			for (local y = 0; y < 16; ++y) {
				command_x(tool_remover).work(player_x(1), coord3d(x, y, 0))
			}
		}
	}
	for (local x = 0; x < 16; ++x) {
		for (local y = 0; y < 16; ++y) {
			ASSERT_TRUE(tile_x(x, y, 0).is_empty())
		}
	}
	RESET_ALL_PLAYER_FUNDS()
}


// Removes everything on the tiles of a rectangle (the remover returns an error on empty tiles).
function _city_clear_area(pl, x1, y1, x2, y2)
{
	for (local y = y1; y <= y2; y++) {
		for (local x = x1; x <= x2; x++) {
			command_x(tool_remover).work(pl, coord3d(x, y, 0))
		}
	}
}


// Removes everything the city has built (also the cityhall, which removes the city).
function _city_clean_up_all()
{
	for (local pass = 0; pass < 3; ++pass) {
		for (local x = 0; x < 16; ++x) {
			for (local y = 0; y < 16; ++y) {
				command_x(tool_remover).work(player_x(1), coord3d(x, y, 0))
			}
		}
	}
	for (local x = 0; x < 16; ++x) {
		for (local y = 0; y < 16; ++y) {
			ASSERT_TRUE(tile_x(x, y, 0).is_empty())
		}
	}
	RESET_ALL_PLAYER_FUNDS()
}


// The cityhall is moved to another place. The same building is rebuilt there.
function test_city_move_cityhall()
{
	local pl = player_x(1)
	ASSERT_EQUAL(command_x(tool_add_city).work(pl, coord3d(3, 3, 0)), null)
	local city = city_x(3, 3)
	local old_pos = city.get_pos()
	local name = tile_x(old_pos.x, old_pos.y, 0).find_object(mo_building).get_desc().name

	_city_clear_area(pl, 9, 9, 14, 14)
	ASSERT_EQUAL(city.move_cityhall(coord(10, 10)), null)

	// the cityhall is at the new place and the city follows it
	ASSERT_TRUE(tile_x(10, 10, 0).find_object(mo_building) != null)
	ASSERT_EQUAL(tile_x(10, 10, 0).find_object(mo_building).get_desc().name, name)
	ASSERT_EQUAL(city.get_pos().x, 10)
	ASSERT_EQUAL(city.get_pos().y, 10)
	ASSERT_TRUE(tile_x(old_pos.x, old_pos.y, 0).find_object(mo_building) == null)

	// the new place can be used again: the city is found at its new position
	ASSERT_EQUAL(city.move_cityhall(coord(10, 10)), null)
	ASSERT_EQUAL(city.get_pos().x, 10)

	// clean up
	_city_clean_up_all()
}


// A wrong city position (default_param of the tool) gives "City not found."
function test_city_move_cityhall_city_not_found()
{
	local pl = player_x(1)
	ASSERT_EQUAL(command_x(tool_add_city).work(pl, coord3d(3, 3, 0)), null)
	_city_clear_area(pl, 9, 9, 14, 14)

	ASSERT_EQUAL(command_x(tool_move_cityhall).work(pl, coord3d(10, 10, 0), "12,12"), "City not found.")
	ASSERT_TRUE(tile_x(10, 10, 0).find_object(mo_building) == null)

	// clean up
	_city_clean_up_all()
}


// Only the public player may move a cityhall.
function test_city_move_cityhall_by_other_player()
{
	local pl = player_x(1)
	ASSERT_EQUAL(command_x(tool_add_city).work(pl, coord3d(3, 3, 0)), null)
	local pos = city_x(3, 3).get_pos()

	local error_caught = false
	try {
		command_x(tool_move_cityhall).work(player_x(0), coord3d(10, 10, 0), pos.x + "," + pos.y)
	}
	catch (e) {
		error_caught = true
		ASSERT_EQUAL(e, "Error during initializing tool")
	}
	ASSERT_TRUE(error_caught)
	ASSERT_EQUAL(city_x(3, 3).get_pos().x, pos.x)

	// clean up
	_city_clean_up_all()
}


// The cannot-build reasons are returned as the error message.
function test_city_move_cityhall_invalid_place()
{
	local pl = player_x(1)
	ASSERT_EQUAL(command_x(tool_add_city).work(pl, coord3d(3, 3, 0)), null)
	local city = city_x(3, 3)
	local old_pos = city.get_pos()

	// outside of the map
	local error_caught = false
	try {
		city.move_cityhall(coord(16, 16))
	}
	catch (e) {
		error_caught = true
		ASSERT_EQUAL(e, "Invalid coordinate.")
	}
	ASSERT_TRUE(error_caught)

	// a station is in the way
	_city_clear_area(pl, 9, 9, 14, 14)
	local road_desc = way_desc_x.get_available_ways(wt_road, st_flat)[0]
	local station_desc = building_desc_x.get_available_stations(building_desc_x.station, wt_road, {} )[0]
	ASSERT_EQUAL(command_x(tool_build_way).work(player_x(0), coord3d(10, 10, 0), coord3d(10, 12, 0), road_desc.get_name()), null)
	ASSERT_EQUAL(command_x(tool_build_station).work(player_x(0), coord3d(10, 11, 0), station_desc.get_name()), null)
	ASSERT_EQUAL(city.move_cityhall(coord(10, 11)), "Tile is occupied by a station.")

	// nothing changed
	ASSERT_EQUAL(city.get_pos().x, old_pos.x)
	ASSERT_EQUAL(city.get_pos().y, old_pos.y)
	ASSERT_TRUE(tile_x(old_pos.x, old_pos.y, 0).find_object(mo_building) != null)

	// clean up
	command_x(tool_remover).work(player_x(0), coord3d(10, 11, 0))
	command_x(tool_remover).work(player_x(0), coord3d(10, 10, 0))
	command_x(tool_remover).work(player_x(0), coord3d(10, 12, 0))
	_city_clean_up_all()
}


// "prohibit remove" can be set and cleared by the script API.
function test_city_prohibit_remove_flag()
{
	ASSERT_EQUAL(command_x(tool_add_city).work(player_x(1), coord3d(3, 3, 0)), null)
	local city = city_x(3, 3)

	ASSERT_FALSE(city.get_prohibit_remove())
	city.set_prohibit_remove(true)
	ASSERT_TRUE(city.get_prohibit_remove())
	city.set_prohibit_remove(false)
	ASSERT_FALSE(city.get_prohibit_remove())

	// clean up
	_city_clean_up_all()
}


// The remove tool does not remove a protected cityhall (and so not the city).
function test_city_prohibit_remove_remover()
{
	local pl = player_x(1)
	ASSERT_EQUAL(command_x(tool_add_city).work(pl, coord3d(3, 3, 0)), null)
	local city = city_x(3, 3)
	local pos = city.get_pos()

	city.set_prohibit_remove(true)
	ASSERT_EQUAL(command_x(tool_remover).work(pl, coord3d(pos.x, pos.y, 0)), "This cityhall is protected: removing is prohibited.")
	ASSERT_TRUE(tile_x(pos.x, pos.y, 0).find_object(mo_building) != null)
	ASSERT_EQUAL(city_x(pos.x, pos.y).get_pos().x, pos.x)

	// without the flag the cityhall (and the city) is removed
	city.set_prohibit_remove(false)
	ASSERT_EQUAL(command_x(tool_remover).work(pl, coord3d(pos.x, pos.y, 0)), null)
	ASSERT_TRUE(tile_x(pos.x, pos.y, 0).find_object(mo_building) == null)

	// clean up
	_city_clean_up_all()
}


// A protected cityhall can still be moved by hand, and stays protected afterwards.
function test_city_prohibit_remove_allows_move()
{
	local pl = player_x(1)
	ASSERT_EQUAL(command_x(tool_add_city).work(pl, coord3d(3, 3, 0)), null)
	local city = city_x(3, 3)
	local old_pos = city.get_pos()
	city.set_prohibit_remove(true)

	_city_clear_area(pl, 9, 9, 14, 14)
	ASSERT_EQUAL(city.move_cityhall(coord(10, 10)), null)
	ASSERT_TRUE(tile_x(10, 10, 0).find_object(mo_building) != null)
	ASSERT_TRUE(tile_x(old_pos.x, old_pos.y, 0).find_object(mo_building) == null)
	ASSERT_EQUAL(city.get_pos().x, 10)
	ASSERT_TRUE(city.get_prohibit_remove())

	// the flag was saved with the city: still protected at the new place
	ASSERT_EQUAL(command_x(tool_remover).work(pl, coord3d(10, 10, 0)), "This cityhall is protected: removing is prohibited.")

	// clean up
	city.set_prohibit_remove(false)
	_city_clean_up_all()
}


// A protected cityhall is not replaced by a bigger one when the city grows.
function test_city_prohibit_remove_no_renewal()
{
	local pl = player_x(1)
	ASSERT_EQUAL(command_x(tool_add_city).work(pl, coord3d(8, 8, 0)), null)
	local city = city_x(8, 8)
	local pos = city.get_pos()
	local name = tile_x(pos.x, pos.y, 0).find_object(mo_building).get_desc().name

	city.set_prohibit_remove(true)
	ASSERT_EQUAL(command_x(tool_change_city_size).work(player_x(0), coord3d(8, 8, 0), "1500"), null)
	sleep()
	ASSERT_EQUAL(city.get_pos().x, pos.x)
	ASSERT_EQUAL(city.get_pos().y, pos.y)
	ASSERT_EQUAL(tile_x(pos.x, pos.y, 0).find_object(mo_building).get_desc().name, name)

	// clean up
	city.set_prohibit_remove(false)
	_city_clean_up_all()
}


// Control: the same growth replaces the cityhall if it is not protected.
function test_city_no_prohibit_remove_renewal()
{
	local pl = player_x(1)
	ASSERT_EQUAL(command_x(tool_add_city).work(pl, coord3d(8, 8, 0)), null)
	local city = city_x(8, 8)
	local pos = city.get_pos()
	local name = tile_x(pos.x, pos.y, 0).find_object(mo_building).get_desc().name

	ASSERT_EQUAL(command_x(tool_change_city_size).work(player_x(0), coord3d(8, 8, 0), "1500"), null)
	sleep()
	local pos_new = city.get_pos()
	ASSERT_TRUE(tile_x(pos_new.x, pos_new.y, 0).find_object(mo_building).get_desc().name != name)

	// clean up
	_city_clean_up_all()
}
