/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DATAOBJ_SCHEDULE_ENTRY_H
#define DATAOBJ_SCHEDULE_ENTRY_H

#define NUM_ARRIVAL_TIME_STORED 5
#define NUM_WAITING_TIME_STORED 5
#define NUM_STOPPING_TIME_STORED 5

#include "koord3d.h"
#include "../linehandle_t.h"

/**
 * A schedule entry.
 */
struct schedule_entry_t
{
public:
	schedule_entry_t() {
		max_freight_weight = 0;
		init_journey_time();
		init_waiting_time();
		init_convoy_stopping_time();
	}

	schedule_entry_t(koord3d const& pos, uint8 const minimum_loading, uint16 const waiting_time_shift, uint32 const stop_flags, uint16 max_speed_kmh_of_convoi, uint16 const length_coupling_done, uint8 const maximum_loading, uint16 const balance_speed_kmh_of_convoi) :
		pos(pos),
		minimum_loading(minimum_loading),
		waiting_time_shift(waiting_time_shift),
		stop_flags(stop_flags),
		max_speed_kmh_of_convoi(max_speed_kmh_of_convoi),
		length_coupling_done(length_coupling_done),
		maximum_loading(maximum_loading),
		balance_speed_kmh_of_convoi(balance_speed_kmh_of_convoi)
	{
		spacing = 1;
		spacing_shift = delay_tolerance = 0;
		max_speed_kmh_of_convoi = 0;
		max_freight_weight = 0;
		init_journey_time();
		init_waiting_time();
		init_convoy_stopping_time();
	}

	enum {
		NONE              = 0,
		WAIT_FOR_COUPLING = 1U << 0, // The convoy waits for the child to couple with.
		TRY_COUPLING      = 1U << 1, // The convoy finds a parent and couple with. 
		NO_LOAD           = 1U << 2, // The convoy loads nothing here.
		NO_UNLOAD         = 1U << 3, // The convoy unloads nothing here.
		WAIT_FOR_TIME     = 1U << 4, // The convoy waits for the departure time.
		UNLOAD_ALL        = 1U << 5, // The convoy unloads all loads here.
		LOAD_BEFORE_DEP   = 1U << 6, // The convoy loads just before the departure.
		TRANSFER_INTERVAL = 1U << 7,
		REVERSE_CONVOY	  = 1U << 8, // convoy reverses the order of its vehicles.
		REVERSE_COUPLING  = 1U << 9, // The convoy reverses the parent-child relationship of the convoy coupling.
		WAIT_COUPLING_DONE= 1U << 10,// Do not reserve departure slot until coupling done.
		MAX_SPEED_KMH_OF_CONVOI= 1U << 11,// Overwrite max speed of convoy here.
		NO_OVERTAKE       = 1U << 12,// Do not overtake(for road)
		UNCOUPLE_CHILD    = 1U << 13,// The convoy uncouple its child convoy (only its child: this convoy will be the most child convoy).
		PASS_STOP		  = 1U << 14,// pass this stop even if halt is.
		// Legacy single-stop flag, kept only to decode savegames older than OTRP v63.
		// On load, this bit is migrated into a one-entry section (both of the flags below
		// set on the same entry) and is never written out again. See schedule_t::rdwr().
		NO_GO_NO_USERS	  = 1U << 15,
		TEMP_LOAD         = 1U << 16,// load temporary(not use for goods routing)
		TEMP_UNLOAD       = 1U << 17,// unload temporary(not use for goods routing)
		TEMP_UNLOAD_ALL   = 1U << 18,// unload all only for goods routing
		BALANCE_SPEED_KMH_OF_CONVOI= 1U<<19,// Overwrite balance speed of convoy here.
		WAIT_FOR_OTHER_CONVOY= 1U<<20,// The convoy waits here until another convoy (of allow_depart_line) grants departure.
		WAIT_ALLOW_DEPARTURE = 1U<<21,// Wait until make other convoy depart. (only allow_departure_line exist)
		WITHOUT_RESERVATION  = 1U<<22,// drive without reservation
		// Convoy shipping needs only this one flag. Whether a convoy can carry others, which
		// waytypes it can carry and where it will call are all already known - from its
		// vehicles' shipping capacity and from its schedule - so a carrier needs no flag of
		// its own. Only the carried convoy has to declare itself, because otherwise it would
		// simply drive off. (NO_LOAD on a carrier's entry doubles as "do not pick up here".)
		START_SHIPPED     = 1U<<23,// This convoy waits here to be taken aboard a carrier convoy.
		// Marks the first entry of a demand-based skip section. A section is the run of
		// entries from a NO_GO_NO_USERS_SECTION_START entry up to (and including) the next
		// NO_GO_NO_USERS_SECTION_END entry, or up to the entry just before the next START
		// entry if no END is found first. A single entry with both START and END set forms
		// a one-entry section (this is what old NO_GO_NO_USERS savegames are migrated to).
		// See schedule_t::get_no_go_no_users_section().
		NO_GO_NO_USERS_SECTION_START = 1U<<24,
		// Marks the last entry of a demand-based skip section. See NO_GO_NO_USERS_SECTION_START.
		NO_GO_NO_USERS_SECTION_END   = 1U<<25
	};

