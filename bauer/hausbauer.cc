/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include <string.h>

#include "../descriptor/building_desc.h"
#include "../descriptor/skin_desc.h"
#include "../descriptor/spezial_obj_tpl.h"

#include "../boden/boden.h"
#include "../boden/wasser.h"
#include "../boden/fundament.h"
#include "../boden/wege/weg.h"

#include "../dataobj/ribi.h"
#include "../dataobj/scenario.h"

#include "../obj/leitung2.h"
#include "../obj/tunnel.h"
#include "../obj/zeiger.h"

#include "../gui/minimap.h"
#include "../gui/tool_selector.h"

#include "../simcity.h"
#include "../simdebug.h"
#include "../simdepot.h"
#include "../simfab.h"
#include "../simhalt.h"
#include "../utils/simrandom.h"
#include "../simtool.h"
#include "../simworld.h"
#include "../tpl/stringhashtable_tpl.h"
#include "../tpl/weighted_vector_tpl.h"
#include "../tpl/vector_tpl.h"
#include "hausbauer.h"

karte_ptr_t hausbauer_t::welt;

/*
 * The different building groups are sorted into separate lists
 */
static vector_tpl<const building_desc_t*> city_residential;        ///< residential buildings (res)
static vector_tpl<const building_desc_t*> city_commercial;     ///< commercial buildings  (com)
static vector_tpl<const building_desc_t*> city_industry;   ///< industrial buildings  (ind)

vector_tpl<const building_desc_t *> hausbauer_t::attractions_land;
vector_tpl<const building_desc_t *> hausbauer_t::attractions_city;
vector_tpl<const building_desc_t *> hausbauer_t::townhalls;
vector_tpl<const building_desc_t *> hausbauer_t::monuments;
vector_tpl<const building_desc_t *> hausbauer_t::unbuilt_monuments;

/**
 * List of all registered house descriptors.
 * Allows searching for a desc by its name
 */
static stringhashtable_tpl<const building_desc_t*> desc_table;

const building_desc_t *hausbauer_t::elevated_foundation_desc = NULL;
vector_tpl<const building_desc_t *> hausbauer_t::station_building;
vector_tpl<const building_desc_t *> hausbauer_t::headquarters;

/// special objects directly needed by the program
static special_obj_tpl<building_desc_t> const special_objects[] = {
	{ &hausbauer_t::elevated_foundation_desc,   "MonorailGround" },
	{ NULL, NULL }
};


sint16 hausbauer_t::largest_city_building_area = 1;


/**
 * Compares house descriptors.
 * Order of comparison:
 *  -# by level
 *  -# by name
 * @return true if @p a < @p b
 */
static bool compare_building_desc(const building_desc_t* a, const building_desc_t* b)
{
	int diff = a->get_level() - b->get_level();
	if (diff == 0) {
		/* As a last resort, sort by name to avoid ambiguity */
		diff = strcmp(a->get_name(), b->get_name());
	}
	return diff < 0;
}


/**
 * Compares headquarters.
 * Order of comparison:
 *  -# by level
 *  -# by name
 * @return true if @p a < @p b
 */
static bool compare_hq_desc(const building_desc_t* a, const building_desc_t* b)
{
	// the headquarters level is in the extra-variable
	int diff = a->get_extra() - b->get_extra();
	if (diff == 0) {
		diff = a->get_level() - b->get_level();
	}
	if (diff == 0) {
		/* As a last resort, sort by name to avoid ambiguity */
		diff = strcmp(a->get_name(), b->get_name());
	}
	return diff < 0;
}


/**
 * Compares stations.
 * Order of comparison:
 *  -# by good category
 *  -# by capacity
 *  -# by level
 *  -# by name
 * @return true if @p a < @p b
 */
static bool compare_station_desc(const building_desc_t* a, const building_desc_t* b)
{
	int diff = a->get_enabled() - b->get_enabled();
	if(  diff == 0  ) {
		diff = a->get_capacity() - b->get_capacity();
	}
	if(  diff == 0  ) {
		diff = a->get_level() - b->get_level();
	}
	if(  diff == 0  ) {
		/* As a last resort, sort by name to avoid ambiguity */
		diff = strcmp(a->get_name(), b->get_name());
	}
	return diff < 0;
}


bool hausbauer_t::successfully_loaded()
{
	FOR(stringhashtable_tpl<building_desc_t const*>, const& i, desc_table) {
		building_desc_t const* const desc = i.value;

		// derive height_clearance from tile artwork if the .dat did not set it explicitly
		const_cast<building_desc_t*>(desc)->calc_height_clearance();

		// now insert the desc into the correct list.
		if(  desc->is_city_building()  ) {
			if(  desc->get_x()>3 || desc->get_y()>3  ) {
				dbg->fatal( "hausbauer_t::successfully_loaded()", "maximum city building size (3x3) but %s is (%ix%i)", desc->get_name(), desc->get_x(), desc->get_y() );
			}
			if(  desc->get_area() > largest_city_building_area  ) {
				largest_city_building_area = desc->get_area();
			}
		}
		switch(desc->get_type()) {
			case building_desc_t::city_res:
				city_residential.insert_ordered(desc,compare_building_desc);
				break;
			case building_desc_t::city_ind:
				city_industry.insert_ordered(desc,compare_building_desc);
				break;
			case building_desc_t::city_com:
				city_commercial.insert_ordered(desc,compare_building_desc);
				break;

			case building_desc_t::monument:
				monuments.insert_ordered(desc,compare_building_desc);
				break;
			case building_desc_t::attraction_land:
				attractions_land.insert_ordered(desc,compare_building_desc);
				break;
			case building_desc_t::headquarters:
				headquarters.insert_ordered(desc,compare_hq_desc);
				break;
			case building_desc_t::townhall:
				townhalls.insert_ordered(desc,compare_building_desc);
				break;
			case building_desc_t::attraction_city:
				attractions_city.insert_ordered(desc,compare_building_desc);
				break;

			case building_desc_t::factory:
				break;

			case building_desc_t::dock:
			case building_desc_t::flat_dock:
			case building_desc_t::depot:
			case building_desc_t::generic_stop:
			case building_desc_t::generic_extension:
				station_building.insert_ordered(desc,compare_station_desc);
				break;

			case building_desc_t::others:
				if(strcmp(desc->get_name(),"MonorailGround")==0) {
					// foundation for elevated ways
					elevated_foundation_desc = desc;
					break;
				}
				/* FALLTHROUGH */

			default:
				// obsolete object, usually such pak set will not load properly anyway (old objects should be caught before!)
				dbg->error("hausbauer_t::successfully_loaded()","unknown subtype %i of \"%s\" ignored",desc->get_type(), desc->get_name());
		}
	}

	// now sort them according level
	warn_missing_objects(special_objects);
	return true;
}


bool hausbauer_t::register_desc(building_desc_t *desc)
{
	::register_desc(special_objects, desc);

	// avoid duplicates with same name
	const building_desc_t *old_desc = desc_table.get(desc->get_name());
	if(old_desc) {
		// do not overlay existing factories if the new one is not a factory
		dbg->doubled( "building", desc->get_name() );
		if (old_desc->is_factory()  &&  !desc->is_factory()) {
			dbg->error( "hausbauer_t::register_desc()", "Object %s could not be registered since it would overlay an existing factory building!", desc->get_name() );
			delete desc;
			return false;
		}
		desc_table.remove(desc->get_name());
		tool_t::general_tool.remove( old_desc->get_builder() );
		delete old_desc->get_builder();
		delete old_desc;
	}

	// probably needs a tool if it has a cursor
	const skin_desc_t *sd = desc->get_cursor();
	if(  sd  &&  sd->get_image_id(1)!=IMG_EMPTY) {
		tool_t *tool;
		if(  desc->get_type()==building_desc_t::depot  ) {
			tool = new tool_build_depot_t();
		}
		else if(  desc->get_type()==building_desc_t::headquarters  ) {
			tool = new tool_headquarter_t();
		}
		else {
			tool = new tool_build_station_t();
		}
		tool->set_icon( desc->get_cursor()->get_image_id(1) );
		tool->cursor = desc->get_cursor()->get_image_id(0),
		tool->set_default_param(desc->get_name());
		tool_t::general_tool.append( tool );
		desc->set_builder( tool );
	}
	else {
		desc->set_builder( NULL );
	}
	desc_table.put(desc->get_name(), desc);

	/* Supply the tiles with a pointer back to the matching description.
	 * This is necessary since each building consists of separate tiles,
	 * even if it is part of the same description (building_desc_t)
	 */
	const int max_index = desc->get_all_layouts()*desc->get_size().x*desc->get_size().y;
	for( int i=0;  i<max_index;  i++  ) {
		const_cast<building_tile_desc_t *>(desc->get_tile(i))->set_desc(desc);
	}

	return true;
}


