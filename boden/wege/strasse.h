/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef BODEN_WEGE_STRASSE_H
#define BODEN_WEGE_STRASSE_H


#include "weg.h"

// number of different traffic directions
#define MAX_WAY_STAT_DIRECTIONS 2

class vehicle_base_t;

/**
 * Cars are able to drive on roads.
 */
class strasse_t : public weg_t
{
public:
	static bool show_masked_ribi;
	static bool show_reservations;
	
	enum {
		AVOID_CITYROAD   = 1U << 0, // this street avoid becoming cityroad.
		CITYCAR_NO_ENTRY = 1U << 1, // citycar cannot enter this road.
		USE_GIVEN_HEIGHT = 1U << 2, // this flag is used only for construction
		NO_BUILDING      = 1U << 3, // no building can be built adjacent to this road
		ALLOW_BRANCH_CITYROAD = 1U << 4, // allow branch cityroad from avoid-cityroad
		PEDESTRIAN_NO_ENTRY	  = 1U << 5, // pedestrian cannot enter this road.
		CITYCAR_NO_TARGET     = 1U << 6  // citycars are not generated on this road and do not choose it as their destination.
	};

private:
	/**
	* @author THLeaderH
	*/
	overtaking_mode_t overtaking_mode;

	/**
	* Mask used by oneway_mode road
	* @author THLeaderH
	*/
	uint8 ribi_mask_oneway:4;
	
	/**
	* strasse_t specific flags
	* @author THLeaderH
	*/
	uint8 street_flags;

	/**
	* 0 = calculate automatically
	* 1 = north-south traffic has priority
	* 2 = east-west traffic has priority
	* @author THLeaderH
	*/
	uint8 prior_direction_setting;

	/**
	* array for statistical values
	* store directional statistics to calculate prior_direction
	* direction: 0 = north-south, 1 = east-west
	*/
	sint16 directional_statistics[MAX_WAY_STAT_MONTHS][MAX_WAY_STATISTICS][MAX_WAY_STAT_DIRECTIONS];

	void init_statistics() OVERRIDE;

	bool way_building;
	
	/**
	* tile reservation system
	* to prevent a grid-lock in an intersection...
	* This does not support citycars!
	* A tile is devided into 4 small rectangles.
	*        N
	*   -----------
	*  |     |     |
	*  |  0  |  1  |
	* W|-----|-----|  E
	*  |  2  |  3  |
	*  |     |     |
	*   -----------
	*        S
	*
	* @author THLeaderH
	*/
	vehicle_base_t* reserved_by[4];

public:
	static const way_desc_t *default_strasse;

	strasse_t(loadsave_t *file);
	strasse_t();

	inline waytype_t get_waytype() const OVERRIDE {return road_wt;}

	void set_gehweg(bool janein);

	void rdwr(loadsave_t *file) OVERRIDE;

	/**
	* Overtaking mode (declared in simtypes.h)
	* halt_mode = vehicles can stop on passing lane
	* oneway_mode = condition for one-way road
	* twoway_mode = condition for two-way road
	* loading_only_mode = overtaking a loading convoy only
	* prohibited_mode = overtaking is completely forbidden
	* inverted_mode = vehicles can go only on passing lane
	* exclusive_area_mode = drives like prohibited_mode, only one convoy at a time in the connected area
	* passing_lane_stop_only_mode = drives like prohibited_mode, but a convoy may stop on the passing lane
	*
	* The last two are restrictions on top of prohibited_mode and are mapped onto it here, so that
	* the ordering comparisons all over the driving logic keep working. Everything that shows, saves
	* or builds a mode has to use get_overtaking_mode_raw() instead.
	* @author teamhimeH
	*/
	overtaking_mode_t get_overtaking_mode() const { return effective_overtaking_mode(overtaking_mode); };
	overtaking_mode_t get_overtaking_mode_raw() const { return overtaking_mode; };
	void set_overtaking_mode(overtaking_mode_t o) { overtaking_mode = o; };

