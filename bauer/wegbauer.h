/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef BAUER_WEGBAUER_H
#define BAUER_WEGBAUER_H


#include "../simtypes.h"
#include "../dataobj/build_cost.h"
#include "../dataobj/koord3d.h"
#include "../tpl/vector_tpl.h"
#include "../tpl/stringhashtable_tpl.h"


class way_desc_t;
class bridge_desc_t;
class tunnel_desc_t;
class karte_ptr_t;
class player_t;
class grund_t;
class tool_selector_t;
class strasse_t;


/**
 * way building class with its own route finding
 */
class way_builder_t
{
	static karte_ptr_t welt;
public:
	static const way_desc_t *leitung_desc;

	static bool register_desc(way_desc_t *desc);
	static bool successfully_loaded();

	// generates timeline message
	static void new_month();

	/**
	 * Finds a way with a given speed limit for a given waytype
	 */
	static const way_desc_t *weg_search(const waytype_t wtyp,const sint32 speed_limit, const uint16 time, const systemtype_t system_type);

	static const way_desc_t *get_desc(const char *way_name,const uint16 time=0);

	static const way_desc_t *get_earliest_way(const waytype_t wtyp);

	static const way_desc_t *get_latest_way(const waytype_t wtyp);

	static bool waytype_available( const waytype_t wtyp, uint16 time );

	static const vector_tpl<const way_desc_t *>&  get_way_list(waytype_t, systemtype_t system_type);

	/// @returns the full descriptor table (for iterating all registered ways)
	static const stringhashtable_tpl<const way_desc_t *>& get_desc_table();


	/**
	 * Fill menu with icons of given waytype
	 */
	static void fill_menu(tool_selector_t *tool_selector, const waytype_t wtyp, const systemtype_t styp, sint16 ok_sound);

	enum bautyp_t {
		strasse        = road_wt,
		schiene        = track_wt,
		schiene_tram   = tram_wt,
		monorail       = monorail_wt,
		maglev         = maglev_wt,
		wasser         = water_wt,
		luft           = air_wt,
		narrowgauge    = narrowgauge_wt,
		leitung        = powerline_wt,
		river          = 0x7F,
		bautyp_mask    = 0xFF,

		bot_flag       = 1 << 8,  // do not connect to other ways
		elevated_flag  = 1 << 9,  // elevated structure
		terraform_flag = 1 << 10,
		tunnel_flag    = 1 << 11  // underground structure
	};

private:
	/// flags used in intern_calc_route, saved in the otherwise unused route_t::ANode->count
	enum build_type_t {
		build_straight      = 1 << 0, ///< next step has to be straight
		terraform           = 1 << 1, ///< terraform this tile
		build_tunnel_bridge = 1 << 2, ///< bridge/tunnel ends here
		is_upperlayer       = 1 << 3  ///< only used when elevated  true:upperlayer
	};

	struct next_gr_t
	{
		next_gr_t() {}
		next_gr_t(grund_t* gr_, sint32 cost_, uint8 flag_=0) : gr(gr_), cost(cost_), flag(flag_) {}

		grund_t* gr;
		sint32   cost;
		uint8    flag;
	};
	vector_tpl<next_gr_t> next_gr;

	player_t *player_builder;

	/**
	 * Type of building operation
	 */
	bautyp_t bautyp;

	/**
	 * Type of way to build
	 */
	const way_desc_t * desc;

	/**
	 * Type of bridges to build (zero=>no bridges)
	 */
	const bridge_desc_t * bridge_desc;

	/**
	 * Type of tunnels to build (zero=>no bridges)
	 */
	const tunnel_desc_t * tunnel_desc;

	/**
	 * Only for road
	 * @author THLeaderH
	 */
	overtaking_mode_t overtaking_mode;
	uint8 street_flag;

	/**
	 * set offset value for vehicle drawing
	 */
	sint8 vehicle_offset;

	/**
	 * Only for elevated way
	 * @author THLeaderH
	 */
	sint8 height_offset;

	/**
	 * Only for elevated way: true when the whole way is built flat at the fixed height
	 * fixed_height_z, independent of the height and the slope of the ground below
	 * (way tool with shift pressed). In this mode the route holds the positions of the
	 * elevated tiles themselves, not the positions of their base grounds.
	 */
	bool fixed_height;
	sint8 fixed_height_z;

	/**
	 * If a way is built on top of another way, should the type
	 * of the former way be kept or replaced (true == keep)
	 */
	bool keep_existing_ways;
	bool keep_existing_faster_ways;
	bool keep_existing_city_roads;

