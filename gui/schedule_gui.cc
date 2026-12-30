/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "../simline.h"
#include "../simcolor.h"
#include "../simhalt.h"
#include "../simlinemgmt.h"
#include "../simline.h"
#include "../simworld.h"
#include "../simmenu.h"
#include "../simconvoi.h"
#include "../bauer/goods_manager.h"
#include "../display/simgraph.h"
#include "../display/viewport.h"
#include "components/gui_divider.h"

#include "../utils/simstring.h"
#include "../utils/cbuffer_t.h"

#include "../boden/grund.h"

#include "../obj/zeiger.h"

#include "../dataobj/schedule.h"
#include "../dataobj/loadsave.h"
#include "../dataobj/translator.h"
#include "../dataobj/environment.h"

#include "../player/simplay.h"

#include "../tpl/vector_tpl.h"

#include "depot_frame.h"
#include "schedule_gui.h"
#include "line_item.h"

#include "components/gui_button.h"
#include "components/gui_image.h"
#include "components/gui_textarea.h"
#include "minimap.h"

static karte_ptr_t welt;

// spacing_shift and delay_tolerance are stored as fractions of a month (0..spacing_shift_divisor),
// which map linearly onto a virtual 24h day (86400 "seconds").
static void linear_raw_to_hms(uint16 raw, uint16 divisor, uint8 &h, uint8 &m, uint8 &s)
{
	uint32 seconds = divisor>0 ? (uint32)( ((uint64)raw * 86400ull) / divisor ) : 0;
	if(  seconds > 86400  ) {
		seconds = 86400;
	}
	h = (uint8)(seconds / 3600);
	m = (uint8)((seconds % 3600) / 60);
	s = (uint8)(seconds % 60);
}

static uint16 linear_hms_to_raw(uint8 h, uint8 m, uint8 s, uint16 divisor)
{
	const uint32 seconds = (uint32)h*3600u + (uint32)m*60u + (uint32)s;
	// round to nearest, since a divisor step may not evenly divide a second
	const uint64 raw = ( (uint64)seconds * divisor + 43200ull ) / 86400ull;
	return (uint16)min(raw, (uint64)0xFFFFu);
}

// waiting_time_shift is a frequency: the actual waiting period is (a virtual month)/waiting_time_shift.
static void wait_raw_to_hms(uint16 raw, uint8 &h, uint8 &m, uint8 &s)
{
	const uint32 seconds = raw>0 ? 86400u / raw : 86400u;
	h = (uint8)(seconds / 3600);
	m = (uint8)((seconds % 3600) / 60);
	s = (uint8)(seconds % 60);
}

static uint16 wait_hms_to_raw(uint8 h, uint8 m, uint8 s)
{
	const uint32 seconds = (uint32)h*3600u + (uint32)m*60u + (uint32)s;
	if(  seconds == 0  ) {
		// no waiting time requested -> shortest possible period
		return 65535;
	}
	const uint32 raw = (86400u + seconds/2) / seconds; // round to nearest
	return (uint16)clamp(raw, 1u, 65535u);
}

// Plain rounding can leave the raw value unchanged when a 1-second h:m:s edit is smaller than
// one divisor step - which looks like the input did nothing. These variants compare against the
// previously stored raw value and nudge the result by (at least) one step in the same direction
// the requested time actually moved, so every edit is perceptible.
static uint16 linear_hms_to_raw_monotonic(uint8 h, uint8 m, uint8 s, uint16 divisor, uint16 old_raw)
{
	const uint32 new_seconds = (uint32)h*3600u + (uint32)m*60u + (uint32)s;
	uint8 oh, om, os;
	linear_raw_to_hms(old_raw, divisor, oh, om, os);
	const uint32 old_seconds = (uint32)oh*3600u + (uint32)om*60u + (uint32)os;
	uint16 new_raw = linear_hms_to_raw(h, m, s, divisor);
	if(  new_seconds > old_seconds  &&  new_raw <= old_raw  ) {
		new_raw = (uint16)min((uint32)old_raw+1u, (uint32)divisor);
	}
	else if(  new_seconds < old_seconds  &&  new_raw >= old_raw  &&  old_raw>0  ) {
		new_raw = old_raw-1;
	}
	return new_raw;
}

// waiting_time_shift is inverse to time (bigger raw = shorter wait), so "later" h:m:s must
// translate to a *smaller* raw value, and vice versa.
static uint16 wait_hms_to_raw_monotonic(uint8 h, uint8 m, uint8 s, uint16 old_raw)
{
	const uint32 new_seconds = (uint32)h*3600u + (uint32)m*60u + (uint32)s;
	uint8 oh, om, os;
	wait_raw_to_hms(old_raw, oh, om, os);
	const uint32 old_seconds = (uint32)oh*3600u + (uint32)om*60u + (uint32)os;
	uint16 new_raw = wait_hms_to_raw(h, m, s);
	if(  new_seconds > old_seconds  &&  new_raw >= old_raw  &&  old_raw>1  ) {
		new_raw = old_raw-1;
	}
	else if(  new_seconds < old_seconds  &&  new_raw <= old_raw  ) {
		new_raw = (uint16)min((uint32)old_raw+1u, 65535u);
	}
	return new_raw;
}

static uint32 pack_hms(uint8 h, uint8 m, uint8 s)
{
	return (uint32)h*10000u + (uint32)m*100u + (uint32)s;
}

// A single decimal number entered/scrolled as "hhmmss" has no notion of "60" at the widget level,
// so a typed or incremented value can carry a minute/second field past 59 (or even past 99, since
// each 2-digit slot is otherwise unconstrained). Normalize those carries here; an hour part beyond
// 24 is invalid and gets clamped to the largest representable time of day.
static void unpack_hms(uint32 packed, uint8 &h, uint8 &m, uint8 &s)
{
	uint32 sec = packed % 100;
	uint32 min = (packed / 100) % 100;
	uint32 hour = packed / 10000;
	if(  sec >= 60  ) {
		min += sec/60;
		sec %= 60;
	}
	if(  min >= 60  ) {
		hour += min/60;
		min %= 60;
	}
	if(  hour > 23  ) {
		hour = 0;
	}
	h = (uint8)hour;
	m = (uint8)min;
	s = (uint8)sec;
}

/**
 * One entry in the list of schedule entries.
 */
class gui_schedule_entry_t : public gui_aligned_container_t, public gui_action_creator_t
{
	schedule_entry_t entry;
	bool is_current;
	uint number;
	player_t* player;
	waytype_t waytype;
	gui_image_t arrow;
	gui_label_buf_t stop;

public:
	gui_schedule_entry_t(player_t* pl, schedule_entry_t e, uint n, waytype_t const wt)
	{
		player = pl;
		entry  = e;
		number = n;
		waytype = wt;
		is_current = false;
		set_table_layout(2,1);

		// jump to this stop
		add_component(&arrow);
		arrow.set_image(gui_theme_t::pos_button_img[0], true);
		// stop name and flags info
		add_component(&stop);
		update_label();
	}

	void update_label()
	{
		stop.buf().printf("%i) ", number+1);
		schedule_t::gimme_stop_name(stop.buf(), welt, player, entry, -1, waytype);
		stop.set_color(is_current ? SYSCOL_TEXT_HIGHLIGHT : SYSCOL_TEXT);
		stop.update();
	}

	void draw(scr_coord offset) OVERRIDE
	{
		update_label();
		if (is_current) {
			display_fillbox_wh_clip_rgb(pos.x + offset.x, pos.y + offset.y, size.w, size.h, SYSCOL_LIST_BACKGROUND_SELECTED_F, false);
		}
		gui_aligned_container_t::draw(offset);
	}

	void set_active(bool yesno)
	{
		is_current = yesno;
		arrow.set_image(gui_theme_t::pos_button_img[yesno ? 1: 0], true);
	}

	bool infowin_event(const event_t *ev) OVERRIDE
	{
		if( ev->ev_class == EVENT_CLICK ) {
			if(  IS_RIGHTCLICK(ev)  ||  (  ev->mx < stop.get_pos().x  &&  ev->mx >= arrow.get_pos().x  )  ) {
				// just center on it
				welt->get_viewport()->change_world_position( entry.pos );
			} else if( ev->ev_code == MOUSE_WHEELUP || ev->ev_code == MOUSE_WHEELDOWN ) {
				return false;
			}
			else if(  player!=welt->get_active_player()  ) {
				// avoid change by other player
				call_listeners(number);
			}
			else {
				call_listeners(number);
			}
			return true;
		}
		return false;
	}
};


schedule_gui_stats_t::schedule_gui_stats_t()
{
	set_table_layout(1,0);
	last_schedule = NULL;

	current_stop_mark = new zeiger_t(koord3d::invalid, NULL );
	current_stop_mark->set_image( tool_t::general_tool[TOOL_SCHEDULE_ADD]->cursor );
	
	empty_message = "Please click on the map to add\nwaypoints or stops to this\nschedule.";
}


schedule_gui_stats_t::~schedule_gui_stats_t()
{
	delete current_stop_mark;
	delete last_schedule;
}

// shows/deletes highlighting of tiles
void schedule_gui_stats_t::highlight_schedule(bool marking)
{
	marking &= env_t::visualize_schedule;
	FOR(minivec_tpl<schedule_entry_t>, const& i, schedule->get_entries()) {
		if (grund_t* const gr = welt->lookup(i.pos)) {
			for(  uint idx=0;  idx<gr->get_top();  idx++  ) {
				obj_t *obj = gr->obj_bei(idx);
				if(  marking  ) {
					if(  !obj->is_moving()  ) {
						obj->set_flag( obj_t::highlight );
					}
				}
				else {
					obj->clear_flag( obj_t::highlight );
				}
			}
			gr->set_flag( grund_t::dirty );
			// here on water
			if(  gr->is_water()  ||  gr->ist_natur()  ) {
				if(  marking  ) {
					gr->set_flag( grund_t::marked );
				}
				else {
					gr->clear_flag( grund_t::marked );
				}
			}

		}
	}
	// always remove
	if(  grund_t *old_gr = welt->lookup(current_stop_mark->get_pos())  ) {
		current_stop_mark->mark_image_dirty( current_stop_mark->get_image(), 0 );
		old_gr->obj_remove( current_stop_mark );
		old_gr->set_flag( grund_t::dirty );
		current_stop_mark->set_pos( koord3d::invalid );
	}
	// add if required
	if(  marking  &&  schedule->get_current_stop() < schedule->get_count() ) {
		current_stop_mark->set_pos( schedule->at(schedule->get_current_stop()).pos );
		if(  grund_t *gr = welt->lookup(current_stop_mark->get_pos())  ) {
			gr->obj_add( current_stop_mark );
			current_stop_mark->set_flag( obj_t::dirty );
			gr->set_flag( grund_t::dirty );
		}
	}
	current_stop_mark->clear_flag( obj_t::highlight );
}

void schedule_gui_stats_t::update_schedule()
{
	// compare schedules
	bool ok = (last_schedule != NULL)  &&  last_schedule->get_count() == schedule->get_count();
	for(uint i=0; ok  &&  i<last_schedule->get_count(); i++) {
		ok = last_schedule->at(i) == schedule->at(i);
	}
	if (ok) {
		if (!last_schedule->empty()) {
			entries[ last_schedule->get_current_stop() ]->set_active(false);
			entries[ schedule->get_current_stop() ]->set_active(true);
			last_schedule->set_current_stop( schedule->get_current_stop() );
		}
	}
	else {
		remove_all();
		entries.clear();
		buf.clear();
		buf.append(translator::translate(empty_message));
		if (schedule->empty()) {
			new_component<gui_textarea_t>(&buf);
		}
		else {
			for(uint8 i=0; i<schedule->get_count(); i++) {
				entries.append( new_component<gui_schedule_entry_t>(player, schedule->at(i), i, schedule->get_waytype()) );
				entries.back()->add_listener( this );
			}
			entries[ schedule->get_current_stop() ]->set_active(true);
		}
		if (last_schedule) {
			last_schedule->copy_from(schedule);
		}
		else {
			last_schedule = schedule->copy();
		}
		set_size(get_min_size());
	}
	highlight_schedule(true);
}

