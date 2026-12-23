/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef SIMCONVOI_H
#define SIMCONVOI_H


#include <utility>

#include "simtypes.h"
#include "simunits.h"
#include "simcolor.h"
#include "linehandle_t.h"
#include "dataobj/schedule_entry.h"

#include "ifc/sync_steppable.h"

#include "dataobj/route.h"
#include "vehicle/overtaker.h"
#include "tpl/array_tpl.h"
#include "tpl/minivec_tpl.h"
#include "tpl/inthashtable_tpl.h"
#include "tpl/vector_tpl.h"

#include "convoihandle_t.h"
#include "halthandle_t.h"

#define MAX_MONTHS               12 // Max history

class weg_t;
class depot_t;
class karte_ptr_t;
class player_t;
class vehicle_t;
class vehicle_desc_t;
class schedule_t;
class cbuffer_t;
class signal_t;
class goods_desc_t;

// A struct to represent the directly reachable halts
struct convoi_reachable_halt_t {
	halthandle_t halt;

	// The estimated time to reach the halt from the current stop
	uint32 journey_time;

	convoi_reachable_halt_t(halthandle_t h, uint32 t): halt(h), journey_time(t) {}
	convoi_reachable_halt_t(): halt(halthandle_t()), journey_time(0) {}
};

/**
 * Base class for all vehicle consists. Convoys can be referenced by handles, see halthandle_t.
 */
class convoi_t : public sync_steppable, public overtaker_t
{
public:
	enum {
		CONVOI_CAPACITY = 0,       // the amount of ware that could be transported, theoretically
		CONVOI_TRANSPORTED_GOODS,  // the amount of ware that has been transported
		CONVOI_REVENUE,            // the income this CONVOI generated
		CONVOI_OPERATIONS,         // the cost of operations this CONVOI generated
		CONVOI_PROFIT,             // total profit of this convoi
		CONVOI_DISTANCE,           // total distance traveled this month
		CONVOI_MAXSPEED,           // average max. possible speed
		CONVOI_WAYTOLL,			   // waytoll
		CONVOI_TONKILO,			   // the amount of transported ware integrated by transported distance.
		CONVOI_DISTANCE_METERS,       // total distance traveled this month, in meters (CONVOI_DISTANCE * settings_t::tile_length)
		MAX_CONVOI_COST            // Total number of cost items
	};

	/** Constants */
	enum { default_vehicle_length = 4 };

	enum states {
		INITIAL,
		EDIT_SCHEDULE,
		ROUTING_1,
		DUMMY4,
		DUMMY5,
		NO_ROUTE,
		DRIVING,
		LOADING,
		WAITING_FOR_CLEARANCE,
		WAITING_FOR_CLEARANCE_ONE_MONTH,
		CAN_START,
		CAN_START_ONE_MONTH,
		SELF_DESTRUCT,
		WAITING_FOR_CLEARANCE_TWO_MONTHS,
		CAN_START_TWO_MONTHS,
		LEAVING_DEPOT,
		ENTERING_DEPOT,
		COUPLED,
		COUPLED_LOADING,
		WAITING_FOR_LEAVING_DEPOT,
		SUSPENSION,
		SUSPENSION_LOADING,
		// The convoy is aboard another convoy (see "convoy shipping" below). It is not on the
		// map, holds no way reservation and is not sync-stepped.
		// NOTE: SHIPPED must stay the last real state. Several places compare states ordinally
		// (e.g. `state > EDIT_SCHEDULE`, `state >= LEAVING_DEPOT`); those sites explicitly
		// exclude SHIPPED, and appending here keeps `is_waiting()`'s range check correct.
		SHIPPED,
		MAX_STATES
	};

private:
	/* The data is laid out such that the most important variables for sync_step and step are
	 * concentrated at the beginning of the structure.
	 * All computations are for 64bit builds.
	 *
	 * We start with a 24 bytes header from virtual tables and data of overtaker_t :(
	 */

	/**
	 * The convoi is not processed every sync step for various actions
	 * (like waiting before signals, loading etc.) Such action will only
	 * continue after a waiting time larger than wait_lock
	 */
	sint32 wait_lock;

	states state;
	// 32 bytes (state is int is 4 byte)

	/**
	* holds id of line with pending update
	* -1 if no pending update
	*/
	linehandle_t line_update_pending;

	uint16 recalc_data_front  : 1; ///< true, when front vehicle has to recalculate braking
	uint16 recalc_data        : 1; ///< true, when convoy has to recalculate weights and speed limits
	uint16 recalc_speed_limit : 1; ///< true, when convoy has to recalculate speed limits
	bool recalc_min_top_speed : 1; ///< true, when convoy has to recalculate min_top_speed and is_electric
	bool recalc_friction_weight  : 1; ///< true, when vehicle has to recalculate the friction weight

	uint16 previous_delta_v   :12; /// 12 bit! // Stores the previous delta_v value; otherwise these digits are lost during calculation and vehicle do not accelerate
	// 36 bytes
	/**
	 * Overall performance with Gear.
	 * Used in movement calculations.
	 */
	sint32 sum_gear_and_power;
	sint32 sum_gear_and_power_electric;

	/*
	* use electric or not
	* YOU MUST UPDATE THIS FLAG WHEN CALCULATE ROUTE!!!!!
	*/
	bool use_electric;

	// 40 bytes
	/**
	 * sum_weight: unloaded weight of all vehicles
	 * sum_gesamtweight: total weight of all vehicles
	 * Not stored, but calculated from individual weights
	 * when loading/driving.
	 */
	sint64 sum_gesamtweight;
	sint64 sum_friction_weight; // valid only when the convoy is the parent.
	// 56 bytes
	sint32 akt_speed_soll;    // target speed
	sint32 akt_speed;         // current speed
	// 64 bytes

	/**
	 * this give the index of the next signal or the end of the route
	 * convois will slow down before it, if this is not a waypoint or the cannot pass
	 * The slowdown is done by the vehicle routines
	 */
	uint16 next_stop_index;

	sint32 speed_limit;
	// needed for speed control/calculation
	sint32 brake_speed_soll;    // brake target speed
	/**
	 * Lowest top speed of all vehicles. Doesn't get saved, but calculated
	 * from the vehicles data
	 */
	sint32 min_top_speed;

	sint32 sp_soll;           // steps to go
	sint32 max_record_speed; // current convois fastest speed ever

	// things for the world record
	koord record_pos;

	/* Number of steps the current convoi did already
	 * (only needed for leaving/entering depot)
	 */
	sint16 steps_driven;
	/**
	 * The vehicles of this convoi
	 *
	 */
	array_tpl<vehicle_t*> fahr;
	/**
	 * Number of vehicles in this convoi.
	 */
	// TODO number of vehicles is stored in array_tpl too!
	uint8 anz_vehikel;

	uint32 next_wolke; // time to next smoke

	/**
	 * Route of this convoi - a sequence of coordinates. Actually
	 * the path of the first vehicle
	 */
	route_t route;

	/**
	 * assigned line
	 */
	linehandle_t line;

	/**
	* All vehicle-schedule pointers point here
	*/
	schedule_t *schedule;

	koord3d schedule_target;

	/**
	* loading_level was minimum_loading before. Actual percentage loaded for loadable vehicles (station length!).
	* needed as int, since used by the gui
	*/
	sint32 loading_level;

	/**
	* At which loading level is the train allowed to start? 0 during driving.
	* needed as int, since used by the gui
	*/
	sint32 loading_limit;

	/**
	 * The stopping time for waiting minimum_loading.
	 * return: ticks value
	 */
	uint32 loading_waiting_time;

	/*
	 * a list of all catg_index, which can be transported by this convoy.
	 */
	vector_tpl<uint16> goods_catg_index;