	/**
	 * true when the current route was computed by calc_straight_route() (ctrl-pressed,
	 * single-segment building), false for the Dijkstra calc_route(). Only in straight-route
	 * mode can build_track()/build_road() add a same-waytype-different-descriptor way as an
	 * independent second diagonal leg (weg_nr(1)) instead of extending the existing way.
	 */
	bool straight_route_mode;

	/**
	 * Underground ways are always built with calc_straight_route(), so straight_route_mode
	 * alone does not tell whether ctrl was pressed there. The tunnel tool sets this flag
	 * from its ctrl state: only then build_tunnel_tile() adds a same-waytype way disjoint
	 * from an existing diagonal bend as an independent second leg (closed diagonal)
	 * instead of extending the existing way into a junction.
	 */
	bool tunnel_dual_leg_allowed;

	/**
	 * true if the existing elevated ground @p gr can carry our way: it has our waytype, or
	 * (closed diagonal) a single way of another waytype on a diagonal bend that does not use
	 * @p entry (ribi_t::none: no direction known yet)
	 */
	bool is_elevated_ground_usable(const grund_t *gr, ribi_t::ribi entry) const;

	/**
	 * true: closed diagonals may be created, i.e. a second same-waytype leg (ctrl) or a
	 * different waytype on the opposite diagonal bend of a tile. Off by default (AI, cities,
	 * ...); the way/tunnel tools switch it on only when "allow closed diagonal" is selected.
	 * Tiles which already carry both ways can always be continued.
	 */
	bool allow_closed_diagonal;

	bool build_sidewalk;

	uint32 maximum;    // hoechste Suchtiefe

	koord3d_vector_t route;
	// index in route with terraformed tiles
	vector_tpl<uint32> terraform_index;
	bool route_reversed;

public:
	/**
	* This is the core routine for the way search
	* it will check
	* A) allowed step
	* B) if allowed, calculate the cost for the step from from to to
	*/
	bool is_allowed_step(const grund_t *from, const grund_t *to, sint32 *costs, bool is_upperlayer = false ) const;

	/**
	 * Height in tiles between a base ground and the elevated way surface built above it:
	 * the configured way_height_clearance/height_offset plus, on a bridge ramp connection
	 * built on sloped terrain, the extra height reported by base->get_bridge_slope_extra_height().
	 * Common conversion used to keep route search, cost estimation and elevated-way
	 * construction consistent with each other. 'base' may be NULL (assumes no extra height).
	 */
	sint8 get_way_height_offset(const grund_t *base) const;

	/**
	 * Inverse of get_way_height_offset(): given the position of an already-built elevated
	 * way tile, finds the base ground it was built above (or NULL if none is found).
	 */
	grund_t *find_base_for_elevated(const koord3d &upper_pos) const;

private:
	// checks, if we can built a bridge here ...
	// may modify next_gr array!
	void check_for_bridge(const grund_t* parent_from, const grund_t* from, const vector_tpl<koord3d> &ziel);

	sint32 intern_calc_route(const vector_tpl<koord3d> &start, const vector_tpl<koord3d> &ziel);
	void intern_calc_straight_route(const koord3d start, const koord3d ziel);

	sint32 intern_calc_route_elevated(const koord3d start, const koord3d ziel);

	/**
	 * Fixed height elevated way (see fixed_height): the ground at fixed_height_z on tile @p k,
	 * or, if there is none, @p dummy placed there as an empty flat elevated ground.
	 */
	grund_t *get_fixed_height_ground(koord k, grund_t &dummy) const;

	/**
	 * Fixed height elevated way: true if @p gr (from get_fixed_height_ground()) can carry the
	 * new way when it is left/entered via @p dir. An existing ground at the way height must be
	 * a usable elevated ground; any other ground there (e.g. the surface) blocks the tile.
	 */
	bool is_fixed_height_ground_usable(const grund_t *gr, ribi_t::ribi dir) const;

	/**
	 * Fixed height elevated way: checks all other grounds of the tile of @p gr against the
	 * way height: no ground may reach above the way, ways (with vehicles) and powerlines below
	 * need the way height clearance, buildings below their height clearance, and grounds above
	 * (bridges, elevated ways) must leave room for our vehicles.
	 * @param zv direction of the way on this tile (for powerline crossings)
	 */
	bool check_fixed_height_clearance(const grund_t *gr, koord zv, sint32 *costs) const;

