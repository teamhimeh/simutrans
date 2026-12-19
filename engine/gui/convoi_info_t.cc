/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include <stdio.h>

#include "convoi_info_t.h"
#include "../../src/graphics3d/sim3d.h"

#include "../vehicle/simvehicle.h"
#include "../simcolor.h"
#include "../display/viewport.h"
#include "../simworld.h"
#include "../simmenu.h"
#include "simwin.h"
#include "player_frame_t.h"

#include "../dataobj/schedule.h"
#include "../dataobj/translator.h"
#include "../dataobj/environment.h"
#include "../dataobj/loadsave.h"
#include "../simconvoi.h"
#include "../simline.h"

#include "../player/simplay.h"

#include "../utils/simstring.h"
#include "convoi_detail_t.h"
#include "convoi_stops_list_t.h"
#include "depot_picker.h"
#include "route_display.h"
#include "minimap.h"

#define CHART_HEIGHT (100)

static const char cost_type[convoi_t::MAX_CONVOI_COST][64] =
{
	"Free Capacity", "Transported", "Revenue", "Operation", "Profit", "Distance", "Maxspeed", "Way toll", "Freight ton-kilo", "Distance (m)"
};

static const uint8 cost_type_color[convoi_t::MAX_CONVOI_COST] =
{
	COL_FREE_CAPACITY,
	COL_TRANSPORTED,
	COL_REVENUE,
	COL_OPERATION,
	COL_PROFIT,
	COL_DISTANCE,
	COL_MAXSPEED,
	COL_TOLL,
	COL_TONKILO,
	COL_DISTANCE
};

static const bool cost_type_money[convoi_t::MAX_CONVOI_COST] =
{
	false, false, true, true, true, false, false, true, false, false
};



bool convoi_info_t::route_search_in_progress=false;

/**
 * This variable defines by which column the table is sorted
 * Values: 0 = destination
 *                 1 = via
 *                 2 = via_amount
 *                 3 = amount
 */
const char *convoi_info_t::sort_text[SORT_MODES] = {
	"Zielort",
	"via",
	"via Menge",
	"Menge"
};



convoi_info_t::convoi_info_t(convoihandle_t cnv) :
	gui_frame_t(""),
	text(&freight_info),
	view(scr_size(max(64, get_base_tile_raster_width()), max(56, (get_base_tile_raster_width() * 7) / 8))),
	scroll_freight(&container_freight, true, true),
	scroll_stops_list(&container_stops, true, true)
{
	if (cnv.is_bound()) {
		init(cnv);
	}
}