void schedule_gui_stats_t::draw(scr_coord offset)
{
	update_schedule();

	gui_aligned_container_t::draw(offset);
}

bool schedule_gui_stats_t::action_triggered(gui_action_creator_t *, value_t v)
{
	// has to be one of the entries
	call_listeners(v);
	return true;
}


cbuffer_t schedule_gui_stats_t::buf;

schedule_gui_t::schedule_gui_t(schedule_t* schedule_, player_t* player_, convoihandle_t cnv_, const char* cnv_line_name) :
	gui_frame_t( translator::translate("Fahrplan"), NULL),
	line_selector(line_color_line_scroll_item_t::compare),
	next_line_selector(non_color_line_scroll_item_t::compare),
	allow_depart_line_selector(non_color_line_scroll_item_t::compare),
	departure_slot_group_selector(company_color_line_scroll_item_t::compare),
	lb_waitlevel(SYSCOL_TEXT_HIGHLIGHT, gui_label_t::right),
	lb_wait("1/"),
	lb_load("Full load"),
	lb_departure_slot_group("Departure slot group"),
	lb_max_speed("Max speed of line"),
	lb_tbgr_waiting_time("Additional goods routing waiting time"),
	lb_max_load("Max load"),
	lb_max_freight_weight("Max freight weight (t)"),
	lb_length_coupling_done("Convoys length coupling done"),
	stats(new schedule_gui_stats_t() ),
	scrolly(stats)
{
	scrolly.set_maximize( true );
	schedule = NULL;
	player   = NULL;
	schedule_filter[0] = 0;
	old_schedule_filter[0] = 0;
	if (schedule_) {
		init(schedule_, player_, cnv_, cnv_line_name);
	}
	stats->add_listener(this);
}

schedule_gui_t::~schedule_gui_t()
{
	route_overlay.hide();
	if(  player  ) {
		update_tool( false );
		// hide schedule on minimap (may not current, but for safe)
		minimap_t::get_instance()->set_selected_cnv( convoihandle_t() );
	}
	delete schedule;
	delete stats;
}

