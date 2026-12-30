//
// This file is part of the Simutrans project under the Artistic License.
// (see LICENSE.txt)
//


map.file = "empty-16x16.sve"

scenario.short_description = "Automated tests"
scenario.author = "ceeac"
scenario.version = "0.1"


//
// Includes
//

include("test_helpers")
include("all_tests")


//
// test runner stuff
//

// Game speed the tests run at. A step is scheduled every 200 / speed ms of real time,
// which is nominally 200 ms of game time at any speed up to 20.
//
// This needs -fps 100, which run-automated-tests.sh passes to the game. A frame (the
// part that moves the vehicles) then takes 10 ms, the same as a step at speed 20.
// Without -fps the frame rate comes from the settings (25 by default, 40 ms a frame):
// several steps pass between two frames, vehicles stand still during them and then
// move a long way at once. Then do not trust tests that watch vehicles step by step.
//
// Writing a test that looks at a convoy after every sleep():
// - In a nominal step a vehicle moves about speed / 410 tiles on a straight way and
//   speed / 290 on a diagonal one (speed in km/h): at 100 km/h a tile takes about
//   four steps. Above those speeds, or when load makes steps longer, a whole tile
//   can pass between two looks. Do not require to see one particular tile; test for
//   a range (e.g. p.y >= 12) and assert that the loop got the samples it relies on.
// - The same position twice does not mean that the convoy has stopped. Also check
//   get_speed() == 0.
// - Vehicles move about once per step here, not about 20 times as at speed 1.
const TEST_GAME_SPEED = 20

local num_tests_done = 0
local num_tests = all_tests.len()
local error_msg = null
local failed_tests = []


function run_all_tests()
{
	num_tests_done = 0
	error_msg = null
	failed_tests = []

	print("============================================================")
	print("== Running tests ... =======================================")
	print("============================================================")

	foreach (i,test_func in all_tests) {
		local func_name = test_func.getinfos().name
		print("[" + (num_tests_done+1) + "/" + num_tests + "] " + func_name)
		try {
			// every test starts at the same speed, whatever the one before it left
			debug.set_game_speed(TEST_GAME_SPEED)
			test_func() // run the test
		} catch(e) {
			print("  FAILED: " + e)
			failed_tests.append(func_name)
		}
		++num_tests_done
	}

	print("============================================================")
	print("Tests completed: " + num_tests_done + " total, " + failed_tests.len() + " failed")
	if (failed_tests.len() > 0) {
		print("Failed tests:")
		foreach(test_name in failed_tests) {
			print("  - " + test_name)
		}
	} else {
		print("Tests completed successfully.")
	}
}


//
// Required for scenario
//

function get_rule_text(pl)
{
	return ttext("Don't touch.")
}


function get_goal_text(pl)
{
	return ttext("Wait for all tests to pass.")
}


function get_info_text(pl)
{
	if (error_msg != null) {
		// an error ocurred
		return error_msg
	}

	local msg = ttext("{ndone}/{ntests} completed.")
	msg.ndone = num_tests_done
	msg.ntests = num_tests
	return msg
}


function get_result_text(pl)
{
	return get_info_text(pl)
}


function is_tool_allowed(pl, tool_id, wt)
{
	return true
}


function start()
{
	run_all_tests()
}


function resume_game()
{
	run_all_tests()
}


function is_scenario_completed(pl)
{
	if (error_msg != null) {
		return -1
	}
	else if (num_tests == 0) {
		return 100
	}

	return (100*num_tests_done) / num_tests
}