void hausbauer_t::fill_menu(tool_selector_t* tool_selector, building_desc_t::btype btype, waytype_t wt, sint16 /*sound_ok*/)
{
	// check if scenario forbids this
	uint16 toolnr = 0;
	switch(btype) {
		case building_desc_t::depot:
			toolnr = TOOL_BUILD_DEPOT | GENERAL_TOOL;
			break;
		case building_desc_t::dock:
		case building_desc_t::flat_dock:
		case building_desc_t::generic_stop:
		case building_desc_t::generic_extension:
			toolnr = TOOL_BUILD_STATION | GENERAL_TOOL;
			break;
		default:
			break;
	}
	if(  toolnr > 0  &&  !welt->get_scenario()->is_tool_allowed(welt->get_active_player(), toolnr, wt)  ) {
		return;
	}

	const uint16 time = welt->get_timeline_year_month();
	DBG_DEBUG("hausbauer_t::fill_menu()","maximum %i",station_building.get_count());

	FOR(  vector_tpl<building_desc_t const*>,  const desc,  station_building  ) {
//		DBG_DEBUG("hausbauer_t::fill_menu()", "try to add %s (%p)", desc->get_name(), desc);
		if(  desc->get_type()==btype  &&  desc->get_builder()  &&  (btype==building_desc_t::headquarters  ||  desc->get_extra()==(uint16)wt)  ) {
			if(  desc->is_available(time)  ) {
				tool_selector->add_tool_selector( desc->get_builder() );
			}
		}
	}
}


void hausbauer_t::new_world()
{
	unbuilt_monuments.clear();
	FOR(vector_tpl<building_desc_t const*>, const i, monuments) {
		unbuilt_monuments.append(i);
	}
}


// Collects all parts of the building gb. Unlike gebaeude_t::get_tile_list() this also finds
// parts which are not the first building of their tile (i.e. hidden below another building).
static void collect_building_parts(const gebaeude_t *gb, vector_tpl<gebaeude_t *> &parts, vector_tpl<grund_t *> &grounds)
{
	parts.clear();
	grounds.clear();
	const building_tile_desc_t *tile = gb->get_tile();
	const koord3d pos0 = gb->get_pos() - tile->get_offset();
	const koord size = tile->get_desc()->get_size( tile->get_layout() );
	koord k;
	for(  k.y = 0;  k.y < size.y;  k.y++  ) {
		for(  k.x = 0;  k.x < size.x;  k.x++  ) {
			const planquadrat_t *plan = world()->access( pos0.get_2d() + k );
			if(  plan == NULL  ) {
				continue;
			}
			for(  uint8 i = 0;  i < plan->get_boden_count();  i++  ) {
				grund_t *gr = plan->get_boden_bei(i);
				for(  uint8 n = 0;  n < gr->get_top();  n++  ) {
					gebaeude_t *part = obj_cast<gebaeude_t>( gr->obj_bei(n) );
					if(  part  &&  part->is_same_building(gb)  ) {
						parts.append( part );
						grounds.append( gr );
					}
				}
			}
		}
	}
}


void hausbauer_t::remove( player_t *player, gebaeude_t *gb )
{
	const building_tile_desc_t *tile  = gb->get_tile();

	if(  tile->get_desc()->get_type() == building_desc_t::headquarters  ) {
		gb->get_owner()->add_headquarter( 0, koord::invalid );
	}
	if(tile->get_desc()->get_type()==building_desc_t::monument) {
		unbuilt_monuments.append_unique(tile->get_desc());
	}

	// all parts of this building (also those hidden below another building), so no broken pieces remain
	vector_tpl<gebaeude_t *> parts;
	vector_tpl<grund_t *> gb_tiles;
	collect_building_parts( gb, parts, gb_tiles );
	if(  !parts.is_contained(gb)  ) {
		// should not happen; but never leave the building itself
		parts.append( gb );
		gb_tiles.append( welt->lookup( gb->get_pos() ) );
	}

	// then remove factory
	fabrik_t *fab = gb->get_fabrik();
	if(fab) {
		for(  uint32 i = 0;  i < parts.get_count();  i++  ) {
			parts[i]->set_fab( NULL );
		}
		vector_tpl<koord> fab_tiles;
		FOR( vector_tpl<grund_t*>, gr, gb_tiles ) {
			if(  gr  ) {
				fab_tiles.append_unique( gr->get_pos().get_2d() );
			}
		}
		FOR( vector_tpl<koord>, k, fab_tiles ) {
			planquadrat_t *plan = welt->access( k );
			for (size_t i = plan->get_haltlist_count(); i-- != 0;) {
				halthandle_t halt = plan->get_haltlist()[i];
				halt->remove_fabriken( fab );
				plan->remove_from_haltlist( halt );
			}
		}

		// tell players of the deletion
		for(uint8 i=0; i<MAX_PLAYER_COUNT; i++) {
			player_t *player = welt->get_player(i);
			if (player) {
				player->notify_factory(player_t::notify_delete, fab);
			}
		}

		// remove all transformers
		while(1) {
			vector_tpl<leitung_t*>const& trans = fab->get_transformers();
			if( trans.empty() ) {
				break;
			}
			leitung_t* sk = trans[0];
			sk->mark_image_dirty( sk->get_image(), 0 );
			delete sk;
		}
		// cleared transformers successfully, now remove factory.
		welt->rem_fab(fab);
	}

	// detach all parts from their city first; then the destructors do not touch the city
	// (the city would look for the parts with find<gebaeude_t>(), which may find another building)
	FOR( vector_tpl<gebaeude_t*>, part, parts ) {
		if(  stadt_t *city = part->get_stadt()  ) {
			city->remove_gebaeude_tile_from_stadt( part );
		}
	}

	vector_tpl<boden_t*>recalc_boden;

	// delete our house only
	for(  uint32 i = 0;  i < parts.get_count();  i++  ) {
		parts[i]->cleanup( player );
		delete parts[i];
	}

	vector_tpl<grund_t *> done;
	FOR( vector_tpl<grund_t*>, gr, gb_tiles ) {
		if(  gr == NULL  ||  done.is_contained(gr)  ) {
			continue;
		}
		done.append( gr );
		const koord3d pos = gr->get_pos();

		// if this was a station building: delete ground
		if(gr->get_halt().is_bound()) {
			haltestelle_t::remove(player, pos);
		}

		// another building is still here (this building was hidden below it) => keep its foundation
		if(  gr->find<gebaeude_t>()  ) {
			continue;
		}

		// and maybe restore land below
		if(gr->get_typ()==grund_t::fundament) {
			const koord newk = pos.get_2d();
			sint8 new_hgt;
			uint8 new_slope;
			welt->get_height_slope_from_grid(newk, new_hgt, new_slope);

			// test for ground at new height
			const grund_t *gr2 = welt->lookup_no_dummy(koord3d(newk,new_hgt));

			if(  (gr2==NULL  ||  gr2==gr) &&  new_slope!=slope_t::flat  ) {
				// and for ground above new sloped tile
				gr2 = welt->lookup_no_dummy(koord3d(newk, new_hgt+1));
				if(  gr==0  && slope_t::max_diff(new_slope) == 2  ) {
					gr2 = welt->lookup_no_dummy(koord3d(newk, new_hgt + 2));
				}
			}

			if(  gr2  &&  gr2!=gr  ) {
				// there is another ground below or above
				// => do not change height, keep foundation
				welt->access(newk)->kartenboden_setzen( new boden_t( pos, slope_t::flat ) );
			}
			else {
				boden_t* bd = new boden_t(koord3d(newk, new_hgt), new_slope);
				welt->access(newk)->kartenboden_setzen(bd);
				recalc_boden.append(bd);
			}
		}
		else if (wasser_t* sea = dynamic_cast<wasser_t*>(gr)) {
			sea->recalc_water_neighbours();
		}
	}

	FOR(vector_tpl<boden_t *>, gr, recalc_boden) {
		// the grid height might not be fully appropriate, so now we checlk for superflous walls
		const koord newk = gr->get_pos().get_2d();
		sint8 new_hgt = gr->get_pos().z;
		const uint8 new_slope = welt->recalc_natural_slope(newk, new_hgt);

		if (new_hgt < welt->get_water_hgt(newk) || (new_hgt == welt->get_water_hgt(newk) && new_slope == slope_t::flat)) {
			wasser_t* sea = new wasser_t(koord3d(newk, new_hgt));
			welt->access(newk)->kartenboden_setzen(sea);
			welt->calc_climate(newk, true);
			sea->recalc_water_neighbours();
		}
		else {
			boden_t* bd = new boden_t(koord3d(newk, new_hgt), new_slope);
			welt->access(newk)->kartenboden_setzen(bd);
			// climate is stored in planquadrat, and hence automatically preserved
		}

		// there might be walls from foundations left => thus some tiles may need to be redrawn
		if (grund_t* gr = welt->lookup_kartenboden(newk + koord::east)) {
			gr->calc_image();
		}
		if (grund_t* gr = welt->lookup_kartenboden(newk + koord::south)) {
			gr->calc_image();
		}
		welt->set_grid_hgt(newk, new_hgt + corner_nw(new_slope));
	}

}