void schedule_gui_t::init(schedule_t* schedule_, player_t* player, convoihandle_t cnv, const char* cnv_line_name)
{
	// initialization
	this->old_schedule = schedule_;
	this->cnv = cnv;
	this->player = player;
	set_owner(player);

	// prepare editing
	old_schedule->start_editing();
	schedule = old_schedule->copy();
	if(  !cnv.is_bound()  ) {
		old_line = new_line = linehandle_t();
	}
	else {
		// set this schedule as current to show on minimap if possible
		minimap_t::get_instance()->set_selected_cnv( cnv );
		old_line = new_line = cnv->get_line();
	}
	old_line_count = 0;

	stats->player = player;
	stats->schedule = schedule;
	stats->update_schedule();
	stats->add_listener(this);

	set_table_layout(1,0);

	add_table(3,1);
	{
		if(  cnv.is_bound()  ) {
			snprintf(lb_cnv_line_name_str,255,cnv->get_name());
		} else {
			snprintf(lb_cnv_line_name_str,255,cnv_line_name);
		}
		lb_cnv_line_name.set_text(lb_cnv_line_name_str);
		add_component(&lb_cnv_line_name);
		new_component<gui_fill_t>();
		bt_revert.init(button_t::roundbox, "Revert schedule");
		bt_revert.set_tooltip("Revert to original schedule");
		bt_revert.add_listener(this);
		add_component(&bt_revert);
	}
	end_table();


	add_table(3,1);
	{
		new_component<gui_label_t>("Filter:");
		name_filter_input.set_text(schedule_filter, lengthof(schedule_filter));
		name_filter_input.add_listener(this);
		add_component(&name_filter_input);
		new_component<gui_fill_t>();
	}
	end_table();
	if(  cnv.is_bound()  ) {
		add_table(3,1);	
		// things, only relevant to convois, like creating/selecting lines
		new_component<gui_label_t>("Serves Line:");
		bt_promote_to_line.init( button_t::roundbox, "promote to line");
		bt_promote_to_line.set_tooltip("Create a new line based on this schedule");
		bt_promote_to_line.add_listener(this);
		new_component<gui_fill_t>();
		add_component(&bt_promote_to_line);
		end_table();

		line_selector.clear_elements();

		init_line_selector();
		line_selector.add_listener(this);
		add_component(&line_selector);
	}


	// schedule settings
	add_table(2,1);
	{
		bt_extract_schedule_settings.init(button_t::arrowdown, "Extract schedule settings");
		bt_extract_schedule_settings.set_tooltip("Show some settings for whole schedule");
		bt_extract_schedule_settings.add_listener(this);
		bt_extract_schedule_settings.pressed = false;
		add_component(&bt_extract_schedule_settings);
		
		new_component<gui_label_t>("Extract schedule settings");
	}
	end_table();

	add_table(3,0);
	{		
		// Components for advanced settings	
		bt_tmp_schedule.init(button_t::square_state, "Temporary schedule");
		bt_tmp_schedule.set_tooltip("This schedule does not affect the route cost calculation.");
		bt_tmp_schedule.add_listener(this);
		bt_tmp_schedule.pressed = schedule->is_temporary();
		add_component(&bt_tmp_schedule);
		
		bt_full_load_acceleration.init(button_t::square_state, "Full Load Acceleration");
		bt_full_load_acceleration.set_tooltip("Always use full load acceleration regardless of loadings.");
		bt_full_load_acceleration.add_listener(this);
		bt_full_load_acceleration.pressed = schedule->is_full_load_acceleration();
		add_component(&bt_full_load_acceleration);

		bt_full_load_time.init(button_t::square_state, "Full Get on/off Time");
		bt_full_load_time.set_tooltip(translator::translate("Always use maximum boarding and alighting time, regardless of boardings and alightings."));
		bt_full_load_time.add_listener(this);
		bt_full_load_time.pressed = schedule->is_full_load_time();
		add_component(&bt_full_load_time);

		bt_single_freight_destination.init(button_t::square_state, "Single freight destination");
		bt_single_freight_destination.set_tooltip(translator::translate("Each convoy loads freight for only one destination at a time. Passengers and mail are not affected."));
		bt_single_freight_destination.add_listener(this);
		bt_single_freight_destination.pressed = schedule->is_single_freight_destination();
		add_component(&bt_single_freight_destination,3);

		bt_vertical_take_off_landing.init(button_t::square_state, "Vertical take off and landing (one tile long at most)");
		bt_vertical_take_off_landing.set_tooltip("Aircraft land on and take off from the stops of this schedule vertically. Only for convoys whose total length is at most one tile (16).");
		bt_vertical_take_off_landing.add_listener(this);
		add_component(&bt_vertical_take_off_landing,3);


		// max speed setting
		lb_max_speed.set_tooltip(translator::translate("Limits the max speed of all convoys on this line."));
		add_component(&lb_max_speed);
		numimp_max_speed.set_width( 60 );
		numimp_max_speed.set_value( schedule->get_max_speed() );
		numimp_max_speed.set_limits( 0, 65535 );
		numimp_max_speed.set_increment_mode(1);
		numimp_max_speed.add_listener(this);
		add_component(&numimp_max_speed);
		add_component(&sp_schedule_settings);

		// Additional waiting time on goods routing, when TBGR is enabled
		add_component(&lb_tbgr_waiting_time,2);
		numimp_tbgr_waiting_time.set_width( 60 );
		numimp_tbgr_waiting_time.set_value( schedule->get_additional_base_waiting_time() );
		numimp_tbgr_waiting_time.set_limits( 0, 999999 );
		numimp_tbgr_waiting_time.set_increment_mode(1);
		numimp_tbgr_waiting_time.add_listener(this);
		add_component(&numimp_tbgr_waiting_time);

		if(  !cnv.is_bound()  ) {
			lb_departure_slot_group.set_tooltip(translator::translate("Shares the departure time slot with the selected line here."));
			add_component(&lb_departure_slot_group);
			init_departure_slot_group_selector();
			departure_slot_group_selector.add_listener(this);
			add_component(&departure_slot_group_selector,2);
		}

		// next_line setting
		lb_next_line.set_text("Next line:");
		add_component(&lb_next_line);

		next_line_selector.clear_elements();
		lb_next_line.set_tooltip("Jump to this Next-line's schedule at the end of this schedule.");

		init_next_line_selector();
		next_line_selector.add_listener(this);
		add_component(&next_line_selector,2);

		bt_reverse_default.init(button_t::square_state, "Reverse by Default");
		bt_reverse_default.set_tooltip(translator::translate("When the next destination is in the opposite direction, it will automatically reverse."));
		bt_reverse_default.pressed = schedule->is_reverse_default();
		bt_reverse_default.add_listener(this);
		add_component(&bt_reverse_default);
		add_component(&sp_schedule_reverse_settings,2);

		bt_no_use_electric.init(button_t::square_state, "Not use electricity");
		bt_no_use_electric.set_tooltip(translator::translate("Not use electricity in this schedule"));
		bt_no_use_electric.add_listener(this);
		add_component(&bt_no_use_electric);
		add_component(&sp_coupling_settings,2);
	}
	end_table();

	extract_schedule_settings(false);
	new_component<gui_divider_t>();

	// loading settings

	add_table(2,1);
	{
		bt_extract_loading_settings.init(button_t::arrowdown, "Extract loading settings");
		bt_extract_loading_settings.set_tooltip("Show loading settings for each stop");
		bt_extract_loading_settings.add_listener(this);
		bt_extract_loading_settings.pressed = false;
		add_component(&bt_extract_loading_settings);
		
		new_component<gui_label_t>("Extract loading settings");
	}
	end_table();

	add_table(3,0);
	{
		// loading level and waiting time
		add_component(&lb_load);

		numimp_load.set_width( 60 );
		numimp_load.set_value( schedule->get_current_entry().minimum_loading );
		numimp_load.set_limits( 0, 255 );
		numimp_load.set_increment_mode( gui_numberinput_t::PROGRESS2 );
		numimp_load.add_listener(this);
		add_component(&numimp_load);
		
		bt_wait_full_load.init(button_t::roundbox, "wait for full load");
		bt_wait_full_load.add_listener(this);
		add_component(&bt_wait_full_load);

		bt_wait_load.init(button_t::square_state, "month wait time");
		bt_wait_load.add_listener(this);
		add_component(&bt_wait_load);

		add_table(2, 1);
		add_component(&lb_wait);
		numimp_wait_load.set_width( 60 );
		numimp_wait_load.set_value( max(schedule->get_current_entry().waiting_time_shift, 1) );
		numimp_wait_load.set_limits( 1, 65535 );
		numimp_wait_load.set_increment_mode( gui_numberinput_t::POWER2 );
		numimp_wait_load.add_listener(this);
		add_component(&numimp_wait_load);
		end_table();

		add_table(3, 1);
		{
			numimp_wait_load_divisor.set_width( 60 );
			numimp_wait_load_divisor.set_value( 0 );
			numimp_wait_load_divisor.set_limits( 0, world()->get_settings().get_spacing_shift_divisor() );
			numimp_wait_load_divisor.set_increment_mode(1);
			numimp_wait_load_divisor.add_listener(this);
			numimp_wait_load_divisor.disable();
			add_component(&numimp_wait_load_divisor);

			numimp_wait_load_hms.init(0, 0, 235959, 1, false, 8);
			numimp_wait_load_hms.set_show_arrows(false);
			numimp_wait_load_hms.set_pad_digits(6);
			numimp_wait_load_hms.add_listener(this);
			numimp_wait_load_hms.disable();
			add_component(&numimp_wait_load_hms);
			new_component<gui_label_t>("hhmmss");
		}
		end_table();

		// load and unload settings
		bt_no_load.init(button_t::square_state, "No Load");
		bt_no_load.set_tooltip("The convoy does not load goods and passengers at this stop.");
		bt_no_load.add_listener(this);
		bt_no_load.disable();
		add_component(&bt_no_load);
		bt_no_unload.init(button_t::square_state, "No Unload");
		bt_no_unload.set_tooltip("The convoy does not unload goods and passengers at this stop.");
		bt_no_unload.add_listener(this);
		bt_no_unload.disable();
		add_component(&bt_no_unload);
		bt_unload_all.init(button_t::square_state, "Unload All");
		bt_unload_all.set_tooltip("All passengers once get off at this stop.");
		bt_unload_all.add_listener(this);
		bt_unload_all.disable();
		add_component(&bt_unload_all);


		bt_transfer_interval.init(button_t::square_state, "transfer interval");
		bt_transfer_interval.set_tooltip("Passengers who boarded outside the section get off at this stop.");
		bt_transfer_interval.add_listener(this);
		bt_transfer_interval.disable();
		add_component(&bt_transfer_interval);
		bt_no_go_no_users_section_start.init(button_t::square_state, "no-go-no-users section start");
		bt_no_go_no_users_section_start.set_tooltip("Starts a demand-based skip section: if none of the entries up to the matching section end have demand, this convoy skips all of them. Set start and end on the same entry for a single-stop section.");
		bt_no_go_no_users_section_start.add_listener(this);
		bt_no_go_no_users_section_start.disable();
		add_component(&bt_no_go_no_users_section_start);
		bt_no_go_no_users_section_end.init(button_t::square_state, "no-go-no-users section end");
		bt_no_go_no_users_section_end.set_tooltip("Ends a demand-based skip section started at an earlier entry.");
		bt_no_go_no_users_section_end.add_listener(this);
		bt_no_go_no_users_section_end.disable();
		add_component(&bt_no_go_no_users_section_end);

		bt_temp_load.init(button_t::square_state, "load temporary");
		bt_temp_load.set_tooltip("Can load but not use for goods routing");
		bt_temp_load.add_listener(this);
		bt_temp_load.disable();
		add_component(&bt_temp_load);
		bt_temp_unload.init(button_t::square_state, "unload temporary");
		bt_temp_unload.set_tooltip("Can unload but not use for goods routing");
		bt_temp_unload.add_listener(this);
		bt_temp_unload.disable();
		add_component(&bt_temp_unload);
		bt_temp_unload_all.init(button_t::square_state, "unload all temporary");
		bt_temp_unload_all.set_tooltip("Terminate goods routing (can continue boarding).");
		bt_temp_unload_all.add_listener(this);
		bt_temp_unload_all.disable();
		add_component(&bt_temp_unload_all);

		add_component(&lb_max_load);
		// maximum loading
		lb_max_load.set_tooltip("set maximum loading ratio");

		numimp_max_load.set_width( 60 );
		numimp_max_load.set_value( schedule->get_current_entry().maximum_loading );
		uint8 const max_load_value = (!welt->get_settings().is_allow_overloading() || schedule->get_waytype()==air_wt || schedule->get_waytype()==road_wt)? 100: 250;// for overcrowd
		numimp_max_load.set_limits( 0, max_load_value );
		numimp_max_load.set_increment_mode( gui_numberinput_t::PROGRESS2 );
		numimp_max_load.add_listener(this);
		add_component(&numimp_max_load);	
		
		bt_max_load_all_stops.init(button_t::roundbox, "for all stops");
		bt_max_load_all_stops.set_tooltip("rewrite all stops' values of maximum loading ratio");
		bt_max_load_all_stops.add_listener(this);
		add_component(&bt_max_load_all_stops);

		// maximum freight weight
		add_component(&lb_max_freight_weight);
		lb_max_freight_weight.set_tooltip("set maximum freight weight in tonnes (0: no limit)");

		numimp_max_freight_weight.set_width( 60 );
		numimp_max_freight_weight.set_value( schedule->get_current_entry().max_freight_weight );
		numimp_max_freight_weight.set_limits( 0, 0xFFFF );
		numimp_max_freight_weight.set_increment_mode( 10 );
		numimp_max_freight_weight.add_listener(this);
		add_component(&numimp_max_freight_weight);

		bt_max_freight_weight_all_stops.init(button_t::roundbox, "for all stops");
		bt_max_freight_weight_all_stops.set_tooltip("rewrite all stops' values of maximum freight weight");
		bt_max_freight_weight_all_stops.add_listener(this);
		add_component(&bt_max_freight_weight_all_stops);
	}
	end_table();

	extract_loading_settings(false);
	new_component<gui_divider_t>();

	// driving, waiting, coupling, reversing settings

	add_table(2,1);
	{
		bt_extract_driving_settings.init(button_t::arrowdown, "Extract driving settings");
		bt_extract_driving_settings.set_tooltip("Show driving and departure setting for each stops/waypoints");
		bt_extract_driving_settings.add_listener(this);
		bt_extract_driving_settings.pressed = false;
		add_component(&bt_extract_driving_settings);
		
		new_component<gui_label_t>("Extract driving settings");
	}
	end_table();
	

	add_table(3,0);
	{
		// convoi max speed setting
		bt_max_speed_kmh_of_convoi.init(button_t::square_state, "Overwrite max speed of convoy");
		bt_max_speed_kmh_of_convoi.set_tooltip("Overwrite max speed of convoy here.");
		bt_max_speed_kmh_of_convoi.add_listener(this);
		bt_max_speed_kmh_of_convoi.disable();
		add_component(&bt_max_speed_kmh_of_convoi);
		numimp_max_speed_kmh_of_convoi.set_width( 60 );
		numimp_max_speed_kmh_of_convoi.set_value( 0 );
		numimp_max_speed_kmh_of_convoi.set_limits( 0, 65535 );
		numimp_max_speed_kmh_of_convoi.set_increment_mode(1);
		numimp_max_speed_kmh_of_convoi.add_listener(this);
		numimp_max_speed_kmh_of_convoi.disable();
		add_component(&numimp_max_speed_kmh_of_convoi);
		add_component(&sp_departure_settings);

		// convoi balance speed setting
		bt_balance_speed_kmh_of_convoi.init(button_t::square_state, "Overwrite balance speed of convoy");
		bt_balance_speed_kmh_of_convoi.set_tooltip("Overwrite balance speed of convoy here. This value define acceleration. The actual acceleration is determined by whichever is lower: this value or the vehicle's performance limit.");
		bt_balance_speed_kmh_of_convoi.add_listener(this);
		bt_balance_speed_kmh_of_convoi.disable();
		add_component(&bt_balance_speed_kmh_of_convoi);
		numimp_balance_speed_kmh_of_convoi.set_width( 60 );
		numimp_balance_speed_kmh_of_convoi.set_value( 0 );
		numimp_balance_speed_kmh_of_convoi.set_limits( 0, 65535 );
		numimp_balance_speed_kmh_of_convoi.set_increment_mode(1);
		numimp_balance_speed_kmh_of_convoi.add_listener(this);
		numimp_balance_speed_kmh_of_convoi.disable();
		add_component(&numimp_balance_speed_kmh_of_convoi);
		add_component(&sp_departure_settings);


		// coupling related buttons
		bt_wait_for_child.init(button_t::square_state, "Wait for coupling");
		bt_wait_for_child.set_tooltip("A convoy waits for other convoy to couple.");
		bt_wait_for_child.add_listener(this);
		bt_wait_for_child.disable();
		add_component(&bt_wait_for_child);
		
		bt_find_parent.init(button_t::square_state, "Try coupling");
		bt_find_parent.set_tooltip("A convoy tries to find a waiting convoy to couple with.");
		bt_find_parent.add_listener(this);
		bt_find_parent.disable();
		add_component(&bt_find_parent);
		bt_reset_coupling.init(button_t::roundbox, "Reset coupling");
		bt_reset_coupling.set_tooltip("Reset coupling settings");
		bt_reset_coupling.add_listener(this);
		bt_reset_coupling.disable();
		add_component(&bt_reset_coupling);

		bt_wait_for_other_convoy.init(button_t::square_state, "Wait for other convoy");
		bt_wait_for_other_convoy.set_tooltip(translator::translate("This convoy waits here until another convoy grants it departure allowance."));
		bt_wait_for_other_convoy.add_listener(this);
		bt_wait_for_other_convoy.disable();
		add_component(&bt_wait_for_other_convoy);

		allow_depart_line_selector.clear_elements();
		init_allow_depart_line_selector();
		allow_depart_line_selector.add_listener(this);
		allow_depart_line_selector.disable();
		add_component(&allow_depart_line_selector);

		bt_wait_allow_convoy_depart.init(button_t::square_state, "Wait allow other convoy depart");
		bt_wait_allow_convoy_depart.set_tooltip(translator::translate("Waiting until make another convoy depart"));
		bt_wait_allow_convoy_depart.add_listener(this);
		bt_wait_allow_convoy_depart.disable();
		add_component(&bt_wait_allow_convoy_depart);

		bt_uncouple_child.init(button_t::square_state, "End couple");
		bt_uncouple_child.set_tooltip("It will uncouple the child convoy here.");
		bt_uncouple_child.add_listener(this);
		bt_uncouple_child.disable();
		add_component(&bt_uncouple_child);
		bt_wait_coupling_done.init(button_t::square_state, "Not Depart Until Coupling");
		bt_wait_coupling_done.set_tooltip("not leave stop until coupling done even if departure time comes.");
		bt_wait_coupling_done.add_listener(this);
		bt_wait_coupling_done.disable();
		add_component(&bt_wait_coupling_done);
		add_component(&sp_coupling_settings);
		lb_length_coupling_done.set_tooltip(translator::translate("If total length of convoys reaches over this value, coupling done and depart(if 0, no limit)."));
		add_component(&lb_length_coupling_done);

		numimp_length_coupling_done.set_width( 60 );
		numimp_length_coupling_done.set_height( 5 );
		numimp_length_coupling_done.set_limits( 0, 0xFFFF );
		numimp_length_coupling_done.set_increment_mode( 1 );
		numimp_length_coupling_done.disable();
		numimp_length_coupling_done.add_listener(this);
		add_component(&numimp_length_coupling_done);
		add_component(&sp_coupling_settings);
		
		// reverse setting
		bt_reverse_convoy.init(button_t::square_state, "reverse convoy");
		bt_reverse_convoy.set_tooltip("Reverses the direction of convoy.");
		bt_reverse_convoy.add_listener(this);
		bt_reverse_convoy.disable();
		add_component(&bt_reverse_convoy);

		bt_reverse_coupling.init(button_t::square_state, "reverse convoy coupling");
		bt_reverse_coupling.set_tooltip("Reverses the parents-children order of the coupled convoys.");
		bt_reverse_coupling.add_listener(this);
		bt_reverse_coupling.disable();
		add_component(&bt_reverse_coupling);
		add_component(&sp_reverse_settings);


		// for departure time settings
		bt_wait_for_time.init(button_t::square_state, "Wait for time");
		bt_wait_for_time.set_tooltip("If this is set, convoys will wait until one of the specified times before departing, the specified times being fractions of a month.");
		bt_wait_for_time.add_listener(this);
		bt_wait_for_time.disable();
		add_component(&bt_wait_for_time);
		
		lb_spacing.set_align(gui_label_t::align_t::centered);
		sprintf(lb_spacing_str,"off");
		lb_spacing.set_text_pointer(lb_spacing_str);
		add_component(&lb_spacing);
		
		add_component(&sp_departure_settings);
		
		lb_title1.set_text("Spacing cnv/month, shift");
		add_component(&lb_title1);
		
		const uint16 spacing_divisor = world()->get_settings().get_spacing_shift_divisor();
		
		numimp_spacing.set_width( 60 );
		numimp_spacing.set_value( 5 );
		numimp_spacing.set_limits( 1, spacing_divisor );
		numimp_spacing.set_increment_mode(1);
		numimp_spacing.disable();
		numimp_spacing.add_listener(this);
		add_component(&numimp_spacing);
		
		add_table(2, 1);
		{
			numimp_spacing_shift.set_width( 60 );
			numimp_spacing_shift.set_value( 0 );
			numimp_spacing_shift.set_limits( 0, spacing_divisor );
			numimp_spacing_shift.set_increment_mode(1);
			numimp_spacing_shift.add_listener(this);
			numimp_spacing_shift.disable();
			add_component(&numimp_spacing_shift);

			numimp_spacing_shift_hms.init(0, 0, 235959, 1, false, 8);
			numimp_spacing_shift_hms.set_show_arrows(false);
			numimp_spacing_shift_hms.set_pad_digits(6);
			numimp_spacing_shift_hms.add_listener(this);
			numimp_spacing_shift_hms.disable();
			add_component(&numimp_spacing_shift_hms);
		}
		end_table();

		lb_title2.set_text("Delay tolerance");
		add_component(&lb_title2);

		add_table(2, 1);
		{
			numimp_delay_tolerance.set_width( 60 );
			numimp_delay_tolerance.set_value( 0 );
			numimp_delay_tolerance.set_increment_mode(1);
			numimp_delay_tolerance.disable();
			numimp_delay_tolerance.add_listener(this);
			add_component(&numimp_delay_tolerance);

			numimp_delay_tolerance_hms.init(0, 0, 235959, 1, false, 8);
			numimp_delay_tolerance_hms.set_show_arrows(false);
			numimp_delay_tolerance_hms.set_pad_digits(6);
			numimp_delay_tolerance_hms.add_listener(this);
			numimp_delay_tolerance_hms.disable();
			add_component(&numimp_delay_tolerance_hms);
		}
		end_table();

		add_component(&sp_departure_settings);

		// departure setting detail
		bt_load_before_departure.init(button_t::square_automatic, "Load before departure");
		bt_load_before_departure.set_tooltip("Do not load cargos until the departure time comes.");
		bt_load_before_departure.add_listener(this);
		add_component(&bt_load_before_departure);
		add_component(&sp_departure_settings);
		add_component(&sp_departure_settings);
		
		// other settings
		bt_same_dep_time.init(button_t::square_automatic, "Use same departure time for all stops");
		bt_same_dep_time.set_tooltip("Use one spacing, shift and delay tolerance value for all stops in schedule.");
		bt_same_dep_time.add_listener(this);
		bt_same_dep_time.pressed = schedule->is_same_dep_time();
		add_component(&bt_same_dep_time);

		bt_pass_stop.init(button_t::square_automatic, "Pass this stop");
		bt_pass_stop.set_tooltip("Pass this stop even if there is a platform.");
		bt_pass_stop.add_listener(this);
		add_component(&bt_pass_stop);
		add_component(&sp_departure_settings);

		bt_no_overtake.init(button_t::square_automatic, "No overtake");
		bt_no_overtake.set_tooltip("Do not overtake other cars until this stop.");
		bt_no_overtake.add_listener(this);
		add_component(&bt_no_overtake);

		bt_start_shipped.init(button_t::square_automatic, "Wait to be shipped");
		bt_start_shipped.set_tooltip("Wait here until a carrier convoy takes this convoy to its next stop. The convoy will not depart on its own.");
		bt_start_shipped.add_listener(this);
		add_component(&bt_start_shipped);
		add_component(&sp_road_settings);
		add_component(&sp_road_settings);

		bt_drive_without_reservation.init(button_t::square_automatic, "Without Reservation");
		bt_drive_without_reservation.set_tooltip("Drive without reservation until next signal");
		bt_drive_without_reservation.add_listener(this);
		add_component(&bt_drive_without_reservation);
		bt_all_without_reservation.init(button_t::roundbox, "apply for all");
		bt_all_without_reservation.set_tooltip("apply driving with reservation setting for all stops");
		bt_all_without_reservation.add_listener(this);
		add_component(&bt_all_without_reservation);

	}
	end_table();

	extract_driving_settings(false);


	add_table(7,1);
	{
		// return tickets
		if(  !env_t::hide_rail_return_ticket  ||  schedule->get_waytype()==road_wt  ||  schedule->get_waytype()==air_wt  ||  schedule->get_waytype()==water_wt  ) {
			//  hide the return ticket on rail stuff, where it causes much trouble
			bt_return.init(button_t::roundbox, "return ticket");
			bt_return.set_tooltip("Add stops for backward travel");
			bt_return.add_listener(this);
			add_component(&bt_return);
		}
		else {
			new_component<gui_fill_t>();
		}
		bt_make_first.init(button_t::roundbox_state, "Make first");
		bt_make_first.set_tooltip("Reorder the schedule so the selected entry comes first.");
		bt_make_first.add_listener(this);
		bt_make_first.pressed = false;
		add_component(&bt_make_first);
		new_component<gui_fill_t>();

		bt_up.init(button_t::arrowup, "up");
		bt_up.set_tooltip("up this entry");
		bt_up.add_listener(this);
		add_component(&bt_up);
		new_component<gui_label_t>("up");
		bt_down.init(button_t::arrowdown, "down");
		bt_down.set_tooltip("down this entry");
		bt_down.add_listener(this);
		add_component(&bt_down);
		new_component<gui_label_t>("down");
	}
	end_table();

	// action button row
	add_table(3,1)->set_force_equal_columns(true);
	bt_add.init(button_t::roundbox_state | button_t::flexible, "Add Stop");
	bt_add.set_tooltip("Appends stops at the end of the schedule");
	bt_add.add_listener(this);
	bt_add.pressed = true;
	add_component(&bt_add);

	bt_insert.init(button_t::roundbox_state | button_t::flexible, "Ins Stop");
	bt_insert.set_tooltip("Insert stop before the current stop");
	bt_insert.add_listener(this);
	bt_insert.pressed = false;
	add_component(&bt_insert);

	bt_remove.init(button_t::roundbox_state | button_t::flexible, "Del Stop");
	bt_remove.set_tooltip("Delete the current stop");
	bt_remove.add_listener(this);
	bt_remove.pressed = false;
	add_component(&bt_remove);
	end_table();

	// whole-route overlay toggle (not available for air, which routes itself)
	bt_show_line_route.init(button_t::roundbox_state | button_t::flexible, "Show Line Route");
	bt_show_line_route.set_tooltip("Show the whole route of this schedule on the map and minimap.");
	bt_show_line_route.add_listener(this);
	bt_show_line_route.pressed = false;
	is_line_route_show = false;
	last_route_schedule_count = 0xFFFFFFFFu;
	if(  schedule->get_waytype() == air_wt  ) {
		bt_show_line_route.disable();
	}
	add_table(2,1);
	add_component(&bt_show_line_route);
	add_component(&lb_route_time);
	end_table();

	scrolly.set_show_scroll_x(true);
	scrolly.set_scroll_amount_y(LINESPACE+1);
	add_component(&scrolly);

	mode = adding;
	update_selection();

	if (event_get_last_control_shift() == 2) {
		extract_schedule_settings(true);
		extract_loading_settings(true);
		extract_driving_settings(true);
	}

	set_resizemode(diagonal_resize);

	reset_min_windowsize();
	set_windowsize(get_min_windowsize());
}