void convoi_info_t::init(convoihandle_t cnv)
{
	this->cnv = cnv;
	this->mean_convoi_speed = speed_to_kmh(cnv->get_akt_speed()*4);
	this->max_convoi_speed = speed_to_kmh(cnv->get_min_top_speed()*4);
	gui_frame_t::set_name(cnv->get_name());
	gui_frame_t::set_owner(cnv->get_owner());

	set_table_layout(1,0);

	input.add_listener(this);
	reset_cnv_name();
	add_component(&input);

	// top part: speedbars, view, buttons
	add_table(2,0)->set_alignment(ALIGN_TOP);
	{
		container_top = add_table(1,0);
		{
			add_table(2,1);
			add_component(&speed_label);
			add_component(&speed_bar);
			end_table();
			add_table(3,1);
			new_component<gui_label_t>("Gewinn");
			profit_label.set_align(gui_label_t::left);
			add_component(&profit_label);
			add_component(&running_cost_label);
			end_table();
			add_table(2,1);
			add_component(&weight_label);
			add_component(&filled_bar);
			end_table();
			add_table(2,1);
			add_component(&target_label);
			add_component(&route_bar);
			end_table();

			add_component(&container_line);
			container_line.set_table_layout(4,1);
			container_line.add_component(&line_button);
			container_line.new_component<gui_label_t>("Serves Line:");
			container_line.add_component(&line_label);
			container_line.add_component(&bt_promote_to_line);
			// goto line button
			line_button.init( button_t::posbutton, NULL, scr_coord(D_MARGIN_LEFT, D_MARGIN_TOP + D_BUTTON_HEIGHT + D_V_SPACE + LINESPACE*4 ) );
			line_button.set_targetpos3d( koord3d::invalid );
			line_button.add_listener( this );
			bt_promote_to_line.init( button_t::roundbox, "promote to line");
			bt_promote_to_line.set_tooltip("Create a new line based on this schedule");
			bt_promote_to_line.add_listener(this);
			line_bound = false;
		}
		end_table();

		add_table(1,0)->set_alignment(ALIGN_TOP);//  |  ALIGN_CENTER_H);
		{
			add_component(&view);
			view.set_obj(cnv->front());

			if (!env_t::classic_2d) {
				first_person_button.init(button_t::roundbox_state | button_t::flexible, "First person");
				first_person_button.set_tooltip("Follow from the driver's seat. Click again for the exterior view. (F5)");
				first_person_button.add_listener(this);
				first_person_button.set_visible(sim3d::active());
				add_component(&first_person_button);
			}
		}
		end_table();
	}
	end_table();

	add_table(4,2)->set_force_equal_columns(true);
	{
		// this convoi doesn't belong to an AI
		button.init(button_t::roundbox | button_t::flexible, "Fahrplan");
		button.set_tooltip("Alters a schedule.");
		button.add_listener(this);
		add_component(&button);

		go_home_button.init(button_t::roundbox | button_t::flexible, "go home");
		go_home_button.set_tooltip("Sends the convoi to the nearest depot. Ctrl+click to choose depot.");
		go_home_button.add_listener(this);
		add_component(&go_home_button);

		no_load_button.init(button_t::roundbox | button_t::flexible, "no load");
		no_load_button.set_tooltip("No goods are loaded onto this convoi.");
		no_load_button.add_listener(this);
		add_component(&no_load_button);

		follow_button.init(button_t::roundbox_state | button_t::flexible, "follow me");
		follow_button.set_tooltip("Follow the convoi on the map.");
		follow_button.add_listener(this);
		add_component(&follow_button);

		set_recovery_button.init(button_t::roundbox | button_t::flexible, "recovery");
		set_recovery_button.set_tooltip("Recovery operation will be carried out.");
		set_recovery_button.add_listener(this);
		add_component(&set_recovery_button);

		next_stop_button.init(button_t::roundbox | button_t::flexible, "next stop");
		next_stop_button.set_tooltip("Go to the next station.");
		next_stop_button.add_listener(this);
		add_component(&next_stop_button);		
		
		reversed_button.init(button_t::roundbox | button_t::flexible, "Reverse");
		reversed_button.set_tooltip("reverse the convoy's direction.");
		reversed_button.add_listener(this);
		add_component(&reversed_button);

		route_show_button.init(button_t::roundbox | button_t::flexible, "show route");
		route_show_button.set_tooltip("show route of this convoy.");
		route_show_button.add_listener(this);
		is_route_show=false;
		add_component(&route_show_button);
	}
	end_table();

	// tab panel: connections, chart panels, details
	add_component(&switch_mode);
	switch_mode.add_tab(&scroll_freight, translator::translate("Freight"));

	container_freight.set_table_layout(1,0);
	container_freight.add_table(2,1);
	{
		container_freight.new_component<gui_label_t>("loaded passenger/freight");

		sort_button.init(button_t::roundbox, sort_text[env_t::default_sortmode]);
		sort_button.set_tooltip("Sort by");
		sort_button.add_listener(this);
		container_freight.add_component(&sort_button);
	}
	container_freight.end_table();
	container_freight.add_component(&container_shipping);
	container_shipping.set_table_layout(2,0);
	container_shipping.set_visible(false);
	shipping_cnvs.clear();
	shipping_buttons.clear();
	update_shipping_buttons();
	container_freight.add_component(&text);

	switch_mode.add_tab(&container_stats, translator::translate("Chart"));

	container_stats.set_table_layout(1,0);

	chart.set_dimension(12, 10000);
	chart.set_background(SYSCOL_CHART_BACKGROUND);
	chart.set_min_size(scr_size(0, CHART_HEIGHT));
	container_stats.add_component(&chart);

	container_stats.add_table(4,3)->set_force_equal_columns(true);

	for (int cost = 0; cost<convoi_t::MAX_CONVOI_COST; cost++) {
		uint16 curve = chart.add_curve( color_idx_to_rgb(cost_type_color[cost]), cnv->get_finance_history(), convoi_t::MAX_CONVOI_COST, cost, MAX_MONTHS, cost_type_money[cost], false, true, cost_type_money[cost]*2 );

		button_t *b = container_stats.new_component<button_t>();
		b->init(button_t::box_state_automatic  | button_t::flexible, cost_type[cost]);
		b->background_color = color_idx_to_rgb(cost_type_color[cost]);
		b->pressed = false;

		button_to_chart.append(b, &chart, curve);
	}
	container_stats.end_table();

	cnv->set_sortby( env_t::default_sortmode );

	// convoy details in tab
	switch_mode.add_tab(&container_details, translator::translate("Vehicle details"));
	container_details.set_table_layout(1,0);
	details = container_details.new_component<convoi_detail_t>(cnv);
	
	// convoy stops list in tab
	switch_mode.add_tab(&scroll_stops_list, translator::translate("Stops"));
	container_stops.set_table_layout(1,0);
	stops_list = container_stops.new_component<convoi_stops_list_t>(cnv);
	stops_list->add_listener(this);

	// line memo in tab
	switch_mode.add_tab(&container_line_memo, translator::translate("line memo"));
	container_line_memo.set_table_layout(1,0);
	memo_area = container_line_memo.new_component<gui_fixedwidth_textarea_t>(&buf_line_memo,container_top->get_size().w);
	

	// indicator bars
	filled_bar.add_color_value(&cnv->get_loading_limit(), color_idx_to_rgb(COL_YELLOW));
	filled_bar.add_color_value(&cnv->get_loading_level(), color_idx_to_rgb(COL_GREEN));

	speed_bar.set_base(max_convoi_speed);
	speed_bar.set_vertical(false);
	speed_bar.add_color_value(&mean_convoi_speed, color_idx_to_rgb(COL_GREEN));

	// we update this ourself!
	route_bar.init(&cnv_route_index, 0);
	if( cnv->get_vehicle_count()>0  &&  dynamic_cast<rail_vehicle_t *>(cnv->front()) ) {
		// only for trains etc.
		route_bar.set_reservation( &next_reservation_index );
	}
	route_bar.set_height(9);

	update_labels();

	reset_min_windowsize();
	set_windowsize(get_min_windowsize());
	set_resizemode(diagonal_resize);
}