	/**
	* Convoi owner
	*/
	player_t *owner;

	/**
	* a convoy that goes together with this convoy.
	* @author THLeaderH
	*/
	convoihandle_t coupling_convoi;

	// Go/no-go decisions of this convoy's demand-based skip sections (see
	// decide_section()). One entry per section [start, end] of this convoy's own
	// schedule (inclusive, may wrap around the end of the schedule).
	// A locked decision is fixed: it is taken when the convoy departs from the stop
	// before the section (lock_upcoming_section_decision()), or at the first query once
	// the convoy's current stop lies in the section, and kept until the convoy next
	// stops at a halt outside the section (hat_gehalten()). An unlocked decision is
	// provisional and valid only within the world step it was computed in.
	// Not saved: always safe to recompute from schedule and cargo.
	struct section_decision_t {
		uint8 start;
		uint8 end;
		bool demand;
		bool locked;
		sint32 step;
		section_decision_t() : start(0), end(0), demand(true), locked(false), step(-1) {}
		section_decision_t(uint8 s, uint8 e, bool d, bool l, sint32 st) : start(s), end(e), demand(d), locked(l), step(st) {}
	};
	mutable vector_tpl<section_decision_t> section_decisions;
	// True while section_has_demand() is running for decide_section(). Guards against
	// the re-entry via has_own_demand_at_entry() -> calc_reachable_halts().
	mutable bool section_evaluating;

	/**
	* a convoy that pulls me.
	*/
	convoihandle_t parent_convoi;

	/**
	* Convoy shipping: the convoys this convoy currently carries aboard.
	* Only the most-parent convoy of each coupled chain is listed here; the rest of a
	* chain is reached through coupling_convoi, exactly as betrete_depot() does.
	* Only a most-parent convoy ever carries; a coupled child never does.
	*/
	vector_tpl<convoihandle_t> shipped_convois;

	/**
	* Convoy shipping: the convoy that carries me, if I am SHIPPED.
	* Only set on the most-parent convoy of a shipped chain.
	*/
	convoihandle_t carrier_convoi;

	/**
	* Convoy shipping: the convoy that just carried me, kept only until the revenue for that
	* leg has been settled. Revenue is booked at the stop AFTER disembarking (calc_revenue()
	* measures from last_stop_pos, which is still the port we boarded at), so the carrier has
	* to stay reachable that long to be paid its share. Cleared as soon as the split is done.
	*/
	convoihandle_t shipping_income_carrier;

	/// pay `carrier`'s share of a shipped leg's revenue and return what is left for us
	sint64 deduct_shipping_income_share(sint64 revenue, const vehicle_t *v);

	/**
	* Convoy shipping: ticks at which this convoy began waiting for a carrier, so that a
	* convoy nobody ever comes to fetch can eventually be reported instead of hanging forever.
	*/
	uint32 shipping_wait_since;

	/**
	* a convoy that is coupling now.
	*/
	convoihandle_t convoi_coupling_in_progress;
	/**
	* delete currently coupling convoi information
	*/
	void delete_convoi_coupling_in_progress() {convoi_coupling_in_progress=convoihandle_t();}

	/**
	* Current map
	*/
	static karte_ptr_t welt;

	/**
	* the convoi is being withdrawn from service
	*/
	bool withdraw;

	/**
	* nothing will be loaded onto this convoi
	*/
	bool no_load;

	/**
	* get off all goods at the next stop
	* this flag should be reset when get off all goods.
	*/
	bool unload_all;

	/**
	* uncouple at this stop
	*/
	bool uncouple_done;

	/**
	* the convoi caches its freight info; it is only recalculation after loading or resorting
	*/
	bool freight_info_resort;

	// true, if at least one vehicle of a convoi is obsolete
	bool has_obsolete;

	// true, if there is at least one engine that requires catenary
	bool is_electric;
	// true, if it can not run without catenary
	bool need_electric;

	/**
	* the convoi caches its freight info; it is only recalculation after loading or resorting
	*/
	uint8 freight_info_order;

	/*
	 * caches the running costs
	 */
	sint64 base_sum_running_costs;
	sint64 sum_fixed_costs;

	/**
	* Overall performance.
	* Not used in movement code.
	*/
	uint32 sum_power;

	/// sum_weight: unloaded weight of all vehicles
	sint64 sum_weight;

	/**
	 * this give the index until which the route has been reserved. It is used for
	 * restoring reservations after loading a game.
	 */
	uint16 next_reservation_index;

	/**
	 * This holds coordinates reserved by this convoy.
	 * Used when reservation is triggered by longblocksignal.
	 * @author THLeaderH
	 * from v55_5, we add/remove tiles by front vehicle!
	 */
	vector_tpl<koord3d> reserved_tiles;

	/*
	 * these give the index and steps of the coupling point.
	 * Convois do the coupling process when reaching this index.
	 * @author THLeaderH
	 */
	uint16 next_coupling_index;
	uint8 next_coupling_steps;

	bool coupling_done;

	/**
	 * True while this convoy is blocked at its current stop, waiting for
	 * another convoy (of the schedule entry's allow_depart_line) to grant
	 * it departure allowance.
	 */
	bool waiting_for_departure_allowance_by_other_convoy;

	bool waiting_for_departure_make_another_convoy_depart;

	/**
	 * Time when convoi arrived at the current stop
	 * Used to calculate when it should depart due to the 'month wait time'
	 */
	uint32 arrived_time;

	/**
	 * Time when convoi departs the current stop
	 * 0 means departure slot is not reserved.
	 */
	uint32 scheduled_departure_time;
	uint32 scheduled_coupling_delay_tolerance;

	uint32 time_last_arrived;

	/**
	 *The flag whether this convoi is requested to change lane by the convoi behind this.
	 *@author teamhimeH
	 */
	bool requested_change_lane;

	/**
	* accumulated profit over a year
	*/
	sint64 jahresgewinn;

	/* the odometer */
	sint64 total_distance_traveled;

	uint32 distance_since_last_stop; // number of tiles entered since last stop
	uint32 sum_speed_limit; // sum of the speed limits encountered since the last stop

	sint32 speedbonus_kmh; // speed used for speedbonus calculation in km/h
	sint32 maxspeed_average_count; // just a simple count to average for statistics


	ribi_t::ribi alte_richtung;

	uint8 speed_magnification;
	uint8 acceleration_magnification;

	bool in_delay_recovery;

	bool signal_check_in_step_request;

	/**
	 * struct holds new financial history for convoi
	 */
	sint64 financial_history[MAX_MONTHS][MAX_CONVOI_COST];

	/**
	 * the koordinate of the home depot of this convoi
	 * the last depot visited is considered being the home depot
	 */
	koord3d home_depot;

	/**
	 * Name of the convoi.
	 * @see set_name
	 */
	uint8 name_offset;
	char name_and_id[128];

	bool reversed; // true when the vehicles are in the reversed order.
	bool reversing_needed;// Whether this convoy's vehicles will be arranged in reverse order.
	bool reversing_coupling_needed;// Whether these convoys coupling reversing is needed or not. Only using waypoint!
	bool reverse_coupling_done;// avoid reverse coupling loop in same stop
	bool reversing_lane_hold;// lane was deliberately forced by a physical reversal in vorfahren(); protects it from the CAN_START/WAITING_FOR_CLEARANCE stale-lane safety reset until the next tile is entered.

	bool unloading_done;//unload once in stop

	/**
	 * The temporary speed limit for this convoy.
	 * For example, as limited by a speed limit sign.
	 * This value is set from schedule_entry_t, and can be edited from convoy detail window by user anytime.
	 */
	uint16 max_speed_kmh_of_convoi;