void schedule_gui_t::update_tool(bool set)
{
	if(!set  ||  mode==removing  ||  mode==making_first  ||  mode==undefined_mode) {
		// reset tools, if still selected ...
		if(welt->get_tool(player->get_player_nr())==tool_t::general_tool[TOOL_SCHEDULE_ADD]) {
			if(tool_t::general_tool[TOOL_SCHEDULE_ADD]->get_default_param()==(const char *)schedule) {
				welt->set_tool( tool_t::general_tool[TOOL_QUERY], player );
			}
		}
		else if(welt->get_tool(player->get_player_nr())==tool_t::general_tool[TOOL_SCHEDULE_INS]) {
			if(tool_t::general_tool[TOOL_SCHEDULE_INS]->get_default_param()==(const char *)schedule) {
				welt->set_tool( tool_t::general_tool[TOOL_QUERY], player );
			}
		}
	}
	else {
		//  .. or set them again
		if(mode==adding) {
			tool_t::general_tool[TOOL_SCHEDULE_ADD]->set_default_param((const char *)schedule);
			welt->set_tool( tool_t::general_tool[TOOL_SCHEDULE_ADD], player );
		}
		else if(mode==inserting) {
			tool_t::general_tool[TOOL_SCHEDULE_INS]->set_default_param((const char *)schedule);
			welt->set_tool( tool_t::general_tool[TOOL_SCHEDULE_INS], player );
		}
	}
}


