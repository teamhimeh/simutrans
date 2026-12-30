/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef GUI_SCHEDULE_GUI_H
#define GUI_SCHEDULE_GUI_H


#include "gui_frame.h"

#include "components/gui_label.h"
#include "components/gui_numberinput.h"
#include "components/gui_combobox.h"
#include "components/gui_button.h"
#include "components/action_listener.h"

#include "components/gui_scrollpane.h"

#include "route_display.h"

#include "../convoihandle_t.h"
#include "../linehandle_t.h"
#include "simwin.h"
#include "../tpl/vector_tpl.h"


class schedule_t;
class player_t;
class cbuffer_t;
class loadsave_t;
class schedule_gui_stats_t;
class zeiger_t;
class gui_schedule_entry_t;


/**
 * GUI for Schedule dialog
 */
class schedule_gui_t : public gui_frame_t, public action_listener_t
{
	enum mode_t {
		adding,
		inserting,
		removing,
		making_first,
		undefined_mode
	};

	mode_t mode;

	gui_label_t lb_cnv_line_name;
	char lb_cnv_line_name_str[256];

	// only active with lines
	button_t bt_promote_to_line;
	gui_combobox_t line_selector, departure_slot_group_selector, next_line_selector, allow_depart_line_selector;
	gui_label_buf_t lb_waitlevel;
	gui_fill_t sp_schedule_settings,sp_load_settings,sp_departure_settings,sp_coupling_settings,sp_reverse_settings,sp_road_settings,sp_schedule_reverse_settings,sp_schedule_coupling_settings;

	// always needed
	button_t bt_add, bt_insert, bt_remove; // stop management
	button_t bt_revert, bt_return, bt_make_first;
	button_t bt_wait_load;

	gui_label_t lb_wait, lb_load, lb_departure_slot_group, lb_max_load, lb_max_freight_weight;
	gui_numberinput_t numimp_load, numimp_wait_load, numimp_max_load, numimp_max_freight_weight;
	// waiting time expressed directly in units of 1/spacing_shift_divisor of a month (linear, like spacing_shift)
	gui_numberinput_t numimp_wait_load_divisor;
	
	// for advanced settings
	// coupling, load/unload only, temp schedule, departure time, max_speed
	button_t bt_extract_schedule_settings, bt_extract_loading_settings, bt_extract_driving_settings;
	button_t bt_find_parent, bt_wait_for_child, bt_reset_coupling; // convoy coupling
	button_t bt_wait_for_other_convoy, bt_wait_allow_convoy_depart; // wait for departure allowance granted by another convoy
	button_t bt_no_go_no_users_section_start, bt_no_go_no_users_section_end;
	// convoy shipping: carrier side (water schedules) and carried side (land schedules)
	button_t bt_start_shipped;
	button_t bt_wait_full_load;
	button_t bt_no_use_electric;
	button_t bt_no_load, bt_no_unload, bt_tmp_schedule, bt_wait_for_time, 
		bt_same_dep_time, bt_full_load_acceleration, bt_full_load_time, bt_single_freight_destination, bt_vertical_take_off_landing,bt_unload_all,bt_transfer_interval, bt_balance_speed_kmh_of_convoi,
		bt_load_before_departure, bt_reverse_convoy, bt_reverse_coupling, bt_wait_coupling_done, bt_uncouple_child, bt_max_speed_kmh_of_convoi, bt_no_overtake, bt_max_load_all_stops, bt_max_freight_weight_all_stops, bt_pass_stop,
		bt_temp_load, bt_temp_unload, bt_temp_unload_all, bt_drive_without_reservation, bt_all_without_reservation;
	button_t bt_reverse_default;
	button_t bt_up, bt_down;

	// shows the whole route of the schedule under editing on map + minimap
	button_t bt_show_line_route;
	gui_label_buf_t lb_route_time; ///< estimated time to drive the whole route
	schedule_route_overlay_t route_overlay;
	bool is_line_route_show;
	uint32 last_route_schedule_count;
	static void hide_line_route_overlay(void *win);
	// (re)issue the route request when shown, and update the button state
	void update_line_route_overlay();
	// refresh the estimated whole-route time label from the computed route
	void update_route_time_label();