	/**
	 * target position
	 */
	koord3d pos;

	/**
	 * Wait for % load at this stops
	 * (ignored on waypoints)
	 */
	uint8 minimum_loading;

	/**
	* the maximum % value load at this stops
	* (ignored on waypoints)
	*/
	uint8 maximum_loading;

	/**
	 * the maximum freight weight (in tonnes) a convoy may carry when leaving this stop.
	 * Loading stops once it is reached, and reaching it counts as fully loaded for
	 * minimum_loading. Works together with maximum_loading: whichever is reached first
	 * cuts loading. 0 means no limit.
	 * (ignored on waypoints)
	 */
	uint16 max_freight_weight;

	/**
	 * maximum waiting time in 1/n parts of a month
	 * (only active if minimum_loading!=0)
	 */
	uint16 waiting_time_shift;
	
	uint16 spacing, spacing_shift, delay_tolerance;

	uint16 length_coupling_done;

	/**
	 * Overwrite max speed of convoy here.
	 */
	uint16 max_speed_kmh_of_convoi;

	/**
	 * Overwrite balance speed of convoy here.
	 */
	uint16 balance_speed_kmh_of_convoi;

	/**
	 * The line whose waiting convoys are granted departure allowance when a convoy
	 * with wait_for_other_convoy set arrives at this stop.
	 */
	linehandle_t allow_depart_line;

	/*
	 * store last 5 journey time of this stop.
	 * This is the time between the arrival at the previous stop and the arrival at this stop.
	 * time = 0 means that journey time is not registered.
	 */
	uint32 journey_time[NUM_ARRIVAL_TIME_STORED];
	uint8 jt_at_index; // which index of journey_time should be overwritten next.

	/*
	 * store last 5 average waiting times of goods to be loaded at this stop.
	 * time = 0 means that waiting time is not registered.
	 */
	uint32 waiting_time[NUM_WAITING_TIME_STORED];
	uint8 wt_at_index; // which index of waiting_time should be overwritten next.


	/*
	 * store last 5 convoy stopping times at this stop.
	 * time = 0 means that stopping time is not registered.
	 */
	uint32 convoy_stopping_time[NUM_STOPPING_TIME_STORED];
	uint8 cs_at_index; // which index of convoy_stopping_time should be overwritten next.
	
private:
	uint32 stop_flags;
	
	void init_journey_time() {
		jt_at_index = 0;
		for(uint8 i = 0; i < NUM_ARRIVAL_TIME_STORED; i++) {
			journey_time[i] = 0;
		}
	}

	void init_waiting_time() {
		wt_at_index = 0;
		for(uint8 i = 0; i < NUM_WAITING_TIME_STORED; i++) {
			waiting_time[i] = 0;
		}
	}

