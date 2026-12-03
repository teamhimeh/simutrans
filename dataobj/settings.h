/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DATAOBJ_SETTINGS_H
#define DATAOBJ_SETTINGS_H


#include <string>
#include "../simtypes.h"
#include "../simconst.h"

#include "ribi.h"
#include "../bauer/goods_manager.h"

class player_t;
class loadsave_t;
class tabfile_t;
class way_desc_t;

struct road_timeline_t
{
	char name[64];
	uint16 intro;
	uint16 retire;
};

struct citycar_routing_param_t
{
	uint16 weight_crowded;
	uint16 weight_vacant;
	sint16 weight_speed;
};

/**
 * Game settings
 */
class settings_t
{
	// these are the only classes, that are allowed to modify elements from settings_t
	// for all remaining special cases there are the set_...() routines
	friend class settings_general_stats_t;
	friend class settings_routing_stats_t;
	friend class settings_economy_stats_t;
	friend class settings_costs_stats_t;
	friend class settings_climates_stats_t;
	friend class climate_gui_t;
	friend class welt_gui_t;

public:
	typedef enum {
		HEIGHT_BASED = 0,
		HUMIDITY_BASED,
		MAP_BASED
	} climate_generate_t;

	// convoy shipping revenue table: every waytype that can be carried, and additionally air
	// (last), which can only carry
	enum {
		SHIPPING_REVENUE_SHIPPED_WT_COUNT = 7,
		SHIPPING_REVENUE_CARRIER_WT_COUNT = 8
	};

private:
	sint32 size_x, size_y;
	sint32 map_number;

	/* new setting since version 0.85.01
	 */
	sint32 factory_count;
	sint32 electric_promille;
	sint32 tourist_attractions;

	uint32 cst_kw_per_credit=512;

	sint32 city_count;
	sint32 mean_citizen_count;

	// town growth factors
	sint32 passenger_multiplier;
	sint32 mail_multiplier;
	sint32 goods_multiplier;
	sint32 electricity_multiplier;

	// Also there are size dependent factors (0=no growth)
	sint32 growthfactor_small;
	sint32 growthfactor_medium;
	sint32 growthfactor_large;

	sint32 growthfactor_small_limit;
	sint32 growthfactor_medium_limit;

	sint16 special_building_distance; // distance between attraction to factory or other special buildings
	uint32 minimum_city_distance;
	uint32 industry_increase;

	// percentage of routing
	sint16 factory_worker_percentage;
	sint16 tourist_percentage;

	// higher number: passengers are more evenly distributed around the map
	struct yearly_locality_factor_t
	{
		sint16 year;
		uint32 factor;
	};
	yearly_locality_factor_t locality_factor_per_year[10];

	// radius for factories
	sint16 factory_worker_radius;
	sint32 factory_worker_minimum_towns;
	sint32 factory_worker_maximum_towns;

	// number of periods for averaging the amount of arrived pax/mail at factories
	uint16 factory_arrival_periods;

	// whether factory pax/mail demands are enforced
	bool factory_enforce_demand;

	uint16 station_coverage_size;

	// station coverage for each building waytype (indexed by waytype, only station waytypes are used)
	uint16 station_coverage_size_wt[air_wt+1];

	// coverage applied to sea tiles (not rivers)
	uint16 station_coverage_size_water;

	// sets station_coverage_size and all waytype and water coverages to cov
	void set_all_station_coverages(uint16 cov);

	// the maximum length of each convoi
	uint8 max_rail_convoi_length;
	uint8 max_road_convoi_length;
	uint8 max_ship_convoi_length;
	uint8 max_air_convoi_length;

	/**
	 * At which level buildings generate traffic?
	 */
	sint32 traffic_level;

	/**
	 * Should pedestrians be displayed?
	 */
	sint32 show_pax;

	/**
	 * the maximum and minimum allowed world height.
	 */
	sint8 world_maximum_height;
	sint8 world_minimum_height;

	/**
	 * length of one map tile, in meters (not km); used to convert tile-based
	 * distance counters into real-world distance
	 */
	sint32 tile_length;

	 /**
	 * waterlevel, climate borders, lowest snow in winter
	 */
	climate_generate_t climate_generator;
	sint16 groundwater;
	sint16 winter_snowline;
	sint16 climate_borders[MAX_CLIMATES][2];
	sint8 climate_temperature_borders[5];
	sint8 tropic_humidity;
	sint8 desert_humidity;

	ribi_t::ribi wind_direction; ///< Wind is coming from this direction. Must be single! (N/W/S/E)

	sint8 patch_size_percentage; // average size of a climate patch, if there are overlapping climates

	sint8 moisture; // how much increase of moisture per tile
	sint8 moisture_water; // how much increase of moisture per water tile

	double max_mountain_height;
	double map_roughness;

	// river stuff
	sint16 river_number;
	sint16 min_river_length;
	sint16 max_river_length;