// objects which can legally share a tile with a building
static bool is_valid_on_building_tile(const obj_t *obj)
{
	if(  obj->is_moving()  ) {
		// vehicles (e.g. aircraft) can move everywhere
		return true;
	}
	switch(  obj->get_typ()  ) {
		case obj_t::leitung:
		case obj_t::pumpe:
		case obj_t::senke:
		case obj_t::pillar:
		case obj_t::label:
		case obj_t::zeiger: // local only (tool marker), must not influence the game state
		case obj_t::wolke:
		case obj_t::sync_wolke:
		case obj_t::async_wolke:
			return true;
		default:
			return false;
	}
}


bool hausbauer_t::has_way_objects(const grund_t *gr)
{
	if(  gr->hat_wege()  ) {
		return true;
	}
	for(  uint8 i = 0;  i < gr->get_top();  i++  ) {
		if(  gr->obj_bei(i)->get_typ() == obj_t::way  ) {
			return true;
		}
	}
	return false;
}


// true, if no building tile will be built there (see hausbauer_t::build)
static bool is_empty_building_tile(const building_desc_t *desc, const building_tile_desc_t *tile)
{
	return tile == NULL  ||  (
		!(desc->get_type() == building_desc_t::dock  ||  desc->get_type() == building_desc_t::flat_dock)  &&
		tile->get_background(0, 0, 0) == IMG_EMPTY  &&
		tile->get_foreground(0, 0) == IMG_EMPTY
	);
}


uint32 hausbauer_t::remove_invalid_objects_on_building_tile(grund_t *gr, const gebaeude_t *keep, player_t *player)
{
	if(  gr->hat_wege()  ) {
		// ways, signs and the like are handled by the stop building routines
		return 0;
	}
	uint32 removed = 0;

	// First remove all other buildings on this tile. They are removed completely (all their tiles),
	// since a remaining piece would be a broken building (not in a city any more, crash on closing the map).
	const koord pos2d = gr->get_pos().get_2d();
	const sint8 z = gr->get_pos().z;
	const bool is_kartenboden = gr->ist_karten_boden();
	while(  true  ) {
		gebaeude_t *other = NULL;
		for(  uint8 i = 0;  i < gr->get_top()  &&  other == NULL;  i++  ) {
			gebaeude_t *gb = obj_cast<gebaeude_t>( gr->obj_bei(i) );
			if(  gb  &&  gb != keep  ) {
				other = gb;
			}
		}
		if(  other == NULL  ) {
			break;
		}
		removed++;
		if(  keep  &&  other->is_same_building(keep)  ) {
			// a duplicate part of the kept building: remove only this object
			if(  stadt_t *city = other->get_stadt()  ) {
				city->remove_gebaeude_tile_from_stadt( other );
			}
			gr->obj_remove( other );
			other->set_flag( obj_t::not_on_map );
			delete other;
			continue;
		}
		dbg->warning( "hausbauer_t::remove_invalid_objects_on_building_tile()", "removing %s at (%s) completely", other->get_tile()->get_desc()->get_name(), other->get_pos().get_str() );
		remove( player, other );
		// the ground may have been replaced (natural ground restored)
		gr = is_kartenboden ? welt->lookup_kartenboden( pos2d ) : welt->lookup( koord3d( pos2d, z ) );
		if(  gr == NULL  ) {
			return removed;
		}
	}

	vector_tpl<obj_t *> invalid_objs;
	for(  uint8 i = 0;  i < gr->get_top();  i++  ) {
		obj_t *const obj = gr->obj_bei(i);
		if(  obj  &&  obj != keep  &&  !is_valid_on_building_tile(obj)  ) {
			invalid_objs.append(obj);
		}
	}

	FOR( vector_tpl<obj_t *>, obj, invalid_objs ) {
		gr->obj_remove(obj);
		obj->cleanup(player);
		obj->set_flag(obj_t::not_on_map);
		if(  !obj->has_managed_lifecycle()  ) {
			delete obj;
		}
	}
	return removed + invalid_objs.get_count();
}


uint32 hausbauer_t::remove_invalid_objects_on_multitile_building(const gebaeude_t *gb, player_t *player)
{
	if(  gb == NULL  ||  gb->get_tile()->get_desc()->get_area() <= 1  ) {
		return 0;
	}
	uint32 removed = 0;
	vector_tpl<grund_t *> gb_tiles;
	gb->get_tile_list( gb_tiles );
	FOR( vector_tpl<grund_t *>, gr, gb_tiles ) {
		if(  uint32 n = remove_invalid_objects_on_building_tile( gr, gr->find<gebaeude_t>(), player )  ) {
			removed += n;
			gr->calc_image();
		}
	}
	return removed;
}


// Ways on neighbouring tiles must not lead into a building tile without ways
// (e.g. the building was built over a road and the road below got lost).
// Removes these directions from the ways of the neighbours.
// @return number of corrected ways
static uint32 disconnect_ways_into_building_tile(grund_t *gr)
{
	uint32 corrected = 0;
	for(  uint8 r = 0;  r < 4;  r++  ) {
		const planquadrat_t *plan = world()->access( gr->get_pos().get_2d() + koord(ribi_t::nesw[r]) );
		if(  plan == NULL  ) {
			continue;
		}
		// direction from the neighbour towards our tile
		const ribi_t::ribi back = ribi_t::backward( ribi_t::nesw[r] );
		for(  uint8 i = 0;  i < plan->get_boden_count();  i++  ) {
			grund_t *nb = plan->get_boden_bei(i);
			bool changed = false;
			for(  uint8 w = 0;  w < 2;  w++  ) {
				weg_t *weg = nb->get_weg_nr(w);
				if(  weg == NULL  ||  (weg->get_ribi_unmasked() & back) == 0  ) {
					continue;
				}
				// does this way really lead onto our tile (respecting heights and slopes)?
				grund_t *to = NULL;
				if(  nb->get_neighbour( to, invalid_wt, back )  &&  to == gr  ) {
					const koord3d bpos = gr->get_pos();
					dbg->warning( "hausbauer_t::cleanup_multitile_buildings_finish_rd()", "way at (%s) led into building at (%d,%d,%d), direction removed", nb->get_pos().get_str(), bpos.x, bpos.y, bpos.z );
					weg->ribi_rem( back );
					changed = true;
					corrected++;
				}
			}
			if(  changed  ) {
				nb->calc_image();
			}
		}
	}
	return corrected;
}


// buildings whose tiles are checked after loading: all multitile buildings and all special buildings
static bool is_checked_after_loading(const building_desc_t *desc)
{
	return desc->get_area() > 1  ||  desc->is_townhall()  ||  desc->is_factory()  ||  desc->is_attraction()
		||  desc->is_monument()  ||  desc->is_headquarters();
}