void schedule_gui_t::update_selection()
{
	// First, disable all.
	lb_wait.set_color( SYSCOL_BUTTON_TEXT_DISABLED );
	numimp_wait_load.disable();
	numimp_wait_load_hms.disable();
	numimp_wait_load_divisor.disable();
	bt_wait_load.disable();
	lb_load.set_color( SYSCOL_BUTTON_TEXT_DISABLED );
	numimp_load.disable();
	numimp_load.set_value( 0 );
	bt_wait_full_load.disable();
	bt_find_parent.disable();
	bt_wait_for_child.disable();
	bt_wait_for_other_convoy.disable();
	allow_depart_line_selector.disable();
	bt_uncouple_child.disable();
	bt_reset_coupling.disable();
	bt_no_load.disable();
	bt_no_unload.disable();
	bt_unload_all.disable();
	bt_wait_for_time.disable();
	bt_wait_coupling_done.disable();
	numimp_spacing.disable();
	numimp_spacing_shift.disable();
	numimp_spacing_shift_hms.disable();
	numimp_delay_tolerance.disable();
	numimp_delay_tolerance_hms.disable();
	bt_load_before_departure.disable();
	bt_transfer_interval.disable();
	bt_reverse_convoy.disable();
	bt_reverse_coupling.disable();
	numimp_max_load.disable();
	numimp_max_load.set_value(100);
	bt_max_load_all_stops.disable();
	numimp_max_freight_weight.disable();
	numimp_max_freight_weight.set_value(0);
	bt_max_freight_weight_all_stops.disable();
	bt_no_overtake.disable();
	bt_start_shipped.disable();
	bt_max_speed_kmh_of_convoi.disable();
	bt_no_go_no_users_section_start.disable();
	bt_no_go_no_users_section_end.disable();
	numimp_max_speed_kmh_of_convoi.disable();
	bt_balance_speed_kmh_of_convoi.disable();
	numimp_balance_speed_kmh_of_convoi.disable();
	bt_drive_without_reservation.disable();
	bt_all_without_reservation.disable();
	bt_temp_load.disable();
	bt_temp_unload.disable();
	bt_temp_unload_all.disable();
	bt_pass_stop.disable();
	bt_up.disable();
	bt_down.disable();


	if(  !schedule->empty()  ) {
		schedule->set_current_stop( min(schedule->get_count()-1,schedule->get_current_stop()) );
		const uint8 current_stop = schedule->get_current_stop();
		bt_reverse_convoy.enable();
		bt_reverse_convoy.pressed = schedule->at(current_stop).is_reverse_convoy();
		bt_reverse_coupling.enable();
		bt_reverse_coupling.pressed = schedule->at(current_stop).is_reverse_convoi_coupling();
		bt_uncouple_child.enable();
		bt_uncouple_child.pressed = schedule->at(current_stop).is_uncouple_child();
    
		bt_no_overtake.enable();
		bt_no_overtake.pressed = schedule->at(current_stop).is_no_overtake();
		
		bt_start_shipped.enable();
		bt_start_shipped.pressed = schedule->at(current_stop).is_start_shipped();

		bt_drive_without_reservation.enable();
		bt_drive_without_reservation.pressed = schedule->at(current_stop).is_drive_without_reservation();
		bt_all_without_reservation.enable();

		if(  current_stop!=0  &&  (!schedule->get_next_line().is_bound()  ||  current_stop!=schedule->get_count()-1)  ) {
			bt_up.enable();
		}
		if(  current_stop!=schedule->get_count()-1  &&  (!schedule->get_next_line().is_bound()  ||  current_stop!=schedule->get_count()-2)  ) {
			bt_down.enable();
		}

		bt_max_speed_kmh_of_convoi.enable();
		bt_max_speed_kmh_of_convoi.pressed = schedule->at(current_stop).is_overwrite_max_speed_kmh_of_convoi();
		if (  schedule->at(current_stop).is_overwrite_max_speed_kmh_of_convoi()  ) {
			numimp_max_speed_kmh_of_convoi.enable();
		}
		numimp_max_speed_kmh_of_convoi.set_value( schedule->at(current_stop).max_speed_kmh_of_convoi );
		bt_balance_speed_kmh_of_convoi.enable();
		bt_balance_speed_kmh_of_convoi.pressed = schedule->at(current_stop).is_overwrite_balance_speed_kmh_of_convoi();
		if(  schedule->at(current_stop).is_overwrite_balance_speed_kmh_of_convoi()  ) {
			numimp_balance_speed_kmh_of_convoi.enable();
		}
		numimp_balance_speed_kmh_of_convoi.set_value( schedule->at(current_stop).balance_speed_kmh_of_convoi );
		bt_pass_stop.enable();
		bt_pass_stop.pressed = schedule->at(current_stop).is_pass_stop();
		// if the next_line is set, the last entry is same as the next_line->get_schedule()->at(0)
		// so, the flags of last entry can not be editted.
		if( haltestelle_t::get_stoppable_halt(schedule->at(current_stop).pos, player, schedule->get_waytype()).is_bound() && ( (current_stop != schedule->get_count()-1) || !schedule->get_next_line().is_bound() ) ) {
			allow_depart_line_selector.enable();
			init_allow_depart_line_selector();
		}
		if( haltestelle_t::get_stoppable_halt(schedule->at(current_stop).pos, player, schedule->get_waytype()).is_bound() && ( (current_stop != schedule->get_count()-1) || !schedule->get_next_line().is_bound() ) && !schedule->at(current_stop).is_pass_stop() ) {
			bt_find_parent.enable();
			bt_find_parent.pressed = schedule->at(current_stop).is_try_coupling();
			bt_wait_for_child.enable();
			bt_wait_for_child.pressed = schedule->at(current_stop).is_wait_for_coupling();
			bt_reset_coupling.enable();
			bt_wait_for_other_convoy.enable();
			bt_wait_for_other_convoy.pressed = schedule->at(current_stop).is_wait_for_other_convoy();
			bt_wait_allow_convoy_depart.enable(schedule->at(current_stop).get_allow_depart_line().is_bound());
			bt_wait_allow_convoy_depart.pressed = schedule->at(current_stop).is_wait_allow_convoy_departure();
			bt_no_load.enable();
			bt_no_load.pressed = schedule->at(current_stop).is_no_load();
			bt_no_unload.enable();
			bt_no_unload.pressed = schedule->at(current_stop).is_no_unload();
			bt_unload_all.enable();
			bt_unload_all.pressed = schedule->at(current_stop).is_unload_all();
			bt_load_before_departure.pressed = schedule->at(current_stop).is_load_before_departure();
			bt_transfer_interval.enable();
			bt_transfer_interval.pressed = schedule->at(current_stop).is_transfer_interval();
			numimp_length_coupling_done.enable();
			numimp_length_coupling_done.set_value( schedule->at(current_stop).get_length_coupling_done() );
			bt_temp_load.enable();
			bt_temp_load.pressed = schedule->at(current_stop).is_temp_load();
			bt_temp_unload.enable();
			bt_temp_unload.pressed = schedule->at(current_stop).is_temp_unload();
			bt_temp_unload_all.enable();
			bt_temp_unload_all.pressed = schedule->at(current_stop).is_temp_unload_all();
			bt_no_go_no_users_section_start.enable();
			bt_no_go_no_users_section_start.pressed = schedule->at(current_stop).is_no_go_no_users_section_start();
			bt_no_go_no_users_section_end.enable();
			bt_no_go_no_users_section_end.pressed = schedule->at(current_stop).is_no_go_no_users_section_end();
			
			// wait_for_time releated things
			const bool wft = schedule->at(current_stop).get_wait_for_time();
			bt_wait_for_time.enable();
			bt_wait_for_time.pressed = wft;
			if(  wft  ) {
				// enable departure time settings only
				//schedule->at(current_stop).spacing cannot be zero.
				const uint16 divisor = world()->get_settings().get_spacing_shift_divisor();
				const uint16 month_ratio_second = 86400/divisor;
				uint32 second = (86400/schedule->at(current_stop).spacing)/month_ratio_second*month_ratio_second;
				uint8 hour = second/3600;
				uint8 minute = (second - hour * 3600)/60;
				second = second % 60;
				sprintf(lb_spacing_str, "%d (%02d:%02d:%02d)", divisor/schedule->at(current_stop).spacing,hour,minute,second);
				numimp_spacing.enable();
				numimp_spacing_shift.enable();
				numimp_spacing_shift_hms.enable();
				numimp_delay_tolerance.enable();
				numimp_delay_tolerance_hms.enable();
				bt_load_before_departure.enable();
				bt_wait_coupling_done.enable(); // this button is always enable because waiting convoy is not always itself(child convoy also can be wait for coupling).
				bt_wait_coupling_done.pressed = schedule->at(current_stop).is_wait_coupling_done();
			} else {
				sprintf(lb_spacing_str, "off");
			}
			lb_load.set_color( SYSCOL_TEXT );
			numimp_load.enable();
			numimp_max_load.enable();
			numimp_max_freight_weight.enable();
			bt_wait_full_load.enable();
			if(  schedule->at(current_stop).minimum_loading==0  ) {
				bt_wait_full_load.set_text("wait for full load");
				bt_wait_full_load.set_tooltip("wait for full load (100% or max loading value)");
			} else {
				// reset wait full load value
				bt_wait_full_load.set_text("reset full load setting");
				bt_wait_full_load.set_tooltip("reset full load (set 0%)");
			}
			bt_max_load_all_stops.enable();
			bt_max_freight_weight_all_stops.enable();
			if(  schedule->at(current_stop).minimum_loading>0  ||  schedule->at(current_stop).is_wait_for_coupling() ) {
				bt_wait_load.enable();
				uint16 wait = schedule->at(current_stop).waiting_time_shift;
				bt_wait_load.pressed = wait>0;
				if(  wait>0  ) {
					lb_wait.set_color( SYSCOL_TEXT );
					numimp_wait_load.enable();
					numimp_wait_load_hms.enable();
					numimp_wait_load_divisor.enable();
					if(  schedule->at(current_stop).minimum_loading  >  100  ){
						bt_load_before_departure.enable();
					}
				} else {
					numimp_wait_load_hms.disable();
					numimp_wait_load_divisor.disable();
				}
			} else {
				numimp_wait_load_hms.disable();
				numimp_wait_load_divisor.disable();
			}

			numimp_load.set_value( schedule->at(current_stop).minimum_loading );
			numimp_wait_load.set_value( max(1, schedule->at(current_stop).waiting_time_shift) );
			numimp_spacing.set_value( schedule->at(current_stop).spacing );
			numimp_spacing_shift.set_value( schedule->at(current_stop).spacing_shift );
			numimp_delay_tolerance.set_value( schedule->at(current_stop).delay_tolerance );
			numimp_max_load.set_value(  schedule->at(current_stop).maximum_loading  );
			numimp_max_freight_weight.set_value(  schedule->at(current_stop).max_freight_weight  );
			update_labels();
		}
	}
}


void schedule_gui_t::update_labels()
{
	if(  schedule->empty()  ) {
		return;
	}
	const schedule_entry_t &entry = schedule->at( schedule->get_current_stop() );
	const uint16 divisor = world()->get_settings().get_spacing_shift_divisor();
	uint8 h, m, s;

	linear_raw_to_hms( entry.spacing_shift, divisor, h, m, s );
	numimp_spacing_shift_hms.set_value( pack_hms(h, m, s) );

	linear_raw_to_hms( entry.delay_tolerance, divisor, h, m, s );
	numimp_delay_tolerance_hms.set_value( pack_hms(h, m, s) );

	wait_raw_to_hms( entry.waiting_time_shift, h, m, s );
	numimp_wait_load_hms.set_value( pack_hms(h, m, s) );
	numimp_wait_load_divisor.set_value( linear_hms_to_raw( h, m, s, divisor ) );
}


/**
 * Mouse clicks are hereby reported to its GUI-Components
 */
bool schedule_gui_t::infowin_event(const event_t *ev)
{
	if( (ev)->ev_class == EVENT_CLICK  &&  !((ev)->ev_code==MOUSE_WHEELUP  ||  (ev)->ev_code==MOUSE_WHEELDOWN)  ) {
		// close combo box; we must do it ourselves, since the box does not receive outside events ...
		if(  !line_selector.getroffen(ev->cx, ev->cy-D_TITLEBAR_HEIGHT)  ) {
			line_selector.close_box();
		}
	}
	else if(  ev->ev_class == INFOWIN  &&  ev->ev_code == WIN_CLOSE  &&  schedule!=NULL  ) {

		stats->highlight_schedule( false );

		update_tool( false );
		schedule->cleanup();
		schedule->finish_editing();
		// now apply the changes
		if(  cnv.is_bound()  ) {
			// do not send changes if the convoi is about to be deleted
			if(  cnv->get_state() != convoi_t::SELF_DESTRUCT  ) {
				// if a line is selected
				if(  new_line.is_bound()  ) {
					// if the selected line is different to the convoi's line, apply it
					if(  new_line!=cnv->get_line()  ) {
						char id[16];
						sprintf( id, "%i,%i", new_line.get_id(), schedule->get_current_stop() );
						cnv->call_convoi_tool( 'l', id );
					}
					else {
						cbuffer_t buf;
						schedule->sprintf_schedule( buf );
						cnv->call_convoi_tool( 'g', buf );
					}
				}
				else {
					cbuffer_t buf;
					schedule->sprintf_schedule( buf );
					cnv->call_convoi_tool( 'g', buf );
				}

				if(  cnv->in_depot()  ) {
					const grund_t *const ground = welt->lookup( cnv->get_home_depot() );
					if(  ground  ) {
						const depot_t *const depot = ground->get_depot();
						if(  depot  ) {
							depot_frame_t *const frame = dynamic_cast<depot_frame_t *>( win_get_magic( (ptrdiff_t)depot ) );
							if(  frame  ) {
								frame->update_data();
							}
						}
					}
				}
			}
		}
	}
	else if(  ev->ev_class == INFOWIN  &&  (ev->ev_code == WIN_TOP  ||  ev->ev_code == WIN_OPEN)  &&  schedule!=NULL  ) {
		// just to be sure, renew the tools ...
		update_tool( true );
	}

	return gui_frame_t::infowin_event(ev);
}


