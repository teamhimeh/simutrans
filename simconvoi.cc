/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include <stdlib.h>
#include <math.h>

#include "simdebug.h"
#include "simunits.h"
#include "simworld.h"
#include "simware.h"
#include "player/finance.h" // convert_money
#include "player/simplay.h"
#include "simconvoi.h"
#include "simhalt.h"
#include "simdepot.h"
#include "gui/simwin.h"
#include "simmenu.h"
#include "simcolor.h"
#include "simmesg.h"
#include "simintr.h"
#include "simlinemgmt.h"
#include "simline.h"
#include "freight_list_sorter.h"

#include "gui/minimap.h"
#include "gui/convoi_info_t.h"
#include "gui/schedule_gui.h"
#include "gui/depot_frame.h"
#include "gui/messagebox.h"
#include "gui/convoi_detail_t.h"
#include "gui/journey_time_info.h"
#include "gui/goods_waiting_time.h"
#include "boden/grund.h"
#include "boden/wege/schiene.h"	// for railblocks
#include "boden/wege/strasse.h"

#include "bauer/goods_manager.h"
#include "descriptor/citycar_desc.h"
#include "descriptor/goods_desc.h"
#include "descriptor/roadsign_desc.h"
#include "descriptor/vehicle_desc.h"

#include "dataobj/schedule.h"
#include "dataobj/route.h"
#include "dataobj/route_cache.h"
#include "dataobj/ribi.h"
#include "dataobj/loadsave.h"
#include "dataobj/translator.h"
#include "dataobj/environment.h"

#include "display/viewport.h"

#include "obj/crossing.h"
#include "obj/roadsign.h"
#include "obj/wayobj.h"

#include "vehicle/simroadtraffic.h"
#include "vehicle/simvehicle.h"
#include "vehicle/overtaker.h"

#include "utils/simrandom.h"
#include "utils/simstring.h"
#include "utils/cbuffer_t.h"

/*
 * Waiting time for loading (ms)
 */
#define WTT_LOADING 2000


karte_ptr_t convoi_t::welt;

/*
 * Debugging helper - translate state value to human readable name
 */
static const char * state_names[convoi_t::MAX_STATES] =
{
	"INITIAL",
	"EDIT_SCHEDULE",
	"ROUTING_1",
	"",
	"",
	"NO_ROUTE",
	"DRIVING",
	"LOADING",
	"WAITING_FOR_CLEARANCE",
	"WAITING_FOR_CLEARANCE_ONE_MONTH",
	"CAN_START",
	"CAN_START_ONE_MONTH",
	"SELF_DESTRUCT",
	"WAITING_FOR_CLEARANCE_TWO_MONTHS",
	"CAN_START_TWO_MONTHS",
	"LEAVING_DEPOT",
	"ENTERING_DEPOT",
	"COUPLED",
	"COUPLED_LOADING",
	"WAITING_FOR_LEAVING_DEPOT",
	"SUSPENSION",
	"SUSPENSION_LOADING",
	"SHIPPED"
};


void convoi_t::init(player_t *player)
{
	owner = player;

	is_electric = false;
	need_electric = false;
	use_electric = false;
	sum_gesamtweight = sum_weight = 0;
	base_sum_running_costs = sum_fixed_costs = sum_gear_and_power = previous_delta_v = sum_gear_and_power_electric = 0;
	sum_power = 0;
	min_top_speed = SPEED_UNLIMITED;
	speedbonus_kmh = SPEED_UNLIMITED; // speed_to_kmh() not needed

	schedule = NULL;
	schedule_target = koord3d::invalid;
	line = linehandle_t();

	anz_vehikel = 0;
	steps_driven = -1;
	withdraw = false;
	has_obsolete = false;
	no_load = false;
	wait_lock = 0;
	arrived_time = 0;
	scheduled_departure_time = 0;
	scheduled_coupling_delay_tolerance = 0;
	time_last_arrived = 0;

	requested_change_lane = false;

	jahresgewinn = 0;
	total_distance_traveled = 0;

	distance_since_last_stop = 0;
	sum_speed_limit = 0;
	maxspeed_average_count = 0;
	next_reservation_index = 0;
	reserved_tiles.clear();
	reversing_needed = false;
	reverse_coupling_done = false;
	reversing_coupling_needed = false;
	reversing_lane_hold = false;

	alte_richtung = ribi_t::none;
	next_wolke = 0;

	state = INITIAL;

	*name_and_id = 0;
	name_offset = 0;

	freight_info_resort = true;
	freight_info_order = 0;
	loading_level = 0;
	loading_limit = 0;
	loading_waiting_time = 0;

	speed_limit = SPEED_UNLIMITED;
	max_record_speed = 0;
	brake_speed_soll = SPEED_UNLIMITED;
	akt_speed_soll = 0;            // target speed
	akt_speed = 0;                 // current speed
	sp_soll = 0;

	next_stop_index = 65535;
	next_coupling_index = route_t::INVALID_INDEX;
	next_coupling_steps = 0;

	coupling_done = false;
	waiting_for_departure_allowance_by_other_convoy = false;
	uncouple_done = false;

	coupling_convoi = convoihandle_t();
	parent_convoi = convoihandle_t();

	// convoy shipping
	shipped_convois.clear();
	carrier_convoi = convoihandle_t();
	shipping_income_carrier = convoihandle_t();
	shipping_wait_since = 0;

	line_update_pending = linehandle_t();

	home_depot = koord3d::invalid;
	yielding_quit_index = -1;
	lane_affinity = 0;

	recalc_data_front = true;
	recalc_data = true;
	recalc_speed_limit = true;

	next_cross_lane = false;
	request_cross_ticks = 0;
	prev_tiles_overtaking = 0;

	signal_check_in_step_request = false;
	crossing_reservation_index.clear();
	recalc_min_top_speed = true;
	recalc_friction_weight = true;

	speed_magnification = atoi(translator::translate("speed_magnification"))!=0 ? min(atoi(translator::translate("speed_magnification")), 255) : 100;
	acceleration_magnification = atoi(translator::translate("acceleration_magnification"))!=0 ? min(atoi(translator::translate("acceleration_magnification")), 255) : 100;

	in_delay_recovery = false;
	reversed = false;
	cease_coupling_due_to_length_over = false;

	max_speed_kmh_of_convoi = 0;
	max_balance_speed_convoi = 0;
	unloading_done = false;
	invalid_convoy = false;

	drive_without_reservation = false;

	section_evaluating = false;
}


convoi_t::convoi_t(loadsave_t* file) : fahr(default_vehicle_length, NULL)
{
	self = convoihandle_t();
	init(0);
	rdwr(file);
}


convoi_t::convoi_t(player_t* player) : fahr(default_vehicle_length, NULL)
{
	self = convoihandle_t(this);
	player->book_convoi_number(1);
	init(player);
	set_name( "Unnamed" );
	welt->add_convoi( self );
	init_financial_history();
}


convoi_t::~convoi_t()
{
	owner->book_convoi_number( -1);

	assert(self.is_bound());
	assert(anz_vehikel==0);

	// close windows
	destroy_win( magic_convoi_info+self.get_id() );

DBG_MESSAGE("convoi_t::~convoi_t()", "destroying %d, %p", self.get_id(), this);
	// stop following
	if(welt->get_viewport()->get_follow_convoi()==self) {
		welt->get_viewport()->set_follow_convoi( convoihandle_t() );
	}

	welt->sync.remove( this );
	welt->rem_convoi( self );

	// if lineless convoy -> unregister from stops
	if(  !line.is_bound()  ) {
		unregister_stops();
	}

	// force asynchronous recalculation
	if(schedule) {
		if(!schedule->is_editing_finished()) {
			destroy_win((ptrdiff_t)schedule);
		}
		if (!schedule->empty() && !line.is_bound()) {
			welt->set_schedule_counter();
		}
		delete schedule;
	}

	// deregister from line (again)
	unset_line();

	self.detach();
}


// waypoint: no stop, resp. for airplanes in air (i.e. no air strip below)
bool convoi_t::is_waypoint( schedule_entry_t entry ) const
{
	if(  fahr[0]->get_waytype() == air_wt  ) {
		// separate logic for airplanes, since the can have waypoints over stops etc.
		grund_t *gr = welt->lookup_kartenboden(entry.pos.get_2d());
		if(  gr == NULL  ||  gr->get_weg(air_wt) == NULL  ) {
			// during flight always a waypoint
			return true;
		}
		else if(  gr->get_depot()  ) {
			// but a depot is not a waypoint
			return false;
		}
		// so we are on a taxiway/runway here ...
	}
	if(  entry.is_pass_stop()  ) { return true; }
	return !haltestelle_t::get_stoppable_halt(entry.pos,get_owner(),fahr[0]->get_waytype()).is_bound();
}


/**
 * unreserves the whole remaining route
 */
void convoi_t::unreserve_route()
{
	// need a route, vehicles, and vehicles must belong to this convoi
	// (otherwise crash during loading when fahr[0]->convoi is not initialized yet
	if(  !route.empty()  &&  anz_vehikel>0  &&  fahr[0]->get_convoi() == this  ) {
		rail_vehicle_t* lok = dynamic_cast<rail_vehicle_t*>(fahr[0]);
		if (lok) {
			// free all reserved blocks
			uint16 dummy;
			lok->block_reserver(get_route(), back()->get_route_index(), dummy, dummy,  100000, false, true);
		}
	}
}


/**
 * reserves route until next_reservation_index
 */
void convoi_t::reserve_route()
{
	if(  !is_coupled()  &&  reserved_tiles.get_count()>0  &&  anz_vehikel>0  ) {
		// reservation is controlled by reserved_tiles
		for(  uint32 idx = 0;  idx < reserved_tiles.get_count();  idx++  ) {
			if(  grund_t *gr = welt->lookup( reserved_tiles[idx] )  ) {
				// direction-aware: resolve the leg this convoy runs over, relevant when two
				// same-waytype disjoint diagonal legs coexist on the tile
				const ribi_t::ribi corner_set = get_reserved_tiles_corner_set(idx);
				const koord3d curr = reserved_tiles[idx];
				if(  schiene_t *sch = obj_cast<schiene_t>(gr->get_weg( front()->get_waytype(), corner_set ))  ) {
					if (!sch->reserve( self, corner_set, get_reserved_tiles_travel_dir(idx) )) {
						// reservation invalid! do not continue reservation more!
						dbg->error("convoi_t::reserve_route()","%s cannot reserve (%s)",get_name(),curr.get_str());
						break;
					}
				}
			}
		}
		// only front vehicle treats reserved_tiles, other convoy-on tiles release.
		for(  int idx = max(1u, find_most_child_convoi()->back()->get_route_index()) - 1;  idx < front()->get_route_index()-1  &&  idx < (int)route.get_count();  idx++  ) {
			if(  grund_t *gr = welt->lookup( route.at(idx) )  ) {
				// direction-aware: only drop the bookkeeping entry when the leg we actually run
				// over is a rail (on a same-waytype dual-leg tile the other leg is irrelevant)
				// The tiles we occupy can only be at the front of reserved_tiles (leave_tile() drops
				// them from there). Removing by position would hit a later entry instead when the
				// reserved route passes this tile again, e.g. over its other same-waytype leg.
				if(  obj_cast<schiene_t>(gr->get_weg( front()->get_waytype(), route.get_corner_set(idx) ))  &&  !reserved_tiles.empty()  &&  reserved_tiles[0]==route.at(idx)  ) {
					reserved_tiles.remove_at(0);
				}
			}
		}
		// then, reserve route from back convoy's tile to reserved tiles.
		for(  int idx = max(1u, find_most_child_convoi()->back()->get_route_index()) - 1; idx < (int)route.get_count(); idx++ ) {
			if(  is_reservation_empty() || route.at(idx)==reserved_tiles[0]  ) break;// reach first reserved tiles.
			if(  grund_t *gr = welt->lookup( route.at(idx) )  ) {
				const ribi_t::ribi corner_set = route.get_corner_set(idx);
				if(  schiene_t *sch = obj_cast<schiene_t>(gr->get_weg( front()->get_waytype(), corner_set ))  ) {
					sch->reserve( self, corner_set, route.get_travel_dir(idx) );
				}
			}
		}
	}
	else if(  !is_coupled()  &&  !route.empty()  &&  anz_vehikel>0  &&  (is_waiting()  ||  state==DRIVING  ||  state==LEAVING_DEPOT)  ){
		// reservation is controlled by next_reservation_index.
		// Start one step back so the rear car's current tile is also reserved with
		// the correct ribi direction (individual loading only uses ribi_t::none).
		for(  int idx = max(1u, find_most_child_convoi()->back()->get_route_index()) - 1;  idx < (drive_without_reservation ? front()->get_route_index() : next_reservation_index)  &&  idx < (int)route.get_count();  idx++  ) {
			if(  grund_t *gr = welt->lookup( route.at(idx) )  ) {
				const ribi_t::ribi corner_set = route.get_corner_set(idx);
				const koord3d curr = route.at(idx);
				if(  schiene_t *sch = obj_cast<schiene_t>(gr->get_weg( front()->get_waytype(), corner_set ))  ) {
					if(!sch->reserve( self, corner_set, route.get_travel_dir(idx) )) {
						next_stop_index = idx;
						next_reservation_index = idx;
						// reservation invalid! do not continue reservation more!
						dbg->error("convoi_t::reserve_route()","%s cannot reserve (%s)",get_name(),curr.get_str());
						break;
					}
				}
			}
		}
	}
	else if(  !route.empty()  &&  anz_vehikel>0  &&  is_loading()  ) {
		// In LOADING/COUPLED_LOADING state, next_reservation_index is not reliable.
		// Reserve only the tiles the convoy physically occupies (rear to front).
		// Start one step back from back()'s route_index so the rear car's current tile
		// is also reserved with the correct ribi (individual loading uses ribi_t::none).
		for(  int idx = max(1u, back()->get_route_index()) - 1;  idx < front()->get_route_index()  &&  idx < (int)route.get_count();  idx++  ) {
			if(  grund_t *gr = welt->lookup( route.at(idx) )  ) {
				const ribi_t::ribi corner_set = route.get_corner_set(idx);
				if(  schiene_t *sch = obj_cast<schiene_t>(gr->get_weg( front()->get_waytype(), corner_set ))  ) {
					sch->reserve( self, corner_set, route.get_travel_dir(idx) );
				}
			}
		}
	}
}

/**
 * Sets route_index of all vehicles to startindex.
 * Puts all vehicles on tile at this position in the route.
 * Convoy stills needs to be pushed that the convoy is right on track.
 * @returns length of convoy minus last vehicle
 */
uint32 convoi_t::move_to(uint16 const start_index)
{
	steps_driven = -1;
	koord3d k = route.at(start_index);
	grund_t* gr = welt->lookup(k);

	uint32 train_length = 0;
	for (unsigned i = 0; i != anz_vehikel; ++i) {
		vehicle_t& v = *fahr[i];

		if(  grund_t const* gr = welt->lookup(v.get_pos())  ) {
			v.mark_image_dirty(v.get_image(), 0);
			v.leave_tile();
			// maybe unreserve this
			if(  schiene_t* const rails = obj_cast<schiene_t>(gr->get_weg(v.get_waytype(), v.get_current_corner_set()))  ) {
				rails->unreserve(&v);
			}
		}
		// propagate new index to vehicle, will set all movement related variables, in particular pos
		v.initialise_journey(start_index, true);
		// now put vehicle on the tile
		if (gr) {
			v.enter_tile(gr);
		}

		if (i != anz_vehikel - 1U) {
			train_length += v.get_desc()->get_length();
		}
	}
	return train_length;
}


void convoi_t::finish_rd(const uint8 loaded_OTRP_version)
{
	if(schedule==NULL) {
		if(  state!=INITIAL  ) {
			grund_t *gr = welt->lookup(home_depot);
			if(gr  &&  gr->get_depot()) {
				dbg->warning( "convoi_t::finish_rd()","No schedule during loading convoi %i: State will be initial!", self.get_id() );
				for( uint8 i=0;  i<anz_vehikel;  i++ ) {
					fahr[i]->set_pos(home_depot);
				}
				state = INITIAL;
			}
			else {
				dbg->error( "convoi_t::finish_rd()","No schedule during loading convoi %i: Convoi will be destroyed!", self.get_id() );
				for( uint8 i=0;  i<anz_vehikel;  i++ ) {
					fahr[i]->set_pos(koord3d::invalid);
				}
				destroy();
				return;
			}
		}
		// anyway reassign convoi pointer ...
		for( uint8 i=0;  i<anz_vehikel;  i++ ) {
			vehicle_t* v = fahr[i];
			v->set_convoi(this);
			if(  state!=INITIAL  &&  welt->lookup(v->get_pos())  ) {
				// mark vehicle as used
				v->set_driven();
			}
		}
		return;
	}
	else {
		// restore next schedule target for non-stop waypoint handling
		const koord3d ziel = schedule->get_current_entry().pos;
		if(  anz_vehikel>0  &&  is_waypoint(schedule->get_current_entry())  ) {
			schedule_target = ziel;
		}
	}

	bool realign_position = false;
	if(  anz_vehikel>0  ) {
DBG_MESSAGE("convoi_t::finish_rd()","state=%s, next_stop_index=%d", state_names[state], next_stop_index );
		// only realign convois not leaving depot to avoid jumps through signals
		if(  steps_driven!=-1  ) {
			for( uint8 i=0;  i<anz_vehikel;  i++ ) {
				vehicle_t* v = fahr[i];
				v->set_leading( i==0 );
				v->set_last( i+1==anz_vehikel );
				v->calc_height();
				// this sets the convoi and will renew the block reservation, if needed!
				v->set_convoi(this);
			}
		}
		else {
			// test also for realignment
			sint16 step_pos = 0;
			koord3d drive_pos;
			uint8 const diagonal_vehicle_steps_per_tile = (uint8)(130560U / welt->get_settings().get_pak_diagonal_multiplier());
			// A convoy put ashore by a carrier loads with all its vehicles stacked on the landing
			// tile at the same step (see disembark_convoy()) until vorfahren() lays them out on
			// departure. That is no broken convoy: realigning it would push it off its stop and
			// leave it WAITING_FOR_CLEARANCE, so it would no longer wait for coupling.
			bool landed = state==LOADING;
			for(  uint8 i=1;  landed  &&  i<anz_vehikel;  i++  ) {
				landed = fahr[i]->get_pos()==fahr[0]->get_pos()  &&  fahr[i]->get_steps()==fahr[0]->get_steps();
			}
			for( uint8 i=0;  i<anz_vehikel;  i++ ) {
				vehicle_t* v = fahr[i];
				v->set_leading( i==0 );
				v->set_last( i+1==anz_vehikel );
				v->calc_height();
				// this sets the convoi and will renew the block reservation, if needed!
				v->set_convoi(this);

				// wrong alignment here => must relocate
				if(v->need_realignment()  &&  state!=SHIPPED) {
					// diagonal => convoi must restart
					realign_position |= ribi_t::is_bend(v->get_direction())  &&  (state==DRIVING  ||  is_waiting());
				}
				// if version is 99.17 or lower, some convois are broken, i.e. had too large gaps between vehicles
				// SHIPPED convoys hold no tile, so their saved positions are stale by design and
				// must never trigger realignment - move_to() would put them back on the map.
				if(  !realign_position  &&  !landed  &&  state!=INITIAL  &&  state!=LEAVING_DEPOT  &&  state != COUPLED  &&  state != COUPLED_LOADING  &&  state != SHIPPED  ) {
					if(  i==0  ) {
						step_pos = v->get_steps();
					}
					else {
						if(  drive_pos!=v->get_pos()  ) {
							// with long vehicles on diagonals, vehicles need not to be on consecutive tiles
							// do some guessing here
							uint32 dist = koord_distance(drive_pos, v->get_pos());
							if (dist>1) {
								step_pos += (dist-1) * diagonal_vehicle_steps_per_tile;
							}
							step_pos += ribi_t::is_bend(v->get_direction()) ? diagonal_vehicle_steps_per_tile : VEHICLE_STEPS_PER_TILE;
						}
						dbg->message("convoi_t::finish_rd()", "v: pos(%s) steps(%d) len=%d ribi=%d prev (%s) step(%d)", v->get_pos().get_str(), v->get_steps(), v->get_desc()->get_length()*16, v->get_direction(),  drive_pos.get_2d().get_str(), step_pos);
						if(  abs( v->get_steps() - step_pos )>15  ) {
							// not where it should be => realign
							realign_position = true;
							dbg->warning( "convoi_t::finish_rd()", "convoi (%s) is broken => realign", get_name() );
						}
					}
					step_pos -= v->get_desc()->get_length_in_steps();
					drive_pos = v->get_pos();
				}
			}
		}
DBG_MESSAGE("convoi_t::finish_rd()","next_stop_index=%d", next_stop_index );

		linehandle_t new_line  = line;
		if(  !new_line.is_bound()  ) {
			// if there is a line with id = 0 in the savegame try to assign cnv to this line
			new_line = get_owner()->simlinemgmt.get_line_with_id_zero();
		}
		if(  new_line.is_bound()  ) {
			if (  !schedule->matches( welt, new_line->get_schedule() )  ) {
				// 101 version produced broken line ids => we have to find our line the hard way ...
				vector_tpl<linehandle_t> lines;
				get_owner()->simlinemgmt.get_lines(schedule->get_type(), &lines);
				new_line = linehandle_t();
				FOR(vector_tpl<linehandle_t>, const l, lines) {
					if(  schedule->matches( welt, l->get_schedule() )  ) {
						// if a line is assigned, set line!
						new_line = l;
						break;
					}
				}
			}
			// now the line should match our schedule or else ...
			if(new_line.is_bound()) {
				line = new_line;
				line->add_convoy(self);
				DBG_DEBUG("convoi_t::finish_rd()","%s registers for %d", name_and_id, line.get_id());
			}
			else {
				line = linehandle_t();
			}
		}
	}
	else {
		// no vehicles in this convoi?!?
		dbg->error( "convoi_t::finish_rd()","No vehicles in Convoi %i: will be destroyed!", self.get_id() );
		destroy();
		return;
	}
	// put convoi again right on track?
	if(realign_position  &&  anz_vehikel>1) {
		// display just a warning
		dbg->warning("convoi_t::finish_rd()","cnv %i is currently too long.",self.get_id());

		if (route.empty()) {
			// realigning needs a route
			state = NO_ROUTE;
			owner->report_vehicle_problem( self, koord3d::invalid );
			dbg->error( "convoi_t::finish_rd()", "No valid route, but needs realignment at (%s)!", fahr[0]->get_pos().get_str() );
		}
		else {
			// since start may have been changed
			uint16 start_index = max(1,fahr[anz_vehikel-1]->get_route_index())-1;
			if (start_index > route.get_count()) {
				dbg->error( "convoi_t::finish_rd()", "Routeindex of last vehicle of (%s) too large!", get_name() );
				start_index = 0;
			}

			uint32 train_length = move_to(start_index) + 1;
			const koord3d last_start = fahr[0]->get_pos();

			// now advance all convoi until it is completely on the track
			fahr[0]->set_leading(false); // switches off signal checks ...
			for(unsigned i=0; i<anz_vehikel; i++) {
				vehicle_t* v = fahr[i];

				v->get_smoke(false);
				fahr[i]->do_drive( (VEHICLE_STEPS_PER_CARUNIT*train_length)<<YARDS_PER_VEHICLE_STEP_SHIFT );
				train_length -= v->get_desc()->get_length();
				v->get_smoke(true);

				// eventually reserve this again
				grund_t *gr=welt->lookup(v->get_pos());
				// airplanes may have no ground ...
				if (schiene_t* const sch0 = obj_cast<schiene_t>(gr->get_weg(fahr[i]->get_waytype(), fahr[i]->get_current_corner_set()))) {
					// Pass the heading too: without it reserved_travel_dir stays ribi_t::none
					// after loading and schiene_t::can_co_reserve_offset() can never allow the
					// second convoy onto a way with a vehicle offset.
					sch0->reserve(self,fahr[i]->get_current_corner_set(),fahr[i]->get_current_travel_dir());
				}
			}
			fahr[0]->set_leading(true);
			if(  state != INITIAL  &&  state != EDIT_SCHEDULE  &&  fahr[0]->get_pos() != last_start  ) {
				state = WAITING_FOR_CLEARANCE;
			}
		}
	}
	for(uint8 i=0;  i<anz_vehikel;  i++) {
		// Vehicles image may need to be recalculated according to the convoy's state.
		fahr[i]->calc_image();
	}
	if(  state==LOADING  ) {
		// the fully the shorter => register again as older convoi
		wait_lock = 2000-loading_level*20;
	}
	// when saving with open window, this can happen
	if(  state==EDIT_SCHEDULE  ) {
		if (env_t::networkmode) {
			wait_lock = 30000; // 60s to drive on, if the client in question had left
		}
		schedule->finish_editing();
	}
	// If this is a coupled convoi, the front car is not a leading car of the entire convoi.
	if(  state==COUPLED  ||  state==COUPLED_LOADING  ) {
		front()->set_leading(false);
	}
	// Convoy shipping: restore the back link from each carried convoy to its carrier, the same
	// way the coupling back link is restored below. Handles that no longer resolve (the carried
	// convoy was destroyed while the save was made, or the save is inconsistent) are dropped
	// here rather than left dangling.
	for(  uint32 i = shipped_convois.get_count();  i-- != 0;  ) {
		convoihandle_t c = shipped_convois[i];
		if(  !c.is_bound()  ) {
			shipped_convois.remove_at(i);
			continue;
		}
		c->carrier_convoi = self;
	}

	// If this has a child convoi, the last car is not the last of the entire convoi.
	if(  coupling_convoi.is_bound()  ) {
		back()->set_last(false);
		if(  state!=INITIAL  ) {
			// set parent convoy if not in depot
			dbg->message("convoi_t::finish_rd()","set parent convoy for my child");
			coupling_convoi->parent_convoi = self;
		}
	}
	// remove wrong freight
	check_freight();
	// some convois had wrong old direction in them
	if(  state<DRIVING  ||  state==LOADING  ) {
		alte_richtung = fahr[0]->get_direction();
	}
	// if lineless convoy -> register itself with stops
	if(  !line.is_bound()  ) {
		register_stops();
	}

	// only for leading convoy
	if(  state!=COUPLED && state!=COUPLED_LOADING  ) {
		check_electrification();
		// we only recalculate use_electric when load savedata older than OTRP v49.
		if(  loaded_OTRP_version<50 && is_electric && !is_loading() && state!=INITIAL && get_route()->get_count()>0  ) {
			use_electric = true;
			for( uint16 i=front()->get_route_index()-1; i<get_route()->get_count(); i++) {
				grund_t* gr = welt->lookup(get_route()->at(i));
				if(  gr  ) {
					schiene_t const* const sch = obj_cast<schiene_t>(gr->get_weg(front()->get_waytype()));
					if(  sch && !sch->is_electrified()  ){
						use_electric = false;
					}
				}
			}
		}
		// update all child's use_electric flag
		convoihandle_t c = get_coupling_convoi();
		while( use_electric && c.is_bound() ){
			c->use_electric = use_electric;
			c = c->get_coupling_convoi();
		}
		calc_min_top_speed();
	}
	calc_speedbonus_kmh();

	// Restore track reservations after all convoy data and vehicle positions are settled.
	// Done here (not in rdwr) so all convoys are fully loaded before any reservation is
	// attempted, avoiding convoy-vs-convoy conflicts during sequential rdwr loading.
	// Skip when realignment already reserved the occupied tiles directly, and never reserve for
	// a convoy that is aboard a carrier - it left its route behind when it was taken on board.
	if(  !realign_position  &&  state!=SHIPPED  ) {
		// A try-coupling convoy waiting at a guide signal may have next_reservation_index
		// set beyond next_stop_index by a prior block_reserver(1001) call. Cap it first.
		if(  is_waiting()  &&  next_coupling_index == route_t::INVALID_INDEX
		  &&  schedule != NULL  &&  schedule->get_current_entry().is_try_coupling()
		  &&  next_reservation_index > next_stop_index  ) {
			next_reservation_index = min(next_stop_index, route.get_count());
		}
		reserve_route();
	}
}


void convoi_t::repair_coupling_links_after_load( const vector_tpl<convoi_t*> &loaded )
{
	// parent_convoi is not saved, finish_rd() rebuilds it. Until then it is free to be used as
	// the "already pulled by" marker of this pass; it is cleared again at the end.
	FOR( vector_tpl<convoi_t*>, const cnv, loaded ) {
		cnv->parent_convoi = convoihandle_t();
	}

	// 1) validate every link parent -> child
	FOR( vector_tpl<convoi_t*>, const cnv, loaded ) {
		const convoihandle_t child = cnv->coupling_convoi;
		if(  !child.is_bound()  ) {
			if(  child.get_id()!=0  ) {
				dbg->error( "convoi_t::repair_coupling_links_after_load()", "%s is coupled with the non-existing convoy %u => uncoupled", cnv->get_name(), child.get_id() );
			}
			cnv->coupling_convoi = convoihandle_t();
			continue;
		}
		convoi_t *const c = child.get_rep();
		const char *reason = NULL;
		if(  c == cnv  ) {
			reason = "coupled with itself";
		}
		else if(  cnv->state == INITIAL  ) {
			// coupled in a depot: both have to stand in the same depot
			if(  c->state != INITIAL  ) {
				reason = "a convoy in a depot pulls a convoy on the map";
			}
			else if(  c->home_depot != cnv->home_depot  ) {
				reason = "the coupled convoys are in different depots";
			}
		}
		else if(  cnv->state == SHIPPED  ) {
			if(  c->state != SHIPPED  ) {
				reason = "a shipped convoy pulls a convoy that is not shipped";
			}
		}
		else {
			// the parent is on the map
			if(  c->state == INITIAL  ) {
				// the child was filed into a depot without being uncoupled. Its cars would be
				// dragged along by the parent while it is listed in the depot at the same time.
				reason = "a convoy on the map pulls a convoy in a depot";
			}
			else if(  c->state == SHIPPED  ) {
				reason = "a convoy on the map pulls a shipped convoy";
			}
			else if(  c->state != COUPLED  &&  c->state != COUPLED_LOADING  ) {
				// Both are on the map and the cars stand behind the parent, so the link is real;
				// only the child's state is wrong (e.g. EDIT_SCHEDULE while coupled).
				dbg->error( "convoi_t::repair_coupling_links_after_load()", "coupled child %s of %s has state %s => set to coupled", c->get_name(), cnv->get_name(), state_names[c->state] );
				if(  c->state == EDIT_SCHEDULE  &&  c->schedule  ) {
					c->schedule->finish_editing();
				}
				c->state = cnv->is_loading() ? COUPLED_LOADING : COUPLED;
			}
		}
		if(  !reason  &&  c->parent_convoi.is_bound()  ) {
			// the same convoy must not be pulled twice (e.g. in a depot and on the map at once);
			// the first valid parent keeps it
			dbg->error( "convoi_t::repair_coupling_links_after_load()", "%s is already pulled by %s", c->get_name(), c->parent_convoi->get_name() );
			reason = "the child is already pulled by another convoy";
		}
		if(  reason  ) {
			dbg->error( "convoi_t::repair_coupling_links_after_load()", "%s (state %s) and child %s (state %s): %s => uncoupled",
				cnv->get_name(), state_names[cnv->state], c->get_name(), state_names[c->state], reason );
			cnv->coupling_convoi = convoihandle_t();
			continue;
		}
		c->parent_convoi = cnv->self;
	}

	// 2) loops: in a closed ring every convoy has a parent, so walking up never ends
	const uint32 max_steps = loaded.get_count();
	FOR( vector_tpl<convoi_t*>, const cnv, loaded ) {
		convoihandle_t p = cnv->parent_convoi;
		uint32 steps = 0;
		while(  p.is_bound()  &&  p.get_rep() != cnv  &&  steps++ < max_steps  ) {
			p = p->parent_convoi;
		}
		if(  p.is_bound()  ) {
			// back at ourselves (or no end found): open the ring in front of us
			dbg->error( "convoi_t::repair_coupling_links_after_load()", "coupling chain of %s is a loop => uncoupled from %s", cnv->get_name(), cnv->parent_convoi->get_name() );
			cnv->parent_convoi->coupling_convoi = convoihandle_t();
			cnv->parent_convoi = convoihandle_t();
		}
	}

	// 3) orphans: a COUPLED convoy that nobody pulls would stand on the map forever
	FOR( vector_tpl<convoi_t*>, const cnv, loaded ) {
		if(  !cnv->parent_convoi.is_bound()  &&  (cnv->state == COUPLED  ||  cnv->state == COUPLED_LOADING)  ) {
			dbg->error( "convoi_t::repair_coupling_links_after_load()", "%s is coupled, but no convoy pulls it => drives alone", cnv->get_name() );
			// the same states uncouple_convoi() gives to a released child
			cnv->state = cnv->state == COUPLED_LOADING ? LOADING : ROUTING_1;
		}
	}

	FOR( vector_tpl<convoi_t*>, const cnv, loaded ) {
		cnv->parent_convoi = convoihandle_t();
	}
}


void convoi_t::cut_from_parent_convoi()
{
	if(  !parent_convoi.is_bound()  ) {
		return;
	}
	const convoihandle_t p = parent_convoi;
	const convoihandle_t head = get_most_parent_convoi();

	// The chain reserves the tiles of all its cars for the head (see reserve_route()).
	// Release the part our cars (and our children's) stand on, as uncouple_convoi() hands over.
	route_t const *r = p->get_route();
	if(  r  &&  r->get_count() > 0  &&  anz_vehikel > 0  &&  p->anz_vehikel > 0  ) {
		const uint32 from = max( find_most_child_convoi()->back()->get_route_index(), 1u ) - 1;
		const uint32 to   = min( (uint32)max( p->back()->get_route_index(), 1u ) - 1, r->get_count() );
		for(  uint32 i = from;  i < to;  i++  ) {
			const koord3d pos = r->at(i);
			if(  grund_t *gr = welt->lookup( pos )  ) {
				if(  schiene_t *sch = obj_cast<schiene_t>( gr->get_weg( p->front()->get_waytype(), r->get_corner_set(i) ) )  ) {
					if(  sch->is_reserved_by( head )  ) {
						sch->unreserve( head );
					}
				}
			}
			head->unreserve_pos( pos );
		}
	}

	p->coupling_convoi = convoihandle_t();
	if(  p->anz_vehikel > 0  ) {
		p->back()->set_last( true );
	}
	parent_convoi = convoihandle_t();
	if(  anz_vehikel > 0  ) {
		front()->set_leading( true );
	}
	head->must_recalc_min_top_speed();
	head->must_recalc_friction_weight();
}


// since now convoi states go via tool_t
void convoi_t::call_convoi_tool( const char function, const char *extra ) const
{
	tool_t *tmp_tool = create_tool( TOOL_CHANGE_CONVOI | SIMPLE_TOOL );
	cbuffer_t param;
	param.printf("%c,%u", function, self.get_id());
	if(  extra  &&  *extra  ) {
		param.printf(",%s", extra);
	}
	tmp_tool->set_default_param(param);
	welt->set_tool( tmp_tool, get_owner() );
	// since init always returns false, it is safe to delete immediately
	delete tmp_tool;
}


void convoi_t::rotate90( const sint16 y_size )
{
	record_pos.rotate90( y_size );
	home_depot.rotate90( y_size );
	route.rotate90( y_size );
	if(  schedule_target!=koord3d::invalid  ) {
		schedule_target.rotate90( y_size );
	}
	if(schedule) {
		schedule->rotate90( y_size );
	}
	for(  int i=0;  i<anz_vehikel;  i++  ) {
		fahr[i]->rotate90_freight_destinations( y_size );
	}
	// eventually correct freight destinations (and remove all stale freight)
	check_freight();
}


/**
 * Return the convoi position.
 * @return Convoi position
 */
koord3d convoi_t::get_pos() const
{
	if(anz_vehikel > 0 && fahr[0]) {
		// While aboard a carrier our own vehicles keep the stale position of the tile we left,
		// which would strand the convoy list, the minimap and "follow convoy" at the quayside.
		// Reporting the carrier's position instead lets the player watch their train cross the
		// sea, and keeps distance-based logic (nearest depot, for one) sensible.
		// resolved through the chain: a coupled child is aboard too, but only the head of the
		// chain holds the carrier link
		if(  state==SHIPPED  ) {
			const convoihandle_t carrier = get_shipping_carrier();
			if(  carrier.is_bound()  &&  carrier->get_vehicle_count() > 0  ) {
				return carrier->front()->get_pos();
			}
		}
		return state==INITIAL ? home_depot : fahr[0]->get_pos();
	}
	else {
		return koord3d::invalid;
	}
}


/**
 * Sets the name. Creates a copy of name.
 */
void convoi_t::set_name(const char *name, bool with_new_id)
{
	if(  with_new_id  ) {
		char buf[128];
		name_offset = sprintf(buf,"(%i) ",self.get_id() );
		tstrncpy(buf + name_offset, translator::translate(name, welt->get_settings().get_name_language_id()), lengthof(buf) - name_offset);
		tstrncpy(name_and_id, buf, lengthof(name_and_id));
	}
	else {
		char buf[128];
		// check if there is a id in the name string
		name_offset = sprintf(buf,"(%i) ",self.get_id() );
		if(  strlen(name) < name_offset  ||  strncmp(buf,name,name_offset)!=0) {
			name_offset = 0;
		}
		tstrncpy(buf+name_offset, name+name_offset, sizeof(buf)-name_offset);
		tstrncpy(name_and_id, buf, lengthof(name_and_id));
	}
	// now tell the windows that we were renamed
	convoi_info_t *info = dynamic_cast<convoi_info_t*>(win_get_magic( magic_convoi_info+self.get_id()));
	if (info) {
		info->update_data();
	}
	if(  in_depot()  ) {
		const grund_t *const ground = welt->lookup( get_home_depot() );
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


// length of convoi (16 is one tile)
uint32 convoi_t::get_length() const
{
	uint32 len = 0;
	for( uint8 i=0; i<anz_vehikel; i++ ) {
		len += fahr[i]->get_desc()->get_length();
	}
	return len;
}

sint32 convoi_t::get_running_cost_scaled() const
{
	return -(sint32)((base_sum_running_costs * (sint64)welt->get_settings().get_running_cost_multiplier_vehicle()) / 100l);
}


uint32 convoi_t::get_entire_convoy_length() const
{
	uint32 len = 0;
	convoihandle_t c = self;
	while(  c.is_bound()  ) {
		len += c->get_length();
		c = c->get_coupling_convoi();
	}
	return len;
}


/**
 * convoi add their running cost for traveling one tile
 */
void convoi_t::add_running_cost( const weg_t *weg )
{
	if(!get_most_parent_convoi()->front()->is_leading()) {
		// if the most parent convoy's front vehicle is not leading, do not consider running cost
		// e.g. start from station (reset vehicles)
		return;
	}
	// scale the running cost of the vehicles with the setting (in [%])
	sint64 const scaled_base_running_costs = (base_sum_running_costs * (sint64)welt->get_settings().get_running_cost_multiplier_vehicle()) / 100l;
	jahresgewinn += scaled_base_running_costs;

	if(  weg  &&  weg->get_owner()!=get_owner()  &&  weg->get_owner()!=NULL  ) {
		// running on non-public way costs toll (since running costs are positive => invert)
		sint64 toll = -(scaled_base_running_costs*welt->get_settings().get_way_toll_runningcost_percentage())/100l;
		sint64 wayobj_toll = 0;
		sint64 signal_toll = 0;
		if(  welt->get_settings().get_way_toll_waycost_percentage()  ) {
			// toll for using electricity, and signal
			grund_t *gr = welt->lookup(weg->get_pos());
			for(  int i=1;  i<gr->get_top();  i++  ) {
				obj_t *d=gr->obj_bei(i);
				if(  weg->is_electrified()  &&  get_use_electric()  ) {
					if(  wayobj_t const* const wo = obj_cast<wayobj_t>(d)  )  {
						if(  wo->get_waytype()==weg->get_waytype()  ) {
							wayobj_toll += (wo->get_desc()->get_maintenance()*welt->get_settings().get_way_toll_waycost_percentage())/100l;
							wo->get_owner()->book_toll_received( wayobj_toll, get_schedule()->get_waytype() );
						}
					}
				}
				if(  roadsign_t const* const s = obj_cast<roadsign_t>(d)  ) {
					if(  s->get_waytype() == weg->get_waytype()  ) {
						signal_toll += (s->get_desc()->get_maintenance()*welt->get_settings().get_way_toll_waycost_percentage())/100l;
						s->get_owner()->book_toll_received( signal_toll, get_schedule()->get_waytype() );
					}
				}
			}
			// now add normal way toll be maintenance
			toll += (weg->get_desc()->get_maintenance()*welt->get_settings().get_way_toll_waycost_percentage())/100l;
		}
		weg->get_owner()->book_toll_received( toll, get_schedule()->get_waytype() );
		get_owner()->book_toll_paid(         -toll-wayobj_toll-signal_toll, get_schedule()->get_waytype() );
		book( -toll-wayobj_toll-signal_toll, CONVOI_WAYTOLL);
		book( -toll-wayobj_toll-signal_toll, CONVOI_PROFIT);

	}
	// Convoy shipping: the convoys we carry pay us a toll for the ride, on the same footing as
	// a way toll - the carrier is the "way" they are travelling on. Charged here so it accrues
	// per tile travelled, exactly like the way toll above.
	book_shipping_toll();

	sint64 const sum_running_costs = scaled_base_running_costs * (welt->get_settings().is_overloading_runningcost_increase()?(sint64) max(loading_level,100) : (sint64) 100)/ (sint64) 100;

	get_owner()->book_running_costs( sum_running_costs, get_schedule()->get_waytype());

	book( sum_running_costs, CONVOI_OPERATIONS );
	book( sum_running_costs, CONVOI_PROFIT );

	total_distance_traveled ++;
	distance_since_last_stop++;

	sum_speed_limit += speed_to_kmh( min( min_top_speed, speed_limit ));
	book( 1, CONVOI_DISTANCE );
	ribi_t::ribi dir = get_most_parent_convoi()->front()->get_direction();
	sint32 const tile_length_base = ribi_t::is_bend(dir)?welt->get_settings().get_pak_diagonal_multiplier():1024;
	book( welt->get_settings().get_tile_length()*tile_length_base/1024, CONVOI_DISTANCE_METERS );
	for (uint16 i=0; i<anz_vehikel; i++) {
		book( fahr[i]->get_total_cargo(), CONVOI_TONKILO );
	}
}


/**
 * Returns residual power given power, weight, and current speed.
 * @param speed (in internal speed unit)
 * @param total_power sum of power times gear (see calculation of sum_gear_and_power)
 * @param friction_weight weight including friction of the convoy
 * @param total_weight weight of the convoy
 * @returns residual power
 */
static inline sint32 res_power(sint64 speed, sint32 total_power, sint64 friction_weight, sint64 total_weight)
{
	sint32 res = total_power - (sint32)( ( (sint64)speed * ( (friction_weight * (sint64)speed ) / 3125ll + 1ll) ) / 2048ll + (total_weight * 64ll) / 1000ll);
	return res;
}

static inline sint32 calc_limited_gear_and_power(sint64 speed, sint64 total_weight)
{
	return (sint32)( ( (sint64)speed * ( (total_weight * (sint64)speed ) / 3125ll + 1ll) ) / 2048ll + (total_weight * 64ll) / 1000ll);
}

/* Calculates (and sets) new akt_speed
 * needed for driving, entering and leaving a depot)
 */
void convoi_t::calc_acceleration(uint32 delta_t)
{
	convoihandle_t c = self;
	bool rsl = recalc_speed_limit; // Must speed limit be recalculated?
	bool rmt = recalc_min_top_speed; // Must min_top_speed be recalculated?
	bool rfw = recalc_friction_weight; // Must friction_weight be recalculated?
	while(  c.is_bound()  &&  !rsl  ) {
		rsl |= c->get_recalc_speed_limit();
		rmt |= c->get_recalc_min_top_speed();
		rfw |= c->get_recalc_friction_weight();
		c = c->get_coupling_convoi();
	}

	if(  !recalc_data  &&  !rsl  &&  !rmt  &&  !rfw  &&  !recalc_data_front  &&  (
		(sum_friction_weight == sum_gesamtweight  &&  akt_speed_soll <= akt_speed  &&  akt_speed_soll+24 >= akt_speed)  ||
		(sum_friction_weight > sum_gesamtweight  &&  akt_speed_soll == akt_speed)  )
		) {
		// at max speed => go with max speed and finish calculation here
		// at slopes/curves, only do this if there is absolutely now change
		akt_speed = akt_speed_soll;
		return;
	}

	if(  rmt  ) {
		// min_top_speed and is_electric must be recalculated.
		check_electrification();
		calc_min_top_speed();
		recalc_min_top_speed = false;
		// broadcast min_top_speed
		// is_electric must be updated only for the front convoy.
		c = coupling_convoi;
		while(  c.is_bound()  ) {
			c->set_min_top_speed(min_top_speed);
			c->reset_recalc_min_top_speed();
			c = c->get_coupling_convoi();
		}
		recalc_data = true;
	}

	// only compute this if a vehicle in the convoi hopped
	if(  recalc_data  ||  rsl  ) {
		if(  recalc_data  ) {
			sum_gesamtweight = 0;
		}
		// calculate total friction and lowest speed limit
		speed_limit = min_top_speed;

		c = self;
		while(  c.is_bound()  ) {
			for(  uint8 i=0;  i<c->get_vehicle_count();  i++  ) {
				const vehicle_t* v = c->get_vehikel(i);
				speed_limit = min( speed_limit, v->get_speed_limit() );

				if (recalc_data) {
					const uint32 total_vehicle_weight = v->get_total_weight();
					sum_gesamtweight += total_vehicle_weight;
				}
			}
			if(  c->get_schedule()->get_max_speed()>0  ) {
				// max speed of schedule is enforced.
				speed_limit = min( speed_limit, kmh_to_speed(c->get_schedule()->get_max_speed()) );
			}
			if(  c->is_carrying_convoys()  &&  recalc_data  ) {
				// Convoy shipping: what we carry rides with us, so it weighs on the engine
				// exactly as cargo does. Without this a fully laden ferry accelerates like an
				// empty one.
				sum_gesamtweight += (uint32)c->get_carried_weight();
			}
			if(  c->get_max_speed_kmh_of_convoi()>0  ) {
				// max speed of convoi is enforced.
				speed_limit = min( speed_limit, kmh_to_speed(c->get_max_speed_kmh_of_convoi()) );
			}
			c = c->get_coupling_convoi();
		}
		if(  get_yielding_quit_index() != -1 && speed_limit > kmh_to_speed(15)  ) {
			//When yielding lane, speed_limit is 15 kmph lower.
			speed_limit -= kmh_to_speed(15);
		}
		if (  in_delay_recovery  ){
			speed_limit += kmh_to_speed(5);
		}
		recalc_speed_limit = false;
		akt_speed_soll = min( speed_limit, brake_speed_soll );
	}

	if(  recalc_data  ||  rfw  ) {
		calc_sum_friction_weight();
	}

	// all calculations which is triggered by recalc_data must be above this line.
	recalc_data = false;

	if(  recalc_data_front  ) {
		// brake at the end of stations/in front of signals and crossings
		const uint32 tiles_left = 1 + get_next_stop_index() - front()->get_route_index();
		brake_speed_soll = SPEED_UNLIMITED;
		if(  tiles_left < 4  ) {
			static sint32 brake_speed_countdown[4] = {
				kmh_to_speed(25),
				kmh_to_speed(50),
				kmh_to_speed(100),
				kmh_to_speed(200)
			};
			brake_speed_soll = brake_speed_countdown[tiles_left];
		}
		akt_speed_soll = min( speed_limit, brake_speed_soll );
		recalc_data_front = false;
	}

	// more pleasant and a little more "physical" model

	// try to simulate quadratic friction
	if(sum_gesamtweight != 0) {
		/*
		 * The parameter consist of two parts (optimized for good looking):
		 *  - every vehicle in a convoi has a the friction of its weight
		 *  - the dynamic friction is calculated that way, that v^2*weight*frictionfactor = 200 kW
		 *    This means that if a vehicle is loaded heavier and/or travels faster, less
		 *    power for acceleration is available.
		 *    since delta_t can have any value, we have to scale the step size by this value.
		 *    However, there is a quadratic friction term => if delta_t is too large the calculation may get weird results
		 *
		 * but for integer, we have to use the order below and calculate actually 64*deccel, like the sum_gear_and_power
		 * since akt_speed=10/128 km/h and we want 64*200kW=(100km/h)^2*100t, we must multiply by (128*2)/100
		 * But since the acceleration was too fast, we just decelerate 4x more => >>6 instead >>8
		 */
		//sint32 deccel = ( ( (akt_speed*sum_friction_weight)>>6 )*(akt_speed>>2) ) / 25 + (sum_gesamtweight*64); // this order is needed to prevent overflows!
		//sint32 deccel = (sint32)( ( (sint64)akt_speed * (sint64)sum_friction_weight * (sint64)akt_speed ) / (25ll*256ll) + sum_gesamtweight * 64ll) / 1000ll; // intermediate still overflows so sint64
		//sint32 deccel = (sint32)( ( (sint64)akt_speed * ( (sum_friction_weight * (sint64)akt_speed ) / 3125ll + 1ll) ) / 2048ll + (sum_gesamtweight * 64ll) / 1000ll);

		// note: result can overflow sint32 and double so we use sint64. Planes are ok.
		//sint32 delta_v =  (sint32)( ( (double)( (akt_speed>akt_speed_soll?0l:sum_gear_and_power) - deccel)*(double)delta_t)/(double)sum_gesamtweight);

		// calculate sum_gear_and_power of all coupled convoys
		sint32 gear_and_power = get_sum_gear_and_power();
		c = get_coupling_convoi();
		while(c.is_bound()) {
			gear_and_power += c->get_sum_gear_and_power();
			c = c->get_coupling_convoi();
		}
		if(  max_balance_speed_convoi>0  ) {
			const sint32 limited_gear_and_power = calc_limited_gear_and_power(kmh_to_speed((sint64)max_balance_speed_convoi), sum_gesamtweight);
			gear_and_power = min(gear_and_power, limited_gear_and_power);
		}

		sint64 residual_power = res_power(akt_speed, akt_speed>akt_speed_soll? 0l : gear_and_power, sum_friction_weight, sum_gesamtweight);

		// we normalize delta_t to 1/64th and check for speed limit */
		//sint32 delta_v = ( ( (akt_speed>akt_speed_soll?0l:sum_gear_and_power) - deccel) * delta_t)/sum_gesamtweight;
		sint64 delta_v = ( residual_power * (sint64)delta_t * 1000ll) / (sint64)sum_gesamtweight;

		// we need more accurate arithmetic, so we store the previous value
		delta_v += previous_delta_v;
		delta_v = delta_v * acceleration_magnification / 100;
		previous_delta_v = (uint16) (delta_v & 0x00000FFFll);
		// and finally calculate new speed
		akt_speed = max(akt_speed_soll>>4, akt_speed+(sint32)(delta_v>>12l) );
	}
	else {
		// very old vehicle ...
		akt_speed += 16;
	}

	// obey speed maximum with additional const brake ...
	if(akt_speed > akt_speed_soll) {
		if (akt_speed > akt_speed_soll + 24) {
			akt_speed -= 24;
			if(akt_speed > akt_speed_soll+kmh_to_speed(20)) {
				akt_speed = akt_speed_soll+kmh_to_speed(20);
			}
		}
		else {
			akt_speed = akt_speed_soll;
		}
	}

	// new record?
	if(akt_speed > max_record_speed) {
		max_record_speed = akt_speed;
		record_pos = fahr[0]->get_pos().get_2d();
	}

	// broadcast new akt_speed to all coupling convoys
	c = get_coupling_convoi();
	while(  c.is_bound()  ) {
		c->set_akt_speed(akt_speed);
		c = c->get_coupling_convoi();
	}
}


/**
 * Calculates maximal possible speed.
 * Uses iterative technique to take care of integer arithmetic.
 */
sint32 convoi_t::calc_max_speed(uint64 total_power, uint64 total_weight, sint32 speed_limit)
{
	// precision is 0.5 km/h
	const sint32 tol = kmh_to_speed(1)/2;
	// bisection to find max speed
	sint32 pl,pr,pm;
	sint64 sl,sr,sm;

	// test speed_limit
	sr = speed_limit;
	pr = res_power(sr, (sint32)total_power, total_weight, total_weight);
	if (pr >= 0) {
		return (sint32)sr; // convoy can travel at speed given by speed_limit
	}
	sl = 1;
	pl = res_power(sl, (sint32)total_power, total_weight, total_weight);
	if (pl <= 0) {
		return 1; // no power to move at all
	}

	// bisection algorithm to find speed for which residual power is zero
	while (sr - sl > tol) {
		sm = (sl + sr)/2;
		if (sm == sl) break;

		pm = res_power(sm, (sint32)total_power, total_weight, total_weight);

		if (((sint64)pl)*pm <= 0) {
			pr = pm;
			sr = sm;
		}
		else {
			pl = pm;
			sl = sm;
		}
	}
	return (sint32)sl;
}


uint16 convoi_t::get_vehicle_at_length(uint32 length) const
{
	int parents_anz_vehikel = 0;
	int current_length = 0;
	convoihandle_t c = self;
	while(c.is_bound()) {
		for( int i=0;  i<c->anz_vehikel;  i++  ) {
			current_length += c->fahr[i]->get_desc()->get_length();
			if(length<current_length) {
				return i+parents_anz_vehikel;
			}
		}
		parents_anz_vehikel += c->anz_vehikel;
		c = c->get_coupling_convoi();
	}
	return parents_anz_vehikel;
}

uint16 convoi_t::get_total_vehicle_count() const
{
	uint16 total_vehicle_count = 0;
	convoihandle_t c=self;
	while(c.is_bound()) {
		total_vehicle_count += c->anz_vehikel;
		c = c->get_coupling_convoi();
	}
	return total_vehicle_count;
}


// moves all vehicles of a convoi
sync_result convoi_t::sync_step(uint32 delta_t)
{
	// still have to wait before next action?
	wait_lock -= delta_t;
	if(wait_lock > 0) {
		if(  (state==WAITING_FOR_CLEARANCE  ||  state==WAITING_FOR_CLEARANCE_ONE_MONTH  ||  state==WAITING_FOR_CLEARANCE_TWO_MONTHS)
			&&  anz_vehikel>0  &&  fahr[0]->get_waytype()==air_wt  ) {
			// an aircraft waiting in the air for its stop sinks meanwhile
			static_cast<air_vehicle_t *>(fahr[0])->vtol_hover_step(delta_t);
		}
		return SYNC_OK;
	}
	wait_lock = 0;

	switch(state) {
		case INITIAL:
			// in depot, should not be in sync list, remove
			return SYNC_REMOVE;

		case EDIT_SCHEDULE:
		case ROUTING_1:
		case DUMMY4:
		case DUMMY5:
		case NO_ROUTE:
		case CAN_START:
		case CAN_START_ONE_MONTH:
		case CAN_START_TWO_MONTHS:
		case SUSPENSION:
			// this is an async task, see step()
			break;

		case SHIPPED:
			// aboard a carrier convoy: not on the map, nothing to move. Stay in the sync list
			// so that the handle keeps working, but never touch a tile from here.
			return SYNC_OK;

		case ENTERING_DEPOT:
			break;

		case LEAVING_DEPOT:
			{
				// ok, so we will accelerate
				akt_speed_soll = max( akt_speed_soll, kmh_to_speed(30) );
				calc_acceleration(delta_t);
				sp_soll += (akt_speed*delta_t);

				// now actually move the units
				while(sp_soll>>12) {
					// Attempt to move one step.
					uint32 sp_hat = fahr[0]->do_drive(1<<YARDS_PER_VEHICLE_STEP_SHIFT);
					if(  sp_hat>0  ) {
						steps_driven++;
					}
					uint16 v_nr = get_vehicle_at_length(steps_driven>>4);
					// stop when depot reached
					if (state==INITIAL) {
						return SYNC_REMOVE;
					}
					if (state==ROUTING_1) {
						break;
					}
					if(  v_nr==get_total_vehicle_count()  ) {
						// all are moving
						steps_driven = -1;
						state = DRIVING;
						return SYNC_OK;
					}
					else if(  sp_hat==0  ) {
						// something went wrong. wait for next sync_step()
						return SYNC_OK;
					}
					// now only the right numbers
					convoihandle_t c = self;
					int c_i = 1;
					for(int i=1; i<=v_nr; i++) {
						if(c_i == c->anz_vehikel) {
							c = c->get_coupling_convoi();
							c_i = 0;
							if(!c.is_bound()) {
								break;
							}
						}
						c->fahr[c_i]->do_drive(sp_hat);
						c_i++;
					}
					sp_soll -= sp_hat;
				}
				// smoke for the engines
				next_wolke += delta_t;
				if(next_wolke>500) {
					next_wolke = 0;
					for(int i=0;  i<anz_vehikel;  i++  ) {
						fahr[i]->make_smoke();
					}
				}
			}
			break; // LEAVING_DEPOT

		case DRIVING:
			{
				calc_acceleration(delta_t);

				// now actually move the units
				sp_soll += (akt_speed*delta_t*speed_magnification/100);
				if(  fahr[0]->get_waytype()==air_wt  &&  static_cast<air_vehicle_t *>(fahr[0])->vtol_vertical_step(delta_t, sp_soll)  ) {
					// taking off or landing vertically: stands still
					akt_speed = 0;
					sp_soll = 0;
					break;
				}
				uint32 sp_hat = fahr[0]->do_drive(sp_soll);
				// stop when depot reached ...
				if(state==INITIAL) {
					return SYNC_REMOVE;
				}
				// now move the rest (so all vehikel are moving synchronously)
				convoihandle_t mc = self;
				while(  mc.is_bound()  ) {
					for(  uint8 i=(mc==self?1:0);  i<mc->get_vehicle_count();  i++  ) {
						mc->get_vehikel(i)->do_drive(sp_hat);
					}
					mc = mc->get_coupling_convoi();
				}
				// maybe we have been stopped by something => avoid wide jumps
				sp_soll = (sp_soll-sp_hat) & 0x0FFF;

				// smoke for the engines
				next_wolke += delta_t;
				if(next_wolke>500) {
					next_wolke = 0;
					mc = self;
					while(  mc.is_bound()  ) {
						for(  uint8 i=0;  i<mc->get_vehicle_count();  i++  ) {
							mc->get_vehikel(i)->make_smoke();
						}
						mc = mc->get_coupling_convoi();
					}
				}
			}
			break; // DRIVING

		case COUPLED:
		case COUPLED_LOADING:
		case WAITING_FOR_LEAVING_DEPOT:
			break;

		case LOADING:
		case SUSPENSION_LOADING:
			// loading is an async task, see laden()
			break;

		case WAITING_FOR_CLEARANCE:
		case WAITING_FOR_CLEARANCE_ONE_MONTH:
		case WAITING_FOR_CLEARANCE_TWO_MONTHS:
			// waiting is asynchronous => fixed waiting order and route search
			// (an aircraft waiting in the air for its stop sinks meanwhile)
			if(  fahr[0]->get_waytype()==air_wt  ) {
				static_cast<air_vehicle_t *>(fahr[0])->vtol_hover_step(delta_t);
			}
			break;

		case SELF_DESTRUCT:
			// see step, since destruction during a screen update may give strange effects
			break;

		default:
			dbg->fatal("convoi_t::sync_step()", "Wrong state %d!\n", state);
	}

	return SYNC_OK;
}


// a helper function of find_tiles_convoy_on()
// Returns the vehicle of the given convoy on the given tile.
// Returns NULL if there is no such vehicle.
vehicle_t* find_convoy_on_tile(grund_t* const gr, convoihandle_t cnv) {
	for(  uint8 pos=1;  pos<(volatile uint8)gr->get_top();  pos++  ) {
		vehicle_t* const nv = dynamic_cast<vehicle_t*>(gr->obj_bei(pos));
		if(  nv  &&  nv->get_convoi()->self==cnv  ) {
			return nv;
		}
	}
	return NULL;
}

/**
 * Berechne route von Start- zu Zielkoordinate
 */
bool convoi_t::drive_to()
{
	if(  anz_vehikel>0  ) {
		// Skip the next entry only if every coupled convoy has a skip section without
		// demand there (see chain_wants_stop_at_offset()).
		if(  !chain_wants_stop_at_offset(0)  ) {
			// skip next stop!
			next_stop_button_pressed();
			set_state(ROUTING_1);
			return false;
		}

		// unreserve all tiles that are covered by the train but do not contain one of the wagons,
		// otherwise repositioning of the train drive_to may lead to stray reserved tiles
		if (dynamic_cast<rail_vehicle_t*>(fahr[0])!=NULL  &&  anz_vehikel > 1) {
			// route-index points to next position in route
			// it is completely off when convoi leaves depot
			uint16 index0 = min(fahr[0]->get_route_index()-1, route.get_count());
			for(uint8 i=1; i<anz_vehikel; i++) {
				uint16 index1 = fahr[i]->get_route_index();
				for(uint16 j = index1; j<index0; j++) {
					// unreserve track on tiles between wagons
					grund_t *gr = welt->lookup(route.at(j));
					if (schiene_t *track = (schiene_t *)gr->get_weg( front()->get_waytype(), route.get_corner_set(j) ) ) {
						track->unreserve(self);
					}
				}
				index0 = min(index1-1, route.get_count());
			}
		}
		// Also for road vehicles, unreserve tiles.
		else if(road_vehicle_t* r = dynamic_cast<road_vehicle_t*>(fahr[0])) {
			r->unreserve_all_tiles();
			r->unreserve_target_halt();
		}

		koord3d start = front()->get_pos();
		koord3d ziel = schedule->get_current_entry().pos;

		const sint32 max_speed_kmh = speed_to_kmh(min_top_speed);
		const bool need_electric = needs_electrification();
		const bool is_electric = is_electrification();

		// Cache-aware route calculation: tries cache first, falls back to A* on miss or passability failure.
		// Only convoys assigned to a line use the cache, and only when the convoy's schedule
		// exactly matches the line's schedule (no extra depot entries).
		const bool use_route_cache = front()->get_waytype()!=air_wt  &&  line.is_bound()  &&  schedule->get_count() == line->get_schedule()->get_count() && welt->get_settings().is_using_route_cache();
		auto cached_calc_route = [&](koord3d s, koord3d z, route_t* r, bool pass_stop) -> bool {
			if (use_route_cache) {
				const uint8 entry_idx = schedule->get_current_stop();
				const uint16 cnv_len = pass_stop ? 0 : get_entire_convoy_length();
				if(is_electric) {
					route_t *cached = welt->get_route_cache().find(
							line, entry_idx, s, z, max_speed_kmh, cnv_len, true);
					if (cached  &&  cached->is_passable(welt, fahr[0], true)) {
						*r = *cached;
						r->set_start_heading(ribi_t::none); // not used by a cached route, must not linger
						set_use_electric(true);
						return true;
					}
					if (cached) {
						welt->get_route_cache().remove(line, entry_idx, s, z, max_speed_kmh, cnv_len, true);
					}
				}
				if(!need_electric) {
					// no electric route found
					route_t *cached = welt->get_route_cache().find(
							line, entry_idx, s, z, max_speed_kmh, cnv_len, false);
					if (cached  &&  cached->is_passable(welt, fahr[0], false)) {
						*r = *cached;
						r->set_start_heading(ribi_t::none); // not used by a cached route, must not linger
						set_use_electric(false);
						return true;
					}
					if (cached) {
						welt->get_route_cache().remove(line, entry_idx, s, z, max_speed_kmh, cnv_len, false);
					}
				}
			}
			const bool ok = fahr[0]->calc_route(s, z, max_speed_kmh, r, pass_stop);
			if (ok  &&  use_route_cache) {
				const uint8 entry_idx = schedule->get_current_stop();
				const uint16 cnv_len = pass_stop ? 0 : get_entire_convoy_length();
				welt->get_route_cache().add(line, entry_idx, s, z, max_speed_kmh, cnv_len, use_electric, *r);
			}
			return ok;
		};

		// avoid stopping mid-halt
		if(  start==ziel  ) {
			halthandle_t halt = haltestelle_t::get_stoppable_halt(ziel,get_owner(),front()->get_waytype());
			if(  halt.is_bound()  &&  route.is_contained(start)  ) {
				for(  uint32 i=route.index_of(start);  i<route.get_count();  i++  ) {
					grund_t *gr = welt->lookup(route.at(i));
					if(  gr  && gr->get_halt()==halt  ) {
						ziel = gr->get_pos();
					}
					else {
						break;
					}
				}
			}
		}

		// the heading with which we entered our tile tells on which leg we stand, if it carries two
		// same-waytype disjoint diagonal legs (taken from the old route, so before it is replaced)
		route.set_start_heading( front()->get_current_travel_dir() );

		// unreserve old route before replacing; required for cache-hit path where calc_route() (which also unreserves) is skipped
		unreserve_route();

		if(  !cached_calc_route( start, ziel, &route, schedule->get_current_entry().is_pass_stop() )  ) {
			if(  state != NO_ROUTE  ) {
				state = NO_ROUTE;
				get_owner()->report_vehicle_problem( self, ziel );
			}
			// route_t::calc_route() left a 1-tile [start] stub route; the vehicles still
			// carry their previous, larger route_index. Clamp it so nothing over-runs
			// route_t::at() while the convoy waits for a retry.
			for(  convoihandle_t c = self;  c.is_bound();  c = c->get_coupling_convoi()  ) {
				for(  uint8 i = 0;  i < c->anz_vehikel;  i++  ) {
					c->fahr[i]->clamp_route_index();
				}
			}
			// wait 25s before next attempt
			wait_lock = 25000;
		}
		else {
			// if change direction at waypoint, we must reverse coupling here!
			grund_t *gr=welt->lookup(start);
			if(  env_t::reversible_waytype(front()->get_waytype())&&front()->get_waytype()!=water_wt&&!reverse_coupling_done&&state!=INITIAL&&!(gr  &&  gr->get_depot())  ) {
				// A road convoy turns around on the spot rather than reversing, so its coupling order
				// follows the schedule (reversing_coupling_needed) alone - never the driving direction.
				const bool reverse_here=front()->get_waytype()!=road_wt&&(world()->get_settings().is_default_reverse()||get_schedule()->is_reverse_default())&&((route.get_count()<2) ? false : ((ribi_type(route.at(0), route.at(1)) & front()->get_direction()) == 0 ? true : false));
				if( reversing_coupling_needed^reverse_here )
				{
					// we need reverse here!
					dbg->message("convoi_t::drive_to()","%s reverse at waypoint!",get_name());
					reverse_convoy_coupling();
					reversing_coupling_needed=reverse_here;
					get_most_parent_convoi()->reversing_coupling_needed=reverse_here;
					get_most_parent_convoi()->state==ROUTING_1;
					get_most_parent_convoi()->alte_richtung=get_most_parent_convoi()->front()->get_direction();
					get_most_parent_convoi()->check_electrification();
					return false;
				}
			}
			bool route_ok = true;
			const uint8 current_stop = schedule->get_current_stop();
			if(  fahr[0]->get_waytype() != water_wt  ) {
				air_vehicle_t *const plane = dynamic_cast<air_vehicle_t *>(fahr[0]);
				uint32 takeoff = 0, search = 0, landing = 0;
				air_vehicle_t::flight_state plane_state = air_vehicle_t::taxiing;
				if(  plane  ) {
					// due to the complex state system of aircrafts, we have to save index and state
					plane->get_event_index( plane_state, takeoff, search, landing );
				}

				// set next schedule target position if next is a waypoint
				if(  is_waypoint(schedule->get_current_entry()) && !schedule->at(current_stop).is_reverse_convoi_coupling()  ) {
					schedule_target = ziel;
				}

				// continue route search until the destination is a station
				while(  is_waypoint(schedule->get_current_entry()) && !schedule->get_current_entry().is_reverse_convoi_coupling()  ) {
					start = ziel;
					schedule->advance();
					ziel = schedule->get_current_entry().pos;

					if(  schedule->get_current_stop() == current_stop  ) {
						// looped around without finding a halt => entire schedule is waypoints.
						break;
					}

					route_t next_segment;
					// continue on the leg the route so far arrives on (two same-waytype disjoint diagonal legs)
					if(  route.get_count()>=2  ) {
						next_segment.set_start_heading( route.get_travel_dir(route.get_count()-1) );
					}
					if(  !cached_calc_route( start, ziel, &next_segment, schedule->get_current_entry().is_pass_stop() )  ) {
						// do we still have a valid route to proceed => then go until there
						if(  route.get_count()>1  ) {
							break;
						}
						// we are stuck on our first routing attempt => give up
						if(  state != NO_ROUTE  ) {
							state = NO_ROUTE;
							get_owner()->report_vehicle_problem( self, ziel );
						}
						// wait 25s before next attempt
						wait_lock = 25000;
						route_ok = false;
						break;
					}
					else {
						bool looped = false;
						if(  fahr[0]->get_waytype() != air_wt  ) {
							 // check if the route circles back on itself (only check the first tile, should be enough)
							looped = route.is_contained(next_segment.at(1));
							const grund_t *gr_next = looped ? welt->lookup(next_segment.at(1)) : NULL;
							if(  gr_next  &&  gr_next->has_two_same_waytype_ways(fahr[0]->get_waytype())  ) {
								// only the same leg closes a circle: two same-waytype disjoint diagonal
								// legs are passed one after the other on a circular route over them
								const weg_t *leg_next = gr_next->get_weg(fahr[0]->get_waytype(), next_segment.get_corner_set(1));
								looped = false;
								for(  uint32 i=0;  i<route.get_count()  &&  !looped;  i++  ) {
									looped = route.at(i)==next_segment.at(1)  &&  gr_next->get_weg(fahr[0]->get_waytype(), route.get_corner_set(i))==leg_next;
								}
							}
#if 0
							// this will forbid an eight figure, which might be clever to avoid a problem of reserving one own track
							for(  unsigned i = 1;  i<next_segment.get_count();  i++  ) {
								if(  route.is_contained(next_segment.at(i))  ) {
									looped = true;
									break;
								}
							}
#endif
						}

						if(  looped  ) {
							// proceed upto the waypoint before the loop. Will pause there for a new route search.
							break;
						}
						else {
							uint32 count_offset = route.get_count()-1;
							route.append( &next_segment);
							if(  plane  ) {
								// maybe we need to restore index
								air_vehicle_t::flight_state dummy1;
								uint32 new_takeoff, new_search, new_landing;
								plane->get_event_index( dummy1, new_takeoff, new_search, new_landing );
								if(  takeoff == 0x7FFFFFFF  &&  new_takeoff != 0x7FFFFFFF  ) {
									takeoff = new_takeoff + count_offset;
								}
								if(  landing == 0x7FFFFFFF  &&  new_landing != 0x7FFFFFFF  ) {
									landing = new_landing + count_offset;
								}
								if(  search == 0x7FFFFFFF  &&  new_search != 0x7FFFFFFF ) {
									search = new_search + count_offset;
								}
							}
						}
					}
				}

				if(  plane  ) {
					// due to the complex state system of aircrafts, we have to restore index and state
					plane->set_event_index( plane_state, takeoff, search, landing );
				}
			}

			schedule->set_current_stop(current_stop);
			if(  route_ok  ) {
				vorfahren();
				return true;
			}
		}
	}
	return false;
}


/**
 * Ein Fahrzeug hat ein Problem erkannt und erzwingt die
 * Berechnung einer neuen Route
 */
void convoi_t::suche_neue_route()
{
	drive_without_reservation=false;
	state = ROUTING_1;
	wait_lock = 0;
}


/**
 * Asynchrne step methode des Convois
 */
void convoi_t::step()
{
	if(  wait_lock > 0  ) {
		return;
	}

	// moved check to here, as this will apply the same update
	// logic/constraints convois have for manual schedule manipulation
	// A carried convoy keeps its schedule untouched until it is put ashore: its drop-off
	// point is its current schedule entry, so an update now would move or lose it.
	if (line_update_pending.is_bound()  &&  state!=SHIPPED) {
		check_pending_updates();
	}

	strasse_t* str;
	switch(state) {

		case LOADING:
		case SUSPENSION_LOADING:
			laden();
			//When loading, vehicle should not be on passing lane.
			// this runs for every waytype and the tile is not guaranteed to exist (a convoy
			// without vehicles reports koord3d::invalid), so never dereference the ground here
			str = strasse_at( get_pos() );
			if(  str  &&  str->get_overtaking_mode()!=inverted_mode  &&  str->get_overtaking_mode()!=halt_mode  &&  str->get_overtaking_mode_raw()!=passing_lane_stop_only_mode  ) set_tiles_overtaking(0);
			break;

		case DUMMY4:
		case DUMMY5:
		case SUSPENSION:
			break;

		case SHIPPED:
			// The carrier drives us; we do nothing at all until it puts us ashore.
			// Deliberately no route search, no reservation, no schedule advance.
			wait_lock = 25000;
			// Only the head of a shipped chain holds the carrier link - a coupled child is
			// aboard because its parent is. Note is_coupled() is no help here: it tests for
			// COUPLED/COUPLED_LOADING, and a carried child is SHIPPED like the rest of its
			// chain, so the parent link is what identifies it. Without this check every child
			// would see an unbound carrier on its very first step, "repair" itself into a
			// depot, and tear the coupled convoy apart.
			if(  !parent_convoi.is_bound()  &&  !carrier_convoi.is_bound()  ) {
				// The carrier vanished without running its disembark path (should not happen,
				// but a lost convoy is unrecoverable for the player, so repair it here).
				dbg->warning("convoi_t::step()","%s is SHIPPED but its carrier is gone - sending it to a depot", get_name());
				if(  !teleport_to_nearest_depot()  ) {
					self_destruct();
				}
			}
			break;

		case EDIT_SCHEDULE:
			unset_convoi_coupling_in_progress();
			// schedule window closed?
			if(schedule!=NULL  &&  schedule->is_editing_finished()) {

				set_schedule(schedule);
				schedule_target = koord3d::invalid;
				// the edited schedule may no longer start shipped here, or may want a different
				// destination, so a START_SHIPPED convoy has to register again via
				// try_start_shipping() before a carrier may take it aboard
				shipping_wait_since = 0;

				// unreserve all tiles
				unreserve_route();
				clear_reserved_tiles();

				if(  schedule->empty()  ) {
					// no entry => no route ...
					state = NO_ROUTE;
					owner->report_vehicle_problem( self, koord3d::invalid );
				}
				else {
					// Schedule changed at station
					// this station? then complete loading task else drive on
					halthandle_t h = haltestelle_t::get_stoppable_halt( get_pos(), get_owner(), front()->get_waytype()  );
					if(  h.is_bound()  &&  h==haltestelle_t::get_stoppable_halt( schedule->get_current_entry().pos, get_owner(), front()->get_waytype() )  ) {
						if (route.get_count() > 0) {
							koord3d const& pos = route.back();
							if (h == haltestelle_t::get_stoppable_halt(pos, get_owner(),front()->get_waytype())) {
								const air_vehicle_t *const air = dynamic_cast<const air_vehicle_t *>(front());
								const bool sinking = air  &&  air->is_vtol_landing()  &&  !air->is_on_ground();
								state = get_pos() == pos  &&  !sinking ? LOADING : DRIVING;
								break;
							}
						}
						else {
							if(  drive_to()  ) {
								state = DRIVING;
								break;
							}
						}
					}

					if(  schedule->get_current_entry().pos==get_pos()  ) {
						// position in depot: waiting
						grund_t *gr = welt->lookup(schedule->get_current_entry().pos);
						if(  gr  &&  gr->get_depot()  ) {
							betrete_depot( gr->get_depot() );
						}
						else {
							state = ROUTING_1;
						}
					}
					else {
						// go to next
						state = ROUTING_1;
					}

					// release departure slot if needed.
					// h is found from the front vehicle. If it is not on the platform, release_departure_slot() finds the halt.
					release_departure_slot(h);
				}
			}
			break;

		case ROUTING_1:
			{
				vehicle_t* v = fahr[0];

				if(  schedule->empty()  ) {
					state = NO_ROUTE;
					owner->report_vehicle_problem( self, koord3d::invalid );
				}
				else {
					// check first, if we are already there:
					assert( schedule->get_current_stop()<schedule->get_count()  );
					if(  v->get_pos()==schedule->get_current_entry().pos  ) {
						ziel_erreicht();
						break;
					}
					// now calculate a new route
					drive_to();
					// finally, was there a record last time?
					if(max_record_speed>welt->get_record_speed(fahr[0]->get_waytype())) {
						welt->notify_record(self, max_record_speed, record_pos);
					}
				}
			}
			break;

		case NO_ROUTE:
			clear_reserved_tiles();
			unset_convoi_coupling_in_progress();
			unreserve_route();
			// stuck vehicles
			if (schedule->empty()) {
				// no entries => no route ...
			}
			else {
				// now calculate a new route
				drive_to();
			}
			break;

		case CAN_START:
		case CAN_START_ONE_MONTH:
		case CAN_START_TWO_MONTHS:
			{
				vehicle_t* v = fahr[0];

				sint32 restart_speed = -1;
				if(  v->can_enter_tile( restart_speed, 0 )  ) {
					// can reserve new block => drive on
					state = (steps_driven>=0) ? LEAVING_DEPOT : DRIVING;
					if(haltestelle_t::get_stoppable_halt(v->get_pos(),owner,v->get_waytype()).is_bound()) {
						v->play_sound();
					}
				}
				else if(  steps_driven==0  ) {
					// on rail depot tile, do not reserve this
					if(  grund_t *gr = welt->lookup(fahr[0]->get_pos())  ) {
						if (schiene_t* const sch0 = obj_cast<schiene_t>(gr->get_weg(fahr[0]->get_waytype(), fahr[0]->get_current_corner_set()))) {
							sch0->unreserve(fahr[0]);
						}
					}
				}
				if(restart_speed>=0) {
					akt_speed = restart_speed;
				}
				if(  fahr[0]->get_waytype()==road_wt  ) {
					// a road convoy is not necessarily standing on a road: get_pos() reports the
					// carrier's tile while the convoy is shipped, the tile may be gone after
					// loading a savegame, and a depot convoy reports its home depot. Without a
					// road there is no overtaking mode to react to, so just leave the lane as is.
					const strasse_t* str0 = strasse_at( get_pos() );
					sint8 overtaking_mode = str0 ? str0->get_overtaking_mode() : (sint8)oneway_mode;
					if(  str0  &&  (state==CAN_START  ||  state==CAN_START_ONE_MONTH)  &&  overtaking_mode>oneway_mode  &&  overtaking_mode!=inverted_mode  &&  str0->get_overtaking_mode_raw()!=passing_lane_stop_only_mode  &&  !reversing_lane_hold  ) {
						set_tiles_overtaking( 0 );
					}
				}
			}
			break;

		case WAITING_FOR_CLEARANCE_ONE_MONTH:
		case WAITING_FOR_CLEARANCE_TWO_MONTHS:
		case WAITING_FOR_CLEARANCE:
			{
				sint32 restart_speed = -1;
				if(  fahr[0]->can_enter_tile( restart_speed, 0 )  ) {
					state = (steps_driven>=0) ? LEAVING_DEPOT : DRIVING;
				}
				if(restart_speed>=0) {
					akt_speed = restart_speed;
				}
				if(  fahr[0]->get_waytype()==road_wt  ) {
					// see above: there is not always a road under a road convoy
					const strasse_t* str0 = strasse_at( get_pos() );
					sint8 overtaking_mode = str0 ? str0->get_overtaking_mode() : (sint8)oneway_mode;
					if(  str0  &&  state!=DRIVING  &&  overtaking_mode>oneway_mode  &&  overtaking_mode!=inverted_mode  &&  str0->get_overtaking_mode_raw()!=passing_lane_stop_only_mode  &&  !reversing_lane_hold  ) {
						set_tiles_overtaking( 0 );
					}
				}
			}
			break;

		// must be here; may otherwise confuse window management
		case SELF_DESTRUCT:
			unset_convoi_coupling_in_progress();
			welt->set_dirty();
			destroy();
			return; // must not continue method after deleting this object

		case DRIVING:
			if(fahr[0]->get_waytype()==track_wt  ||  fahr[0]->get_waytype()==monorail_wt  ||  fahr[0]->get_waytype()==maglev_wt  ||  fahr[0]->get_waytype()==narrowgauge_wt) {
				rail_vehicle_t* v = dynamic_cast<rail_vehicle_t*>(fahr[0]);
				if(  v  &&  signal_check_in_step_request  ) {
					// process longblock signal judgement request
					sint32 dummy = -1;
					v->is_signal_clear(max(get_next_reservation_index()>0?get_next_reservation_index()-1:0,v->get_route_index()>0?v->get_route_index()-1:0), dummy, true);
					set_signal_check_in_step_request_invalid();
				}
			}
			break;

		case WAITING_FOR_LEAVING_DEPOT:
			// depart convoy from the depot.
			if(  grund_t *gr = welt->lookup(get_pos())  ) {
				if(  gr->get_depot()  ) {
					// Temporarily put all convoys in a depot.
					convoihandle_t c = self;
					convoihandle_t child = get_coupling_convoi();
					while( c.is_bound() ) {	
						c->uncouple_convoi();
						c->state = INITIAL;
						if(child.is_bound()) {
							c->set_coupling_convoi(child);
						}
						child = child->get_coupling_convoi();
						c = c->get_coupling_convoi();
					}
					gr->get_depot()->start_convoi(self, false);
				}
			}
			break;

		default: /* keeps compiler silent*/
			break;
	}

	// calculate new waiting time
	switch( state ) {
		// handled by routine
		case LOADING:
			break;

		// immediate action needed
		case SELF_DESTRUCT:
		case LEAVING_DEPOT:
		case ENTERING_DEPOT:
		case DRIVING:
		case DUMMY4:
		case DUMMY5:
			wait_lock = 0;
			break;

		// just waiting for action here
		case INITIAL:
			welt->sync.remove(this);
			// FALLTHROUGH
		case EDIT_SCHEDULE:
		case NO_ROUTE:
			wait_lock = max( wait_lock, 25000 );
			break;

		// Same as waiting for free way
		case ROUTING_1:
			// immediate start required
			if (wait_lock == 0) break;
			// FALLTHROUGH
		case CAN_START:
		case WAITING_FOR_CLEARANCE:
			// unless a longer wait is requested
			if (wait_lock > 2500) {
				break;
			}
		case WAITING_FOR_LEAVING_DEPOT:
			wait_lock = max( wait_lock, 500 );
			break;

		// waiting for free way, not too heavy, not to slow
		case CAN_START_ONE_MONTH:
		case WAITING_FOR_CLEARANCE_ONE_MONTH:
		case CAN_START_TWO_MONTHS:
		case WAITING_FOR_CLEARANCE_TWO_MONTHS:
			// to avoid having a convoi stuck at a heavy traffic intersection/signal, the waiting time is randomized
			wait_lock = simrand(5000)+1;
			break;
		default: ;
	}
}


void convoi_t::new_year()
{
	jahresgewinn = 0;
}


void convoi_t::new_month()
{
	// should not happen: leftover convoi without vehicles ...
	if(anz_vehikel==0) {
		DBG_DEBUG("convoi_t::new_month()","no vehicles => self destruct!");
		self_destruct();
		return;
	}
	// update statistics of average speed
	if(  maxspeed_average_count==0  ) {
		financial_history[0][CONVOI_MAXSPEED] = distance_since_last_stop>0 ? get_speedbonus_kmh() : 0;
	}
	maxspeed_average_count = 0;
	// everything normal: update histroy
	for (int j = 0; j<MAX_CONVOI_COST; j++) {
		for (int k = MAX_MONTHS-1; k>0; k--) {
			financial_history[k][j] = financial_history[k-1][j];
		}
		financial_history[0][j] = 0;
	}
	// remind every new month again
	if(  state==NO_ROUTE  ) {
		get_owner()->report_vehicle_problem( self, get_pos() );
	}
	// check for traffic jam (an aircraft waiting in the air for its stop is like a circling one)
	const air_vehicle_t *const air = anz_vehikel>0 ? dynamic_cast<const air_vehicle_t *>(fahr[0]) : NULL;
	if(  state==WAITING_FOR_CLEARANCE  &&  !(air  &&  air->is_vtol_hovering())  ) {
		state = WAITING_FOR_CLEARANCE_ONE_MONTH;
		// check, if now free ...
		// might also reset the state!
		sint32 restart_speed = -1;
		if(  fahr[0]->can_enter_tile( restart_speed, 0 )  ) {
			state = DRIVING;
		}
		if(restart_speed>=0) {
			akt_speed = restart_speed;
		}
	}
	else if(state==WAITING_FOR_CLEARANCE_ONE_MONTH) {
		// make sure, not another vehicle with same line is loading in front
		bool notify = true;
		// check, if we are not waiting for load
		if(  line.is_bound()  &&  loading_level==0  ) {
			for(  uint i=0;  i < line->count_convoys();  i++  ) {
				convoihandle_t cnv = line->get_convoy(i);
				if(  cnv.is_bound()  &&  cnv->get_state()==LOADING  &&  cnv->get_loading_level() < cnv->get_loading_limit()  ) {
					// convoi on this line is waiting for load => assume we are waiting behind
					notify = false;
					break;
				}
			}
		}
		if(  notify  ) {
			get_owner()->report_vehicle_problem( self, koord3d::invalid );
		}
		state = WAITING_FOR_CLEARANCE_TWO_MONTHS;
	}
	// penalty fine for convoys blocked for two or more months
	if(  state == WAITING_FOR_CLEARANCE_TWO_MONTHS  &&  welt->get_settings().get_penalty_wait_for_two_month()  ) {
		sint64 pax_revenue = 0;
		for(  uint i = 0;  i < anz_vehikel;  i++  ) {
			if(  fahr[i]->get_cargo_type()->get_catg_index() == 0  ) {
				sint64 freight_revenue = ware_t::calc_revenue(fahr[i]->get_cargo_type(), fahr[i]->get_waytype(), speed_to_kmh(get_min_top_speed()));
				pax_revenue += fahr[i]->get_total_cargo() * freight_revenue;
			}
		}
		if(  pax_revenue > 0  ) {
			waytype_t wt = fahr[0]->get_waytype();
			// penalty = (pax * revenue) * month_length * kmh_to_speed(100), normalised by >> 20, rounded value in cents
			sint64 penalty = ((pax_revenue * (sint64)welt->ticks_per_world_month * (sint64)kmh_to_speed(100) >> 20) + 1500ll) / 3000ll;
			player_t *public_player = welt->get_public_player();
			public_player->book_toll_received( penalty, wt );
			get_owner()->book_toll_paid( -penalty, wt );
			book( -penalty, CONVOI_WAYTOLL );
			book( -penalty, CONVOI_PROFIT );
		}
	}
	// check for traffic jam
	if(state==CAN_START) {
		state = CAN_START_ONE_MONTH;
	}
	else if(state==CAN_START_ONE_MONTH  ||  state==CAN_START_TWO_MONTHS  ) {
		get_owner()->report_vehicle_problem( self, koord3d::invalid );
		state = CAN_START_TWO_MONTHS;
	}
	// check for obsolete vehicles in the convoi
	if(!has_obsolete  &&  welt->use_timeline()) {
		// convoi has obsolete vehicles?
		const int month_now = welt->get_timeline_year_month();
		has_obsolete = false;
		for(unsigned j=0;  j<get_vehicle_count();  j++ ) {
			if (fahr[j]->get_desc()->is_retired(month_now)) {
				has_obsolete = true;
				break;
			}
		}
	}
	// book fixed cost as running cost
	book( sum_fixed_costs, CONVOI_OPERATIONS );
	book( sum_fixed_costs, CONVOI_PROFIT );
	// since convois can be in the depot, the waytypewithout schedule is determined from the vechile (if there)
	// one can argue that convois in depots should not cost money ...
	waytype_t wtyp = ignore_wt;
	if(  schedule_t* s = get_schedule()  ) {
		wtyp = s->get_waytype();
	}
	else if(  !fahr.empty()  ) {
		wtyp = fahr[0]->get_waytype();
	}
	get_owner()->book_running_costs( sum_fixed_costs, wtyp );
	jahresgewinn += sum_fixed_costs;

	// update departure slot if ticks is updated (avoid overflow)
	if(  welt->get_ticks()<welt->ticks_per_world_month && (scheduled_departure_time!=0)  ) {
		scheduled_departure_time %= welt->ticks_per_world_month;
	}
}


void convoi_t::betrete_depot(depot_t *dep, bool is_loading)
{
	section_decisions.clear();

	// Convoy shipping: anything still aboard has to be dealt with before we file ourselves
	// away. This is done here rather than by forbidding depot entry for a loaded carrier:
	// there are many ways into a depot (the depot tool, the schedule, send_to_depot*, player
	// liquidation, save/load repair) and a single missed one would leak or crash a convoy.
	if(  is_carrying_convoys()  ) {
		disembark_all_forced();
	}

	// A coupled child must never be filed away alone: the parent would keep pulling our cars
	// while we are listed in the depot, i.e. the same convoy would exist twice. Callers are
	// expected to send the head of the chain; if one does not, release us from the parent first.
	if(  parent_convoi.is_bound()  ) {
		dbg->error( "convoi_t::betrete_depot()", "%s is pulled by %s => uncoupled before entering the depot", get_name(), parent_convoi->get_name() );
		parent_convoi->uncouple_convoi();
	}

	// A depot only takes convoys of its own player and of a waytype it accepts. A chain of
	// several companies has to be split, otherwise another player's convoy would be filed
	// away in our depot (and sold, edited or started from there by us). Callers are not
	// reliable about this: send_to_specific_depot() and arriving by schedule never checked,
	// and a convoy coming off a ship is teleported here with its whole chain.
	// Not while loading a game: the saved depot lists are taken as they are.
	if(  !is_loading  ) {
		convoihandle_t prev = self;
		for(  convoihandle_t k = coupling_convoi;  k.is_bound();  prev = k, k = k->get_coupling_convoi()  ) {
			if(  k->get_owner() == dep->get_owner()  &&  k->anz_vehikel > 0  &&  dep->can_accept_waytype( k->front()->get_desc()->get_waytype() )  ) {
				continue;
			}
			// aboard a carrier, or teleported: its cars stand on no tile
			const bool on_map = k->anz_vehikel > 0  &&  !k->front()->get_flag( obj_t::not_on_map );
			const convoihandle_t rest = prev->uncouple_convoi( on_map );
			dbg->message( "convoi_t::betrete_depot()", "%s cannot enter the depot at %s of %s => uncoupled from %s",
				rest->get_name(), dep->get_pos().get_str(), get_name(), prev->get_name() );
			if(  on_map  ) {
				// It stays on the map and runs on by itself. Another company's depot is no stop
				// for it, so drop the entry send_to_depot*() put into the whole chain's schedules.
				for(  convoihandle_t r = rest;  r.is_bound();  r = r->get_coupling_convoi()  ) {
					schedule_t *s = r->get_schedule();
					bool removed = false;
					for(  int i = s ? s->get_count()-1 : -1;  i >= 0  &&  s->get_count() > 1;  i--  ) {
						if(  s->at(i).pos == dep->get_pos()  ) {
							s->set_current_stop( i );
							s->remove();
							removed = true;
						}
					}
					if(  removed  ) {
						r->set_schedule( s );
					}
				}
				cbuffer_t buf;
				buf.printf( translator::translate("%s was uncoupled from %s: it cannot enter that depot."), rest->get_name(), prev->get_name() );
				welt->get_message()->add_message( buf, rest->get_pos().get_2d(), message_t::warnings, PLAYER_FLAG|rest->get_owner()->get_player_nr(), IMG_EMPTY );
			}
			else {
				// No tile to stay on: it goes to a depot of its own owner. Only a safety net -
				// teleport_to_nearest_depot() unchains such chains before it calls us.
				dbg->warning( "convoi_t::betrete_depot()", "off-map %s reached the depot still coupled", rest->get_name() );
				send_offmap_chain_to_depots( rest );
			}
			// rest and everything behind it is gone from our chain now
			break;
		}
	}

	// first remove reservation, if train is still on track
	unreserve_route();
	clear_reserved_tiles();

	// remove vehicles from world data structure
	convoihandle_t c = self;
	convoihandle_t child = c->get_coupling_convoi();
	const bool coupling_arrived_depot = child.is_bound();
	while(c.is_bound()) {
		// a coupled child may be a carrier too; the head's cargo was handled above
		if(  c != self  &&  c->is_carrying_convoys()  ) {
			c->disembark_all_forced();
		}
		c->uncouple_convoi();
		if( c->reversed ) {
			// reversing in depot flag is recorded in c->reversing_needed
			c->reverse_vehicles();
			c->reversing_needed = true;
		}
		dbg->message("convoi_t::betrete_depot()","%s reach_depot",c->get_name());
		for(unsigned i=0; i<c->anz_vehikel; i++) {
			vehicle_t* v = c->fahr[i];

			grund_t* gr = welt->lookup(v->get_pos());
			if(gr) {
				// remove from blockstrecke
				v->set_last(true);
				v->leave_tile();
				if(  crossing_t* cr = gr->get_crossing()  ) {
					cr->release_crossing(v);
				}
				v->set_flag( obj_t::not_on_map );
			}
		}

		destroy_win( magic_convoi_info+c.get_id() );

		c->maxspeed_average_count = 0;
		c->state = INITIAL;
		dep->convoi_arrived(c, !is_loading  &&  get_schedule(), coupling_arrived_depot);
		if(child.is_bound()) {
			c->coupling_convoi = child;
			child = child->get_coupling_convoi();
		}
		c = c->get_coupling_convoi();
	}
}


void convoi_t::start()
{
	if(state == INITIAL || state == ROUTING_1) {

		// set home depot to location of depot convoi is leaving
		if(route.empty()) {
			home_depot = fahr[0]->get_pos();
		}
		else {
			home_depot = route.front();
			fahr[0]->set_pos( home_depot );
		}
		// put the convoi on the depot ground, to get automatic rotation
		// (vorfahren() will remove it anyway again.)
		grund_t *gr = welt->lookup( home_depot );
		assert(gr);
		gr->obj_add( fahr[0] );

		// put into sync list
		// avoid duplication in sync_list
		if(  !welt->sync.is_contained(this)  ) {
			welt->sync.add(this);
		}

		alte_richtung = ribi_t::none;
		no_load = false;
		unload_all = false;

		drive_without_reservation = false;

		state = ROUTING_1;

		// recalc weight and image
		// also for any vehicle entered a depot, set_letztes is true! => reset it correctly
		sint64 restwert_delta = 0;
		for(unsigned i=0; i<anz_vehikel; i++) {
			fahr[i]->set_leading( false );
			fahr[i]->set_last( false );
			restwert_delta -= fahr[i]->calc_sale_value();
			fahr[i]->set_driven();
			restwert_delta += fahr[i]->calc_sale_value();
			fahr[i]->clear_flag( obj_t::not_on_map );
		}
		fahr[0]->set_leading( true );
		fahr[anz_vehikel-1]->set_last( true );
		// do not show the vehicle - it will be wrong positioned -vorfahren() will correct this
		fahr[0]->set_image(IMG_EMPTY);
		// update finances for used vehicle reduction when first driven
		owner->update_assets( restwert_delta, get_schedule()->get_waytype());

		// calc state for convoi
		calc_loading();
		calc_speedbonus_kmh();
		maxspeed_average_count = 0;

		if(line.is_bound()) {
			// might have changed the vehicles in this car ...
			line->recalc_catg_index();
		}
		else {
			welt->set_schedule_counter();
		}
		wait_lock = 0;

		DBG_MESSAGE("convoi_t::start()","Convoi %s wechselt von INITIAL nach ROUTING_1", name_and_id);
	}
	else {
		dbg->warning("convoi_t::start()","called with state=%s\n",state_names[state]);
	}
}


/* called, when at a destination
 * can be waypoint, depot or a stop
 * called from the first vehicle_t of a convoi */
void convoi_t::ziel_erreicht()
{
	convoihandle_t c = self;
	// broadcast alte_richtung
	while(  c.is_bound()  ) {
		c->set_alte_richtung(c->front()->get_direction());
		c = c->get_coupling_convoi();
	}

	// reset departure time in case the variable is not reset.
	scheduled_departure_time = 0;
	c = self;
	while(  c.is_bound()  ) {
		c->reset_departure_time();
		c = c->get_coupling_convoi();
	}

	// reset driving without reservation
	c = self;
	while(  c.is_bound()  ) {
		c->set_drive_without_reservation(c->get_schedule()->get_current_entry().is_drive_without_reservation());
		c = c->get_coupling_convoi();
	}

	c = self;
	while(c.is_bound()) {
		if (  c->get_schedule()->get_current_entry().is_overwrite_max_speed_kmh_of_convoi()  ) {
			c->set_max_speed_kmh_of_convoi(c->get_schedule()->get_current_entry().max_speed_kmh_of_convoi);
			c->must_recalc_speed_limit();
		}
		if (  c->get_schedule()->get_current_entry().is_overwrite_balance_speed_kmh_of_convoi()  ) {
			c->set_max_balance_speed_convoi(c->get_schedule()->get_current_entry().balance_speed_kmh_of_convoi);
		}
		c = c->get_coupling_convoi();
	}

	const vehicle_t* v = fahr[0];

	// check, what is at destination!
	const grund_t *gr = welt->lookup(v->get_pos());
	depot_t *dp = gr->get_depot();

	if(dp) {
		// ok, we are entering a depot
		cbuffer_t buf;

		// we still book the money for the trip; however, the freight will be deleted (by the vehicle in the depot itself)
		calc_gewinn();

		akt_speed = 0;
		buf.printf( translator::translate("%s has entered a depot."), get_name() );
		welt->get_message()->add_message(buf, v->get_pos().get_2d(),message_t::warnings, PLAYER_FLAG|get_owner()->get_player_nr(), IMG_EMPTY);

		betrete_depot(dp);
		wait_lock = 0;
		return;
	}

	register_journey_time();
	// set arrived time
	c = self;
	while(c.is_bound()) {
		c->change_line_to_next_if_needed();
		c->set_time_last_arrived(world()->get_ticks());
		c = c->get_coupling_convoi();
	}
	halthandle_t halt = haltestelle_t::get_stoppable_halt(schedule->get_current_entry().pos,owner,front()->get_waytype());

	// Road convoys claim their coupling partner while approaching, and that claim - not a scan of
	// the tiles below - decides who they couple with.
	const bool is_road_convoy = front()->get_waytype()==road_wt;

	// check for coupling
	if(  next_coupling_index!=route_t::INVALID_INDEX  &&  next_coupling_index<=v->get_route_index()  ) {
		const uint16 route_index = v->get_route_index();
		// compute search depth
		uint32 max_length_steps = convoi_coupling_in_progress.is_bound()?max((uint32)convoi_coupling_in_progress->front()->get_desc()->get_length_in_steps(), (uint32)convoi_coupling_in_progress->back()->get_desc()->get_length_in_steps()):255;
		const uint8 depth = (uint8)(max_length_steps / vehicle_base_t::get_diagonal_vehicle_steps_per_tile()) + 1;
		const uint8 grc_count = depth + 2;
		const grund_t* grc[grc_count];  // depth is at most ~16 for any realistic vehicle
		grc[0] = gr;
		// for diagonal stops(tile length can be shorter than vehicle length!)
		for(  uint8 k = 1;  k < grc_count;  k++  ) {
			grc[k] = (route_index + k - 1) >= get_route()->get_count() ? NULL : welt->lookup(get_route()->at(route_index + k - 1));
		}
		// find convoy to couple with
		// convoy can be on the next tile of coupling_index.
		for(  uint8 i=0;  i<grc_count;  i++  ) {
			const grund_t* g = grc[i];
			if(  !g  ) {
				continue;
			}
			for(  uint8 pos=1;  pos<(volatile uint8)g->get_top();  pos++  ) {
				vehicle_t* const v = dynamic_cast<vehicle_t*>(g->obj_bei(pos));
				if(  !v  ||  !can_start_coupling(v->get_convoi())  ||  !v->get_convoi()->is_loading()  ) {
					continue;
				}
				if(  is_road_convoy  &&  v->get_convoi()->self != get_convoi_coupling_in_progress()  ) {
					// Road convoys pick their partner while approaching (road_vehicle_t::can_couple()),
					// which also decided the lane we changed to. Only that partner is valid here -
					// another convoy on this tile may well be standing on the other lane.
					continue;
				}
				if(  !get_convoi_coupling_in_progress().is_bound()  ) {
					// we can skip this checklist if it already knows the coupling target convoy.
					// if there are many convoys in the same tile, the coupled convoy is the front or end convoy!
					if(  (   (v->get_direction()&front()->get_direction())==0  &&  v->get_convoi()->is_coupled()  )  ||  (  (v->get_direction()&self->front()->get_direction())!=0  &&  v->get_convoi()->get_coupling_convoi().is_bound()  )  ) {
						continue;
					}
				} else if (v->get_convoi()->self != get_convoi_coupling_in_progress()) {
					continue;
				}
				// there is a suitable waiting convoy for coupling -> this is coupling point.
				akt_speed = 0;
				if(  halt.is_bound() &&  gr->get_weg_ribi_unmasked(v->get_waytype())!=0  ) {
					halt->book(1, HALT_CONVOIS_ARRIVED);
					c = self;
					while(  c.is_bound()  ) {
						c->set_akt_speed(0);
						c->set_arrived_time(world()->get_ticks());
						if(  c->get_schedule()->get_current_entry().is_wait_for_other_convoy()  ) {
							c->set_waiting_for_departure_allowance_by_other_convoy(true);
						}
						if(  c->get_schedule()->get_current_entry().is_wait_allow_convoy_departure()  &&  c->get_schedule()->get_current_entry().get_allow_depart_line().is_bound()  ) {
							c->set_waiting_for_departure_make_another_convoy_depart(true);
						}
						c = c->get_coupling_convoi();
					}
				}
				// First, the waiting convoy is set as parent
				convoihandle_t temp_parent_convoi;
				if(  !v->get_convoi()->is_coupled() && v->get_convoi()->get_coupling_convoi().is_bound()  ) {
					temp_parent_convoi = v->get_convoi()->find_most_child_convoi();
					v->get_convoi()->reverse_convoy_coupling();
				} else {
					temp_parent_convoi = v->get_convoi()->get_most_parent_convoi();
				}
				v->get_convoi()->couple_convoi(self);
				unset_convoi_coupling_in_progress();
				wait_lock = 0;
				set_next_coupling(route_t::INVALID_INDEX, 0);
				v->get_convoi()->set_coupling_done(true);
				coupling_done = true;
				temp_parent_convoi->check_and_set_coupling_done_over_length();
				check_electrification();
				return;
			}
		}
		// convoy to couple with is not found!
		set_next_coupling(route_t::INVALID_INDEX, 0);
		unset_convoi_coupling_in_progress();
	}

	// Water vehicle TRY_COUPLING: couple at stop without signal-based route reservation.
	// can_enter_tile() already did the (route-search-based, so step-only) work of finding a
	// waiting partner reachable in the same body of water and recorded it in
	// convoi_coupling_in_progress; here we only re-check that it is still there and still
	// waiting - is_same_waterway() must NOT be called again here, since ziel_erreicht() can
	// run from sync_step and route calculation is only safe in step.
	if(  front()->get_waytype() == water_wt
	  &&  schedule->get_current_entry().is_try_coupling()
	  &&  !coupling_done  ) {
		convoihandle_t cc = get_convoi_coupling_in_progress();
		if(  cc.is_bound()  &&  can_start_coupling(cc.get_rep())  &&  cc->is_loading()  ) {
			akt_speed = 0;
			if(  halt.is_bound()  &&  gr->get_weg_ribi_unmasked(front()->get_waytype()) != 0  ) {
				halt->book(1, HALT_CONVOIS_ARRIVED);
				c = self;
				while(  c.is_bound()  ) {
					c->set_akt_speed(0);
					c->set_arrived_time(world()->get_ticks());
					if(  c->get_schedule()->get_current_entry().is_wait_for_other_convoy()  ) {
						c->set_waiting_for_departure_allowance_by_other_convoy(true);
					}
					if(  c->get_schedule()->get_current_entry().is_wait_allow_convoy_departure()  &&  c->get_schedule()->get_current_entry().get_allow_depart_line().is_bound()  ) {
						c->set_waiting_for_departure_make_another_convoy_depart(true);
					}
					c = c->get_coupling_convoi();
				}
			}
			// For water vehicles: trying convoy (self) is the most-parent;
			// swap parent/child if the schedule entry has REVERSE_COUPLING set.
			// Always attach at the TAIL of the target chain so existing children are not orphaned.
			convoihandle_t temp_parent_convoi;
			if(  schedule->get_current_entry().is_reverse_convoi_coupling()  ) {
				// trying becomes child: append trying chain at the tail of the waiting chain
				temp_parent_convoi = cc->get_most_parent_convoi();
				cc->find_most_child_convoi()->couple_convoi(self);
				reverse_coupling_done=true;
			}
			else {
				// trying is parent: append waiting chain at the tail of the trying chain
				temp_parent_convoi = self;
				self->find_most_child_convoi()->couple_convoi(cc->get_most_parent_convoi());
			}
			wait_lock = 0;
			cc->set_coupling_done(true);
			coupling_done = true;
			unset_convoi_coupling_in_progress();
			temp_parent_convoi->check_and_set_coupling_done_over_length();
			check_electrification();
			return;
		}
	}

	// no depot reached, no coupling, check for stop!
	// The way test only asks whether there is a way of ours here at all, so it has to use the
	// unmasked ribi: one-way signs, signals and a road's one-way overtaking mode mask out
	// directions, and on a dead-end stop (a quay ramp, a terminus) they can mask out every
	// direction. The masked ribi is then 0 and a perfectly good stop was taken for a
	// waypoint - the schedule advanced on the spot, so e.g. a START_SHIPPED convoy never
	// waited for its carrier.
	// a VTOL aircraft also stops on a way tile without any connection (there is no direction to check)
	const air_vehicle_t *const air = dynamic_cast<const air_vehicle_t *>(v);
	const bool vtol_stop = air  &&  air->is_vtol_stop(gr)  &&  gr->hat_weg(air_wt);
	if(  halt.is_bound() &&  (gr->get_weg_ribi_unmasked(v->get_waytype())!=0  ||  vtol_stop) && !schedule->get_current_entry().is_pass_stop()  ) {
		// seems to be a stop, so book the money for the trip
		halt->book(1, HALT_CONVOIS_ARRIVED);
		c = self;
		while(  c.is_bound()  ) {
			c->set_akt_speed(0);
			c->set_state(c==self ? LOADING : COUPLED_LOADING);
			c->set_arrived_time(world()->get_ticks());
			if(  c->get_schedule()->get_current_entry().is_wait_for_other_convoy()  ) {
				c->set_waiting_for_departure_allowance_by_other_convoy(true);
			}
			if(  c->get_schedule()->get_current_entry().is_wait_allow_convoy_departure()  &&  c->get_schedule()->get_current_entry().get_allow_depart_line().is_bound()  ) {
				c->set_waiting_for_departure_make_another_convoy_depart(true);
			}
			c = c->get_coupling_convoi();
		}
		check_and_set_coupling_done_over_length();
	}
	else {
		// Neither depot nor station: waypoint
		// check the reverse coupling order at this waypoint
		if(  get_schedule()->get_current_entry().is_reverse_convoi_coupling()  ) {
			reversing_coupling_needed=true;
		}
		c = self;
		// advance schedule for all coupling convoys.
		// If uncoupled first, the leading convoy may get in the way and the coupled convoy may not be able to arrive at the waypoint.
		// So, we advance all convoys' schedules first, and check can continue coupling after advancing schedules.
		while(  c.is_bound()  ) {
			if(c->get_schedule()->get_current_entry().is_reverse_convoy()) {
				c->reversing_needed=true;
			}
			c->allow_other_convoy_to_depart(haltestelle_t::get_stoppable_halt(c->get_schedule()->get_current_entry().pos, c->get_owner(), c->front()->get_waytype()));
			c->get_schedule()->advance();
			c = c->get_coupling_convoi();
		}
		// if the next stop position is different, uncouple
		c = self;
		convoihandle_t child = get_coupling_convoi(); 
		while(  child.is_bound()  ) {
			if( c->get_schedule()->get_current_entry().pos != child->get_schedule()->get_current_entry().pos ) {
				c->uncouple_convoi();
			}
			c = child;
			child = child->get_coupling_convoi();
		}
		state = ROUTING_1;
	}
	wait_lock = 0;
}


bool convoi_t::reverse_convoy_coupling_at_waypoint() 
{
	convoihandle_t c = self;
	if( !get_schedule()->get_current_entry().is_reverse_convoi_coupling() || !get_coupling_convoi().is_bound() ) {
		// do not reverse at this waypoint
		return false;	
	}
	while( c->get_coupling_convoi().is_bound() ) {
		c = c->get_coupling_convoi();
	}
	if ( c->get_schedule()->get_current_entry().is_reverse_convoi_coupling() ) {
		// the last convoy is also trying to reverse-> do not reverse at this waypoint.
		return false;
	}
	dbg->message("convoi_t::ziel_erreicht()","reversing coupling in waypoint");
	self->reverse_convoy_coupling();
	c = get_most_parent_convoi();
	while(  c.is_bound()  ) {
		if(c->get_schedule()->get_current_entry().is_reverse_convoy()) {
			c->reversing_needed=true;
		}
		c->get_schedule()->advance();
		c = c->get_coupling_convoi();
	}
	// if the next stop position is different, uncouple
	c = get_most_parent_convoi();
	convoihandle_t child = get_coupling_convoi(); 
	while(  child.is_bound()  ) {
		if( c->get_schedule()->get_current_entry().pos != child->get_schedule()->get_current_entry().pos ) {
			c->uncouple_convoi();
		}
		c = child;
		child = child->get_coupling_convoi();
	}
	get_most_parent_convoi()->state=EDIT_SCHEDULE;
	//reversing done
	return true;
}


/**
 * Wartet bis Fahrzeug 0 freie Fahrt meldet
 */
void convoi_t::warten_bis_weg_frei(sint32 restart_speed)
{
	if(!is_waiting()) {
		state = WAITING_FOR_CLEARANCE;
		wait_lock = 0;
	}
	if(restart_speed>=0) {
		// langsam anfahren
		akt_speed = restart_speed;
	}
}


bool convoi_t::add_vehikel(vehicle_t *v, bool infront)
{
DBG_MESSAGE("convoi_t::add_vehikel()","at pos %i of %i total vehikels.",anz_vehikel,fahr.get_count());
	// extend array if requested
	if(anz_vehikel == fahr.get_count()) {
		fahr.resize(anz_vehikel+1,NULL);
DBG_MESSAGE("convoi_t::add_vehikel()","extend array_tpl to %i totals.",fahr.get_count());
	}
	need_electric = true;
	// now append
	if (anz_vehikel < fahr.get_count()) {
		v->set_convoi(this);

		if(infront) {
			for(unsigned i = anz_vehikel; i > 0; i--) {
				fahr[i] = fahr[i - 1];
			}
			fahr[0] = v;
		}
		else {
			fahr[anz_vehikel] = v;
		}
		anz_vehikel ++;
		const vehicle_desc_t *info = v->get_desc();
		if(info->get_power()) {
			is_electric |= info->get_engine_type()==vehicle_desc_t::electric;
			need_electric &= info->get_engine_type()==vehicle_desc_t::electric;
		}
		sum_power += info->get_power();
		sum_gear_and_power += info->get_power()*info->get_gear();
		if (info->get_engine_type() == vehicle_desc_t::electric) {
			sum_gear_and_power_electric += info->get_power() * info->get_gear();
		}
		sum_weight += info->get_weight();
		base_sum_running_costs -= info->get_running_cost();
		sum_fixed_costs -= welt->scale_with_month_length( info->get_fixed_cost() );
		min_top_speed = min( min_top_speed, kmh_to_speed( v->get_desc()->get_topspeed() ) );
		sum_gesamtweight = sum_weight;
		calc_loading();
		freight_info_resort = true;
		// Add good_catg_index:
		if(v->get_cargo_max() != 0) {
			const goods_desc_t *ware=v->get_cargo_type();
			if(ware!=goods_manager_t::none  ) {
				goods_catg_index.append_unique( ware->get_catg_index() );
			}
		}
		// check for obsolete
		if(!has_obsolete  &&  welt->use_timeline()) {
			has_obsolete = info->is_retired( welt->get_timeline_year_month() );
		}
	}
	else {
		need_electric = (sum_gear_and_power_electric>0)&&(sum_gear_and_power==sum_gear_and_power_electric);
		return false;
	}

	// der convoi hat jetzt ein neues ende
	set_erstes_letztes();

DBG_MESSAGE("convoi_t::add_vehikel()","now %i of %i total vehikels.",anz_vehikel,fahr.get_count());
	return true;
}


vehicle_t *convoi_t::remove_vehikel_bei(uint16 i)
{
	vehicle_t *v = NULL;
	if(i<anz_vehikel) {
		v = fahr[i];
		if(v != NULL) {
			for(unsigned j=i; j<anz_vehikel-1u; j++) {
				fahr[j] = fahr[j + 1];
			}

			v->set_convoi(NULL);

			--anz_vehikel;
			fahr[anz_vehikel] = NULL;

			const vehicle_desc_t *info = v->get_desc();
			sum_power -= info->get_power();
			sum_gear_and_power -= info->get_power()*info->get_gear();
			if (info->get_engine_type() == vehicle_desc_t::electric) {
				sum_gear_and_power_electric -= info->get_power() * info->get_gear();
			}
			sum_weight -= info->get_weight();
			base_sum_running_costs += info->get_running_cost();
			sum_fixed_costs += welt->scale_with_month_length( info->get_fixed_cost() );
		}
		sum_gesamtweight = sum_weight;
		calc_loading();
		freight_info_resort = true;

		// der convoi hat jetzt ein neues ende
		if(anz_vehikel > 0) {
			set_erstes_letztes();
		}

		// calculate new minimum top speed
		min_top_speed = calc_min_top_speed();

		// check for obsolete
		if(has_obsolete) {
			has_obsolete = false;
			const int month_now = welt->get_timeline_year_month();
			for(unsigned i=0; i<anz_vehikel; i++) {
				has_obsolete |= fahr[i]->get_desc()->is_retired(month_now);
			}
		}

		recalc_catg_index();

		// still requires electrifications?
		if(is_electric||need_electric) {
			is_electric = false;
			need_electric = true;
			for(unsigned i=0; i<anz_vehikel; i++) {
				if(fahr[i]->get_desc()->get_power()) {
					is_electric |= fahr[i]->get_desc()->get_engine_type()==vehicle_desc_t::electric;
					need_electric &= fahr[i]->get_desc()->get_engine_type()==vehicle_desc_t::electric;
				}
			}
			need_electric&=is_electric;
		}
	}
	return v;
}


// recalc what good this convoy is moving
void convoi_t::recalc_catg_index()
{
	goods_catg_index.clear();

	for(  uint8 i = 0;  i < get_vehicle_count();  i++  ) {
		// Only consider vehicles that really transport something
		// this helps against routing errors through passenger
		// trains pulling only freight wagons
		if(get_vehikel(i)->get_cargo_max() == 0) {
			continue;
		}
		const goods_desc_t *ware=get_vehikel(i)->get_cargo_type();
		if(ware!=goods_manager_t::none  ) {
			goods_catg_index.append_unique( ware->get_catg_index() );
		}
	}
	/* since during composition of convois all kinds of composition could happen,
	 * we do not enforce schedule recalculation here; it will be done anyway all times when leaving the INTI state ...
	 */
}


void convoi_t::set_erstes_letztes()
{
	// anz_vehikel muss korrekt init sein
	if(anz_vehikel>0) {
		fahr[0]->set_leading(true);
		for(unsigned i=1; i<anz_vehikel; i++) {
			fahr[i]->set_leading(false);
			fahr[i - 1]->set_last(false);
		}
		fahr[anz_vehikel - 1]->set_last(true);
	}
	else {
		dbg->warning("convoi_t::set_erstes_letzes()", "called with anz_vehikel==0!");
	}
}


// remove wrong freight when schedule changes etc.
void convoi_t::check_freight()
{
	for(unsigned i=0; i<anz_vehikel; i++) {
		fahr[i]->remove_stale_cargo();
	}
	calc_loading();
	freight_info_resort = true;
}


bool convoi_t::set_schedule(schedule_t * f)
{
	if(  state==SELF_DESTRUCT  ) {
		return false;
	}
	if(  state==SHIPPED  ) {
		// the schedule of a carried convoy is frozen: its current entry is its drop-off point
		return false;
	}

	DBG_DEBUG("convoi_t::set_schedule()", "new=%p, old=%p", f, schedule);
	assert(f != NULL);

	// happens to be identical?
	if(schedule!=f) {
		// now check, we we have been bond to a line we are about to lose:
		bool changed = false;
		if(  line.is_bound()  ) {
			if(  !f->matches( welt, line->get_schedule() )  ) {
				// change from line to individual schedule
				// -> unset line now and register stops from new schedule later
				changed = true;
				unset_line();
			}
		}
		else {
			if(  !f->matches( welt, schedule )  ) {
				// merely change schedule and do not involve line
				// -> unregister stops from old schedule now and register stops from new schedule later
				changed = true;
				unregister_stops();
			}
		}
		// destroy a possibly open schedule window
		if(  schedule  &&  !schedule->is_editing_finished()  ) {
			destroy_win((ptrdiff_t)schedule);
			delete schedule;
		}
		schedule = f;
		// the section indices of the old schedule do not apply to the new one.
		// (next_stop_button_pressed() passes the same schedule: keep the decisions.)
		section_decisions.clear();
		if(  changed  ) {
			// if line is unset or schedule is changed
			// -> register stops from new schedule
			register_stops();
			welt->set_schedule_counter(); // must trigger refresh
		}
	}

	// remove wrong freight
	check_freight();

	// ok, now we have a schedule
	// If this convoy is driving and is a leading convoy, this convoy should recalculate route.
	if(  state != INITIAL && !is_coupled()  ) {
		state = EDIT_SCHEDULE;
	}
	// to avoid jumping trains
	alte_richtung = fahr[0]->get_direction();
	wait_lock = 0;
	return true;
}


schedule_t *convoi_t::create_schedule()
{
	if(schedule == NULL) {
		const vehicle_t* v = fahr[0];

		if (v != NULL) {
			schedule = v->generate_new_schedule();
			schedule->finish_editing();
		}
	}

	return schedule;
}



// Searches for the next tile occupied by a vehicle of `inspecting` starting from `g`,
// Searches for the next tile occupied by `inspecting` convoy, starting from tile `g`,
// looking in all directions except `back_dir`. When depth > 0 and a direct search fails,
// steps one tile further in each candidate direction and recurses at depth-1.
// Intermediate tiles are collected into buf[0..n-1] in outermost-first order
// (buf[0] is adjacent to g, buf[n-1] is adjacent to the found vehicle tile).
// Tiles in `searched_tiles` (the tiles already added by insert_route_convoy_on()) are never
// searched, to avoid adding the same tile again and looping forever.
koord3d const convoi_t::search_next_convoy_tile(convoihandle_t inspecting, const grund_t* g, ribi_t::ribi back_dir, uint8 depth, koord3d* buf, uint8& n, const vector_tpl<koord3d>* searched_tiles)
{
	n = 0;
	if(  !g  ) {
		return koord3d::invalid;
	}
	// direction-aware: back_dir is already the local bit on g pointing toward the rest of the
	// route/convoy, so it identifies which leg we're on when two same-waytype disjoint
	// diagonal legs coexist on g
	const weg_t* w = g->get_weg(inspecting->front()->get_waytype(), back_dir);
	ribi_t::ribi weg_dir = w ? w->get_ribi_unmasked() : ribi_t::none;

	for(  uint8 i = 0;  i < 4;  i++  ) {
		ribi_t::ribi next_dir = ribi_t::nesw[i];
		if(  (next_dir & weg_dir) == 0  ||  next_dir == back_dir  ) {
			continue;
		}
		// get_neighbour() does not set gn when it fails
		grund_t* gn = NULL;
		if(  !g->get_neighbour(gn, inspecting->front()->get_waytype(), next_dir)  ||  (searched_tiles  &&  searched_tiles->is_contained(gn->get_pos()))  ) {
			// already added tile. do not search again.
			continue;
		}
		koord3d pos = find_tiles_convoy_on(inspecting, g, next_dir);
		if(  pos != koord3d::invalid  ) {
			return pos;
		}
		if(  depth > 0  ) {
			// try one more tile in this direction (needed for diagonals or long vehicles)
			uint8 sub_n = 0;
			koord3d pos2 = search_next_convoy_tile(inspecting, gn, ribi_t::backward(next_dir), depth - 1, buf + 1, sub_n, searched_tiles);
			if(  pos2 != koord3d::invalid  ) {
				buf[0] = gn->get_pos();  // outermost intermediate (adjacent to g)
				n = 1 + sub_n;
				return pos2;
			}
		}
	}
	return koord3d::invalid;
}


// a helper function for convoi_t::vorfahren()
bool convoi_t::insert_route_convoy_on()
{
	if( route.get_count() < 2 ) {
		return false;
	}
	if(  front()->get_waytype()==water_wt  ) {
		// do not calculate position of water convoy
		return false;
	}
	koord3d pos = front()->get_pos();
	convoihandle_t inspecting = self; // reset inspecting to the first convoy
	if(welt->lookup(pos)->get_depot()) {
		return false;
	}
	else {
		// the start tile and the tiles added to the route by this function.
		// they are not searched again, to avoid an infinite loop.
		vector_tpl<koord3d> searched_tiles;
		searched_tiles.append(route.front());
		while(  inspecting.is_bound()  ) {
			// determine search depth from the longest vehicle across all coupled convoys
			uint32 max_length_steps = 0;
			for(  uint8 i = 0;  i < inspecting->get_vehicle_count();  i++  ) {
				max_length_steps = max(max_length_steps, (uint32)inspecting->get_vehikel(i)->get_desc()->get_length_in_steps());
			}
			const uint8 depth = (uint8)(max_length_steps / vehicle_base_t::get_diagonal_vehicle_steps_per_tile()) + 1;

			// if there are no connecting tiles with vehicles of this convoy, end search
			bool searching_end = false;
			while( !searching_end ) {
				const grund_t* g = welt->lookup(route.front());
				ribi_t::ribi back_dir = ribi_type(route.at(1) - route.front());
				koord3d intermediate_buf[256];
				uint8 intermediate_n = 0;
				koord3d pos_to_insert = search_next_convoy_tile(inspecting, g, back_dir, depth, intermediate_buf, intermediate_n, &searched_tiles);
				if(  pos_to_insert != koord3d::invalid  ) {
					// insert intermediate tiles outermost-first (adjacent to g first)
					for(  uint8 k = 0;  k < intermediate_n;  k++  ) {
						route.insert(intermediate_buf[k]);
						searched_tiles.append(intermediate_buf[k]);
					}
					route.insert(pos_to_insert);
					searched_tiles.append(pos_to_insert);
				} else {
					// there are no another position which is convoy on, searching end.
					searching_end = true;
				}
			}
			inspecting = inspecting->get_coupling_convoi();
		}
		// now route was constructed. we broadcast the route to the coupled convoys.
		inspecting = self->get_coupling_convoi();
		while(  inspecting.is_bound()  ) {
			inspecting->access_route()->clear();
			inspecting->access_route()->append(get_route());
			inspecting = inspecting->get_coupling_convoi();
		}
		return true;
	}
}

// a helper function for convoi_t::vorfahren()
// insert additional tiles and advance vehicles to draw in diagonal tiles
bool convoi_t::insert_route_to_draw_diagonal()
{
	if( route.get_count()<2 ) {
		// we cannot route because route is too short
		return false;
	}
	const grund_t* g = welt->lookup(route.front());
	ribi_t::ribi back_dir = ribi_type(route.at(1) - route.front());// direction which already added route
	// direction-aware: back_dir is already the local bit on g pointing toward the rest of the
	// route, so it identifies which leg we're on when two same-waytype disjoint diagonal legs
	// coexist on g
	const weg_t* w = g ? g->get_weg(front()->get_waytype(), back_dir) : NULL;
	ribi_t::ribi weg_dir = w ? w->get_ribi_unmasked() : ribi_t::none;// way direction
	if( !ribi_t::is_bend(weg_dir) || (weg_dir & back_dir)==0 ) {
		//we do not insert because this tile is not bend tile or invalid tile
		return false;
	}
	grund_t* gn_back = NULL;
	if( g->get_neighbour(gn_back, front()->get_waytype(), weg_dir-back_dir) && gn_back->get_weg(front()->get_waytype(), ribi_t::backward(weg_dir-back_dir)) ) {
		dbg->message("convoi_t::insert_route_to_draw_diagonal()","%s add (%i,%i) before (%i,%i)",get_name(),gn_back->get_pos().x,gn_back->get_pos().y,route.front().x,route.front().y);
		route.insert(gn_back->get_pos());
		return true;
	}
	return false;
}

// helper function for insert_route_convoy_on()
koord3d const convoi_t::find_tiles_convoy_on(convoihandle_t const inspecting, const grund_t* g, ribi_t::ribi next_dir) {
	grund_t* gn = NULL;
	if(  !g->get_neighbour(gn, inspecting->front()->get_waytype(), next_dir) || !gn->get_weg(front()->get_waytype())  ) {
		return koord3d::invalid;
	}
	if( find_convoy_on_tile(gn, inspecting) ) {
		return gn->get_pos();
	}
	// anything not found
	return koord3d::invalid;
}


// put the convoi on its way
void convoi_t::vorfahren()
{
	// init speed settings
	sp_soll = 0;
	if(  get_tiles_overtaking()<=0  ) {
		set_tiles_overtaking(0);
	}
	recalc_data_front = true;
	recalc_data = true;
	recalc_speed_limit = true;
	// this reversing flag is for recalculating reversing convoy's vehicle positions.
	convoihandle_t c = self;
	bool reversing_convoy_exists = false;
	while ( c.is_bound() ) {
		reversing_convoy_exists |= c->reversing_needed;
		c = c->get_coupling_convoi();
	}
	bool const old_overtaking_mode = is_overtaking();

	// is driving direction not change?
	ribi_t::ribi neue_richtung_rwr = ribi_t::backward(front()->calc_direction(route.front(), route.at(min(1, route.get_count() - 1))));
	bool const go_same_direction = (neue_richtung_rwr&alte_richtung)==0;
	if(  front()->get_waytype()==air_wt  &&  go_same_direction  ) {
		// hat_gehalten() marks an aircraft as reversed (pushback) when it leaves a stop.
		// On a stop longer than one tile it may leave forward or sideways: no pushback then.
		reversed = false;
	}
	// Whether the lane must be held across this departure. It cannot be stored in the member yet:
	// the vehicle repositioning below (move_to()/do_drive()) calls enter_tile(), which consumes the
	// flag. The member is set further down, right before can_enter_tile() runs.
	bool const hold_lane_for_reversal = reversing_needed  &&  !go_same_direction  &&  front()->get_waytype()==road_wt;
	reversing_lane_hold = false;
	vehicle_t *last_car=find_most_child_convoi()->back();
	uint8 const start_step = last_car->get_steps();
	koord3d const start_pos = front()->get_pos();


	// if this convoy already reserve tiles by longblock signal,
	// keep this reservation
	clear_reserved_tile_if_not_matching_route();

	// VTOL aircraft wait in the middle of the stop tile and lift off from there
	air_vehicle_t *const air = dynamic_cast<air_vehicle_t *>(fahr[0]);
	const bool vtol = air  &&  air->is_vtol_departure();
	const uint32 route_count = route.get_count();

	// the start position should be the last car of this convoy.
	// add the position which vehicles on to reset the position.
	// (not for VTOL: an inserted tile would shift the take off index)
	if(  !vtol  ) {
		insert_route_convoy_on();
	}

	// using last car's steps value? we also can use this value when coupling at this point.
	bool using_last_car_steps = go_same_direction;
	if(  last_car->get_pos()==route.front()  ) {
		// last car is on the front of the route->we need to check last car's direction
		ribi_t::ribi neue_richtung_rwr_back = ribi_t::backward(front()->calc_direction(route.front(), route.at(min(1, route.get_count() - 1))));
		using_last_car_steps |= ((neue_richtung_rwr_back&last_car->get_direction())==0);
	}

	// this is the position for recalculating route when reversing only image direction (not driving direction).
	c = self;
	while(  c.is_bound()  ) {
		// the back vehicles position is set.
		bool need_reverse_each_convoy = go_same_direction;
		if(  c->is_coupled()&&(go_same_direction^using_last_car_steps)  ) {
			// the front convoy go back but last convoy go same direction:
			// we need to check the exact direction for each convoy!
			if(  !c->get_coupling_convoi().is_bound()  ) {
				// we already calculated:
				need_reverse_each_convoy = using_last_car_steps;
			} else {
				need_reverse_each_convoy = c->go_same_direction_check_for_middle_convoys(get_route());
			}
		}
		if (c->reversing_needed^((world()->get_settings().is_default_reverse()||get_schedule()->is_reverse_default())&&env_t::reversible_waytype(front()->get_waytype())&&front()->get_waytype()!=water_wt&&front()->get_waytype()!=road_wt&&!need_reverse_each_convoy)){
			c->reverse_vehicles_at_halt_if_needed();
		}
		// reset uncouple done flag
		c->uncouple_done = false;
		c->reverse_coupling_done = false;
		c->reversing_coupling_needed = false;
		c->unloading_done = false;
		// leaving this stop ends any wait for a carrier here, so a START_SHIPPED convoy has to
		// register again via try_start_shipping() at its next stop before it can board
		c->shipping_wait_since = 0;
		// reset next stop index and coupling index
		c->next_stop_index = 65535;
		c->next_coupling_index = route_t::INVALID_INDEX;
		c = c->get_coupling_convoi();
	}
	c = self;
	while(  c.is_bound()  ) {
		c->set_coupling_done(false);
		c->cease_coupling_due_to_length_over=false;
		c = c->get_coupling_convoi();
	}

	koord3d k0 = route.front();
	grund_t *gr = welt->lookup(k0);
	bool at_dest = false;
	if(gr  &&  gr->get_depot()) {
		// start in depot
		convoihandle_t c = self;
		while(c.is_bound()) {
			for(unsigned i=0; i<c->anz_vehikel; i++) {
				vehicle_t* v = c->fahr[i];

				// remove from old position
				grund_t* gr = welt->lookup(v->get_pos());
				if(gr) {
					gr->obj_remove(v);
					if(crossing_t *cr = gr->get_crossing()) {
						cr->release_crossing(v);
					}
					// eventually unreserve this
					if(  schiene_t* const sch0 = obj_cast<schiene_t>(gr->get_weg(c->fahr[i]->get_waytype(), c->fahr[i]->get_current_corner_set()))  ) {
						sch0->unreserve(v);
					}
				}
				v->initialise_journey(0, true);
				// set at new position
				gr = welt->lookup(v->get_pos());
				assert(gr);
				v->enter_tile(gr);
			}
			c = c->get_coupling_convoi();
		}

		// just advances the first vehicle
		vehicle_t* v0 = fahr[0];
		v0->set_leading(false); // switches off signal checks ...
		v0->get_smoke(false);
		steps_driven = 0;
		// drive half a tile:
		c = self;
		while(c.is_bound()) {
			for(int i=0; i<c->anz_vehikel; i++) {
				c->fahr[i]->do_drive( (VEHICLE_STEPS_PER_TILE/2)<<YARDS_PER_VEHICLE_STEP_SHIFT );
			}
			c = c->get_coupling_convoi();
		}
		v0->get_smoke(true);
		v0->set_leading(true); // switches on signal checks to reserve the next route

		// until all other are on the track
		state = CAN_START;
	}
	else {
		// an inserted tile would shift the take off index of a VTOL aircraft
		bool insert_diagonal_step = !vtol  &&  steps_driven!=0 && insert_route_to_draw_diagonal();
		if(  air  &&  !vtol  ) {
			air->shift_runway_indices( route.get_count()-route_count );
		}
		// copy route to all coupling convoys in advance.
		convoihandle_t inspecting = coupling_convoi;
		while(  inspecting.is_bound()  ) {
			inspecting->access_route()->clear();
			inspecting->access_route()->append(get_route());
			inspecting = inspecting->get_coupling_convoi();
		}

		// we put all vehicles on the tiles if not still leaving depot (steps_driven!=0)
		if(  steps_driven!=0  ) {

			// start route from the beginning at index 0, place everything on start
			uint32 train_length = 0;
			inspecting = self;
			while(  inspecting.is_bound()  ) {
				train_length += inspecting->move_to(0);
				if(  inspecting->get_coupling_convoi().is_bound()  ) {
					// since move_to() returns convoy length minus last vehicle length...
					train_length += inspecting->back()->get_desc()->get_length();
					inspecting = inspecting->get_coupling_convoi();
				} else {
					break;
				}
			}
			// insert tile to draw last vehicle in diagonal way
			if( insert_diagonal_step ) {
				train_length += CARUNITS_PER_TILE;
			}
			// now inspecting represents the last convoy of all coupled convoys.

			// move one train length to the start position ...
			if(  !go_same_direction  ) {
				// in north/west direction, we leave the vehicle away to start as much back as possible
				ribi_t::ribi neue_richtung = fahr[0]->get_direction();
				if(neue_richtung==ribi_t::south  ||  neue_richtung==ribi_t::east) {
					// drive the convoi to the same position, but do not hop into next tile!
					if(  train_length%CARUNITS_PER_TILE==0  ) {
						// any space we need => just add
						train_length += inspecting->back()->get_desc()->get_length();
					}
					else {
						// limit train to front of tile
						train_length += min( (train_length%CARUNITS_PER_TILE)-1, inspecting->back()->get_desc()->get_length() );
					}
				}
				else {
					train_length += 1;
				}
				train_length = max(1,train_length);
			}

			if(  vtol  ) {
				// the last vehicle must not stay behind the start tile
				train_length = max( (uint32)(CARUNITS_PER_TILE/2), (uint32)air->get_vtol_train_length() );
			}

			// now advance all convoi until it is completely on the track
			fahr[0]->set_leading(false); // switches off signal checks ...
			uint32 dist = VEHICLE_STEPS_PER_CARUNIT*train_length<<YARDS_PER_VEHICLE_STEP_SHIFT;
			inspecting = self;
			if(  using_last_car_steps  &&  !vtol  ) {
				// we know the exact step of back vehicle.
				dist += start_step<<YARDS_PER_VEHICLE_STEP_SHIFT;
			}
			while(  inspecting.is_bound()  ) {
				for(unsigned i=0; i<inspecting->get_vehicle_count(); i++) {
					vehicle_t* v = inspecting->get_vehikel(i);

					v->get_smoke(false);
					uint32 const driven = v->do_drive( dist );
					if (i==0  &&  driven < dist) {
						// we are already at our destination
						at_dest = true;
					}
					// this gives the length in carunits, 1/CARUNITS_PER_TILE of a full tile => all cars closely coupled!
					v->get_smoke(true);

					uint32 const vlen = ((VEHICLE_STEPS_PER_CARUNIT*v->get_desc()->get_length())<<YARDS_PER_VEHICLE_STEP_SHIFT);
					if (vlen > dist) {
						break;
					}
					dist = driven - vlen;
				}
				inspecting = inspecting->get_coupling_convoi();
			}
			if(  (reversing_convoy_exists==go_same_direction)  &&  !get_coupling_convoi().is_bound()  &&  get_vehicle_count()==1  ) {
				// In case that single car bus or truck is turning around...
				if(  road_vehicle_t* rv = dynamic_cast<road_vehicle_t*>(self->front())  ) {
					rv->set_sideways_image();
				}
			}
			fahr[0]->set_leading(true);
			if(  vtol  ) {
				static_cast<air_vehicle_t *>(fahr[0])->centre_on_stop_tile();
			}
		}
		if (!at_dest) {
			state = CAN_START;
			// Vehicles already occupy route tiles; ensure reservation covers them on reload.
			set_next_reservation_index(front()->get_route_index());

			// All repositioning enter_tile() calls are done by now, so the hold can be armed here
			// without being consumed by them. road_vehicle_t::can_enter_tile() below then suppresses
			// its own traffic-lane-forcing (next_lane=-1) computation for this departure.
			reversing_lane_hold = hold_lane_for_reversal;

			// to advance more smoothly
			sint32 restart_speed = -1;
			if(  fahr[0]->can_enter_tile( restart_speed, 0 )  ) {
				// can reserve new block => drive on
				if(haltestelle_t::get_stoppable_halt(k0,owner,front()->get_waytype()).is_bound()) {
					fahr[0]->play_sound();
				}
				state = DRIVING;
			}
			if(  reversing_lane_hold  ) {
				// the convoy physically reverses instead of turning around: the same real-world
				// lane it was standing in now corresponds to the opposite overtaking state, since
				// the direction of travel flips. Force it AFTER can_enter_tile() has already run,
				// so its crash-avoid re-validation (which cannot distinguish "stale artifact" from
				// "deliberate reversal") doesn't immediately undo it.
				const strasse_t* str0 = strasse_at( front()->get_pos() );
				if(  str0==NULL  ||  str0->get_overtaking_mode() == prohibited_mode  ) {
					set_tiles_overtaking(0);
				}
				else {
					// not the fixed 3 of a real overtaking manoeuvre: the convoy is not passing
					// anybody, it only ends up on the passing lane because it reversed. It has to
					// keep that lane exactly until it has physically cleared this tile, i.e. for its
					// own length, and merge back as soon as that is safe.
					sint8 lane_tiles = calc_reversing_lane_tiles();
					// does the next hop leave the halt? (same test as road_vehicle_t::enter_tile())
					const grund_t* gr_next = welt->lookup(front()->get_pos_next());
					const bool leaving_halt = !welt->lookup(front()->get_pos())->get_halt().is_bound()
						||  !gr_next  ||  welt->lookup(front()->get_pos())->get_halt() != gr_next->get_halt();
					if(  road_vehicle_t* rv = dynamic_cast<road_vehicle_t*>(front())  ) {
						if(  leaving_halt  &&  rv->can_return_to_traffic_lane()  ) {
							// The traffic lane is free here. enter_tile() would only test this one
							// tile later - there is no tile entry on the tile the convoy is standing
							// on - and the convoy would keep the passing lane for one tile more than
							// needed. Doing the test now lets it merge back the moment it has
							// cleared this tile.
							lane_tiles = max( (sint8)1, (sint8)(lane_tiles - 1) );
						}
					}
					set_tiles_overtaking(  old_overtaking_mode ? 0 : lane_tiles  );
					if(  !old_overtaking_mode  ) {
						// ask a blocking convoy to make room instead of lingering on the passing lane.
						set_requested_change_lane(true);
					}
				}
				// The reversal flipped the lane of the whole chain, not just of this convoy: the
				// coupled children stand on the same piece of road and now drive the other way too.
				// They get no tile entry of their own here, so hand the new lane down right away -
				// otherwise they keep being drawn on the lane they had before the reversal.
				broadcast_lane_to_coupling_convois();
			}
		}
		else {
			ziel_erreicht();
		}
	}

	// finally reserve route (if needed)
	if(  fahr[0]->get_waytype()!=air_wt  &&  !at_dest  ) {
		// do not pre-reserve for airplanes
		const uint16 back_index = find_most_child_convoi()->back()->get_route_index()-1;
		for(uint16 i=back_index; i<min(get_route()->get_count(),front()->get_route_index()); i++) {
			// eventually reserve this
			if (schiene_t* const sch0 = obj_cast<schiene_t>(welt->lookup(get_route()->at(i))->get_weg(front()->get_waytype(), get_route()->get_corner_set(i)))) {
				// keep the heading, see convoi_t::finish_rd()
				sch0->reserve(self,get_route()->get_corner_set(i),get_route()->get_travel_dir(i));
			}
			else {
				break;
			}
		}
	}
	// and calculate crossing reservation.
	if(  fahr[0]->get_waytype()==track_wt  ) {
		calc_crossing_reservation();
	}

	wait_lock = 0;
	INT_CHECK("simconvoi 711");
	reversing_needed = false;
}

// a helper function for convoi_t::vorfahren()
// we only use this function BEFORE RESET VEHICLES POSITION
// Here, THEY DO NOT KNOW THE ROUTE!
bool convoi_t::go_same_direction_check_for_middle_convoys(const route_t* const &r) const
{
	if(  r->get_count()<2  ) {
		return true;
	}
	const koord3d k = front()->get_pos();
	ribi_t::ribi next_dir = ribi_t::all;
	for(uint16 i=0; i<r->get_count()-1; i++) {
		if(r->at(i)==k) {
			next_dir = front()->calc_direction(r->at(i),r->at(i+1));
			break;
		}
	}
	return (alte_richtung&next_dir)>0;
}

// a helper function for convoi_t::vorfahren()
// check reserved_tiles and clear it when the route and reserved_tiles are different.
void convoi_t::clear_reserved_tile_if_not_matching_route()
{
	if(  get_reserved_tiles().get_count()==0 || route.get_count()==0  ) {
		return;
	}
	dbg->message("convoi_t::clear_reserved_tile_if_not_matching_route()","reserved tile from %i,%i,%i, route from %i,%i,%i, count: %i vs %i",
		reserved_tiles[0].x, reserved_tiles[0].y, (int)reserved_tiles[0].z,
		route.at(0).x, route.at(0).y, (int)route.at(0).z,
		reserved_tiles.get_count(), route.get_count());
	// reserved_tiles may still begin with tiles of the *previous* route: leave_tile() removes only
	// the tiles the convoy has already left, so the tiles the standing convoy occupies - and the
	// departure tile route[0] itself - are still held. Those tiles are re-added to the route later,
	// by insert_route_convoy_on(). So first find where the new route starts inside reserved_tiles
	// instead of assuming that reserved_tiles[0] is route[1]; otherwise a reservation made by a
	// longblock signal while the train was standing at the stop is always thrown away here.
	uint32 offset = 0;
	while(  offset < reserved_tiles.get_count()  &&  reserved_tiles[offset] != route.at(0)  ) {
		offset++;
	}
	if(  offset < reserved_tiles.get_count()  ) {
		// reserved_tiles[offset] is the departure tile => the next entry corresponds to route[1]
		offset++;
	}
	else {
		// the departure tile is not reserved (reservation starts beyond it) => reserved_tiles[0] is route[1]
		offset = 0;
	}
	// reserved_tiles[offset+i] corresponds to route[i+1]:
	// reserved_tiles must cover route[1..end], i.e. at least route.get_count()-1 entries after offset.
	if( get_reserved_tiles().get_count() - offset < route.get_count() - 1u ) {
		clear_reserved_tiles();
		return;
	}
	// check reserved_tiles[offset+i] == route[i+1]
	for( uint32 i=0; i<min(get_route()->get_count()-1u, get_reserved_tiles().get_count()-offset); i++ ) {
		if( route.at(i+1) != get_reserved_tiles()[offset+i]  ) {
			dbg->warning("convoi_t::clear_reserved_tile_if_not_matching_route()","invalid reserved_tile found: %i,%i,%i vs %i,%i,%i",
				reserved_tiles[offset+i].x, reserved_tiles[offset+i].y, (int)reserved_tiles[offset+i].z,
				route.at(i+1).x, route.at(i+1).y, (int)route.at(i+1).z);
			clear_reserved_tiles();
			return;
		}
	}
}


void convoi_t::rdwr_convoihandle_t(loadsave_t *file, convoihandle_t &cnv)
{
	if(  file->is_version_atleast(112, 3)  ) {
		if(  file->get_OTRP_version() >= 55  ) {
			uint32 id = (file->is_saving()  &&  cnv.is_bound()) ? cnv.get_id() : 0;
			file->rdwr_long( id );
			if (file->is_loading()) {
				cnv.set_id( id );
			}
		}
		else {
			uint16 id = (file->is_saving()  &&  cnv.is_bound()) ? (uint16)cnv.get_id() : 0;
			file->rdwr_short( id );
			if (file->is_loading()) {
				cnv.set_id( id );
			}
		}
	}
}


void convoi_t::rdwr(loadsave_t *file)
{
	xml_tag_t t( file, "convoi_t" );

	sint32 dummy;
	sint32 owner_n = welt->sp2num(owner);

	if(file->is_saving()) {
		if(  file->is_version_less(101, 0)  ) {
			file->wr_obj_id("Convoi");
			// the matching read is in karte_t::laden(loadsave*)...
		}
	}

	// do the update, otherwise we might lose the line after save & reload
	if(file->is_saving()  &&  line_update_pending.is_bound()) {
		check_pending_updates();
	}

	simline_t::rdwr_linehandle_t(file, line);

	// we want persistent convoihandles so we can keep dialogues open in network games
	if(  file->is_loading()  ) {
		if(  file->is_version_less(112, 3)  ) {
			self = convoihandle_t( this );
		}
		else if(  file->get_OTRP_version() >= 55  ) {
			uint32 id;
			file->rdwr_long( id );
			self = convoihandle_t( this, id );
		}
		else {
			uint16 id;
			file->rdwr_short( id );
			self = convoihandle_t( this, (uint32)id );
		}
	}
	else if(  file->is_version_atleast(112, 3)  ) {
		if(  file->get_OTRP_version() >= 55  ) {
			uint32 id = self.get_id();
			file->rdwr_long( id );
		}
		else {
			uint16 id = (uint16)self.get_id();
			file->rdwr_short( id );
		}
	}

	dummy = anz_vehikel;
	file->rdwr_long(dummy);
	anz_vehikel = (uint8)dummy;

	if(file->is_version_less(99, 14)) {
		// was anz_ready
		file->rdwr_long(dummy);
	}

	file->rdwr_long(wait_lock);
	// some versions may produce broken safegames apparently
	if(wait_lock > 60000) {
		dbg->warning("convoi_t::sync_prepre()","Convoi %d: wait lock out of bounds: wait_lock = %d, setting to 60000",self.get_id(), wait_lock);
		wait_lock = 60000;
	}

	bool dummy_bool=false;
	file->rdwr_bool(dummy_bool);
	file->rdwr_player_nr(owner_n);
	file->rdwr_long(akt_speed);
	file->rdwr_long(akt_speed_soll);
	file->rdwr_long(sp_soll);
	// when we are writing for standard, we have convert some states.
	if(  !file->is_loading()  &&  loadsave_t::int_version(env_t::savegame_version_str, NULL).OTRP_version==0  ) {
		states s = state;
		if(  s==COUPLED  ) {
			s = DRIVING;
		} else if(  s==COUPLED_LOADING  ) {
			s = LOADING;
		} else if(  s==WAITING_FOR_LEAVING_DEPOT  ) {
			s = INITIAL;
		} else if(  s==SUSPENSION  ) {
			s = EDIT_SCHEDULE;
		} else if(  s==SUSPENSION_LOADING  ) {
			s = LOADING;
		} else if(  s==SHIPPED  ) {
			// standard has no notion of a convoy aboard another convoy; the vehicles are not
			// on the map, so INITIAL (in depot) is the only state that does not corrupt the save
			s = INITIAL;
		}
		file->rdwr_enum(s);
	} else if(  !file->is_loading()  &&  file->get_OTRP_version()<61  ) {
		// we add SHIPPED in v61.
		states s = state;
		if(  s==SHIPPED  ) {
			s = INITIAL;
		} else if(  file->get_OTRP_version()<55  &&  s==SUSPENSION  ) {
			s = EDIT_SCHEDULE;
		} else if(  file->get_OTRP_version()<55  &&  s==SUSPENSION_LOADING  ) {
			s = LOADING;
		}
		file->rdwr_enum(s);
	} else {
		// just read/write state
		file->rdwr_enum(state);
	}
	file->rdwr_enum(alte_richtung);

	// read the yearly income (which has since then become a 64 bit value)
	// will be recalculated later directly from the history
	if(file->is_version_less(89, 4)) {
		file->rdwr_long(dummy);
	}

	route.rdwr(file);

	if(file->is_loading()) {
		// extend array if requested (only needed for trains)
		if(anz_vehikel > fahr.get_count()) {
			fahr.resize(anz_vehikel, NULL);
		}
		owner = welt->get_player( owner_n );
		if(  file->get_OTRP_version()<63  &&  owner  ) {
			owner->book_convoi_number(1);
		}

		// sanity check for values ... plus correction
		if(sp_soll < 0) {
			sp_soll = 0;
		}
	}

	file->rdwr_str(name_and_id + name_offset, lengthof(name_and_id) - name_offset);
	if(file->is_loading()) {
		set_name(name_and_id+name_offset); // will add id automatically
	}

	koord3d dummy_pos;
	if(file->is_saving()) {
		for(unsigned i=0; i<anz_vehikel; i++) {
			file->wr_obj_id( fahr[i]->get_typ() );
			fahr[i]->rdwr_from_convoi(file);
		}
	}
	else {
		bool override_monorail = false;
		for(  uint8 i=0;  i<anz_vehikel;  i++  ) {
			obj_t::typ typ = (obj_t::typ)file->rd_obj_id();
			vehicle_t *v = 0;

			const bool first = (i==0);
			const bool last = (i==anz_vehikel-1u);
			if(override_monorail) {
				// ignore type for ancient monorails
				v = new monorail_vehicle_t(file, first, last);
			}
			else {
				switch(typ) {
					case obj_t::old_automobil:
					case obj_t::road_vehicle: v = new road_vehicle_t(file, first, last);  break;
					case obj_t::old_waggon:
					case obj_t::rail_vehicle:    v = new rail_vehicle_t(file, first, last);     break;
					case obj_t::old_schiff:
					case obj_t::water_vehicle:    v = new water_vehicle_t(file, first, last);     break;
					case obj_t::old_aircraft:
					case obj_t::air_vehicle:    v = new air_vehicle_t(file, first, last);     break;
					case obj_t::old_monorailwaggon:
					case obj_t::monorail_vehicle:    v = new monorail_vehicle_t(file, first, last);     break;
					case obj_t::maglev_vehicle:         v = new maglev_vehicle_t(file, first, last);     break;
					case obj_t::narrowgauge_vehicle:    v = new narrowgauge_vehicle_t(file, first, last);     break;
					default:
						dbg->fatal("convoi_t::convoi_t()","Can't load vehicle type %d", typ);
				}
			}

			// no matching vehicle found?
			if(v->get_desc()==NULL) {
				// will create orphan object, but better than crashing at deletion ...
				dbg->error("convoi_t::convoi_t()","Can't load vehicle and no replacement found!");
				i --;
				anz_vehikel --;
				continue;
			}

			// in very old games, monorail was a railway
			// so we need to convert this
			// freight will be lost, but game will be loadable
			if(i==0  &&  v->get_desc()->get_waytype()==monorail_wt  &&  v->get_typ()==obj_t::rail_vehicle) {
				override_monorail = true;
				vehicle_t *v_neu = new monorail_vehicle_t( v->get_pos(), v->get_desc(), v->get_owner(), NULL );
				v->discard_cargo();
				delete v;
				v = v_neu;
			}

			if(file->is_version_less(99, 4)) {
				dummy_pos.rdwr(file);
			}

			const vehicle_desc_t *info = v->get_desc();
			assert(info);

			// if we load a game from a file which was saved from a
			// game with a different vehicle.tab, there might be no vehicle
			// info
			if(info) {
				sum_power += info->get_power();
				sum_gear_and_power += info->get_power()*info->get_gear();
				if (info->get_engine_type() == vehicle_desc_t::electric) {
					sum_gear_and_power_electric += info->get_power() * info->get_gear();
				}
				sum_weight += info->get_weight();
				base_sum_running_costs -= info->get_running_cost();
				has_obsolete |= welt->use_timeline()  &&  info->is_retired( welt->get_timeline_year_month() );
				// we do not add maintenance here, the fixed costs are booked as running costs
			}

			// some versions save vehicles after leaving depot with koord3d::invalid
			if(v->get_pos()==koord3d::invalid  &&  state!=SHIPPED) {
				state = INITIAL;
			}

			// SHIPPED vehicles are aboard a carrier and belong to no tile. Putting them back on
			// the ground here would make a land convoy reappear on its last tile (typically in
			// the middle of the sea) and, worse, re-reserve the block it left behind.
			if(state!=INITIAL  &&  state!=SHIPPED) {
				grund_t *gr;
				gr = welt->lookup(v->get_pos());
				if(!gr) {
					gr = welt->lookup_kartenboden(v->get_pos().get_2d());
					if(gr) {
						dbg->error("convoi_t::rdwr()", "invalid position %s for vehicle %s in state %d (setting to %i,%i,%i)", v->get_pos().get_str(), v->get_name(), state, gr->get_pos().x, gr->get_pos().y, gr->get_pos().z );
						v->set_pos( gr->get_pos() );
					}
					else {
						dbg->fatal("convoi_t::rdwr()", "invalid position %s for vehicle %s in state %d", v->get_pos().get_str(), v->get_name(), state);
					}
					state = INITIAL;
				}
				// add to blockstrecke
				// air vehicles manage all tile reservations via block_reserver in
				// set_convoi; reserving the occupied tile here would permanently lock
				// taxiway tiles (which have no leave_tile unreservation path)
				if(v->get_waytype() != air_wt) {
					// vehicle_t::get_current_corner_set() is useless here: the vehicles are not yet
					// attached to this convoy (set_convoi() only happens in finish_rd()), so they
					// cannot reach the route. But our own route is already loaded above, so look the
					// tile up in it directly: the vehicle sits at route_index-1 (route_index indexes
					// pos_next). Verify that invariant before trusting the index.
					ribi_t::ribi corner_set = ribi_t::none;
					ribi_t::ribi travel_dir = ribi_t::none;
					const uint16 idx = v->get_route_index();
					if(  idx>=1u  &&  (uint32)idx-1u < route.get_count()  &&  route.at((uint16)(idx-1u))==v->get_pos()  ) {
						corner_set = route.get_corner_set(idx-1u);
						travel_dir = route.get_travel_dir(idx-1u);
					}
					if(schiene_t* sch = dynamic_cast<schiene_t*>(gr->get_weg(v->get_waytype(), corner_set))) {
						// with corner_set and heading a second convoy sharing this tile on a way
						// with a vehicle offset can co-reserve it again
						sch->reserve(self,corner_set,travel_dir);
					}
				}
				// add to crossing
				if(crossing_t *cr = gr->get_crossing()) {
					cr->finish_rd( file->get_OTRP_version() );	// add crossing logic if needed (as finish_rd() was not yet processed
					cr->add_to_crossing(v);
				}
				if(  gr->get_top()>253  ) {
					dbg->warning( "convoi_t::rdwr()", "cannot put vehicle on ground at (%s)", gr->get_pos().get_str() );
				}
				gr->obj_add(v);
				v->clear_flag(obj_t::not_on_map);
			}
			else {
				v->set_flag(obj_t::not_on_map);
			}

			// add to convoi
			fahr[i] = v;
		}
		sum_gesamtweight = sum_weight;
	}

	bool has_schedule = (schedule != NULL);
	file->rdwr_bool(has_schedule);
	if(has_schedule) {
		//DBG_MESSAGE("convoi_t::rdwr()","convoi has a schedule, state %s!",state_names[state]);
		const vehicle_t* v = fahr[0];
		if(file->is_loading() && v) {
			schedule = v->generate_new_schedule();
		}
		// hack to load corrupted games -> there is a schedule
		// but no vehicle so we can't determine the exact type of
		// schedule needed. This hack is safe because convois
		// without vehicles get deleted right after loading.
		// Since generic schedules are not allowed, we use a train_schedule_t
		if(schedule == 0) {
			schedule = new train_schedule_t();
		}

		// now read the schedule, we have one for sure here
		schedule->rdwr( file );
	}

	if(file->is_loading()) {
		next_wolke = 0;
		calc_loading();
	}

	calc_min_top_speed();

	// since sp_ist became obsolete, sp_soll is used modulo 65536
	sp_soll &= 65535;

	if(file->is_version_less(88, 4)) {
		// load statistics
		int j;
		for (j = 0; j<3; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
		for (j = 2; j<5; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
		for (size_t k = MAX_MONTHS; k-- != 0;) {
			financial_history[k][CONVOI_DISTANCE] = 0;
			financial_history[k][CONVOI_MAXSPEED] = 0;
			financial_history[k][CONVOI_WAYTOLL] = 0;
			financial_history[k][CONVOI_TONKILO] = 0;
		}
	}
	else if(  file->is_version_less(102, 3)  ){
		// load statistics
		for (int j = 0; j<5; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
		for (size_t k = MAX_MONTHS; k-- != 0;) {
			financial_history[k][CONVOI_DISTANCE] = 0;
			financial_history[k][CONVOI_MAXSPEED] = 0;
			financial_history[k][CONVOI_WAYTOLL] = 0;
			financial_history[k][CONVOI_TONKILO] = 0;
		}
	}
	else if(  file->is_version_less(111, 1)  ){
		// load statistics
		for (int j = 0; j<6; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
		for (size_t k = MAX_MONTHS; k-- != 0;) {
			financial_history[k][CONVOI_MAXSPEED] = 0;
			financial_history[k][CONVOI_WAYTOLL] = 0;
			financial_history[k][CONVOI_TONKILO] = 0;
		}
	}
	else if(  file->is_version_less(112, 8)  ){
		// load statistics
		for (int j = 0; j<7; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
		for (size_t k = MAX_MONTHS; k-- != 0;) {
			financial_history[k][CONVOI_WAYTOLL] = 0;
			financial_history[k][CONVOI_TONKILO] = 0;
		}
	}
	else if (  file->get_OTRP_version()<53  )
	{
		// load statistics
		for (int j = 0; j<CONVOI_TONKILO; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
		for (size_t k = MAX_MONTHS; k-- != 0;) {
			financial_history[k][CONVOI_TONKILO] = 0;
			financial_history[k][CONVOI_DISTANCE_METERS] = 0;
		}
	}
	else if (  file->get_OTRP_version()<60  )
	{
		// load statistics
		for (int j = 0; j<CONVOI_DISTANCE_METERS; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
		for (size_t k = MAX_MONTHS; k-- != 0;) {
			financial_history[k][CONVOI_DISTANCE_METERS] = financial_history[k][CONVOI_DISTANCE] * welt->get_settings().get_tile_length();
		}
	}
	else
	{
		// load statistics
		for (int j = 0; j<MAX_CONVOI_COST; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
	}

	// the convoi odometer
	if(  file->is_version_atleast(102, 3)  ){
		file->rdwr_longlong( total_distance_traveled);
	}

	// since it was saved as an signed int
	// we recalc it anyhow
	if(file->is_loading()) {
		jahresgewinn = 0;
		for(int i=welt->get_last_month()%12;  i>=0;  i--  ) {
			jahresgewinn += financial_history[i][CONVOI_PROFIT];
		}
	}

	// save/restore pending line updates
	if(file->is_version_atleast(84, 9)  &&  file->is_version_less(99, 13)) {
		file->rdwr_long(dummy); // ignore
	}
	if(file->is_loading()) {
		line_update_pending = linehandle_t();
	}

	if(file->is_version_atleast(84, 10)) {
		home_depot.rdwr(file);
	}

	// Old versions recorded last_stop_pos in convoi, not in vehicle
	koord3d last_stop_pos_convoi = koord3d(0,0,0);
	if (anz_vehikel !=0) {
		last_stop_pos_convoi = fahr[0]->last_stop_pos;
	}
	if(file->is_version_atleast(87, 1)) {
		last_stop_pos_convoi.rdwr(file);
	}
	else {
		last_stop_pos_convoi =
			!route.empty()   ? route.front()      :
			anz_vehikel != 0 ? fahr[0]->get_pos() :
			koord3d(0, 0, 0);
	}

	// for leaving the depot routine
	if(file->is_version_less(99, 14)) {
		steps_driven = -1;
	}
	else {
		file->rdwr_short(steps_driven);
	}

	// waiting time left ...
	if(  file->get_OTRP_version()>=35  ) {
		file->rdwr_long(arrived_time);
	}
	else if(file->is_version_atleast(99, 17)) {
		if(file->is_saving()) {
			if(  has_schedule  &&  schedule->get_current_entry().waiting_time_shift > 0  ) {
				uint32 diff_ticks = arrived_time + welt->ticks_per_world_month / schedule->get_current_entry().waiting_time_shift - welt->get_ticks();
				file->rdwr_long(diff_ticks);
			}
			else {
				uint32 diff_ticks = 0xFFFFFFFFu; // write old WAIT_INFINITE value for backwards compatibility
				file->rdwr_long(diff_ticks);
			}
		}
		else {
			uint32 diff_ticks = 0;
			file->rdwr_long(diff_ticks);
			arrived_time = has_schedule &&  schedule->get_current_entry().waiting_time_shift > 0 ? welt->get_ticks() - welt->ticks_per_world_month / schedule->get_current_entry().waiting_time_shift + diff_ticks : 0;
		}
	}

	// since 99015, the last stop will be maintained by the vehikels themselves
	if(file->is_version_less(99, 15)) {
		for(unsigned i=0; i<anz_vehikel; i++) {
			fahr[i]->last_stop_pos = last_stop_pos_convoi;
		}
	}

	// overtaking status
	if(file->is_version_less(100, 1)) {
		set_tiles_overtaking( 0 );
	}
	else {
		file->rdwr_byte(tiles_overtaking);
		set_tiles_overtaking( tiles_overtaking );
	}
	// no_load, withdraw
	if(file->is_version_less(102, 1)) {
		no_load = false;
		withdraw = false;
	}
	else {
		file->rdwr_bool(no_load);
		file->rdwr_bool(withdraw);
	}

	if(file->is_version_atleast(111, 1)) {
		file->rdwr_long( distance_since_last_stop );
		file->rdwr_long( sum_speed_limit );
	}

	if(  file->is_version_atleast(111, 2)  ) {
		file->rdwr_long( maxspeed_average_count );
	}

	if(  file->is_version_atleast(111, 3)  ) {
		file->rdwr_short( next_stop_index );
		if(  !file->is_loading()  &&  next_reservation_index>=route.get_count()  ) {
			// sanitize next_reservation_index because a longblocksignal can set next_reservation_index an illegal number.
			next_reservation_index = route.get_count();
		}
		file->rdwr_short( next_reservation_index );
		if(  file->is_loading()  &&  next_reservation_index>=route.get_count()  ) {
			// sanitize next_reservation_index because a longblocksignal can set next_reservation_index an illegal number.
			next_reservation_index = route.get_count();
		}
		// If this convoy is an aircraft, next_reservation_index must be 0. sanitaze next_reservation_index because next_reservation_index often be an illegal number. The cause of this problem is still not found!
		const waytype_t typ = front() ? front()->get_waytype() : track_wt;
		const bool rail_convoy = typ==track_wt  ||  typ==tram_wt  ||  typ==maglev_wt  ||  typ==monorail_wt  ||  typ==narrowgauge_wt;
		if(  !rail_convoy  &&  next_reservation_index!=0  &&  file->is_loading()  ) {
			dbg->warning( "convoi_t::rdwr()","next_reservation_index of convoy %d is %d while this is not a rail convoy. next_reservation_index is sanitized to 0.", self.get_id(), next_reservation_index );
			next_reservation_index = 0;
		}
	}

	// for new reservation system with reserved_tiles
	if(  file->get_OTRP_version()>=18  ) {
		uint32 count = reserved_tiles.get_count();
		file->rdwr_long(count);
		if(  file->is_loading()  ) { // reading
			reserved_tiles.clear();
			for(  uint32 i=0;  i<count;  i++  ) {
				koord3d pos;
				pos.rdwr(file);
				reserved_tiles.append(pos);
			}
		}
		else { // writing
			for(  uint32 i=0;  i<count;  i++  ) {
				reserved_tiles[i].rdwr(file);
			}
		}
	}

	if(  (env_t::previous_OTRP_data  &&  file->is_version_atleast(120, 6))  ||  file->get_OTRP_version() >= 14  ) {
		file->rdwr_long(yielding_quit_index);
		file->rdwr_byte(lane_affinity);
		file->rdwr_long(lane_affinity_end_index);
	}

	if(  file->get_OTRP_version()>=20  ) {
		uint16 cnt = crossing_reservation_index.get_count();
		file->rdwr_short(cnt);
		if(  file->is_loading()  ) {
			crossing_reservation_index.clear();
			for(uint16 i=0; i<cnt; i++) {
				uint16 first, second;
				file->rdwr_short(first);
				file->rdwr_short(second);
				crossing_reservation_index.append(std::pair<uint16,uint16>(first, second));
			}
		}
		else {
			for(uint16 i=0; i<crossing_reservation_index.get_count(); i++) {
				file->rdwr_short(crossing_reservation_index[i].first);
				file->rdwr_short(crossing_reservation_index[i].second);
			}
		}
	}

	// coupling related things
	if(  file->get_OTRP_version()>=22  ) {
		rdwr_convoihandle_t( file, coupling_convoi );
		file->rdwr_short( next_coupling_index );
		file->rdwr_byte( next_coupling_steps );
		file->rdwr_bool(coupling_done);
		if(  file->get_OTRP_version()<46  ) {
			ribi_t::ribi dummy_next_initial_direction = ribi_t::none;
			file->rdwr_byte(dummy_next_initial_direction);
		}
	}

	if(  file->get_OTRP_version()>=24  ) {
		file->rdwr_long( scheduled_departure_time );
	}

	if(  file->get_OTRP_version()>=31  ) {
		file->rdwr_bool( in_delay_recovery );
	}

	if(  file->get_OTRP_version()>=40  ) {
		auto rdwr_goods = [](loadsave_t *file, fetched_fresh_goods_t &v) {
			file->rdwr_long(v.amount);
			file->rdwr_long(v.arrived_time);
		};
		file->rdwr_vector(fetched_fresh_goods, rdwr_goods);
	}

	if(  file->get_OTRP_version()>=41  ) {
		file->rdwr_bool(reversed);
		file->rdwr_bool(reversing_needed);
	}

	if(  file->get_OTRP_version()>=44  ) {
		rdwr_convoihandle_t( file, convoi_coupling_in_progress );
	}

	if(  file->is_loading() && file->get_OTRP_version()<45 && state == INITIAL && reversed  ) {
		// before v45, reversing in depot flag is recorded in reversed
		reversed = false;
		reversing_needed = true;
	}

	if(  file->get_OTRP_version()>=47  ) {
		file->rdwr_short( max_speed_kmh_of_convoi );
	} else {
		max_speed_kmh_of_convoi = 0;
	}
	if(  file->get_OTRP_version()>=48  ) {
		file->rdwr_bool(cease_coupling_due_to_length_over);
		file->rdwr_bool(uncouple_done);
	} else {
		cease_coupling_due_to_length_over = false;
		uncouple_done=false;
	}
	if(  file->get_OTRP_version()>=49  ) {
		file->rdwr_bool(need_electric);
	} else {
		need_electric = is_electric;
	}
	if(  file->get_OTRP_version()>=50  ) {
		file->rdwr_bool(use_electric);
	} else {
		use_electric = is_electric;
	}
	if(  file->get_OTRP_version()>=50  ) {
		file->rdwr_bool(reverse_coupling_done);
		file->rdwr_bool(reversing_coupling_needed);
		// TODO: Remove this and use arrived_time instead after resolving the desync issue.
		file->rdwr_long( time_last_arrived );
	} else {
		reverse_coupling_done = false;
		reversing_coupling_needed = false;
	}
	if(  file->get_OTRP_version()>=52  ) {
		file->rdwr_short(max_balance_speed_convoi);
		file->rdwr_bool(unloading_done);
	} else {
		max_balance_speed_convoi = 0;
		unloading_done = false;
	}
	if(  file->get_OTRP_version()>=54  ) {
		file->rdwr_bool(invalid_convoy);
	} else {
		invalid_convoy = false;
	}
	if(  file->get_OTRP_version()>=57  ) {
		file->rdwr_bool(unload_all);
	} else {
		unload_all = false;
	}
	if(  file->get_OTRP_version()>=59  ) {
		file->rdwr_bool(waiting_for_departure_allowance_by_other_convoy);
	} else {
		waiting_for_departure_allowance_by_other_convoy = false;
	}
	if(  file->get_OTRP_version()>=60  ) {
		file->rdwr_bool(waiting_for_departure_make_another_convoy_depart);
		// the lane forced by a physical reversal outlives a save: a convoy can stand in CAN_START or
		// work its way out of a multi-tile stop for a long time while the hold is set.
		file->rdwr_bool(reversing_lane_hold);
	} else {
		waiting_for_departure_make_another_convoy_depart = false;
		reversing_lane_hold = false;
	}
	if(  file->get_OTRP_version()>=61  ) {
		file->rdwr_bool(drive_without_reservation);
	} else {
		drive_without_reservation=false;
	}

	if(  file->get_OTRP_version()>=61  ) {
		// Convoy shipping. Only the forward link (carrier -> passengers) is stored; the back
		// link carrier_convoi is restored in finish_rd(), the same way parent_convoi is.
		// The drop-off point is deliberately NOT stored - it is the shipped convoy's own
		// current schedule entry, which the schedule already saves as a position. Saving a
		// halt id instead would go stale across a halt merge or rebuild, even though the
		// position itself is still fine. See get_shipping_dest_halt().
		auto rdwr_cnv = [](loadsave_t *f, convoihandle_t &c) {
			rdwr_convoihandle_t( f, c );
		};
		file->rdwr_vector( shipped_convois, rdwr_cnv );
		file->rdwr_long( shipping_wait_since );
	} else if(  file->is_loading()  ) {
		shipped_convois.clear();
		carrier_convoi = convoihandle_t();
		shipping_wait_since = 0;
	}

	if(  file->get_OTRP_version()>=62  ) {
		// A convoy can be saved between disembarking and the stop that settles the revenue for
		// the shipped leg, so the pending payee has to survive the save. Unlike carrier_convoi
		// this is a real forward link and is stored directly.
		rdwr_convoihandle_t( file, shipping_income_carrier );
	} else if(  file->is_loading()  ) {
		shipping_income_carrier = convoihandle_t();
	}

	if(  file->is_loading()  ) {
		recalc_catg_index();
	}
}

void convoi_t::set_use_electric(bool y) {
	convoihandle_t c = self;
	while(c.is_bound()) {
		c->use_electric = y && (!c->get_schedule() || !c->get_schedule()->is_no_use_electric());
		c=c->get_coupling_convoi();
	}
}

void convoi_t::open_info_window()
{
	if(  in_depot()  ) {
		// if ownership matches, we can try to open the depot dialog
		if(  get_owner()==welt->get_active_player()  ) {
			grund_t *const ground = welt->lookup( get_home_depot() );
			if(  ground  ) {
				depot_t *const depot = ground->get_depot();
				if(  depot  ) {
					depot->show_info();
					// try to activate this particular convoy in the depot
					depot_frame_t *const frame = dynamic_cast<depot_frame_t *>( win_get_magic( (ptrdiff_t)depot ) );
					if(  frame  ) {
						frame->activate_convoi(self);
					}
				}
			}
		}
	}
	else {
		if(  env_t::verbose_debug >= log_t::LEVEL_ERROR  ) {
			dump();
		}
		create_win( new convoi_info_t(self), w_info, magic_convoi_info+self.get_id() );
	}
}


const char* convoi_t::get_home_depot_name()
{
	grund_t* const g = welt->lookup(get_home_depot());
	if(  !g  ) {
		return "";
	}
	depot_t* const d = g->get_depot();
	if(  !d  ) {
		return "";
	}
	return d->get_name();
}


void convoi_t::info(cbuffer_t & buf) const
{
	const vehicle_t* v = fahr[0];
	if (v != NULL) {
		char tmp[128];

		buf.printf("\n %d/%dkm/h (%1.2f$/km)\n", speed_to_kmh(min_top_speed), v->get_desc()->get_topspeed(), get_running_cost_scaled() / 100.0);
		buf.printf(" %s: %ikW\n", translator::translate("Leistung"), sum_power);
		buf.printf(" %s: %ld (%ld) t\n", translator::translate("Gewicht"), (long)sum_weight, (long)(sum_gesamtweight - sum_weight));
		buf.printf(" %s: ", translator::translate("Gewinn"));
		money_to_string(tmp, (double)jahresgewinn);
		buf.append(tmp);
		buf.append("\n");
	}
}


// sort order of convoi
void convoi_t::set_sortby(uint8 sort_order)
{
	freight_info_order = sort_order;
	freight_info_resort = true;
}


// caches the last info; resorts only when needed
void convoi_t::get_freight_info(cbuffer_t & buf)
{
	if(freight_info_resort) {
		freight_info_resort = false;
		// rebuilt the list with goods ...
		vector_tpl<ware_t> total_fracht;

		size_t const n = goods_manager_t::get_count();
		ALLOCA(sint32, max_loaded_waren, n);
		MEMZERON(max_loaded_waren, n);

		for(  uint32 i = 0;  i != anz_vehikel;  ++i  ) {
			const vehicle_t* v = fahr[i];

			// first add to capacity indicator
			const goods_desc_t* ware_desc = v->get_desc()->get_freight_type();
			const uint16 menge = v->get_desc()->get_capacity();
			// Convoy shipping: the dummy goods are not cargo and have no meaningful unit, so
			// they must not appear as a freight line here - the convoys occupying that space
			// are listed separately below, by name.
			if(menge>0  &&  ware_desc!=goods_manager_t::none  &&  !goods_manager_t::is_shipping_goods(ware_desc)) {
				max_loaded_waren[ware_desc->get_index()] += menge;
			}

			// then add the actual load
			FOR(slist_tpl<ware_t>, ware, v->get_cargo()) {
				FOR(vector_tpl<ware_t>, & tmp, total_fracht) {
					// could this be joined with existing freight?

					// for pax: join according next stop
					// for all others we *must* use target coordinates
					if( ware.same_destination(tmp) ) {
						// menge is limited, so what does not fit stays in ware for another entry
						ware.menge = tmp.add_goods(ware.menge);
						if(  ware.menge == 0  ) {
							break;
						}
					}
				}

				// if != 0 we could not join it to existing => load it
				if(ware.menge != 0) {
					total_fracht.append(ware);
				}
			}

			INT_CHECK("simconvoi 2643");
		}
		buf.clear();

		// apend info on total capacity
		// the totals are sint32: ware_t::menge is too narrow for a whole convoy
		slist_tpl<freight_list_sorter_t::capacity_t> capacity;
		for (uint16 i = 0; i != n; ++i) {
			if(max_loaded_waren[i]>0  &&  i!=goods_manager_t::INDEX_NONE) {
				freight_list_sorter_t::capacity_t cap;
				cap.desc = goods_manager_t::get_info(i);
				cap.amount = max_loaded_waren[i];
				// append to category?
				slist_tpl<freight_list_sorter_t::capacity_t>::iterator j   = capacity.begin();
				slist_tpl<freight_list_sorter_t::capacity_t>::iterator end = capacity.end();
				while (j != end && j->desc->get_catg_index() < cap.desc->get_catg_index()) ++j;
				if (j != end && j->desc->get_catg_index() == cap.desc->get_catg_index()) {
					j->amount += max_loaded_waren[i];
				} else {
					// not yet there
					capacity.insert(j, cap);
				}
			}
		}

		// show new info
		freight_list_sorter_t::sort_freight(total_fracht, buf, (freight_list_sorter_t::sort_mode_t)freight_info_order, &capacity, "loaded");
	}
}


void convoi_t::open_schedule_window( bool show )
{
	DBG_MESSAGE("convoi_t::open_schedule_window()","Id = %u, State = %d, Lock = %d", self.get_id(), (int)state, wait_lock);

	// manipulation of schedule not allowed while:
	// - just starting
	// - a line update is pending
	// - aboard a carrier (regardless of owner: this must not change the state on any client)
	if(  state==SHIPPED  ) {
		if (show) {
			create_win( new news_img("Not allowed!\nThe convoi's schedule can\nnot be changed currently.\nTry again later!"), w_time_delete, magic_none );
		}
		return;
	}
	// - coupled to a parent: EDIT_SCHEDULE would make is_coupled() false while the parent still
	//   pulls us, so depot commands would treat us as an independent convoy
	if(  is_coupled()  ||  parent_convoi.is_bound()  ) {
		if (show) {
			create_win( new news_img("Not allowed!\nThe convoi's schedule can\nnot be changed currently.\nTry again later!"), w_time_delete, magic_none );
		}
		return;
	}
	if(  (state==EDIT_SCHEDULE  ||  line_update_pending.is_bound())  &&  get_owner()==welt->get_active_player()  ) {
		if (show) {
			create_win( new news_img("Not allowed!\nThe convoi's schedule can\nnot be changed currently.\nTry again later!"), w_time_delete, magic_none );
		}
		return;
	}

	if(state==DRIVING) {
		// book the current value of goods
		calc_gewinn();
	}

	akt_speed = 0; // stop the train ...
	if(state!=INITIAL) {
		state = EDIT_SCHEDULE;
	}
	wait_lock = 25000;
	alte_richtung = fahr[0]->get_direction();

	if(  show  ) {
		// Open schedule dialog
		create_win( new schedule_gui_t(schedule,get_owner(),self), w_info, (ptrdiff_t)schedule );
		// TODO: what happens if no client opens the window??
	}
	schedule->start_editing();
}


/**
 * Check validity of convoi with respect to vehicle constraints
 */
bool convoi_t::pruefe_alle()
{
	if(  anz_vehikel==0  ) { return true; }
	bool ok = fahr[0]->get_desc()->can_follow(NULL);
	unsigned i;

	const vehicle_t* pred = fahr[0];
	for(i = 1; ok && i < anz_vehikel; i++) {
		const vehicle_t* v = fahr[i];
		ok = pred->get_desc()->can_lead(v->get_desc())  &&
				 v->get_desc()->can_follow(pred->get_desc());
		pred = v;
	}
	if(ok) {
		ok = pred->get_desc()->can_lead(NULL);
	}

	return ok;
}

/**
 * Returns sum power of this and the child convoys.
 */
uint32 convoi_t::get_total_sum_power() const{
	uint32 temp_sum_power = 0;
	convoihandle_t c = self;
	while(c.is_bound()) {
		temp_sum_power += c->is_invalid_convoy()? 0: c->sum_power;
		c = c->get_coupling_convoi();
	}
	return temp_sum_power;
}


/**
 * Kontrolliert Be- und Entladen
 *
 * minimum_loading is now stored in the object (not returned)
 */
void convoi_t::laden()
{
	if(  state == EDIT_SCHEDULE  ) {
		return;
	}

	// just wait a little longer if this is a non-bound halt
	wait_lock = (WTT_LOADING*2)+(self.get_id())%1024;

	// find station (ours or public)
	halthandle_t halt = haltestelle_t::get_stoppable_halt(schedule->get_current_entry().pos,owner,front()->get_waytype());
	if(  halt.is_bound()  ) {
		// queue for (un)loading, does (un)loading once per step
		halt->request_loading( self );
	}
}


/**
 * calculate income for last hop
 */
void convoi_t::calc_gewinn()
{
	sint64 gewinn = 0;

	for(unsigned i=0; i<anz_vehikel; i++) {
		vehicle_t* v = fahr[i];
		sint64 tmp;
		// a leg ridden aboard a carrier pays the carrier its share first
		gewinn += tmp = deduct_shipping_income_share( v->calc_revenue(v->last_stop_pos, v->get_pos() ), v );
		// get_schedule is needed as v->get_waytype() returns track_wt for trams (instead of tram_wt
		owner->book_revenue(tmp, fahr[0]->get_pos().get_2d(), get_schedule()->get_waytype(), v->get_cargo_type()->get_index() );
		v->last_stop_pos = v->get_pos();
	}
	// the shipped leg is settled - any later leg is our own again
	shipping_income_carrier = convoihandle_t();

	// update statistics of average speed
	if(  distance_since_last_stop  ) {
		financial_history[0][CONVOI_MAXSPEED] *= maxspeed_average_count;
		financial_history[0][CONVOI_MAXSPEED] += get_speedbonus_kmh();
		maxspeed_average_count ++;
		financial_history[0][CONVOI_MAXSPEED] /= maxspeed_average_count;
	}
	distance_since_last_stop = 0;
	sum_speed_limit = 0;

	if(gewinn) {
		jahresgewinn += gewinn;

		book(gewinn, CONVOI_PROFIT);
		book(gewinn, CONVOI_REVENUE);
	}
}


// a helper function to calculate v1 - v2 considering ticks overflow
sint32 subtract_ticks(uint32 v1, uint32 v2) {
	const sint64 v1e = (sint64)v1;
	const sint64 v2e = (sint64)v2;
	const sint64 uint32_width = (sint64)UINT32_MAX+1;
	if(  v2e-v1e>(1<<31)  ) {
		// assume v1 is over flow
		return (sint32)(v1e+uint32_width-v2e);
	}
	else if(  v1e-v2e>(1<<31)  ) {
		// assume v2 is over flow
		return (sint32)(v1e-v2e-uint32_width);
	}
	else {
		// normal case
		return (sint32)(v1e-v2e);
	}
}


/**
 * weight per unit (kg) of the heaviest goods which can be loaded instead of the given goods.
 * Used to make sure loading does not exceed max_freight_weight.
 */
static uint32 get_heaviest_weight_per_unit(const goods_desc_t *cargo_type)
{
	uint32 weight_per_unit = cargo_type->get_weight_per_unit();
	for(  uint32 i=0;  i<goods_manager_t::get_count();  i++  ) {
		const goods_desc_t* gd = goods_manager_t::get_info(i);
		if(  gd->is_interchangeable(cargo_type)  &&  weight_per_unit<gd->get_weight_per_unit()  ) {
			weight_per_unit = gd->get_weight_per_unit();
		}
	}
	return weight_per_unit;
}


/*
 * a helper function of can_depart() and can_start_shipping()
 * Evaluates departure conditions 1), 2), 4) and 5) below for the whole coupled chain.
 * The designated departure time 3) is left to the caller.
 */
static void check_departure_conditions(convoihandle_t cnv, uint32 arrived_time, bool &coupling_cond, bool &loading_cond, bool &allowance_cond, bool &coupling_done_cond) {
	convoihandle_t c;
	coupling_cond = false;
	loading_cond = true;
	coupling_done_cond = true;
	allowance_cond = true;

	c = cnv;
	while(  c.is_bound()  ) {
		const schedule_entry_t e = c->get_schedule()->get_current_entry();
		// First, check whether we have to wait for coupling at this stop.
		const bool coupling_waiting = (e.is_wait_for_coupling() &&  !c->is_coupling_done()  &&  !c->is_cease_coupling_due_to_length_over()  &&  !(c->get_coupling_convoi().is_bound()  &&  c->is_coupled()));
		// And whether we have to wait for departure allowance granted by another convoy.
		const bool allowance_waiting = (e.is_wait_for_other_convoy()  &&  c->is_waiting_for_departure_allowance_by_other_convoy()) || (e.allow_depart_line.is_bound()  &&  e.is_wait_allow_convoy_departure()  &&  c->is_waiting_for_departure_make_another_convoy_depart());
		const bool waiting_time_cond = (e.waiting_time_shift > 0  &&  (world()->get_ticks() - arrived_time) > (world()->ticks_per_world_month / e.waiting_time_shift) ); // waiting time
		coupling_cond |= (coupling_waiting && !waiting_time_cond);
		if (  c->is_coupling_done()  ||  !c->get_convoi_coupling_in_progress().is_bound()  ||  c->get_convoi_coupling_in_progress()->get_convoi_coupling_in_progress()!=c  ) {
			// The convoi_coupling_in_progress flag blocks the departure.
			// Reset the flag if it is outdated to avoid blocking the departure forever.
			c->unset_convoi_coupling_in_progress();
		}
		coupling_done_cond &= (!coupling_waiting || waiting_time_cond);
		allowance_cond &= (!allowance_waiting || waiting_time_cond);
		c = c->get_coupling_convoi();
	}
	c = cnv;
	while(  c.is_bound()  ) {
		const schedule_entry_t e = c->get_schedule()->get_current_entry();
		// And check the loading condition: load enough? maximum waiting time? coupling done?
		bool loading_level_cond = (c->get_schedule()->get_current_entry().maximum_loading<c->get_schedule()->get_current_entry().minimum_loading)?(c->get_loading_level() >= e.minimum_loading):(c->get_capacity_left()<=0); // minimum loading
		// reaching the max freight weight counts as fully loaded
		loading_level_cond |= c->is_freight_weight_full();
		const bool waiting_time_cond = (e.waiting_time_shift > 0  &&  world()->get_ticks() - arrived_time > (world()->ticks_per_world_month / e.waiting_time_shift) ); // waiting time
		bool c_cond = loading_level_cond; // condition of this convoy
		c_cond |= c->get_no_load()||c->is_invalid_convoy(); // no load
		c_cond |= waiting_time_cond;
		loading_cond &= c_cond;


		c = c->get_coupling_convoi();
	}
}


/*
 * a helper function of convoi_t::hat_gehalten()
 * This judges whether the convoy satisfies all departure conditions.
 *
 * <<Departure Conditions>>
 * 1) minimum loading rate
 * 2) maximum waiting time
 * 3) designated departure time
 * 4) convoy coupling
 * 5) departure allowance granted by another convoy
 *
 * if departure time is not set, can_depart = [4] * [5] * ([1] + [2])
 * if departure time is set and wait_coupling_done is false, can_depart = ([1] + [2]) * [3]
 *
 * Priority of departure allowance conditions (strongest first): minimum_loading > wait_for_allowance > wait_for_couple.
 *
 * @author THLeaderH
 */
bool can_depart(convoihandle_t cnv, halthandle_t halt, uint32 arrived_time, uint32 time_to_load, bool &coupling_cond, uint32 &go_on_ticks) {
	convoihandle_t c = cnv;
	coupling_cond = false;

	// Only the most parent convoy judges the departure and books a departure slot.
	// A child departs together with its parent. A slot the child booked while it was the parent
	// is kept as the slot of the whole convoy, so go_on_ticks (the child's departure time) is not touched.
	if(  cnv->get_most_parent_convoi()!=cnv  ) {
		return false;
	}

	go_on_ticks = 0;
	bool loading_cond = true;
	bool coupling_done_cond = true;
	bool allowance_cond = true;

	// Convoy shipping: a convoy that is waiting to be taken aboard a carrier never departs on
	// its own. Deliberately unconditional - no wait_for_time, no waiting_time_shift, no
	// loading timeout - because in nearly every case there is no land route to its next stop,
	// so departing would only strand it somewhere worse. try_start_shipping() reports it as a
	// vehicle problem if no carrier turns up, rather than letting it hang silently.
	c = cnv;
	while(  c.is_bound()  ) {
		if(  c->is_waiting_for_carrier()  ) {
			return false;
		}
		c = c->get_coupling_convoi();
	}

	check_departure_conditions(cnv, arrived_time, coupling_cond, loading_cond, allowance_cond, coupling_done_cond);

	const schedule_entry_t current_entry = cnv->get_schedule()->get_current_entry();

	// Use the scheduled departure time as long as the other departure conditions are satisfied.
	// If departure time is set to the parent, all conditions of children are ignored.
	// Departure time settings of children have no effect.
	if(  current_entry.get_wait_for_time() &&  loading_cond  &&  allowance_cond  &&  (coupling_done_cond  ||  !current_entry.is_wait_coupling_done())  ) {
		if(  arrived_time==0  ) {
			// arrived_time is not registered for some reasons. replace it to the current ticks.
			arrived_time = world()->get_ticks();
			cnv->set_arrived_time(arrived_time);
			dbg->warning("can_depart", "%s: arrived time is not registered. replaced to %u", cnv->get_name(), arrived_time);
		}
		// Search from the first booking attempt, after all reservation conditions
		// are satisfied (loading, departure allowance, coupling, or resuming service).
		// Arrival-based slots may already be long past after waiting for any of these.
		// Keep arrived_time for waiting limits, statistics and the booking identity;
		// hat_gehalten() retains the booked slot instead of recalculating it each step.
		const uint32 slot_search_time = world()->get_ticks();
		// consider spacing
		// subtract wait_lock (time_to_load) from spacing_shift
		const sint64 spacing_shift = (sint64)current_entry.spacing_shift * world()->ticks_per_world_month / world()->get_settings().get_spacing_shift_divisor();
		// NOTE: Treating spacing as int causes numerical error due to decimal amount.
		// const sint32 spacing = world()->ticks_per_world_month / current_entry.spacing;
		const uint64 delay_tolerance = (uint64)current_entry.delay_tolerance * world()->ticks_per_world_month / world()->get_settings().get_spacing_shift_divisor();
		// slot = (slot_search_time - delay_tolerance - spacing_shift + time_to_load) / spacing + 1
		const sint64 calibrated_search_time = (sint64)slot_search_time - (sint64)delay_tolerance - (sint64)spacing_shift + (sint64)time_to_load;
		sint64 slot = calibrated_search_time * (sint64)current_entry.spacing / (sint64)world()->ticks_per_world_month + (sint64)(calibrated_search_time<0?0:1);
		// go_on_ticks = slot * spacing + spacing_shift
		go_on_ticks = slot * world()->ticks_per_world_month / current_entry.spacing + spacing_shift;
		// book the departure slot.
		while(  !halt->book_departure(arrived_time, go_on_ticks, go_on_ticks + 2 * world()->ticks_per_world_month / current_entry.spacing, cnv)  ) {
			// If the reservation request is denied, increment slot.
			slot++;
			go_on_ticks = (slot) * world()->ticks_per_world_month / current_entry.spacing + spacing_shift;
		}
		go_on_ticks = go_on_ticks == 0 ? go_on_ticks+1:go_on_ticks; // go_on_ticks=0 means this cannot reserve slot!
		return is_first_ticks_bigger(world()->get_ticks(), go_on_ticks - time_to_load);
	}

	// if not calculate waiting time, return cond.
	return loading_cond  &&  allowance_cond  &&  coupling_done_cond;
}


/*
 * a helper function of convoi_t::hat_gehalten()
 * Convoy shipping: a START_SHIPPED convoy only starts waiting for a carrier once it would
 * otherwise be ready to leave - i.e. the same conditions as can_depart(), except that the
 * designated departure time (wait_for_time) is ignored, since the convoy does not depart on
 * its own clock but whenever a carrier takes it aboard.
 */
static bool can_start_shipping(convoihandle_t cnv, uint32 arrived_time) {
	bool coupling_cond, loading_cond, allowance_cond, coupling_done_cond;
	check_departure_conditions(cnv, arrived_time, coupling_cond, loading_cond, allowance_cond, coupling_done_cond);
	return loading_cond  &&  allowance_cond  &&  coupling_done_cond;
}


uint32 convoi_t::calc_available_halt_length_in_vehicle_steps(koord3d front_vehicle_pos, ribi_t::ribi front_vehicle_dir, const waytype_t waytype, const bool use_electric) {
	if(waytype == water_wt) {
		// harbour and river stop load any size
		return UINT_MAX;
	}
	// calculate the halt length in the unit whose 512 is one straight tile length.
	const uint32 straight_tile_length = VEHICLE_STEPS_PER_TILE << 1;
	const uint32 diagonal_tile_length = vehicle_base_t::diagonal_vehicle_steps_per_tile << 1;
	// When the front or back tile is diagonal, we can use only half of its length as a stop.
	const uint32 half_diagonal_tile_length = vehicle_base_t::diagonal_vehicle_steps_per_tile;

	// find out how many steps I am already in the station
	uint32 halt_length = 0;
	grund_t* gr = world()->lookup(front_vehicle_pos);
	const koord3d start_pos_ref = front_vehicle_pos;// to avoid loop
	const halthandle_t halt = gr ? gr->get_halt() : halthandle_t();
	if(  !halt.is_bound()  ) {
		// We are not on the valid halt tiles?
		return 0;
	}
	// direction-aware: resolve to the leg the vehicle is actually facing/standing on, relevant
	// when two same-waytype disjoint diagonal legs coexist on this tile
	const weg_t* way_first = gr->get_weg(waytype, front_vehicle_dir);
	const ribi_t::ribi way_dir_first = way_first->get_ribi_unmasked();
	halt_length += ribi_t::is_bend(way_dir_first) ? half_diagonal_tile_length : straight_tile_length;
	// find the direction which the vehicle did not come from.
	ribi_t::ribi open_dir = way_dir_first & ~front_vehicle_dir;
	if(  ribi_t::is_bend(open_dir)  ) {
		// try to determine the single direction. prefer backward.
		open_dir &= ribi_t::backward(front_vehicle_dir);
	}
	if(  !ribi_t::is_single(open_dir)  ||  !gr->get_neighbour(gr, waytype, open_dir)  ) {
		gr = NULL;
	}

	bool is_last_diagonal = false;
	while(  gr  &&  haltestelle_t::get_stoppable_halt(gr->get_pos(), NULL, waytype)==halt  ) {
		// direction-aware: gr was reached via open_dir, so the leg actually being walked is the
		// one owning the backward bit (relevant on a same-waytype disjoint-diagonal-leg tile)
		const weg_t* way = gr->get_weg(waytype, ribi_t::backward(open_dir));
		if(  !way  ) { break; }
		if(  use_electric && !way->is_electrified()  ) { break; }
		const ribi_t::ribi way_dir = way->get_ribi_unmasked();
		is_last_diagonal = ribi_t::is_bend(way_dir);
		halt_length += is_last_diagonal ? diagonal_tile_length : straight_tile_length;
		open_dir = way_dir & ~(ribi_t::backward(open_dir));
		if(  !ribi_t::is_single(open_dir)  ||  !gr->get_neighbour(gr, waytype, open_dir)  ||  gr->get_pos() == start_pos_ref  ) {
			break;
		}
	}

	if(  is_last_diagonal  ) {
		// When the last tile is diagonal, we can use only half of its length as a stop.
		halt_length += half_diagonal_tile_length - diagonal_tile_length;
	}

	if(  halt_length==half_diagonal_tile_length  ) {
		// this stop is only one diagonal stop. this tile shoulf be full diagonal tile length
		halt_length = diagonal_tile_length;
	}
	return halt_length >> 1;
}


uint32 convoi_t::calc_available_halt_length_in_vehicle_steps(koord3d front_vehicle_pos, ribi_t::ribi front_vehicle_dir) const {
	return convoi_t::calc_available_halt_length_in_vehicle_steps(front_vehicle_pos, front_vehicle_dir, front()->get_waytype());
}


// Returns true if index lies within the section [start, end] (inclusive, may wrap
// around the end of the schedule).
static bool section_contains(uint8 start, uint8 end, uint8 index) {
	return (start<=end) ? (start<=index  &&  index<=end) : (index>=start  ||  index<=end);
}

// A sub routine of hat_gehalten()
// Calculate the reachable halts from the current stop of the given convoy, considering the convoy state.
// Results are stored in reachable_halts.
void calc_reachable_halts(vector_tpl<haltestelle_t::reachable_halt_t>& reachable_halts, vector_tpl<haltestelle_t::reachable_halt_t>& temp_stop_halts, convoihandle_t cnv, sint16 from_index = -1) {
	reachable_halts.clear();
	const schedule_t* schedule = cnv->get_schedule();
	// The schedule entry to calculate from: the current stop unless given.
	const uint8 from_stop = from_index>=0 ? (uint8)from_index : schedule->get_current_stop();
	const schedule_entry_t& from_entry = schedule->at(from_stop);
	const schedule_t* line_schedule = cnv->get_line().is_bound() ? cnv->get_line()->get_schedule() : schedule;
	const player_t* owner = cnv->get_owner();
	if (  cnv->get_no_load()  ||  from_entry.is_no_load()  ||  cnv->is_invalid_convoy()  ) {
		// Nothing is allowed to load here.
		return;
	}
	const bool temporary_load = from_entry.is_temp_load();

	const halthandle_t current_halt = haltestelle_t::get_stoppable_halt(from_entry.pos, owner, cnv->front()->get_waytype());
	const uint8 schedule_count = schedule->get_count();

	// We use the line schedule instead of convoy's schedule to fetch the journey time.
	// First, determine the valid schedule range in the line schedule.
	sint16 first_depot_entry_offset = -1;
	for(  uint8 i=1;  i<schedule_count;  i++  ) {
		const uint8 wrap_i = (i + from_stop) % schedule_count;
		grund_t *gr = world()->lookup(schedule->at(wrap_i).pos);
		if(  gr  &&  gr->has_depot()  ) {
			first_depot_entry_offset = i;
			break;
		}
	}
	if(  first_depot_entry_offset==1  ) {
		// The next entry is a depot. No halts are reachable.
		return;
	}
	// The last reachable schedule entry is the last entry before the depot entry.
	const sint16 last_reachable_line_schedule_index = first_depot_entry_offset==-1 ? -1 : 
	line_schedule->get_corresponding_entry_index(schedule, (first_depot_entry_offset - 1 + from_stop) % schedule_count);

	// The convoy's current stop index in the line schedule
	const sint16 line_schedule_current_index = line_schedule->get_corresponding_entry_index(schedule, from_stop);
	if(  line_schedule_current_index < 0  ) {
		dbg->error("calc_reachable_halts", "Could not find line_schedule_current_index.");
		return; // The current stop is not found in the line schedule. Abort as an illegal case.
	}
	// The estimated journey time from the current stop
	// The convoy stopping time at the starting point is subtracted because the journey time of
	// the first entry contains the stopping time at the starting point, which should be excluded.
	sint32 journey_time = -line_schedule->at(line_schedule_current_index).get_median_convoy_stopping_time(); 

	const uint8 line_schedule_count = line_schedule->get_count();
	uint8 interval = 0;
	for(  uint8 i=1;  i<line_schedule_count;  i++  ) {
		const uint8 wrap_i = (i + line_schedule_current_index) % line_schedule_count;

		const halthandle_t plan_halt = haltestelle_t::get_stoppable_halt(line_schedule->at(wrap_i).pos, owner, cnv->front()->get_waytype());
		if(  plan_halt == current_halt  ) {
			if(  !line_schedule->at(wrap_i).is_no_load()  ) {
				// we will come later here again ...
				break;
			} else {
				// we will stop here again, but not load at that time.
				continue;
			}
		}
		else if(  !plan_halt.is_bound()  ||  line_schedule->at(wrap_i).is_no_unload()  ) {
			// not a halt or set no_unload. no_unload -> we cannot unload the cargo there.
			continue;
		}
		{
			// If this entry belongs to a demand-based skip section that currently has
			// no demand, this convoy will not actually stop here this cycle, so cargo
			// bound for it must not be treated as reachable/loadable right now.
			const sint16 convoy_idx = schedule->get_corresponding_entry_index(line_schedule, wrap_i);
			if(  convoy_idx>=0  &&  !cnv->chain_would_stop_at_entry((uint8)convoy_idx)  ) {
				continue;
			}
		}
		const grund_t* gr = world()->lookup(line_schedule->at(wrap_i).pos);
		if(  gr  &&  gr->has_depot()  ) {
			// Just ignore the depot entry of the line schedule.
			continue;
		}
		// Use the median of the journey time history to stabilize the estimated value
		// when something irregular happens on a single convoy.
		journey_time += line_schedule->get_median_journey_time(wrap_i, cnv->get_speedbonus_kmh());
		reachable_halts.append(haltestelle_t::reachable_halt_t(plan_halt, (uint32)max(journey_time, 0)));
		if(  temporary_load  ||  line_schedule->at(wrap_i).is_temp_unload()  ) {
			temp_stop_halts.append(haltestelle_t::reachable_halt_t(plan_halt, 0));
		}
		if(  line_schedule->at(wrap_i).is_unload_all()  ) {
			// passengers/cargos cannot keep boarding beyond this stop.
			break;
		}
		else if(  wrap_i==last_reachable_line_schedule_index  ) {
			// This is the last schedule entry which the convoy allows to reach.
			break;
		}
		else if( line_schedule->at(wrap_i).is_transfer_interval() ){
			if(interval == 1){
				break;
			}
			++interval;
		}
	}
	return;
}


/**
 * convoi an haltestelle anhalten
 *
 * minimum_loading is now stored in the object (not returned)
 */
// Calculates, per goods category, the halts (next hops) this convoy loads cargo for at
// the given halt. hat_gehalten() loads with this, and the skip section demand checks use
// it too, so a section is entered only for cargo that would really be loaded.
// The reachable halts are calculated from the schedule entry from_index (the current
// stop if negative), which must be the entry of the given halt.
void convoi_t::calc_loading_destination_halts(halthandle_t halt, inthashtable_tpl<uint16, vector_tpl<halthandle_t>>& destination_halts, sint16 from_index) const
{
	vector_tpl<haltestelle_t::reachable_halt_t> reachable_halts;
	vector_tpl<haltestelle_t::reachable_halt_t> temp_stop_halts;
	calc_reachable_halts(reachable_halts, temp_stop_halts, self, from_index);
	halt->calc_destination_halt(destination_halts, reachable_halts, temp_stop_halts, goods_catg_index, self);
	// Cargo is never loaded for the halt it is loaded at.
	FOR(vector_tpl<uint16>, category_idx, goods_catg_index) {
		if(  vector_tpl<halthandle_t>* dest_list = destination_halts.access(category_idx)  ) {
			dest_list->remove(halt);
		}
	}

	if(  schedule->is_single_freight_destination()  ) {
		// Only with the schedule's single freight destination setting.
		// Wagonload-style single-destination loading applies to freight only: a bus or
		// train must remain free to carry passengers or mail bound for many different
		// stops at once, exactly as before. Only categories other than passengers and
		// mail are restricted to a single destination halt at a time. If this convoy
		// already carries freight, restrict loading to the destination that freight is
		// bound for (see get_committed_destination()). If it carries no freight yet,
		// tentatively restrict to a single candidate destination: the nearest one that
		// freight waiting here is bound for, or else the nearest reachable one. No
		// separate "commit" step is needed, since get_committed_destination() will
		// report this destination on its own once freight bound for it is aboard.
		halthandle_t loading_target = get_committed_destination();
		if(  !loading_target.is_bound()  ) {
			halthandle_t nearest;
			vector_tpl<halthandle_t> candidate;
			FOR(vector_tpl<uint16>, category_idx, goods_catg_index) {
				if(  category_idx==goods_manager_t::INDEX_PAS  ||  category_idx==goods_manager_t::INDEX_MAIL  ) {
					continue;
				}
				FOR(vector_tpl<halthandle_t>, const& dest, destination_halts.get(category_idx)) {
					if(  !nearest.is_bound()  ) {
						nearest = dest;
					}
					candidate.clear();
					candidate.append(dest);
					if(  halt->has_goods_for_zwischenziel(category_idx, candidate)  ) {
						loading_target = dest;
						break;
					}
				}
				if(  loading_target.is_bound()  ) {
					break;
				}
			}
			if(  !loading_target.is_bound()  ) {
				loading_target = nearest;
			}
		}
		if(  loading_target.is_bound()  ) {
			FOR(vector_tpl<uint16>, category_idx, goods_catg_index) {
				if(  category_idx==goods_manager_t::INDEX_PAS  ||  category_idx==goods_manager_t::INDEX_MAIL  ) {
					continue;
				}
				vector_tpl<halthandle_t>* dest_list = destination_halts.access(category_idx);
				if(  dest_list  ) {
					const bool keep = dest_list->is_contained(loading_target);
					dest_list->clear();
					if(  keep  ) {
						dest_list->append(loading_target);
					}
				}
			}
		}
	}
}


// forget the decisions of the sections the current stop is no longer part of
void convoi_t::forget_left_section_decisions() const
{
	for(  uint32 i=0;  i<section_decisions.get_count();  ) {
		if(  section_contains(section_decisions[i].start, section_decisions[i].end, schedule->get_current_stop())  ) {
			i++;
		}
		else {
			section_decisions.remove_at(i);
		}
	}
}


void convoi_t::hat_gehalten(halthandle_t halt, uint32 halt_length_in_vehicle_steps)
{
	convoihandle_t c = self;

	// Stopping here: forget the decisions of the skip sections this stop is not part of,
	// so they are decided afresh (at the latest on departure from the stop before them,
	// see lock_upcoming_section_decision()). The section this stop is in, if any, keeps
	// its decision.
	forget_left_section_decisions();

	if(  get_coupling_convoi().is_bound() && !is_coupled()  ) {
		uncouple_convoy_by_schedule_setting();
		convoihandle_t const temp_parent_convoi = self;
		bool coupled_at_this_stop = false;
		while(  c->get_coupling_convoi().is_bound()  ) {
			// if this convoy is trying coupling, we must check the direction and reverse if needed.
			// THIS CHECK IS ONLY ONECE IN ONE COUPLING! We use a coupling_done flag in try_coupling convoy to know.
			c = c->get_coupling_convoi();
			coupled_at_this_stop |= ( c->get_schedule()->get_current_entry().is_try_coupling() && c->is_coupling_done() );
			if(c->get_schedule()->get_current_entry().is_try_coupling()) {
				c->set_coupling_done(false);
			}
			if(c->get_coupling_convoi().is_bound()&&!c->can_continue_coupling()) {
				// the new most parent or child convoy is me because I release child here!
				c->uncouple_convoi();
			}
		}
		if(  coupled_at_this_stop && get_schedule()->get_count()>1 && schedule->get_waytype()!=water_wt  ) {
			dbg->message("convoi_t::hat_gehalten()","%s coupling at this stop. check the direction at %s",get_name(),temp_parent_convoi->front()->get_pos().get_str());
			// chage the order if next direction is backward of "self"
			// Attention! reverse_convoy_coupling() must be called when loading!
			// if we call it before stop, the convoys will be reversed immediately, and it makes position calculation bug. 
			// the direction of the waiting vehicle is same? opposite?
			route_t r;
			route_t::route_result_t res = r.calc_route(welt, c->front()->get_pos(), get_schedule()->get_next_entry().pos, front(), speed_to_kmh(min_top_speed), 8888);
			bool const should_this_convoy_be_parent = (res==route_t::no_route || r.get_count()<2) ? false : ((ribi_type(r.at(0), r.at(1)) & c->front()->get_direction()) == 0 ? true : false);
			// reverse check done
			c = temp_parent_convoi;
			while(c.is_bound()) {
				c->reverse_coupling_done = true;
				c=c->get_coupling_convoi();
			}
			if(  should_this_convoy_be_parent  ) {
				temp_parent_convoi->reverse_convoy_coupling();
			}
		}
	}
	if(!is_coupled()) {
		// check the vehicle length for coupling done
		check_and_set_coupling_done_over_length();
	}

	// Count how many vehicles can load and unload.
	uint8 vehicles_loading = 0;
	uint32 convoy_length_step = 0;
	for(  uint8 idx = 0;  idx < get_vehicle_count();  idx++  ) {
		// convert 16 steps per a tile to 256 steps per a tile
		convoy_length_step += get_vehikel(idx)->get_desc()->get_length() << 4;
		if(  convoy_length_step > halt_length_in_vehicle_steps  ) {
			break;
		}
		vehicles_loading += 1;
	}

	const grund_t *next_gr = welt->lookup( schedule->get_next_entry().pos );
	// next stop in schedule will be a depot
	const bool next_depot = next_gr ? next_gr->get_depot()!=NULL : false;

	// only load vehicles in station
	// don't load when vehicle is being withdrawn
	bool changed_loading_level = false;
	uint32 time = WTT_LOADING; // min time for loading/unloading
	sint64 gewinn = 0;

	// cargo type of previous vehicle that could not be filled
	const goods_desc_t* cargo_type_prev = NULL;
	uint16 pax_boarded = 0; // total passengers that boarded at this stop
	bool loading_needed = !get_no_load()  &&  !next_depot  &&  !is_invalid_convoy();
	// When load_before_departure is enabled, load cargos only when the departure time condition is satisfied.
	convoihandle_t leading_convoy = get_most_parent_convoi();
	if(  leading_convoy->schedule->get_current_entry().get_wait_for_time()  &&  schedule->get_current_entry().is_load_before_departure()  ) {
		loading_needed &= (leading_convoy->scheduled_departure_time!=0  &&  is_first_ticks_bigger(welt->get_ticks(), leading_convoy->scheduled_departure_time - time));
	}
	else if(schedule->get_current_entry().waiting_time_shift > 0  &&  schedule->get_current_entry().is_load_before_departure() ){
		loading_needed &= (schedule->get_current_entry().waiting_time_shift > 0  &&  welt->get_ticks() - arrived_time >= welt->ticks_per_world_month / schedule->get_current_entry().waiting_time_shift);
	}

	inthashtable_tpl<uint16, vector_tpl<halthandle_t>> destination_halts;
	calc_loading_destination_halts(halt, destination_halts);

	// max freight weight (kg) of this stop. 0 means no limit.
	const uint32 max_freight_weight = (uint32)schedule->get_current_entry().max_freight_weight * 1000;

	// fetch fresh cargos.
	if(  loading_needed  ) {
		FOR(vector_tpl<uint16>, category_idx, goods_catg_index) {
			vector_tpl<haltestelle_t::loadable_fresh_goods_t> loadable_fresh_goods;
			halt->fetch_loadable_fresh_goods(loadable_fresh_goods, category_idx, destination_halts.get(category_idx));
			FOR(vector_tpl<haltestelle_t::loadable_fresh_goods_t>, &goods, loadable_fresh_goods) {
				fetched_fresh_goods.append(fetched_fresh_goods_t(goods.amount, goods.arrived_time));
			}
		}
	}
	

	for(unsigned i=0; i<((halt->is_allow_unload_longer_convoy()||get_unload_all())?anz_vehikel:vehicles_loading); i++) {
		vehicle_t* v = fahr[i];

		// we need not to call this on the same position
		if(  v->last_stop_pos != v->get_pos()  ) {
			sint64 tmp;
			// calc_revenue; a leg ridden aboard a carrier pays the carrier its share first
			gewinn += tmp = deduct_shipping_income_share( v->calc_revenue(v->last_stop_pos, v->get_pos() ), v );
			owner->book_revenue(tmp, fahr[0]->get_pos().get_2d(), get_schedule()->get_waytype(), v->get_cargo_type()->get_index());
			v->last_stop_pos = v->get_pos();
		}

		// The total amount of goods which are loaded and unloaded
		uint16 amount;
		if(  !schedule->get_current_entry().is_no_unload() ) {
			amount = v->unload_cargo(halt, next_depot  ||  (schedule->get_current_entry().is_unload_all()  &&  !unloading_done)  ||  get_unload_all()  );
		} else {
			amount = 0;
		}
		bool allow_overload_car = (v->get_cargo_type()->get_catg_index()==0)&&(world()->get_settings().is_allow_overloading());
		const uint16 max_load_percentage = allow_overload_car ? ( uint16)get_schedule()->get_current_entry().maximum_loading: (uint16)min(get_schedule()->get_current_entry().maximum_loading,100);
		uint16 capacity_left = (v->get_cargo_max()*max_load_percentage/100 > v->get_total_cargo())?v->get_cargo_max()*max_load_percentage/100 - v->get_total_cargo(): 0;
		if(  max_freight_weight>0  &&  capacity_left>0  ) {
			// do not load beyond the max freight weight.
			// (recalculated here because vehicles before this one may have loaded or unloaded)
			const uint32 freight_weight = get_freight_weight();
			const uint32 weight_per_unit = get_heaviest_weight_per_unit( v->get_cargo_type() );
			if(  weight_per_unit>0  ) {
				const uint32 weight_left = max_freight_weight>freight_weight ? max_freight_weight-freight_weight : 0;
				capacity_left = (uint16)min( (uint32)capacity_left, weight_left/weight_per_unit );
			}
		}

		if(  loading_needed  &&  capacity_left > 0  &&  halt->gibt_ab(v->get_cargo_type())  &&  vehicles_loading > i  ) {
			// load if: unloaded something (might go back) or previous non-filled car requested different cargo type
			if (amount>0  ||  cargo_type_prev==NULL  ||  !cargo_type_prev->is_interchangeable(v->get_cargo_type())) {
				// load
				const vector_tpl<halthandle_t> &destinations = destination_halts.get(v->get_cargo_type()->get_catg_index());
				const uint16 loaded = fetch_goods_and_load(v, halt, destinations, capacity_left);
				amount += loaded;
				if(  v->get_cargo_type()->get_catg_index() == goods_manager_t::INDEX_PAS  ) {
					pax_boarded += loaded;
				}
			}
			if (v->get_total_cargo() < v->get_cargo_max()) {
				// not full
				cargo_type_prev = v->get_cargo_type();
			}
		}

		if(  amount  ) {
			if( !schedule->is_full_load_time() ){
				time = max( time, (amount*v->get_desc()->get_loading_time()) / max(v->get_cargo_max(), 1) );
			}
			else{
				time = max( time, (max(v->get_cargo_max(),v->get_total_cargo())*2*v->get_desc()->get_loading_time()) / max(v->get_cargo_max(), 1) );
			}
			v->mark_image_dirty(v->get_image(), 0);
			v->calc_image();
			changed_loading_level = true;
		}
		else if( halt.is_bound() && schedule->is_full_load_time() ){
			time = max( time, (max(v->get_cargo_max(),v->get_total_cargo())*2*v->get_desc()->get_loading_time()) / max(v->get_cargo_max(), 1) );
		}
	}
	// The shipped leg has now been settled for every vehicle - any later leg is our own again.
	shipping_income_carrier = convoihandle_t();

	// Grant departure allowance to a waiting convoy of another line, if configured.
	// This runs after unloading (self and all coupling children) so that goods just
	// unloaded here are already available at the halt for the released convoy to load.
	if(  !unloading_done  ||  waiting_for_departure_make_another_convoy_depart  ) {
		waiting_for_departure_make_another_convoy_depart = !allow_other_convoy_to_depart(halt);
	}
	if(  !schedule->get_current_entry().is_no_unload()  ) 
	{
		// after unload all, this flag should be false
		set_unload_all(false);
	}
	unloading_done = true;
	freight_info_resort |= changed_loading_level;
	if(  changed_loading_level  ) {
		halt->recalc_status();
	}

	// Revenue for the halt owner based on passengers that actually boarded
	if(  pax_boarded > 0  ) {
		halt->book_pax_boarding_revenue(pax_boarded);
	}

	// any unloading/loading went on?
	if(  changed_loading_level  ) {
		calc_loading();
	}
	loading_limit = schedule->get_current_entry().minimum_loading;
	loading_waiting_time = schedule->get_current_entry().waiting_time_shift>0? welt->ticks_per_world_month/schedule->get_current_entry().waiting_time_shift:0;

	// update statistics of average speed
	if(  distance_since_last_stop  ) {
		financial_history[0][CONVOI_MAXSPEED] *= maxspeed_average_count;
		financial_history[0][CONVOI_MAXSPEED] += get_speedbonus_kmh();
		maxspeed_average_count ++;
		financial_history[0][CONVOI_MAXSPEED] /= maxspeed_average_count;
	}
	distance_since_last_stop = 0;
	sum_speed_limit = 0;

	if(gewinn) {
		jahresgewinn += gewinn;

		book(gewinn, CONVOI_PROFIT);
		book(gewinn, CONVOI_REVENUE);
	}

	// uncouple convoy if needed.
	if(  coupling_convoi.is_bound()  &&  !can_continue_coupling()  ) {
		uncouple_convoi();
	}

	if(  !is_coupled()  &&  !coupling_convoi.is_bound()  &&  withdraw  ) {
		// destroy when empty, alone
		if(  goods_catg_index.empty()  ) {
			self_destruct();
			return;
		}
		// because loading_level is int value, we must check empty
		bool empty=true;
		for(  uint8 i=0; i<anz_vehikel; i++  ) {
			empty&=(get_vehikel(i)->get_total_cargo()==0);
			if(!empty){
				break;
			}
		}
		if (  empty  ) {
			self_destruct();
			return;
		}
	}

	c = self;
	if(  !is_coupled()  &&  recalc_min_top_speed  ) {
		check_electrification();
		calc_min_top_speed();
		while(  c.is_bound()  ) {
			c->set_min_top_speed(min_top_speed);
			c->reset_recalc_min_top_speed();
			c = c->get_coupling_convoi();
		}
	}

	if(  coupling_convoi.is_bound()  ) {
		// load/unload cargo of coupling convoy.
		coupling_convoi->hat_gehalten(halt, coupling_convoi->calc_available_halt_length_in_vehicle_steps(coupling_convoi->front()->get_pos(), coupling_convoi->front()->get_direction()));
	}

	bool coupling_cond = (self->get_schedule()->get_current_entry().is_wait_for_coupling()  &&  !self->is_coupling_done()  &&  !(self->get_coupling_convoi().is_bound()  &&  self->is_coupled()));
	bool departure_cond = false;
	scheduled_coupling_delay_tolerance = (uint64)self->get_schedule()->get_current_entry().delay_tolerance * world()->ticks_per_world_month / world()->get_settings().get_spacing_shift_divisor();

	c = self;
	bool is_coupling_in_progress = false;
	while (  c.is_bound()  ) {
		is_coupling_in_progress |= c->get_convoi_coupling_in_progress().is_bound();
		c = c->get_coupling_convoi();
	}
	if ( coupling_cond ){
		departure_cond = (  scheduled_departure_time!=0  &&  is_first_ticks_bigger(welt->get_ticks(), scheduled_departure_time + scheduled_coupling_delay_tolerance - time)  )  &&  !is_coupling_in_progress;
	}
	else{
		departure_cond = (  scheduled_departure_time!=0  &&  is_first_ticks_bigger(welt->get_ticks(), scheduled_departure_time - time)  )  &&  !is_coupling_in_progress;
	}

	// reverse convoi
	if (  get_schedule()->get_current_entry().is_reverse_convoy()  ){
		reversing_needed = true;
		// reverse image direction after departire, in drive_to()
	}

	// Convoy shipping. Run before loading so that a convoy put ashore here is on the map for
	// the rest of this stop, and so that a convoy taken aboard has already finished loading
	// its own goods (it went through hat_gehalten() itself earlier in this halt's queue).
	if(  is_carrying_convoys()  ||  has_shipping_capacity()  ) {
		handle_shipping_at_halt( halt );
	}
	if(  !is_coupled()  ) {
		// Register as waiting only once loading, coupling and departure allowance are done,
		// as for a normal departure. Once registered, keep calling it so the "no carrier
		// came" report still fires even if the conditions no longer hold.
		if(  is_waiting_for_carrier()  &&  (shipping_wait_since != 0  ||  (can_start_shipping(self, arrived_time)  &&  !is_coupling_in_progress))  ) {
			try_start_shipping( halt );
		}
	}

	// reverse order of coupling/coupled convois
	if (  coupling_convoi.is_bound()  &&  !is_coupled()  &&  !is_waiting_for_coupling()  &&  !reverse_coupling_done  )
	{
		bool should_reverse_coupling_done = false;
		// Water and road vehicles do not use direction-based coupling reversal; only explicit REVERSE_COUPLING flag applies.
		if(  front()->get_waytype() != water_wt  &&  front()->get_waytype() != road_wt
		  &&  (world()->get_settings().is_default_reverse() || get_schedule()->is_reverse_default())  ) {
			// the direction of the waiting vehicle is same? opposite?
			route_t r;
			route_t::route_result_t res = r.calc_route(welt, front()->get_pos(), get_schedule()->get_next_entry().pos, front(), speed_to_kmh(min_top_speed), 8888);
			should_reverse_coupling_done = (res==route_t::no_route || r.get_count()<2) ? false : ((ribi_type(r.at(0), r.at(1)) & front()->get_direction()) == 0 ? true : false);
		}
		// reverse check done
		c = self;
		while(c.is_bound()) {
			c->reverse_coupling_done = true;
			c=c->get_coupling_convoi();
		}
		dbg->message("convoi_t::hat_gehalten()","check direction and reverse");
		if(get_schedule()->get_current_entry().is_reverse_convoi_coupling()^(should_reverse_coupling_done)) {
			reverse_convoy_coupling();
		}
	}

	// A coupled child departs with its parent, and the parent's can_depart() already checks
	// the conditions of all children. So only the most parent convoy judges the departure.
	if(  !is_coupled()  &&  scheduled_departure_time==0  &&  state!=SUSPENSION_LOADING  ) {
		// The waiting convoy may have booked a slot before a try-coupling convoy coupled and became
		// the new parent. Find the child (holder) which still holds the slot at this halt.
		convoihandle_t holder;
		for(  convoihandle_t cc = coupling_convoi;  cc.is_bound();  cc = cc->get_coupling_convoi()  ) {
			if(  cc->get_departure_time()>0  &&  halt->is_departure_booked_by(cc->get_departure_time(), self)  ) {
				holder = cc;
				break;
			}
		}
		// The parent books its own slot only when it waits for the departure time and its slot group differs.
		// Otherwise the train rides on the holder's slot.
		const bool own_slot = holder.is_bound()  &&  schedule->get_current_entry().get_wait_for_time()  &&  !haltestelle_t::is_same_departure_slot_group(self, holder);

		if(  holder.is_bound()  &&  !own_slot  ) {
			// ride on the holder's slot.
			scheduled_departure_time = holder->get_departure_time();
		}
		else {
			bool need_coupling_at_this_stop = false;
			// departure judgement is done in a helper function.
			departure_cond = can_depart(self, halt, arrived_time,
				 time, need_coupling_at_this_stop, scheduled_departure_time) && !is_coupling_in_progress;
			if(  own_slot  ) {
				if(  scheduled_departure_time>0  ) {
					// The parent got its own slot. Only now the holder gives its slot back,
					// so that the train always holds one slot.
					holder->release_departure_slot(halt);
				}
				else if(  !is_first_ticks_bigger(holder->get_departure_time(), welt->get_ticks())  ) {
					// The parent could not get its own slot until the holder's departure time.
					// The holder's slot takes priority. The parent retries every step until then.
					scheduled_departure_time = holder->get_departure_time();
				}
			}
		}

		if(  scheduled_departure_time>0  ){
			// The convoy should depart in the next or later step
			// to load cargo and do coupling.
			departure_cond = false;
		}
	}

	if(  state==SUSPENSION_LOADING  ) {
		departure_cond = false;
	}
	if(  !is_coupled()  &&  is_waiting_for_disembark( halt )  ) {
		// a convoy aboard still has to get off here and waits for room on its tile
		departure_cond = false;
	}

	// loading is finished => maybe drive on
	if(  is_coupled()  ||  departure_cond  ) {

		calc_speedbonus_kmh();

		// add available capacity after loading(!) to statistics
		for (unsigned i = 0; i<anz_vehikel; i++) {
			book(get_vehikel(i)->get_cargo_max()-get_vehikel(i)->get_total_cargo(), CONVOI_CAPACITY);
		}

		// Advance schedule
		if(  !is_coupled()  ) {
			// Fix the go/no-go decision of a skip section entered next, for this convoy and
			// every coupled convoy, while still loading at the stop before it.
			for(  convoihandle_t lc = self;  lc.is_bound();  lc = lc->get_coupling_convoi()  ) {
				lc->lock_upcoming_section_decision();
			}
			push_goods_waiting_time_if_needed();
			push_convoy_stopping_time();
			schedule->advance();
			state = ROUTING_1;
			loading_limit = 0;
			loading_waiting_time = 0;
			coupling_done = false;
			waiting_for_departure_allowance_by_other_convoy = false;
			scheduled_departure_time = 0;
			// Advance schedule of coupling convoy recursively.
			convoihandle_t c_cnv = coupling_convoi;
			while(  c_cnv.is_bound()  ) {
				c_cnv->push_goods_waiting_time_if_needed();
				c_cnv->push_convoy_stopping_time();
				c_cnv->get_schedule()->advance();
				c_cnv->set_state(COUPLED);
				c_cnv->set_coupling_done(false);
				c_cnv->set_waiting_for_departure_allowance_by_other_convoy(false);
				c_cnv->reset_departure_time();
				c_cnv = c_cnv->get_coupling_convoi();
			}
			if (  front()->get_waytype()==air_wt  ) {
				reversed = true;
			}
		}
	}

	INT_CHECK( "convoi_t::hat_gehalten" );

	// at least wait the minimum time for loading
	if(  !is_coupled()  &&  scheduled_departure_time>0  ) {
		const sint64 ticks_remain = (uint64)scheduled_departure_time - (uint64)time - (uint64)welt->get_ticks();
		if(  ticks_remain<(sint64)time  ) {
			// this convoy is about to start. we don't want to wait for 2000 ms or more.
			// just wait for ticks_remain
			time = max(0, ticks_remain);
		}
	}
	wait_lock = time;
}


uint16 convoi_t::fetch_goods_and_load(vehicle_t* vehicle, const halthandle_t halt, const vector_tpl<halthandle_t> destination_halts, uint32 requested_amount) {
	slist_tpl<ware_t> fetched_goods;
	if(  welt->get_settings().get_first_come_first_serve(vehicle->get_cargo_type()->get_catg_index())  ) {
		halt->fetch_goods_FIFO(fetched_goods, vehicle->get_cargo_type(), requested_amount, destination_halts);
	} else {
		halt->fetch_goods_nearest_first(fetched_goods, vehicle->get_cargo_type(), requested_amount, destination_halts);
	}
	return vehicle->load_cargo(fetched_goods);
}

sint32 convoi_t::get_capacity_left() const
{
	sint32 convoy_capacity_left = 0;
	// Same treatment as calc_loading(): a carrier's shipping space is real capacity, but the
	// load sitting in it is held as convoy handles, not as cargo in the vehicles, so it is
	// added once per shipping good instead of per vehicle.
	const goods_desc_t *counted[16] = { NULL };
	uint32 counted_num = 0;
	const sint32 min_pct = (sint32)get_schedule()->get_current_entry().minimum_loading;
	for( uint8 i=0; i<anz_vehikel; i++) {
		const goods_desc_t *g = fahr[i]->get_cargo_type();
		if(  goods_manager_t::is_shipping_goods( g )  ) {
			// capacity and load both come from the helpers, once per good
			bool seen = false;
			for(  uint32 n = 0;  n < counted_num;  n++  ) {
				seen |= (counted[n] == g);
			}
			if(  !seen  &&  counted_num < lengthof(counted)  ) {
				counted[counted_num++] = g;
				const uint32 cap = get_shipping_capacity_for_goods( g );
				convoy_capacity_left += (sint32)cap * min_pct/100;
				convoy_capacity_left -= (sint32)get_shipping_load_for_goods( g );
			}
			continue;
		}
		convoy_capacity_left += (sint32)fahr[i]->get_cargo_max() * min_pct/100;
		convoy_capacity_left -= fahr[i]->get_total_cargo();
	}
	return convoy_capacity_left;
}


void convoi_t::push_goods_waiting_time_if_needed() {
	if(  fetched_fresh_goods.empty()  ) {
		// No need to calculate and push the goods waiting time.
		return;
	}
	
	const uint32 current_ticks = welt->get_ticks();
	uint64 weighed_sum_waiting_time = 0;
	uint64 total_goods_amount = 0;

	FOR(vector_tpl<fetched_fresh_goods_t>, const& g, fetched_fresh_goods) {
		const sint32 waiting_time = subtract_ticks(current_ticks, g.arrived_time);
		if(  g.arrived_time==INVALID_CARGO_ARRIVED_TIME  ||  waiting_time<=0  ) {
			continue;
		}
		weighed_sum_waiting_time += g.amount * (uint32)waiting_time;
		total_goods_amount += g.amount;
	}
	fetched_fresh_goods.clear();

	if(  total_goods_amount==0  ) {
		return;
	}
	uint32 average_waiting_time = weighed_sum_waiting_time / total_goods_amount;
	const linehandle_t line = get_line();
	schedule_t* schedule_to_push = line.is_bound() ? line->get_schedule() : schedule;
	const sint16 current_index_on_line_schedule = schedule_to_push->get_corresponding_entry_index(schedule, schedule->get_current_stop());
	if(  current_index_on_line_schedule<0  ) {
		dbg->error("convoi_t::push_goods_waiting_time_if_needed() ", "Could not find a stop index %i for push waitinig time.", schedule->get_current_stop());
		return;
	}
	schedule_to_push->at((uint8)current_index_on_line_schedule).push_waiting_time(average_waiting_time);


	// update journey time window
	gui_goods_waiting_time_t* window = dynamic_cast<gui_goods_waiting_time_t*>(win_get_magic((ptrdiff_t)line.get_rep()));
	if(  window  ) {
		window->update();
	}
}


void convoi_t::push_convoy_stopping_time() {
	const uint32 current_ticks = welt->get_ticks();
	if(  time_last_arrived==0  ||  time_last_arrived >= current_ticks  ) {
		// time_last_arrived is not available.
		return;
	}
	const uint32 stopping_time = subtract_ticks( current_ticks, time_last_arrived );
	const linehandle_t line = get_line();
	schedule_t* line_schedule = line.is_bound() ? line->get_schedule() : schedule;
	const sint16 current_index_on_line_schedule = line_schedule->get_corresponding_entry_index(schedule, schedule->get_current_stop());
	if(  current_index_on_line_schedule>=0  ) {
		line_schedule->at(current_index_on_line_schedule).push_convoy_stopping_time(stopping_time);
	}
}


sint64 convoi_t::calc_restwert() const
{
	sint64 result = 0;

	for(uint i=0; i<anz_vehikel; i++) {
		result += fahr[i]->calc_sale_value();
	}
	return result;
}


void convoi_t::set_suspension( bool y )
{
	if( is_shipped() ) {
		// aboard a carrier: there is nothing to suspend, and leaving SHIPPED would strand it
		return;
	}
	if( is_coupled() ) {
		// nothing to do
		return;
	}
	if( is_loading() ) {
		state = y? SUSPENSION_LOADING: LOADING;
		return;
	}
	// end suspension
	if( !y ) {
		// re-driving
		if( state==EDIT_SCHEDULE ) {
			// please close schedule window.
			return;
		}
		state = DRIVING;
		return;
	}
	// set 
	if( state!=EDIT_SCHEDULE ) {
		state = SUSPENSION;
		return;
	}
}


/**
 * Calculate loading_level and loading_limit. This depends on current state (loading or not).
 */
void convoi_t::calc_loading()
{
	int fracht_max = 0;
	int fracht_menge = 0;
	// Convoy shipping: space for carried convoys counts towards the loading percentage just
	// like cargo does, so minimum_loading on a ferry means "wait until this full of convoys".
	// The carried load is not held in the vehicles (there is no ware_t for it), so it has to
	// be added per shipping good rather than per vehicle - and only once per good, since
	// several vehicles can share one pool and rail and tram share one good.
	const goods_desc_t *counted[16] = { NULL };
	uint32 counted_num = 0;
	for(unsigned i=0; i<anz_vehikel; i++) {
		const vehicle_t* v = fahr[i];
		const goods_desc_t *g = v->get_cargo_type();
		if(  goods_manager_t::is_shipping_goods( g )  ) {
			// capacity is summed per good inside the helper, so add both once per good rather
			// than the capacity per vehicle and the load per good
			bool seen = false;
			for(  uint32 n = 0;  n < counted_num;  n++  ) {
				seen |= (counted[n] == g);
			}
			if(  !seen  &&  counted_num < lengthof(counted)  ) {
				counted[counted_num++] = g;
				const uint32 cap = get_shipping_capacity_for_goods( g );
				fracht_max   += (int)cap;
				fracht_menge += (int)get_shipping_load_for_goods( g );
			}
			continue;
		}
		fracht_max += v->get_cargo_max();
		fracht_menge += v->get_total_cargo();
	}
	loading_level = fracht_max > 0 ? (fracht_menge*100)/fracht_max : 100;
	loading_limit = 0; // will be set correctly from hat_gehalten() routine
	loading_waiting_time = 0;
	// since weight has changed
	recalc_data=true;
}

uint32 convoi_t::get_freight_weight() const
{
	uint32 weight = 0;
	for(  uint8 i=0;  i<anz_vehikel;  i++  ) {
		weight += fahr[i]->get_cargo_weight();
	}
	return weight;
}


bool convoi_t::is_freight_weight_full() const
{
	const schedule_entry_t &entry = schedule->get_current_entry();
	const uint32 max_freight_weight = (uint32)entry.max_freight_weight * 1000;
	if(  max_freight_weight==0  ) {
		return false;
	}
	const uint32 freight_weight = get_freight_weight();
	if(  freight_weight>=max_freight_weight  ) {
		return true;
	}
	// The limit is not reached exactly, but if no vehicle can take one more unit
	// without exceeding it, the convoy cannot load any more.
	const uint32 weight_left = max_freight_weight - freight_weight;
	for(  uint8 i=0;  i<anz_vehikel;  i++  ) {
		const vehicle_t *v = fahr[i];
		const goods_desc_t *g = v->get_cargo_type();
		if(  g==goods_manager_t::none  ||  v->get_cargo_max()==0  ||  goods_manager_t::is_shipping_goods( g )  ) {
			continue;
		}
		// same capacity limit as in hat_gehalten()
		const bool allow_overload_car = (g->get_catg_index()==0)&&(welt->get_settings().is_allow_overloading());
		const uint32 max_load_percentage = allow_overload_car ? (uint32)entry.maximum_loading : min((uint32)entry.maximum_loading, 100u);
		if(  (uint32)v->get_total_cargo() >= (uint32)v->get_cargo_max()*max_load_percentage/100  ) {
			continue; // this vehicle is full anyway
		}
		const uint32 weight_per_unit = get_heaviest_weight_per_unit( g );
		if(  weight_per_unit<=weight_left  ) {
			return false; // still can load
		}
	}
	return true;
}


sint32 convoi_t::get_max_loading() const
{
	sint32 max_loading = 0;
	for(unsigned i=0; i<anz_vehikel; i++) {
		const vehicle_t* v = fahr[i];
		max_loading += v->get_cargo_max();
	}
	return max_loading;
}

void convoi_t::calc_speedbonus_kmh()
{
	// init with default
	const sint32 cnv_min_top_kmh = speed_to_kmh( min_top_speed );
	speedbonus_kmh = cnv_min_top_kmh;
	// flying aircraft have 0 friction --> speed not limited by power, so just use top_speed
	if(  front()!=NULL  &&  front()->get_waytype() != air_wt  ) {
		sint32 total_max_weight = 0;
		sint32 total_weight = 0;
		for(  unsigned i=0;  i<anz_vehikel;  i++  ) {
			const vehicle_desc_t* const desc = fahr[i]->get_desc();
			total_max_weight += desc->get_weight();
			total_weight += fahr[i]->get_total_weight(); // convoi_t::sum_gesamweight may not be updated yet when this method is called...
			if(  desc->get_freight_type() == goods_manager_t::none  ) {
				; // nothing
			}
			else if(  desc->get_freight_type()->get_catg() == 0  ) {
				// use full weight for passengers, mail, and special goods
				total_max_weight += desc->get_freight_type()->get_weight_per_unit() * desc->get_capacity();
			}
			else {
				// use actual weight for regular goods
				total_max_weight += fahr[i]->get_cargo_weight();
			}
		}
		// very old vehicles have zero weight ...
		if(  total_weight>0  ) {

			speedbonus_kmh = speed_to_kmh( calc_max_speed(sum_gear_and_power, total_max_weight, min_top_speed) );

			// convoi overtakers use current actual weight for achievable speed
			if(  front()->get_overtaker()  ) {
				max_power_speed = calc_max_speed(sum_gear_and_power, total_weight, min_top_speed);
			}
		}
	}
}


// return the current bonus speed
sint32 convoi_t::get_speedbonus_kmh() const
{
	if(  distance_since_last_stop > 0  &&  front()!=NULL  &&  front()->get_waytype() != air_wt  ) {
		return min( speedbonus_kmh, (sint32)(sum_speed_limit / distance_since_last_stop) );
	}
	return speedbonus_kmh;
}


// return the current bonus speed
uint32 convoi_t::get_average_kmh() const
{
	if(  distance_since_last_stop > 0  ) {
		return sum_speed_limit / distance_since_last_stop;
	}
	return speedbonus_kmh;
}


// braking taper for the last tiles of a leg, taken from the old
// gui_departure_board_t::calc_ticks_until_arrival()
static void accumulate_leg_ticks( uint32 &delta_t, sint32 tiles, uint32 kmh_average )
{
	if(  tiles > 1  &&  kmh_average > 25   ) { tiles--; delta_t += 3276; } // (1 << (8+12)) / kmh_to_speed(25)
	if(  tiles > 1  &&  kmh_average > 50   ) { tiles--; delta_t += 1638; }
	if(  tiles > 1  &&  kmh_average > 100  ) { tiles--; delta_t += 819;  }
	if(  tiles > 0  ) {
		delta_t += (uint32)( ( (sint64)tiles << (8+12) ) / kmh_to_speed( max( kmh_average, 1u ) ) );
	}
}


uint32 convoi_t::calc_ticks_until_arrival( convoihandle_t cnv, const vector_tpl<koord3d> *route_tiles, bool add_stop_time )
{
	if(  !cnv.is_bound()  ) {
		return 0;
	}

	uint32 kmh = cnv->get_average_kmh();
	if(  kmh == 0  ) {
		// never ran (e.g. a fresh line): fall back to the top speed
		kmh = speed_to_kmh( cnv->get_min_top_speed() );
	}
	const uint32 kmh_average = max( (kmh * 900) / 1024u, 1u );

	uint32 delta_t = 0;

	if(  route_tiles == NULL  ) {
		// original behaviour: time to the end of the convoy's current route
		sint32 delta_tiles = cnv->get_route()->get_count() - cnv->front()->get_route_index();
		accumulate_leg_ticks( delta_t, delta_tiles, kmh_average );
		if(  cnv->get_state() != convoi_t::DRIVING  ) {
			delta_t += kmh_average * 25; // extra time for acceleration
		}
		return delta_t;
	}

	// arbitrary route: sum the legs and add an estimated dwell at each halt
	uint32 stop_ticks = 0;
	if(  add_stop_time  ) {
		for(  uint8 i = 0;  i < cnv->get_vehicle_count();  i++  ) {
			stop_ticks = max( stop_ticks, cnv->get_vehikel(i)->get_desc()->get_loading_time() );
		}
		if(  stop_ticks == 0  ) {
			stop_ticks = 2000; // WTT_LOADING default
		}
	}

	sint32 run_tiles = 0;
	halthandle_t prev_halt;
	const uint32 n = route_tiles->get_count();
	for(  uint32 i = 0;  i < n;  i++  ) {
		const koord3d pos = (*route_tiles)[i];
		if(  pos == koord3d::invalid  ) {
			// gap between two legs that could not be connected
			accumulate_leg_ticks( delta_t, run_tiles, kmh_average );
			run_tiles = 0;
			prev_halt = halthandle_t();
			continue;
		}
		const halthandle_t halt = haltestelle_t::get_halt( pos, cnv->get_owner() );
		if(  halt.is_bound()  &&  halt != prev_halt  ) {
			// arrived at a (new) halt: finish the leg, brake, and dwell
			accumulate_leg_ticks( delta_t, run_tiles, kmh_average );
			run_tiles = 0;
			delta_t += stop_ticks;
		}
		prev_halt = halt;
		run_tiles++;
	}
	accumulate_leg_ticks( delta_t, run_tiles, kmh_average );
	return delta_t;
}


/**
 * Schedule convois for self destruction. Will be executed
 * upon next sync step
 */
void convoi_t::self_destruct()
{
	line_update_pending = linehandle_t(); // does not bother to add it to a new line anyway ...
	// convois in depot are not contained in the map array!
	if(state==INITIAL) {
		// a depot convoy has no parent on the map, unless a coupling was broken; then the
		// parent must not keep a link to a convoy that is gone
		if(  parent_convoi.is_bound()  ) {
			dbg->error( "convoi_t::self_destruct()", "%s is in a depot, but pulled by %s => uncoupled", get_name(), parent_convoi->get_name() );
			cut_from_parent_convoi();
		}
		destroy();
		return;
	}
	else if(  is_coupled()  ) {
		parent_convoi->uncouple_convoi();
	}
	else if(  is_shipped()  &&  parent_convoi.is_bound()  ) {
		// Aboard a carrier a child is SHIPPED rather than COUPLED, so the branch above misses
		// it and the parent would keep a link to a convoy that is about to vanish. Cut the link
		// by hand: uncouple_convoi() would recalculate routes and electrification for convoys
		// that stand on no tile, and would set us to ROUTING_1. Our own children are left
		// SHIPPED with neither parent nor carrier once we are gone, which step() already
		// repairs by sending them to a depot.
		parent_convoi->coupling_convoi = convoihandle_t();
		parent_convoi->back()->set_last( true );
		parent_convoi = convoihandle_t();
	}
	state = SELF_DESTRUCT;
	wait_lock = 0;
}


/**
 * Helper method to remove convois from the map that cannot
 * removed normally (i.e. by sending to a depot) anymore.
 * This is a workaround for bugs in the game.
 */
void convoi_t::destroy()
{
	// Convoy shipping: never let a carrier take its passengers down with it. They belong to
	// other players as often as not, so they go to a depot and are only destroyed when there
	// is no depot left that could take them.
	if(  is_carrying_convoys()  ) {
		disembark_all_forced();
	}
	// and if we are ourselves aboard something, tell the carrier we are gone. The handle would
	// invalidate on its own, but leaving stale entries would distort its capacity accounting.
	if(  carrier_convoi.is_bound()  ) {
		carrier_convoi->shipped_convois.remove( self );
		carrier_convoi = convoihandle_t();
	}

	// can be only done here, with a valid convoihandle ...
	if(fahr[0]) {
		fahr[0]->set_convoi(NULL);
	}

	if(  state == INITIAL  ) {
		// in depot => not on map
		for(  uint8 i = anz_vehikel;  i-- != 0;  ) {
			// ... unless a broken coupling put the car on a tile anyway (a parent on the map
			// pulled this depot convoy). Deleting such a car without leave_tile() leaves a
			// dangling object on the tile => crash (pure virtual call) on the next step/redraw.
			grund_t *gr = welt->lookup( fahr[i]->get_pos() );
			if(  gr  &&  gr->obj_ist_da( fahr[i] )  ) {
				dbg->error( "convoi_t::destroy()", "car %i of %s is in a depot, but on the tile %s => removed from there", i, get_name(), fahr[i]->get_pos().get_str() );
				fahr[i]->clear_flag( obj_t::not_on_map );
			}
			else {
				fahr[i]->set_flag( obj_t::not_on_map );
			}
		}
	}
	state = SELF_DESTRUCT;

	if(schedule!=NULL  &&  !schedule->is_editing_finished()) {
		destroy_win((ptrdiff_t)schedule);
	}

	if(  line.is_bound()  ) {
		// needs to be done here to remove correctly ware catg from lines
		unset_line();
		delete schedule;
		schedule = NULL;
	}

	// pay the current value
	owner->book_new_vehicle( calc_restwert(), get_pos().get_2d(), fahr[0] ? fahr[0]->get_desc()->get_waytype() : ignore_wt );

	for(  uint8 i = anz_vehikel;  i-- != 0;  ) {
		if(  !fahr[i]->get_flag( obj_t::not_on_map )  ) {
			// remove from rails/roads/crossings
			fahr[i]->set_last( true );
			fahr[i]->set_pos_next(koord3d::invalid);	// to removed from crossings and reservations
			fahr[i]->leave_tile();
			fahr[i]->set_flag( obj_t::not_on_map );
		}
		// no need to substract maintenance, since it is booked as running costs

		fahr[i]->discard_cargo();
		fahr[i]->cleanup(owner);
		delete fahr[i];
	}
	anz_vehikel = 0;

	delete this;
}


/**
 * Debug info nach stderr
 */
void convoi_t::dump() const
{
	dbg->debug("convoi::dump()",
		"\nanz_vehikel = %d\n"
		"wait_lock = %d\n"
		"owner_n = %d\n"
		"akt_speed = %d\n"
		"akt_speed_soll = %d\n"
		"sp_soll = %d\n"
		"state = %d\n"
		"statename = %s\n"
		"alte_richtung = %d\n"
		"jahresgewinn = %ld\n" // %lld crashes mingw now, cast gewinn to long ...
		"name = '%s'\n"
		"line_id = '%d'\n"
		"schedule = '%p'",
		(int)anz_vehikel,
		(int)wait_lock,
		(int)welt->sp2num(owner),
		(int)akt_speed,
		(int)akt_speed_soll,
		(int)sp_soll,
		(int)state,
		(const char *)(state_names[state]),
		(int)alte_richtung,
		(long)(jahresgewinn/100),
		(const char *)name_and_id,
		line.is_bound() ? line.get_id() : 0,
		(const void *)schedule );
}


void convoi_t::book(sint64 amount, int cost_type)
{
	assert(  cost_type<MAX_CONVOI_COST);

	financial_history[0][cost_type] += amount;
	if (line.is_bound()) {
		line->book( amount, simline_t::convoi_to_line_catgory(cost_type) );
	}
}


void convoi_t::init_financial_history()
{
	for (int j = 0; j<MAX_CONVOI_COST; j++) {
		for (size_t k = MAX_MONTHS; k-- != 0;) {
			financial_history[k][j] = 0;
		}
	}
}


sint64 convoi_t::get_purchase_cost() const
{
	sint64 purchase_cost = 0;
	for(  unsigned i = 0;  i < get_vehicle_count();  i++  ) {
		purchase_cost += fahr[i]->get_desc()->get_price();
	}
	return purchase_cost;
}


/**
* set line
* since convoys must operate on a copy of the route's schedule, we apply a fresh copy
*/
void convoi_t::set_line(linehandle_t org_line)
{
	// to remove a convoi from a line, call unset_line()
	if(!org_line.is_bound()) {
		unset_line();
	}
	if(  line.is_bound()  ) {
		unset_line();
	}
	else {
		// originally a lineless convoy -> unregister itself from stops as it now belongs to a line
		unregister_stops();
		// must trigger refresh if old schedule was not empty
		if (schedule  &&  !schedule->empty()) {
			welt->set_schedule_counter();
		}
	}
	line_update_pending = org_line;
	check_pending_updates();
}


/**
* unset line
* removes convoy from route without destroying its schedule
* => no need to recalculate connections!
*/
void convoi_t::unset_line()
{
	if(  line.is_bound()  ) {
DBG_DEBUG("convoi_t::unset_line()", "removing old destinations from line=%d, schedule=%p",line.get_id(),schedule);
		line->remove_convoy(self);
		line = linehandle_t();
		line_update_pending = linehandle_t();
	}
}


// matches two halts; if the pos is not identical, maybe the halt still is the same
bool convoi_t::matches_halt( const koord3d pos1, const koord3d pos2 )
{
	halthandle_t halt1 = haltestelle_t::get_stoppable_halt(pos1, owner, front()->get_waytype() );
	return pos1==pos2  ||  (halt1.is_bound()  &&  halt1==haltestelle_t::get_stoppable_halt( pos2, owner, front()->get_waytype() ));
}


// updates a line schedule and tries to find the best next station to go
void convoi_t::check_pending_updates()
{
	if(  line_update_pending.is_bound()  ) {
		// create dummy schedule
		if(  schedule==NULL  ) {
			schedule = create_schedule();
		}
		schedule_t* new_schedule = line_update_pending->get_schedule();
		int current_stop = schedule->get_current_stop(); // save current position of schedule
		bool is_same = false;
		bool is_depot = false;
		koord3d current = koord3d::invalid, depot = koord3d::invalid;

		if (schedule->empty() || new_schedule->empty()) {
			// was no entry or is no entry => goto  1st stop
			current_stop = 0;
		}
		else {
			// something to check for ...
			current = schedule->get_current_entry().pos;

			if(  current_stop<new_schedule->get_count() &&  current==new_schedule->at(current_stop).pos  ) {
				// next pos is the same => keep the convoi state
				is_same = true;
			}
			else {
				// check depot first (must also keept this state)
				is_depot = (welt->lookup(current)  &&  welt->lookup(current)->get_depot() != NULL);

				if(is_depot) {
					// depot => current_stop+1 (depot will be restore later before this)
					depot = current;
					schedule->remove();
					current = schedule->get_current_entry().pos;
				}

				/* there could be only one entry that matches best:
				 * we try first same sequence as in old schedule;
				 * if not found, we try for same nextnext station
				 * (To detect also places, where only the platform
				 *  changed, we also compare the halthandle)
				 */
				const koord3d next = schedule->get_count()==0 ? koord3d::invalid : schedule->at((current_stop+1)%schedule->get_count()).pos;
				const koord3d nextnext = schedule->get_count()==0 ? koord3d::invalid : schedule->at((current_stop+2)%schedule->get_count()).pos;
				const koord3d nextnextnext = schedule->get_count()==0 ? koord3d::invalid : schedule->at((current_stop+3)%schedule->get_count()).pos;
				int how_good_matching = 0;
				const uint8 new_count = new_schedule->get_count();

				for(  uint8 i=0;  i<new_count;  i++  ) {
					int quality =
						matches_halt(current,new_schedule->at(i).pos)*3 +
						matches_halt(next,new_schedule->at((i+1)%new_count).pos)*4 +
						matches_halt(nextnext,new_schedule->at((i+2)%new_count).pos)*2 +
						matches_halt(nextnextnext,new_schedule->at((i+3)%new_count).pos);
					if(  quality>how_good_matching  ) {
						// better match than previous: but depending of distance, the next number will be different
						if(  matches_halt(current,new_schedule->at(i).pos)  ) {
							current_stop = i;
						}
						else if(  matches_halt(next,new_schedule->at((i+1)%new_count).pos)  ) {
							current_stop = i+1;
						}
						else if(  matches_halt(nextnext,new_schedule->at((i+2)%new_count).pos)  ) {
							current_stop = i+2;
						}
						else if(  matches_halt(nextnextnext,new_schedule->at((i+3)%new_count).pos)  ) {
							current_stop = i+3;
						}
						current_stop %= new_count;
						how_good_matching = quality;
					}
				}

				if(how_good_matching==0) {
					// nothing matches => take the one from the line
					current_stop = new_schedule->get_current_stop();
				}
				// if we go to same, then we do not need route recalculation ...
				is_same = matches_halt(current,new_schedule->at(current_stop).pos);
			}
		}

		// we may need to update the line and connection tables
		if(  !line.is_bound()  ) {
			line_update_pending->add_convoy(self);
		}
		line = line_update_pending;
		line_update_pending = linehandle_t();

		// destroy old schedule and all related windows
		if(!schedule->is_editing_finished()) {
			schedule->copy_from( new_schedule );
			schedule->set_current_stop(current_stop); // set new schedule current position to best match
			schedule->start_editing();
		}
		else {
			schedule->copy_from( new_schedule );
			schedule->set_current_stop(current_stop); // set new schedule current position to one before best match
		}

		if(is_depot) {
			// next was depot. restore it
			schedule->insert(welt->lookup(depot));
			schedule->set_current_stop( (schedule->get_current_stop()+schedule->get_count()-1)%schedule->get_count() );
		}

		if (state != INITIAL) {
			// remove wrong freight
			check_freight();

			if(is_same  ||  is_depot) {
				/* same destination
				 * We are already there => keep current state
				 */
			}
			else if(  !is_coupled()  &&  state!=SHIPPED  ) {
				// need re-routing
				// (a carried convoy stays SHIPPED; it re-routes once it is put ashore)
				state = EDIT_SCHEDULE;
			}
			// make this change immediately
			if(  !is_loading()  ) {
				wait_lock = 0;
			}
		}
	}
}


/**
 * Register the convoy with the stops in the schedule
 */
void convoi_t::register_stops()
{
	if(  schedule  ) {
		FOR(minivec_tpl<schedule_entry_t>, const& i, schedule->get_entries()) {
			halthandle_t const halt = haltestelle_t::get_stoppable_halt(i.pos, get_owner(), front()->get_waytype());
			if(  halt.is_bound()&&!i.is_pass_stop()  ) {
				halt->add_convoy(self);
			}
		}
	}
}


/**
 * Unregister the convoy from the stops in the schedule
 */
void convoi_t::unregister_stops()
{
	if(  schedule  ) {
		FOR(minivec_tpl<schedule_entry_t>, const& i, schedule->get_entries()) {
			halthandle_t const halt = haltestelle_t::get_stoppable_halt(i.pos, get_owner(), schedule->get_waytype());
			if(  halt.is_bound()  ) {
				halt->remove_convoy(self);
			}
		}
	}
}


// set next stop before breaking will occur (or route search etc.)
// currently only used for tracks
void convoi_t::set_next_stop_index(uint16 n)
{
	// stop at station or signals, not at waypoints
	if(  n==route_t::INVALID_INDEX  ) {
		// find out if stop or waypoint, waypoint: do not brake at waypoints
		grund_t const* const gr = welt->lookup(route.back());
		if(  gr  &&  gr->is_halt()  ) {
			n = route.get_count()-1-1; // extra -1 to brake 1 tile earlier when entering station
		}
	}
	next_stop_index = n+1;
}


/* including this route_index, the route was reserved the last time
 * currently only used for tracks
 */
void convoi_t::set_next_reservation_index(uint16 n)
{
	// stop at station or signals, not at waypoints
	if(  n==route_t::INVALID_INDEX  ) {
		n = route.get_count()-1;
	}
	next_reservation_index = n;
}


/*
 * the current state saved as color
 * Meanings are BLACK (ok), WHITE (no convois), YELLOW (no vehicle moved), RED (last month income minus), BLUE (at least one convoi vehicle is obsolete)
 */
PIXVAL convoi_t::get_status_color() const
{
	if(state==INITIAL) {
		// in depot/under assembly
		return SYSCOL_TEXT_HIGHLIGHT;
	}
	else if (state == WAITING_FOR_CLEARANCE_ONE_MONTH || state == CAN_START_ONE_MONTH || get_state() == NO_ROUTE) {
		// stuck or no route
		return color_idx_to_rgb(COL_ORANGE);
	}
	else if(financial_history[0][CONVOI_PROFIT]+financial_history[1][CONVOI_PROFIT]<0) {
		// ok, not performing best
		return MONEY_MINUS;
	}
	else if((financial_history[0][CONVOI_OPERATIONS]|financial_history[1][CONVOI_OPERATIONS])==0) {
		// nothing moved
		return SYSCOL_TEXT_UNUSED;
	}
	else if(has_obsolete) {
		return SYSCOL_OBSOLETE;
	}
	// normal state
	return SYSCOL_TEXT;
}


void convoi_t::broadcast_lane_to_coupling_convois()
{
	for(  convoihandle_t c = coupling_convoi;  c.is_bound();  c = c->get_coupling_convoi()  ) {
		if(  c->get_tiles_overtaking() != get_tiles_overtaking()  ) {
			c->set_tiles_overtaking( get_tiles_overtaking() );
		}
	}
}


// returns tiles needed for this convoi
sint8 convoi_t::calc_reversing_lane_tiles() const
{
	// +1 so that the counter reaches 1 - the value at which road_vehicle_t::enter_tile() tests
	// whether the traffic lane is free - only after the whole convoy has left the departure tile.
	return (sint8)min( (uint16)127, (uint16)(get_tile_length(true) + 1) );
}


uint16 convoi_t::get_tile_length(bool entire) const
{
	uint16 carunits=0;
	convoihandle_t c = self;
	while(  c.is_bound()  ) {
		for(uint8 i=0;  i<c->get_vehicle_count()-1;  i++) {
			carunits += c->get_vehikel(i)->get_desc()->get_length();
		}
		if(  !entire  ||  !c->get_coupling_convoi().is_bound()  ) {
			break;
		} else {
			carunits += c->back()->get_desc()->get_length();
			c = c->get_coupling_convoi();
		}
	}
	// the last vehicle counts differently in stations and for reserving track
	// (1) add 8 = 127/256 tile to account for the driving in stations in north/west direction
	//     see at the end of vehicle_t::hop()
//	carunits += max(CARUNITS_PER_TILE/2, fahr[anz_vehikel-1]->get_desc()->get_length());
	// (2) for length of convoi for loading in stations the length of the last vehicle matters
	//     see convoi_t::hat_gehalten
	carunits += fahr[anz_vehikel-1]->get_desc()->get_length();

	uint16 tiles = (carunits + CARUNITS_PER_TILE - 1) / CARUNITS_PER_TILE;
	return tiles;
}


// if withdraw and empty, then self destruct
void convoi_t::set_withdraw(bool new_withdraw)
{
	withdraw = new_withdraw;
	// coupling convoy must not be withdrawn.
	if(  withdraw  &&  !is_coupled()  &&  !coupling_convoi.is_bound()  ) {
		// test if convoi in depot and not driving
		grund_t *gr = welt->lookup( get_pos());
		if(  gr  &&  gr->get_depot()  &&  state == INITIAL  ) {
#if 1
			// do not touch line bound convois in depots
			withdraw = false;
			no_load = false;
			unload_all = false;
#else
			// disassemble also line bound convois in depots
			gr->get_depot()->disassemble_convoi(self, true);
#endif
		}
		else {
			if(  goods_catg_index.empty()  ) {
				self_destruct();
				return;
			}
			// because loading_level is int value, we must check empty
			for(  uint8 i=0; i<anz_vehikel; i++  ) {
				if(get_vehikel(i)->get_total_cargo()>0) {
					// not empty!
					return;
				}
			}
			self_destruct();
		}
	}
}


// passing_lane_stop_only_mode allows the passing lane to be used for one purpose only: coming to a
// stand beside a convoy that already occupies the traffic lane, so that two convoys fit into the
// same stop. So the manoeuvre is granted exactly when the convoy to be passed stands still, every
// tile needed for it carries that mode and has a free passing lane, and this convoy's route ends
// within those tiles - i.e. it really does stop there instead of driving on past on the wrong lane.
bool convoi_t::can_stop_on_passing_lane(sint32 other_speed, sint16 steps_other)
{
	if(  other_speed != 0  ) {
		// only a standing convoy may be passed here
		return false;
	}
	const uint32 idx = fahr[0]->get_route_index();
	const sint32 tiles = (steps_other-1)/(CARUNITS_PER_TILE*VEHICLE_STEPS_PER_CARUNIT) + get_tile_length() + 1;
	if(  idx + (uint32)tiles < route.get_count()  ) {
		// the route goes on beyond the manoeuvre: we would be driving on the passing lane, not stopping on it
		return false;
	}
	for(  sint32 i=0;  i<tiles  &&  idx+(uint32)i<route.get_count();  i++  ) {
		grund_t *gr = welt->lookup( route.at( idx+i ) );
		if(  gr==NULL  ||  gr->get_crossing()  ) {
			return false;
		}
		strasse_t *str = (strasse_t*)gr->get_weg(road_wt);
		if(  str==NULL  ||  str->get_overtaking_mode_raw()!=passing_lane_stop_only_mode  ) {
			return false;
		}
		// the passing lane itself has to be free: with somebody already standing on it this convoy
		// stays in the traffic lane, and waits behind if that one is taken as well.
		const uint8 top = gr->get_top();
		for(  uint8 j=1;  j<top;  j++  ) {
			if(  vehicle_base_t* const v = obj_cast<vehicle_base_t>(gr->obj_bei(j))  ) {
				if(  v->get_typ()==obj_t::pedestrian  ||  v->get_waytype()!=road_wt  ) {
					continue;
				}
				const overtaker_t *ov = v->get_overtaker();
				if(  ov  &&  ov!=this  &&  ov->is_overtaking()  ) {
					return false;
				}
			}
		}
	}
	set_tiles_overtaking( tiles );
	return true;
}


/**
 * conditions for a city car to overtake another overtaker.
 * The city car is not overtaking/being overtaken.
 */
bool convoi_t::can_overtake(overtaker_t *other_overtaker, sint32 other_speed, sint16 steps_other)
{
	if(  fahr[0]->get_waytype()!=road_wt  ) {
		return false;
	}
	grund_t *gr = welt->lookup(get_pos());
	if(  gr==NULL  ) {
		// should never happen, since there is a vehicle in front of us ...
		return false;
	}
	strasse_t *str = (strasse_t*)gr->get_weg(road_wt);
	if(  str==0  ) {
		// also this is not possible, since a car loads in front of is!?!
		return false;
	}
	overtaking_mode_t overtaking_mode = str->get_overtaking_mode();
	if (  !other_overtaker->can_be_overtaken()  &&  overtaking_mode > oneway_mode  ) {
		return false;
	}
	// This road drives like a prohibited one, with a single exception: pulling onto the passing lane
	// to stop beside a convoy that already occupies the traffic lane at the stop. The manoeuvre
	// starts on the tile before the first one carrying the mode, so the tile we are about to enter
	// decides as well as the one we are standing on.
	{
		const grund_t *gr_next = fahr[0]->get_route_index() < route.get_count() ? welt->lookup( route.at( fahr[0]->get_route_index() ) ) : NULL;
		const strasse_t *str_next = gr_next ? (const strasse_t*)gr_next->get_weg(road_wt) : NULL;
		if(  str->get_overtaking_mode_raw()==passing_lane_stop_only_mode
		  ||  (str_next  &&  str_next->get_overtaking_mode_raw()==passing_lane_stop_only_mode)  ) {
			return can_stop_on_passing_lane( other_speed, steps_other );
		}
	}
	if(  overtaking_mode == prohibited_mode  ){
		// This road prohibits overtaking.
		return false;
	}

	if(  str->is_reserved_by_others((road_vehicle_t*)fahr[0], true, ((road_vehicle_t*)fahr[0])->get_pos_prev(), fahr[0]->get_pos_next())  ) {
		// Passing lane of the next tile is reserved by other vehicle.
		return false;
	}


	if(  other_speed == 0  ) {
		/* overtaking a loading convoi
		 * => we can do a lazy check, since halts are always straight
		 */

		// In this scope, variable "overtaking_mode" represents the strictest mode of tiles needed for overtaking.

		uint16 idx = fahr[0]->get_route_index();
		const sint32 tiles = (steps_other-1)/(CARUNITS_PER_TILE*VEHICLE_STEPS_PER_CARUNIT) + get_tile_length() + 1;

		for(  sint32 i=0;  i<tiles;  i++  ) {
			grund_t *gr = welt->lookup( route.at( idx+i ) );
			if(  gr==NULL  ) {
				return false;
			}
			strasse_t *str = (strasse_t*)gr->get_weg(road_wt);
			if(  str==0  ) {
				return false;
			}
			// not overtaking on railroad crossings or normal crossings ...
			if(  gr->get_crossing() ) {
				return false;
			}
			if(  ribi_t::is_threeway(str->get_ribi())  &&  overtaking_mode > oneway_mode  ) {
				// On one-way road, overtaking on threeway is allowed.
				return false;
			}
			const overtaking_mode_t mode_of_the_tile = str->get_overtaking_mode();
			if(  mode_of_the_tile>overtaking_mode  ) {
				// update overtaking_mode to a stricter condition.
				overtaking_mode = mode_of_the_tile;
			}
			if(  overtaking_mode==prohibited_mode  ) {
				return false;
			}
			if(  idx+(uint32)i==route.get_count()-1  &&  i<tiles-1  ) {
				// reach the end of route before examination of all tiles needed for overtaking.
				// convoy can stop on the passing lane only in halt_mode.
				if(  overtaking_mode==halt_mode  ) {
					set_tiles_overtaking(tiles);
					return true;
				} else {
					return false;
				}
			}
			if(  overtaking_mode>oneway_mode  ) {
				// Check for other vehicles on the next tile
				const uint8 top = gr->get_top();
				//These conditions is abandoned on one-way road to overtake in traffic jam.
				for(  uint8 j=1;  j<top;  j++  ) {
					if(  vehicle_base_t* const v = obj_cast<vehicle_base_t>(gr->obj_bei(j))  ) {
						// check for other traffic on the road
						const overtaker_t *ov = v->get_overtaker();
						if(ov) {
							if(this!=ov  &&  other_overtaker!=ov) {
								return false;
							}
						}
						else if(  v->get_waytype()==road_wt  &&  v->get_typ()!=obj_t::pedestrian  ) {
							return false;
						}
					}
				}
			}
		}
		set_tiles_overtaking( tiles );
		return true;
	}

	// Around the end of route, overtaking moving convoi should not be allowed.
	if(  get_route()->get_count() - fahr[0]->get_route_index() < 5  ) {
		return false;
	}
	// Do not overtake a vehicle which has higher max_power_speed than this.
	if(  other_overtaker->get_max_power_speed() - this->get_max_power_speed() > kmh_to_speed(5)  ) {
		return false;
	}

	// The flag whether the convoi is in traffic jam. When this is true, we must calculate overtaking in a different way.
	// On one-way road, other_speed is current speed. Otherwise, other_speed is the theoretical max power speed.
	bool in_congestion = false;
	int diff_speed = akt_speed - other_speed;
	if(  diff_speed < kmh_to_speed(5)  ) {
		// Overtaking in traffic jam is only accepted on one-way road.
		if(  overtaking_mode <= oneway_mode  ) {
			strasse_t *str = strasse_at( get_pos() );
			if(  str==NULL  ) {
				return false;
			}else if(  akt_speed < fmin(max_power_speed, str->get_max_speed())/2  &&  diff_speed >= kmh_to_speed(0)  ){
				//Warning: diff_speed == 0 is acceptable. We must consider the case diff_speed == 0.
				in_congestion = true;
			}else{
				return false;
			}
		}
		else {
			return false;
		}
	}

	// Number of tiles overtaking will take
	int n_tiles = 0;

	// Distance it takes overtaking (unit: vehicle_steps) = my_speed * time_overtaking
	// time_overtaking = tiles_to_overtake/diff_speed
	// tiles_to_overtake = convoi_length + current pos within tile + (pos_other_convoi within tile + length of other convoi) - one tile
	int distance = 1;
	if(  !in_congestion  ) {
		distance = akt_speed*(fahr[0]->get_steps()+get_length_in_steps()+steps_other-VEHICLE_STEPS_PER_TILE)/diff_speed;
	}
	else {
		distance = max_power_speed*(fahr[0]->get_steps()+get_length_in_steps()+steps_other-VEHICLE_STEPS_PER_TILE)/(max_power_speed-other_speed);
	}

	int time_overtaking = 0;

	// Conditions for overtaking (originally):
	// Flat tiles, with no stops, no crossings, no signs, no change of road speed limit
	// First phase: no traffic except me and my overtaken car in the dangerous zone
	unsigned int route_index = fahr[0]->get_route_index()+1;
	koord3d pos = fahr[0]->get_pos();
	koord3d pos_prev = route_index > 2 ? route.at(route_index-2) : pos;
	koord3d pos_next;

	while( distance > 0 ) {

		if(  route_index >= route.get_count()  ) {
			return false;
		}

		pos_next = route.at(route_index++);
		grund_t *gr = welt->lookup(pos);
		// no ground, or slope => about
		if(  gr==NULL  ) {
			return false;
		}
		strasse_t *str = (strasse_t*)gr->get_weg(road_wt);
		if(  str==NULL  ) {
			return false;
		}
		overtaking_mode_t overtaking_mode_loop = str->get_overtaking_mode();
		if(  overtaking_mode_loop > oneway_mode  &&  gr->get_weg_hang() != slope_t::flat  ) {
			return false;
		}

		if(  overtaking_mode_loop > twoway_mode  ){
			// Since the other vehicle is moving...
			return false;
		}
		// the only roadsign we must account for are choose points and traffic lights
		if(  str->has_sign()  ) {
			const roadsign_t *rs = gr->find<roadsign_t>(1);
			if(rs) {
				const roadsign_desc_t *rb = rs->get_desc();
				if(  rb->is_choose_sign()  ) {
					// because we need to stop here ...
					return false;
				}
				//We consider traffic-lights on two-way road.
				if(  rb->is_traffic_light()  &&  overtaking_mode_loop >= twoway_mode  ) {
					return false;
				}
			}
		}
		// not overtaking on railroad crossings or on normal crossings ...
		if(  overtaking_mode_loop >= twoway_mode  &&  (gr->get_crossing()  ||  ribi_t::is_threeway(str->get_ribi()))  ) {
			return false;
		}
		// street gets too slow (TODO: should be able to be correctly accounted for)
		if(  overtaking_mode_loop >= twoway_mode  &&  akt_speed > kmh_to_speed(str->get_max_speed())  ) {
			return false;
		}

		int d = ribi_t::is_straight(str->get_ribi()) ? VEHICLE_STEPS_PER_TILE : vehicle_base_t::get_diagonal_vehicle_steps_per_tile();
		distance -= d;
		time_overtaking += d;

		// Check for other vehicles
		const uint8 top = gr->get_top();
		for(  uint8 j=1;  j<top;  j++ ) {
			if (vehicle_base_t* const v = obj_cast<vehicle_base_t>(gr->obj_bei(j))) {
				// check for other traffic on the road
				const overtaker_t *ov = v->get_overtaker();
				if(ov) {
					if(this!=ov  &&  other_overtaker!=ov) {
						if(  overtaking_mode_loop <= oneway_mode  ) {
							//If ov goes same directory, should not return false
							ribi_t::ribi their_direction = ribi_t::backward( fahr[0]->calc_direction(pos_prev, pos_next) );
							vehicle_base_t* const v = obj_cast<vehicle_base_t>(gr->obj_bei(j));
							if (v && v->get_direction() == their_direction && v->get_overtaker()) {
								return false;
							}
						}
						else {
							return false;
						}
					}
				}
				else if(  v->get_waytype()==road_wt  &&  v->get_typ()!=obj_t::pedestrian  ) {
					// sheeps etc.
					return false;
				}
			}
		}
		n_tiles++;
		pos_prev = pos;
		pos = pos_next;
	}

	// Second phase: only facing traffic is forbidden

	// the original routine was checking using the maximum road speed.
	// However, we can tolerate slower vehicles if they are closer

	// Furthermore, if we reach the end of the route for a vehcile as fast as us,
	// we simply assume it to be ok too
	sint32 overtaking_distance = time_overtaking;
	distance = 0; // distance to needed traveled to crash int us from this point
	time_overtaking = (time_overtaking << 16)/akt_speed;
	while(  time_overtaking > 0  ) {

		if(  route_index >= route.get_count()  ) {
			return distance>=time_overtaking; // we assume ok, if there is enough distance when we would face ourselves
		}

		pos_next = route.at(route_index++);
		grund_t *gr= welt->lookup(pos);
		if(  gr==NULL  ) {
			// will cause a route search, but is ok
			break;
		}

		weg_t *str = gr->get_weg(road_wt);
		if(  str==NULL  ) {
			break;
		}
		// cannot check for oncoming traffic over crossings

		if(  ribi_t::is_straight(str->get_ribi())  ) {
			time_overtaking -= (VEHICLE_STEPS_PER_TILE<<16) / kmh_to_speed(str->get_max_speed());
			distance -= VEHICLE_STEPS_PER_TILE;
		}
		else {
			time_overtaking -= (vehicle_base_t::get_diagonal_vehicle_steps_per_tile()<<16) / kmh_to_speed(str->get_max_speed());
			distance -= vehicle_base_t::get_diagonal_vehicle_steps_per_tile();
		}

		// Check for other vehicles in facing direction
		ribi_t::ribi their_direction = ribi_t::backward( fahr[0]->calc_direction(pos_prev, pos_next) );
		const uint8 top = gr->get_top();
		for(  uint8 j=1;  j<top;  j++ ) {
			vehicle_base_t* const v = obj_cast<vehicle_base_t>(gr->obj_bei(j));
			if(  v  &&  v->get_direction() == their_direction  &&  v->get_overtaker()  ) {
				// tolerated distance us>them: total_distance*akt_speed > current_distance*other_speed
				if(  road_vehicle_t const* const car = obj_cast<road_vehicle_t>(v)  ) {
					convoi_t* const ocnv = car->get_convoi();
					if(  ocnv  &&  ocnv->get_max_power_speed()*distance > akt_speed*overtaking_distance  ) {
						return false;
					}
				}
				else if(  private_car_t* const caut = obj_cast<private_car_t>(v)  ) {
					if(  caut->get_desc()->get_topspeed()*distance > akt_speed*overtaking_distance  ) {
						return false;
					}
				}
			}
		}
		pos_prev = pos;
		pos = pos_next;
	}

	set_tiles_overtaking( 1+n_tiles );
	//The parameter about being overtaken is no longer meaningful on one-way road.
	if(  overtaking_mode > oneway_mode  ) {
		other_overtaker->set_tiles_overtaking( -1-(n_tiles*(akt_speed-diff_speed))/akt_speed );
	}
	return true;
}


sint64 convoi_t::get_stat_converted(int month, int cost_type) const
{
	sint64 value = financial_history[month][cost_type];
	switch(cost_type) {
		case CONVOI_REVENUE:
		case CONVOI_OPERATIONS:
		case CONVOI_PROFIT:
		case CONVOI_WAYTOLL:
			value = convert_money(value);
			break;
		default: ;
	}
	return value;
}


const char* convoi_t::send_to_depot(bool local)
{
	const char *txt;
	if(  is_shipped()  ) {
		return "Not allowed while the convoy is aboard another convoy.";
	}
	// a coupled child cannot go to a depot alone (its parent pulls it)
	if(  is_coupled()  ||  parent_convoi.is_bound()  ) {
		return "Convoi is not front convoy.\n";
	}
	vehicle_t *v = front();
	// if we are already at depot (e.g. start but wait for clearance), we go back there.
	if(  grund_t *gr=welt->lookup(front()->get_pos())  ) {
		depot_t *dep=gr->get_depot();
		// check the owner
		if(  dep  ) {
			// check waytype and owner
			convoihandle_t c=get_coupling_convoi();
			bool valid_waytype = dep->can_accept_waytype(front()->get_desc()->get_waytype());
			bool valid_owner = dep->get_owner()==get_owner();
			while(  valid_waytype && c.is_bound() && valid_owner  ) {
				valid_waytype &= dep->can_accept_waytype(c->front()->get_desc()->get_waytype());
				valid_owner &= dep->get_owner()==c->get_owner();
				c = c->get_coupling_convoi();
			}
			if(  !valid_owner  ) {
				txt = "%s leads\ndifferent owner's or\ndifferent waytype convoy.\n",get_name();
				return txt;
			}
			if(  valid_waytype  ) {
				txt = "Convoi has been sent\nto the nearest depot\nof appropriate type.\n";
				cbuffer_t buf;
				buf.printf( translator::translate("%s has entered a depot."), get_name() );
				welt->get_message()->add_message(buf, front()->get_pos().get_2d(),message_t::warnings, PLAYER_FLAG|get_owner()->get_player_nr(), IMG_EMPTY);
				betrete_depot(dep,false);
				return txt;
			}
		}
	}
	// iterate over all depots and try to find shortest route
	route_t *shortest_route = new route_t();
	route_t *route = new route_t();
	koord3d home = koord3d::invalid;
	FOR(slist_tpl<depot_t*>, const depot, depot_t::get_depot_list()) {
		if (!depot->can_accept_waytype(v->get_desc()->get_waytype())  ||  depot->get_owner() != get_owner()) {
			continue;
		}
		koord3d pos = depot->get_pos();

		if(!shortest_route->empty()  &&  koord_distance(pos, get_pos()) >= shortest_route->get_count()-1) {
			// the current route is already shorter, no need to search further
			continue;
		}
		if (v->calc_route(get_pos(), pos, 50, route)) { // do not care about speed
			if(  route->get_count() < shortest_route->get_count()  ||  shortest_route->empty()  ) {
				// just swap the pointers
				sim::swap(shortest_route, route);
				home = pos;
			}
		}
	}
	delete route;
	DBG_MESSAGE("shortest route has ", "%i hops", shortest_route->get_count()-1);

	if (local) {
		if (convoi_info_t *info = dynamic_cast<convoi_info_t*>(win_get_magic( magic_convoi_info+self.get_id()))) {
			info->route_search_finished();
		}
	}
	// if route to a depot has been found, update the convoi's schedule
	if(  !shortest_route->empty()  ) {
		convoihandle_t c = self;
		while( c.is_bound() ) {
			schedule_t *schedule = c->get_schedule();
			schedule->insert(welt->lookup(home));
			schedule->set_current_stop( (schedule->get_current_stop()+schedule->get_count()-1)%schedule->get_count() );
			c = c->get_coupling_convoi();
		}
		txt = "Convoi has been sent\nto the nearest depot\nof appropriate type.\n";
		set_schedule(get_schedule());
	}
	else {
		txt = "Home depot not found!\nYou need to send the\nconvoi to the depot\nmanually.";
	}
	delete shortest_route;

	return txt;
}

const char* convoi_t::send_to_depot_immediately(bool local)
{
	const char *txt;
	if(  is_shipped()  ) {
		return "Not allowed while the convoy is aboard another convoy.";
	}
	// First check : already in depot, do not send any more
	if(  state==INITIAL  ) {
		dbg->message("convoi_t::send_to_depot_immediately()","%s is already in depot.", get_name());
		txt = "%s is already in depot.\n", get_name();
		return txt;
	}
	// If this convoy is not leading, false.
	// (parent_convoi too: a child in EDIT_SCHEDULE etc. is not is_coupled(), but still pulled)
	if(  is_coupled()  ||  parent_convoi.is_bound()  ) {
		dbg->message("convoi_t::send_to_depot_immediately()","%s is not front convoy.", get_name());
		txt = "%s is not front convoy.\n", get_name();
		return txt;
	}
	// Second check : the all convoys are same waytype, same owner, etc...
	convoihandle_t c = get_coupling_convoi();
	player_t* const owner = get_owner();
	waytype_t const waytype = front()->get_waytype();
	while(  c.is_bound()  ) {
		if(  c->get_owner() != owner || c->front()->get_waytype() != waytype   ) {
			dbg->warning("convoi_t::send_to_depot_immediately()","%s leads different owner's or different waytype convoy",get_name());
			txt = "%s leads\ndifferent owner's or\ndifferent waytype convoy.\n",get_name();
			return txt;
		}
		c = c->get_coupling_convoi();
	}
	vehicle_t *v = front();
	koord3d home = koord3d::invalid;
	bool find_depot_route = false;
	bool depot_already_know = false;
	// if we are already at depot (e.g. start but wait for clearance), we go back there. 
	if(  grund_t *gr=welt->lookup(front()->get_pos())  ) {
		depot_t *dep=gr->get_depot();
		// check the owner
		if(  dep  &&  (dep->get_owner()==get_owner())  ) {
			// here, we only store the position of the front vehicle. if we already set depot position in schedule, we go there.
			find_depot_route = true;
			depot_already_know = true;
			home = front()->get_pos();
		}
	} 
	// iterate over all depots and try to find shortest route
	route_t *shortest_route = new route_t();
	route_t *route = new route_t();
	uint8 current_stop = schedule->get_current_stop();
	// find the depot in the schedule. It doesn't have to be next.
	for ( uint8 i = 0 ; i<schedule->get_count() ; i++  ) {
		koord3d next_pos = schedule->at((current_stop+i)%schedule->get_count()).pos;
		if(world()->lookup(next_pos)->get_depot() && world()->lookup(next_pos)->get_depot()->can_accept_waytype(v->get_desc()->get_waytype()) && world()->lookup(next_pos)->get_depot()->get_owner()  == get_owner()){
			// if this convoy is already know the depot position, it will be teleported to that depot.
			// but if the depot is changed or wrong, we search nearest depot.
			find_depot_route = true;
			depot_already_know = true;
			home = next_pos;
		}
	}
	if (!find_depot_route) {
		// Find the nearest depot
		FOR(slist_tpl<depot_t*>, const depot, depot_t::get_depot_list()) {
			if (!depot->can_accept_waytype(v->get_desc()->get_waytype())  ||  depot->get_owner() != get_owner()) {
				continue;
			}
			koord3d pos = depot->get_pos();

			if(!shortest_route->empty()  &&  koord_distance(pos, get_pos()) >= shortest_route->get_count()-1) {
				// the current route is already shorter, no need to search further
				continue;
			}
			if (v->calc_route(get_pos(), pos, 50, route)) { // do not care about speed
				if(  route->get_count() < shortest_route->get_count()  ||  shortest_route->empty()  ) {
					// just swap the pointers
					sim::swap(shortest_route, route);
					home = pos;
				}
			}
		}
		DBG_MESSAGE("shortest route has ", "%i hops", shortest_route->get_count()-1);
		find_depot_route = !shortest_route->empty();
	}

	if (local) {
		if (convoi_info_t *info = dynamic_cast<convoi_info_t*>(win_get_magic( magic_convoi_info+self.get_id()))) {
			info->route_search_finished();
		}
	}
	// we teleport convoys, so we do not use route.
	delete route;
	delete shortest_route;
	// if route to a depot has been found, update the convoi's schedule
	if(  find_depot_route  ) {
		if( !depot_already_know ) {
			// to discard cargo, we put depot's position into schedule.
			c = self;
			while( c.is_bound() ) {
				schedule_t *schedule = c->get_schedule();
				schedule->insert(welt->lookup(home));
				schedule->set_current_stop( (schedule->get_current_stop()+schedule->get_count()-1)%schedule->get_count() );
				c = c->get_coupling_convoi();
			}
		}
		cbuffer_t buf;
		buf.printf( translator::translate("%s has entered a depot."), get_name() );
		welt->get_message()->add_message(buf, home.get_2d(),message_t::warnings, PLAYER_FLAG|get_owner()->get_player_nr(), IMG_EMPTY);
		betrete_depot(world()->lookup(home)->get_depot(), false);
		txt = "Convoi has been sent\nto the nearest depot\nof appropriate type.\n";
		set_schedule(get_schedule());
	}
	else {
		txt = "Home depot not found!\nYou need to send the\nconvoi to the depot\nmanually.";
	}

	return txt;
}

const char* convoi_t::send_to_specific_depot(koord3d depot_pos, bool immediate, bool local)
{
	if(  is_shipped()  ) {
		return "Not allowed while the convoy is aboard another convoy.";
	}
	// A coupled child cannot go to a depot alone. Checking is_coupled() alone is not enough:
	// a child that was put into EDIT_SCHEDULE while coupled was teleported into the depot by
	// itself, while its parent kept pulling its cars on the map.
	// (depot_picker sends 'Y' to every convoy of a line, children included.)
	if(  state != INITIAL  &&  (is_coupled()  ||  parent_convoi.is_bound())  ) {
		return "Convoi is not front convoy.\n";
	}
	// Validate the target depot
	grund_t *gr = welt->lookup(depot_pos);
	if (!gr) {
		return "Home depot not found!\nYou need to send the\nconvoi to the depot\nmanually.";
	}
	depot_t *dep = gr->get_depot();
	if (!dep) {
		return "Home depot not found!\nYou need to send the\nconvoi to the depot\nmanually.";
	}
	vehicle_t *v = front();

	if (!dep->can_accept_waytype(v->get_desc()->get_waytype()) || dep->get_owner() != get_owner()) {
		return "Home depot not found!\nYou need to send the\nconvoi to the depot\nmanually.";
	}

	if (immediate) {
		// Teleport: same pre-conditions as send_to_depot_immediately
		if (state == INITIAL) {
			return "Convoi has been sent\nto the nearest depot\nof appropriate type.\n";
		}
		if (is_coupled()) {
			return "Convoi is not front convoy.\n";
		}
		// Insert depot into schedule of all coupled convoys (to discard cargo)
		bool already_in_schedule = false;
		uint8 current_stop = schedule->get_current_stop();
		for (uint8 i = 0; i < schedule->get_count(); i++) {
			if (schedule->at((current_stop + i) % schedule->get_count()).pos == depot_pos) {
				already_in_schedule = true;
				break;
			}
		}
		if (!already_in_schedule) {
			convoihandle_t c = self;
			while (c.is_bound()) {
				schedule_t *sched = c->get_schedule();
				sched->insert(gr);
				sched->set_current_stop((sched->get_current_stop() + sched->get_count() - 1) % sched->get_count());
				c = c->get_coupling_convoi();
			}
		}
		cbuffer_t buf;
		buf.printf( translator::translate("%s has entered a depot."), get_name() );
		welt->get_message()->add_message(buf, depot_pos.get_2d(),message_t::warnings, PLAYER_FLAG|get_owner()->get_player_nr(), IMG_EMPTY);
		betrete_depot(dep, false);
	}
	else {
		// Route-based: insert the depot as the next schedule stop
		route_t *route = new route_t();
		if(  !v->calc_route(get_pos(), depot_pos, 50, route)  ) {
			delete route;
			return "Home depot not found!\nYou need to send the\nconvoi to the depot\nmanually.";
		}
		delete route;
		convoihandle_t c = self;
		while (c.is_bound()) {
			schedule_t *sched = c->get_schedule();
			sched->insert(gr);
			sched->set_current_stop((sched->get_current_stop() + sched->get_count() - 1) % sched->get_count());
			c = c->get_coupling_convoi();
		}
		set_schedule(get_schedule());
		if (local) {
			if (convoi_info_t *info = dynamic_cast<convoi_info_t*>(win_get_magic(magic_convoi_info + self.get_id()))) {
				info->route_search_finished();
			}
		}
	}
	return "Convoi has been sent\nto the selected depot\nof appropriate type.\n";
}


/*
 * Functions to yield lane space to vehicles on passing lane.
 * More natural movement controll is desired!
 * @author teamhimeH
 */
void convoi_t::yield_lane_space()
{
	// we do not allow lane yielding when the end of route is close.
	if(  speed_limit > kmh_to_speed(20)  &&  fahr[0]->get_route_index() < get_route()->get_count() - 4u  ) {
		yielding_quit_index = fahr[0]->get_route_index() + 3u;
		must_recalc_speed_limit();
	}
}

bool convoi_t::calc_lane_affinity(uint8 lane_affinity_sign)
{
	if(  lane_affinity_sign!=0  &&  lane_affinity_sign<4  ) {
		uint16 test_index = fahr[0]->get_route_index();
		while(  test_index < route.get_count()  ) {
			grund_t *gr = welt->lookup(route.at(test_index));
			if(  !gr  ) {
				// way (weg) not existent (likely destroyed)
				return false;
			}
			strasse_t *str = (strasse_t *)gr->get_weg(road_wt);
			if(  !str  ||  gr->get_top() > 250  ||  str->get_overtaking_mode() > oneway_mode  ) {
				// too many cars here or no street or not one-way road
				return false;
			}
			ribi_t::ribi str_ribi = str->get_ribi_unmasked();
			if(  str_ribi == ribi_t::all  ||  ribi_t::is_threeway(str_ribi)  ) {
				// It's a intersection.
				if(  test_index == 0  ||  test_index == route.get_count() - 1  ) {
					// cannot calculate prev_dir or next_dir
					return false;
				}
				ribi_t::ribi prev_dir = vehicle_base_t::calc_direction(welt->lookup(route.at(test_index-1))->get_pos(),welt->lookup(route.at(test_index))->get_pos());
				ribi_t::ribi next_dir = vehicle_base_t::calc_direction(welt->lookup(route.at(test_index))->get_pos(),welt->lookup(route.at(test_index+1))->get_pos());
				ribi_t::ribi str_left = (ribi_t::rotate90l(prev_dir) & str_ribi) == 0 ? prev_dir : ribi_t::rotate90l(prev_dir);
				ribi_t::ribi str_right = (ribi_t::rotate90(prev_dir) & str_ribi) == 0 ? prev_dir : ribi_t::rotate90(prev_dir);
				if(  next_dir == str_left  &&  (lane_affinity_sign & 1) != 0  ) {
					// fix to left lane
					if(  welt->get_settings().is_drive_left()  ) {
						lane_affinity = -1;
					}
					else {
						lane_affinity = 1;
					}
					lane_affinity_end_index = test_index;
					return true;
				}
				else if(  next_dir == str_right  &&  (lane_affinity_sign & 2) != 0  ) {
					// fix to right lane
					if(  welt->get_settings().is_drive_left()  ) {
						lane_affinity = 1;
					}
					else {
						lane_affinity = -1;
					}
					lane_affinity_end_index = test_index;
					return true;
				}
				else {
					return false;
				}
			}
			test_index++;
		}
	}
	return false;
}

// See simconvoi.h for the rationale: the destination this convoy is committed to is
// always derived from the cargo it already carries, never stored separately. Only
// freight commits a convoy this way; passengers and mail are deliberately ignored, so a
// bus or train stays free to carry riders bound for many different stops at once.
halthandle_t convoi_t::get_committed_destination() const {
	for(  uint32 i = 0;  i != anz_vehikel;  ++i  ) {
		FOR(slist_tpl<ware_t>, const& ware, fahr[i]->get_cargo()) {
			if(  ware.is_passenger()  ||  ware.is_mail()  ) {
				continue;
			}
			if(  ware.get_zwischenziel().is_bound()  ) {
				return ware.get_zwischenziel();
			}
		}
	}
	return halthandle_t();
}

// Returns true if this convoy has its own reason to stop at the given schedule entry:
// cargo already aboard bound for its halt, loadable fresh cargo waiting there that this
// convoy could pick up, or a convoy-shipping reason (see below). Does not consider
// whether the entry belongs to a demand-based skip section; see section_has_demand()
// and would_stop_at_entry() for that.
bool convoi_t::has_own_demand_at_entry(uint8 index) const {
	const schedule_entry_t& entry = schedule->at(index);
	// Convoy shipping needs a physical stop here regardless of ware-based demand: this
	// convoy may itself be waiting to be shipped from here (is_start_shipped), or it may
	// be a potential carrier that must check every stop for a waiting convoy to take
	// aboard, or put ashore one it is already carrying (is_carrying_convoys() /
	// has_shipping_capacity()). Predicting whether a matching convoy is actually there
	// right now would duplicate handle_shipping_at_halt()'s own eligibility checks, so
	// this simply always counts as demand instead, exempting such stops (and any
	// section they belong to) from being skipped.
	if(  entry.is_start_shipped()  ||  is_carrying_convoys()  ||  has_shipping_capacity()  ) {
		return true;
	}
	halthandle_t halt = haltestelle_t::get_stoppable_halt(entry.pos, owner, front()->get_waytype());
	if(  !halt.is_bound()  ) {
		// not a halt at all (e.g. a waypoint inside a section): no demand of its own.
		return false;
	}
	int fracht_menge = 0;
	if(  !entry.is_no_unload()  ) {
		for(  uint32 i = 0;  i != anz_vehikel;  ++i  ) {
			const vehicle_t* v = fahr[i];
			// then add the actual load
			FOR(slist_tpl<ware_t>, ware, v->get_cargo()) {
				if(  ware.get_ziel()==halt || ware.get_zwischenziel()==halt  ) {
					// find goods to this stop!
					return true;
				}
			}
			fracht_menge += v->get_total_cargo();
		}
	}
	if(  (entry.is_unload_all() || get_unload_all()) && (fracht_menge>0)  ) {
		// we need to unload all goods at the next stop!
		return true;
	}
	if(  !entry.is_no_load()  ) {
		// Any cargo waiting there that this convoy would load. Do not use
		// fetch_loadable_fresh_goods() here: it only sees fresh cargo and clears the
		// fresh flag, which would hide the cargo from later checks and from the
		// waiting time statistics taken when a convoy actually loads it.
		// Calculated from this entry, as the convoy would when loading there.
		inthashtable_tpl<uint16, vector_tpl<halthandle_t>> destination_halts;
		calc_loading_destination_halts(halt, destination_halts, index);
		FOR(vector_tpl<uint16>, category_idx, goods_catg_index) {
			if(  halt->has_goods_for_zwischenziel(category_idx, destination_halts.get(category_idx))  ) {
				// this goods will use this convoy!
				return true;
			}
		}
	}
	return false;
}

// Returns true if this convoy is loading at the last real stop before the section
// [start, end] and would load cargo there whose next hop is a halt inside the section.
// That cargo can only be loaded if the convoy stops in the section, so it counts as
// demand for the section; otherwise calc_reachable_halts() would leave the section's
// halts out at that stop and the cargo would never be loaded.
// Only checked while the convoy is loading there: once it has left, cargo it did not
// load cannot be loaded any more, so it must not keep the section alive.
bool convoi_t::has_demand_at_halt_before_section(uint8 start, uint8 end) const {
	if(  get_no_load()  ||  !is_loading()  ) {
		return false;
	}
	const uint8 count = schedule->get_count();
	const waytype_t wt = front()->get_waytype();
	sint16 prev_idx = -1;
	for(  uint8 steps=1;  steps<count;  steps++  ) {
		const uint8 idx = (start+count-steps)%count;
		if(  idx==end  ) {
			// wrapped around into the section itself: no stop outside it.
			return false;
		}
		if(  !is_waypoint(schedule->at(idx))  ) {
			prev_idx = idx;
			break;
		}
	}
	if(  prev_idx<0  ||  prev_idx!=schedule->get_current_stop()  ||  schedule->at(prev_idx).is_no_load()  ) {
		return false;
	}
	const halthandle_t prev_halt = haltestelle_t::get_stoppable_halt(schedule->at(prev_idx).pos, owner, wt);
	if(  !prev_halt.is_bound()  ) {
		return false;
	}

	vector_tpl<halthandle_t> section_halts;
	uint8 idx = start;
	for(  uint8 steps=0;  steps<count;  steps++  ) {
		const schedule_entry_t& e = schedule->at(idx);
		if(  !is_waypoint(e)  &&  !e.is_no_unload()  ) {
			const halthandle_t h = haltestelle_t::get_stoppable_halt(e.pos, owner, wt);
			if(  h.is_bound()  &&  h!=prev_halt  ) {
				section_halts.append_unique(h);
			}
		}
		if(  idx==end  ) {
			break;
		}
		idx = (idx+1)%count;
	}
	if(  section_halts.empty()  ) {
		return false;
	}

	// Called while this section is being evaluated, so calc_reachable_halts() treats
	// the section's entries as stops (see would_stop_at_entry()): the result is what
	// the convoy would load here if it stops in the section.
	inthashtable_tpl<uint16, vector_tpl<halthandle_t>> destination_halts;
	calc_loading_destination_halts(prev_halt, destination_halts);
	FOR(vector_tpl<uint16>, category_idx, goods_catg_index) {
		vector_tpl<halthandle_t> loadable_section_halts;
		FOR(vector_tpl<halthandle_t>, const& h, destination_halts.get(category_idx)) {
			if(  section_halts.is_contained(h)  ) {
				loadable_section_halts.append(h);
			}
		}
		if(  prev_halt->has_goods_for_zwischenziel(category_idx, loadable_section_halts)  ) {
			return true;
		}
	}
	return false;
}

// Returns true if any entry in [start, end] (inclusive, may wrap around the end of the
// schedule) has demand for this convoy. Bounded to at most get_count() checks, so a
// misconfigured section (e.g. start==end without ever meeting again) cannot loop forever.
bool convoi_t::section_has_demand(uint8 start, uint8 end) const {
	const uint8 count = schedule->get_count();
	if(  count==0  ) {
		return false;
	}
	uint8 idx = start;
	for(  uint8 steps=0;  steps<count;  steps++  ) {
		if(  has_own_demand_at_entry(idx)  ) {
			return true;
		}
		if(  idx==end  ) {
			break;
		}
		idx = (idx+1)%count;
	}
	return has_demand_at_halt_before_section(start, end);
}

// Returns true if this convoy itself wants to stop at the given entry of its own
// schedule. Once the convoy's current stop lies in the section, its decision is locked.
bool convoi_t::would_stop_at_entry(uint8 index) const {
	// Entries between a section's START and END carry no flag themselves, so resolve
	// the enclosing section for every entry rather than testing the entry's flags.
	uint8 start, end;
	if(  !schedule->get_no_go_no_users_section(index, start, end)  ) {
		// Not part of any section: always stop.
		return true;
	}
	return decide_section(start, end, section_contains(start, end, schedule->get_current_stop()));
}

bool convoi_t::decide_section(uint8 start, uint8 end, bool lock) const {
	const sint32 step = welt->get_steps();
	FOR(vector_tpl<section_decision_t>, &d, section_decisions) {
		if(  d.start==start  &&  d.end==end  ) {
			if(  d.locked  ) {
				return d.demand;
			}
			if(  d.step==step  ) {
				d.locked = lock;
				return d.demand;
			}
			break;
		}
	}
	if(  section_evaluating  ) {
		// Re-entered while a section is being evaluated: section_has_demand() ->
		// has_own_demand_at_entry() -> calc_reachable_halts() asks about entries of
		// this or another section again. Assume we stop, which is what the loading
		// calculation needs (cargo for the section is loadable if we go there), rather
		// than recursing until the stack overflows.
		return true;
	}
	section_evaluating = true;
	const bool demand = section_has_demand(start, end);
	section_evaluating = false;
	FOR(vector_tpl<section_decision_t>, &d, section_decisions) {
		if(  d.start==start  &&  d.end==end  ) {
			d.demand = demand;
			d.locked = lock;
			d.step = step;
			return demand;
		}
	}
	section_decisions.append(section_decision_t(start, end, demand, lock, step));
	return demand;
}

void convoi_t::lock_upcoming_section_decision() const {
	const uint8 count = schedule->get_count();
	for(  uint16 k=1;  k<count;  k++  ) {
		const uint8 idx = (schedule->get_current_stop()+k)%count;
		if(  is_waypoint(schedule->at(idx))  ) {
			continue;
		}
		uint8 start, end;
		if(  schedule->get_no_go_no_users_section(idx, start, end)  ) {
			// A provisional decision of this step was taken before this step's loading.
			// Decide afresh with the cargo now aboard: e.g. freight loaded here may
			// commit the convoy to a destination, so freight in the section bound
			// elsewhere can no longer be loaded there.
			for(  uint32 i=0;  i<section_decisions.get_count();  i++  ) {
				if(  section_decisions[i].start==start  &&  section_decisions[i].end==end  ) {
					if(  section_decisions[i].locked  ) {
						return;
					}
					section_decisions.remove_at(i);
					break;
				}
			}
			decide_section(start, end, true);
		}
		return;
	}
}

bool convoi_t::chain_wants_stop_at_offset(uint16 offset) const {
	for(  convoihandle_t c = get_most_parent_convoi();  c.is_bound();  c = c->get_coupling_convoi()  ) {
		const schedule_t* s = c->get_schedule();
		if(  !s  ||  s->empty()  ||  c->get_vehicle_count()==0  ) {
			continue;
		}
		const uint8 idx = (s->get_current_stop()+offset)%s->get_count();
		if(  c->is_waypoint(s->at(idx))  ||  c->would_stop_at_entry(idx)  ) {
			return true;
		}
	}
	return false;
}

bool convoi_t::chain_would_stop_at_entry(uint8 index) const {
	const uint8 count = schedule->get_count();
	const uint16 offset = (index+count-schedule->get_current_stop())%count;
	return chain_wants_stop_at_offset(offset);
}

// Returns the real stop entry after the entry `from_offset` entries ahead, skipping
// entries the coupled convoy chain will not stop at. Mirrors schedule_t::
// get_next_entry()'s handling of the dummy last entry of a schedule with a valid
// next_line. Bounded to at most get_count() steps.
schedule_entry_t convoi_t::get_real_stop_entry_after_offset(uint16 from_offset) const {
	const uint8 count = schedule->get_count();
	if(  count==0  ) {
		return schedule->get_current_entry();
	}
	const uint8 cur = schedule->get_current_stop();
	for(  uint16 k=from_offset+1;  k<=from_offset+count;  k++  ) {
		if(  schedule->is_next_line_valid()  &&  (cur+k-1)%count==count-1  ) {
			// From the dummy last entry, jump straight into the target line's own
			// second entry, exactly as schedule_t::get_next_entry() does.
			return schedule->get_next_line()->get_schedule()->at(1);
		}
		if(  chain_wants_stop_at_offset(k)  ) {
			return schedule->at((cur+k)%count);
		}
	}
	// Every entry would be skipped (misconfigured): fall back to the raw next entry
	// rather than reporting a section that will never actually be entered.
	return schedule->at((cur+from_offset+1)%count);
}

schedule_entry_t convoi_t::get_next_real_stop_entry() const {
	return get_real_stop_entry_after_offset(0);
}

// check next stops user.
// to check convoy can go next stop or not
// true->go to next stop, false->go to next-next stop
bool convoi_t::is_users_at_next_stop() const{
	if(  is_waypoint(get_schedule()->get_current_entry())  ) {
		// convoy must go to the waypoint->true!
		return true;
	}
	return would_stop_at_entry(get_schedule()->get_current_stop());
}

void convoi_t::refresh(sint8 prev_tiles_overtaking, sint8 current_tiles_overtaking) {
	if(  fahr[0]  &&  fahr[0]->get_waytype()==road_wt  &&  (prev_tiles_overtaking==0)^(current_tiles_overtaking==0)  ){
		for(uint8 i=0; i<anz_vehikel; i++) {
			road_vehicle_t* rv = dynamic_cast<road_vehicle_t*>(fahr[i]);
			if(rv) {
				rv->refresh();
			}
		}
	}
}

bool convoi_t::get_next_cross_lane() {
	if(  !next_cross_lane  ) {
		// no request
		return false;
	}
	// next_cross_lane is true. Is the request obsolete?
	sint64 diff = welt->get_ticks() - request_cross_ticks;
	// If more than 8 sec, it's obsolete.
	if(  diff>8000*16/welt->get_time_multiplier()  ) {
		next_cross_lane = false;
	}
	return next_cross_lane;
}

void convoi_t::set_next_cross_lane(bool n) {
	if(  !n  ) {
		next_cross_lane = false;
		request_cross_ticks = 0;
		return;
	} else if(  next_cross_lane  ) {
		return;
	}
	// check time
	sint64 diff = welt->get_ticks() - request_cross_ticks;
	if(  request_cross_ticks==0  ||  diff<0  ||  diff>10000*16/welt->get_time_multiplier()  ) {
		next_cross_lane = true;
		request_cross_ticks = welt->get_ticks();
	}
}


// the direction from @p from to its neighbour @p to, or none when they are not neighbours
// (reserved_tiles is only contiguous as long as nothing was removed from its middle)
static ribi_t::ribi neighbour_ribi(const koord3d &from, const koord3d &to)
{
	return koord_distance(from.get_2d(), to.get_2d())==1 ? ribi_type(from, to) : (ribi_t::ribi)ribi_t::none;
}


ribi_t::ribi convoi_t::get_reserved_tiles_corner_set(uint32 index) const
{
	if(  index>=reserved_tiles.get_count()  ) {
		return ribi_t::none;
	}
	const koord3d curr = reserved_tiles[index];
	ribi_t::ribi corner_set = ribi_t::none;
	if(  index>0  ) {
		corner_set |= ribi_t::backward(neighbour_ribi(reserved_tiles[index-1u], curr));
	}
	if(  index+1u<reserved_tiles.get_count()  ) {
		corner_set |= neighbour_ribi(curr, reserved_tiles[index+1u]);
	}
	if(  corner_set==ribi_t::none  ) {
		// a single entry has no neighbour to tell the leg from (which matters on a tile with two
		// same-waytype disjoint diagonal legs) => take it from our route, if the tile is on it
		for(  uint32 i=0;  i<route.get_count();  i++  ) {
			if(  route.at(i)==curr  ) {
				return route.get_corner_set(i);
			}
		}
	}
	return corner_set;
}


// The heading with which this tile is entered.  Unlike the corner_set it distinguishes
// the two opposite traversals of a tile, which schiene_t::can_co_reserve_offset() needs.
ribi_t::ribi convoi_t::get_reserved_tiles_travel_dir(uint32 index) const
{
	if(  index==0  ||  index>=reserved_tiles.get_count()  ) {
		return ribi_t::none;
	}
	return neighbour_ribi( reserved_tiles[index-1u], reserved_tiles[index] );
}


void convoi_t::clear_reserved_tiles(){
	// dbg->message("convoi_t::clear_reserved_tiles()","%s clear its reserved tiles",get_name());
	if(  reserved_tiles.get_count()==0  ) {
		// nothing to do.
		return;
	}
	// determine next_reservation_index
	for(  sint32 i=route.get_count()-1;  i>=0;  i--  ) {
		if(  reserved_tiles.is_contained(route.at(i))  ) {
			// set next_reservation_index
			set_next_reservation_index(i+1);
			break;
		}
	}
	// unreserve all tiles that are not in route
	for(  uint32 i=0;  i<reserved_tiles.get_count();  i++  ) {
		if(  !route.is_contained(reserved_tiles[i])  ) {
			// unreserve the tile
			grund_t* gr = welt->lookup(reserved_tiles[i]);
			// direction-aware: unreserve the leg that was reserved here
			schiene_t* sch = gr ? (schiene_t*)gr->get_weg(front()->get_waytype(), get_reserved_tiles_corner_set(i)) : NULL;
			if(  sch  ) {
				sch->unreserve(self);
			}
		}
	}
	reserved_tiles.clear();
}

// this function should be called from rail vehicles
void convoi_t::calc_crossing_reservation() {
	crossing_reservation_index.clear();
	for(  uint32 i=route.get_count()-1;  i>0;  i--  ) {
		const grund_t *gr = welt->lookup(route.at(i));
		const schiene_t *sch1 = dynamic_cast<schiene_t*>(gr ? gr->get_weg(front()->get_waytype()) : NULL);
		const crossing_t* cr = (sch1  &&  gr->get_crossing()) ? gr->get_crossing() : NULL;
		if(  !cr  ) {
			// this tile is not a crossing.
			continue;
		}
		// calculate distance to reserve
		// our way and the other way of the crossing (a tram track on the road of a crossing
		// is the third way, then the other way is the one crossing the road)
		const crossing_desc_t* cr_desc = cr->get_desc();
		waytype_t own_wt = front()->get_waytype();
		if(  own_wt==track_wt  &&  cr_desc->get_waytype(0)!=track_wt  &&  cr_desc->get_waytype(1)!=track_wt  ) {
			own_wt = road_wt;
		}
		const waytype_t other_wt = cr_desc->get_waytype(0)==own_wt ? cr_desc->get_waytype(1) : cr_desc->get_waytype(0);
		const weg_t* w1 = sch1;
		const weg_t* w2 = gr->get_weg(other_wt);
		if(  !w1  ||  !w2  ) {
			// way does not exist?
			continue;
		}
		uint16 max_speed_1 = w1->get_max_speed();
		max_speed_1 = min(max_speed_1, speed_to_kmh(min_top_speed));
		const uint16 max_speed_2 = w2->get_max_speed();
		// max_speed_2 can be 0. ex) crossing with a narrow river
		const uint8 distance = max_speed_2>0 ? cr->get_length()*max_speed_1/max_speed_2 : 1;
		const uint16 res_start_idx = max(i-distance,1);
		crossing_reservation_index.append(std::pair<uint16, uint16>(res_start_idx,i));
	}
}


void convoi_t::reanchor_chain_route_indices()
{
	convoihandle_t c = self;
	while(  c.is_bound()  ) {
		for(  uint8 i = 0;  i < c->anz_vehikel;  i++  ) {
			c->fahr[i]->reanchor_route_index();
		}
		c = c->get_coupling_convoi();
	}
}


bool convoi_t::couple_convoi(convoihandle_t coupled) {
	convoihandle_t c = coupled;
	while( c.is_bound() ) {
		c->set_state(COUPLED_LOADING);
		c = c->get_coupling_convoi();
	}
	if(  !is_coupled()  ) {
		set_state(LOADING);
	}
	coupling_convoi = coupled;
	coupled->parent_convoi = self;
	coupling_convoi->front()->set_leading(false);
	back()->set_last(false);
	// the chain drives as one from here on, but each convoy keeps its own copy of the
	// route - make sure nobody enters it with an index left over from its own journey
	get_most_parent_convoi()->reanchor_chain_route_indices();
	must_recalc_min_top_speed();
	must_recalc_friction_weight();
	return true;
}

convoihandle_t convoi_t::uncouple_convoi(  bool need_reservation_update  ) {
	if(  !coupling_convoi.is_bound()  ) {
		return convoihandle_t();
	}
	convoihandle_t ret = coupling_convoi;
	coupling_convoi->set_state(is_loading() ? LOADING : ROUTING_1);
	coupling_convoi->front()->set_leading(true);
	back()->set_last(true);
	coupling_convoi->parent_convoi = convoihandle_t();
	// for child convoy, recalculate is_electric and min_top_speed immediately.
	coupling_convoi->check_electrification();
	coupling_convoi->must_recalc_friction_weight();
	const sint32 mts = coupling_convoi->calc_min_top_speed();
	convoihandle_t c = coupling_convoi->get_coupling_convoi();
	// broadcast min_top_speed
	while(  c.is_bound()  ) {
		c->set_min_top_speed(mts);
		c = c->get_coupling_convoi();
	}
	coupling_convoi = convoihandle_t();
	// the detached chain becomes an independent convoy: its vehicles may carry an index
	// that ran past the end of their own route while they were being dragged along, and
	// the reservation handover below indexes the route with exactly those values
	ret->reanchor_chain_route_indices();
	get_most_parent_convoi()->must_recalc_min_top_speed();
	get_most_parent_convoi()->check_electrification();
	get_most_parent_convoi()->must_recalc_friction_weight();
	
	// finally, we need to change reservation!
	route_t const *r = get_route();
	if(  need_reservation_update  &&  r  &&  r->get_count()>0  ) {
		for(  uint16 i = max(ret->find_most_child_convoi()->back()->get_route_index(),1u)-1; i < min(min(ret->front()->get_route_index(),max(back()->get_route_index(),1u)-1),r->get_count()); i++  ) {
			koord3d const pos = r->at(i);
			grund_t const *gr = welt->lookup(pos);
			const ribi_t::ribi corner_set = r->get_corner_set(i);
			// direction-aware: hand over the leg this convoy actually occupies
			schiene_t * sch1 = gr ? (schiene_t *)gr->get_weg(front()->get_waytype(), corner_set) : NULL;
			if(  sch1  ) {
				sch1->unreserve(get_most_parent_convoi());
				get_most_parent_convoi()->unreserve_pos(pos);
				sch1->reserve(ret,corner_set,r->get_travel_dir(i));
			}
		}
	}
	return ret;
}

bool convoi_t::can_continue_coupling() const {
	if(  !coupling_convoi.is_bound()  ) {
		// this convoy is not coupling with others!
		return false;
	}
	// Do the next entries have same position? Use the real-stop lookahead (not the raw
	// schedule_t::get_next_entry()) so a demand-based skip section that this convoy
	// will actually pass through does not desynchronize the rendezvous point.
	const schedule_entry_t t = get_next_real_stop_entry();
	const schedule_entry_t c = coupling_convoi->get_next_real_stop_entry();
	if(  t.pos!=c.pos  ) {
		return false;
	}
	return true;
}

bool convoi_t::can_start_coupling(convoi_t* parent) const {
	/* conditions to continue coupling
	* 1) next schedule entries have the same position.
	* 2) current schedule entries have the same position.
	* 3) current schedule entry has appropriate coupling_point for both convoys.
	* 4) check the coupled couvoi has a free coupler. if both front and back sides are already coupled, false.
	*/
	// Since current schedule entry of this convoy can be a waypoint, or can belong to a
	// demand-based skip section with no demand, we proceed to a genuine stop point that
	// this convoy (with the convoys already coupled to it) would actually stop at.
	const uint8 count = schedule->get_count();
	const uint8 cur = schedule->get_current_stop();
	uint16 t_offset = 0;
	bool stop_found = false;
	for(  ;  t_offset<count;  t_offset++  ) {
		if(  !is_waypoint(schedule->at((cur+t_offset)%count))  &&  chain_wants_stop_at_offset(t_offset)  ) {
			stop_found = true;
			break;
		}
	}
	if(  !stop_found  ) {
		// all schedule entries are waypoint, or would all be skipped.
		return false;
	}
	const uint8 t_idx = (cur+t_offset)%count;
	// if the entry is dummy entry for jump to other line schedule, we check not this schedule's entries but the next_line schedule's entries.
	const bool is_at_dummy_entry = schedule->is_next_line_valid()&&t_idx==count-1;
	const schedule_entry_t t_c = is_at_dummy_entry?schedule->get_next_line()->get_schedule()->at(0):schedule->at(t_idx);
	const schedule_entry_t p_c = parent->get_schedule()->get_current_entry();
	schedule_entry_t t_n = is_at_dummy_entry?schedule->get_next_line()->get_schedule()->at(1):get_real_stop_entry_after_offset(t_offset);
	schedule_entry_t p_n = parent->get_next_real_stop_entry();
	if(  !is_at_dummy_entry  ) {
		// Once coupled, the two chains stop wherever either of them wants to (see
		// chain_wants_stop_at_offset()), and their skip sections may differ. So the next
		// stop of the coupled chain is the first entry where either chain stops.
		const schedule_t* p_schedule = parent->get_schedule();
		const uint8 p_count = p_schedule->get_count();
		const uint8 p_cur = p_schedule->get_current_stop();
		for(  uint16 k=1;  k<=max(count, p_count);  k++  ) {
			const bool t_dummy = schedule->is_next_line_valid()  &&  (t_idx+k-1)%count==count-1;
			const bool p_dummy = p_schedule->is_next_line_valid()  &&  (p_cur+k-1)%p_count==p_count-1;
			if(  t_dummy  ||  p_dummy  ) {
				// a line change: keep the per chain results computed above.
				break;
			}
			if(  chain_wants_stop_at_offset(t_offset+k)  ||  parent->chain_wants_stop_at_offset(k)  ) {
				t_n = schedule->at((t_idx+k)%count);
				p_n = p_schedule->at((p_cur+k)%p_count);
				break;
			}
		}
	}

	if(  !p_c.is_wait_for_coupling()  ||  !t_c.is_try_coupling()  ) {
		// rejected by coupling_point condition.
		return false;
	}
	// Is current and next entry same?
	if(  t_c.pos!=p_c.pos  ||  t_n.pos!=p_n.pos  ) {
		return false;
	}
	// If the coupled convoy cannot be coupled, return false.
	// If the coupled convoy is already coupling with two convoy, this convoy cannot be coupled!
	if(  parent->self->get_coupling_convoi().is_bound()  &&  parent->is_coupled()  ) {
		return false;
	}
	// If the waiting convoy is already coupled at this station, return false
	if(  parent->self->is_coupling_done()  ) {
		return false;
	}
	// because the total length is over, cancel coupling.
	if(  parent->self->cease_coupling_due_to_length_over  ) {
		return false;
	}
	return true;
}

bool convoi_t::is_same_waterway(convoihandle_t other_cnv) const
{
	if(  front()->get_waytype()!=water_wt  ||  !other_cnv.is_bound()  ||  other_cnv->front()->get_waytype()!=water_wt  ) {
		return false;
	}
	const koord3d my_pos = schedule->get_current_entry().pos;
	const koord3d other_pos = other_cnv->front()->get_pos();
	if(  my_pos==other_pos  ) {
		return true;
	}
	// Check whether the two positions are connected via water (same river, same sea,
	// or a sea connected to a river etc.) by trying to find a route between them.
	route_t r;
	route_t::route_result_t result = r.calc_route( world(), my_pos, other_pos, front(), speed_to_kmh(get_min_top_speed()), 0, false );
	return result!=route_t::no_route;
}

bool convoi_t::is_waiting_for_coupling() const {
	convoihandle_t c = self;
	bool waiting_for_coupling = false;
	while(  c.is_bound()  ) {
		waiting_for_coupling |= (  !(c->get_coupling_convoi().is_bound()&&c->is_coupled())  &&  c->get_schedule()->get_current_entry().is_wait_for_coupling());
		c = c->get_coupling_convoi();
	}
	return waiting_for_coupling;
}

bool convoi_t::is_waiting_for_departure_allowance() const {
	convoihandle_t c = self;
	bool waiting_for_allowance = false;
	while(  c.is_bound()  ) {
		waiting_for_allowance |= (  c->get_schedule()->get_current_entry().is_wait_for_other_convoy()  &&  c->is_waiting_for_departure_allowance_by_other_convoy());
		c = c->get_coupling_convoi();
	}
	return waiting_for_allowance;
}

bool convoi_t::allow_other_convoy_to_depart(halthandle_t halt) const {
	const linehandle_t target_line = get_schedule()->get_current_entry().get_allow_depart_line();
	if(  !halt.is_bound()  ||  !target_line.is_bound()  ) {
		return true;
	}
	FOR(  vector_tpl<convoihandle_t>,  cnv,  halt->get_loading_convois()  ) {
		if(  !cnv.is_bound()  ||  !cnv->get_line().is_bound()  ||  cnv->get_line()->get_schedule()->get_departure_slot_group_id() != target_line->get_schedule()->get_departure_slot_group_id()  ||  cnv->get_most_parent_convoi()==get_most_parent_convoi()  ) {
			continue;
		}
		// only one convoy is granted departure allowance per arrival; check leading and child convoys.
		convoihandle_t c = cnv;
		bool released = false;
		while(  c.is_bound()  &&  !released  ) {
			if(  c->is_waiting_for_departure_allowance_by_other_convoy()  ) {
				c->set_waiting_for_departure_allowance_by_other_convoy(false);
				released = true;
			}
			c = c->get_coupling_convoi();
		}
		if(  released  ) {
			return true;
		}
	}
	return false;
}

void convoi_t::check_electrification() {
	is_electric = false;
	const convoihandle_t most_parent_convoi = get_most_parent_convoi();
	convoihandle_t c = most_parent_convoi;
	// Are there electric cars?
	while(  c.is_bound()  &&  !is_electric  ) {
		if(  !c->is_invalid_convoy() && (!c->get_schedule() || !c->get_schedule()->is_no_use_electric())  ) {
			for(uint8 i=0; i<c->get_vehicle_count(); i++) {
				is_electric |= c->get_vehikel(i)->get_desc()->get_engine_type()==vehicle_desc_t::electric;
			}
		}
		c = c->get_coupling_convoi();
	}
	c = most_parent_convoi;
	need_electric = is_electric;
	// If electric cars are, do they have other engine?
	while(  c.is_bound()  &&  need_electric  ) {
		if(  !c->is_invalid_convoy() && (!c->get_schedule() || !c->get_schedule()->is_no_use_electric())  ) {
			for(uint8 i=0;  i<c->get_vehicle_count();  i++) {
				need_electric &= !(c->get_vehikel(i)->get_desc()->get_engine_type()!=vehicle_desc_t::electric && c->get_vehikel(i)->get_desc()->get_power()>0 );
			}
		}
		c = c->get_coupling_convoi();
	}
	// calculation done! update flags. 
	c = most_parent_convoi;
	while(  c.is_bound()  ) {
		c->is_electric = is_electric;
		c->need_electric = need_electric;
		c = c->get_coupling_convoi();
	}
	return;
}

sint32 convoi_t::calc_min_top_speed() {
	min_top_speed = SPEED_UNLIMITED;
	convoihandle_t c = self;
	while(  c.is_bound()  ) {
		for(uint8 i=0; i<c->get_vehicle_count(); i++) {
			min_top_speed = min(min_top_speed, kmh_to_speed( c->get_vehikel(i)->get_desc()->get_topspeed() ) );
		}
		c = c->get_coupling_convoi();
	}
	return min_top_speed;
}

void convoi_t::register_journey_time() {
	if(  time_last_arrived==0  ||  time_last_arrived >= world()->get_ticks()  ) {
		// time_last_arrived is not available.
		time_last_arrived = world()->get_ticks();
		return;
	}
	const uint32 journey_time = subtract_ticks( world()->get_ticks(), time_last_arrived );
	convoihandle_t c = self;
	while(  c.is_bound()  ) {
		schedule_t* line_schedule = c->get_line().is_bound() ? c->get_line()->get_schedule() : c->get_schedule();
		const sint16 current_index_on_line_schedule = line_schedule->get_corresponding_entry_index(c->get_schedule(), c->get_schedule()->get_current_stop());
		if(  current_index_on_line_schedule>=0  ) {
			// register journey time
			line_schedule->at(current_index_on_line_schedule).push_journey_time(journey_time);
		}
		if(  c->get_line().is_bound()  ) {
			// update journey time window
			gui_journey_time_info_t* window = dynamic_cast<gui_journey_time_info_t*>(win_get_magic((ptrdiff_t)c->get_line().get_rep()));
			if(  window  ) {
				window->update();
			}
		}
		c = c->get_coupling_convoi();
	}
}

// Change the owner according to the trading configuration
void convoi_t::trade_convoi() {
	if (!get_permit_trade()) {
		return;
	}
	if (is_shipped()) {
		// changing hands mid-voyage would leave the carrier holding another player's convoy
		return;
	}
	sint64 value = calc_restwert();
	owner->book_new_vehicle(value, get_pos().get_2d(), fahr[0] ? fahr[0]->get_desc()->get_waytype() : ignore_wt);
	const bool need_new_line = line.is_bound();
	if(  need_new_line  ) {
		unset_line();
	} else {
		unregister_stops();
	}
	owner->book_convoi_number(-1);
	// because next line's owner is invalid, unset it.
	schedule->unset_next_line();
	player_t* const new_owner = welt->get_player(get_accept_player_nr());
	set_owner(new_owner);
	for(  uint8 i=0;  i<get_vehicle_count();  i++  ) {
		get_vehikel(i)->set_owner(new_owner);
	}
	register_stops();
	owner->book_new_vehicle(-value, get_pos().get_2d(), fahr[0] ? fahr[0]->get_desc()->get_waytype() : ignore_wt);
	set_permit_trade(false);
	set_accept_player_nr(owner->get_player_nr());
	owner->book_convoi_number(1);
	if(  need_new_line  ) {
		// reset line for new owner.
		// search line of my schedule.
		vector_tpl<linehandle_t> lines;
		owner->simlinemgmt.get_lines(schedule->get_type(), &lines);
		FOR(  vector_tpl<linehandle_t>, const line, lines  ) {
			if(  schedule->matches(  welt, line->get_schedule()  )  ) {
				set_line(line);
				return;
			}
		}
		dbg->message("convoi_t::trade_convoi()","%s do not find match line",get_name());
		// not find match line -> create new one!
		linehandle_t new_line = owner->simlinemgmt.create_line(schedule->get_type(), owner, schedule);
		new_line->get_schedule()->finish_editing();
		set_line(new_line);
	}
}


void convoi_t::calc_sum_friction_weight() {
	sum_friction_weight = 0;
	convoihandle_t c = self;
	while(  c.is_bound()  ) {
		for(  uint8 i=0;  i<c->get_vehicle_count();  i++  ) {
			const vehicle_t* v = c->get_vehikel(i);
			const sint64 total_vehicle_weight = v->get_total_weight();
			sum_friction_weight += v->get_frictionfactor() * total_vehicle_weight;
		}
		if(  c->is_carrying_convoys()  ) {
			// Convoy shipping: carried convoys add their weight here too, at the friction of
			// the carrier vehicle they are riding on rather than their own - a train on a
			// ferry deck is dragged through water, not along rails.
			sum_friction_weight += (sint64)c->front()->get_frictionfactor() * c->get_carried_weight();
		}
		c->reset_recalc_friction_weight();
		c = c->get_coupling_convoi();
	}
}

// jump to other line's schedule
void convoi_t::change_line_to_next_if_needed() 
{
	linehandle_t l = get_schedule()->get_next_line();
	if( !l.is_bound() ) {
		// return safely
		return;
	}
	// check and update next_line
	if(  l->get_schedule()->get_count()>1 && l->get_schedule()->at(0).pos!=get_schedule()->at(get_schedule()->get_count()-1).pos ) {
		if(  get_line().is_bound()  ) {
			get_line()->get_schedule()->set_next_line(l);
		}
		get_schedule()->set_next_line(l);
	}
	// this convoy does not reach the handing-over point of schedule.
	if( get_schedule()->get_current_stop()!=get_schedule()->get_count()-1 ) {
		return;
	}
	// the next_line is wrong or the owner is different.
	if(  !get_schedule()->is_next_line_valid()||l->get_owner() != get_owner() ) {
		get_schedule()->unset_next_line();
		return;
	}
	dbg->message("convoi_t::change_line_to_next_if_needed()","%s will change schedule to line %s",get_name(),l->get_name());
	// ok now jump to the next_line's schedule
	if(!line.is_bound()) {
		unregister_stops();
	} else {
		unset_line();
	}
	schedule->copy_from(l->get_schedule());
	dbg->message("convoi_t::change_line_to_next_if_needed()","%s's new schedule has %i stops",get_name(),schedule->get_count());
	schedule->set_current_stop(0);
	set_line(l);
}

void convoi_t::reverse_vehicles_on_user_request()
{
	if(  is_shipped()  ) {
		// would set EDIT_SCHEDULE below and take the convoy out of SHIPPED
		return;
	}
	if(  is_loading()  ) {
		reversing_needed = true;
		return;
	}
	if (get_schedule()->get_current_entry().is_wait_for_coupling()){
		// reversing is not allowed.
		return;
	}
	reversing_needed = true;
	// trigger repositioning on the most parent convoy
	get_most_parent_convoi()->set_state(EDIT_SCHEDULE);
}

void convoi_t::reverse_vehicles_at_halt_if_needed()
{
	// this function is the normal reversing function.
	// this is called when the train arrived at the station if the station is a reversing point.
	// bug fix: the reversing vehicles cannot wait for couple.
	// so, if the convoy will wait for coupling at the station,
	// the reversing is not done until the coupling is done.
	reverse_vehicles();
	reversing_needed = false;
	welt->set_dirty();
}

// The raw logic to reverse the convoy. Do proper validations before calling this function.
void convoi_t::reverse_vehicles()
{
	uint8 a = 0;
	vehicle_t* reverse;
	uint8 b = get_vehicle_count();
	front()->set_leading(false);
	back()->set_last(false);

	for( ; a<--b; a++) //increment a and decrement b until they meet each other
	{
		reverse = fahr[a]; //put what's in a into swap spacekarte_t::load(
		fahr[a] = fahr[b]; //put what's in b into a
		fahr[b] = reverse; //put what's in the swap (a) into b
	}
	if (!is_coupled()) {
		fahr[0]->set_leading(true);
	}
	if (!coupling_convoi.is_bound()) {
		back()->set_last(true);
	}
	reversed = !reversed;
}

void convoi_t::reverse_convoy_coupling()
{
	convoihandle_t new_parent_convoy = coupling_convoi; 
	if (  !new_parent_convoy.is_bound()  ) {
		return;	
	}
	// here, we do NOT need to change reservation tiles.
	uncouple_convoi(false);
	if (new_parent_convoy->get_coupling_convoi().is_bound()) {
		new_parent_convoy->reverse_convoy_coupling();
	}
	if(is_loading()) {
		new_parent_convoy->couple_convoi(self);
	} else {
		new_parent_convoy->couple_convoi_during_running(self);
	}
}

convoihandle_t convoi_t::get_most_parent_convoi() const
{
	convoihandle_t c = self;
	while(c->parent_convoi.is_bound()) {
		c = c->get_parent_convoi();
	}
	if(c.is_bound()) {
		return c;
	} else {
		return self;
	}
}

convoihandle_t convoi_t::find_most_child_convoi() const
{
	convoihandle_t c = self;
	while( c->get_coupling_convoi().is_bound() ) {
		c = c->get_coupling_convoi();
	}
	return c;
}


void convoi_t::release_departure_slot(halthandle_t halt) {
	if(  scheduled_departure_time==0  ) {
		return;
	}
	if(  !halt.is_bound()  &&  anz_vehikel>0  ) {
		// While loading, find the halt from the schedule entry, not from the front vehicle position:
		// when the platform is shorter than the convoy, the front vehicle may stand on a non-platform tile.
		if(  is_loading()  &&  schedule  &&  !schedule->empty()  ) {
			halt = haltestelle_t::get_stoppable_halt(schedule->get_current_entry().pos, get_owner(), front()->get_waytype());
		}
		// Otherwise (e.g. the schedule was already changed), find the halt from the vehicles.
		// Not only the front vehicle: some vehicle stands on the platform even when it is short.
		for(  uint8 i=0;  i<anz_vehikel  &&  !halt.is_bound();  i++  ) {
			halt = haltestelle_t::get_stoppable_halt(fahr[i]->get_pos(), get_owner(), fahr[i]->get_waytype());
		}
	}
	if(  halt.is_bound()  ) {
		halt->erase_departure(scheduled_departure_time, self);
	}
	scheduled_departure_time = 0;
}


bool convoi_t::is_staying_at(halthandle_t halt) const {
	const convoihandle_t parent = get_most_parent_convoi();
	if(  !halt.is_bound()  ||  !parent.is_bound()  ||  parent->get_vehicle_count()==0  ) {
		return false;
	}
	if(  parent->is_loading()  ) {
		const schedule_t *s = parent->get_schedule();
		return  s  &&  !s->empty()  &&  haltestelle_t::get_stoppable_halt(s->get_current_entry().pos, parent->get_owner(), parent->front()->get_waytype())==halt;
	}
	if(  parent->get_state()==EDIT_SCHEDULE  ) {
		// The schedule may be under edit, so its entry is not reliable. Find from the vehicles of the whole convoy.
		// Not only the front vehicle: some vehicle stands on the platform even when it is short.
		for(  convoihandle_t c = parent;  c.is_bound();  c = c->get_coupling_convoi()  ) {
			for(  uint8 i=0;  i<c->get_vehicle_count();  i++  ) {
				const vehicle_t *v = c->get_vehikel(i);
				if(  haltestelle_t::get_stoppable_halt(v->get_pos(), c->get_owner(), v->get_waytype())==halt  ) {
					return true;
				}
			}
		}
	}
	return false;
}


void convoi_t::next_stop_button_pressed() {
	if(  self->is_coupled() || self->is_shipped()  ) {
		return;
	}
	// The halt where the whole convoy is loading. Find it from the parent's schedule entry, not from
	// each convoy's front vehicle: a child, or the parent at a short platform, may stand on a non-platform tile.
	halthandle_t loading_halt;
	if(  is_loading()  &&  schedule  &&  !schedule->empty()  &&  anz_vehikel>0  ) {
		loading_halt = haltestelle_t::get_stoppable_halt(schedule->get_current_entry().pos, get_owner(), front()->get_waytype());
	}
	convoihandle_t c = self;
	while( c.is_bound() ) {
		schedule_t *schedule = c->get_schedule();
		convoihandle_t const temp_c = c->get_coupling_convoi();
		if( !c->can_continue_coupling() || schedule->get_current_entry().is_uncouple_child() ) {
			c->uncouple_convoi();
		}
		if(  c->is_loading()  ) {
			c->push_goods_waiting_time_if_needed();
			c->push_convoy_stopping_time();
			c->set_coupling_done(false);
			c->set_waiting_for_departure_allowance_by_other_convoy(false);
			c->set_waiting_for_departure_make_another_convoy_depart(false);
			// the convoy does not depart in the booked slot. give it back to the halt.
			c->release_departure_slot(loading_halt);
		}
		c->change_line_to_next_if_needed();
		c->schedule->advance();
		// Moved on: a section left behind is decided afresh next time, and a section
		// entered now is decided for this pass.
		c->forget_left_section_decisions();
		dbg->message("convoi_t::next_stop_button_pressed()","the next stop is %i",schedule->get_current_entry());
		// c->set_schedule() is change convoy status to "EDIT_SCHEDULE".
		// So, if the convoy is leading, it can recalculate the schedule by calling this function.
		// However, if the convoy is coupled convoy, calling c->set_schedule() destroy coupling information.
		// So, we only call c->set_schedule() if c is leading.
		if( !c->is_coupled() ) {
			c->set_schedule(schedule);
		}
		if( c->is_coupling_done() ) {
			c->set_coupling_done(false);
		}
		c = temp_c;
	}
}

// this function is for coupling convoy leaving depot.
bool convoi_t::couple_convoi_during_running(convoihandle_t coupled) {
	// we don't change parent's state because it will be changed by other functions!
	// already started, so the state is set as COUPLED.
	coupled->set_state(COUPLED);
	// couplilng
	coupling_convoi = coupled;
	coupled->parent_convoi = self;
	coupling_convoi->front()->set_leading(false);
	back()->set_last(false);
	// same as couple_convoi(): the child stops steering itself from here on
	get_most_parent_convoi()->reanchor_chain_route_indices();
	must_recalc_min_top_speed();
	must_recalc_friction_weight();
	return true;
}

void convoi_t::reverse_convoy_coupling_by_user_request()
{
	// reverse convoy coupling by user request
	// this must be most parent convoy!
	if(  is_coupled()  ||  is_shipped()  ) {
		return;
	}
	// firse we release the reservation
	unreserve_route();
	// then reverse convoy coupling
	reverse_convoy_coupling();
}

uint16 convoi_t::get_length_coupling_done() const {
	convoihandle_t c = self;
	if( c->is_coupled() ) {
		c = get_most_parent_convoi();
	}
	uint16 length_coupling_done = 0;
	while( c.is_bound() ) {
		if( length_coupling_done == 0 ) {
			length_coupling_done = c->get_schedule()->get_current_entry().get_length_coupling_done();
		}
		else {
			// update by max value
			if( c->get_schedule()->get_current_entry().get_length_coupling_done()>length_coupling_done ) {
				length_coupling_done = c->get_schedule()->get_current_entry().get_length_coupling_done();
			}
		}
		c = c->can_continue_coupling()? c->get_coupling_convoi(): convoihandle_t();
	}
	return length_coupling_done;
}

void convoi_t::check_and_set_coupling_done_over_length() {
	uint32 length_coupling_done = (uint32)get_length_coupling_done();
	uint32 total_vehicle_length = 0;
	convoihandle_t c = self;
	while(c->get_coupling_convoi().is_bound()) {
		total_vehicle_length+=c->get_length();
		if(!c->can_continue_coupling()) { 
			break;
		}
		c = c->get_coupling_convoi();
	}
	if( c->get_coupling_convoi().is_bound() ) {
		// this child will be uncouple here, so we must recalculate them.
		c->get_coupling_convoi()->check_and_set_coupling_done_over_length();
	} else {
		total_vehicle_length += c->get_length();
	}
	if( length_coupling_done==0 ) {
		// no set length coupling done, return
		return;
	}
	if( (length_coupling_done-1)*CARUNITS_PER_TILE < total_vehicle_length ) {
		cease_coupling_due_to_length_over=true;
		c.is_bound()? c->cease_coupling_due_to_length_over=true: find_most_child_convoi()->cease_coupling_due_to_length_over=true;	
		dbg->message("convoi_t::check_and_set_coupling_done_over_length","coupling done: %i < %i",length_coupling_done*CARUNITS_PER_TILE,total_vehicle_length);
		return;
	}
	dbg->message("convoi_t::check_and_set_coupling_done_over_length","coupling not done: %i > %i",length_coupling_done*CARUNITS_PER_TILE,total_vehicle_length);
}

void convoi_t::set_convoi_coupling_in_progress(convoihandle_t convoi_coupling_undergo) {
	if( !convoi_coupling_undergo.is_bound() ) {
		dbg->warning( "convoi_t::set_convoi_coupling_in_progress()","%i cannot find the coupling convoi!", self.get_id());
		return;
	}
	convoi_coupling_in_progress=convoi_coupling_undergo;
	dbg->message( "convoi_t::set_convoi_coupling_in_progress()","%i and %i convoys will be coupling soon", self.get_id(), convoi_coupling_in_progress->self.get_id() );
}

void convoi_t::unset_convoi_coupling_in_progress() {
	if ( !get_convoi_coupling_in_progress().is_bound() ) {
		return;
	}
	convoihandle_t c = get_convoi_coupling_in_progress();
	c->delete_convoi_coupling_in_progress();
	self->delete_convoi_coupling_in_progress();
	dbg->message( "convoi_t::unset_convoi_coupling_in_progress()","%i and %i convoys are now coupling or canceling couple", self.get_id(), c->self.get_id() );
}

void convoi_t::uncouple_convoy_by_schedule_setting()
{
	convoihandle_t c = self;
	while( c.is_bound() ) {
		// to keep child convoy because it may be uncouple now!
		convoihandle_t child_convoy = c->get_coupling_convoi();
		if(c->get_schedule()->get_current_entry().is_uncouple_child()&&!c->uncouple_done) {
			c->uncouple_convoi();
		}
		// avoid uncouple repeatedly
		c->uncouple_done=true;
		c = child_convoy;
	}
}

void convoi_t::set_max_speed_kmh_of_convoi(uint16 n) {
	max_speed_kmh_of_convoi = n;
	must_recalc_speed_limit();
}


bool convoi_t::needs_threaded_step() const
{
	// TODO: implement logic to determine if threaded processing is needed
	// For now, always return false as requested
	return false;
}


void convoi_t::threaded_step()
{
	// TODO: implement threaded operations from step()
	// This will be called after all convoys have completed their regular step()
}


/* =========================================================================
 * Convoy shipping
 *
 * A carrier convoy (in practice a ship) takes whole convoys of another waytype
 * aboard and drives them to another halt. While aboard, a convoy is in state
 * SHIPPED: it holds no way reservation, occupies no tile, is not drawn, and is
 * not driven - but it keeps its identity, its cargo, its schedule and its
 * coupling chain, so it simply resumes where it left off once put ashore.
 *
 * Capacity is expressed through dummy goods (SHIPPING_TRACK, SHIPPING_ROAD,
 * ...): a carrier vehicle whose freight type is one of them contributes its
 * capacity as space for convoys of the matching waytype. Those goods are never
 * real cargo - calc_loading() skips them - so a carrier's loading percentages
 * keep working normally for the goods it also carries.
 * ========================================================================= */

halthandle_t convoi_t::get_shipping_dest_halt() const
{
	// Derived, never stored. board_carrier() advanced this convoy's schedule to the entry it
	// is being carried to, so the current entry is the drop-off point. A schedule holds a
	// position and nothing else, so the halt has to be looked up from that position every
	// time: halts merge, split and get rebuilt, and a halthandle saved at boarding time would
	// then point at a destroyed haltestelle_t even though the position is still served.
	// Returns an unbound handle when the position has stopped being a usable halt for us,
	// which is exactly the signal handle_shipping_at_halt() uses to rescue the convoy.
	if(  state != SHIPPED  ||  schedule == NULL  ||  schedule->empty()  ||  anz_vehikel == 0  ) {
		return halthandle_t();
	}
	// A coupled child goes wherever its chain goes, and it is the head whose schedule was
	// advanced to the drop-off entry by board_carrier(); the children's own schedules are
	// advanced too, but the head is the authority for where the chain gets off.
	const convoihandle_t head = get_most_parent_convoi();
	if(  head.is_bound()  &&  head != self  ) {
		return head->get_shipping_dest_halt();
	}
	return haltestelle_t::get_stoppable_halt( schedule->get_current_entry().pos, get_owner(), front()->get_waytype() );
}

uint32 convoi_t::get_shipping_length() const
{
	// the whole coupled chain rides together, so it costs what the whole chain is long
	uint32 len = 0;
	convoihandle_t c = self;
	while(  c.is_bound()  ) {
		len += c->get_length();
		c = c->get_coupling_convoi();
	}
	return len;
}


uint32 convoi_t::get_shipping_capacity(waytype_t wt) const
{
	const goods_desc_t *g = goods_manager_t::get_shipping_goods(wt);
	if(  g == NULL  ) {
		// this pakset cannot ship this waytype at all
		return 0;
	}
	uint32 cap = 0;
	for(  uint8 i = 0;  i < anz_vehikel;  i++  ) {
		if(  fahr[i]->get_cargo_type() == g  ) {
			cap += fahr[i]->get_cargo_max();
		}
	}
	return cap;
}


uint32 convoi_t::get_shipping_load(waytype_t wt) const
{
	return get_shipping_load_for_goods( goods_manager_t::get_shipping_goods(wt) );
}


sint64 convoi_t::get_shipping_weight() const
{
	// the whole coupled chain rides together, so it weighs what the whole chain weighs -
	// including the cargo the carried convoys have aboard, which rides along too
	sint64 w = 0;
	convoihandle_t c = self;
	while(  c.is_bound()  ) {
		for(  uint8 i = 0;  i < c->anz_vehikel;  i++  ) {
			w += (sint64)c->fahr[i]->get_total_weight();
		}
		c = c->get_coupling_convoi();
	}
	return w;
}


sint64 convoi_t::get_carried_weight() const
{
	sint64 w = 0;
	FOR(vector_tpl<convoihandle_t>, const c, shipped_convois) {
		if(  c.is_bound()  ) {
			w += c->get_shipping_weight();
		}
	}
	return w;
}


uint32 convoi_t::get_shipping_capacity_for_goods(const goods_desc_t *g) const
{
	if(  g == NULL  ) {
		return 0;
	}
	uint32 cap = 0;
	for(  uint8 i = 0;  i < anz_vehikel;  i++  ) {
		if(  fahr[i]->get_cargo_type() == g  ) {
			cap += fahr[i]->get_cargo_max();
		}
	}
	return cap;
}


uint32 convoi_t::get_shipping_load_for_goods(const goods_desc_t *g) const
{
	if(  g == NULL  ) {
		return 0;
	}
	uint32 load = 0;
	FOR(vector_tpl<convoihandle_t>, const c, shipped_convois) {
		if(  !c.is_bound()  ||  c->get_vehicle_count() == 0  ) {
			continue;
		}
		// waytypes that share a dummy good (rail and tram) also share the same space
		if(  goods_manager_t::get_shipping_goods( c->front()->get_waytype() ) == g  ) {
			load += c->get_shipping_length();
		}
	}
	return load;
}


bool convoi_t::can_ship(convoihandle_t c) const
{
	if(  !c.is_bound()  ||  c == self  ||  c->get_vehicle_count() == 0  ||  anz_vehikel == 0  ) {
		return false;
	}
	// only a convoy that is itself on the map may carry - a coupled child may, since its
	// schedule advances with the chain and it keeps its passengers if it uncouples
	if(  is_shipped()  ||  in_depot()  ||  state == SELF_DESTRUCT  ) {
		return false;
	}
	// the candidate must lead its own chain and not already be aboard something
	if(  c->is_coupled()  ||  c->is_shipped()  ||  c->get_carrier_convoi().is_bound()  ) {
		return false;
	}
	// The whole chain of the candidate boards, so check every member of it: a coupled carrier
	// must never take its own chain's head aboard (it would carry itself and nothing would
	// drive it any more), and a chain that is carrying convoys itself must not be carried -
	// nested shipping is not supported by the weight, image or rescue paths.
	for(  convoihandle_t k = c;  k.is_bound();  k = k->get_coupling_convoi()  ) {
		if(  k == self  ||  k->is_carrying_convoys()  ) {
			return false;
		}
	}
	if(  c->in_depot()  ||  c->get_state() == SELF_DESTRUCT  ||  shipped_convois.is_contained(c)  ) {
		return false;
	}
	const waytype_t wt = c->front()->get_waytype();
	// aircraft are never carried: they manage their tile reservations through block_reserver
	// in set_convoi() and have no leave_tile() unreservation path to undo it.
	if(  wt == air_wt  ||  wt == invalid_wt  ||  wt == ignore_wt  ) {
		return false;
	}
	const uint32 cap = get_shipping_capacity(wt);
	if(  cap == 0  ) {
		return false;
	}
	// Any free space at all is enough to take one more convoy aboard, however long it is.
	// Deliberately not "does it fit": refusing a convoy longer than the space left would leave
	// a ferry holding a gap no arriving convoy happens to match, and it would never fill up.
	// Overloading is bounded to a single convoy - once the load reaches capacity nothing more
	// boards - and the overshoot is what makes the loading level cross minimum_loading, which
	// is what lets the ferry depart.
	return get_shipping_load(wt) < cap;
}


void convoi_t::withdraw_from_map_for_shipping()
{
	// Release every reservation FIRST, and while the coupling chain is still intact:
	// schiene_t::reserve()/unreserve() resolve through get_most_parent_convoi() and walk the
	// chain, so touching the chain first would orphan the children's reservations forever.
	unreserve_route();
	clear_reserved_tiles();
	set_next_reservation_index( 0 );

	convoihandle_t c = self;
	while(  c.is_bound()  ) {
		for(  uint8 i = 0;  i < c->anz_vehikel;  i++  ) {
			vehicle_t *v = c->fahr[i];
			// Road vehicles hold two reservations that leave_tile() does not touch: the tiles
			// they have already reserved ahead of themselves, and a reserved position at the
			// target halt used by choose roadsigns. Neither is refreshed while the convoy is
			// aboard, so without this the halt position stays reserved for a convoy that is
			// not even on the map and choose signs keep steering traffic away from it.
			// Must happen before route.clear() below: unreserve_target_halt() walks the route
			// backwards to find the positions it reserved.
			if(  road_vehicle_t *rv = dynamic_cast<road_vehicle_t *>(v)  ) {
				rv->unreserve_all_tiles();
				rv->unreserve_target_halt();
			}

			grund_t *gr = welt->lookup( v->get_pos() );
			if(  gr  ) {
				// Repaint the tile we are about to vacate, or the vehicle stays painted on the
				// quayside until something else happens to dirty that tile. leave_tile() only
				// removes the object from the ground; it does not mark the old image dirty -
				// move_to() pairs the two calls for the same reason.
				v->mark_image_dirty( v->get_image(), 0 );
				// rail_vehicle_t::leave_tile() only unreserves when the vehicle is flagged as
				// the last one of the convoy; betrete_depot() sets it for exactly this reason.
				// Without it the block this convoy stands on stays reserved forever.
				v->set_last( true );
				v->leave_tile();
				if(  crossing_t *cr = gr->get_crossing()  ) {
					cr->release_crossing( v );
				}
			}
			v->set_flag( obj_t::not_on_map );
			// nothing must draw us while we are aboard; the image is rebuilt on disembarking
			v->set_image( IMG_EMPTY );
		}
		c = c->get_coupling_convoi();
	}

	// the route is meaningless while carried; it is recomputed when put ashore
	route.clear();
	set_next_coupling( route_t::INVALID_INDEX, 0 );
}


halthandle_t convoi_t::get_shipping_target_halt() const
{
	// the halt this convoy needs to reach is simply its next scheduled stop
	if(  schedule == NULL  ||  schedule->get_count() < 2  ||  anz_vehikel == 0  ) {
		return halthandle_t();
	}
	const waytype_t wt = front()->get_waytype();
	for(  uint8 i = 1;  i < schedule->get_count();  i++  ) {
		const uint8 idx = (schedule->get_current_stop() + i) % schedule->get_count();
		halthandle_t h = haltestelle_t::get_stoppable_halt( schedule->at(idx).pos, get_owner(), wt );
		if(  h.is_bound()  ) {
			return h;
		}
	}
	return halthandle_t();
}


bool convoi_t::can_deliver_shipped_to(halthandle_t dest) const
{
	if(  !dest.is_bound()  ||  schedule == NULL  ||  anz_vehikel == 0  ) {
		return false;
	}
	const waytype_t wt = front()->get_waytype();
	const uint8 count = schedule->get_count();
	const uint8 cur   = schedule->get_current_stop();
	const halthandle_t current_halt = haltestelle_t::get_stoppable_halt( schedule->at(cur).pos, get_owner(), wt );

	// Walk forward from the current stop and answer "does this trip actually deliver to dest".
	// This is the same reachability question the goods code asks in collect_reachable_halts(),
	// and it is answered the same way, because a carried convoy is subject to exactly the
	// conditions a crate of cargo is: it can only get off where the carrier unloads, it cannot
	// stay aboard past a stop that puts everything ashore, and a schedule that comes back to
	// where we are now has ended this trip.
	for(  uint8 i = 1;  i < count;  i++  ) {
		const uint8 idx = (cur + i) % count;
		const schedule_entry_t &e = schedule->at(idx);
		if(  e.is_pass_stop()  ) {
			// the carrier drives through without stopping
			continue;
		}
		const halthandle_t h = haltestelle_t::get_stoppable_halt( e.pos, get_owner(), wt );
		if(  !h.is_bound()  ) {
			// a waypoint or a depot entry, not a stop where anything can get off
			continue;
		}

		if(  h == dest  &&  !e.is_no_unload()  ) {
			// we stop there and we do put things ashore there: connected
			return true;
		}

		if(  !e.is_no_load()  &&  h == current_halt  ) {
			// S -> ... -> S -> G: we are back where the convoy would board before ever having
			// reached its destination, so this trip does not connect. Whatever happens on the
			// next lap is the next lap's business - riding round to it would mean sitting
			// aboard past the point where the convoy could just as well have waited ashore.
			return false;
		}

		if(  e.is_unload_all()  ) {
			// S -> c -> G with UNLOAD_ALL at c: everything is put ashore at c, so the ride
			// ends there and G is not reachable on this trip. Checked after the dest test, so
			// UNLOAD_ALL at the destination itself is fine - that is where we want off anyway.
			return false;
		}
	}
	return false;
}


bool convoi_t::has_shipping_capacity() const
{
	for(  uint8 i = 0;  i < anz_vehikel;  i++  ) {
		if(  goods_manager_t::is_shipping_goods( fahr[i]->get_cargo_type() )  ) {
			return true;
		}
	}
	return false;
}


bool convoi_t::board_carrier(convoihandle_t c, halthandle_t dest)
{
	if(  !dest.is_bound()  ||  !can_ship(c)  ) {
		return false;
	}

	// Going aboard is this convoy's departure from this stop, so its schedule has to advance
	// exactly as it would on a normal departure. Without this, the convoy would be put ashore
	// at the far end still pointing at the port it came from, and would promptly try to find a
	// land route back to it.
	//
	// Advance all the way to `dest` rather than by a single entry: get_shipping_target_halt()
	// skips waypoints and depot entries when it picks the destination, so a single advance()
	// could leave the convoy pointing at a waypoint it is now nowhere near. The bound on the
	// loop is the schedule length, so a destination that somehow cannot be reached leaves the
	// schedule untouched instead of spinning.
	{
		convoihandle_t k = c;
		while(  k.is_bound()  ) {
			schedule_t *s = k->get_schedule();
			if(  s != NULL  &&  !s->empty()  ) {
				const waytype_t kwt = k->front()->get_waytype();
				const uint8 start_stop = s->get_current_stop();
				for(  uint8 n = 0;  n < s->get_count();  n++  ) {
					s->advance();
					if(  haltestelle_t::get_stoppable_halt( s->get_current_entry().pos, k->get_owner(), kwt ) == dest  ) {
						break;
					}
					if(  s->get_current_stop() == start_stop  ) {
						// walked the whole schedule without finding it; leave it where it was
						break;
					}
				}
			}
			k = k->get_coupling_convoi();
		}
	}

	c->withdraw_from_map_for_shipping();

	// the whole chain rides; every convoy in it stops being driven
	convoihandle_t k = c;
	while(  k.is_bound()  ) {
		// the per-stop flags and the departure slot are already cleared above
		k->push_goods_waiting_time_if_needed();
		k->push_convoy_stopping_time();
		// the convoy is still on the map, so the halt is found from its position.
		k->release_departure_slot();
		k->unset_convoi_coupling_in_progress();
		k->loading_limit = 0;
		k->loading_waiting_time = 0;
		k->state = SHIPPED;
		k->wait_lock = 0;
		k->scheduled_departure_time = 0;
		k->unloading_done = false;
		k->uncouple_done = false;
		k->cease_coupling_due_to_length_over = false;
		k->waiting_for_departure_allowance_by_other_convoy = false;
		k->waiting_for_departure_make_another_convoy_depart = false;
		k->shipping_wait_since = 0;
		k->next_stop_index = 65535;
		k->next_coupling_index = route_t::INVALID_INDEX;
		k->reverse_coupling_done = false;
		k->set_coupling_done(false);
		k = k->get_coupling_convoi();
	}
	// but only the head holds the link to the carrier, exactly as only the head holds
	// the link to the parent in a coupled chain
	c->carrier_convoi      = self;
	// no drop-off halt is stored: c's schedule was just advanced to the destination entry,
	// and get_shipping_dest_halt() resolves that position freshly every time it is asked
	c->shipping_wait_since = 0;
	shipped_convois.append( c );
	recalc_shipping_images();
	// the carried convoys show up in our goods list and count towards our loading level
	freight_info_resort = true;
	calc_loading();
	// and they weigh on us from now on - calc_loading() sets recalc_data, this covers friction
	must_recalc_friction_weight();

	dbg->message("convoi_t::board_carrier()","%s took %s aboard, to be put ashore at %s",
		get_name(), c->get_name(), dest->get_name());
	return true;
}


convoi_t::disembark_result_t convoi_t::disembark_convoy(convoihandle_t c, halthandle_t halt)
{
	if(  !c.is_bound()  ||  !halt.is_bound()  ||  c->get_vehicle_count() == 0  ||  c->get_schedule() == NULL  ||  c->get_schedule()->empty()  ) {
		return DISEMBARK_INVALID;
	}
	const waytype_t wt = c->front()->get_waytype();

	// The convoy lands on the tile its schedule names and nowhere else, whatever else stands
	// there. get_stoppable_halt() checks the way of our waytype and the owner's access.
	grund_t *target = welt->lookup( c->get_schedule()->get_current_entry().pos );
	if(  target == NULL  ||  haltestelle_t::get_stoppable_halt( target->get_pos(), c->get_owner(), wt ) != halt  ) {
		return DISEMBARK_INVALID;
	}

	// The whole chain has to be placed at once: objlist_t is a uint8-indexed list capped at
	// 254 entries and obj_add() simply returns false when it is full - a caller that ignores
	// that (as convoi_t::start() does) leaves a vehicle belonging to no tile at all. A partial
	// placement cannot be undone, so count first and place only if everything fits.
	// A chain longer than MAX_DISEMBARK_VEHICLES could never fit, not even on an empty tile
	// (the way, the halt building and signals take a few slots), so cut it while it is still
	// aboard: the part behind the cut stays aboard as a convoy of its own and gets off once
	// there is room again.
	uint32 vehicle_count = 0;
	convoihandle_t k = c;
	while(  k.is_bound()  ) {
		if(  vehicle_count + k->get_vehicle_count() > MAX_DISEMBARK_VEHICLES  ) {
			if(  k == c  ) {
				// a single convoy too long for any tile: it can never be put ashore
				return DISEMBARK_INVALID;
			}
			convoihandle_t rest = k->get_parent_convoi()->uncouple_convoi( false );
			for(  convoihandle_t r = rest;  r.is_bound();  r = r->get_coupling_convoi()  ) {
				r->state = SHIPPED;
			}
			rest->carrier_convoi = self;
			rest->shipping_wait_since = 0;
			shipped_convois.append( rest );
			break;
		}
		vehicle_count += k->get_vehicle_count();
		k = k->get_coupling_convoi();
	}
	if(  (uint32)target->get_top() + vehicle_count > 254u  ) {
		// not enough room on the tile right now: stay aboard, the carrier waits for it
		return DISEMBARK_WAIT;
	}

	// Put every vehicle of the chain on the target tile, off-map for now. start() adds the
	// leading vehicle to the ground and vorfahren() spreads the rest out along the route,
	// which is exactly how a convoy leaves a depot.
	k = c;
	while(  k.is_bound()  ) {
		for(  uint8 i = 0;  i < k->anz_vehikel;  i++  ) {
			k->fahr[i]->set_pos( target->get_pos() );
			k->fahr[i]->set_flag( obj_t::not_on_map );
		}
		k = k->get_coupling_convoi();
	}

	// toll for the whole crossing, paid to the carrier; needs c's last_stop_pos, which is still the
	// port it boarded at, so it must happen before c books the revenue of this leg
	book_shipping_revenue( c, target->get_pos() );

	// detach from the carrier before starting, so nothing can observe a half-shipped convoy
	shipped_convois.remove( c );
	c->carrier_convoi      = convoihandle_t();
	c->shipping_wait_since = 0;
	// Remember who carried us until the revenue for this leg is booked. That happens at this
	// stop, one step later in hat_gehalten(), because calc_revenue() measures from
	// last_stop_pos - still the port we boarded at - so the whole leg's income is the
	// carrier's doing. Every convoy of the chain books its own revenue, so all of them need it.
	{
		convoihandle_t k2 = c;
		while(  k2.is_bound()  ) {
			k2->shipping_income_carrier = self;
			k2 = k2->get_coupling_convoi();
		}
	}

	// Bring the whole chain back onto the map. This does by hand what start() plus the depot
	// branch of vorfahren() do between them; start() cannot be used directly because it would
	// only place the leading vehicle and would overwrite home_depot, and the ROUTING_1 path it
	// leads to short-circuits straight into ziel_erreicht() when the convoy is already standing
	// on its scheduled tile - so vorfahren() would never run and the rest of the vehicles would
	// never reach a tile at all. Every vehicle goes onto the landing tile, exactly as a convoy
	// standing in a depot has all its vehicles on the depot tile; the next departure lays them
	// out along the real route through vorfahren()'s move_to().
	// initialise_journey() derives the facing from pos_next, i.e. from the second tile of the
	// route. With a one-tile route pos_next would keep whatever stale value it had before the
	// voyage and the convoy would end up facing nowhere - calc_image() would then give it no
	// image at all. So give it a real two-tile route pointing along the way it is standing on;
	// it is thrown away and recomputed by drive_to() on departure anyway.
	koord3d facing = target->get_pos();
	{
		// Point it the way it will drive off, i.e. at the neighbour closest to its next scheduled
		// stop. Simply taking the first connected neighbour leaves the convoy facing at random,
		// which is not only wrong to look at: a convoy waiting to be coupled with is matched on the
		// direction it faces, so a randomly turned one is either not found at all or found as a
		// head-on partner when a following convoy should have come up behind it.
		koord next_stop = koord::invalid;
		if(  c->get_schedule() != NULL  &&  !c->get_schedule()->empty()  ) {
			next_stop = c->get_schedule()->get_next_entry().pos.get_2d();
		}
		// prefer the directions it may actually drive off in; on a dead-end stop where signs
		// mask out every direction, fall back to the way itself so it still faces somewhere
		ribi_t::ribi way_ribi = target->get_weg_ribi( wt );
		if(  way_ribi == ribi_t::none  ) {
			way_ribi = target->get_weg_ribi_unmasked( wt );
		}
		uint32 best_dist = 0xFFFFFFFFu;
		for(  uint8 r = 0;  r < 4;  r++  ) {
			const ribi_t::ribi d = ribi_t::nesw[r];
			grund_t *to = NULL;
			if(  (way_ribi & d)  &&  target->get_neighbour( to, wt, d )  &&  to  ) {
				if(  next_stop == koord::invalid  ) {
					// no next stop to aim at: any connected neighbour will do
					facing = to->get_pos();
					break;
				}
				const uint32 dist = (uint32)koord_distance( to->get_pos().get_2d(), next_stop );
				if(  dist < best_dist  ) {
					best_dist = dist;
					facing = to->get_pos();
				}
			}
		}
	}

	k = c;
	while(  k.is_bound()  ) {
		k->access_route()->clear();
		k->access_route()->append( target->get_pos() );
		k->access_route()->append( facing );
		for(  uint8 i = 0;  i < k->anz_vehikel;  i++  ) {
			vehicle_t *v = k->fahr[i];
			v->set_leading( false );
			v->set_last( false );
			v->set_driven();
			v->clear_flag( obj_t::not_on_map );
			v->initialise_journey( 0, true );
			v->enter_tile( target );
			v->calc_image();
			v->mark_image_dirty( v->get_image(), 0 );
		}
		k = k->get_coupling_convoi();
	}
	// chain ends, the way couple_convoi() sets them: only the very first and very last
	// vehicle of the whole chain are leading/last
	c->front()->set_leading( true );
	c->find_most_child_convoi()->back()->set_last( true );

	// the coupled children ride on as children; only the head runs the arrival
	k = c->get_coupling_convoi();
	while(  k.is_bound()  ) {
		k->state = COUPLED;
		k = k->get_coupling_convoi();
	}

	c->steps_driven = -1;
	c->alte_richtung = ribi_t::none;
	c->state = ROUTING_1;
	if(  !welt->sync.is_contained( c.get_rep() )  ) {
		welt->sync.add( c.get_rep() );
	}
	c->must_recalc_min_top_speed();
	c->must_recalc_friction_weight();
	c->check_electrification();
	c->calc_loading();
	c->calc_speedbonus_kmh();

	// Arrive properly instead of just standing here: ziel_erreicht() books the arrival at the
	// halt, sets LOADING (and COUPLED_LOADING down the chain), stamps arrived_time and applies
	// the stop's flags. That is what makes the drop-off stop behave like any other stop - the
	// convoy loads and unloads here, and WAIT_FOR_COUPLING at this entry works, because
	// can_depart() then holds the convoy until a child couples.
	c->ziel_erreicht();

	recalc_shipping_images();
	freight_info_resort = true;
	calc_loading();
	// we just got lighter by everything that walked off
	must_recalc_friction_weight();
	c->freight_info_resort = true;

	dbg->message("convoi_t::disembark_convoy()","%s put %s ashore at %s (%s)",
		get_name(), c->get_name(), halt->get_name(), target->get_pos().get_str());
	return DISEMBARK_DONE;
}


void convoi_t::handle_shipping_at_halt(halthandle_t halt)
{
	if(  !halt.is_bound()  ||  schedule == NULL  ||  anz_vehikel == 0  ) {
		return;
	}

	// ---- 1. put ashore everyone who has arrived, and rescue anyone who never can ----
	// The same two goods flags that decide whether cargo may leave a convoy here decide it for
	// carried convoys: NO_UNLOAD means nothing gets off at this stop at all, UNLOAD_ALL means
	// everything does, destination or not.
	const schedule_entry_t &here = schedule->get_current_entry();
	const bool can_unload_here  = !here.is_no_unload();
	const bool unload_all_here  = here.is_unload_all()  ||  get_unload_all();

	for(  uint32 i = shipped_convois.get_count();  i-- != 0;  ) {
		convoihandle_t c = shipped_convois[i];
		if(  !c.is_bound()  ) {
			// the carried convoy was destroyed; the handle already told us so
			shipped_convois.remove_at( i );
			continue;
		}
		const halthandle_t dest = c->get_shipping_dest_halt();

		// ---- arrived: this is the stop it wanted, and we may put things ashore here ----
		bool no_landing_tile = false;
		if(  can_unload_here  &&  dest.is_bound()  &&  dest == halt  ) {
			// disembark_convoy() removes it from shipped_convois on success
			const disembark_result_t result = disembark_convoy( c, halt );
			if(  result != DISEMBARK_INVALID  ) {
				// done, or waiting for room on its tile - is_waiting_for_disembark() then
				// keeps us here until it is off
				continue;
			}
			// its scheduled tile cannot take it: put it in a depot below
			no_landing_tile = true;
		}

		// ---- still on its way? ----
		// The drop-off point is derived from the convoy's own schedule position, so this test
		// notices everything that can go wrong mid-voyage: an UNLOAD_ALL inserted here or
		// anywhere before the destination, the carrier's schedule (or its line's) edited so it
		// no longer calls there, or the stop itself rebuilt or demolished.
		if(  !no_landing_tile  &&  !unload_all_here  &&  dest.is_bound()  &&  can_deliver_shipped_to( dest )  ) {
			continue;
		}

		// ---- it can no longer reach its destination dock: put it in a depot ----
		// Deliberately a depot rather than the nearest quayside. Being set down at a dock that
		// is not on its schedule leaves the convoy stranded there, still pointing at a stop it
		// cannot reach, and usually with no route out at all - which looks like the convoy
		// broke. In a depot the player gets it back whole and can re-route or re-sell it.
		if(  c->teleport_to_nearest_depot( false )  ) {
			shipped_convois.remove_at( i );
			c->carrier_convoi      = convoihandle_t();
			c->shipping_wait_since = 0;
			dbg->warning("convoi_t::handle_shipping_at_halt()",
				"%s can no longer deliver %s to its stop - sent it to a depot", get_name(), c->get_name());
			cbuffer_t buf;
			if(  no_landing_tile  ) {
				buf.printf( translator::translate("%s was sent to a depot: its scheduled tile at %s cannot be used."), c->get_name(), halt->get_name() );
			}
			else {
				buf.printf( translator::translate("%s was sent to a depot: %s can no longer reach its transfer stop."), c->get_name(), get_name() );
			}
			welt->get_message()->add_message( buf, halt->get_basis_pos(), message_t::warnings, PLAYER_FLAG|c->get_owner()->get_player_nr(), IMG_EMPTY );
			continue;
		}

		// No depot of its waytype exists at all. Setting it down is a poor outcome, but it beats
		// destroying it - so try that before giving up. Still only on its scheduled tile, which
		// works when that tile belongs to this halt.
		const disembark_result_t result = can_unload_here ? disembark_convoy( c, halt ) : DISEMBARK_INVALID;
		if(  result == DISEMBARK_DONE  ) {
			cbuffer_t buf;
			buf.printf( translator::translate("%s was put ashore at %s: it can no longer reach its transfer stop and there is no depot for it."), c->get_name(), halt->get_name() );
			welt->get_message()->add_message( buf, halt->get_basis_pos(), message_t::warnings, PLAYER_FLAG|c->get_owner()->get_player_nr(), IMG_EMPTY );
			continue;
		}
		if(  result == DISEMBARK_WAIT  ) {
			// its tile has no room right now: keep it aboard and try again
			continue;
		}

		// Nowhere to put it and no depot to take it: a convoy that is on no tile and in no
		// depot cannot exist, so this is the one case where it has to go.
		shipped_convois.remove_at( i );
		c->carrier_convoi = convoihandle_t();
		cbuffer_t buf;
		buf.printf( translator::translate("%s was lost: no depot could be found for it."), c->get_name() );
		welt->get_message()->add_message( buf, halt->get_basis_pos(), message_t::warnings, PLAYER_FLAG|c->get_owner()->get_player_nr(), IMG_EMPTY );
		c->destroy();
	}

	// ---- 2. take new convoys aboard ----
	// No dedicated flag: having shipping capacity is what makes a convoy a carrier, and its
	// schedule already says where it goes. NO_LOAD on this entry doubles as "do not pick up
	// convoys here", which gives per-stop control through a flag the player can already see.
	if(  !has_shipping_capacity()  ||  schedule->get_current_entry().is_no_load()  ||  get_no_load()  ) {
		return;
	}
	if(  unload_all_here  ) {
		// everything is being put ashore here, so taking anything on board would be undone in
		// the same breath
		return;
	}

	// Snapshot the halt's convoy list: boarding takes convoys off the map and therefore
	// mutates it. The vector order is stable across clients, which keeps the choice of who
	// boards first deterministic - a requirement in network games.
	vector_tpl<convoihandle_t> candidates;
	FOR(vector_tpl<convoihandle_t>, const c, halt->get_loading_convois()) {
		candidates.append( c );
	}

	// Every rejection below is reported at debug level, because from the outside a convoy that
	// simply never boards gives the player nothing to go on. Only convoys that actually asked
	// to be shipped (START_SHIPPED) are reported, so this stays quiet in normal play.
	uint32 asked_to_be_shipped = 0;

	FOR(vector_tpl<convoihandle_t>, const c, candidates) {
		if(  !c.is_bound()  ||  c == self  ) {
			continue;
		}
		if(  c->get_schedule() == NULL  ||  !c->get_schedule()->get_current_entry().is_start_shipped()  ) {
			continue;
		}
		asked_to_be_shipped++;

		if(  c->is_coupled()  ) {
			dbg->message("convoi_t::handle_shipping_at_halt()",
				"%s: not taking %s aboard - it is a coupled child, only the head of a chain boards",
				get_name(), c->get_name());
			continue;
		}
		if(  !can_ship( c )  ) {
			const waytype_t cwt = c->front()->get_waytype();
			dbg->message("convoi_t::handle_shipping_at_halt()",
				"%s: cannot take %s aboard - waytype %d, shipping good %s, my capacity %u, already in use %u (its own length is %u; a convoy boards while ANY space is left, so a full deck is the usual reason)",
				get_name(), c->get_name(), (int)cwt,
				goods_manager_t::get_shipping_goods(cwt) ? goods_manager_t::get_shipping_goods(cwt)->get_name() : "<none in this pakset>",
				get_shipping_capacity(cwt), get_shipping_load(cwt), c->get_shipping_length());
			continue;
		}
		if(  c->get_state() == EDIT_SCHEDULE  ||  c->get_state() == SUSPENSION_LOADING  ) {
			// the player is editing its schedule, or it is suspended at this stop
			dbg->message("convoi_t::handle_shipping_at_halt()",
				"%s: not taking %s aboard - its schedule is being edited or it is suspended",
				get_name(), c->get_name());
			continue;
		}
		if(  c->shipping_wait_since == 0  ) {
			// It has not run try_start_shipping() at this stop yet, i.e. it has not finished
			// its own stop handling (unloading/loading its goods) and registered as waiting.
			dbg->message("convoi_t::handle_shipping_at_halt()",
				"%s: not taking %s aboard yet - it has not started waiting for a carrier",
				get_name(), c->get_name());
			continue;
		}
		const halthandle_t dest = c->get_shipping_target_halt();
		if(  !dest.is_bound()  ) {
			dbg->message("convoi_t::handle_shipping_at_halt()",
				"%s: cannot take %s aboard - its next schedule entry is not a stop it can use",
				get_name(), c->get_name());
			continue;
		}
		if(  dest == halt  ) {
			dbg->message("convoi_t::handle_shipping_at_halt()",
				"%s: not taking %s aboard - its next stop is this same halt",
				get_name(), c->get_name());
			continue;
		}
		// Only take it if this trip really delivers it: we stop at dest, we unload there, and
		// we get there without an UNLOAD_ALL stop or a return to this halt in between.
		if(  !can_deliver_shipped_to( dest )  ) {
			dbg->message("convoi_t::handle_shipping_at_halt()",
				"%s: cannot take %s aboard - this trip does not deliver it to '%s' (not called at, no_unload there, or unload_all/return to here first)",
				get_name(), c->get_name(), dest->get_name());
			continue;
		}
		board_carrier( c, dest );
	}

	if(  asked_to_be_shipped == 0  ) {
		// The commonest setup mistake by far: the dock and the land station are two separate
		// halts, so the waiting convoy is queued at a different haltestelle_t than the one the
		// carrier is loading at, and the carrier simply never sees it.
		dbg->message("convoi_t::handle_shipping_at_halt()",
			"%s: no convoy at '%s' is waiting to be shipped (%u convoys loading here). If a convoy is waiting nearby, check that the dock and its station are ONE joined halt.",
			get_name(), halt->get_name(), (unsigned)candidates.get_count());
	}
}


bool convoi_t::is_waiting_for_disembark(halthandle_t halt) const
{
	// handle_shipping_at_halt() puts ashore or sends to a depot everything that has to leave
	// at this stop, so whatever is still aboard with this stop as destination is waiting for
	// room on its tile. Carriers can be anywhere in the chain.
	for(  convoihandle_t k = self;  k.is_bound();  k = k->get_coupling_convoi()  ) {
		if(  k->get_schedule() == NULL  ||  k->get_schedule()->get_current_entry().is_no_unload()  ) {
			continue;
		}
		FOR(vector_tpl<convoihandle_t>, const c, k->shipped_convois) {
			if(  c.is_bound()  &&  c->get_shipping_dest_halt() == halt  ) {
				return true;
			}
		}
	}
	return false;
}


bool convoi_t::is_waiting_for_carrier() const
{
	if(  schedule == NULL  ||  is_shipped()  ||  is_coupled()  ) {
		return false;
	}
	return schedule->get_current_entry().is_start_shipped();
}


bool convoi_t::try_start_shipping(halthandle_t halt)
{
	// The waiting side only keeps book; the actual boarding is driven by the carrier in
	// handle_shipping_at_halt(), because the carrier is the one that knows its capacity
	// and its remaining schedule.
	if(  !halt.is_bound()  ||  !is_waiting_for_carrier()  ) {
		return false;
	}

	if(  shipping_wait_since == 0  ) {
		// 0 means "not waiting" (handle_shipping_at_halt() only boards convoys that got here),
		// so never store 0 even if the world clock happens to read 0
		shipping_wait_since = max( welt->get_ticks(), 1u );
		// logged once per wait, so the player can confirm the flag really took effect and see
		// which halt and which waytype a carrier has to serve to pick this convoy up
		const halthandle_t dest = get_shipping_target_halt();
		const waytype_t wt = front()->get_waytype();
		dbg->message("convoi_t::try_start_shipping()",
			"%s is waiting at '%s' to be shipped to '%s' (waytype %d, shipping good %s)",
			get_name(), halt->get_name(),
			dest.is_bound() ? dest->get_name() : "<next stop is not a usable halt>",
			(int)wt,
			goods_manager_t::get_shipping_goods(wt) ? goods_manager_t::get_shipping_goods(wt)->get_name() : "<none in this pakset>");
		return true;
	}

	// A convoy that waits for a carrier must not use wait_for_time or a loading timeout: if
	// no carrier comes it has, almost always, no route to its next stop either, so departing
	// would only strand it somewhere else. But it must not hang silently forever, so after
	// two months report it through the usual "convoy has a problem" channel. The state is
	// deliberately left alone - it keeps waiting, and boards as soon as a carrier turns up.
	const sint32 two_months = (sint32)(welt->ticks_per_world_month * 2);
	const sint32 waited = subtract_ticks( welt->get_ticks(), shipping_wait_since );
	if(  waited > two_months  ) {
		owner->report_vehicle_problem( self, koord3d::invalid );
		// report once per two-month window rather than every step
		shipping_wait_since = max( welt->get_ticks(), 1u );
	}
	return true;
}


bool convoi_t::teleport_to_nearest_depot(bool announce)
{
	// Deliberately no route search. send_to_depot_immediately() route-searches from get_pos()
	// for every candidate depot, which can never succeed for a land convoy sitting aboard a
	// ship in mid-ocean: it would always report "Home depot not found" and change nothing.
	if(  anz_vehikel == 0  ) {
		return false;
	}
	const waytype_t wt = front()->get_desc()->get_waytype();

	// Split the chain where the owner or the waytype changes: every part goes to a depot of
	// its own owner, instead of the whole chain being refused (and then destroyed).
	// Done before a depot is chosen for us, and even if none is found below: the others must
	// not share our fate. The chain is off the map, so no reservation is handed over.
	for(  convoihandle_t k = self;  k.is_bound()  &&  k->get_coupling_convoi().is_bound();  k = k->get_coupling_convoi()  ) {
		convoihandle_t next = k->get_coupling_convoi();
		if(  next->anz_vehikel == 0  ||  next->get_owner() != k->get_owner()  ||  next->front()->get_waytype() != k->front()->get_waytype()  ) {
			// uncouple_convoi() resets k->coupling_convoi and rest->parent_convoi
			convoihandle_t rest = k->uncouple_convoi( false );
			dbg->message( "convoi_t::teleport_to_nearest_depot()", "%s uncoupled from %s: it goes to a depot of its own owner",
				rest->get_name(), k->get_name() );
			// its own owner's nearest depot; this comes back here for it, so it is split again
			// where needed. Must not be left alone when that fails: it would be on no tile and
			// in no depot - send_offmap_chain_to_depots() handles that case.
			if(  !rest->teleport_to_nearest_depot( announce )  ) {
				send_offmap_chain_to_depots( rest );
			}
			break;
		}
	}

	convoihandle_t c;

	depot_t *best = NULL;
	uint32 best_dist = 0xFFFFFFFFu;
	const koord ref = get_pos().get_2d();
	// get_depot_list() has a stable order, and the strict < keeps the first of any tie, so
	// every client picks the same depot
	FOR(slist_tpl<depot_t*>, const dep, depot_t::get_depot_list()) {
		if(  !dep->can_accept_waytype( wt )  ||  dep->get_owner() != get_owner()  ) {
			continue;
		}
		const uint32 dist = koord_distance( dep->get_pos().get_2d(), ref );
		if(  dist < best_dist  ) {
			best_dist = dist;
			best = dep;
		}
	}
	if(  best == NULL  ) {
		return false;
	}

	// betrete_depot() files the vehicles away from wherever they stand, so move them to the
	// depot tile first. They are already flagged not_on_map, so its leave_tile() calls are
	// no-ops and nothing on the map is disturbed.
	c = self;
	while(  c.is_bound()  ) {
		for(  uint8 i = 0;  i < c->anz_vehikel;  i++  ) {
			c->fahr[i]->set_pos( best->get_pos() );
			c->fahr[i]->set_flag( obj_t::not_on_map );
		}
		c->route.clear();
		c = c->get_coupling_convoi();
	}
	state = ROUTING_1;
	betrete_depot( best, false );

	// callers that explain the reason themselves pass announce=false, so the player gets one
	// informative message instead of this generic one on top of it
	if(  announce  ) {
		cbuffer_t buf;
		buf.printf( translator::translate("%s has entered a depot."), get_name() );
		welt->get_message()->add_message( buf, best->get_pos().get_2d(), message_t::warnings, PLAYER_FLAG|get_owner()->get_player_nr(), IMG_EMPTY );
	}
	return true;
}


void convoi_t::disembark_all_forced()
{
	while(  !shipped_convois.empty()  ) {
		convoihandle_t c = shipped_convois[0];
		shipped_convois.remove_at( 0 );
		if(  !c.is_bound()  ) {
			continue;
		}
		c->carrier_convoi      = convoihandle_t();
		c->shipping_wait_since = 0;

		send_offmap_chain_to_depots( c );
	}
}


void convoi_t::send_offmap_chain_to_depots(convoihandle_t c)
{
	while(  c.is_bound()  ) {
		// teleport_to_nearest_depot() unchains (and sends here again) whatever its depot cannot take
		if(  c->teleport_to_nearest_depot()  ) {
			return;
		}
		// Its owner has no depot for it. A convoy that is on no tile and in no depot cannot
		// exist, so this is the one place where destroying a convoy is the only option left -
		// but only this one: its children may belong to someone who does have a depot.
		const convoihandle_t next = c->uncouple_convoi( false );
		cbuffer_t buf;
		buf.printf( translator::translate("%s was lost: no depot could be found for it."), c->get_name() );
		welt->get_message()->add_message( buf, koord::invalid, message_t::warnings, PLAYER_FLAG|c->get_owner()->get_player_nr(), IMG_EMPTY );
		c->destroy();
		c = next;
	}
}


sint64 convoi_t::get_shipping_running_cost(const goods_desc_t *g) const
{
	if(  g == NULL  ) {
		return 0;
	}
	sint64 cost = 0;
	for(  uint8 i = 0;  i < anz_vehikel;  i++  ) {
		if(  fahr[i]->get_cargo_type() == g  ) {
			// vehicle_desc_t::get_running_cost() is positive, unlike base_sum_running_costs
			cost += (sint64)fahr[i]->get_desc()->get_running_cost();
		}
	}
	return cost;
}


bool convoi_t::is_shipping_vehicle_loaded(const vehicle_t *v) const
{
	const goods_desc_t *g = v->get_cargo_type();
	if(  !goods_manager_t::is_shipping_goods( g )  ) {
		return false;
	}
	const uint32 load = get_shipping_load_for_goods( g );
	if(  load == 0  ) {
		return false;
	}
	// The deck fills from the front, so this car is only drawn loaded once every car ahead of
	// it offering the same shipping space is full. Without this every car of a long ferry
	// would show its loaded image the moment a single short convoy came aboard.
	uint32 before = 0;
	for(  uint8 i = 0;  i < anz_vehikel;  i++  ) {
		if(  fahr[i] == v  ) {
			return load > before;
		}
		if(  fahr[i]->get_cargo_type() == g  ) {
			before += fahr[i]->get_cargo_max();
		}
	}
	return false;
}


void convoi_t::recalc_shipping_images()
{
	// A carrier holds no real cargo for the convoys it carries, so calc_image() has to be
	// told to look again - see vehicle_t::calc_image(), which asks is_shipping_vehicle_loaded().
	for(  uint8 i = 0;  i < anz_vehikel;  i++  ) {
		if(  goods_manager_t::is_shipping_goods( fahr[i]->get_cargo_type() )  ) {
			fahr[i]->mark_image_dirty( fahr[i]->get_image(), 0 );
			fahr[i]->calc_image();
		}
	}
}


void convoi_t::book_shipping_toll()
{
	if(  shipped_convois.empty()  ) {
		return;
	}
	// Shipping has its own percentage: a ferry crossing is priced differently from running
	// over someone else's track. It defaults to way_toll_runningcost_percentage, so a pakset
	// or a save that never sets it behaves exactly as before.
	const sint64 pct = (sint64)welt->get_settings().get_toll_shipping_percentage();
	if(  pct == 0  ) {
		return;
	}
	const waytype_t carrier_wt = get_schedule()->get_waytype();
	FOR(vector_tpl<convoihandle_t>, const c, shipped_convois) {
		// no toll between a player's own convoys, exactly as a player pays no toll on their
		// own ways
		if(  !c.is_bound()  ||  c->get_owner() == get_owner()  ||  c->get_schedule() == NULL  ) {
			continue;
		}
		// The base is the running cost of just the vehicles that provide the space this convoy
		// rides in - NOT base_sum_running_costs, which is the whole convoy including the hold,
		// the engines and everything else. A ship that is mostly cargo hold with one small car
		// deck must charge for the car deck, and a carrier with both a road deck and a rail
		// deck charges each waytype from its own deck.
		// The carrier's cost is the right base rather than the passenger's, because a carried
		// convoy has its engine off: what the deck costs to move is what the ride costs.
		const goods_desc_t *g = goods_manager_t::get_shipping_goods( c->front()->get_waytype() );
		const sint64 base = get_shipping_running_cost( g );
		if(  base <= 0  ) {
			continue;
		}
		// get_running_cost() is positive, unlike base_sum_running_costs which is accumulated
		// by subtraction - so no negation here, unlike the way toll in add_running_cost()
		const sint64 toll = (base * pct) / 100l;
		const sint64 toll_convoy = toll * (sint64)c->get_length() / 16l;
		if(  toll_convoy==0  ) {
			continue;
		}
		get_owner()->book_toll_received( toll_convoy, carrier_wt );
		c->get_owner()->book_toll_paid( -toll_convoy, c->get_schedule()->get_waytype() );
		// booked against the carried convoy, so the cost shows up on the convoy that incurred
		// it - and only against the chain head, which is what shipped_convois holds
		c->book( -toll_convoy, CONVOI_WAYTOLL );
		c->book( -toll_convoy, CONVOI_PROFIT );
		book( toll_convoy, CONVOI_WAYTOLL );
		book( toll_convoy, CONVOI_PROFIT );
	}
}


void convoi_t::book_shipping_revenue(convoihandle_t c, koord3d landing)
{
	if(  !c.is_bound()  ||  c->get_vehicle_count() == 0  ||  anz_vehikel == 0  ||  get_schedule() == NULL  ) {
		return;
	}
	// no toll between a player's own convoys
	if(  c->get_owner() == get_owner()  ) {
		return;
	}
	// schedule waytypes, because front()->get_waytype() reports track_wt for trams
	const waytype_t carrier_wt = get_schedule()->get_waytype();
	const waytype_t shipped_wt = c->get_schedule() ? c->get_schedule()->get_waytype() : c->front()->get_waytype();
	const sint64 value = welt->get_settings().get_shipping_revenue( shipped_wt, carrier_wt );
	if(  value <= 0  ) {
		return;
	}
	// priced like freight: per tile between the port of boarding and the landing, and per tile
	// of deck the whole carried chain takes up
	const sint64 dist = koord_distance( c->front()->last_stop_pos, landing );
	const sint64 revenue = value * dist * (sint64)c->get_shipping_length() / CARUNITS_PER_TILE;
	if(  revenue <= 0  ) {
		return;
	}
	// Booked as way toll, exactly like book_shipping_toll(): the riding convoy's owner pays the
	// carrier's owner.
	get_owner()->book_toll_received( revenue, carrier_wt );
	c->get_owner()->book_toll_paid( -revenue, shipped_wt );
	// against the chain head, as with the shipping toll
	c->book( -revenue, CONVOI_WAYTOLL );
	c->book( -revenue, CONVOI_PROFIT );
	book( revenue, CONVOI_WAYTOLL );
	book( revenue, CONVOI_PROFIT );
}


sint64 convoi_t::deduct_shipping_income_share(sint64 revenue, const vehicle_t *v)
{
	// Convoy shipping: the leg just settled was ridden aboard a carrier - calc_revenue()
	// measures from last_stop_pos, which is still the port we boarded at, so the whole of this
	// leg's income was earned by the carrier moving us. Hand the carrier its configured share.
	if(  !shipping_income_carrier.is_bound()  ||  revenue == 0  ) {
		return revenue;
	}
	const sint64 pct = (sint64)welt->get_settings().get_shipping_income_percentage();
	if(  pct <= 0  ) {
		return revenue;
	}
	const sint64 share = revenue * pct / 100l;
	if(  share == 0  ) {
		return revenue;
	}
	convoi_t *carrier = shipping_income_carrier.get_rep();
	if(  carrier == NULL  ||  carrier->get_vehicle_count() == 0  ||  carrier->get_schedule() == NULL  ) {
		return revenue;
	}
	// booked under the carrier's own waytype, so a ferry's earnings show up in the water
	// column rather than in the column of whatever it happened to be carrying
	carrier->get_owner()->book_revenue( share, carrier->front()->get_pos().get_2d(),
		carrier->get_schedule()->get_waytype(), v->get_cargo_type()->get_index() );
	carrier->book( share, CONVOI_REVENUE );
	carrier->book( share, CONVOI_PROFIT );
	carrier->jahresgewinn += share;
	return revenue - share;
}