void hausbauer_t::cleanup_multitile_buildings_finish_rd()
{
	uint32 removed = 0;
	for(  sint16 y = 0;  y < welt->get_size().y;  y++  ) {
		for(  sint16 x = 0;  x < welt->get_size().x;  x++  ) {
			const planquadrat_t *plan = welt->access(x, y);
			for(  uint8 i = 0;  i < plan->get_boden_count();  i++  ) {
				grund_t *gr = plan->get_boden_bei(i);
				// is there a tile of a multitile building, townhall, factory, landmark, ...?
				bool check = false;
				for(  uint8 n = 0;  n < gr->get_top()  &&  !check;  n++  ) {
					if(  gebaeude_t const* const gb = obj_cast<gebaeude_t>(gr->obj_bei(n))  ) {
						check = gb->get_tile()  &&  is_checked_after_loading( gb->get_tile()->get_desc() );
					}
				}
				if(  !check  ) {
					continue;
				}
				// the way flags must match the ways really on this tile
				if(  gr->update_way_flags()  ) {
					dbg->warning("hausbauer_t::cleanup_multitile_buildings_finish_rd()", "corrected way flags at (%s)", gr->get_pos().get_str());
					gr->calc_image();
				}
				if(  gr->hat_wege()  ) {
					// ways, signs and the like are handled by the stop building routines
					continue;
				}
				// no way here => no way on the neighbour tiles may lead onto this tile
				disconnect_ways_into_building_tile(gr);
				// keep a factory (it must not lose its building), otherwise the building found by
				// find<gebaeude_t>(), which is the one used everywhere else
				gebaeude_t *keep = gr->find<gebaeude_t>();
				for(  uint8 n = 0;  n < gr->get_top();  n++  ) {
					gebaeude_t *gb = obj_cast<gebaeude_t>( gr->obj_bei(n) );
					if(  gb  &&  gb->get_fabrik()  ) {
						keep = gb;
						break;
					}
				}
				if(  uint32 n = remove_invalid_objects_on_building_tile(gr, keep, NULL)  ) {
					dbg->warning("hausbauer_t::cleanup_multitile_buildings_finish_rd()", "removed %u invalid objects at (%s)", n, gr->get_pos().get_str());
					removed += n;
					gr->calc_image();
				}
			}
		}
	}
	if(  removed  ) {
		dbg->warning("hausbauer_t::cleanup_multitile_buildings_finish_rd()", "removed %u invalid objects from building tiles", removed);
	}
}


gebaeude_t* hausbauer_t::build(player_t* player, koord pos, int org_layout, const building_desc_t* desc, void* param)
{
	gebaeude_t* first_building = NULL;
	koord k;
	koord dim;

	uint8 layout = desc->adjust_layout(org_layout);
	dim = desc->get_size(org_layout);
	bool needs_ground_recalc = false;

	if (desc->is_city_building()) {
		grund_t* gr = welt->lookup_kartenboden(pos);
		sint8 base_height = gr->get_hoehe() + slope_t::max_diff(gr->get_grund_hang());
		stadt_t* city = static_cast<stadt_t*>(param);
		for (k.y = 0; k.y < dim.y; k.y++) {
			for (k.x = 0; k.x < dim.x; k.x++) {
				if (!city->check_ground_tile_for_house(welt->lookup_kartenboden(pos + k),base_height)) {
					dbg->error("hausbauer_t::build", "check_ground_tile_for_house failed at (%s)", (pos + k).get_str());
					// cannot build here!
					return NULL;
				}
			}
		}
		// now build it
		vector_tpl<const building_desc_t*>ex;
		return city->build_city_house(koord3d(pos, base_height), desc, layout, 0, &ex);
	}
	sint8 base_h = -128;
	if( desc->get_area()>1 ) {
		for( k.y = 0; k.y < dim.y; k.y++ ) {
			for( k.x = 0; k.x < dim.x; k.x++ ) {
				if( grund_t* gr = welt->lookup_kartenboden( pos + k ) ) {
					base_h = max( base_h, gr->get_hoehe() );
					if( gr->get_hoehe()!=base_h  &&  welt->lookup_no_dummy( koord3d( pos+k, base_h ) ) ) {
						// there is already a ground here!
						dbg->error("hausbauer_t::build","Will create new ground at (%s) where there is ground above!", pos.get_str() );
						return NULL;
					}
				}
				else {
					return NULL;
				}
			}
		}
	}
	else {
		// single tile
		grund_t* gr = welt->lookup_kartenboden( pos + k );
		base_h = gr->get_hoehe() + +slope_t::max_diff( gr->get_grund_hang() );

	}
	// Final check of all tiles before anything is changed: a building must never be built on ways or stops.
	// (The ways would be kept below the foundation, i.e. the building would stand on a road.)
	if(  desc->get_type() != building_desc_t::dock  &&  desc->get_type() != building_desc_t::flat_dock  ) {
		for(  k.y = 0;  k.y < dim.y;  k.y++  ) {
			for(  k.x = 0;  k.x < dim.x;  k.x++  ) {
				if(  is_empty_building_tile( desc, desc->get_tile(layout, k.x, k.y) )  ) {
					continue;
				}
				const grund_t *gr = welt->lookup_kartenboden( pos + k );
				if(  !gr->is_water()  &&  (has_way_objects(gr)  ||  gr->is_halt())  ) {
					dbg->error( "hausbauer_t::build()", "%s: way or stop on tile (%s)", desc->get_name(), gr->get_pos().get_str() );
					if(  !desc->is_factory()  ) {
						// factories cannot fail here (the factory exists already); their place is checked more strictly before
						return NULL;
					}
				}
			}
		}
	}

	// now we must raise all grounds to base_h during construction

	for(k.y = 0; k.y < dim.y; k.y ++) {
		for(k.x = 0; k.x < dim.x; k.x ++) {
//DBG_DEBUG("hausbauer_t::build()","get_tile() at %i,%i",k.x,k.y);
			const building_tile_desc_t *tile = desc->get_tile(layout, k.x, k.y);

			// skip empty tiles
			if(  is_empty_building_tile(desc, tile)  ) {
						// may have a rotation that is not recoverable
						DBG_MESSAGE("hausbauer_t::build()","get_tile() empty at %i,%i",k.x,k.y);
				continue;
			}
			gebaeude_t *gb = new gebaeude_t(koord3d(pos + k,base_h), player, tile);
			if (first_building == NULL) {
				first_building = gb;
			}

			if(desc->is_factory()) {
				gb->set_fab((fabrik_t *)param);
			}
			// try to fake old building
			else if(welt->get_ticks() < 2) {
				// after staring a new map, build fake old buildings
				gb->add_alter(10000);
			}

			grund_t *gr = welt->lookup_kartenboden(pos + k);
			if(  desc->get_area() > 1  ) {
				// multitile building: remove everything which must not share a tile with it (other buildings completely)
				remove_invalid_objects_on_building_tile(gr, NULL, player);
				// the ground may have been replaced while removing other buildings
				gr = welt->lookup_kartenboden(pos + k);
			}
			if(gr->is_water()) {
				gr->obj_add(gb);
			}
			else if(  desc->get_type() == building_desc_t::dock  ||  desc->get_type() == building_desc_t::flat_dock  ) {
				// it's a dock!
				gr->obj_add(gb);
			}
			else {
				// mostly remove everything
				vector_tpl<obj_t *> keptobjs;
				if(!gr->hat_wege()) {
					// save certain object types
					for(  uint8 i = 0;  i < gr->obj_count();  i++  ) {
						obj_t *const obj = gr->obj_bei(i);
						obj_t::typ const objtype = obj->get_typ();
						if(  objtype == obj_t::leitung  ||  objtype == obj_t::pillar  ||  objtype == obj_t::air_vehicle  ) {
							// air vehicle can fly everywhere->keep it.
							keptobjs.append(obj);
						}
					}
					for(  size_t i = 0;  i < keptobjs.get_count();  i++  ) {
						gr->obj_remove(keptobjs[i]);
					}

					// delete everything except vehicles
					gr->obj_loesche_alle(player);
				}

				// build new foundation
				needs_ground_recalc |= gr->get_grund_hang()!=slope_t::flat  ||  gr->get_hoehe()!=base_h;
				grund_t *gr2 = new fundament_t( koord3d(pos+k,base_h), slope_t::flat);
				welt->access(pos+k)->boden_ersetzen(gr, gr2);
				gr = gr2;
//DBG_DEBUG("hausbauer_t::build()","ground count now %i",gr->obj_count());
				gr->obj_add( gb );

				// restore saved objects
				for(  size_t i = 0;  i < keptobjs.get_count();  i++  ) {
					gr->obj_add(keptobjs[i]);
				}

				if(needs_ground_recalc  &&  welt->is_within_limits(pos+k+koord(1,1))  &&  (k.y+1==dim.y  ||  k.x+1==dim.x)) {
					welt->lookup_kartenboden(pos+k+koord(1,0))->calc_image();
					welt->lookup_kartenboden(pos+k+koord(0,1))->calc_image();
					welt->lookup_kartenboden(pos+k+koord(1,1))->calc_image();
				}
			}
			gb->set_pos( gr->get_pos() );
			if(desc->is_attraction()) {
				welt->add_attraction( gb );
			}
			if (!desc->is_city_building()) {
				if(station_building.is_contained(desc)) {
					(*static_cast<halthandle_t *>(param))->add_grund(gr);
				}
				if(  desc->get_type() == building_desc_t::dock  ||  desc->get_type() == building_desc_t::flat_dock  ) {
					// its a dock!
					gb->set_yoff(0);

					if (wasser_t* sea = dynamic_cast<wasser_t*>(gr)) {
						sea->recalc_water_neighbours();
					}
				}
			}
			gr->calc_image();
			minimap_t::get_instance()->calc_map_pixel(gr->get_pos().get_2d());
		}
	}
	// remove only once ...
	if(desc->get_type()==building_desc_t::monument) {
		monument_erected(desc);
	}
	return first_building;
}