	/**
	 * The limitation of balance speed
	 * This speed limit define the limited power of convoys
	 * The actual power is the minimum of gear_and_power of desc vs. the value calculated by this speed limit.
	 */
	uint16 max_balance_speed_convoi;

	/**
	 * invalid convoy: invalid coupling condition, etc..
	 * if set "allow invalid convoy" in depot, it can be.
	 * no load/ no engine.
	 */
	bool invalid_convoy;

	/**
	 *  driving without reservation
	 *  for train (track, monorail_track,...)
	 *  if reach the signal or stop, this flag reset
	 */
	bool drive_without_reservation;

	/**
	* Initialize all variables with default values.
	* Each constructor must call this method first!
	*/
	void init(player_t *player);

	/**
	* Calculate route from Start to Target Coordinate
	*/
	bool drive_to();


	/**
	* a helper function for can_go_alte_richtung() and vorfahren()
	* Inserts the positions where the convoys are to the route.
	*/
	bool insert_route_convoy_on();
	koord3d const find_tiles_convoy_on(convoihandle_t const inspecting, const grund_t* g, ribi_t::ribi next_dir);
	koord3d const search_next_convoy_tile(convoihandle_t inspecting, const grund_t* g, ribi_t::ribi back_dir, uint8 depth, koord3d* buf, uint8& n, const vector_tpl<koord3d>* searched_tiles = NULL);
	bool insert_route_to_draw_diagonal();
	// alte_richtung of coupled convoy is set by the head convoy.
	void set_alte_richtung(ribi_t::ribi r) { alte_richtung = r; }

	// reserve route until next_reservation_index
	void reserve_route();

	/**
	* Mark first and last vehicle.
	*/
	void set_erstes_letztes();

	// returns the index of the vehikel at position length (16=1 tile)
	uint16 get_vehicle_at_length(uint32) const;

	// returns the total vehicle number of the coupling convoys.
	uint16 get_total_vehicle_count() const;

	/**
	* calculate income for last hop
	* only used for entering depot or recalculating routes when a schedule window is opened
	*/
	void calc_gewinn();

	/**
	* Recalculates loading level and limit.
	* While driving loading_limit will be set to 0.
	*/
	void calc_loading();

	/* Calculates (and sets) akt_speed
	 * needed for driving, entering and leaving a depot)
	 */
	void calc_acceleration(uint32 delta_t);

	/**
	* initialize the financial history
	*/
	void init_financial_history();

	/**
	* unset line -> remove cnv from line
	*/
	void unset_line();

	// matches two halts; if the pos is not identical, maybe the halt still is
	bool matches_halt( const koord3d pos1, const koord3d pos2 );

	/**
	 * Register the convoy with the stops in the schedule
	 */
	void register_stops();

	/**
	 * Unregister the convoy from the stops in the schedule
	 */
	void unregister_stops();

	/**
	 * Calculates and set sum_friction_weight considering the coupling convoys.
	 * recalc_friction_weight is reset by this function.
	 */
	void calc_sum_friction_weight();

	uint32 move_to(uint16 start_index);

	vector_tpl<std::pair< uint16, uint16> > crossing_reservation_index;

	/**
	 * the route index of the point to quit yielding lane
	 * == -1 means this convoi isn't yielding.
	 * @author teamhimeH
	 */
	sint32 yielding_quit_index;

	// 0: not fixed, -1: fixed to traffic lane, 1: fixed to passing lane
	sint8 lane_affinity;
	uint32 lane_affinity_end_index;

	// true, if this vehicle will cross lane and block other vehicles.
	bool next_cross_lane;
	// When this convoy requested lane crossing...
	uint32 request_cross_ticks;

	struct fetched_fresh_goods_t {
		uint32 amount;
		uint32 arrived_time;

		fetched_fresh_goods_t(uint32 a, uint32 t): amount(a), arrived_time(t) {}
		fetched_fresh_goods_t(): amount(0), arrived_time(0) {}
	};

	// The goods fetched with haltestelle_t::fetch_loadable_fresh_goods at the stopping halt.
	// Used for calculating the average goods waiting time at the halt.
	// Valid only when journey time based goods routing is enabled and the convoy is in the loading status.
	vector_tpl<fetched_fresh_goods_t> fetched_fresh_goods;

	// A sub routine of hat_gehalten()
	// Returns the amount of the loaded goods
	uint16 fetch_goods_and_load(vehicle_t* vehicle, const halthandle_t halt, const vector_tpl<halthandle_t> destination_halts, uint32 requested_amount);

	// A sub routine of hat_gehalten()
	// Pushes the weighed average goods waiting time to the schedule
	// when the journey time based goods routing is enabled.
	void push_goods_waiting_time_if_needed();

	/// A sub routine of hat_gehalten()
	/// Pushes the convoy stopping time at the current halt to the schedule
	void push_convoy_stopping_time();

	void reverse_vehicles_at_halt_if_needed();
	void reverse_vehicles();

	// Reverse the order of the coupling/coupled convois
	void reverse_convoy_coupling();
	
	// a helper function for convoi_t::vorfahren(), check reserved_tiles
	void clear_reserved_tile_if_not_matching_route();

	// a helper function for convoi_t::vorfahren(), check the convoy run same direction, CALL BEFORE RESET THE POSITION.
	bool go_same_direction_check_for_middle_convoys(const route_t* const &r) const;

	// total length is enough than this length->coupling cancel
	bool cease_coupling_due_to_length_over;

public:
	bool is_reversed() const { return reversed; }
	void set_reversed(bool yesno) { reversed = yesno; }
	bool is_reversing_needed() const { return reversing_needed; }
	void set_reversing_needed(bool yesno) { reversing_needed = yesno; }
	bool is_reversing_lane_hold() const { return reversing_lane_hold; }
	void set_reversing_lane_hold(bool yesno) { reversing_lane_hold = yesno; }
	// number of tiles a road convoy has to stay on the lane it was forced onto by a physical
	// reversal: its own length plus one, so the lane-change safety check in
	// road_vehicle_t::enter_tile() runs once the whole convoy has cleared the tile it departed from.
	sint8 calc_reversing_lane_tiles() const;

	// Coupled convoys are one physical vehicle chain, but the lane (tiles_overtaking) is stored per
	// convoy and only the leading convoy ever decides it - the front vehicles of the children are
	// not 'leading', so none of the lane logic runs for them. Hand the leading convoy's lane down,
	// so the children are drawn on, and treated as being on, the same lane.
	void broadcast_lane_to_coupling_convois();
	// Reorder the vehicle array
	// Can be executed even with a vehicle array that does not belong to convoy for UI
	
	void reverse_vehicles_on_user_request();

	bool is_cease_coupling_due_to_length_over() const { return cease_coupling_due_to_length_over; }

	/**
	* Convoi haelt an Haltestelle und setzt quote fuer Fracht
	*/
	void hat_gehalten(halthandle_t halt, uint32 halt_length_in_vehicle_steps);

	const route_t* get_route() const { return &route; }
	route_t* access_route() { return &route; }

	const koord3d get_schedule_target() const { return schedule_target; }
	void set_schedule_target( koord3d t ) { schedule_target = t; }

	/**
	* get line
	*/
	linehandle_t get_line() const {return line;}

	/* true, if electrification needed for this convoi */
	bool needs_electrification() const { return need_electric; }
	bool is_electrification() const {return is_electric;}
	void check_electrification();
	void set_use_electric(bool y);
	bool get_use_electric() const {return use_electric;}

	/**
	* set line
	*/
	void set_line(linehandle_t );

	// updates a line schedule and tries to find the best next station to go
	void check_pending_updates();

	// true if this is a waypoint
	bool is_waypoint( schedule_entry_t ) const;