bool schedule_gui_t::action_triggered( gui_action_creator_t *comp, value_t p)
{
dbg->message("schedule_gui_t::action_triggered()","comp=%p combo=%p",comp,&line_selector);
	// Always call update_tool for any actions to prevent an unexpected stat
	if(  player!=welt->get_active_player()  ) {
		// different player! no action!
		return true;
	}
	bool should_set_schedule_tool = true;
	if(comp == &bt_add) {
		mode = adding;
		bt_add.pressed = true;
		bt_insert.pressed = false;
		bt_remove.pressed = false;
		bt_make_first.pressed = false;
	}
	else if(comp == &bt_insert) {
		mode = inserting;
		bt_add.pressed = false;
		bt_insert.pressed = true;
		bt_remove.pressed = false;
		bt_make_first.pressed = false;
	}
	else if(comp == &bt_remove) {
		mode = removing;
		bt_add.pressed = false;
		bt_insert.pressed = false;
		bt_remove.pressed = true;
		bt_make_first.pressed = false;
		should_set_schedule_tool = false;
	}
	else if(comp == &bt_make_first) {
		mode = making_first;
		bt_add.pressed = false;
		bt_insert.pressed = false;
		bt_remove.pressed = false;
		bt_make_first.pressed = true;
		should_set_schedule_tool = false;
	}
	else if(comp == &bt_up) {
		if(!schedule->empty()) {
			schedule->move_entry_backward(schedule->get_current_stop());
			update_selection();
		}
	}
	else if(comp == &bt_down) {
		if(!schedule->empty()) {
			schedule->move_entry_forward(schedule->get_current_stop());
			update_selection();
		}
	}
	else if(comp == &bt_find_parent) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_try_coupling(!bt_find_parent.pressed);
			if(schedule->get_waytype()!=water_wt)
			{
				schedule->at(schedule->get_current_stop()).set_reverse_convoi_coupling(false);
			}
			update_selection();
		}
	}
	else if(comp == &bt_wait_for_child) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_wait_for_coupling(!bt_wait_for_child.pressed);
			if(schedule->get_waytype()!=water_wt){
				schedule->at(schedule->get_current_stop()).set_reverse_convoi_coupling(false);
			}
			update_selection();
		}
	}
	else if(comp == &bt_reset_coupling) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).reset_coupling();
			schedule->at(schedule->get_current_stop()).set_uncouple_child(false);
			update_selection();
		}
	}
	else if(comp == &bt_wait_for_other_convoy) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_wait_for_other_convoy(!bt_wait_for_other_convoy.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_wait_allow_convoy_depart) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_wait_allow_convoy_departure(!bt_wait_allow_convoy_depart.pressed);
			update_selection();
		}
	}
	else if(comp == &allow_depart_line_selector) {
		if(!schedule->empty()) {
			uint32 selection = p.i;
			if(  line_scrollitem_t *li = dynamic_cast<line_scrollitem_t*>(allow_depart_line_selector.get_element(selection))  ) {
				schedule->at(schedule->get_current_stop()).set_allow_depart_line(li->get_line());
			}
			else {
				schedule->at(schedule->get_current_stop()).set_allow_depart_line(linehandle_t());
				allow_depart_line_selector.set_selection(0);
			}
			update_selection();
		}
	}
	else if(comp == &bt_reverse_convoy) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_reverse_convoy(!bt_reverse_convoy.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_reverse_coupling) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_reverse_convoi_coupling(!bt_reverse_coupling.pressed);
			if(  schedule->get_waytype()!=water_wt  &&  (bt_wait_for_child.pressed || bt_find_parent.pressed)  ) {
				schedule->at(schedule->get_current_stop()).reset_coupling();
			}
			update_selection();
		}
	}
	else if(comp == &bt_drive_without_reservation) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_drive_without_reservation(!schedule->at(schedule->get_current_stop()).is_drive_without_reservation());
			update_selection();
		}
	}
	else if(comp == &bt_all_without_reservation) {
		if(!schedule->empty()) {
			for(uint8 i=0; i<schedule->get_count(); i++) {
				schedule->at(i).set_drive_without_reservation(bt_drive_without_reservation.pressed);
			}
			update_selection();
		}
	}
	else if(comp == &bt_temp_load) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_temp_load(!schedule->at(schedule->get_current_stop()).is_temp_load());
			update_selection();
		}
	}
	else if(comp == &bt_temp_unload) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_temp_unload(!schedule->at(schedule->get_current_stop()).is_temp_unload());
			update_selection();
		}
	}
	else if(comp == &bt_temp_unload_all) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_temp_unload_all(!schedule->at(schedule->get_current_stop()).is_temp_unload_all());
			update_selection();
		}
	}
	else if(comp == &numimp_load) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).minimum_loading = (uint8)p.i;
			update_selection();
		}
	}
	else if(comp == &bt_wait_full_load) {
		if (!schedule->empty()) {
			uint8 val = schedule->at(schedule->get_current_stop()).maximum_loading;
			bool reset = schedule->at(schedule->get_current_stop()).minimum_loading>0;
			schedule->at(schedule->get_current_stop()).minimum_loading = reset?0:val;
			update_selection();
		}
	}
	else if(comp == &bt_wait_load) {
		if (!schedule->empty()) {
			if( schedule->at(schedule->get_current_stop()).waiting_time_shift == 0 ) {
				schedule->at(schedule->get_current_stop()).waiting_time_shift = (uint16)numimp_wait_load.get_value();
			} else {
				schedule->at(schedule->get_current_stop()).waiting_time_shift = 0;
			}
			update_selection();
		}
	}
	else if(comp == &bt_no_go_no_users_section_start) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_no_go_no_users_section_start(!bt_no_go_no_users_section_start.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_no_go_no_users_section_end) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_no_go_no_users_section_end(!bt_no_go_no_users_section_end.pressed);
			update_selection();
		}
	}
	else if(comp == &numimp_wait_load && bt_wait_load.pressed) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).waiting_time_shift = (uint16)p.i;
			update_selection();
		}
	}
	else if(comp == &numimp_wait_load_hms && bt_wait_load.pressed) {
		if(!schedule->empty()) {
			schedule_entry_t &entry = schedule->at(schedule->get_current_stop());
			uint8 h, m, s;
			unpack_hms( (uint32)p.i, h, m, s );
			entry.waiting_time_shift = wait_hms_to_raw_monotonic( h, m, s, entry.waiting_time_shift );
			update_selection();
		}
	}
	else if(comp == &numimp_wait_load_divisor && bt_wait_load.pressed) {
		if(!schedule->empty()) {
			schedule_entry_t &entry = schedule->at(schedule->get_current_stop());
			const uint16 divisor = world()->get_settings().get_spacing_shift_divisor();
			uint8 h, m, s;
			linear_raw_to_hms( (uint16)p.i, divisor, h, m, s );
			entry.waiting_time_shift = wait_hms_to_raw_monotonic( h, m, s, entry.waiting_time_shift );
			update_selection();
		}
	}
	else if(comp == &bt_uncouple_child) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_uncouple_child(!bt_uncouple_child.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_return) {
		schedule->add_return_way();
	}
	else if(comp == &bt_show_line_route) {
		is_line_route_show = !is_line_route_show  &&  schedule->get_waytype() != air_wt;
		last_route_schedule_count = 0xFFFFFFFFu; // force a fresh request
		update_line_route_overlay();
		should_set_schedule_tool = false;
	}
	else if(comp == &line_selector) {
		uint32 selection = p.i;
		dbg->message("schedule_gui_t::action_triggered()","set_line_selection %p, %i",comp,selection);
		if(  line_scrollitem_t *li = dynamic_cast<line_scrollitem_t*>(line_selector.get_element(selection))  ) {
			new_line = li->get_line();
			stats->highlight_schedule( false );
			schedule->copy_from( new_line->get_schedule() );
			schedule->start_editing();
		}
		else {
			// remove line
			new_line = linehandle_t();
			line_selector.set_selection( 0 );
		}
	}
	else if(comp == &next_line_selector) {
		uint32 selection = p.i;
		dbg->message("schedule_gui_t::action_triggered()","set_next_line_selection %p, %i",comp,selection);
		if(  line_scrollitem_t *li = dynamic_cast<line_scrollitem_t*>(next_line_selector.get_element(selection))  ) {
			schedule->set_next_line(li->get_line());
		}
		else {
			// remove next_line
			schedule->set_next_line(linehandle_t());
			next_line_selector.set_selection(0);
		}
	}
	else if(comp == &bt_promote_to_line) {
		// update line schedule via tool!
		tool_t *tool = create_tool( TOOL_CHANGE_LINE | SIMPLE_TOOL );
		cbuffer_t buf;
		buf.printf( "c,0,%i,%ld,", (int)schedule->get_type(), (long)(intptr_t)old_schedule );
		// departure_slot_group_id will be set to the new line's own handle in TOOL_CHANGE_LINE 'c' handler
		schedule->set_departure_slot_group_id(linehandle_t());
		schedule->sprintf_schedule( buf );
		tool->set_default_param(buf);
		welt->set_tool( tool, player );
		// since init always returns false, it is safe to delete immediately
		delete tool;
	}
	else if (comp == stats) {
		// click on one of the schedule entries
		const int line = p.i;

		if(  line >= 0 && line < schedule->get_count()  ) {
			schedule->set_current_stop( line );
			if(  mode == removing  ) {
				// if next_line.is_bound(), the last entry is dummy entry for calculating route.
				if(  !schedule->get_next_line().is_bound() || line < schedule->get_count()-1  ) {
					stats->highlight_schedule( false );
					schedule->remove();
				}
			}
			else if(  mode == making_first  ) {
				// Keep a next-line dummy entry at the end while rotating all real entries.
				const uint8 entry_count = schedule->get_count() - (schedule->get_next_line().is_bound() ? 1 : 0);
				if(  line < entry_count  ) {
					stats->highlight_schedule( false );
					for(  int rotation=0;  rotation<line;  rotation++  ) {
						for(  uint8 entry=1;  entry<entry_count;  entry++  ) {
							schedule->move_entry_backward(entry);
						}
					}
					mode = adding;
					bt_add.pressed = true;
					bt_make_first.pressed = false;
				}
			}
			update_selection();
		}
	}
	else if(comp == &bt_extract_schedule_settings) {
		extract_schedule_settings(!bt_tmp_schedule.is_visible());
		// reload window
		reset_min_windowsize();
	}
	else if(comp == &bt_extract_loading_settings) {
		extract_loading_settings(!bt_no_load.is_visible());
		// reload window
		reset_min_windowsize();
	}
	else if(comp == &bt_extract_driving_settings) {
		extract_driving_settings(!bt_wait_for_time.is_visible());
		// reload window
		reset_min_windowsize();
	}
	else if(comp == &bt_no_load) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_no_load(!bt_no_load.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_no_unload) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_no_unload(!bt_no_unload.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_unload_all) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_unload_all(!bt_unload_all.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_tmp_schedule) {
		schedule->set_temporary(!bt_tmp_schedule.pressed);
		bt_tmp_schedule.pressed = schedule->is_temporary();
	}
	else if(comp == &bt_no_use_electric) {
		schedule->set_no_use_electric(!bt_no_use_electric.pressed);
		bt_no_use_electric.pressed = schedule->is_no_use_electric();
	}
	else if(comp == &bt_reverse_default) {
		schedule->set_reverse_default(!bt_reverse_default.pressed);
		bt_reverse_default.pressed = schedule->is_reverse_default();
	}
	else if(comp == &bt_wait_for_time) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_wait_for_time(!bt_wait_for_time.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_wait_coupling_done) {
		if( !schedule->empty() ) {
			schedule->at(schedule->get_current_stop()).set_wait_coupling_done(!bt_wait_coupling_done.pressed);
			bt_wait_coupling_done.pressed = schedule->at(schedule->get_current_stop()).is_wait_coupling_done();
			update_selection();
		}
	}
	else if(comp == &numimp_length_coupling_done ) {
		if( !schedule->empty() ) {
			schedule->at(schedule->get_current_stop()).set_length_coupling_done((uint16)p.i);
			update_selection();
		}
	}
	else if(comp == &numimp_spacing) {
		if (!schedule->empty()) {
			if(  schedule->is_same_dep_time()  ) {
				schedule->set_spacing_for_all((uint16)p.i);
			} else {
				schedule->at(schedule->get_current_stop()).spacing = (uint16)p.i;
			}
			update_selection();
		}
	}
	else if(comp == &numimp_spacing_shift) {
		if (!schedule->empty()) {
			if(  schedule->is_same_dep_time()  ) {
				schedule->set_spacing_shift_for_all((uint16)p.i);
			} else {
				schedule->at(schedule->get_current_stop()).spacing_shift = (uint16)p.i;
			}
			update_selection();
		}
	}
	else if(comp == &numimp_spacing_shift_hms) {
		if (!schedule->empty()) {
			const uint16 divisor = world()->get_settings().get_spacing_shift_divisor();
			uint8 h, m, s;
			unpack_hms( (uint32)p.i, h, m, s );
			const uint16 raw = linear_hms_to_raw_monotonic( h, m, s, divisor, schedule->at(schedule->get_current_stop()).spacing_shift );
			if(  schedule->is_same_dep_time()  ) {
				schedule->set_spacing_shift_for_all(raw);
			} else {
				schedule->at(schedule->get_current_stop()).spacing_shift = raw;
			}
			update_selection();
		}
	}
	else if(comp == &numimp_delay_tolerance) {
		if (!schedule->empty()) {
			if(  schedule->is_same_dep_time()  ) {
				schedule->set_delay_tolerance_for_all((uint16)p.i);
			} else {
				schedule->at(schedule->get_current_stop()).delay_tolerance = (uint16)p.i;
			}
			update_selection();
		}
	}
	else if(comp == &numimp_delay_tolerance_hms) {
		if (!schedule->empty()) {
			const uint16 divisor = world()->get_settings().get_spacing_shift_divisor();
			uint8 h, m, s;
			unpack_hms( (uint32)p.i, h, m, s );
			const uint16 raw = linear_hms_to_raw_monotonic( h, m, s, divisor, schedule->at(schedule->get_current_stop()).delay_tolerance );
			if(  schedule->is_same_dep_time()  ) {
				schedule->set_delay_tolerance_for_all(raw);
			} else {
				schedule->at(schedule->get_current_stop()).delay_tolerance = raw;
			}
			update_selection();
		}
	}
	else if(comp == &numimp_max_load) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).maximum_loading = (uint8)p.i;
			update_selection();
		}
	}
	else if(comp == &bt_max_load_all_stops) {
		if(!schedule->empty()) {
			uint8 const accept_value = schedule->at(schedule->get_current_stop()).maximum_loading;
			for(uint8 i=0; i<schedule->get_count(); i++) {
				schedule->at(i).maximum_loading = accept_value;
			}
			update_selection();
		}
	} 
	else if(comp == &numimp_max_freight_weight) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).max_freight_weight = (uint16)p.i;
			update_selection();
		}
	}
	else if(comp == &bt_max_freight_weight_all_stops) {
		if(!schedule->empty()) {
			uint16 const accept_value = schedule->at(schedule->get_current_stop()).max_freight_weight;
			for(uint8 i=0; i<schedule->get_count(); i++) {
				schedule->at(i).max_freight_weight = accept_value;
			}
			update_selection();
		}
	}
	else if(comp == &bt_load_before_departure) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_load_before_departure(bt_load_before_departure.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_same_dep_time) {
		schedule->set_same_dep_time(!schedule->is_same_dep_time());
		bt_same_dep_time.pressed = schedule->is_same_dep_time();
	}
	else if(comp == &bt_full_load_acceleration) {
		schedule->set_full_load_acceleration(!schedule->is_full_load_acceleration());
		bt_full_load_acceleration.pressed = schedule->is_full_load_acceleration();
	}
	else if(comp == &numimp_max_speed) {
		schedule->set_max_speed((uint16)p.i);
	}
	else if(comp == &bt_max_speed_kmh_of_convoi) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_overwrite_max_speed_kmh_of_convoi(!bt_max_speed_kmh_of_convoi.pressed);
			update_selection();
		}
	}
	else if(comp == &numimp_max_speed_kmh_of_convoi) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).max_speed_kmh_of_convoi = (uint16)p.i;
			update_selection();
		}
	}
	else if(comp == &bt_balance_speed_kmh_of_convoi) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_overwrite_balance_speed_kmh_of_convoi(!bt_balance_speed_kmh_of_convoi.pressed);
			update_selection();
		}
	}
	else if(comp == &numimp_balance_speed_kmh_of_convoi) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).balance_speed_kmh_of_convoi = (uint16)p.i;
			update_selection();
		}
	}
	else if(comp == &numimp_tbgr_waiting_time) {
		schedule->set_additional_base_waiting_time((uint32)p.i);
	}
	else if(comp == &bt_transfer_interval) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_transfer_interval(!bt_transfer_interval.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_full_load_time) {
		schedule->set_full_load_time(!schedule->is_full_load_time());
		bt_full_load_time.pressed = schedule->is_full_load_time();
	}
	else if(comp == &bt_vertical_take_off_landing) {
		schedule->set_vertical_take_off_landing(!schedule->is_vertical_take_off_landing());
		bt_vertical_take_off_landing.pressed = schedule->is_vertical_take_off_landing();
	}
	else if(comp == &bt_single_freight_destination) {
		schedule->set_single_freight_destination(!schedule->is_single_freight_destination());
		bt_single_freight_destination.pressed = schedule->is_single_freight_destination();
	}
	else if (comp == &bt_revert) {
		// revert changes and tell listener

		if ( *schedule_filter ){
			schedule_filter[0] = 0;
			init_line_selector();
			strcpy(old_schedule_filter,schedule_filter);
		}

		if (schedule) {
			stats->highlight_schedule(false);
			delete schedule;
			schedule = NULL;
		}
		schedule = old_schedule->copy();
		stats->schedule = schedule;
		init_departure_slot_group_selector();
		stats->update_schedule();
		update_selection();
	}
	else if(comp == &bt_no_overtake) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_no_overtake(bt_no_overtake.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_start_shipped) {
		if (!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_start_shipped(bt_start_shipped.pressed);
			update_selection();
		}
	}
	else if(comp == &bt_pass_stop) {
		if(!schedule->empty()) {
			schedule->at(schedule->get_current_stop()).set_pass_stop(!schedule->at(schedule->get_current_stop()).is_pass_stop());
			update_selection();
		}
	}
	else if(  comp == &name_filter_input  ) {
		if(  strcmp(old_schedule_filter,schedule_filter)  ) {
			init_line_selector();
			init_next_line_selector();
			init_departure_slot_group_selector();
			strcpy(old_schedule_filter,schedule_filter);
		}
	}
	else if(comp == &departure_slot_group_selector) {
		uint32 selection = p.i;
		if(  line_scrollitem_t *li = dynamic_cast<line_scrollitem_t*>(departure_slot_group_selector.get_element(selection))  ) {
			schedule->set_departure_slot_group_id(li->get_line()->get_schedule()->get_departure_slot_group_id());
		}
		else {
			// "<new departure slot group>": revert to own line's handle
			schedule->set_departure_slot_group_id(old_line);
		}
	}
	// recheck lines
	if(  cnv.is_bound()  ) {
		init_line_selector();
	}
	init_next_line_selector();
	update_tool( should_set_schedule_tool );
	return true;
}