gebaeude_t *hausbauer_t::build_station_extension_depot(player_t *player, koord3d pos, int built_layout, const building_desc_t *desc, void *param)
{
	uint8 corner_layout = 6; // assume single building (for more than 4 layouts)

	// adjust layout of neighbouring building
	if(desc->is_transport_building()  &&  desc->get_all_layouts()>1) {

		int layout = built_layout & 9;

		const grund_t* const this_gr = welt->lookup( pos );

		// Determine the two axis directions for this stop orientation.
		// NS (layout bit 0 == 0): far = south, near = north.
		// EW (layout bit 0 == 1): far = east,  near = west.
		const ribi_t::ribi dir_far  = (layout & 1) ? ribi_t::east  : ribi_t::south;
		const ribi_t::ribi dir_near = (layout & 1) ? ribi_t::west  : ribi_t::north;

		// Find a connected stop neighbour in direction dir.
		// get_neighbour() handles all height transitions (single/double slope, bridge,
		// tunnel) via get_vmove(), so no manual z-delta computation is needed.
		// Falls back to the same-height tile that owns a halt (for adjacent extensions
		// that are not directly way-connected).
		auto find_nb = [&]( ribi_t::ribi dir ) -> grund_t* {
			grund_t* nb = nullptr;
			for(  int w = 0;  w < 2  &&  !nb;  w++  ) {
				const weg_t* weg = this_gr->get_weg_nr( w );
				if(  weg  ) {
					this_gr->get_neighbour( nb, weg->get_waytype(), dir );
				}
			}
			if(  !nb  ) {
				// Same-height tile with a halt (stop extension without direct way link).
				const planquadrat_t* pl = welt->access( pos.get_2d() + koord(dir) );
				if(  pl  ) {
					grund_t* same_z = pl->get_boden_in_hoehe( pos.z );
					if(  same_z  &&  same_z->get_halt().is_bound()  ) {
						nb = same_z;
					}
				}
			}
			return nb;
		};

		// detect if we are connected at far (south/east) end
		if(  grund_t* gr = find_nb( dir_far )  ) {
			gebaeude_t* gb = gr->find<gebaeude_t>();
			if(  gb  &&  gb->get_tile()->get_desc()->is_transport_building()  ) {
				corner_layout &= ~2; // clear near bit
				// on a closed diagonal neighbour: the platform on the leg facing us
				const building_tile_desc_t *nb_tile = gb->get_tile_toward( dir_near );
				const koord xy = nb_tile->get_offset();
				uint8 layoutbase = nb_tile->get_layout();
				if(  layoutbase>=48  &&  nb_tile->get_desc()->get_all_layouts()>48  ) {
					// slope stop neighbour - preserve slope offset bits
					if(  (layoutbase & 1) == (layout & 1)  ) {
						const uint8 slope_p = layoutbase & 0xF0;
						layoutbase = slope_p | ((layoutbase & 0x0F) & 0x0b);
					}
				}
				else if(  layoutbase>=16  ) {
					if(  (layoutbase & 0x30) == 0x10  ) {
						// vertical diagonal. 010->000, 011->001
						layoutbase &= ~2;
					}
					else if(  (layoutbase & 6) != 6  ) {
						// horizontal diagonal. 011->001, 101->001
						layoutbase &= ~6;
					}
				}
				else if(  nb_tile->get_desc()->get_all_layouts()>4  ) {
					if(  (layoutbase & 1) == (layout & 1)  ) {
						layoutbase &= 0xb; // clear near bit on neighbour
					}
				}
				gb->set_tile_toward( dir_near, nb_tile->get_desc()->get_tile(layoutbase, xy.x, xy.y) );
			}
		}

		// detect if we are connected at near (north/west) end
		if(  grund_t* gr = find_nb( dir_near )  ) {
			gebaeude_t* gb = gr->find<gebaeude_t>();
			if(  gb  &&  gb->get_tile()->get_desc()->is_transport_building()  ) {
				corner_layout &= ~4; // clear far bit
				// on a closed diagonal neighbour: the platform on the leg facing us
				const building_tile_desc_t *nb_tile = gb->get_tile_toward( dir_far );
				const koord xy = nb_tile->get_offset();
				uint8 layoutbase = nb_tile->get_layout();
				if(  layoutbase>=48  &&  nb_tile->get_desc()->get_all_layouts()>48  ) {
					// slope stop neighbour - preserve slope offset bits
					if(  (layoutbase & 1) == (layout & 1)  ) {
						const uint8 slope_p = layoutbase & 0xF0;
						layoutbase = slope_p | ((layoutbase & 0x0F) & 0x0d);
					}
				}
				else if(  layoutbase>=16  ) {
					if(  (layoutbase & 0x30) == 0x10  ) {
						// vertical diagonal. 100->000, 101->001
						layoutbase &= ~4;
					}
					else if(  (layoutbase & 6) != 6  ) {
						// horizontal diagonal. 010->000, 100->100
						layoutbase &= ~6;
					}
				}
				else if(  nb_tile->get_desc()->get_all_layouts()>4  ) {
					if(  (layoutbase & 1) == (layout & 1)  ) {
						layoutbase &= 0xd; // clear far bit on neighbour
					}
				}
				gb->set_tile_toward( dir_far, nb_tile->get_desc()->get_tile(layoutbase, xy.x, xy.y) );
			}
		}
	}

	// adjust layouts of the new building
	if(desc->get_all_layouts()>4) {
		built_layout = (corner_layout | (built_layout&9) ) % desc->get_all_layouts();
	}

	return build_station_extension_depot_with_complete_layout_bits(player, pos, built_layout, desc, param);
}