	/* changes the state of a convoi via tool_t; mandatory for networkmode!
	 * for list of commands and parameter see tool_t::tool_change_convoi_t
	 */
	void call_convoi_tool( const char function, const char *extra ) const;

	/**
	 * set state: only use by tool_t::tool_change_convoi_t
	 */
	void set_state( uint16 new_state ) { assert(new_state<MAX_STATES); state = (states)new_state; }

	/**
	* get state
	*/
	int get_state() const { return state; }

	/**
	* true if in waiting state (maybe also due to starting)
	*/
	bool is_waiting() { return (state>=WAITING_FOR_CLEARANCE  &&  state<=CAN_START_TWO_MONTHS)  &&  state!=SELF_DESTRUCT; }

	/**
	* reset state to no error message
	*/
	void reset_waiting() { state=WAITING_FOR_CLEARANCE; }

	/**
	* suspension
	*/
	bool is_suspended() const { return state==SUSPENSION || state==SUSPENSION_LOADING; }
	void set_suspension( bool y );

	/**
	* The handle for ourselves. In Anlehnung an 'this' aber mit
	* allen checks beim Zugriff.
	*/
	convoihandle_t self;

	/**
	 * The profit in this year
	 */
	const sint64 & get_jahresgewinn() const {return jahresgewinn;}

	const sint64 & get_total_distance_traveled() const { return total_distance_traveled; }

	/**
	 * @return the total monthly fix cost for all vehicles in convoi
	 */
	sint64 get_fixed_cost() const { return -sum_fixed_costs; }

	/**
	 * returns the total running cost for all vehicles in convoi,
	 * scaled by the running cost multiplier setting (see add_running_cost())
	 * -- unlike vehicle_desc_t::get_running_cost(), which is the unscaled base value
	 */
	sint32 get_running_cost_scaled() const;

	/**
	 * returns the total new purchase cost for all vehicles in convoy
	 */
	sint64 get_purchase_cost() const;

	/**
	* Constructor for loading from file,
	*/
	convoi_t(loadsave_t *file);

	convoi_t(player_t* player);

	virtual ~convoi_t();

	/**
	* Load or save this convoi data
	*/
	void rdwr(loadsave_t *file);

	/**
	 * method to load/save convoihandle_t
	 */
	static void rdwr_convoihandle_t(loadsave_t *file, convoihandle_t &cnv);

	void finish_rd( const uint8 loaded_OTRP_version );

	/**
	 * Repair inconsistent coupling links of a freshly loaded game.
	 * Must be called after all convoys are read by rdwr(), but before the convoys in depots are
	 * filed away (betrete_depot()) and before finish_rd(), i.e. while the states are still the
	 * saved ones. Every convoy must exist in exactly one place: a convoy in a depot (INITIAL) may
	 * only be coupled with convoys in the same depot, and a convoy on the map may only pull a
	 * COUPLED/COUPLED_LOADING child. A child is pulled by at most one parent and chains never loop.
	 * Broken links are cut, and orphaned COUPLED children are made independent again.
	 */
	static void repair_coupling_links_after_load( const vector_tpl<convoi_t*> &loaded );

	/**
	 * Detach this convoy from the convoy that pulls it, without changing our state.
	 * The tiles our cars stand on are released from the chain head's reservation.
	 * Used to repair a child that has to leave its chain (selling a broken child).
	 */
	void cut_from_parent_convoi();

	void rotate90( const sint16 y_size );

	/**
	* Called if a vehicle enters a depot
	*/
	void betrete_depot(depot_t *dep, bool is_loading = false);

	/**
	* Return the internal name of the convois
	* @return Name of the convois
	*/
	const char *get_internal_name() const {return name_and_id+name_offset;}

	/**
	* Allows editing ...
	* @return Name of the Convois
	*/
	char *access_internal_name() {return name_and_id+name_offset;}

	/**
	* Return the name of the convois
	* @return Name of the convois
	*/
	const char *get_name() const {return name_and_id;}

	/**
	* Sets the name. Copies name into this->name and translates it.
	*/
	void set_name(const char *name, bool with_new_id = true);

	/**
	 * Return the position of the convois.
	 * @return Position of the convois
	 */
	koord3d get_pos() const;

	/**
	 * @return current speed, this might be different from topspeed
	 *         actual currently set speed.
	 */
	const sint32& get_akt_speed() const { return akt_speed; }

	/*
	 * When this convoy is coupled, akt_speed is set by the head convoy.
	 * @author THLeaderH
	 */
	void set_akt_speed(sint32 s) { akt_speed = s;}

	/**
	 * @return total power of this convoi
	 */
	const uint32 & get_sum_power() const {return sum_power;}
	const sint32 get_sum_gear_and_power() const {return invalid_convoy?0:(use_electric? sum_gear_and_power: sum_gear_and_power-sum_gear_and_power_electric);}
	const sint32 & get_min_top_speed() const {return min_top_speed;}
	const sint32 & get_speed_limit() const {return speed_limit;}

	void set_speed_limit(sint32 s) { speed_limit = s;}
	void set_min_top_speed(sint32 t) {min_top_speed = t;}

	/**
	 * Check sum power of this and the child convoys
	 */
	uint32 get_total_sum_power() const;

	// calculate min_top_speed taking coupling convoys into account. This does not broadcast min_top_speed for the coupling convoys.
	sint32 calc_min_top_speed();

	/// @returns weight of the convoy's vehicles (excluding freight)
	const sint64 & get_sum_weight() const {return sum_weight;}

	/// @returns weight of convoy including freight
	const sint64 & get_sum_gesamtweight() const {return sum_gesamtweight;}

	/// @returns theoretical max speed of a convoy with given @p total_power and @p total_weight
	static sint32 calc_max_speed(uint64 total_power, uint64 total_weight, sint32 speed_limit);

	uint32 get_length() const;
	uint32 get_entire_convoy_length() const;

	/**
	 * @return length of convoi in the correct units for movement
	 */
	uint32 get_length_in_steps() const { return get_length() * VEHICLE_STEPS_PER_CARUNIT; }

	/**
	 * Add the costs for travelling one tile
	 */
	void add_running_cost( const weg_t *weg );

	bool is_users_at_next_stop() const;

	/**
	 * Wagonload-style single-destination loading (freight only - see below): returns
	 * the halt this convoy is currently committed to carrying freight for, derived from
	 * the freight it already has aboard (the destination of the first non-passenger,
	 * non-mail ware packet found in any vehicle), or an unbound handle if it currently
	 * carries no freight. A convoy with no freight aboard is free to commit to any
	 * freight destination; one already carrying freight may only load more freight
	 * bound for this same halt, until it unloads all of it and carries none again.
	 * Passengers and mail are deliberately ignored here, so a bus or train stays free
	 * to carry riders bound for many different stops at once, exactly as before this
	 * feature existed. There is deliberately no separate stored "committed destination"
	 * field: the freight itself is always the single source of truth, so this needs no
	 * savegame state of its own.
	 */
	halthandle_t get_committed_destination() const;

	/**
	 * Returns true if this convoy itself wants to stop at the entry with the given index
	 * of its own schedule: always for an entry outside any demand-based skip section,
	 * otherwise the go/no-go decision of the enclosing section (see decide_section()).
	 * Does not consider coupled convoys; see chain_wants_stop_at_offset() for that.
	 */
	bool would_stop_at_entry(uint8 index) const;

	/**
	 * Returns the go/no-go decision of this convoy's section [start, end]: a locked
	 * decision if there is one, else a provisional one of this world step, else it is
	 * computed with section_has_demand(). With lock, the decision is fixed until the
	 * convoy next stops outside the section.
	 */
	bool decide_section(uint8 start, uint8 end, bool lock) const;