	// forest stuff
	uint8 forest_base_size;
	uint8 forest_map_size_divisor;
	uint8 forest_count_divisor;
	uint16 forest_inverse_spare_tree_density;
	uint8 max_no_of_trees_on_square;
	uint16 tree_climates;
	uint16 no_tree_climates;

public:
	enum tree_distribution_t
	{
		TREE_DIST_NONE     = 0,
		TREE_DIST_RANDOM   = 1,
		TREE_DIST_RAINFALL = 2,
		TREE_DIST_COUNT
	};
private:
	uint16 tree_distribution;

	sint8 lake_height; //relative to sea height

	// game mechanics
	uint8 allow_player_change;
	uint8 use_timeline;
	sint16 starting_year;
	sint16 starting_month;
	sint16 bits_per_month;

	std::string filename;

	bool beginner_mode;
	sint32 beginner_price_factor;

	/* Industry supply model used.
	 * 0 : Classic (no flow control?)
	 * 1 : JIT Classic (maximum transit and storage limited)
	 * 2 : JIT Version 2 (demand buffers with better consumption model)
	 */
	uint8 just_in_time;

	// default 0, will be incremented after each 90 degree rotation until 4
	uint8 rotation;

	sint16 origin_x, origin_y;

	sint32 passenger_factor;
	// passenger factor float value(passenger factor = float/100)
	uint16 passenger_factor_float;

	sint16 min_factory_spacing;
	sint16 max_factory_spacing;
	sint16 max_factory_spacing_percentage;

	/*no goods will put in route, when stored>gemax_storage and goods_in_transit*maximum_intransit_percentage/100>max_storage  */
	uint16 factory_maximum_intransit_percentage;

	/* crossconnect all factories (like OTTD and similar games) */
	bool crossconnect_factories;

	/* crossconnect all factories (like OTTD and similar games) */
	sint16 crossconnect_factor;

	/* close old factory randomly (like extended)*/
	bool close_old_factory;
	uint16 factory_max_years_obsolete;

public:
	// a value which changes with the game year (linear interpolation between entries)
	enum { YEARLY_VALUE_COUNT = 10 };
	struct yearly_value_t
	{
		sint16 year;  // 0 = unused entry (end of list)
		sint32 value;
	};
	static sint32 get_yearly_value( const yearly_value_t (&values)[YEARLY_VALUE_COUNT], sint16 year );

private:
	/* passenger production extensions (OTRP v65)
	 * every function has a "no_*" flag. When the flag is set (default),
	 * passengers are produced exactly as before.
	 */

	// close old landmarks (tourist attractions) like close_old_factory
	bool no_retire_landmark;
	uint16 landmark_max_years_obsolete;

	// a part of the passengers travel by private car instead of public transport
	bool no_consider_citycar;
	sint16 car_growth_credit;            // [%] car trips counted as supplied for city growth
	yearly_value_t car_availability_per_year[YEARLY_VALUE_COUNT]; // [%] maximum car share
	yearly_value_t car_speed_per_year[YEARLY_VALUE_COUNT];        // [km/h] car travel speed
	sint32 car_fixed_cost_tiles;         // fixed car cost (parking, ownership) as tiles of driving
	sint32 car_transfer_penalty_tiles;   // public transport penalty per transfer as tiles of driving
	sint32 car_crowd_penalty_tiles;      // public transport penalty for overcrowded route as tiles of driving
	sint16 car_choice_scale;             // [%] of car cost: steepness of the transit/car choice curve
	sint16 car_factor_villages;          // [%] car share factor by town size
	sint16 car_factor_cities;
	sint16 car_factor_capitals;
	sint16 car_unconnected_factor;       // [%] car share when the destination town is not connected by road
	sint16 car_congestion_factor;        // [%] car time increase at reference congestion
	sint32 car_congestion_reference;     // vehicles per road tile per month regarded as congested

	// towns lose population with poor service, overcrowding or lost jobs
	bool no_city_decline;
	yearly_value_t expected_service_per_year[YEARLY_VALUE_COUNT]; // [%] service ratio below which towns decline
	sint16 decline_service_weight;       // [%]
	sint16 decline_crowd_weight;         // [%]
	sint16 decline_job_loss_factor;      // [%] of the closed factory's passenger demand
	sint16 decline_job_loss_months;      // months to spread the job loss over
	sint16 decline_grace_years;          // no decline in the first years of a town
	sint32 decline_min_population;       // towns never decline below this population

	/**
	* Generate random pedestrians in the cities?
	*/
	bool random_pedestrians;

	sint32 stadtauto_duration;

	bool freeplay;

	sint64 starting_money;

	struct yearmoney
	{
		sint16 year;
		sint64 money;
		bool interpol;
	};
	yearmoney startingmoneyperyear[10];

	uint16 num_city_roads;
	road_timeline_t city_roads[10];
	uint16 num_intercity_roads;
	road_timeline_t intercity_roads[10];

	/**
	 * Use numbering for stations?
	 */
	bool numbered_stations;

	/* maximum number of steps for breath search */
	sint32 max_route_steps;

	// maximum length for route search at signs/signals
	sint32 max_choose_route_steps;