// only handle a pending renaming ...
convoi_info_t::~convoi_info_t()
{
	button_to_chart.clear();
	show_route(false);
	buf_line_memo.clear();
	// rename if necessary
	rename_cnv();
}


void convoi_info_t::update_labels()
{
	switch (cnv->get_state())
	{
		case convoi_t::DRIVING:
			route_bar.set_state(0);
			break;
		case convoi_t::WAITING_FOR_CLEARANCE_ONE_MONTH:
		case convoi_t::WAITING_FOR_CLEARANCE_TWO_MONTHS:
		case convoi_t::CAN_START_ONE_MONTH:
		case convoi_t::CAN_START_TWO_MONTHS:
			route_bar.set_state(2);
			break;
		case convoi_t::NO_ROUTE:
			route_bar.set_state(3);
			break;
		default:
			route_bar.set_state(1);
			break;
	}
	// use median speed to avoid flickering
	mean_convoi_speed += speed_to_kmh(cnv->get_akt_speed()*4);
	mean_convoi_speed /= 2;
	speed_label.buf().printf( translator::translate("%i km/h (max. %ikm/h)"), (mean_convoi_speed+3)/4, speed_to_kmh(cnv->get_min_top_speed()) );
	speed_label.update();

	profit_label.append_money(cnv->get_jahresgewinn()/100.0);
	profit_label.update();

	running_cost_label.buf().append("(");
	running_cost_label.append_money(cnv->get_running_cost_scaled()/100.0);
	running_cost_label.buf().append("/km)");
	running_cost_label.update();

	weight_label.buf().append( translator::translate("Gewicht") );
	weight_label.buf().append( ": " );
	weight_label.buf().append( cnv->get_sum_gesamtweight()/1000.0, 1 );
	weight_label.buf().append( "t (" );
	weight_label.buf().append( (cnv->get_sum_gesamtweight()-cnv->get_sum_weight())/1000.0, 1 );
	weight_label.buf().append( "t)" );
	weight_label.update();

	// next stop
	target_label.buf().append(translator::translate("Fahrtziel"));
	schedule_t::gimme_stop_name(target_label.buf(), welt, cnv->get_owner(), cnv->get_schedule()->get_current_entry(), 34, cnv->front()->get_waytype());
	target_label.update();

	// only show assigned line, if there is one!
	if(  cnv->get_line().is_bound()  ) {
		schedule_t::get_schedule_flag_text(line_label.buf(), cnv->get_schedule());

		line_label.buf().append(cnv->get_line()->get_name());
		line_label.set_color(cnv->get_line()->get_state_color());
		bt_promote_to_line.set_visible(false);
	} else {
		bt_promote_to_line.set_visible(true);
	}
	line_label.update();

	update_shipping_buttons();

	// buffer update now only when needed by convoi itself => dedicated buffer for this
	const int old_len=freight_info.len();
	cnv->get_freight_info(freight_info);
	if(  old_len!=freight_info.len()  ) {
		text.recalc_size();
		scroll_freight.set_size( scroll_freight.get_size() );
	}

	scroll_stops_list.set_size(  scr_size( scroll_stops_list.get_size().w, switch_mode.get_size().h - scroll_stops_list.get_pos().y )  );

	// realign container - necessary if strings changed length
	container_top->set_size( container_top->get_size() );

	memo_area->set_width(size.w-12*D_H_SPACE);
}