	void set_ribi_mask_oneway(ribi_t::ribi ribi) { ribi_mask_oneway = (uint8)ribi; }
	// used in wegbauer. param @allow is ribi in which vehicles can go. without this, ribi cannot be updated correctly at intersections.
	void update_ribi_mask_oneway(ribi_t::ribi mask, ribi_t::ribi allow);
	ribi_t::ribi get_ribi_mask_oneway() const { return (ribi_t::ribi)ribi_mask_oneway; }
	// ribi_mask_oneway when it is in effect (oneway_mode or halt_mode), ribi_t::none otherwise
	ribi_t::ribi get_active_ribi_mask_oneway() const { return overtaking_mode<=oneway_mode ? get_ribi_mask_oneway() : (ribi_t::ribi)ribi_t::none; }
	virtual ribi_t::ribi get_ribi() const OVERRIDE;

	virtual void rotate90() OVERRIDE;

	void book(int amount, way_statistics type, ribi_t::ribi dir);
	void new_month() OVERRIDE;

	void set_way_building(bool yesno) {way_building = yesno;}

	image_id get_front_image() const OVERRIDE;
	
	virtual FLAGGED_PIXVAL get_outline_colour() const OVERRIDE;
	/*
	 * to show reservations if needed
	 */
	virtual image_id get_outline_image() const OVERRIDE { return weg_t::get_image(); }

	// related to tile reservation system
	// return true if succeeded
	bool reserve(vehicle_base_t* r, bool is_overtaking, koord3d pos_prev, koord3d pos_next);
	bool unreserve(vehicle_base_t* r);
	void unreserve_all();
	bool is_reserved_by_others(vehicle_base_t* r, bool is_overtaking, koord3d pos_prev, koord3d pos_next);
	// The first vehicle whose reservation conflicts with the given transit, or NULL if there is none.
	// Lets a caller decide that a particular blocker is acceptable after reserve() refused.
	vehicle_base_t* get_reserver(vehicle_base_t* r, bool is_overtaking, koord3d pos_prev, koord3d pos_next) const;
	
	uint8 get_street_flag() const { return street_flags; }
	void set_street_flag(uint8 s) { street_flags = s; }
	bool get_avoid_cityroad() const { return street_flags&AVOID_CITYROAD; }
	void set_avoid_cityroad(bool s) { s ? street_flags |= AVOID_CITYROAD : street_flags &= ~AVOID_CITYROAD; }
	bool get_citycar_no_entry() const { return street_flags&CITYCAR_NO_ENTRY; }
	void set_citycar_no_entry(bool s) { s ? street_flags |= CITYCAR_NO_ENTRY : street_flags &= ~CITYCAR_NO_ENTRY; }
	bool get_pedestrian_no_entry() const { return street_flags&PEDESTRIAN_NO_ENTRY; }
	void set_pedestrian_no_entry(bool s) { s ? street_flags |= PEDESTRIAN_NO_ENTRY : street_flags &= ~PEDESTRIAN_NO_ENTRY; }

	bool get_allow_branch_cityroad() const { return street_flags&ALLOW_BRANCH_CITYROAD; }
	void set_allow_branch_cityroad(bool s) { s ? street_flags |= ALLOW_BRANCH_CITYROAD : street_flags &= ~ALLOW_BRANCH_CITYROAD; }

	bool get_no_building() const { return street_flags&NO_BUILDING; }
	void set_no_building(bool s) { s ? street_flags |= NO_BUILDING : street_flags &= ~NO_BUILDING; }

	bool get_citycar_no_target() const { return street_flags&CITYCAR_NO_TARGET; }
	void set_citycar_no_target(bool s) { s ? street_flags |= CITYCAR_NO_TARGET : street_flags &= ~CITYCAR_NO_TARGET; }
	// a road which citycars do not enter is never a citycar target, regardless of CITYCAR_NO_TARGET
	bool is_citycar_target_allowed() const { return (street_flags&(CITYCAR_NO_TARGET|CITYCAR_NO_ENTRY))==0; }


};


/**
 * The road on the tile at @p pos, or NULL when there is no tile there or the tile carries no
 * road. Road logic all over the game looks a road up by position and then dereferences it right
 * away, but a road is not guaranteed to be there: a convoy aboard a carrier reports the
 * carrier's tile (water!), a convoy in a depot reports its home depot, a way can be missing or
 * mismatched after loading an old savegame, and a way can be removed under a standing vehicle.
 * Dereferencing the NULL then crashes inside strasse_t::get_overtaking_mode(), which is where
 * such a bug surfaces because that accessor is what the caller usually wants first.
 */
strasse_t *strasse_at(const koord3d &pos);

#endif