	/**
	 * Called on departure while still loading: fixes the decision of the section that
	 * contains the next non-waypoint entry, if any, so that it is taken at the stop just
	 * before the section (where has_demand_at_halt_before_section() applies). Decided
	 * afresh with the cargo loaded here, unless the decision is already locked.
	 */
	void lock_upcoming_section_decision() const;

	/**
	 * Forgets the go/no-go decisions of the sections the current stop is no longer part
	 * of, so they are decided afresh when next asked. Called when the convoy stops
	 * (hat_gehalten()) and when it skips on (next_stop_button_pressed()).
	 */
	void forget_left_section_decisions() const;

	/**
	 * Returns true if the coupled convoy chain this convoy belongs to stops at the entry
	 * `offset` entries after the current one. Coupled convoys advance their (possibly
	 * different) schedules together, so each one looks at its own entry at that offset.
	 * The chain stops if any convoy wants to: its entry is a waypoint, is outside any of
	 * its skip sections, or its section has demand. It skips the entry only if every
	 * convoy has a skip section without demand there.
	 */
	bool chain_wants_stop_at_offset(uint16 offset) const;

	/**
	 * Same as chain_wants_stop_at_offset(), for the entry with the given index of this
	 * convoy's own schedule.
	 */
	bool chain_would_stop_at_entry(uint8 index) const;

	/**
	 * Returns the next schedule entry the coupled convoy chain will actually stop at
	 * (see chain_wants_stop_at_offset()), from the current schedule position. Also
	 * mirrors schedule_t::get_next_entry()'s handling of the dummy last entry of a
	 * schedule with a valid next_line. Used for coupling rendezvous matching, which must
	 * agree with what drive_to() will actually do.
	 */
	schedule_entry_t get_next_real_stop_entry() const;

	/**
	 * Same as get_next_real_stop_entry(), but scanning forward from the entry
	 * `from_offset` entries after the current one.
	 */
	schedule_entry_t get_real_stop_entry_after_offset(uint16 from_offset) const;

	/**
	 * Returns true if any entry in the schedule range [start, end] (inclusive, may wrap
	 * around the end of the schedule) has demand for this convoy: cargo already aboard
	 * bound for that entry's halt, cargo waiting there that this convoy could load and
	 * carry on, or cargo waiting at the stop just before the section bound for it (see
	 * has_demand_at_halt_before_section(), only while loading there). Used to decide whether to enter a whole demand-based skip
	 * section at once (see would_stop_at_entry()).
	 */
	bool section_has_demand(uint8 start, uint8 end) const;

	/**
	 * Returns true if this convoy has its own reason to stop at the given schedule
	 * entry (onboard cargo bound for its halt, or loadable cargo waiting there
	 * reachable by this convoy). This is the same check is_users_at_next_stop() used to
	 * run only against the current entry; section_has_demand() runs it against every
	 * member of a section instead.
	 */
	bool has_own_demand_at_entry(uint8 index) const;

	/**
	 * Returns true if this convoy is loading at the last real stop before the section
	 * [start, end] and would load cargo there bound (next hop) for a halt inside the
	 * section. That cargo can only be loaded if the convoy stops in the section, so it
	 * counts as section demand.
	 */
	bool has_demand_at_halt_before_section(uint8 start, uint8 end) const;

	/**
	 * Calculates, per goods category, the halts (next hops) this convoy loads cargo for
	 * at the given halt, as hat_gehalten() does (reachable halts from the schedule entry
	 * from_index, which must be the given halt's entry, or from the current stop if
	 * negative; time based routing and wagonload single destination applied).
	 */
	void calc_loading_destination_halts(halthandle_t halt, inthashtable_tpl<uint16, vector_tpl<halthandle_t>>& destination_halts, sint16 from_index = -1) const;

	/**
	 * moving the vehicles of a convoi and acceleration/deceleration
	 * all other stuff => convoi_t::step()
	 */
	sync_result sync_step(uint32 delta_t) OVERRIDE;

	/**
	 * All things like route search or loading, that may take a little
	 */
	void step();

	/**
	 * Check if this convoy needs threaded processing
	 * @return true if threaded_step() should be called
	 */
	bool needs_threaded_step() const;

	/**
	 * Multithreaded version of some operations from step()
	 * This is called after all convoys have completed their regular step()
	 */
	void threaded_step();

	/**
	* sets a new convoi in route
	*/
	void start();

	void ziel_erreicht(); ///< Called, when the first vehicle reaches the target

	/**
	* When a vehicle has detected a problem
	* force calculate a new route
	*/
	void suche_neue_route();

	/**
	 * remove all track reservations (trains only)
	 */
	void unreserve_route();

	/**
	* Wait until vehicle 0 reports free route
	* will be called during a hop_check, if the road/track is blocked
	*/
	void warten_bis_weg_frei(sint32 restart_speed);

	/**
	* @return Vehicle count
	*/
	uint8 get_vehicle_count() const { return anz_vehikel; }

	/**
	 * @return Vehicle at position i
	 */
	vehicle_t* get_vehikel(uint16 i) const { return fahr[i]; }

	vehicle_t* front() const { return fahr[0]; }

	vehicle_t* back() const { return fahr[anz_vehikel - 1]; }

	/**
	* Adds a vehicle at the start or end of the convoi.
	*/
	bool add_vehikel(vehicle_t *v, bool infront = false);

	/**
	* Removes vehicles at position i
	*/
	vehicle_t * remove_vehikel_bei(unsigned short i);

	const vector_tpl<uint16> &get_goods_catg_index() const { return goods_catg_index; }

	// recalculates the good transported by this convoy and (in case of changes) will start schedule recalculation
	void recalc_catg_index();

	/**
	* Sets a schedule
	*/
	bool set_schedule(schedule_t *f);

	schedule_t* get_schedule() const { return schedule; }

	/**
	* Creates a new schedule if there isn't one already.
	*/
	schedule_t * create_schedule();

	// remove wrong freight when schedule changes etc.
	void check_freight();

	/**
	* @return Owner of this convoi
	*/
	player_t * get_owner() const { return owner; }

	/**
	* Opens an information window
	* @see simwin
	*/
	void open_info_window();

	/**
	* @param[out] buf a description string for the object, der z.B. in einem
	* Beobachtungsfenster angezeigt wird.
	* @see simwin
	*/
	void info(cbuffer_t & buf) const;

	/**
	* @param[out] buf Filled with freight description
	*/
	void get_freight_info(cbuffer_t & buf);
	void set_sortby(uint8 order);
	uint8 get_sortby() const { return freight_info_order; }

	/**
	* Opens the schedule window
	* @see simwin
	*/
	void open_schedule_window( bool show );

	/**
	* pruefe ob Beschraenkungen fuer alle Fahrzeuge erfuellt sind
	*/
	bool pruefe_alle();

	/**
	* Control loading and unloading
	*/
	void laden();

	/**
	* Setup vehicles before starting to move
	*/
	void vorfahren();

	/**
	* Calculate the total value of the convoi as the sum of all vehicle values.
	*/
	sint64 calc_restwert() const;

	/**
	* Check if this convoi has entered a depot.
	*/
	bool in_depot() const { return state == INITIAL; }

	/**
	 * invalid convoy: invalid coupling condition
	 */
	bool is_invalid_convoy() const { return invalid_convoy; }
	void set_invalid_convoy(bool y) { invalid_convoy = y; }

	/**
	 *  driving without reservation: for track
	 */
	bool is_drive_without_reservation() const {return drive_without_reservation;}
	void set_drive_without_reservation(bool y=false) { drive_without_reservation=y; }

	/**
	* loading_level was minimum_loading before. Actual percentage loaded of loadable
	* vehicles.
	*/
	const sint32 &get_loading_level() const { return loading_level; }
	sint32 get_capacity_left() const;
	sint32 get_max_loading() const;

