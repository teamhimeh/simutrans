/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DATAOBJ_ROUTE_H
#define DATAOBJ_ROUTE_H


#include "../simdebug.h"

#include "../dataobj/koord3d.h"
#include "../dataobj/ribi.h"

#include "../tpl/vector_tpl.h"


class karte_t;
class test_driver_t;
class grund_t;


/**
 * Route, e.g. for vehicles
 */
class route_t
{
public:
	static const uint16 INVALID_INDEX = 0xFFFA;

private:
	/**
	 * The actual route search
	 */
	bool intern_calc_route(karte_t *w, koord3d start, koord3d ziel, test_driver_t *tdriver, const sint32 max_kmh, const uint32 max_cost, const bool need_electric);

	koord3d_vector_t route;           // The coordinates for the vehicle route

	/// heading with which the start tile was entered, used by the running search and set from
	/// next_start_heading (see set_start_heading())
	ribi_t::ribi start_heading = ribi_t::none;
	ribi_t::ribi next_start_heading = ribi_t::none;

	void postprocess_water_route(karte_t *welt);

	/// true, if the last search was aborted because of too many steps
	bool step_limit_reached = false;

	static inline uint32 calc_distance( const koord3d &p1, const koord3d &target )
	{
		return koord_distance(p1, target);
	}

public:
	bool is_step_limit_reached() const { return step_limit_reached; }

	enum route_result_t {
		no_route                   = 0,
		valid_route                = 1,
		valid_route_halt_too_short = 3
	};

	/**
	 * Nodes for A* or breadth-first search
	 */
	class ANode {
	public:
		ANode * parent;
		const grund_t* gr;
		uint32 f;        ///< heuristic for cost to reach target
		uint32 g;        ///< cost to reach this tile
		uint8 dir;       ///< driving direction
		uint8 ribi_from; ///< we came from this direction
		uint16 count;    ///< length of route up to here
		uint8 jps_ribi;  ///< extra ribi mask for jump-point search

		/// sort nodes first with respect to f, then with respect to g
		inline bool operator <= (const ANode &k) const { return f==k.f ? g<=k.g : f<=k.f; }
	};

	static ANode *nodes;
	static uint32 MAX_STEP;
#ifdef DEBUG
	// a semaphore, since we only have a single version of the array in memory
	static bool node_in_use;
	static void GET_NODE() {if(node_in_use){ dbg->fatal("GET_NODE","called while list in use");} node_in_use =1; }
	static void RELEASE_NODE() {if(!node_in_use){ dbg->fatal("RELEASE_NODE","called while list free");} node_in_use =0; }
#else
	static void GET_NODE() {}
	static void RELEASE_NODE() {}
#endif

	const koord3d_vector_t &get_route() const { return route; }

	void rotate90( sint16 y_size ) { route.rotate90( y_size ); }


	bool is_contained(const koord3d &k) const { return route.is_contained(k); }

	uint32 index_of(const koord3d &k) const { return (uint32)(route.index_of(k)); }

	/**
	 * @return Coordinate at index @p n.
	 */
	const koord3d& at(const uint16 n) const { return route[n]; }

	/**
	 * The two tile-local direction bits occupied at route index @p index: the bit pointing back
	 * to the previous tile, plus the bit pointing on to the next one ("corner set", the value
	 * schiene_t::reserve() stores as the reservation direction).
	 * On a tile carrying two same-waytype disjoint diagonal legs it also tells the two legs
	 * apart -- only the leg the route actually runs over owns these bits -- so it is the right
	 * argument for grund_t::get_weg(waytype, dir) whenever a route index is at hand.
	 */
	ribi_t::ribi get_corner_set(uint32 index) const;

	/// heading with which the tile at @p index is entered (see schiene_t::reserve())
	ribi_t::ribi get_travel_dir(uint32 index) const;

	koord3d const& front() const { return route.front(); }

	koord3d const& back() const { return route.back(); }

	uint32 get_count() const { return route.get_count(); }

	bool empty() const { return route.get_count()<2; }

	/**
	 * Appends the other route to ours.
	 */
	void append(const route_t *route);

	/**
	 * Inserts @p k at position 0.
	 */
	void insert(koord3d k);

	/**
	 * Appends position @p k.
	 */
	inline void append(koord3d k) { route.append(k); }

	/**
	 * removes all tiles from the route
	 */
	void clear() { route.clear(); }

	/**
	 * Removes all tiles at indices >@p i.
	 */
	void remove_koord_from(uint32 i);

	/**
	 * Appends a straight line to the @p target.
	 * Will return fals if fails
	 */
	bool append_straight_route( karte_t *w, koord3d target);

	/**
	 * Finds route to a location, where @p tdriver->is_target becomes true.
	 * @param max_depth is the maximum length of a route
	 */
	bool find_route(karte_t *w, const koord3d start, test_driver_t *tdriver, const uint32 max_khm, uint8 start_dir, uint32 max_depth, const bool need_electric, const bool allow_multi_convoys = false, const bool length_based = false, bool coupling = false, const uint8 choose_margin=0, const bool ignore_length=false );


	/**
	 * The heading with which the start tile of the next calc_route() was entered. It tells on
	 * which leg a route starts on a tile with two same-waytype disjoint diagonal legs (without
	 * it both legs are tried). Applies to the next calc_route() only.
	 */
	void set_start_heading(ribi_t::ribi heading) { next_start_heading = heading; }


	/**
	 * Calculates the route from @p start to @p target
	 * @param for max_len, 16 is one tile
	 * @param min_stop_len the convoy length (16 is one tile) that the continuous stop must hold, counted as the whole run of tiles of the same stop in the travel direction, including the tiles behind the arrival tile. 0 means max_len.
	 *        Pass it when max_len is only used to advance to the end of the stop (advance_to_end), so that valid_route_halt_too_short still tells a really short stop.
	 */
	route_result_t calc_route(karte_t *welt, koord3d start, koord3d target, test_driver_t *tdriver, const sint32 max_speed_kmh, sint32 max_len, const bool need_electric=false, const sint32 min_stop_len=0 );

	/**
	 * Copy constructor.
	 */
	route_t(const route_t& other) {
		for (uint32 i = 0; i < other.route.get_count(); i++) {
			route.append(other.route[i]);
		}
	}

	/// Default constructor.
	route_t() {}

	/**
	 * Copy assignment: copies coordinates from other route.
	 */
	route_t& operator=(const route_t& other) {
		if (this != &other) {
			route.clear();
			route.resize(other.route.get_count());
			for (uint32 i = 0; i < other.route.get_count(); i++) {
				route.append(other.route[i]);
			}
		}
		return *this;
	}

	/**
	 * Returns true if every tile in the route is accessible by tdriver.
	 * need_electric must match convoi_t::needs_electrification() to mirror
	 * the same check performed during A* route search.
	 * Used to validate cached routes before use.
	 */
	bool is_passable(karte_t *welt, test_driver_t *tdriver, bool need_electric) const;

	/**
	 * Load/Save of the route.
	 */
	void rdwr(loadsave_t *file);
	
	/*
	 * Returns the equivalent pos of route[-1].
	 * Returns koord3d::invalid when the way on route.front() is not two_way connected or other errors.
	 */
	koord3d opposite_pos_of_route_starting(waytype_t waytype) const;
	
	/*
	 * Returns the equivalent pos of route[route.get_count()].
	 * Returns koord3d::invalid when the way on route.back() is not two_way connected or other errors.
	 */
	koord3d opposite_pos_of_route_ending(waytype_t waytype) const;
};

#endif