void convoi_info_t::update_shipping_buttons()
{
	// the carrier first, then everything aboard - the same order as shipping_cnvs
	vector_tpl<convoihandle_t> current;
	const convoihandle_t carrier = cnv->is_shipped() ? cnv->get_carrier_convoi() : convoihandle_t();
	if(  carrier.is_bound()  ) {
		current.append( carrier );
	}
	FOR(vector_tpl<convoihandle_t>, const c, cnv->get_shipped_convois()) {
		if(  c.is_bound()  ) {
			current.append( c );
		}
	}

	// Rebuild only when the set changed. A destroyed convoy leaves an unbound handle behind,
	// which never compares equal to the bound one recorded here, so its button (whose text
	// points into that convoy) is gone before the next draw.
	bool changed = current.get_count() != shipping_cnvs.get_count();
	for(  uint32 i = 0;  !changed  &&  i < current.get_count();  i++  ) {
		changed = !shipping_cnvs[i].is_bound()  ||  current[i] != shipping_cnvs[i];
	}
	if(  !changed  ) {
		return;
	}

	container_shipping.remove_all();
	shipping_buttons.clear();
	shipping_cnvs.clear();
	FOR(vector_tpl<convoihandle_t>, const c, current) {
		shipping_cnvs.append( c );
	}

	for(  uint32 i = 0;  i < current.get_count();  i++  ) {
		const bool is_carrier = carrier.is_bound()  &&  i == 0;
		if(  is_carrier  ) {
			container_shipping.new_component_span<gui_label_t>("Carried by:", 2);
		}
		else if(  i == (carrier.is_bound() ? 1u : 0u)  ) {
			container_shipping.new_component_span<gui_label_t>("Carrying:", 2);
		}
		// goto button as for the line, then the convoy's name
		button_t *b = container_shipping.new_component<button_t>();
		b->init( button_t::posbutton, NULL );
		b->set_targetpos3d( koord3d::invalid );
		b->set_tooltip( "Open the information window of this convoy." );
		b->add_listener( this );
		shipping_buttons.append( b );
		gui_label_t *l = container_shipping.new_component<gui_label_t>();
		// the convoy keeps its name in a fixed buffer, so this follows renames as well
		l->set_text_pointer( current[i]->get_name() );
	}
	container_shipping.set_visible( !current.empty() );

	scroll_freight.set_size( scroll_freight.get_size() );
}