void schedule_gui_t::init_line_selector()
{
	line_selector.clear_elements();
	int selection = 0;
	vector_tpl<linehandle_t> lines;

	player->simlinemgmt.get_lines(schedule->get_type(), &lines);

	// keep assignment with identical schedules
	if(  new_line.is_bound()  &&  !schedule->matches( welt, new_line->get_schedule() )  ) {
		if(  old_line.is_bound()  &&  schedule->matches( welt, old_line->get_schedule() )  ) {
			new_line = old_line;
		}
		else {
			new_line = linehandle_t();
		}
	}
	int offset = 0;
	selection = 0;
	offset = 1;
	line_selector.new_component<gui_scrolled_list_t::const_text_scrollitem_t>( translator::translate("<no line>"), SYSCOL_TEXT ) ;

	FOR(  vector_tpl<linehandle_t>, const line,  lines  ) {
		if(  !*schedule_filter  ||  utf8caseutf8(line->get_name(), schedule_filter)  ||  (new_line.is_bound() && new_line==line)  ) {
			if(  env_t::show_line_colors  ) {
				line_selector.new_component<line_color_line_scroll_item_t>(line);
			}
			else {
				line_selector.new_component<line_scrollitem_t>(line);
			}
		}
		if(  !new_line.is_bound()  ) {
			if(  schedule->matches( welt, line->get_schedule() )  ) {
				selection = line_selector.count_elements()-1;
				new_line = line;
			}
		}
		else if(  new_line == line  ) {
			selection = line_selector.count_elements()-1;
		}
	}

	line_selector.set_selection( selection );
	line_scrollitem_t::sort_mode = line_scrollitem_t::SORT_BY_NAME;
	line_selector.sort( offset );
	old_line_count = player->simlinemgmt.get_line_count();
	last_schedule_count = schedule->get_count();
}


void schedule_gui_t::init_next_line_selector()
{
	next_line_selector.clear_elements();
	uint16 selection = 0;
	vector_tpl<linehandle_t> lines;

	player->simlinemgmt.get_lines(schedule->get_type(), &lines);

	// keep assignment with identical schedules
	if(  schedule->get_next_line().is_bound()  ) {
		if(  !schedule->is_next_line_valid()  ) {
			schedule->set_next_line(linehandle_t());
		}
	}
	int offset = 0;
	selection = 0;
	offset = 1;
	next_line_selector.new_component<gui_scrolled_list_t::const_text_scrollitem_t>( translator::translate("<no line>"), SYSCOL_TEXT ) ;

	FOR(  vector_tpl<linehandle_t>, const line,  lines  ) {
		if(  !*schedule_filter  ||  utf8caseutf8(line->get_name(), schedule_filter)  ) {
			next_line_selector.new_component<non_color_line_scroll_item_t>(line);
		}
		if(  schedule->get_next_line() == line  ) {
			selection = next_line_selector.count_elements()-1;
		}
	}

	next_line_selector.set_selection( selection );
	line_scrollitem_t::sort_mode = line_scrollitem_t::SORT_BY_NAME;
	next_line_selector.sort( offset );
	old_line_count = player->simlinemgmt.get_line_count();
	last_schedule_count = schedule->get_count();
}

void schedule_gui_t::init_allow_depart_line_selector()
{
	if(  schedule->empty()  ) {
		return;
	}
	allow_depart_line_selector.clear_elements();
	uint16 selection = 0;

	const uint8 current_stop = schedule->get_current_stop();
	const linehandle_t allow_depart_line = schedule->at(current_stop).get_allow_depart_line();

	int offset = 1;
	allow_depart_line_selector.new_component<gui_scrolled_list_t::const_text_scrollitem_t>( translator::translate("Select Line Allow Departure"), SYSCOL_TEXT ) ;

	halthandle_t h = haltestelle_t::get_stoppable_halt(schedule->at(current_stop).pos, player, schedule->get_waytype()==tram_wt?track_wt:schedule->get_waytype());
	
	if(  h.is_bound()  ) 
	{
		vector_tpl<linehandle_t> lines = h->registered_lines;
		FOR(  vector_tpl<linehandle_t>, const line,  lines  ) {
			// only show leader lines (lines that are their own departure slot group)
			if(  line->get_schedule()->get_departure_slot_group_id() != line  ) {
				continue;
			}
			if(!*schedule_filter  ||  utf8caseutf8(line->get_name(), schedule_filter)  ||  schedule->get_departure_slot_group_id() == line) {
				allow_depart_line_selector.new_component<company_color_line_scroll_item_t>(line);
			}
			if(  allow_depart_line==line->get_schedule()->get_departure_slot_group_id()  &&  selection==0  ) {
				selection = allow_depart_line_selector.count_elements()-1;
			}
		}
	}

	allow_depart_line_selector.set_selection( selection );
	line_scrollitem_t::sort_mode = line_scrollitem_t::SORT_BY_NAME;
	allow_depart_line_selector.sort( offset );
}


void schedule_gui_t::init_departure_slot_group_selector()
{
	departure_slot_group_selector.clear_elements();

	departure_slot_group_selector.new_component<gui_scrolled_list_t::const_text_scrollitem_t>( translator::translate("<new departure slot group>"), SYSCOL_TEXT ) ;

	// When there are other lines whose departure_slot_group_id is same as this schedule,
	// select the line which matches first.
	// Otherwise, select the line of this schedule.
	uint32 this_schedule_index = 0;
	uint32 selection = 0;

	for(uint8 player_id = 0; player_id < MAX_PLAYER_COUNT; player_id++) {
		const player_t* player = world()->get_player(player_id);
		if(  !player  ) {
			continue;
		}
		vector_tpl<linehandle_t> lines;
		player->simlinemgmt.get_lines(schedule->get_type(), &lines);
		if(schedule->get_type()==schedule_t::train_schedule) {
			vector_tpl<linehandle_t> tram_lines;
			player->simlinemgmt.get_lines(schedule_t::tram_schedule, &tram_lines);
			FOR(  vector_tpl<linehandle_t>, tram_line, tram_lines  ) {
				lines.append(tram_line);
			}
		}
		if(schedule->get_type()==schedule_t::tram_schedule) {
			vector_tpl<linehandle_t> track_lines;
			player->simlinemgmt.get_lines(schedule_t::train_schedule, &track_lines);
			FOR(  vector_tpl<linehandle_t>, track_line, track_lines  ) {
				lines.append(track_line);
			}
		}
		FOR(  vector_tpl<linehandle_t>, const line,  lines  ) {
			// only show leader lines (lines that are their own departure slot group)
			if(  line->get_schedule()->get_departure_slot_group_id() != line  ) {
				continue;
			}
			if(!*schedule_filter  ||  utf8caseutf8(line->get_name(), schedule_filter)  ||  schedule->get_departure_slot_group_id() == line) {
				if(  player == this->player &&  schedule->matches(world(), line->get_schedule())  ) {
					this_schedule_index = departure_slot_group_selector.count_elements();
				}
				if(  line->get_schedule()->get_departure_slot_group_id()==schedule->get_departure_slot_group_id()  &&  selection==0  ) {
					selection = departure_slot_group_selector.count_elements();
				}
				departure_slot_group_selector.new_component<company_color_line_scroll_item_t>(line);
			}
		}
	}

	if(  selection==0  ) {
		selection = this_schedule_index;
	}
	departure_slot_group_selector.set_selection( selection );
	// line_scrollitem_t::sort_mode = line_scrollitem_t::SORT_BY_NAME;
	// departure_slot_group_selector.sort( offset );
}