uint8 hausbauer_t::calc_diagonal_station_layout(koord3d pos, const ribi_t::ribi way_connection) {
	const grund_t* bd = world()->lookup(pos);
	
	// bits (Note that it's quite different from for straight way.)
	// (1<<0) ... way connected direction. 0 - contains east (ne/se), 1 - contains west (ws/wn)
	// (1<<1), (1<<2) ... connection of platform. 
	// 00 - combined, 01 - end to up/left direction, 10 - end to down/right direction, 11 - single tile
	// (1<<3) ... front/back. 0 - front, 1 - back.
	// (1<<4), (1<<5) ... (00 - straight way), 01 - vertical, 10 - horizontal
	
	// calculate (1<<4), (1<<5)
	const uint16 diagonal_direction_bits = (way_connection == ribi_t::northeast || way_connection == ribi_t::southwest) ? 0x10 : 0x20;
	
	// calculate (1<<0)
	const uint16 way_connection_dir_bits = way_connection & ribi_t::west ? 1 : 0;
	
	// calculate neighbour_diagonal_stops
	// Use get_neighbour() so that slope/bridge height transitions are handled correctly.
	grund_t *gr;
	gebaeude_t* neighbour_diagonal_stops[] = {NULL, NULL, NULL, NULL};
	const koord pos_2d = bd->get_pos().get_2d();
	for(  unsigned i=0;  i<4;  i++  ) {
		// Find connected neighbour via each way on this tile.
		const ribi_t::ribi dir = ribi_t::nesw[i];
		gr = nullptr;
		for(  int w = 0;  w < 2  &&  !gr;  w++  ) {
			const weg_t* weg = bd->get_weg_nr( w );
			if(  weg  ) {
				bd->get_neighbour( gr, weg->get_waytype(), dir );
			}
		}
		if(  !gr  ) {
			// Same-height tile with a halt (for extensions not directly way-connected).
			const planquadrat_t* pl = world()->access( pos_2d + koord::nesw[i] );
			if(  pl  ) {
				grund_t* same_z = pl->get_boden_in_hoehe( bd->get_hoehe() );
				if(  same_z  &&  same_z->get_halt().is_bound()  ) {
					gr = same_z;
				}
			}
		}
		if(  !gr  ||  !gr->get_halt().is_bound()  ) {
			continue;
		}
		// check, if there is an oriented stop
		gebaeude_t* gb = gr->find<gebaeude_t>();
		if(  gb==NULL  ) {
			continue;
		}
		const building_desc_t::btype gb_type = gb->get_tile()->get_desc()->get_type();
		if(  gb_type==building_desc_t::generic_stop  ) {
			neighbour_diagonal_stops[i] = gb;
		}
	}
	
	// calculate (1<<1), (1<<2), (1<<3)
	// check connected direction
	const uint8 up_left_directions = (diagonal_direction_bits == 0x10) ? ribi_t::northwest: ribi_t::southwest;
	uint8 corner_bits = 3; // (1<<1), (1<<2), will be left shifted. Use the isolated image by default.
	uint8 front_back_bit = 0; // (1<<3)
	for(  unsigned i=0;  i<4;  i++  ) {
		if(  (ribi_t::nesw[i] & way_connection) == 0  ) { continue; }
		gebaeude_t* gb = neighbour_diagonal_stops[i];
		if(  !gb  ) { continue; }
		const bool is_up_left_dir = (up_left_directions & ribi_t::nesw[i]) > 0;
		corner_bits &= ~(is_up_left_dir ? 1 : 2);
		
		// clear adjoining stop connection bits on neighbour
		// on a closed diagonal neighbour: the platform on the leg facing us
		const ribi_t::ribi back = ribi_t::backward( ribi_t::nesw[i] );
		const building_tile_desc_t *nb_tile = gb->get_tile_toward( back );
		const uint32 gb_desc_all_layouts = nb_tile->get_desc()->get_all_layouts();
		koord xy = nb_tile->get_offset();
		uint8 layoutbase = nb_tile->get_layout();
		if(  layoutbase >= 16  ) {
			// gb is a stop on a diagonal way.
			layoutbase &= ~(is_up_left_dir ? 4 : 2);
			gb->set_tile_toward( back, nb_tile->get_desc()->get_tile(layoutbase, xy.x, xy.y) );
			front_back_bit = layoutbase & (1<<3);
		} else if(  gb_desc_all_layouts >= 8  ) {
			// for a stop on a straight way, just change adjoining stop connection bits.
			layoutbase &= ~((ribi_t::nesw[i] & ribi_t::southeast) ? 4 : 2);
			gb->set_tile_toward( back, nb_tile->get_desc()->get_tile(layoutbase, xy.x, xy.y) );
		}
	}
	
	// check not connected direction
	if(  corner_bits == 3  ) {
		for(  unsigned i=0;  i<4;  i++  ) {
			if(  (ribi_t::nesw[i] & way_connection) > 0  ) { continue; }
			const gebaeude_t* gb = neighbour_diagonal_stops[i];
			if(  !gb  ) { continue; }
			const bool gb_is_back_image = (gb->get_tile_toward( ribi_t::backward(ribi_t::nesw[i]) )->get_layout() & 8) > 0;
			front_back_bit = gb_is_back_image ? 0 : 8;
		}
	}
	
	return diagonal_direction_bits | front_back_bit | (corner_bits << 1) | way_connection_dir_bits;
}


gebaeude_t* hausbauer_t::build_station_on_diagonal_way(player_t* player, koord3d pos, const building_desc_t* desc, const ribi_t::ribi way_connection, halthandle_t halt) {
	const uint8 layout = calc_diagonal_station_layout( pos, way_connection );
	return build_station_extension_depot_with_complete_layout_bits(player, pos, layout, desc, &halt);
}


gebaeude_t* hausbauer_t::build_station_on_isolated_way(player_t* player, koord3d pos, int layout, const building_desc_t* desc, halthandle_t halt) {
	return build_station_extension_depot_with_complete_layout_bits(player, pos, layout % desc->get_all_layouts(), desc, &halt);
}


uint8 hausbauer_t::get_next_isolated_station_layout(const building_desc_t* desc, uint8 layout) {
	const uint16 layouts = desc->get_all_layouts();
	// diagonal/slope layouts cannot stay on an isolated way: restart from the isolated NS image
	uint8 base = (layout < 16) ? ((layout & 9) | 6) : 6;
	if(  layouts >= 16  ) {
		// NS far(6) -> EW near(15) -> NS near(14) -> EW far(7) -> NS far(6)
		// i.e. toggle NS/EW; toggle the platform face when leaving NS
		const uint8 next = base ^ 1 ^ ((base & 1) ? 0 : 8);
		return next & 15;
	}
	// 2 or 8 layouts: no platform face, just toggle NS/EW
	return (base ^ 1) % layouts;
}


gebaeude_t* hausbauer_t::build_station_on_closed_diagonal(player_t* player, koord3d pos, const building_desc_t* desc, const ribi_t::ribi leg1, const ribi_t::ribi leg2, halthandle_t halt) {
	// each platform gets the image for its own leg; the neighbours along each leg are updated
	const uint8 layout1 = calc_diagonal_station_layout( pos, leg1 );
	const uint8 layout2 = calc_diagonal_station_layout( pos, leg2 );
	gebaeude_t *gb = build_station_extension_depot_with_complete_layout_bits(player, pos, layout1, desc, &halt);
	gb->set_tile2( desc->get_tile(layout2, 0, 0) );
	return gb;
}