	/**
	 * total weight (kg) of the freight loaded in this convoy's vehicles
	 */
	uint32 get_freight_weight() const;

	/**
	 * true when the max_freight_weight of the current schedule entry is set and no more
	 * freight can be loaded without exceeding it. Treated as fully loaded for minimum_loading.
	 */
	bool is_freight_weight_full() const;

	/**
	* At which loading level is the train allowed to start? 0 during driving.
	*/
	const sint32 &get_loading_limit() const { return loading_limit; }

	/**
	* waiting time for loading level
	*/
	const uint32 &get_loading_waiting_time() const { return loading_waiting_time; }

	bool is_loading() const { return state==LOADING  ||  state==COUPLED_LOADING  ||  state==SUSPENSION_LOADING; }

	/**
	* Schedule convois for self destruction. Will be executed
	* upon next sync step
	*/
	void self_destruct();

	/**
	* Helper method to remove convois from the map that cannot
	* removed normally (i.e. by sending to a depot) anymore.
	* This is a workaround for bugs in the game.
	*/
	void destroy();

	/**
	* Debug info to stderr
	*/
	void dump() const;

	/**
	* book a certain amount into the convois financial history
	* is called from vehicle during un/load
	*/
	void book(sint64 amount, int cost_type);

	/**
	* return a pointer to the financial history
	*/
	sint64* get_finance_history() { return *financial_history; }

	/**
	* return a specified element from the financial history
	*/
	sint64 get_finance_history(int month, int cost_type) const { return financial_history[month][cost_type]; }
	void set_finance_history(int month, int cost_type, sint64 value) { financial_history[month][cost_type] = value; }
	sint64 get_stat_converted(int month, int cost_type) const;

	/**
	* only purpose currently is to roll financial history
	*/
	void new_month();

	/**
	 * Method for yearly action
	 */
	void new_year();

	void set_update_line(linehandle_t l) { line_update_pending = l; }

	void set_home_depot(koord3d hd) { home_depot = hd; }

	koord3d get_home_depot() { return home_depot; }

	const char* get_home_depot_name();

	/**
	 * Sends convoi to nearest depot.
	 * Has to be called synchronously on all clients in networkmode!
	 * @returns success message
	 */
	const char* send_to_depot(bool local);	
	/**
	* Sends convoi to nearest depot immediately.
	* Has to be called synchronously on all clients in networkmode!
	* @returns success message
	*/
	const char* send_to_depot_immediately(bool local);

	/**
	 * Sends convoi to a user-specified depot (by route or immediately).
	 * @param depot_pos position of the target depot
	 * @param immediate true = teleport (betrete_depot), false = route via schedule
	 */
	const char* send_to_specific_depot(koord3d depot_pos, bool immediate, bool local);

	/**
	 * this give the index of the next signal or the end of the route
	 * convois will slow down before it, if this is not a waypoint or the cannot pass
	 * The slowdown is done by the vehicle routines
	 */
	uint16 get_next_stop_index() const {return next_stop_index;}
	void set_next_stop_index(uint16 n);

	/* including this route_index, the route was reserved the last time
	 * currently only used for tracks
	 */
	uint16 &get_next_reservation_index() { return next_reservation_index; }
	void set_next_reservation_index(uint16 n);

	/* these functions modify only reserved_tiles.
	 * reservation of tiles has to be done separately.
	 * @author THLeaderH
	 */
	void unreserve_pos(koord3d pos) { reserved_tiles.remove(pos); }
	void reserve_pos(koord3d pos) {reserved_tiles.append(pos); }
	bool is_reservation_empty() const { return reserved_tiles.empty(); }
	vector_tpl<koord3d>& get_reserved_tiles() { return reserved_tiles; }

	/**
	 * The corner set (see route_t::get_corner_set()) of reserved_tiles[index]: reserved tiles
	 * are held in route order, so the neighbouring entries give the bits this convoy occupies
	 * there. Pass it to grund_t::get_weg(waytype, dir) so the reservation is looked up on the
	 * leg actually reserved when two same-waytype disjoint diagonal legs share that tile.
	 */
	ribi_t::ribi get_reserved_tiles_corner_set(uint32 index) const;

	/// heading with which the reserved tile at @p index is entered (see schiene_t::reserve())
	ribi_t::ribi get_reserved_tiles_travel_dir(uint32 index) const;

	void clear_reserved_tiles();
	/**
	 * the index and steps of the coupling point.
	 * Convois do the coupling process when reaching this index.
	 * @author THLeaderH
	 */
	uint16 get_next_coupling_index() const {return next_coupling_index;}
	uint8 get_next_coupling_steps() const {return next_coupling_steps;}
	void set_next_coupling(uint16 n, uint8 m) { next_coupling_index = n; next_reservation_index = n; next_coupling_steps = m; }

	convoihandle_t get_coupling_convoi() const {return coupling_convoi;}
	void set_coupling_convoi(convoihandle_t c) {coupling_convoi = c;}

	/* the current state of the convoi */
	PIXVAL get_status_color() const;

	// returns tiles needed for this convoi
	uint16 get_tile_length(bool entire_convoy = false) const;

	bool has_obsolete_vehicles() const { return has_obsolete; }

	bool get_withdraw() const { return withdraw; }

	void set_withdraw(bool new_withdraw);

	bool get_no_load() const { return no_load; }

	void set_no_load(bool new_no_load) { no_load = new_no_load; }

	bool get_unload_all() const { return unload_all; }

	void set_unload_all(bool new_unload_all) { unload_all = new_unload_all; }

	void must_recalc_data() { recalc_data = true; }
	void must_recalc_data_front() { recalc_data_front = true; }
	void must_recalc_speed_limit() { recalc_speed_limit = true; }
	bool get_recalc_speed_limit() const { return recalc_speed_limit; }
	void must_recalc_min_top_speed() { recalc_min_top_speed = true; }
	void reset_recalc_min_top_speed() { recalc_min_top_speed = false; }
	bool get_recalc_min_top_speed() const { return recalc_min_top_speed; }
	void must_recalc_friction_weight() { recalc_friction_weight = true; }
	void reset_recalc_friction_weight() { recalc_friction_weight = false; }
	bool get_recalc_friction_weight() const { return recalc_friction_weight; }

	// calculates the speed used for the speedbonus base, and the max achievable speed at current power/weight for overtakers
	void calc_speedbonus_kmh();
	sint32 get_speedbonus_kmh() const;

	// just a guess of the speed
	uint32 get_average_kmh() const;

	/**
	 * Rough estimate (in ticks == ms) of the travel time for a route driven by @p cnv.
	 * - route_tiles == NULL: the remaining tiles of the convoy's current route
	 *   (used by the halt departure board); @p add_stop_time is ignored.
	 * - route_tiles != NULL: the given tiles (koord3d::invalid entries are leg
	 *   separators and skipped). When @p add_stop_time is set, an estimated dwell
	 *   time is added for every halt the route passes through - the longest
	 *   loading time among the convoy's vehicles, or a default when unknown.
	 */
	static uint32 calc_ticks_until_arrival( convoihandle_t cnv, const vector_tpl<koord3d> *route_tiles = NULL, bool add_stop_time = false );

	// Overtaking for convois
	virtual bool can_overtake(overtaker_t *other_overtaker, sint32 other_speed, sint16 steps_other) OVERRIDE;

	// passing_lane_stop_only_mode: may this convoy pull onto the passing lane in order to come to a
	// stand beside the standing convoy in front of it? Grants the lane (set_tiles_overtaking) if so.
	bool can_stop_on_passing_lane(sint32 other_speed, sint16 steps_other);