void schedule_gui_t::hide_line_route_overlay(void *win)
{
	schedule_gui_t *sg = static_cast<schedule_gui_t *>(win);
	sg->is_line_route_show = false;
	sg->route_overlay.hide();
	sg->bt_show_line_route.pressed = false;
}


convoihandle_t schedule_gui_t::get_route_reference_convoi() const
{
	if(  cnv.is_bound()  ) {
		return cnv;
	}
	if(  new_line.is_bound()  &&  new_line->count_convoys() > 0  ) {
		return new_line->get_convoy( 0 );
	}
	return convoihandle_t();
}


void schedule_gui_t::update_line_route_overlay()
{
	const bool air = schedule->get_waytype() == air_wt;
	bt_show_line_route.enable( !air );
	bt_show_line_route.pressed = is_line_route_show && !air;
	if(  air  ) {
		is_line_route_show = false;
	}
	if(  !is_line_route_show  ) {
		if(  route_overlay.is_shown()  ) {
			route_overlay.hide();
		}
		last_route_schedule_count = 0xFFFFFFFFu;
		return;
	}

	// only (re)issue the request when first shown or when the schedule changed,
	// otherwise every frame would wipe the pending result before step() runs
	if(  route_overlay.is_shown()  &&  schedule->get_count() == last_route_schedule_count  ) {
		return;
	}
	last_route_schedule_count = schedule->get_count();

	// derive the driving speed and catenary need from a convoy running this
	// schedule, if there is one; otherwise fall back to a plain estimate
	uint16 speed_kmh = 60;
	bool   electric  = false;
	convoihandle_t ref = get_route_reference_convoi();
	if(  ref.is_bound()  ) {
		speed_kmh = (uint16)speed_to_kmh( ref->get_min_top_speed() );
		electric  = ref->get_use_electric();
	}
	route_overlay.show( schedule, player, speed_kmh, electric, this, &schedule_gui_t::hide_line_route_overlay );
}


void schedule_gui_t::update_route_time_label()
{
	lb_route_time.buf().clear();
	if(  is_line_route_show  ) {
		convoihandle_t ref = get_route_reference_convoi();
		if(  !route_overlay.route_ready()  ||  !ref.is_bound()  ) {
			lb_route_time.set_color( SYSCOL_TEXT );
			lb_route_time.buf().append( "..." );
		}
		else if(  !welt->is_schedule_route_complete()  ) {
			lb_route_time.set_color( SYSCOL_TEXT_STRONG );
			lb_route_time.buf().append( translator::translate("NO ROUTE!") );
		}
		else if(  welt->get_schedule_route().empty()  ) {
			lb_route_time.set_color( SYSCOL_TEXT );
			lb_route_time.buf().append( "..." );
		}
		else {
			lb_route_time.set_color( SYSCOL_TEXT );
			const uint32 ticks = convoi_t::calc_ticks_until_arrival( ref, &welt->get_schedule_route(), true );
			lb_route_time.buf().printf( "%s: %s, %u %s", translator::translate("Route time"), format_route_time_hours( ticks ), welt->get_schedule_route_count(), translator::translate("tiles") );
		}
	}
	lb_route_time.update();
}


void schedule_gui_t::draw(scr_coord pos, scr_size size)
{
	// the schedule may be replaced (revert, line selection)
	bt_vertical_take_off_landing.pressed = schedule->is_vertical_take_off_landing();
	update_line_route_overlay();
	route_overlay.poll();
	update_route_time_label();

	if(  player->simlinemgmt.get_line_count()!=old_line_count  ||  last_schedule_count!=schedule->get_count()  ) {
		// lines added or deleted
		init_line_selector();
		last_schedule_count = schedule->get_count();
	}

	// after loading in network games, the schedule might still being updated
	if(  cnv.is_bound()  &&  cnv->get_state()==convoi_t::EDIT_SCHEDULE  &&  schedule->is_editing_finished()  ) {
		assert( convoi_t::EDIT_SCHEDULE==1 ); // convoi_t::EDIT_SCHEDULE is 1
		schedule->start_editing();
		cnv->call_convoi_tool( 's', "1" );
	}

	// always dirty, to cater for shortening of halt names and change of selections
	set_dirty();
	gui_frame_t::draw(pos,size);
}


/**
 * Set window size and adjust component sizes and/or positions accordingly
 */
void schedule_gui_t::set_windowsize(scr_size size)
{
	gui_frame_t::set_windowsize(size);
	// make scrolly take all of space
	scrolly.set_size( scr_size(scrolly.get_size().w, get_client_windowsize().h - scrolly.get_pos().y - D_MARGIN_BOTTOM));

}


void schedule_gui_t::map_rotate90( sint16 y_size)
{
	schedule->rotate90(y_size);
}


void schedule_gui_t::rdwr(loadsave_t *file)
{
	// this handles only schedules of bound convois
	// lines are handled by line_management_gui_t

	// window size
	scr_size size = get_windowsize();
	size.rdwr( file );

	// convoy data
	convoi_t::rdwr_convoihandle_t(file, cnv);

	// save edited schedule
	if(  file->is_loading()  ) {
		// dummy types
		schedule = new truck_schedule_t();
	}
	schedule->rdwr(file);

	if(  file->is_loading()  ) {
		if(  cnv.is_bound() ) {

			schedule_t *save_schedule = schedule->copy();

			init(cnv->get_schedule(), cnv->get_owner(), cnv);
			// init replaced schedule, restore
			schedule->copy_from(save_schedule);
			delete save_schedule;

			set_windowsize(size);

			// draw will init editing phase again, has to be synchronized
			cnv->get_schedule()->finish_editing();
			schedule->finish_editing();

			win_set_magic(this, (ptrdiff_t)cnv->get_schedule());
		}
		else {
			player = NULL; // prevent destructor from updating
			destroy_win( this );
			dbg->error( "schedule_gui_t::rdwr", "Could not restore schedule window for (%d)", cnv.get_id() );
		}
	}
}
void schedule_gui_t::extract_schedule_settings(bool yesno) {
	bt_extract_schedule_settings.set_typ(yesno? button_t::arrowup : button_t::arrowdown);
	bt_tmp_schedule.set_visible(yesno);
	bt_full_load_acceleration.set_visible(yesno);
	bt_full_load_time.set_visible(yesno);
	bt_single_freight_destination.set_visible(yesno);
	bt_vertical_take_off_landing.set_visible(schedule->get_waytype()==air_wt  &&  yesno);
	lb_max_speed.set_visible(yesno);
	numimp_max_speed.set_visible(yesno);
	lb_departure_slot_group.set_visible(yesno);
	departure_slot_group_selector.set_visible(yesno);
	lb_tbgr_waiting_time.set_visible(yesno);
	numimp_tbgr_waiting_time.set_visible(yesno);
	lb_next_line.set_visible(yesno);
	next_line_selector.set_visible(yesno);
	sp_schedule_settings.set_visible(yesno);
	const bool reversible_waytype = env_t::reversible_waytype(schedule->get_waytype());
	const bool show_reverse_settings = reversible_waytype && schedule->get_waytype()!=water_wt && schedule->get_waytype()!=road_wt && !welt->get_settings().is_default_reverse(); // water convoy does not reverse default!
	bt_reverse_default.set_visible(show_reverse_settings&&yesno);
	sp_schedule_reverse_settings.set_visible(show_reverse_settings&&yesno);
	const bool coupling_waytype = schedule->get_waytype()!=road_wt  &&  schedule->get_waytype()!=air_wt  &&  schedule->get_waytype()!=water_wt; // water convoy does not use electricity
	bt_no_use_electric.set_visible(coupling_waytype&&yesno);
	sp_coupling_settings.set_visible(coupling_waytype&&yesno);
}
void schedule_gui_t::extract_loading_settings(bool yesno) {
	bt_extract_loading_settings.set_typ(yesno? button_t::arrowup: button_t::arrowdown);
	bt_no_load.set_visible(yesno);
	bt_no_unload.set_visible(yesno);
	bt_unload_all.set_visible(yesno);
	bt_transfer_interval.set_visible(yesno);
	sp_load_settings.set_visible(yesno);
	lb_max_load.set_visible(yesno);
	numimp_max_load.set_visible(yesno);
	bt_max_load_all_stops.set_visible(yesno);
	lb_max_freight_weight.set_visible(yesno);
	numimp_max_freight_weight.set_visible(yesno);
	bt_max_freight_weight_all_stops.set_visible(yesno);
	bt_no_go_no_users_section_start.set_visible(yesno);
	bt_no_go_no_users_section_end.set_visible(yesno);
	bt_temp_load.set_visible(yesno);
	bt_temp_unload.set_visible(yesno);
	bt_temp_unload_all.set_visible(yesno);
}
void schedule_gui_t::extract_driving_settings(bool yesno) {
	bt_extract_driving_settings.set_typ(yesno ? button_t::arrowup : button_t::arrowdown);
	bt_wait_for_time.set_visible(yesno);
	lb_spacing.set_visible(yesno);
	lb_title1.set_visible(yesno);
	lb_title2.set_visible(yesno);
	numimp_spacing.set_visible(yesno);
	numimp_spacing_shift.set_visible(yesno);
	numimp_spacing_shift_hms.set_visible(yesno);
	numimp_delay_tolerance.set_visible(yesno);
	numimp_delay_tolerance_hms.set_visible(yesno);
	bt_same_dep_time.set_visible(yesno);
	bt_load_before_departure.set_visible(yesno);
	bt_max_speed_kmh_of_convoi.set_visible(yesno);
	numimp_max_speed_kmh_of_convoi.set_visible(yesno);
	bt_balance_speed_kmh_of_convoi.set_visible(yesno);
	numimp_balance_speed_kmh_of_convoi.set_visible(yesno);
	sp_departure_settings.set_visible(yesno);
	bt_pass_stop.set_visible(yesno);
	bt_wait_for_other_convoy.set_visible(yesno);
	allow_depart_line_selector.set_visible(yesno);
	bt_wait_allow_convoy_depart.set_visible(yesno);

	const bool coupling_waytype = schedule->get_waytype()!=air_wt;
	const bool reversible_waytype = env_t::reversible_waytype(schedule->get_waytype());
	const bool track_waytype = schedule->get_waytype()!=road_wt && schedule->get_waytype()!=water_wt && schedule->get_waytype()!=air_wt;
	bt_wait_for_child.set_visible(coupling_waytype  &&  yesno);
	bt_find_parent.set_visible(coupling_waytype  &&  yesno);
	bt_reset_coupling.set_visible(coupling_waytype && yesno);
	bt_reverse_convoy.set_visible(reversible_waytype  &&  yesno);
	bt_reverse_coupling.set_visible(coupling_waytype  &&  yesno);
	sp_reverse_settings.set_visible(reversible_waytype && yesno);
	bt_wait_coupling_done.set_visible(coupling_waytype && yesno);
	bt_uncouple_child.set_visible(coupling_waytype && yesno);
	lb_length_coupling_done.set_visible(coupling_waytype && yesno);
	numimp_length_coupling_done.set_visible(coupling_waytype && yesno);
	sp_coupling_settings.set_visible(coupling_waytype && yesno);
	bt_no_overtake.set_visible(schedule->get_waytype()==road_wt && yesno); // only for road vehicle
	sp_road_settings.set_visible(schedule->get_waytype()==road_wt && yesno);
	bt_drive_without_reservation.set_visible(track_waytype && yesno);
	bt_all_without_reservation.set_visible(track_waytype && yesno);

	// Convoy shipping needs no carrier-side flag: carrying is decided by the ship's capacity
	// and its schedule. Only the carried side declares itself, and only where this pakset
	// actually defines a shipping good, so the option never appears where it cannot work.
	const bool is_shippable_waytype = schedule->get_waytype()!=air_wt
		&&  goods_manager_t::get_shipping_goods(schedule->get_waytype())!=NULL;
	bt_start_shipped.set_visible(is_shippable_waytype && yesno);
}
