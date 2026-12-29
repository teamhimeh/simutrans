/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef BAUER_HAUSBAUER_H
#define BAUER_HAUSBAUER_H


#include "../descriptor/building_desc.h"
#include "../dataobj/koord3d.h"
#include "../halthandle_t.h"
#include "../simtypes.h"
#include "../tpl/vector_tpl.h"
#include "../tpl/stringhashtable_tpl.h"

class gebaeude_t;
class grund_t;
class karte_ptr_t;
class player_t;
class tool_selector_t;

/**
 * This class deals with building single- and multi-tile buildings. It knows the descriptions
 * of (nearly) all buildings as regards type, height, size, images and animations.
 * To be able to build a new house the house description must be registered by register_desc().
 *
 * To ensure all monuments are only present once per map, there is a list
 * which monuments have been built and which not.
 * There's no need to construct an instance since everything is static here.
 */
class hausbauer_t
{
private:
	static sint16 largest_city_building_area;

	static vector_tpl<const building_desc_t*> attractions_land;  ///< Sights outside of cities
	static vector_tpl<const building_desc_t*> attractions_city;  ///< Sights within cities
	static vector_tpl<const building_desc_t*> townhalls;         ///< Town halls
	static vector_tpl<const building_desc_t*> monuments;         ///< All monuments
	static vector_tpl<const building_desc_t*> unbuilt_monuments; ///< All unbuilt monuments
	static vector_tpl<const building_desc_t*> headquarters;      ///< Company headquarters
	static vector_tpl<const building_desc_t*> station_building;  ///< All station buildings

	/// @returns a random entry from @p list
	static const building_desc_t* get_random_desc(vector_tpl<const building_desc_t*>& list, uint16 time, bool ignore_retire, climate cl);

	/// our game world
	static karte_ptr_t welt;

public:
	static sint16 get_largest_city_building_area() { return largest_city_building_area; }

	/// description for elevated monorail (mandatory description)
	static const building_desc_t* elevated_foundation_desc;

	/**
	 * Finds a station building enabling pax/mail/goods for the AI.
	 * If @p time == 0 the timeline will be ignored.
	 * @param enables station enabled flags (see haltestelle_t::station_goods_type)
	 * @returns a random station that can be built above ground.
	 */
	static const building_desc_t* get_random_station(const building_desc_t::btype utype, const waytype_t wt, const uint16 time, const uint8 enables);

	/// Finds and returns the tile at position @p idx
	static const building_tile_desc_t* find_tile(const char* name, int idx);

	/// @returns the house description with name @p name
	static const building_desc_t* get_desc(const char *name);

	/// @returns the full descriptor table (for iterating all registered buildings)
	static const stringhashtable_tpl<const building_desc_t *>& get_desc_table();

	/**
	 * Registers the house description so the house can be built in-game.
	 * @returns true
	 */
	static bool register_desc(building_desc_t *desc);

	/// Sorts all house descriptions into their respective lists.
	static bool successfully_loaded();

	/**
	 * Fills menu with icons of buildings of a given waytype.
	 * This is needed for station extensions and headquarters.
	 */
	static void fill_menu(tool_selector_t* tool_selector, building_desc_t::btype, waytype_t wt, sint16 sound_ok);

	/// @returns a random commercial building matching the requirements.
	static const building_desc_t* get_commercial(int level, uint16 time, climate c, uint32 clusters, koord minsize, koord maxsize, vector_tpl<const building_desc_t*>* exclude = nullptr, bool turnable_only = false );

	/// @returns a random industrial building matching the requirements.
	static const building_desc_t* get_industrial(int level, uint16 time, climate cl, uint32 clusters, koord minsize, koord maxsize, vector_tpl<const building_desc_t*>* exclude = nullptr, bool turnable_only = false );

	/// @returns a random residential building matching the requirements.
	static const building_desc_t* get_residential(int level, uint16 time, climate cl, uint32 clusters, koord minsize, koord maxsize, vector_tpl<const building_desc_t*>* exclude = nullptr, bool turnable_only = false );

	/// @returns headquarters with level @p level (takes the first matching one)
	static const building_desc_t* get_headquarters(int level, uint16 time);

	/// @returns a random tourist attraction matching the requirements.
	static const building_desc_t* get_random_attraction(uint16 time, bool ignore_retire, climate cl)
	{
		return get_random_desc(attractions_land, time, ignore_retire, cl);
	}

	/// @returns a random unbuilt monument.
	static const building_desc_t* get_random_monument(uint16 time = 0)
	{
		return get_random_desc(unbuilt_monuments, time, false, MAX_CLIMATES);
	}

	/**
	 * Tells the house builder a new map is being loaded or generated.
	 * In this case the list of unbuilt monuments must be refilled
	 * to ensure each monument is only present once per map.
	 */
	static void new_world();

	/// @returns true if this monument has not yet been built.
	static bool is_valid_monument(const building_desc_t* desc) { return unbuilt_monuments.is_contained(desc); }

	/// Tells the house builder a monument has been built.
	static void monument_erected(const building_desc_t* desc) { unbuilt_monuments.remove(desc); }

	/// Called for a city attraction or a town hall with a certain number of inhabitants (bev).
	static const building_desc_t* get_special(uint32 bev, building_desc_t::btype utype, uint16 time, bool ignore_retire, climate cl);

	/**
	 * Removes an arbitrary building.
	 * It will also take care of factories and foundations.
	 * @param player the player wanting to remove the building.
	 */
	static void remove(player_t *player, gebaeude_t *gb);