/**
 * Draw new component. The values to be passed refer to the window
 * i.e. It's the screen coordinates of the window where the
 * component is displayed.
 */
void convoi_info_t::draw(scr_coord pos, scr_size size)
{
	if(!cnv.is_bound()) {
		destroy_win(this);
		return;
	}
	next_reservation_index = cnv->get_next_reservation_index();

	// make titlebar dirty to display the correct coordinates
	if(cnv->get_owner()==welt->get_active_player()  &&  welt->player_can_act_unrestricted(welt->get_active_player())) {

		if (line_bound != cnv->get_line().is_bound()  ) {
			line_bound = cnv->get_line().is_bound();
			container_line.set_visible(line_bound);
		}
		line_button.enable();
		// aboard a carrier, schedule, line, coupling and state are frozen (see tool_change_convoi_t)
		bt_promote_to_line.enable( !cnv->is_shipped() );

		if(  cnv->is_shipped()  ) {
			button.set_tooltip("Not allowed while the convoy is aboard another convoy.");
			button.set_text("Fahrplan");
			button.disable();
		} else if(  cnv->get_coupling_convoi().is_bound()  ) {
			button.set_tooltip("Uncouple the back convoy now.");
			button.set_text("release back");
			button.enable();
		} else if(  cnv->is_coupled()  ) {
			button.set_tooltip("Reverse coupling order");
			button.set_text("Reverse coupling");
			button.enable();
		} else {
			button.set_tooltip("Alters a schedule.");
			button.set_text("Fahrplan");
			button.enable();
		}

		if(  cnv->is_coupled()  ||  route_search_in_progress  ||  cnv->is_shipped()  ) {
			go_home_button.disable();
		}
		else {
			bool show_go_home_button = true;
			if(  cnv->get_coupling_convoi().is_bound()  ) {
				convoihandle_t c = cnv;
				while( c.is_bound() ) {
					if(  cnv->get_owner() != c->get_owner() || cnv->front()->get_waytype() != c->front()->get_waytype()  ) {
						show_go_home_button = false;
					}
					c = c->get_coupling_convoi();
				}
			}
			if(  show_go_home_button  ) {
				go_home_button.set_tooltip("Sends the convoi to the last depot it departed from!");
				go_home_button.enable();
			} else {
				go_home_button.disable();
			}
		}

		if(  grund_t* gr=welt->lookup(cnv->get_schedule()->get_current_entry().pos)  ) {
			go_home_button.pressed = gr->get_depot() != NULL;
		}
		no_load_button.pressed = cnv->get_no_load()||cnv->is_invalid_convoy();
		if(  cnv->is_invalid_convoy()  ){
			// this convoy is invalid convoy->out of service
			no_load_button.set_text("Out of service");
			no_load_button.disable();
		}	
		else {
			no_load_button.enable();
		}
		set_recovery_button.pressed = cnv->is_in_delay_recovery();
		set_recovery_button.enable();
		if(  cnv->is_coupled()  ||  cnv->is_shipped() ){
			next_stop_button.disable();
		}else{
			next_stop_button.enable();
		}
		const bool reversible_waytype = env_t::reversible_waytype(cnv->front()->get_waytype());
		if (reversible_waytype) {
			// greyed out rather than hidden while shipped, so it comes back once put ashore
			reversed_button.pressed = cnv->is_reversed();
			reversed_button.enable( !cnv->is_shipped() );
		}
		else {
			reversed_button.set_visible(false);
		}
	}
	else {
		if(  line_bound  ) {
			// do not jump to other player line window
			line_button.disable();
			remove_component( &line_button );
			line_bound = false;
		}
		bt_promote_to_line.disable();
		button.set_text(cnv->get_owner()->get_name());
		if(  welt->player_can_act_unrestricted(cnv->get_owner())  ) {
			button.set_tooltip("move to the owner");
			button.enable();
		} else {
			button.set_tooltip("This player is locked");
			button.disable();
		}
		go_home_button.disable();
		no_load_button.disable();
		set_recovery_button.disable();
		next_stop_button.disable();
		reversed_button.disable();
	}
	buf_line_memo.clear();
	if (cnv->get_line().is_bound()) {
		container_line_memo.set_visible(true);
		buf_line_memo.printf(cnv->get_line()->get_memo());
	} else {
		container_line_memo.set_visible(false);
	}

	// update button & labels
	follow_button.pressed = (welt->get_viewport()->get_follow_convoi()==cnv);
	if (!env_t::classic_2d) {
		if (first_person_button.is_visible() != sim3d::active()) {
			first_person_button.set_visible(sim3d::active());
			reset_min_windowsize();
			size = get_windowsize();
		}
		first_person_button.pressed = follow_button.pressed && sim3d::first_person();
	}
	update_labels();

	route_bar.set_base(cnv->get_route()->get_count()-1);
	cnv_route_index = cnv->front()->get_route_index() - 1;

	// show route update - while a whole-schedule route overlay is requested or
	// shown (e.g. from the Stops tab or a schedule editor), the convoy route
	// must not be drawn and its button is disabled
	if(  welt->is_schedule_route_active()  ) {
		if(  is_route_show  ) {
			is_route_show = false;
			show_route(false);
		}
		route_show_button.pressed = false;
		route_show_button.disable();
	}
	else {
		show_route(is_route_show);
		route_show_button.pressed = is_route_show;
		route_show_button.enable();
	}

	// update layout before rendering so upper section width matches current window size
	set_windowsize(size);
	// all gui stuff set => display it
	gui_frame_t::draw(pos, size);
}