	/*
	 * Functions related to requested_change_lane
	 * @author teamhimeH
	 */
	bool is_requested_change_lane() const { return requested_change_lane; }
	void set_requested_change_lane(bool x) { requested_change_lane = x; }
	void yield_lane_space();
	sint32 get_yielding_quit_index() const { return yielding_quit_index; }
	void quit_yielding_lane() { yielding_quit_index = -1; must_recalc_speed_limit(); }

	/*
	 * Functions related to lane fixing
	 * @author teamhimeH
	 */
	bool calc_lane_affinity(uint8 lane_affinity_sign); // If true, lane fixing started.
	uint32 get_lane_affinity_end_index() const { return lane_affinity_end_index; }
	sint8 get_lane_affinity() const { return lane_affinity; }
	void reset_lane_affinity() { lane_affinity = 0; }

	bool get_next_cross_lane();
	void set_next_cross_lane(bool);

	virtual void refresh(sint8,sint8) OVERRIDE;

	void request_signal_check_in_step() {signal_check_in_step_request = true;}
	void set_signal_check_in_step_request_invalid() { signal_check_in_step_request = false; };
	const bool is_signal_check_in_step_needed() {return signal_check_in_step_request;}

	void calc_crossing_reservation();
	vector_tpl<std::pair< uint16, uint16> > get_crossing_reservation_index() const { return crossing_reservation_index; }
	void remove_crossing_reservation_at(uint16 idx) { crossing_reservation_index.remove_at(idx); }

	// Couple with given convoy
	bool couple_convoi(convoihandle_t coupled);

	/**
	 * Re-anchor route_index of every vehicle of this convoy and of all convoys coupled
	 * behind it, against the route each of those convoys holds. A coupled child keeps
	 * its own copy of the route but is driven by its parent, so its vehicles' route_index
	 * can run arbitrarily far past its route (vehicle_t::hop() has no upper bound there).
	 * Coupling and uncoupling hand those indices to a different convoy, so they have to
	 * be made meaningful again at both boundaries.
	 */
	void reanchor_chain_route_indices();
	convoihandle_t uncouple_convoi(  bool need_reservation_update = true  );

	bool is_coupled() const { return state==COUPLED  ||  state==COUPLED_LOADING; }
	bool is_waiting_for_coupling() const;
	// true if self or any coupling child is currently blocked waiting for departure allowance by another convoy.
	bool is_waiting_for_departure_allowance() const;
	void set_convoi_coupling_in_progress(convoihandle_t);
	convoihandle_t get_convoi_coupling_in_progress() const { return convoi_coupling_in_progress; }
	void unset_convoi_coupling_in_progress();

	bool can_continue_coupling() const;
	bool can_start_coupling(convoi_t* parent) const;

	/* ---------------------------------------------------------------------------
	 * Convoy shipping: carrying whole convoys of another waytype aboard a convoy.
	 *
	 * A "carrier" is a water convoy with vehicles whose freight type is one of the
	 * shipping goods (see shipping_goods_t). A "shipped" convoy leaves the map
	 * entirely while aboard: it holds no way reservation, occupies no tile, is not
	 * sync-stepped, and keeps its coupling chain intact.
	 * --------------------------------------------------------------------------- */

	bool is_shipped() const { return state==SHIPPED; }

	/// true if this convoy currently has at least one convoy aboard
	bool is_carrying_convoys() const { return !shipped_convois.empty(); }

	const vector_tpl<convoihandle_t> &get_shipped_convois() const { return shipped_convois; }

	/// the raw carrier link. Only ever set on the head of a shipped chain - callers that just
	/// want "who is carrying me" should use get_shipping_carrier() instead.
	convoihandle_t get_carrier_convoi() const { return carrier_convoi; }

	/**
	 * The convoy carrying me, resolved through the coupling chain, or an unbound handle.
	 * A carried chain keeps its coupling and every convoy in it is SHIPPED, but only the head
	 * holds the link to the carrier - so anything asking on behalf of a coupled child has to
	 * walk up to the head first.
	 */
	convoihandle_t get_shipping_carrier() const { return get_most_parent_convoi()->carrier_convoi; }

	/**
	 * The halt where I am to be put ashore, or an unbound handle.
	 *
	 * Deliberately derived, never stored. board_carrier() advances my schedule to the
	 * destination entry, so my own current schedule entry already *is* the drop-off point -
	 * and a schedule holds a position, not a halt. Storing a halthandle would drift out of
	 * sync with that position the moment halts merge, split or are rebuilt: the handle would
	 * go stale even though the position still has a perfectly usable station, and the convoy
	 * would be "rescued" to a depot for no reason. Resolving the position afresh on every
	 * call, the way the rest of the code does, cannot drift.
	 */
	halthandle_t get_shipping_dest_halt() const;

	/// total shipping capacity of this convoy for the given waytype, in convoy length units
	uint32 get_shipping_capacity(waytype_t wt) const;

	/// shipping capacity for `wt` currently taken up by the convoys aboard
	uint32 get_shipping_load(waytype_t wt) const;

	/// as get_shipping_load(), but keyed on the shipping good itself (rail and tram share one)
	uint32 get_shipping_load_for_goods(const goods_desc_t *g) const;

	/// total capacity of the vehicles offering space for this shipping good
	uint32 get_shipping_capacity_for_goods(const goods_desc_t *g) const;

	// NOTE on capacity: a convoy boards whenever ANY shipping space is left, even if it is
	// longer than that space, so the load may exceed the capacity by up to one convoy. That
	// overshoot is deliberate - it is what carries the loading level past minimum_loading and
	// releases the ferry, and it removes the deadlock a strict "does it fit" test creates when
	// the gap left over happens to match no waiting convoy.

	/**
	 * true if this trip actually delivers a carried convoy to `dest`: the carrier stops there,
	 * unloads there, and gets there without first putting everything ashore (UNLOAD_ALL) or
	 * returning to the stop it is at now. Re-evaluated at every stop, so editing the carrier's
	 * schedule (or its line's) while convoys are aboard strands nobody silently.
	 */
	bool can_deliver_shipped_to(halthandle_t dest) const;

	/// true if any vehicle of this convoy offers space for carrying convoys
	bool has_shipping_capacity() const;

	/// the halt a convoy with START_SHIPPED needs to be carried to (its next scheduled halt)
	halthandle_t get_shipping_target_halt() const;

	/// length this convoy (including its coupled children) occupies aboard a carrier
	uint32 get_shipping_length() const;

	/// total weight of this convoy and its coupled children, as it rides aboard a carrier
	sint64 get_shipping_weight() const;

	/// combined weight of everything this convoy is carrying aboard
	sint64 get_carried_weight() const;

	/// true if this convoy is a carrier that could in principle take `c` aboard right now
	bool can_ship(convoihandle_t c) const;

	/// summed running cost of just the vehicles offering space for this shipping good
	sint64 get_shipping_running_cost(const goods_desc_t *g) const;

	/**
	 * true if `v` - a vehicle of this convoy offering shipping space - should be drawn with
	 * its loaded image. The deck fills from the front, so a car only looks loaded once every
	 * car ahead of it carrying the same shipping good is full.
	 */
	bool is_shipping_vehicle_loaded(const vehicle_t *v) const;

	/// mark the carrier's vehicles for an image update after boarding/disembarking
	void recalc_shipping_images();

	/**
	 * Charge the convoys we carry for one tile of the ride, booked as CONVOI_WAYTOLL against
	 * them and as toll received by us - the carrier is the "way" they are travelling on.
	 * Called from add_running_cost(), so it accrues per tile like the way toll does.
	 */
	void book_shipping_toll();

	/// charge `c`'s owner the configured shipping revenue as toll to this carrier, for putting it ashore at `landing`
	void book_shipping_revenue(convoihandle_t c, koord3d landing);