	gui_numberinput_t numimp_spacing, numimp_spacing_shift,
		numimp_delay_tolerance, numimp_max_speed, numimp_max_speed_kmh_of_convoi , numimp_tbgr_waiting_time, numimp_length_coupling_done;
	gui_numberinput_t numimp_balance_speed_kmh_of_convoi;

	// single packed h:m:s input for wait_load_time, spacing_shift and delay_tolerance, encoded as
	// hours*10000 + minutes*100 + seconds; minutes/seconds may be typed up to 99 and are normalized
	// (carried into the next larger unit) by update_labels().
	gui_numberinput_t numimp_wait_load_hms, numimp_spacing_shift_hms, numimp_delay_tolerance_hms;
	gui_label_t lb_spacing, lb_title1, lb_title2, lb_max_speed, lb_tbgr_waiting_time, lb_next_line, lb_length_coupling_done;

	char lb_spacing_str[20];

	schedule_gui_stats_t* stats;
	gui_scrollpane_t scrolly;

	// to add new lines automatically
	uint32 old_line_count;
	uint32 last_schedule_count;

	char schedule_filter[256];
	char old_schedule_filter[256];
	gui_textinput_t name_filter_input;

	// set the correct tool now ...
	void update_tool(bool set);

	// changes the waiting/loading levels if allowed
	void update_selection();

	// recalculates the packed h:m:s input fields (and the wait_load divisor field) from the
	// current schedule entry's raw values
	void update_labels();

	// void extract_advanced_settings(bool yesno);
	void extract_schedule_settings(bool yesno);
	void extract_loading_settings(bool yesno);
	void extract_driving_settings(bool yesno);
	
protected:
	// convoy whose speed/electrification the shown line route should match;
	// line_management_gui_t overrides this to use its line's convoy
	virtual convoihandle_t get_route_reference_convoi() const;

	schedule_t *schedule;
	schedule_t* old_schedule;
	player_t *player;
	convoihandle_t cnv;

	linehandle_t new_line, old_line;

	void init(schedule_t* schedule, player_t* player, convoihandle_t cnv, const char* cnv_line_name = "");

public:
	schedule_gui_t(schedule_t* schedule = NULL, player_t* player = NULL, convoihandle_t cnv = convoihandle_t(), const char* cnv_line_name = "");

	virtual ~schedule_gui_t();

	// for updating info ...
	void init_line_selector();
	void init_next_line_selector();
	void init_allow_depart_line_selector();
	void init_departure_slot_group_selector();

	bool infowin_event(event_t const*) OVERRIDE;

	const char *get_help_filename() const OVERRIDE {return "schedule.txt";}

	/**
	 * Draw the Frame
	 */
	void draw(scr_coord pos, scr_size size) OVERRIDE;

	/**
	 * Set window size and adjust component sizes and/or positions accordingly
	 */
	void set_windowsize(scr_size size) OVERRIDE;

	bool action_triggered(gui_action_creator_t*, value_t) OVERRIDE;

	/**
	 * Map rotated, rotate schedules too
	 */
	void map_rotate90( sint16 ) OVERRIDE;

	void rdwr( loadsave_t *file ) OVERRIDE;

	uint32 get_rdwr_id() OVERRIDE { return magic_schedule_rdwr_dummy; }
};


/**
 * List of displayed schedule entries.
 */
class schedule_gui_stats_t : public gui_aligned_container_t, action_listener_t, public gui_action_creator_t
{
	static cbuffer_t buf;

	vector_tpl<gui_schedule_entry_t*> entries;
	schedule_t *last_schedule; ///< last displayed schedule
	zeiger_t *current_stop_mark; ///< mark current stop on map
	const char* empty_message;
public:
	schedule_t *schedule;      ///< schedule under editing
	player_t*  player;

	schedule_gui_stats_t();
	~schedule_gui_stats_t();

	// shows/deletes highlighting of tiles
	void highlight_schedule(bool marking);
	void update_schedule();
	void draw(scr_coord offset) OVERRIDE;
	bool action_triggered(gui_action_creator_t *, value_t v) OVERRIDE;
};

#endif