bool convoi_info_t::is_weltpos()
{
	return (welt->get_viewport()->get_follow_convoi()==cnv);
}


koord3d convoi_info_t::get_weltpos( bool set )
{
	if(  set  ) {
		if(  !is_weltpos()  )  {
			welt->get_viewport()->set_follow_convoi( cnv );
		}
		else {
			welt->get_viewport()->set_follow_convoi( convoihandle_t() );
		}
		return koord3d::invalid;
	}
	else {
		return cnv.is_bound() ?  cnv->get_pos() : koord3d::invalid;
	}
}

void convoi_info_t::hide_route_display(void *owner)
{
	convoi_info_t *win = static_cast<convoi_info_t*>(owner);
	win->is_route_show = false;
	win->show_route(false);
}


void convoi_info_t::show_route(bool const yesno)
{
	if(!cnv_route.empty()) {
		for( uint32 i=0; i<cnv_route.get_count(); i++) {
			if (grund_t* const gr = welt->lookup(cnv_route.at(i))) {
				for(  uint idx=0;  idx<gr->get_top();  idx++  ) {
					obj_t *obj = gr->obj_bei(idx);
					obj->clear_flag( obj_t::convoy_way );
				}
				gr->set_flag( grund_t::dirty );
			}
		}
		cnv_route.clear();
		minimap_t::get_instance()->clear_highlighted_route();
	}
	if(!yesno) {
		route_display_t::deactivate(this);
	}
	if(!cnv.is_bound() || route_search_in_progress || cnv->get_state()==convoi_t::EDIT_SCHEDULE || cnv->get_route()->get_count()<1) {
		return;
	}
	// draw route
	if(yesno) {
		route_display_t::activate(this, &convoi_info_t::hide_route_display);
		for( uint32 i=0; i<cnv->get_route()->get_count(); i++) {
			cnv_route.append(cnv->get_route()->at(i));
		}
		if(!cnv_route.empty()) {
			for( uint32 i=0; i<cnv_route.get_count(); i++) {
				if (grund_t* const gr = welt->lookup(cnv_route.at(i))) {
					for(  uint idx=0;  idx<gr->get_top();  idx++  ) {
						obj_t *obj = gr->obj_bei(idx);
						if(  !obj->is_moving()  ) {
							obj->set_flag( obj_t::convoy_way );
						}
					}
					gr->set_flag( grund_t::dirty );
				}
			}
		}
		minimap_t::get_instance()->set_highlighted_route(cnv_route.get_route());
	}
}