	// max steps for good routing
	sint32 max_hops;

	/* maximum number of steps for breath search */
	sint32 max_transfers;

	/* multiplier for steps on diagonal:
	 * 1024: TT-like, factor 2, vehicle will be too long and too fast
	 * 724: correct one, factor sqrt(2)
	 */
	uint16 pak_diagonal_multiplier;

	// names of the stations ...
	char language_code_names[4];

	// true, if the different capacities (passengers/mail/freight) are counted separately
	bool separate_halt_capacities;

	/**
	 * payment is only for the distance that got shorter between target and start
	 * three modes:
	 * 0 = pay for travelled manhattan distance
	 * 1 = pay for distance difference to next transfer stop
	 * 2 = pay for distance to destination
	 * 0 allows chaeting, but the income with 1 or two are much lower
	 */
	uint8 pay_for_total_distance;

	/* if set, goods will avoid being routed over overcrowded stops */
	bool avoid_overcrowding;

	/* if set, goods will not routed over overcrowded stations but rather try detours (if possible) */
	bool no_routing_over_overcrowding;

	/* if set, passagiere can load overcrowded cars*/
	bool allow_overloading;

	/* if set, overcrowded cars' revenue is reduced*/
	bool overloading_revenue_reduced;
	/* if set, overcrowded car's running cost is increase*/
	bool overloading_runningcost_increase;
	/* if set, acceleration is set as overcrowded when is_full_load_acceleration*/
	bool overloaded_acceleration;

	// lowest possible income with speedbonus (1000=1) default 125
	sint32 bonus_basefactor;

	// true, if this pak should be used with extensions (default)
	bool with_private_paks;

	/// what is the minimum clearance required under bridges
	uint8 way_height_clearance;

	// if true, you can buy obsolete stuff
	bool allow_buying_obsolete_vehicles;

	// map editors (extend_edit_t) cannot place objects (buildings, factories, ways, ...) which are not yet available
	bool prohibit_too_new;
	// vehicle value is decrease by this factor/1000 when a vehicle leaved the depot
	sint16 used_vehicle_reduction;

	uint32 random_counter;
	uint32 frames_per_second; // only used in network mode ...
	uint32 frames_per_step;
	uint32 server_frames_ahead;

	bool drive_on_left;
	bool signals_on_left;
	bool signal_reverse_front_back;
	bool roadsign_reverse_front_back;

	// fraction of running costs charged for going on other players way
	sint32 way_toll_runningcost_percentage;
	sint32 way_toll_waycost_percentage;

	/**
	 * Convoy shipping: percentage of the running cost of the carrying vehicles charged as toll
	 * to each convoy carried aboard. Separate from way_toll_runningcost_percentage so that a
	 * pakset can price a ferry crossing differently from running over someone's track.
	 * Defaults to way_toll_runningcost_percentage, including when loading a pre-v62 save.
	 */
	sint32 toll_shipping_percentage;

	/**
	 * Convoy shipping: percentage of the transport income earned over a shipped leg that goes
	 * to the carrier instead of to the convoy it carried. 0 means the carried convoy keeps all
	 * of it and the carrier earns only the toll.
	 */
	sint32 shipping_income_percentage;

	/**
	 * Convoy shipping: revenue the carrier earns for carrying a convoy, as
	 * shipping_revenue[shipped waytype][carrier waytype] (indices from
	 * get_shipping_revenue_wt_index()). Unit: 1/100 credit per tile travelled per tile
	 * (CARUNITS_PER_TILE) of carried convoy length. Set in simuconf.tab as
	 * revenue_<shipped>_shipped_by_<carrier>, e.g. revenue_road_shipped_by_water.
	 * Booked as way toll: the carried convoy's owner pays it to the carrier's owner when put
	 * ashore, on top of toll_shipping_percentage; nothing is paid between a player's own
	 * convoys. 0 (the default) charges nothing.
	 */
	sint32 shipping_revenue[SHIPPING_REVENUE_SHIPPED_WT_COUNT][SHIPPING_REVENUE_CARRIER_WT_COUNT];

	// multipliers [%] applied on the pakset values of maintenance and running costs
	sint32 maintenance_cost_multiplier_way;
	sint32 maintenance_cost_multiplier_overhead;
	sint32 running_cost_multiplier_vehicle;

	// true if transformers are allowed to built underground
	bool allow_underground_transformers;

	// true if companies can make ways public
	bool disable_make_way_public;

	// if true, convoys waiting for clearance for two months are fined
	bool penalty_wait_for_two_month;

	// revenue per boarding passenger per capacity-unit for halts (0 = disabled)
	sint32 base_revenue_from_halt;
	
	// parameters related to routing of citycars
	uint16 citycar_max_look_forward;
	uint16 citycar_route_weight_crowded;
	uint16 citycar_route_weight_vacant;
	sint16 citycar_route_weight_speed;
	
	// only for trains. If true, trains advance to the end of the platform.
	bool advance_to_end;

	bool first_come_first_serve;

	// flying height calculation method
	bool allow_higher_flight;