gebaeude_t* hausbauer_t::build_station_on_slope_way(player_t* player, koord3d pos, int built_layout, const building_desc_t* desc, halthandle_t halt)
{
	uint8 corner_layout = 6; // assume single building (for more than 4 layouts)

	// Slope of the current tile: needed for both neighbor lookup and slope-image offset.
	const slope_t::type slope = welt->lookup( pos )->get_weg_hang();

	// adjust layout of neighbouring buildings (same logic as build_station_extension_depot)
	if(  desc->is_transport_building()  &&  desc->get_all_layouts()>1  ) {

		int layout = built_layout & 9;

		const grund_t* const this_gr = welt->lookup( pos );

		const ribi_t::ribi dir_far  = (layout & 1) ? ribi_t::east  : ribi_t::south;
		const ribi_t::ribi dir_near = (layout & 1) ? ribi_t::west  : ribi_t::north;

		// get_neighbour() resolves the correct height via get_vmove() for slopes and bridges.
		auto find_nb = [&]( ribi_t::ribi dir ) -> grund_t* {
			grund_t* nb = nullptr;
			for(  int w = 0;  w < 2  &&  !nb;  w++  ) {
				const weg_t* weg = this_gr->get_weg_nr( w );
				if(  weg  ) {
					this_gr->get_neighbour( nb, weg->get_waytype(), dir );
				}
			}
			if(  !nb  ) {
				const planquadrat_t* pl = welt->access( pos.get_2d() + koord(dir) );
				if(  pl  ) {
					grund_t* same_z = pl->get_boden_in_hoehe( pos.z );
					if(  same_z  &&  same_z->get_halt().is_bound()  ) {
						nb = same_z;
					}
				}
			}
			return nb;
		};

		// detect far (south/east) end neighbor
		if(  grund_t* gr = find_nb( dir_far )  ) {
			gebaeude_t *gb = gr->find<gebaeude_t>();
			if(  gb  &&  gb->get_tile()->get_desc()->is_transport_building()  ) {
				corner_layout &= ~2; // clear near bit
				// on a closed diagonal neighbour: the platform on the leg facing us
				const building_tile_desc_t *nb_tile = gb->get_tile_toward( dir_near );
				const koord xy = nb_tile->get_offset();
				uint8 layoutbase = nb_tile->get_layout();
				if(  layoutbase>=48  &&  nb_tile->get_desc()->get_all_layouts()>48  ) {
					// slope stop neighbour - preserve slope offset bits
					if(  (layoutbase & 1) == (layout & 1)  ) {
						const uint8 slope_p = layoutbase & 0xF0;
						layoutbase = slope_p | ((layoutbase & 0x0F) & 0x0b);
					}
				}
				else if(  layoutbase>=16  ) {
					if(  (layoutbase & 0x30) == 0x10  ) {
						layoutbase &= ~2;
					}
					else if(  (layoutbase & 6) != 6  ) {
						layoutbase &= ~6;
					}
				}
				else if(  nb_tile->get_desc()->get_all_layouts()>4  ) {
					if(  (layoutbase & 1) == (layout & 1)  ) {
						layoutbase &= 0x0b;
					}
				}
				gb->set_tile_toward( dir_near, nb_tile->get_desc()->get_tile(layoutbase, xy.x, xy.y) );
			}
		}

		// detect near (north/west) end neighbor
		if(  grund_t* gr = find_nb( dir_near )  ) {
			gebaeude_t *gb = gr->find<gebaeude_t>();
			if(  gb  &&  gb->get_tile()->get_desc()->is_transport_building()  ) {
				corner_layout &= ~4; // clear far bit
				// on a closed diagonal neighbour: the platform on the leg facing us
				const building_tile_desc_t *nb_tile = gb->get_tile_toward( dir_far );
				const koord xy = nb_tile->get_offset();
				uint8 layoutbase = nb_tile->get_layout();
				if(  layoutbase>=48  &&  nb_tile->get_desc()->get_all_layouts()>48  ) {
					// slope stop neighbour - preserve slope offset bits
					if(  (layoutbase & 1) == (layout & 1)  ) {
						const uint8 slope_p = layoutbase & 0xF0;
						layoutbase = slope_p | ((layoutbase & 0x0F) & 0x0d);
					}
				}
				else if(  layoutbase>=16  ) {
					if(  (layoutbase & 0x30) == 0x10  ) {
						layoutbase &= ~4;
					}
					else if(  (layoutbase & 6) != 6  ) {
						layoutbase &= ~6;
					}
				}
				else if(  nb_tile->get_desc()->get_all_layouts()>4  ) {
					if(  (layoutbase & 1) == (layout & 1)  ) {
						layoutbase &= 0x0d;
					}
				}
				gb->set_tile_toward( dir_far, nb_tile->get_desc()->get_tile(layoutbase, xy.x, xy.y) );
			}
		}
	}

	// apply corner bits to the flat part of the layout
	// use min(48, all_layouts) so the modulo stays within the flat image range
	const int flat_count = min( 48, (int)desc->get_all_layouts() );
	if(  flat_count > 4  ) {
		built_layout = (corner_layout | (built_layout & 9)) % flat_count;
	}

	// Determine slope image offset.
	// Layout structure: 0-47 flat, 48-63 N/W single, 64-79 S/E single,
	//                   80-95 N/W double, 96-111 S/E double.
	// An 80-layout pakset has single-slope images only; double-slope tiles
	// fall back to the same N/W or S/E single image group.
	// A 132-layout pakset has dedicated double-slope images.
	int slope_offset = 0;
	if(  slope == slope_t::north  ||  slope == slope_t::west  ) {
		slope_offset = 48;
	}
	else if(  slope == slope_t::south  ||  slope == slope_t::east  ) {
		slope_offset = 64;
	}
	else if(  slope == (slope_t::type)(slope_t::north*2)  ||  slope == (slope_t::type)(slope_t::west*2)  ) {
		// Use double-height images if present, otherwise fall back to single-height.
		slope_offset = (built_layout + 80 < (int)desc->get_all_layouts()) ? 80 : 48;
	}
	else if(  slope == (slope_t::type)(slope_t::south*2)  ||  slope == (slope_t::type)(slope_t::east*2)  ) {
		slope_offset = (built_layout + 96 < (int)desc->get_all_layouts()) ? 96 : 64;
	}

	// use slope image only when the descriptor defines one for this layout
	if(  slope_offset > 0  &&  built_layout + slope_offset < (int)desc->get_all_layouts()  ) {
		built_layout += slope_offset;
	}

	return build_station_extension_depot_with_complete_layout_bits( player, pos, built_layout, desc, &halt );
}


gebaeude_t *hausbauer_t::build_station_extension_depot_with_complete_layout_bits(player_t *player, koord3d pos, int layout_bits, const building_desc_t *desc, void *param)
{
	const building_tile_desc_t *tile = desc->get_tile(layout_bits, 0, 0);
	gebaeude_t *gb;
	if(  desc->get_type() == building_desc_t::depot  ) {
		switch(  desc->get_extra()  ) {
			case track_wt:
				gb = new bahndepot_t(pos, player, tile);
				break;
			case tram_wt:
				gb = new tramdepot_t(pos, player, tile);
				break;
			case monorail_wt:
				gb = new monoraildepot_t(pos, player, tile);
				break;
			case maglev_wt:
				gb = new maglevdepot_t(pos, player, tile);
				break;
			case narrowgauge_wt:
				gb = new narrowgaugedepot_t(pos, player, tile);
				break;
			case road_wt:
				gb = new strassendepot_t(pos, player, tile);
				break;
			case water_wt:
				gb = new schiffdepot_t(pos, player, tile);
				break;
			case air_wt:
				gb = new airdepot_t(pos, player, tile);
				break;
			default:
				dbg->fatal("hausbauer_t::build_station_extension_depot()","waytpe %i has no depots!", desc->get_extra() );
		}
	}
	else {
		gb = new gebaeude_t(pos, player, tile);
	}
//DBG_MESSAGE("hausbauer_t::build_station_extension_depot()","building stop pri=%i",pri);

	// remove pointer
	grund_t *gr = welt->lookup(pos);
	zeiger_t* zeiger = gr->find<zeiger_t>();
	if(  zeiger  ) {
		gr->obj_remove(zeiger);
		zeiger->set_flag(obj_t::not_on_map);
	}

	gr->obj_add(gb);

	if(  station_building.is_contained(desc)  &&  desc->get_type()!=building_desc_t::depot  ) {
		// is a station/bus stop
		(*static_cast<halthandle_t *>(param))->add_grund(gr);
		gr->calc_image();
	}
	else {
		gb->calc_image();
	}

	if(desc->is_attraction()) {
		welt->add_attraction( gb );
	}

	// update minimap
	minimap_t::get_instance()->calc_map_pixel(gb->get_pos().get_2d());

	return gb;
}


const building_tile_desc_t *hausbauer_t::find_tile(const char *name, int org_idx)
{
	if (org_idx < 0) {
		return NULL;
	}

	const building_desc_t *desc = desc_table.get(name);

	if(!desc) {
		// DBG_MESSAGE("hausbauer_t::find_tile()","\"%s\" not in hashtable",name);
		return NULL;
	}

	const int size = desc->get_y()*desc->get_x();
	int idx = org_idx;

	if(  idx >= desc->get_all_layouts()*size  ) {
		idx %= desc->get_all_layouts()*size;
		DBG_MESSAGE("gebaeude_t::rdwr()","%s using tile %i instead of %i",name,idx,org_idx);
	}

	return desc->get_tile(idx);
}


const building_desc_t* hausbauer_t::get_desc(const char *name)
{
	return desc_table.get(name);
}


const stringhashtable_tpl<const building_desc_t *>& hausbauer_t::get_desc_table()
{
	return desc_table;
}


const building_desc_t* hausbauer_t::get_random_station(const building_desc_t::btype type, const waytype_t wt, const uint16 time, const uint8 enables)
{
	weighted_vector_tpl<const building_desc_t*> stops;

	if(  wt < 0  ) {
		return NULL;
	}

	FOR(vector_tpl<building_desc_t const*>, const desc, station_building) {
		if(  desc->get_type()==type  &&  desc->get_extra()==(uint32)wt  &&  (enables==0  ||  (desc->get_enabled()&enables)!=0)  ) {
			// skip underground stations
			if(  !desc->can_be_built_aboveground()  ) {
				continue;
			}
			// ok, now check timeline
			if(  desc->is_available(time)  ) {
				stops.append(desc,max(1,16-desc->get_level()*desc->get_x()*desc->get_y()));
			}
		}
	}
	return stops.empty() ? 0 : pick_any_weighted(stops);
}


const building_desc_t* hausbauer_t::get_special(uint32 bev, building_desc_t::btype type, uint16 time, bool ignore_retire, climate cl)
{
	weighted_vector_tpl<const building_desc_t *> auswahl(16);

	vector_tpl<const building_desc_t*> *list = NULL;
	switch(type) {
		case building_desc_t::townhall:
			list = &townhalls;
			break;
		case building_desc_t::attraction_city:
			list = &attractions_city;
			break;
		default:
			return NULL;
	}
	FOR(vector_tpl<building_desc_t const*>, const desc, *list) {
		// extra data contains number of inhabitants for building
		if(  desc->get_extra()==bev  ) {
			if(  cl==MAX_CLIMATES  ||  desc->is_allowed_climate(cl)  ) {
				// ok, now check timeline
				if(  time==0  ||  (desc->get_intro_year_month()<=time  &&  (ignore_retire  ||  desc->get_retire_year_month() > time)  )  ) {
					auswahl.append(desc, desc->get_distribution_weight());
				}
			}
		}
	}
	if (auswahl.empty()) {
		return 0;
	}
	else if(auswahl.get_count()==1) {
		return auswahl.front();
	}
	// now there is something to choose
	return pick_any_weighted(auswahl);
}