/**
 * This method is called if an action is triggered
 */
bool convoi_info_t::action_triggered( gui_action_creator_t *comp,value_t /* */)
{
	if (comp == &first_person_button && sim3d::active()) {
		const bool leave_cab = is_weltpos() && sim3d::first_person();
		welt->get_viewport()->set_follow_convoi(cnv);
		sim3d::set_first_person(!leave_cab);
		return true;
	}
	// follow convoi on map?
	if(comp == &follow_button) {
		if(welt->get_viewport()->get_follow_convoi()==cnv) {
			// stop following
			welt->get_viewport()->set_follow_convoi( convoihandle_t() );
		}
		else {
			welt->get_viewport()->set_follow_convoi(cnv);
		}
		return true;
	}
	if(comp == &route_show_button) {
		is_route_show = !is_route_show;
		return true;
	}

	// open the carrier's or a carried convoy's window; viewing is allowed for everyone
	for(  uint32 i = 0;  i < shipping_buttons.get_count();  i++  ) {
		if(  comp == shipping_buttons[i]  ) {
			if(  shipping_cnvs[i].is_bound()  ) {
				shipping_cnvs[i]->open_info_window();
			}
			return true;
		}
	}

	if(  comp == &line_button  ) {
		cnv->get_owner()->simlinemgmt.show_lineinfo( cnv->get_owner(), cnv->get_line() );
		welt->set_dirty();
	}

	if(  comp == &input  ) {
		// rename if necessary
		rename_cnv();
	}

	// sort by what
	if(  comp == &sort_button  ) {
		// sort by what
		env_t::default_sortmode = (sort_mode_t)((int)(cnv->get_sortby()+1)%(int)SORT_MODES);
		sort_button.set_text(sort_text[env_t::default_sortmode]);
		cnv->set_sortby( env_t::default_sortmode );
	}

	// some actions only allowed, when I am the player
	if(cnv->get_owner()==welt->get_active_player()  &&  welt->player_can_act_unrestricted(welt->get_active_player())) {

		if(  cnv->is_shipped()  &&  (comp == &button  ||  comp == &go_home_button  ||  comp == &bt_promote_to_line  ||  comp == &next_stop_button  ||  comp == &reversed_button)  ) {
			// frozen while aboard a carrier; the tool refuses these anyway
			return true;
		}

		if(  comp == &button  ) {
			if(  cnv->get_coupling_convoi().is_bound()  ) {
				cnv->call_convoi_tool('r', NULL);
				return true;
			}
			else if(  cnv->is_coupled()  ) {
				cnv->call_convoi_tool('c', NULL);
				return true;
			}
			else {
				cnv->call_convoi_tool( 'f', NULL );
				return true;
			}
		}

		if(  comp == &no_load_button    &&    !route_search_in_progress  &&  !cnv->is_invalid_convoy()  ) {
			cnv->call_convoi_tool( 'n', NULL );
			return true;
		}

		if(  comp == &go_home_button  &&  !route_search_in_progress  ) {
			// limit update to certain states that are considered to be safe for schedule updates
			int state = cnv->get_state();
			if(state==convoi_t::EDIT_SCHEDULE) {
				return true;
			}

			// Ctrl+click: open depot picker to choose destination
			if(  event_get_last_control_shift() & 2  ) {
				create_win(new depot_picker_t(cnv, false), w_info, magic_depot_picker);
				return true;
			}

			grund_t* gr = welt->lookup(cnv->get_schedule()->get_current_entry().pos);
			const bool enable_gohome = gr && gr->get_depot() == NULL;

			if(  enable_gohome  ) {
				// go to depot
				route_search_in_progress = true;
				cnv->call_convoi_tool( 'd', NULL );
			}
			else {
				// back to normal schedule
				convoihandle_t c = cnv;
				while( c.is_bound() ) {
					schedule_t* schedule = c->get_schedule()->copy();
					schedule->remove(); // remove depot entry

					cbuffer_t buf;
					schedule->sprintf_schedule( buf );
					c->call_convoi_tool( 'g', buf );
					delete schedule;
					c = c->get_coupling_convoi();
				}
			}
		} // end go home button

		if(  comp == &set_recovery_button  ) {
			cnv->call_convoi_tool( 'e', NULL );
			return true;
		}

		if(  comp == &next_stop_button  ) {
			cnv->call_convoi_tool( 't', NULL );
			return true;
		}

		if(  comp == &reversed_button  ) {
			cnv->call_convoi_tool( 'v', NULL );
			return true;
		}

		if(  comp == &bt_promote_to_line  ) {
			vector_tpl<linehandle_t> lines;
			cnv->get_owner()->simlinemgmt.get_lines(cnv->get_schedule()->get_type(), &lines);
			FOR(  vector_tpl<linehandle_t>, const line, lines  ) {
				if(  cnv->get_schedule()->matches(  welt, line->get_schedule()  )  ) {
					dbg->message("convoi_info_t::action_triggered()","%s's schedule matches line %s", cnv->get_name(), line->get_name());
					char id[16];
					sprintf( id, "%i,%i", line.get_id(), cnv->get_schedule()->get_current_stop() );
					cnv->call_convoi_tool( 'l', id );
					return true;
				}
			}
			// not find match line -> create new one!
			dbg->message("convoi_info_t::action_triggered()","%s's schedule did not match any lines", cnv->get_name());
			cnv->call_convoi_tool( 'L', NULL );
			return true;
		}
	}
	else {
		if(  comp == &button  ) {
			// switch to the owner player
			welt->switch_active_player(cnv->get_owner()->get_player_nr(),false);
			return true;
		}
	}
	return false;
}