	// use route cache
	bool use_route_cache;

	// The flag whether the time based goods routing is enabled for the goods.
	// The array index is the goods category index.
	bool is_time_based_routing_enabled[goods_manager_t::MAX_GOODS_COUNT+1];
	
	// When the amount of waiting goods/passengers exceeds this value,
	// goods are loaded with "nearest first" policy to reduce the calculation load.
	uint32 waiting_limit_for_first_come_first_serve;
	
	// paramters for haltestelle_t::rebuild_connections()
	uint8 routecost_halt;
	uint8 routecost_wait;
	
	// divide a month for departure spacing
	uint16 spacing_shift_divisor;

	// time based goods routing stuff
	// These values are added to the connection weight for each ride.
	uint32 base_waiting_ticks_for_rail_convoi;
	uint32 base_waiting_ticks_for_road_convoi;
	uint32 base_waiting_ticks_for_ship_convoi;
	uint32 base_waiting_ticks_for_air_convoi;

	
	// set default reversing or not, when the next direction is opposite.
	bool default_reverse;

	// can unload cargo even if stop length is too short
	bool allow_unload_longer_convoy;
	
	// Graphical and step offsets for reversing vehicles
	// [direction][offset]: direction order matches ribi_t::dir, offsets are {x, y, length_steps}
	sint8 reverse_base_offsets[8][3];
	
	// can build elevated way over other player's halt
	bool allow_elevated_way_over_others_halt;

	// public player can unlock any player without entering their password
	bool allow_unlock_by_public;

	// transit by foot between overlapping pax stops
	bool transit_by_foot;
	uint32 foot_path_weight;      // added to route cost for walking connection
	uint32 foot_path_time_ticks;  // added to journey time for time-based routing
	// When true, the walking distance from a passenger's origin/destination tile to each
	// candidate halt is included in the route cost so that nearer halts are preferred.
	// When false, all halts within station coverage are treated as equidistant (old behaviour).
	bool walk_cost_to_halt;

public:
	/* the big cost section */
	sint32 maint_building; // normal building

	sint64 cst_multiply_dock;
	sint64 cst_multiply_station;
	sint64 cst_multiply_roadstop;
	sint64 cst_multiply_airterminal;
	sint64 cst_multiply_post;
	sint64 cst_multiply_headquarter;
	sint64 cst_depot_rail;
	sint64 cst_depot_road;
	sint64 cst_depot_ship;
	sint64 cst_depot_air;

	// cost to merge station
	uint32 allow_merge_distant_halt;
	sint64 cst_multiply_merge_halt;

	// alter landscape
	sint64 cst_buy_land;
	sint64 cst_alter_land;
	sint64 cst_alter_climate;
	sint64 cst_set_slope;
	sint64 cst_found_city;
	sint64 cst_multiply_found_industry;
	sint64 cst_remove_tree;
	sint64 cst_multiply_remove_haus;
	sint64 cst_multiply_remove_field;
	sint64 cst_transformer;
	sint64 cst_maintain_transformer;

	// maintainance cost in months to make something public
	sint64 cst_make_public_months;

	// costs for the way searcher
	sint32 way_count_straight;
	sint32 way_count_curve;
	sint32 way_count_double_curve;
	sint32 way_count_90_curve;
	sint32 way_count_slope;
	sint32 way_count_tunnel;
	uint32 way_max_bridge_len;
	sint32 way_count_leaving_road;

	// 0 = empty, otherwise some value from simplay
	uint8 player_type[MAX_PLAYER_COUNT];

	// how fast new AI will built something
	uint32 default_ai_construction_speed;

	// player color suggestions for new games
	bool default_player_color_random;
	uint8 default_player_color[MAX_PLAYER_COUNT][2];

	// remove dummy companies and remove password from abandoned companies
	uint16 remove_dummy_player_months;
	uint16 unprotect_abandoned_player_months;

public:
	/**
	 * If map is read from a heightfield, this is the name of the heightfield.
	 * Set to empty string in order to avoid loading.
	 */
	std::string heightfield;

	settings_t();

	void rdwr(loadsave_t *file);

	void copy_city_road(settings_t const& other);

	// init from this file ...
	void parse_simuconf(tabfile_t& simuconf, sint16& disp_width, sint16& disp_height, sint16& fullscreen, std::string& objfilename);

	// init without screen parameters ...
	void parse_simuconf(tabfile_t& simuconf) {
		sint16 idummy = 0;
		std::string sdummy;

		parse_simuconf(simuconf, idummy, idummy, idummy, sdummy);
	}

	void parse_colours(tabfile_t& simuconf);

	void set_size_x(sint32 g) {size_x=g;}
	void set_size_y(sint32 g) {size_y=g;}
	void set_size(sint32 x, sint32 y) {size_x = x; size_y=y;}
	sint32 get_size_x() const {return size_x;}
	sint32 get_size_y() const {return size_y;}

	sint32 get_map_number() const {return map_number;}

	void set_factory_count(sint32 d) { factory_count=d; }
	sint32 get_factory_count() const {return factory_count;}