	/**
	 * Main function to build all non-traffic buildings, including factories.
	 * Building size can be larger than 1x1.
	 * Also the underlying ground will be changed to foundation.
	 * @param param if building a factory, pointer to the factory,
	 *              if building a stop, pointer to the halt handle.
	 * Can only build houses on map ground!
	 *
	 * @return The first built part of the building. Usually at @p pos, if this
	 *         building tile is not empty.
	 */
	static gebaeude_t* build(player_t* player, koord pos, int layout, const building_desc_t* desc, void* param = NULL);

	/**
	 * Build all kind of stops and depots. The building size must be 1x1.
	 * Stations with layout>4 may change the layout of neighbouring buildings. (->end of rail platforms)
	 * @param param if building a stop, pointer to the halt handle
	 */
	static gebaeude_t* build_station_extension_depot(player_t* player, koord3d pos, int layout, const building_desc_t* desc, void* param = NULL);
	
	// Build a stop on a digonal way tile. Use this only when the way of pos is diagonal.
	// desc has to have 48 layouts.
	static gebaeude_t* build_station_on_diagonal_way(player_t* player, koord3d pos, const building_desc_t* desc, const ribi_t::ribi way_connection, halthandle_t halt);

	// Build a stop on a closed diagonal tile (two disjoint diagonal legs @p leg1 and @p leg2 of
	// the stop's waytype): one building with a platform image for each leg (see gebaeude_t::get_tile2()).
	// desc has to have 48 layouts.
	static gebaeude_t* build_station_on_closed_diagonal(player_t* player, koord3d pos, const building_desc_t* desc, const ribi_t::ribi leg1, const ribi_t::ribi leg2, halthandle_t halt);

	// Build a stop on a sloped way tile.
	// Slope image offsets per flat pattern: N/W single=+48, S/E single=+64, N/W double=+80, S/E double=+96.
	// If the descriptor does not have slope images the flat layout is used unchanged.
	static gebaeude_t* build_station_on_slope_way(player_t* player, koord3d pos, int layout, const building_desc_t* desc, halthandle_t halt);

	// Build a stop on a flat, isolated way tile (way ribi is ribi_t::none).
	// The stop is not connected to anything, so @p layout is used as is (no end bits are
	// derived from neighbours and the neighbouring stops are not changed).
	// Default layout: 0 (two layouts) or 6 (isolated NS, both ends) for more layouts.
	static gebaeude_t* build_station_on_isolated_way(player_t* player, koord3d pos, int layout, const building_desc_t* desc, halthandle_t halt);

	/**
	 * Next layout of a stop on an isolated way when rotated by the rotate tool:
	 * 0 <-> 1 (two layouts), 6 <-> 7 (eight layouts), 6 -> 15 -> 14 -> 7 -> 6 (16 and more layouts).
	 */
	static uint8 get_next_isolated_station_layout(const building_desc_t* desc, uint8 layout);

	/// @returns house list of type @p typ
	static const vector_tpl<const building_desc_t *> *get_list(building_desc_t::btype typ);

	/// @returns city building list of type @p typ (res/com/ind)
	static const vector_tpl<const building_desc_t *> *get_citybuilding_list(building_desc_t::btype  typ);

	/**
	 * Removes all objects from a building tile which must not share a tile with a building.
	 * Kept are: @p keep (the building of this tile), power lines/transformers, bridge pillars,
	 * labels, smoke and moving objects (vehicles). Trees etc. are deleted. Other buildings are removed
	 * completely (all their tiles, using remove()), so no broken pieces of them remain.
	 * If @p keep is NULL, the ground @p gr may be replaced (natural ground restored): look it up again.
	 * Tiles with ways are not touched (stops have their own rules).
	 * @param keep the building to keep on this tile, may be NULL (i.e. before a new building is placed)
	 * @return number of removed objects
	 */
	static uint32 remove_invalid_objects_on_building_tile(grund_t *gr, const gebaeude_t *keep, player_t *player);

	/**
	 * Same as remove_invalid_objects_on_building_tile() for all tiles of the building @p gb
	 * (any kind: city building, factory, townhall, headquarters, ...), if it is a multitile building.
	 * Use after the tiles of an existing building were changed in place (upgrade, rotation, ...).
	 * @return number of removed objects
	 */
	static uint32 remove_invalid_objects_on_multitile_building(const gebaeude_t *gb, player_t *player);

	/**
	 * @return true if there are ways on this ground. Also finds way objects
	 * which were moved onto a foundation (without the has_way flags of the ground).
	 */
	static bool has_way_objects(const grund_t *gr);

	/**
	 * Called after loading (after all objects are finished):
	 * checks all tiles of multitile buildings and of townhalls, factories, attractions, monuments
	 * and headquarters (any size): corrects their way flags and removes invalid objects there.
	 */
	static void cleanup_multitile_buildings_finish_rd();

	// The platform face bit (8) for a stop next to the stop with layout @p nb_layout,
	// so that both platforms are on the same side of the track.
	// @p dir : direction between the two stops
	// @p own_leg : the bend of the other stop if it is on a diagonal way, otherwise ribi_t::none
	static uint8 get_neighbour_platform_face( uint8 nb_layout, ribi_t::ribi dir, ribi_t::ribi own_leg );

private:
	// Layout of a stop on the diagonal leg @p way_connection at @p pos. Also clears the
	// end bits of the neighbouring stops along this leg.
	static uint8 calc_diagonal_station_layout(koord3d pos, const ribi_t::ribi way_connection);

	static gebaeude_t* build_station_extension_depot_with_complete_layout_bits(player_t* player, koord3d pos, int layout, const building_desc_t* desc, void* param);
};

#endif