void convoi_info_t::reset_cnv_name()
{
	// change text input of selected line
	if (cnv.is_bound()) {
		tstrncpy(old_cnv_name, cnv->get_name(), sizeof(old_cnv_name));
		tstrncpy(cnv_name, cnv->get_name(), sizeof(cnv_name));
		input.set_text(cnv_name, sizeof(cnv_name));
	}
}


void convoi_info_t::rename_cnv()
{
	if (cnv.is_bound()) {
		const char *t = input.get_text();
		// only change if old name and current name are the same
		// otherwise some unintended undo if renaming would occur
		if(  t  &&  t[0]  &&  strcmp(t, cnv->get_name())  &&  strcmp(old_cnv_name, cnv->get_name())==0) {
			// text changed => call tool
			cbuffer_t buf;
			buf.printf( "c%u,%s", cnv.get_id(), t );
			tool_t *tool = create_tool( TOOL_RENAME | SIMPLE_TOOL );
			tool->set_default_param(buf);
			welt->set_tool(tool, cnv->get_owner());
			// since init always returns false, it is safe to delete immediately
			delete tool;
			// do not trigger this command again
			tstrncpy(old_cnv_name, t, sizeof(old_cnv_name));
		}
	}
}


void convoi_info_t::rdwr(loadsave_t *file)
{
	// handle
	convoi_t::rdwr_convoihandle_t(file, cnv);

	file->rdwr_byte( env_t::default_sortmode );

	// window size
	scr_size size = get_windowsize();
	size.rdwr( file );

	// init window
	if(  file->is_loading()  &&  cnv.is_bound())
	{
		init(cnv);
		win_set_magic(this, magic_convoi_info+cnv.get_id());
		reset_min_windowsize();
		set_windowsize(size);
	}

	// after initialization
	// components
	scroll_freight.rdwr(file);
	switch_mode.rdwr(file);
	// button-to-chart array
	button_to_chart.rdwr(file);

	// convoi details
	details->rdwr(file);

	// convoy vanished
	if(  !cnv.is_bound()  ) {
		dbg->error( "convoi_info_t::rdwr()", "Could not restore convoi info window of (%d)", cnv.get_id() );
		destroy_win( this );
		return;
	}
}