	void init_convoy_stopping_time() {
		cs_at_index = 0;
		for(uint8 i = 0; i < NUM_STOPPING_TIME_STORED; i++) {
			convoy_stopping_time[i] = 0;
		}
	}
	
public:
	uint32 get_coupling_point() const { return (stop_flags&0x0003); }
	void set_wait_for_coupling(bool y=true) { y? stop_flags|=WAIT_FOR_COUPLING : stop_flags &= ~WAIT_FOR_COUPLING; }
	void set_try_coupling(bool y=true) { y? stop_flags |= TRY_COUPLING : stop_flags &= ~TRY_COUPLING; }
	bool is_wait_for_coupling() const { return stop_flags&WAIT_FOR_COUPLING; }
	bool is_try_coupling() const { return stop_flags&TRY_COUPLING; }
	void reset_coupling() { stop_flags &= ~TRY_COUPLING; stop_flags &= ~WAIT_FOR_COUPLING; }
	bool is_no_load() const { return (stop_flags&NO_LOAD)>0; }
	void set_no_load(bool y) { y ? stop_flags |= NO_LOAD : stop_flags &= ~NO_LOAD; }
	bool is_no_unload() const { return (stop_flags&NO_UNLOAD)>0; }
	void set_no_unload(bool y) { y ? stop_flags |= NO_UNLOAD : stop_flags &= ~NO_UNLOAD; }
	bool is_unload_all() const { return (stop_flags&UNLOAD_ALL)>0; }
	void set_unload_all(bool y) { y ? stop_flags |= UNLOAD_ALL : stop_flags &= ~UNLOAD_ALL; }
	bool get_wait_for_time() const { return (stop_flags&WAIT_FOR_TIME)>0; }
	void set_wait_for_time(bool y) { y ? stop_flags |= WAIT_FOR_TIME : stop_flags &= ~WAIT_FOR_TIME; }
	bool is_load_before_departure() const { return (stop_flags&LOAD_BEFORE_DEP)>0; }
	void set_load_before_departure(bool y) { y ? stop_flags |= LOAD_BEFORE_DEP : stop_flags &= ~LOAD_BEFORE_DEP; }
	bool is_transfer_interval() const { return (stop_flags&TRANSFER_INTERVAL)>0; }
	void set_transfer_interval(bool y) { y ? stop_flags |= TRANSFER_INTERVAL : stop_flags &= ~TRANSFER_INTERVAL; }
	bool is_reverse_convoy() const { return (stop_flags&REVERSE_CONVOY)>0; }
	void set_reverse_convoy(bool y) { y ? stop_flags |= REVERSE_CONVOY : stop_flags&= ~REVERSE_CONVOY; }
	bool is_reverse_convoi_coupling() const { return (stop_flags&REVERSE_COUPLING)>0; } 
	void set_reverse_convoi_coupling(bool y) { y ? stop_flags |= REVERSE_COUPLING : stop_flags &= ~REVERSE_COUPLING; }
	void set_wait_coupling_done(bool y) {y? stop_flags|= WAIT_COUPLING_DONE : stop_flags &= ~WAIT_COUPLING_DONE; }
	bool is_wait_coupling_done() const {return (stop_flags&WAIT_COUPLING_DONE) ; }
	void set_uncouple_child( bool y ) { y ? stop_flags |= UNCOUPLE_CHILD : stop_flags &= ~UNCOUPLE_CHILD; }
	bool is_uncouple_child() const { return (stop_flags & UNCOUPLE_CHILD) > 0; }
	void set_overwrite_max_speed_kmh_of_convoi(bool y) { y ? stop_flags |= MAX_SPEED_KMH_OF_CONVOI : stop_flags &= ~MAX_SPEED_KMH_OF_CONVOI; }
	bool is_overwrite_max_speed_kmh_of_convoi() const {return (stop_flags&MAX_SPEED_KMH_OF_CONVOI) ; }
	uint32 get_stop_flags() const { return stop_flags; }
	void set_stop_flags(uint32 f) { stop_flags = f; }
	bool is_no_overtake() const {return (stop_flags&NO_OVERTAKE)>0 ;}
	void set_no_overtake(bool y) { y? stop_flags|=NO_OVERTAKE : stop_flags &= ~NO_OVERTAKE;}
	bool is_pass_stop() const { return (stop_flags&PASS_STOP)>0; }
	void set_pass_stop( bool y ) { y? stop_flags|=(PASS_STOP+NO_LOAD+NO_UNLOAD) : stop_flags &= ~PASS_STOP; }
	bool is_no_go_no_users_section_start() const {return (stop_flags&NO_GO_NO_USERS_SECTION_START)>0;}
	void set_no_go_no_users_section_start(bool y) {y? stop_flags|=NO_GO_NO_USERS_SECTION_START: stop_flags &= ~NO_GO_NO_USERS_SECTION_START; }
	bool is_no_go_no_users_section_end() const {return (stop_flags&NO_GO_NO_USERS_SECTION_END)>0;}
	void set_no_go_no_users_section_end(bool y) {y? stop_flags|=NO_GO_NO_USERS_SECTION_END: stop_flags &= ~NO_GO_NO_USERS_SECTION_END; }
	// True for any entry that takes part in a demand-based skip section (start, end, or both).
	bool is_no_go_no_users_section_member() const {return (stop_flags&(NO_GO_NO_USERS_SECTION_START|NO_GO_NO_USERS_SECTION_END))>0;}
	bool is_temp_load() const {return (stop_flags&TEMP_LOAD)>0;}
	bool is_temp_unload() const {return (stop_flags&TEMP_UNLOAD)>0;}
	void set_temp_load(bool y) {y? stop_flags|=TEMP_LOAD: stop_flags&= ~TEMP_LOAD;}
	void set_temp_unload(bool y) {y? stop_flags|=TEMP_UNLOAD: stop_flags&= ~TEMP_UNLOAD;}
	bool is_temp_unload_all() const {return (stop_flags&TEMP_UNLOAD_ALL)>0;}
	void set_temp_unload_all(bool y) {y? stop_flags|=TEMP_UNLOAD_ALL: stop_flags&= ~TEMP_UNLOAD_ALL;}
	bool is_overwrite_balance_speed_kmh_of_convoi() const {return (stop_flags&BALANCE_SPEED_KMH_OF_CONVOI)>0;}
	void set_overwrite_balance_speed_kmh_of_convoi(bool y) { y? stop_flags |= BALANCE_SPEED_KMH_OF_CONVOI : stop_flags &= ~BALANCE_SPEED_KMH_OF_CONVOI;}
	bool is_wait_for_other_convoy() const { return (stop_flags&WAIT_FOR_OTHER_CONVOY)>0; }
	void set_wait_for_other_convoy(bool y) { y ? stop_flags |= WAIT_FOR_OTHER_CONVOY : stop_flags &= ~WAIT_FOR_OTHER_CONVOY; }
	linehandle_t get_allow_depart_line() const { return allow_depart_line; }
	void set_allow_depart_line(linehandle_t l) { allow_depart_line = l; }
	bool is_wait_allow_convoy_departure() const { return (stop_flags&WAIT_ALLOW_DEPARTURE)>0; }
	void set_wait_allow_convoy_departure(bool y) { y ? stop_flags |= WAIT_ALLOW_DEPARTURE : stop_flags &= ~WAIT_ALLOW_DEPARTURE; }
	bool is_drive_without_reservation() const {return (stop_flags&WITHOUT_RESERVATION)>0;}
	void set_drive_without_reservation(bool y) { y? stop_flags |= WITHOUT_RESERVATION : stop_flags &= ~WITHOUT_RESERVATION;}
	// convoy shipping (a convoy carried aboard another convoy)
	bool is_start_shipped() const { return (stop_flags&START_SHIPPED)>0; }
	void set_start_shipped(bool y) { y ? stop_flags |= START_SHIPPED : stop_flags &= ~START_SHIPPED; }

