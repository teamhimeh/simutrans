//
// This file is part of the Simutrans project under the Artistic License.
// (see LICENSE.txt)
//


//
// Tests for GUI accessibility snapshots.
//

function test_gui_accessibility_windows_and_components()
{
	gui.close_all_windows()
	gui.open_info_win()

	local windows = gui.get_windows()
	ASSERT_TRUE(windows.len() > 0)

	local target_window = null
	foreach (w in windows) {
		ASSERT_TRUE("id" in w)
		ASSERT_TRUE("bounds" in w)
		ASSERT_TRUE("client_bounds" in w)
		ASSERT_TRUE("title" in w)
		ASSERT_TRUE("x" in w.bounds)
		ASSERT_TRUE("y" in w.bounds)
		ASSERT_TRUE("w" in w.bounds)
		ASSERT_TRUE("h" in w.bounds)

		ASSERT_EQUAL(typeof(w.id), "integer")
		ASSERT_EQUAL(typeof(w.z_order), "integer")
		ASSERT_EQUAL(typeof(w.top), "bool")
		ASSERT_EQUAL(typeof(w.title), "string")
		ASSERT_EQUAL(typeof(w.has_title), "bool")
		ASSERT_EQUAL(typeof(w.bounds.x), "integer")
		ASSERT_EQUAL(typeof(w.bounds.y), "integer")
		ASSERT_EQUAL(typeof(w.bounds.w), "integer")
		ASSERT_EQUAL(typeof(w.bounds.h), "integer")
		ASSERT_EQUAL(typeof(w.client_bounds.x), "integer")
		ASSERT_EQUAL(typeof(w.client_bounds.y), "integer")
		ASSERT_EQUAL(typeof(w.client_bounds.w), "integer")
		ASSERT_EQUAL(typeof(w.client_bounds.h), "integer")

		if (w.top) {
			target_window = w
		}
	}
	ASSERT_TRUE(target_window != null)

	local components = gui.get_window_components(target_window.id)
	ASSERT_TRUE(components != null)
	ASSERT_TRUE(components.len() > 0)

	foreach (c in components) {
		ASSERT_TRUE("id" in c)
		ASSERT_TRUE("role" in c)
		ASSERT_TRUE("screen_bounds" in c)
		ASSERT_TRUE("children" in c)
		ASSERT_TRUE("x" in c.screen_bounds)
		ASSERT_TRUE("y" in c.screen_bounds)
		ASSERT_TRUE("w" in c.screen_bounds)
		ASSERT_TRUE("h" in c.screen_bounds)

		ASSERT_EQUAL(typeof(c.id), "integer")
		ASSERT_EQUAL(typeof(c.role), "string")
		ASSERT_EQUAL(typeof(c.visible), "bool")
		ASSERT_EQUAL(typeof(c.focusable), "bool")
		ASSERT_EQUAL(typeof(c.focused), "bool")
		ASSERT_EQUAL(typeof(c.screen_bounds.x), "integer")
		ASSERT_EQUAL(typeof(c.screen_bounds.y), "integer")
		ASSERT_EQUAL(typeof(c.screen_bounds.w), "integer")
		ASSERT_EQUAL(typeof(c.screen_bounds.h), "integer")
		ASSERT_EQUAL(typeof(c.children), "array")
		ASSERT_TRUE(c.screen_bounds.x >= target_window.client_bounds.x)
		ASSERT_TRUE(c.screen_bounds.y >= target_window.client_bounds.y)
	}

	ASSERT_EQUAL(gui.get_window_components(-1), null)

	gui.close_all_windows()
}


function test_gui_get_screen_coord()
{
	gui.close_all_windows()
	gui.set_zoom(0)

	local size = world.get_size()
	local pos = square_x(size.x / 2 + 1, size.y / 2 - 1).get_ground_tile()
	ASSERT_TRUE(gui.jump(pos))

	local p = gui.get_screen_coord(pos)
	ASSERT_TRUE(p != null)
	ASSERT_EQUAL(typeof(p.x), "integer")
	ASSERT_EQUAL(typeof(p.y), "integer")

	// a tile under a window must not be reported there
	gui.open_info_win()
	local bounds = null
	foreach (w in gui.get_windows()) {
		if (w.top) {
			bounds = w.bounds
		}
	}
	ASSERT_TRUE(bounds != null)

	for (local x = 0; x < size.x; x++) {
		for (local y = 0; y < size.y; y++) {
			local c = gui.get_screen_coord(square_x(x, y).get_ground_tile())
			if (c != null) {
				ASSERT_FALSE(c.x >= bounds.x && c.x < bounds.x + bounds.w && c.y >= bounds.y && c.y < bounds.y + bounds.h)
			}
		}
	}
	gui.close_all_windows()

	// no ground at this height, and outside of the map
	ASSERT_EQUAL(gui.get_screen_coord(coord3d(pos.x, pos.y, pos.z + 5)), null)
	ASSERT_EQUAL(gui.get_screen_coord(coord3d(size.x + 10, size.y + 10, pos.z)), null)

	// a tile far away from the centre is not on the screen
	local corner = square_x(0, 0).get_ground_tile()
	ASSERT_TRUE(gui.jump(square_x(size.x - 1, size.y - 1).get_ground_tile()))
	ASSERT_EQUAL(gui.get_screen_coord(corner), null)

	gui.set_zoom(3)
}