/**
 * Tries to find a matching house desc from @p list.
 * This method will never return NULL if there is at least one valid entry in the list.
 * @param start_level the minimum level of the house/station
 * @param cl allowed climates
 */
static const building_desc_t* get_city_building_from_list(const vector_tpl<const building_desc_t*>& list, int start_level, uint16 time, climate cl, uint32 clusters, koord minsize, koord maxsize, vector_tpl<const building_desc_t*>* exclude )
{
	weighted_vector_tpl<const building_desc_t *> selections(16);
	int level = start_level;

//	DBG_MESSAGE("hausbauer_t::get_aus_liste()","target level %i", level );
	const building_desc_t *desc_at_least=NULL;
	FOR(vector_tpl<building_desc_t const*>, const desc, list) {
		const int thislevel = desc->get_level();
		if( thislevel > level ) {
			if (selections.empty()) {
				// Nothing of the correct level. Continue with search on a higher level.
				level = thislevel;
			}
			else {
				// We already found something of the correct or an higher level; stop
				break;
			}
		}
		if( (desc->is_allowed_climate(cl)   || cl==MAX_CLIMATES  )  &&
		     desc->get_distribution_weight() > 0  &&
		     desc->is_available(time)  &&
		     // size check: building must fit in slot (considering rotation for non-square buildings)
			( (desc->get_x()>=minsize.x && desc->get_y()>=minsize.y && desc->get_x()<=maxsize.x && desc->get_y()<=maxsize.y)
			||(desc->get_x()!=desc->get_y() && desc->get_y()>=minsize.x && desc->get_x()>=minsize.y && desc->get_y()<=maxsize.x && desc->get_x()<=maxsize.y) )  &&
			(!exclude  ||  !exclude->is_contained(desc)) ) {
			desc_at_least = desc;
			if( thislevel == level ) {
//				DBG_MESSAGE("hausbauer_t::get_city_building_from_list()","appended %s at %i", desc->get_name(), thislevel );
				/* Level, time period, and climate are all OK.
				 * Now modify the chance rating by a factor based on the clusters.
				*/
				// FIXME: the factor should be configurable by the pakset/
				int chance = desc->get_distribution_weight();
				if(  clusters  ) {
					uint32 my_clusters = desc->get_clusters();
					if(  my_clusters & clusters  ) {
						chance *= stadt_t::get_cluster_factor();
					}
					else {
						chance /= stadt_t::get_cluster_factor();
					}
				}
				selections.append(desc, chance);
			}
		}
	}

	if(selections.get_sum_weight()==0) {
		// this is some level below, but at least it is something
		return desc_at_least;
	}
	if(selections.get_count()==1) {
		return selections.front();
	}
	// now there is something to choose
	return pick_any_weighted(selections);
}


const building_desc_t* hausbauer_t::get_lower_city_building(building_desc_t::btype type, int below_level, uint16 time, climate cl, uint32 clusters, koord size)
{
	const vector_tpl<const building_desc_t*> *list;
	switch(  type  ) {
		case building_desc_t::city_res: list = &city_residential; break;
		case building_desc_t::city_com: list = &city_commercial;  break;
		case building_desc_t::city_ind: list = &city_industry;    break;
		default: return NULL;
	}

	// the lists are sorted by level: find the highest suitable level below below_level
	weighted_vector_tpl<const building_desc_t *> selections(16);
	int found_level = -1;
	FOR(vector_tpl<building_desc_t const*>, const desc, *list) {
		const int thislevel = desc->get_level();
		if(  thislevel >= below_level  ) {
			break;
		}
		if(  !(desc->is_allowed_climate(cl)  ||  cl==MAX_CLIMATES)  ||  desc->get_distribution_weight() == 0  ||  !desc->is_available(time)  ) {
			continue;
		}
		const bool fits = ( desc->get_x() == size.x  &&  desc->get_y() == size.y )  ||  ( desc->get_x() == size.y  &&  desc->get_y() == size.x );
		if(  !fits  ) {
			continue;
		}
		if(  thislevel > found_level  ) {
			// a higher level than before: forget the lower ones
			selections.clear();
			found_level = thislevel;
		}
		int chance = desc->get_distribution_weight();
		if(  clusters  ) {
			if(  desc->get_clusters() & clusters  ) {
				chance *= stadt_t::get_cluster_factor();
			}
			else {
				chance /= stadt_t::get_cluster_factor();
			}
		}
		selections.append( desc, max( chance, 1 ) );
	}

	if(  selections.empty()  ) {
		return NULL;
	}
	if(  selections.get_count() == 1  ) {
		return selections.front();
	}
	return pick_any_weighted(selections);
}


const building_desc_t* hausbauer_t::get_commercial(int level, uint16 time, climate cl, uint32 clusters, koord minsize, koord maxsize, vector_tpl<const building_desc_t*>* exclude )
{
	return get_city_building_from_list(city_commercial, level, time, cl, clusters, minsize, maxsize, exclude );
}


const building_desc_t* hausbauer_t::get_industrial(int level, uint16 time, climate cl, uint32 clusters, koord minsize, koord maxsize, vector_tpl<const building_desc_t*>* exclude )
{
	return get_city_building_from_list(city_industry, level, time, cl, clusters, minsize, maxsize, exclude );
}


const building_desc_t* hausbauer_t::get_residential(int level, uint16 time, climate cl, uint32 clusters, koord minsize, koord maxsize, vector_tpl<const building_desc_t*>* exclude )
{
	return get_city_building_from_list(city_residential, level, time, cl, clusters, minsize, maxsize, exclude );
}


const building_desc_t* hausbauer_t::get_headquarters(int level, uint16 time)
{
	if(  level<0  ) {
		return NULL;
	}
	FOR(vector_tpl<building_desc_t const*>, const desc, hausbauer_t::headquarters) {
		if(  desc->get_extra()==(uint32)level  &&  desc->is_available(time)  ) {
			return desc;
		}
	}
	return NULL;
}


const building_desc_t *hausbauer_t::get_random_desc(vector_tpl<const building_desc_t *> &list, uint16 time, bool ignore_retire, climate cl)
{
	if (!list.empty()) {
		// previously just returned a random object; however, now we look at the chance entry
		weighted_vector_tpl<const building_desc_t *> auswahl(16);
		FOR(vector_tpl<building_desc_t const*>, const desc, list) {
			if((cl==MAX_CLIMATES  ||  desc->is_allowed_climate(cl))  &&  desc->get_distribution_weight()>0  &&  (time==0  ||  (desc->get_intro_year_month()<=time  &&  (ignore_retire  ||  desc->get_retire_year_month()>time)  )  )  ) {
//				DBG_MESSAGE("hausbauer_t::get_random_desc()","appended %s at %i", desc->get_name(), thislevel );
				auswahl.append(desc, desc->get_distribution_weight());
			}
		}
		// now look what we have got ...
		if(auswahl.get_sum_weight()==0) {
			return NULL;
		}
		if(auswahl.get_count()==1) {
			return auswahl.front();
		}
		// now there is something to choose
		return pick_any_weighted(auswahl);
	}
	return NULL;
}


const vector_tpl<const building_desc_t*>* hausbauer_t::get_list(const building_desc_t::btype typ)
{
	switch (typ) {
		case building_desc_t::monument:         return &unbuilt_monuments;
		case building_desc_t::attraction_land: return &attractions_land;
		case building_desc_t::headquarters:      return &headquarters;
		case building_desc_t::townhall:         return &townhalls;
		case building_desc_t::attraction_city: return &attractions_city;
		case building_desc_t::dock:
		case building_desc_t::flat_dock:
		case building_desc_t::depot:
		case building_desc_t::generic_stop:
		case building_desc_t::generic_extension:
		                                    return &station_building;
		default:                            return NULL;
	}
}


const vector_tpl<const building_desc_t*>* hausbauer_t::get_citybuilding_list(const building_desc_t::btype typ)
{
	switch (typ) {
		case building_desc_t::city_res:  return &city_residential;
		case building_desc_t::city_com:  return &city_commercial;
		case building_desc_t::city_ind:  return &city_industry;
		default:                      return NULL;
	}
}