	/**
	 * Take `c` (a most-parent convoy, together with its coupled children) aboard this
	 * carrier, to be put ashore at `dest`. Removes `c` from the map and releases every
	 * reservation it holds. Returns false if it does not fit or the state is wrong.
	 */
	bool board_carrier(convoihandle_t c, halthandle_t dest);

	enum disembark_result_t {
		DISEMBARK_DONE,    ///< put ashore
		DISEMBARK_WAIT,    ///< its tile has no room right now: stays aboard, the carrier waits
		DISEMBARK_INVALID  ///< its scheduled tile is no stop of this halt it may use
	};
	/// a chain longer than this is cut aboard and put ashore in parts (tile object list holds 254)
	enum { MAX_DISEMBARK_VEHICLES = 250 };

	/**
	 * Put `c` ashore at `halt` on the tile of its current schedule entry, regardless of other
	 * vehicles there. On DISEMBARK_INVALID handle_shipping_at_halt() sends `c` to a depot.
	 */
	disembark_result_t disembark_convoy(convoihandle_t c, halthandle_t halt);

	/// true while a convoy aboard (any carrier of this chain) still has to get off at `halt`
	bool is_waiting_for_disembark(halthandle_t halt) const;

	/// called on the carrier when it has stopped at `halt`: drop off and pick up convoys
	void handle_shipping_at_halt(halthandle_t halt);

	/// called on a convoy standing at `halt` with START_SHIPPED set: look for a carrier
	bool try_start_shipping(halthandle_t halt);

	/// true while this convoy is waiting at a stop for a carrier that has not arrived yet
	bool is_waiting_for_carrier() const;

	/**
	 * Last resort for every convoy still aboard: put it in a depot, or destroy it if there
	 * is none. Used when the carrier is destroyed, enters a depot, or can no longer reach
	 * the drop-off halt. Never leaves a convoy in a half-shipped state.
	 */
	void disembark_all_forced();

	/**
	 * Send this convoy straight to the nearest suitable depot without a route search.
	 * send_to_depot_immediately() cannot be used for a shipped convoy: it route-searches
	 * from get_pos(), and a land convoy in the middle of the sea can never find a route.
	 */
	bool teleport_to_nearest_depot(bool announce = true);

	/**
	 * Put an off-map chain (aboard a carrier, or split off while being teleported) into
	 * depots. Every part goes to a depot of its own owner and waytype - teleport_to_nearest_depot()
	 * splits the chain where needed. Only a convoy whose owner has no such depot is lost.
	 */
	static void send_offmap_chain_to_depots(convoihandle_t c);

	/// release every way reservation held by this convoy and take it off the map
	void withdraw_from_map_for_shipping();

	// Whether this convoy can reach other_cnv's position by water (same river, same sea,
	// or a sea connected to a river etc.) - used to find valid TRY_COUPLING partners at a
	// halt without relying on both convoys occupying the exact same tile.
	bool is_same_waterway(convoihandle_t other_cnv) const;

	bool is_coupling_done() const { return coupling_done; }
	void set_coupling_done(bool tf) { coupling_done = tf; }

	bool is_waiting_for_departure_allowance_by_other_convoy() const { return waiting_for_departure_allowance_by_other_convoy; }
	void set_waiting_for_departure_allowance_by_other_convoy(bool tf) { waiting_for_departure_allowance_by_other_convoy = tf; }
	bool is_waiting_for_departure_make_another_convoy_depart() const { return waiting_for_departure_make_another_convoy_depart; }
	void set_waiting_for_departure_make_another_convoy_depart(bool tf) { waiting_for_departure_make_another_convoy_depart = tf; }
	/**
	 * Grant departure allowance to one waiting convoy of the given line, if any,
	 * that is currently loading at halt. Only one convoy is released per call.
	 */
	bool allow_other_convoy_to_depart(halthandle_t halt) const;


	void set_arrived_time(uint32 t) { arrived_time = t; }
	uint32 get_arrived_time() const { return arrived_time; }
	uint32 get_departure_time() const { return scheduled_departure_time; } // in ticks.
	void reset_departure_time() { scheduled_departure_time = 0; }
	/**
	 * Give the booked departure slot back to the halt and forget it.
	 * Use this when the convoy leaves the stop WITHOUT departing in its slot (next stop button,
	 * schedule change, boarding a carrier). A normal departure must keep the slot booked
	 * until it expires, so that a delayed convoy cannot take the same slot again.
	 * If halt is unbound, the halt at the current position is used.
	 */
	void release_departure_slot(halthandle_t halt = halthandle_t());
	/**
	 * true while the whole convoy (judged by the most parent convoy) stays at halt for loading.
	 * Judged by the state and the schedule entry, not by the tile of the front vehicle:
	 * when the platform is shorter than the convoy, the front vehicle may stand on a non-platform tile.
	 */
	bool is_staying_at(halthandle_t halt) const;
	uint32 get_coupling_delay_tolerance() const { return scheduled_coupling_delay_tolerance; }

	// register journey time to the current schedule entry
	void register_journey_time();
	void set_time_last_arrived(uint32 t) { time_last_arrived = t; }

	void toggle_delay_recovery() { in_delay_recovery = !in_delay_recovery; }
	bool is_in_delay_recovery() const { return in_delay_recovery; }

	void set_owner(player_t* p) { owner = p; }
	void trade_convoi();
	bool permit_trade = false;
	void set_permit_trade(bool b) { permit_trade = b; }
	bool get_permit_trade() const { return permit_trade; }
	uint8 accept_player_nr = 0;
	void set_accept_player_nr(uint8 n) { accept_player_nr = n; }
	uint8 get_accept_player_nr() const { return accept_player_nr; }

	// returns the available halt length for the given convoy position.
	// The returned steps includes the entire tile length on which the front vehicle is.
	static uint32 calc_available_halt_length_in_vehicle_steps(koord3d front_vehicle_pos, ribi_t::ribi front_vehicle_dir, const waytype_t waytype, const bool use_electric=false);
	uint32 calc_available_halt_length_in_vehicle_steps(koord3d front_vehicle_pos, ribi_t::ribi front_vehicle_dir) const;

	// Returns the parent and root parent convoi of this convoy. Returns this convoy if not coupled.
	convoihandle_t get_parent_convoi() const {return parent_convoi;}
	convoihandle_t get_most_parent_convoi() const;

	// Returns the most child convoi of this convoy.
	convoihandle_t find_most_child_convoi() const;

	// go to next stop (skip one stops)
	// only called by tool_change_convoi_t
	void next_stop_button_pressed();

	// Reverse convoy coupling at waypoint
	// if this bool value is true, reversing done, this convoy is no longer the leading (most parent) convoy.
	bool reverse_convoy_coupling_at_waypoint();

	// Reverse convoy coupling by user request
	void reverse_convoy_coupling_by_user_request();

	// coupling during running.
	// Only for during leaving a depot
	bool couple_convoi_during_running(convoihandle_t coupled);

	// jump to other line's schedule
	// the new line is stored in schedule->next_line_id
	void change_line_to_next_if_needed();


	// uncouple child concoy by schedule_entry
	// this function should be called in ziel_erreicht() or at waypoint
	// this function must be called after stop or reach waypoint & before reverse convoy coupling!
	void uncouple_convoy_by_schedule_setting();

	// get length if total length reach this value.
	// 0 means no setting specific value.
	uint16 get_length_coupling_done() const;
	void check_and_set_coupling_done_over_length();

	uint16 get_max_speed_kmh_of_convoi() const {return max_speed_kmh_of_convoi;}
	void set_max_speed_kmh_of_convoi(uint16 n);
	uint16 get_max_balance_speed_convoi() const {return max_balance_speed_convoi;}
	void set_max_balance_speed_convoi(uint16 n) { max_balance_speed_convoi = n; }
};

#endif