	sint32 get_electric_promille() const {return electric_promille;}

	sint32 get_cst_kw_per_credit() const {return cst_kw_per_credit;}

	void set_tourist_attractions( sint32 n ) { tourist_attractions = n; }
	sint32 get_tourist_attractions() const {return tourist_attractions;}

	void set_city_count(sint32 n) {city_count=n;}
	sint32 get_city_count() const {return city_count;}

	void set_mean_citizen_count( sint32 n ) {mean_citizen_count = n;}
	sint32 get_mean_citizen_count() const {return mean_citizen_count;}

	void set_traffic_level(sint32 l) {traffic_level=l;}
	sint32 get_traffic_level() const {return traffic_level;}

	void set_show_pax(bool yesno) {show_pax=yesno;}
	bool get_show_pax() const {return show_pax != 0;}

	sint8 get_maximumheight() const { return world_maximum_height; }
	sint8 get_minimumheight() const { return world_minimum_height; }

	sint32 get_tile_length() const { return tile_length; }

	// computes the default value for tile_length (meters)
	static sint32 calc_default_tile_length();

	sint8 get_groundwater() const {return (sint8)groundwater;}

	double get_max_mountain_height() const {return max_mountain_height;}

	double get_map_roughness() const {return map_roughness;}

	uint16 get_station_coverage() const {return station_coverage_size;}

	/// true for the waytypes which have their own station coverage
	static bool has_station_coverage_wt(waytype_t wt) {
		switch(  wt  ) {
			case road_wt: case track_wt: case water_wt: case monorail_wt: case maglev_wt:
			case tram_wt: case narrowgauge_wt: case air_wt:
				return true;
			default:
				return false;
		}
	}

	/// coverage of a station building with this waytype; invalid_wt (no waytype building) returns get_station_coverage()
	uint16 get_station_coverage(waytype_t wt) const {
		return has_station_coverage_wt(wt) ? station_coverage_size_wt[wt] : station_coverage_size;
	}

	/// coverage applied to sea tiles (not rivers), whatever station tile covers them
	uint16 get_station_coverage_water() const {return station_coverage_size_water;}

	/// the largest coverage of all waytypes and water, i.e. the reach of any station tile
	uint16 get_max_station_coverage() const;

	uint8 get_max_rail_convoi_length() const {return max_rail_convoi_length;}
	uint8 get_max_road_convoi_length() const {return max_road_convoi_length;}
	uint8 get_max_ship_convoi_length() const {return max_ship_convoi_length;}
	uint8 get_max_air_convoi_length() const {return max_air_convoi_length;}

	void set_allow_player_change(char n) {allow_player_change=(uint8)(n);}
	uint8 get_allow_player_change() const {return allow_player_change;}

	void set_use_timeline(char n) {use_timeline=(uint8)(n);}
	uint8 get_use_timeline() const {return use_timeline;}

	void set_starting_year( sint16 n ) { starting_year = n; }
	sint16 get_starting_year() const {return starting_year;}

	void set_starting_month( sint16 n ) { starting_month = n; }
	sint16 get_starting_month() const {return starting_month;}

	sint16 get_bits_per_month() const {return bits_per_month;}

	void set_filename(const char *n) {filename=n;}
	const char* get_filename() const { return filename.c_str(); }

	bool get_beginner_mode() const {return beginner_mode;}

	void set_just_in_time(uint8 b) { just_in_time = b; }
	uint8 get_just_in_time() const {return just_in_time;}

	void rotate90() {
		rotation = (rotation+1)&3;
		set_size( size_y, size_x );
		wind_direction = ribi_t::rotate90(wind_direction);
	}
	uint8 get_rotation() const { return rotation; }

	void set_origin_x(sint16 x) { origin_x = x; }
	void set_origin_y(sint16 y) { origin_y = y; }
	sint16 get_origin_x() const { return origin_x; }
	sint16 get_origin_y() const { return origin_y; }

	bool is_freeplay() const { return freeplay; }
	void set_freeplay( bool f ) { freeplay = f; }

	sint32 get_max_route_steps() const { return max_route_steps; }
	sint32 get_max_choose_route_steps() const { return max_choose_route_steps; }
	sint32 get_max_hops() const { return max_hops; }
	sint32 get_max_transfers() const { return max_transfers; }

	sint64 get_starting_money(sint16 year) const;

	bool get_random_pedestrians() const { return random_pedestrians; }
	void set_random_pedestrians( bool f ) { random_pedestrians = f; }

	sint16 get_special_building_distance() const { return special_building_distance; }

	sint16 get_min_factory_spacing() const { return min_factory_spacing; }
	sint16 get_max_factory_spacing() const { return max_factory_spacing; }
	sint16 get_max_factory_spacing_percent() const { return max_factory_spacing_percentage; }
	sint16 get_crossconnect_factor() const { return crossconnect_factor; }
	bool is_crossconnect_factories() const { return crossconnect_factories; }
	bool is_close_old_factory() const { return close_old_factory; }
	uint16 get_factory_max_years_obsolete() const { return factory_max_years_obsolete; }