	void set_spacing(uint16 a, uint16 b, uint16 c) {
		spacing = a;
		spacing_shift = b;
		delay_tolerance = c;
	}
	void set_length_coupling_done(uint16 l) {
		length_coupling_done = l;
	}
	uint16 get_length_coupling_done() const {return length_coupling_done;}
 
	void push_journey_time(uint32 time);
	void push_waiting_time(uint32 time);
	void push_convoy_stopping_time(uint32 time);

	// preserve recorded times when re-applying a schedule whose stops/order did not change
	void copy_time_records_from(const schedule_entry_t &other) {
		jt_at_index = other.jt_at_index;
		wt_at_index = other.wt_at_index;
		cs_at_index = other.cs_at_index;
		for(uint8 i = 0; i < NUM_ARRIVAL_TIME_STORED; i++) {
			journey_time[i] = other.journey_time[i];
		}
		for(uint8 i = 0; i < NUM_WAITING_TIME_STORED; i++) {
			waiting_time[i] = other.waiting_time[i];
		}
		for(uint8 i = 0; i < NUM_STOPPING_TIME_STORED; i++) {
			convoy_stopping_time[i] = other.convoy_stopping_time[i];
		}
	}
	
	uint32 get_median_journey_time() const;
	uint32 get_average_waiting_time() const;
	uint32 get_median_convoy_stopping_time() const;
	
	bool operator ==(const schedule_entry_t &a) {
		return a.pos == this->pos
		  &&  a.minimum_loading    == this->minimum_loading
			&&  a.waiting_time_shift == this->waiting_time_shift
			&&  a.get_stop_flags()   == this->stop_flags
			&&  a.spacing            == this->spacing
			&&  a.spacing_shift      == this->spacing_shift
			&&  a.delay_tolerance    == this->delay_tolerance
			&&  a.max_speed_kmh_of_convoi== this->max_speed_kmh_of_convoi
			&&  a.length_coupling_done == this->length_coupling_done
			&&  a.maximum_loading    == this->maximum_loading
			&&  a.max_freight_weight == this->max_freight_weight
			&&	a.balance_speed_kmh_of_convoi == this->balance_speed_kmh_of_convoi
			&&	a.allow_depart_line == this->allow_depart_line;
	}
};


#endif