	sint32 intern_calc_route_fixed_height(const koord3d start, const koord3d ziel);
	void intern_calc_straight_route_fixed_height(const koord3d start, const koord3d ziel);

	// clears the route when building it would merge two same-waytype diagonal legs on a tile
	// where a leg is not ours or a halt sits (see grund_t::would_merge_same_waytype_legs())
	void check_dual_leg_merges();

	// runways need to meet some special conditions enforced here
	bool intern_calc_route_runways(koord3d start, const koord3d ziel);

	void build_tunnel_and_bridges();

	// adds the ground before underground construction (always called before the following construction routines)
	bool build_tunnel_tile();

	// adds the grounds for elevated tracks
	void build_elevated();

	void build_road();
	void build_track();
	void build_powerline();
	void build_river();

	uint32 calc_distance( const koord3d &pos, const koord3d &mini, const koord3d &maxi );

	void update_ribi_mask_oneway(strasse_t* str, uint32 i);

public:
	const koord3d_vector_t &get_route() const { return route; }

	uint32 get_count() const { return route.get_count(); }

	/**
	 * If a way is built on top of another way, should the type
	 * of the former way be kept or replaced (true == keep)
	 */
	void set_keep_existing_ways(bool yesno);

	/**
	 * If a way is built on top of another way, should the type
	 * of the former way be kept or replaced, if the current way is faster (true == keep)
	 */
	void set_keep_existing_faster_ways(bool yesno);

	/**
	 * Always keep city roads (for AI)
	 */
	void set_keep_city_roads(bool yesno) { keep_existing_city_roads = yesno; }

	void set_build_sidewalk(bool yesno) { build_sidewalk = yesno; }

	/// true: closed diagonals (two ways on disjoint diagonal bends) may be created
	void set_allow_closed_diagonal(bool yesno) { allow_closed_diagonal = yesno; }

	/// allow building a second, independent diagonal leg in tunnels (ctrl pressed)
	void set_tunnel_dual_leg_allowed(bool yesno) { tunnel_dual_leg_allowed = yesno; }

	/// true if build_tunnel_tile() adds the way with @p ribi as a second leg on @p gr
	bool is_tunnel_dual_leg(const grund_t *gr, ribi_t::ribi ribi) const;

	void init_builder(bautyp_t wt, const way_desc_t * desc, const tunnel_desc_t *tunnel_desc=NULL, const bridge_desc_t *bridge_desc=NULL);

	void set_maximum(uint32 n) { maximum = n; }

	void set_overtaking_mode(overtaking_mode_t o) { overtaking_mode = o; }
	void set_vehicle_offset(sint8 a) { vehicle_offset = a; }
	void set_street_flag(uint8 a) { street_flag = a; }
	void set_height_offset(sint8 a) { height_offset = a; }

	/// elevated ways only: build the whole way flat at height @p z (see fixed_height)
	void set_fixed_height(sint8 z) { fixed_height = true; fixed_height_z = z; }
	bool is_fixed_height() const { return fixed_height; }

	way_builder_t(player_t *player);

	void calc_straight_route(const koord3d start, const koord3d ziel);
	bool calc_route(const koord3d &start3d, const koord3d &ziel);
	bool calc_route(const vector_tpl<koord3d> &start3d, const vector_tpl<koord3d> &ziel);

	/* returns the amount needed to built this way
	*/
	sint64 calc_costs();

	/// the costs build() would book now, split into its parts (see build_cost_t)
	void calc_cost_details(build_cost_t &costs);

	bool check_crossing(const koord zv, const grund_t *bd, const way_desc_t *desc, const player_t *player) const;
	bool check_powerline(const koord zv, const grund_t *bd) const;
	// allowed owner?
	bool check_owner( const player_t *player1, const player_t *player2 ) const;
	// checks whether buildings on the tile allow to leave in direction dir
	bool check_building( const grund_t *to, const koord dir ) const;
	// allowed slope?
	bool check_slope( const grund_t *from, const grund_t *to );

	bool check_terraforming( const grund_t *from, const grund_t *to, uint8* new_from_slope=NULL, uint8* new_to_slope=NULL) const;
	void do_terraforming();

	/**
	 * @param allow_single_tile if true, a route consisting of just the start tile
	 * (no end tile / no connections) may be built, instead of being rejected as invalid.
	 * Used to build an isolated one-tile way.
	 */
	void build(bool allow_single_tile = false);
};

ENUM_BITSET(way_builder_t::bautyp_t);

#endif