	// passenger production extensions (OTRP v65)
	bool is_no_retire_landmark() const { return no_retire_landmark; }
	uint16 get_landmark_max_years_obsolete() const { return landmark_max_years_obsolete; }

	bool is_no_consider_citycar() const { return no_consider_citycar; }
	sint16 get_car_growth_credit() const { return car_growth_credit; }
	sint32 get_car_availability( sint16 year ) const { return get_yearly_value( car_availability_per_year, year ); }
	sint32 get_car_speed( sint16 year ) const { return get_yearly_value( car_speed_per_year, year ); }
	sint32 get_car_fixed_cost_tiles() const { return car_fixed_cost_tiles; }
	sint32 get_car_transfer_penalty_tiles() const { return car_transfer_penalty_tiles; }
	sint32 get_car_crowd_penalty_tiles() const { return car_crowd_penalty_tiles; }
	sint16 get_car_choice_scale() const { return car_choice_scale; }
	sint16 get_car_factor_villages() const { return car_factor_villages; }
	sint16 get_car_factor_cities() const { return car_factor_cities; }
	sint16 get_car_factor_capitals() const { return car_factor_capitals; }
	sint16 get_car_unconnected_factor() const { return car_unconnected_factor; }
	sint16 get_car_congestion_factor() const { return car_congestion_factor; }
	sint32 get_car_congestion_reference() const { return car_congestion_reference; }

	bool is_no_city_decline() const { return no_city_decline; }
	sint32 get_expected_service( sint16 year ) const { return get_yearly_value( expected_service_per_year, year ); }
	sint16 get_decline_service_weight() const { return decline_service_weight; }
	sint16 get_decline_crowd_weight() const { return decline_crowd_weight; }
	sint16 get_decline_job_loss_factor() const { return decline_job_loss_factor; }
	sint16 get_decline_job_loss_months() const { return decline_job_loss_months; }
	sint16 get_decline_grace_years() const { return decline_grace_years; }
	sint32 get_decline_min_population() const { return decline_min_population; }

	bool get_numbered_stations() const { return numbered_stations; }

	sint32 get_stadtauto_duration() const { return stadtauto_duration; }

	sint32 get_beginner_price_factor() const { return beginner_price_factor; }

	const way_desc_t *get_city_road_type( uint16 year );
	const way_desc_t *get_intercity_road_type( uint16 year );

	void set_pak_diagonal_multiplier(uint16 n) { pak_diagonal_multiplier = n; }
	uint16 get_pak_diagonal_multiplier() const { return pak_diagonal_multiplier; }

	int get_name_language_id() const;
	void set_name_language_iso( const char *iso ) {
		language_code_names[0] = iso[0];
		language_code_names[1] = iso[1];
		language_code_names[2] = 0;
	}

	void set_player_type(uint8 i, uint8 t) { player_type[i] = t; }
	uint8 get_player_type(uint8 i) const { return player_type[i]; }

	bool is_separate_halt_capacities() const { return separate_halt_capacities ; }

	// allowed modes are 0,1,2
	enum {
		TO_PREVIOUS = 0,
		TO_TRANSFER,
		TO_DESTINATION
	};
	uint8 get_pay_for_total_distance_mode() const { return pay_for_total_distance ; }

	// do not take people to overcrowded destinations
	bool is_avoid_overcrowding() const { return avoid_overcrowding; }

	// do not allow routes over overcrowded destinations
	bool is_no_routing_over_overcrowding() const { return no_routing_over_overcrowding; }

	// allow overloading
	bool is_allow_overloading() const {return allow_overloading;}
	bool is_overloading_revenue_reduced() const {return overloading_revenue_reduced;}
	bool is_overloading_runningcost_increase() const {return overloading_runningcost_increase;}
	bool is_overloaded_acceleration() const {return overloaded_acceleration;}

	sint16 get_river_number() const { return river_number; }
	sint16 get_min_river_length() const { return min_river_length; }
	sint16 get_max_river_length() const { return max_river_length; }

	// true, if this pak should be used with extensions (default)
	void set_with_private_paks(bool b ) {with_private_paks = b;}
	bool get_with_private_paks() const { return with_private_paks; }

	sint32 get_passenger_factor() const { return passenger_factor; }
	uint16 get_passenger_factor_float() const { return passenger_factor_float; }
	uint16 max_passenger_factor_float() const { return (uint16)100; }

	// town growth stuff
	sint32 get_passenger_multiplier() const { return passenger_multiplier; }
	sint32 get_mail_multiplier() const { return mail_multiplier; }
	sint32 get_goods_multiplier() const { return goods_multiplier; }
	sint32 get_electricity_multiplier() const { return electricity_multiplier; }

	// Also there are size dependent factors (0=no growth)
	sint32 get_growthfactor_small() const { return growthfactor_small; }
	sint32 get_growthfactor_medium() const { return growthfactor_medium; }
	sint32 get_growthfactor_large() const { return growthfactor_large; }

	// the growthfactor threshold  
	sint32 get_growthfactor_small_limit() const { return growthfactor_small_limit; }
	sint32 get_growthfactor_medium_limit() const { return growthfactor_medium_limit; }

	// percentage of passengers for different kinds of trips
	sint16 get_factory_worker_percentage() const { return factory_worker_percentage; }
	sint16 get_tourist_percentage() const { return tourist_percentage; }

	// radius from factories to get workers from towns (usually set to 77 but 1/8 of map size may be meaningful too)
	uint16 get_factory_worker_radius() const { return (uint16)(factory_worker_radius); }

	// any factory will be connected to at least this number of next cities
	sint32 get_factory_worker_minimum_towns() const { return factory_worker_minimum_towns; }
	void set_factory_worker_minimum_towns(sint32 n) { factory_worker_minimum_towns = n; }

	// any factory will be connected to not more than this number of next cities
	uint32 get_factory_worker_maximum_towns() const { return (uint32)(factory_worker_maximum_towns); }
	void set_factory_worker_maximum_towns(uint32 n) { factory_worker_maximum_towns = (sint32)(n); }

	// number of periods for averaging the amount of arrived pax/mail at factories
	uint16 get_factory_arrival_periods() const { return factory_arrival_periods; }

	// whether factory pax/mail demands are enforced
	bool get_factory_enforce_demand() const { return factory_enforce_demand; }

	uint16 get_factory_maximum_intransit_percentage() const { return factory_maximum_intransit_percentage; }

	uint32 get_locality_factor(sint16 year) const;

	// disallow using obsolete vehicles in depot
	bool get_allow_buying_obsolete_vehicles() const { return allow_buying_obsolete_vehicles; }

	bool get_prohibit_too_new() const { return prohibit_too_new; }
	void set_prohibit_too_new(bool b) { prohibit_too_new = b; }

	// forest stuff
	uint8 get_forest_base_size() const { return forest_base_size; }
	uint8 get_forest_map_size_divisor() const { return forest_map_size_divisor; }
	uint8 get_forest_count_divisor() const { return forest_count_divisor; }
	uint16 get_forest_inverse_spare_tree_density() const { return forest_inverse_spare_tree_density; }
	uint8 get_max_no_of_trees_on_square() const { return max_no_of_trees_on_square; }
	uint16 get_tree_climates() const { return tree_climates; }
	uint16 get_no_tree_climates() const { return no_tree_climates; }
	tree_distribution_t get_tree_distribution() const { return (tree_distribution_t)tree_distribution; }
	void set_tree_distribution(tree_distribution_t value) { tree_distribution = value; }

	void set_default_climates();
	sint8 get_climate_borders( sint8 climate, sint8 start_end ) const { return (sint8)climate_borders[climate][start_end]; }

	sint8 get_tropic_humidity() const { return tropic_humidity; }
	sint8 get_desert_humidity() const { return desert_humidity; }
	sint8 get_climate_temperature_borders( sint8 border ) const { return climate_temperature_borders[border]; }

	climate_generate_t get_climate_generator() const { return climate_generator; }
	void set_climate_generator(climate_generate_t generator) { climate_generator = generator; }

	sint8 get_moisture() const { return moisture;  }
	sint8 get_moisture_water() const { return moisture_water;  }
	sint16 get_winter_snowline() const { return winter_snowline; }

	sint8 get_lakeheight() const { return lake_height; }
	void set_lakeheight(sint8 h) { lake_height = h; }

	/// Wind is coming from this direction
	ribi_t::ribi get_wind_dir() const { return wind_direction;  }
	ribi_t::ribi get_approach_dir() const { return wind_direction | ribi_t::rotate90(wind_direction);  }

	sint8 get_patch_size_percentage() const { return patch_size_percentage; }

	uint32 get_industry_increase_every() const { return industry_increase; }
	void set_industry_increase_every( uint32 n ) { industry_increase = n; }
	uint32 get_minimum_city_distance() const { return minimum_city_distance; }

	sint16 get_used_vehicle_reduction() const { return used_vehicle_reduction; }

	void set_player_color_to_default( player_t *player ) const;
	void set_default_player_color(uint8 player_nr, uint8 color1, uint8 color2);

	// usually only used in network mode => no need to set them!
	uint32 get_random_counter() const { return random_counter; }
	uint32 get_frames_per_second() const { return frames_per_second; }
	uint32 get_frames_per_step() const { return frames_per_step; }
	uint32 get_server_frames_ahead() const { return server_frames_ahead; }

	bool is_drive_left() const { return drive_on_left; }
	bool is_signals_left() const { return signals_on_left; }
	bool get_signal_reverse_front_back() const { return signal_reverse_front_back; }
	bool get_roadsign_reverse_front_back() const { return roadsign_reverse_front_back; }

	sint32 get_way_toll_runningcost_percentage() const { return way_toll_runningcost_percentage; }
	sint32 get_way_toll_waycost_percentage() const { return way_toll_waycost_percentage; }
	sint32 get_toll_shipping_percentage() const { return toll_shipping_percentage; }
	sint32 get_shipping_income_percentage() const { return shipping_income_percentage; }
	/// revenue [1/100 credit per tile per tile of convoy length] for a `shipped` convoy aboard a `carrier`
	sint32 get_shipping_revenue(waytype_t shipped, waytype_t carrier) const;
	/// index into shipping_revenue for a waytype, or -1 if it has none (air can only be a carrier)
	static sint8 get_shipping_revenue_wt_index(waytype_t wt);
	/// simuconf.tab key (and settings dialog label) for a shipping_revenue entry
	static const char *get_shipping_revenue_name(uint8 shipped_idx, uint8 carrier_idx);

	sint32 get_maintenance_cost_multiplier_way() const { return maintenance_cost_multiplier_way; }
	sint32 get_maintenance_cost_multiplier_overhead() const { return maintenance_cost_multiplier_overhead; }
	sint32 get_running_cost_multiplier_vehicle() const { return running_cost_multiplier_vehicle; }

	sint32 get_bonus_basefactor() const { return bonus_basefactor; }

	bool get_allow_underground_transformers() const { return allow_underground_transformers; }
	bool get_disable_make_way_public() const { return disable_make_way_public; }

	bool get_penalty_wait_for_two_month() const { return penalty_wait_for_two_month; }

	sint32 get_base_revenue_from_halt() const { return base_revenue_from_halt; }

	uint32 get_allow_merge_distant_halt() const { return allow_merge_distant_halt; }

	uint16 get_remove_dummy_player_months() const { return remove_dummy_player_months; }
	uint16 get_unprotect_abandoned_player_months() const { return unprotect_abandoned_player_months; }

	uint8 get_way_height_clearance() const { return way_height_clearance; }
	void set_way_height_clearance( uint8 n ) { way_height_clearance = n; }

	uint32 get_default_ai_construction_speed() const { return default_ai_construction_speed; }
	void set_default_ai_construction_speed( uint32 n ) { default_ai_construction_speed = n; }
	
	uint16 get_citycar_max_look_forward() const { return citycar_max_look_forward; }
	citycar_routing_param_t get_citycar_routing_param() const;
	
	bool get_advance_to_end() const { return advance_to_end; }
	void set_advance_to_end(bool b) { advance_to_end = b; }

	bool get_first_come_first_serve() const { return first_come_first_serve; }
	void set_first_come_first_serve(bool b) { first_come_first_serve = b; }
	bool get_first_come_first_serve(uint16 goods_catg_index) const
		{ return first_come_first_serve || get_time_based_routing_enabled(goods_catg_index); }
	uint32 get_waiting_limit_for_first_come_first_serve() const 
		{ return waiting_limit_for_first_come_first_serve; }

	bool get_allow_higher_flight() const { return allow_higher_flight; }
	void set_allow_higher_flight(const bool y) { allow_higher_flight=y; }
	
	uint8 get_routecost_halt() const { return routecost_halt; }
	uint8 get_routecost_wait() const { return routecost_wait; }
	
	uint16 get_spacing_shift_divisor() const { return spacing_shift_divisor; }

	uint32 get_base_waiting_ticks(waytype_t waytype) const;
	bool get_time_based_routing_enabled(uint16 goods_catg_index) const { return is_time_based_routing_enabled[goods_catg_index]; }
	void set_time_based_routing_enabled(uint16 goods_catg_index, bool is_on) {
		is_time_based_routing_enabled[goods_catg_index] = is_on; 
	}
	// get default reverse
	bool is_default_reverse() const {return default_reverse;}
	// allow unload longer convoy
	bool is_allow_unload_longer_convoy() const { return allow_unload_longer_convoy; }
	// get reverse base offsets for a given direction
	const sint8* get_reverse_base_offsets(uint8 dir) const { return reverse_base_offsets[dir]; }

	bool get_allow_elevated_way_over_others_halt() const { return allow_elevated_way_over_others_halt; }
	void set_allow_elevated_way_over_others_halt(bool b) { allow_elevated_way_over_others_halt = b; }

	bool get_allow_unlock_by_public() const { return allow_unlock_by_public; }
	void set_allow_unlock_by_public(bool y) { allow_unlock_by_public = y; }

	bool is_using_route_cache() const { return use_route_cache; }

	bool is_transit_by_foot() const { return transit_by_foot; }
	void set_transit_by_foot(bool v) { transit_by_foot = v; }
	uint32 get_foot_path_weight() const { return foot_path_weight; }
	void set_foot_path_weight(uint32 v) { foot_path_weight = v; }
	uint32 get_foot_path_time_ticks() const { return foot_path_time_ticks; }
	void set_foot_path_time_ticks(uint32 v) { foot_path_time_ticks = v; }
	bool is_walk_cost_to_halt() const { return walk_cost_to_halt; }
	void set_walk_cost_to_halt(bool v) { walk_cost_to_halt = v; }

	void set_use_route_cache(bool b) { use_route_cache = b; }
};

#endif
