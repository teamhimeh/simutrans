/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include <algorithm>
#include "../simversion.h"

#include "../simdebug.h"
#include "../simworld.h"
#include "../simtool.h"
#include "../simmesg.h"
#include "../simintr.h"
#include "../player/simplay.h"
#include "../simplan.h"
#include "../simdepot.h"

#include "wegbauer.h"
#include "brueckenbauer.h"
#include "tunnelbauer.h"

#include "../descriptor/way_desc.h"
#include "../descriptor/tunnel_desc.h"
#include "../descriptor/building_desc.h"
#include "../descriptor/crossing_desc.h"

#include "../boden/wege/strasse.h"
#include "../boden/wege/schiene.h"
#include "../boden/wege/monorail.h"
#include "../boden/wege/maglev.h"
#include "../boden/wege/narrowgauge.h"
#include "../boden/wege/kanal.h"
#include "../boden/wege/runway.h"
#include "../boden/brueckenboden.h"
#include "../boden/monorailboden.h"
#include "../boden/tunnelboden.h"
#include "../boden/grund.h"
#include "../boden/wasser.h"

#include "../dataobj/environment.h"
#include "../dataobj/route.h"
#include "../dataobj/marker.h"
#include "../dataobj/translator.h"
#include "../dataobj/scenario.h"

#include "../utils/simrandom.h"

// binary heap, since we only need insert and pop
#include "../tpl/binary_heap_tpl.h" // fastest

#include "../obj/field.h"
#include "../obj/gebaeude.h"
#include "../obj/bruecke.h"
#include "../obj/tunnel.h"
#include "../obj/crossing.h"
#include "../obj/leitung2.h"
#include "../obj/groundobj.h"
#include "../obj/wayobj.h"

#include "../ifc/simtestdriver.h"

#include "../tpl/array_tpl.h"
#include "../tpl/stringhashtable_tpl.h"

#include "../gui/minimap.h" // for debugging
#include "../gui/tool_selector.h"
#include "../gui/messagebox.h"

#ifdef DEBUG_ROUTES
#include "../sys/simsys.h"
#endif

// built bridges automatically
//#define AUTOMATIC_BRIDGES

// built tunnels automatically
//#define AUTOMATIC_TUNNELS

// lookup also return route and take the better of the two
#define REVERSE_CALC_ROUTE_TOO

karte_ptr_t way_builder_t::welt;

const way_desc_t *way_builder_t::leitung_desc = NULL;

static stringhashtable_tpl <const way_desc_t *> desc_table;


static void set_default(way_desc_t const*& def, waytype_t const wtyp, systemtype_t const system_type = type_flat, sint32 const speed_limit = 1)
{
	def = way_builder_t::weg_search(wtyp, speed_limit, 0, system_type);
	if (def == NULL) {
		def = way_builder_t::weg_search(wtyp, 1, 0, type_all);
	}
}


bool way_builder_t::successfully_loaded()
{
	// some defaults to avoid hardcoded values
	set_default(strasse_t::default_strasse,         road_wt,        type_flat, 50);
	if(  strasse_t::default_strasse == NULL ) {
		dbg->fatal( "way_builder_t::successfully_loaded()", "No road found at all!" );
	}

	set_default(schiene_t::default_schiene,         track_wt,       type_flat, 80);
	set_default(monorail_t::default_monorail,       monorail_wt,    type_elevated); // Only elevated?
	set_default(maglev_t::default_maglev,           maglev_wt,      type_elevated); // Only elevated?
	set_default(narrowgauge_t::default_narrowgauge, narrowgauge_wt);
	set_default(kanal_t::default_kanal,             water_wt,       type_all); // Also find hidden rivers.
	set_default(runway_t::default_runway,           air_wt,         type_runway);
	set_default(way_builder_t::leitung_desc,          powerline_wt);

	return true;
}


bool way_builder_t::register_desc(way_desc_t *desc)
{
	if(  const way_desc_t *old_desc = desc_table.remove(desc->get_name())  ) {
		dbg->doubled( "way", desc->get_name() );
		tool_t::general_tool.remove( old_desc->get_builder() );
		delete old_desc->get_builder();
		delete old_desc;
	}

	if(  desc->get_cursor()->get_image_id(1)!=IMG_EMPTY  ) {
		// add the tool
		tool_build_way_t *tool = new tool_build_way_t();
		tool->set_icon( desc->get_cursor()->get_image_id(1) );
		tool->cursor = desc->get_cursor()->get_image_id(0);
		tool->set_default_param(desc->get_name());
		tool_t::general_tool.append( tool );
		desc->set_builder( tool );
	}
	else {
		desc->set_builder( NULL );
	}
	desc_table.put(desc->get_name(), desc);
	return true;
}


const vector_tpl<const way_desc_t *>&  way_builder_t::get_way_list(const waytype_t wtyp, systemtype_t styp)
{
	static vector_tpl<const way_desc_t *> dummy;
	dummy.clear();
	const uint16 time = welt->get_timeline_year_month();
	FOR(stringhashtable_tpl<way_desc_t const*>, const& i, desc_table) {
		way_desc_t const* const test = i.value;
		if( test->get_wtyp()==wtyp  &&  test->get_styp()== styp  &&  test->is_available(time)  &&  test->get_builder() ) {
			dummy.append(test);
		}
	}
	return dummy;
}


/**
 * Finds a way with a given speed limit for a given waytype
 * It finds:
 *  - the slowest way, as fast as speed limit
 *  - if no way faster than speed limit, the fastest way.
 * The timeline is also respected.
 */
const way_desc_t* way_builder_t::weg_search(const waytype_t wtyp, const sint32 speed_limit, const uint16 time, const systemtype_t system_type)
{
	const way_desc_t* best = NULL;
	bool best_allowed = false; // Does the best way fulfil the timeline?
	FOR(stringhashtable_tpl<way_desc_t const*>, const& i, desc_table) {
		way_desc_t const* const test = i.value;
		if(  ((test->get_wtyp()==wtyp  &&
			(test->get_styp()==system_type  ||  system_type==type_all))  ||  (test->get_wtyp()==track_wt  &&  test->get_styp()==type_tram  &&  wtyp==tram_wt))
			&&  test->get_cursor()->get_image_id(1)!=IMG_EMPTY  ) {
			bool test_allowed = test->get_intro_year_month()<=time  &&  time<test->get_retire_year_month();
				if(  !best_allowed  ||  time==0  ||  test_allowed  ) {
					if(  best==NULL  ||
						( best->get_topspeed() <  test->get_topspeed()  &&  test->get_topspeed() <=     speed_limit  )    || // closer to desired speed (from the low end)
						(     speed_limit      <  best->get_topspeed()  &&  test->get_topspeed() <   best->get_topspeed()) || // respects speed_limit better
						( time!=0  &&  !best_allowed  &&  test_allowed)                                                       // current choice is actually not really allowed, timewise
						) {
							best = test;
							best_allowed = test_allowed;
					}
				}
		}
	}
	return best;
}



const way_desc_t *way_builder_t::get_earliest_way(const waytype_t wtyp)
{
	const way_desc_t *desc = NULL;
	FOR(stringhashtable_tpl<way_desc_t const*>, const& i, desc_table) {
		way_desc_t const* const test = i.value;
		if(  test->get_wtyp()==wtyp  &&  (desc==NULL  ||  test->get_intro_year_month()<desc->get_intro_year_month())  ) {
			desc = test;
		}
	}
	return desc;
}



const way_desc_t *way_builder_t::get_latest_way(const waytype_t wtyp)
{
	const way_desc_t *desc = NULL;
	FOR(stringhashtable_tpl<way_desc_t const*>, const& i, desc_table) {
		way_desc_t const* const test = i.value;
		if(  test->get_wtyp()==wtyp  &&  (desc==NULL  ||  test->get_retire_year_month()>desc->get_retire_year_month())  ) {
			desc = test;
		}
	}
	return desc;
}


// ture if the way is available with timely
bool way_builder_t::waytype_available( const waytype_t wtyp, uint16 time )
{
	if(  time==0  ) {
		return true;
	}

	FOR(stringhashtable_tpl<way_desc_t const*>, const& i, desc_table) {
		way_desc_t const* const test = i.value;
		if(  test->get_wtyp()==wtyp  &&  test->get_intro_year_month()<=time  &&  test->get_retire_year_month()>time  ) {
			return true;
		}
	}
	return false;
}



const way_desc_t * way_builder_t::get_desc(const char * way_name, const uint16 time)
{
//DBG_MESSAGE("way_builder_t::get_desc","return desc for %s in (%i)",way_name, time/12);
	const way_desc_t *desc = desc_table.get(way_name);
	if(  desc  &&  desc->is_available(time)  ) {
		return desc;
	}
	return NULL;
}



const stringhashtable_tpl<const way_desc_t *>& way_builder_t::get_desc_table()
{
	return desc_table;
}


// generates timeline message
void way_builder_t::new_month()
{
	const uint16 current_month = welt->get_timeline_year_month();
	if(current_month!=0) {
		// check, what changed
		slist_tpl <const way_desc_t *> matching;
		FOR(stringhashtable_tpl<way_desc_t const*>, const& i, desc_table) {
			way_desc_t const* const desc = i.value;
			cbuffer_t buf;

			const uint16 intro_month = desc->get_intro_year_month();
			if(intro_month == current_month) {
				buf.printf( translator::translate("way %s now available:\n"), translator::translate(desc->get_name()) );
				welt->get_message()->add_message(buf,koord::invalid,message_t::new_vehicle,NEW_VEHICLE,desc->get_image_id(5,0));
			}

			const uint16 retire_month = desc->get_retire_year_month();
			if(retire_month == current_month) {
				buf.printf( translator::translate("way %s cannot longer used:\n"), translator::translate(desc->get_name()) );
				welt->get_message()->add_message(buf,koord::invalid,message_t::new_vehicle,NEW_VEHICLE,desc->get_image_id(5,0));
			}
		}

	}
}


static bool compare_ways(const way_desc_t* a, const way_desc_t* b)
{
	int cmp = a->get_topspeed() - b->get_topspeed();
	if(cmp==0) {
		cmp = (int)a->get_intro_year_month() - (int)b->get_intro_year_month();
	}
	if(cmp==0) {
		cmp = strcmp(a->get_name(), b->get_name());
	}
	return cmp<0;
}


/**
 * Fill menu with icons of given waytype, return number of added entries
 */
void way_builder_t::fill_menu(tool_selector_t *tool_selector, const waytype_t wtyp, const systemtype_t styp, sint16 /*ok_sound*/)
{
	// check if scenario forbids this
	const waytype_t rwtyp = wtyp!=track_wt  || styp!=type_tram  ? wtyp : tram_wt;
	if (!welt->get_scenario()->is_tool_allowed(welt->get_active_player(), TOOL_BUILD_WAY | GENERAL_TOOL, rwtyp)) {
		return;
	}

	const uint16 time = welt->get_timeline_year_month();

	// list of matching types (sorted by speed)
	vector_tpl<const way_desc_t*> matching;

	FOR(stringhashtable_tpl<way_desc_t const*>, const& i, desc_table) {
		way_desc_t const* const desc = i.value;
		if (  desc->get_styp()==styp &&  desc->get_wtyp()==wtyp  &&  desc->get_builder()  &&  desc->is_available(time)  ) {
				matching.append(desc);
		}
	}
	std::sort(matching.begin(), matching.end(), compare_ways);

	// now add sorted ways ...
	FOR(vector_tpl<way_desc_t const*>, const i, matching) {
		tool_selector->add_tool_selector(i->get_builder());
	}
}


/** allow for railroad crossing
 */
bool way_builder_t::check_crossing(const koord zv, const grund_t *bd, const way_desc_t *desc, const player_t *player) const
{
	const waytype_t wtyp = desc->get_waytype();
	// nothing to cross here
	if (!bd->hat_wege()) {
		return true;
	}
	// tram tracks as third or fourth way: on a road at a crossing (or a closed diagonal)
	const bool is_tram = wtyp==track_wt  &&  desc->get_styp()==type_tram;
	if (is_tram  &&  bd->has_two_ways()  &&  bd->hat_weg(road_wt)) {
		const weg_t *w0 = bd->get_weg_nr(0);
		const weg_t *w1 = bd->get_weg_nr(1);
		if (grund_t::is_tram_track(w1)  &&  !bd->has_more_than_two_ways()) {
			// just a tram track on a road (handled below as before)
		}
		else if (w1->get_waytype()!=track_wt) {
			// road crossing another (not track) way, or two road legs, (plus tram tracks):
			// the tram track must stay on the road, i.e. it must not use a direction of the other way
			if (zv==koord(0,0)) {
				return true;
			}
			const ribi_t::ribi own_bit = ribi_t::backward(ribi_type(zv));
			if (w0->get_waytype()==road_wt  &&  w1->get_waytype()==road_wt) {
				// closed diagonal of two road legs: the tram track can follow either leg
				return true;
			}
			const weg_t *other = w0->get_waytype()==road_wt ? w1 : w0;
			if (other->get_waytype()!=water_wt  &&  other->get_waytype()!=air_wt) {
				// a tram track can overlay other tracks (monorail, maglev, narrow gauge) like it
				// overlays the road: any direction, also diagonally through the crossing
				return true;
			}
			if ((other->get_ribi_unmasked() & own_bit)!=0) {
				return false;
			}
			// no tram away from a straight crossing: the tram must follow the road
			if (bd->get_crossing()) {
				const weg_t *road = bd->get_weg(road_wt);
				return ribi_t::is_straight(road->get_ribi_unmasked() | own_bit);
			}
			return true;
		}
		// else a road and a track (rail) leg, the tram track is built over the track leg or the road leg (below)
	}
	// a way crossing a road with a tram track on it (the tram track becomes the third way)
	if (!is_tram  &&  wtyp!=road_wt  &&  wtyp!=track_wt  &&  bd->has_two_ways()  &&  !bd->has_more_than_two_ways()  &&  !bd->hat_weg(wtyp)) {
		const weg_t *w0 = bd->get_weg_nr(0);
		const weg_t *w1 = bd->get_weg_nr(1);
		if (w0->get_waytype()==road_wt  &&  grund_t::is_tram_track(w1)) {
			// the tram track must lie on the road only, then the crossing is checked against the road
			if ((w1->get_ribi_unmasked() & ~w0->get_ribi_unmasked())!=0) {
				return false;
			}
			if (!w0->needs_crossing(desc)) {
				return true;
			}
			// closed diagonal: our way on the other leg, away from the road (and its tram track)
			if (zv!=koord(0,0)  &&  ribi_t::is_bend(w0->get_ribi_unmasked())  &&  (w0->get_ribi_unmasked() & ribi_t::backward(ribi_type(zv)))==0) {
				return allow_closed_diagonal;
			}
			if (!check_owner(w0->get_owner(),player)  ||  (bautyp & tunnel_flag)!=0  ||  bd->ist_tunnel()  ||  (bautyp & elevated_flag)!=0  ||  bd->get_typ()==grund_t::monorailboden) {
				return false;
			}
			if (crossing_logic_t::get_crossing(wtyp, road_wt, 0, 0, welt->get_timeline_year_month())==NULL) {
				return false;
			}
			const ribi_t::ribi w_ribi = w0->get_ribi_unmasked();
			return  ribi_t::is_straight(w_ribi)
				&&  !ribi_t::is_single(w_ribi)
				&&  (ribi_t::is_straight(ribi_type(zv))||zv==koord(0,0))
				&&  (w_ribi&ribi_type(zv))==0;
		}
	}
	// no triple crossings please
	if (bd->has_two_ways() && !bd->hat_weg(wtyp)) {
		return false;
	}
	// more than two ways (tram tracks on roads): building another non-tram way is not possible,
	// except continuing one of the ways here
	if (bd->has_more_than_two_ways()  &&  !is_tram  &&  !bd->hat_weg(wtyp)) {
		return false;
	}
	// two same-waytype disjoint diagonal legs already coexist here and we're building that
	// same waytype again (continuing/merging one of them): there is no "other" way to check
	// a crossing against - both existing slots are already our own waytype, and no
	// crossing_desc is ever defined for a waytype crossing itself.
	if (bd->has_two_same_waytype_ways(wtyp)) {
		return true;
	}
	const weg_t *w = bd->get_weg_nr(0);
	// index of our wtype at the tile (must exists due to triple-crossing-check above)
	const uint8 iwtyp = w->get_waytype() != wtyp;
	// get the other way
	if(iwtyp==0) {
		w = bd->get_weg_nr(1);
		// no other way here
		if (w==NULL) {
			return true;
		}
	}
	// special case: tram track on road
	if(!w->needs_crossing(desc)) {
		return true;
	}
	// right owner of the other way
	// exception: allow if we want to build road and road already exists, since this is passable for us
	if(!check_owner(w->get_owner(),player)  &&  ! (wtyp==road_wt  &&  bd->has_two_ways()) ) {
		return false;
	}
	// two different waytypes on non-crossing diagonal bends: they never share the tile
	// center, so no crossing_t object is needed at all (also covers pairs with no
	// crossing_desc defined, e.g. monorail+track, track+airplane).
	// zv is always a single-direction step here (is_allowed_step walks edge by edge); bd is
	// entered via zv, so the new way's own local ribi bit on bd is backward(ribi_type(zv))
	// (the side it was entered from). Checking that bit against the other way's ribi is
	// enough to guarantee the way being built here can only end up as the exact opposite bend.
	// Not when closed diagonals are disallowed, unless our way already shares this tile.
	if (zv != koord(0,0)  &&  ribi_t::is_bend(w->get_ribi_unmasked())  &&  (w->get_ribi_unmasked() & ribi_t::backward(ribi_type(zv)))==0
	    &&  (allow_closed_diagonal  ||  bd->hat_weg(wtyp))) {
		return true;
	}
	// check for existing crossing
	crossing_t *cr = bd->find<crossing_t>();
	if (cr&&zv!=koord(0,0)) {
		// index of the waytype in ns-direction at the crossing
		const uint8 ns_way = cr->get_dir();
		// only cross with the right direction
		return (ns_way==iwtyp ? ribi_t::is_straight_ns(ribi_type(zv)) : ribi_t::is_straight_ew(ribi_type(zv)));
	}
	// no crossings in tunnels
	if((bautyp & tunnel_flag)!=0  || bd->ist_tunnel()) {
		return false;
	}
	// no crossings on elevated ways
	if((bautyp & elevated_flag)!=0  ||  bd->get_typ()==grund_t::monorailboden) {
		return false;
	}
	// crossing available and ribis ok
	if(crossing_logic_t::get_crossing(wtyp, w->get_waytype(), 0, 0, welt->get_timeline_year_month())!=NULL) {
		ribi_t::ribi w_ribi = w->get_ribi_unmasked();
		// it is our way we want to cross: can we built a crossing here?
		// both ways must be straight and no ends
		return  ribi_t::is_straight(w_ribi)
					&&  !ribi_t::is_single(w_ribi)
					&&  (ribi_t::is_straight(ribi_type(zv))||zv==koord(0,0))
				&&  (w_ribi&ribi_type(zv))==0;
	}
	// cannot build crossing here
	return false;
}


/** crossing of powerlines, or no powerline
 */
bool way_builder_t::check_powerline(const koord zv, const grund_t *bd) const
{
	if(zv==koord(0,0)) {
		return true;
	}
	leitung_t* lt = bd->find<leitung_t>();
	if(lt!=NULL) {
		ribi_t::ribi lt_ribi = lt->get_ribi();
		// it is our way we want to cross: can we built a crossing here?
		// both ways must be straight and no ends
		return
		  ribi_t::is_straight(lt_ribi)
		  &&  !ribi_t::is_single(lt_ribi)
		  &&  (ribi_t::is_straight(ribi_type(zv))||zv==koord(0,0))
		  &&  (lt_ribi&ribi_type(zv))==0
		  &&  !bd->ist_tunnel();
	}
	// check for transformer
	if (bd->find<pumpe_t>() != NULL || bd->find<senke_t>()  != NULL) {
		return false;
	}
	// ok, there is not high power transmission stuff going on here
	return true;
}


// allowed slope?
bool way_builder_t::check_slope( const grund_t *from, const grund_t *to )
{
	const koord from_pos=from->get_pos().get_2d();
	const koord to_pos=to->get_pos().get_2d();
	const koord zv=to_pos-from_pos;

	if(from==to) {
		if(!slope_t::is_way(from->get_weg_hang())) {
			return false;
		}
	}
	else {
		if(from->get_weg_hang()  &&  ribi_t::doubles(ribi_type(from->get_weg_hang()))!=ribi_t::doubles(ribi_type(zv))) {
			return false;
		}
		if(to->get_weg_hang()  &&  ribi_t::doubles(ribi_type(to->get_weg_hang()))!=ribi_t::doubles(ribi_type(zv))) {
			return false;
		}
	}

	return true;
}


// allowed owner?
bool way_builder_t::check_owner( const player_t *player1, const player_t *player2 ) const
{
	// unowned, mine or public property or superuser ... ?
	return player1==NULL  ||  player1==player2  ||  player1==welt->get_public_player()  ||  player2==welt->get_public_player();
}


/* do not go through depots, station buildings etc. ...
 * direction results from layout
 */
bool way_builder_t::check_building( const grund_t *to, const koord dir ) const
{
	if(dir==koord(0,0)) {
		return true;
	}
	if(to->obj_count()<=0) {
		return true;
	}

	// first find all kind of buildings
	gebaeude_t *gb = to->find<gebaeude_t>();
	if(gb==NULL) {
		// but depots might be overlooked ...
		depot_t* depot = to->get_depot();
		// no road to tram depot and vice-versa
		if (depot) {
			if ( (waytype_t)(bautyp&bautyp_mask) != depot->get_waytype() ) {
				return false;
			}
		}
		gb = depot;
	}
	// check, if we may enter
	if(gb) {
		// now check for directions
		uint8 layouts = gb->get_tile()->get_desc()->get_all_layouts();
		uint8 layout = gb->get_tile()->get_layout();
		ribi_t::ribi r = ribi_type(dir);
		if(  layouts&1  ) {
			return false;
		}
		if(  layouts==4  ) {
			return  r == ribi_t::layout_to_ribi[layout];
		}
		if(  layout<16  ||  (layouts > 48 && layout >= 48)  ) {
			// straight way tile (layout>=48 with layouts>48 is a slope stop, also straight)
			return ribi_t::is_straight( r | ribi_t::doubles(ribi_t::layout_to_ribi[layout&1]) );
		}
		// diagonal way tile
		ribi_t::ribi gb_connected_direction;
		if(  (layout&0x30)==0x10  ) {
			// vertical
			gb_connected_direction = (layout&1) ? ribi_t::southwest : ribi_t::northeast;
		} else {
			// horizontal
			gb_connected_direction = (layout&1) ? ribi_t::northwest : ribi_t::southeast;
		}
		if(  gb->get_tile2()  ) {
			// closed diagonal stop: the second platform is on the other leg
			gb_connected_direction |= gebaeude_t::get_diagonal_layout_ribi( gb->get_tile2()->get_layout() );
		}
		return r & gb_connected_direction;
	}
	return true;
}


sint8 way_builder_t::get_way_height_offset(const grund_t *base) const
{
	return welt->get_settings().get_way_height_clearance() + height_offset + (base ? base->get_bridge_slope_extra_height() : 0);
}


/// true, if any way on @p gr carries vehicles (topspeed>0), including tram tracks as third or fourth way
static bool has_way_with_traffic(const grund_t *gr)
{
	for(  uint8 i=0;  i<gr->get_way_count();  i++  ) {
		if(  gr->get_weg_nr(i)->get_desc()->get_topspeed()>0  ) {
			return true;
		}
	}
	return false;
}


bool way_builder_t::is_elevated_ground_usable(const grund_t *gr, ribi_t::ribi entry) const
{
	// an elevated ground always has a way, that indicates ownership
	// (note: obj_count() does not count the ways, so it must not be used here)
	const weg_t *w0 = gr->get_weg_nr(0);
	if(  gr->get_typ()!=grund_t::monorailboden  ||  w0==NULL  ||  !check_owner(w0->get_owner(),player_builder)  ) {
		return false;
	}
	if(  gr->get_weg(desc->get_wtyp())  ) {
		return true;
	}
	// another waytype only: we may join it as a closed diagonal, if it is a bend which our way
	// does not touch (the exact directions are checked by check_crossing() for each step)
	return  allow_closed_diagonal  &&  !gr->has_two_ways()
		&&  ribi_t::is_bend(w0->get_ribi_unmasked())  &&  (w0->get_ribi_unmasked() & entry)==0;
}


grund_t *way_builder_t::find_base_for_elevated(const koord3d &upper_pos) const
{
	planquadrat_t *plan = welt->access(upper_pos.get_2d());
	if(  !plan  ) {
		return NULL;
	}
	for(  uint32 i=0;  i<plan->get_boden_count();  i++  ) {
		grund_t *gr = plan->get_boden_bei(i);
		if(  gr->get_pos().z + get_way_height_offset(gr) == upper_pos.z  ) {
			return gr;
		}
	}
	return NULL;
}


grund_t *way_builder_t::get_fixed_height_ground(koord k, grund_t &dummy) const
{
	const koord3d pos(k, fixed_height_z);
	if(  grund_t *gr = welt->lookup(pos)  ) {
		return gr;
	}
	// simulate empty flat elevated tile
	dummy.set_pos(pos);
	dummy.set_grund_hang(slope_t::flat);
	return &dummy;
}


bool way_builder_t::is_fixed_height_ground_usable(const grund_t *gr, ribi_t::ribi dir) const
{
	if(  welt->lookup(gr->get_pos())!=gr  ) {
		// a simulated empty elevated tile: nothing at the way height yet
		return true;
	}
	if(  gr->get_weg_nr(0)  ) {
		// an elevated ground at our height (our waytype or a closed diagonal)
		return is_elevated_ground_usable(gr, dir);
	}
	// an empty elevated ground can be used unless there is a powerline; any other ground
	// (surface, bridge, tunnel) at the way height blocks this tile
	return  gr->get_typ()==grund_t::monorailboden  &&  gr->find<leitung_t>()==NULL;
}


bool way_builder_t::check_fixed_height_clearance(const grund_t *gr, koord zv, sint32 *costs) const
{
	const koord k = gr->get_pos().get_2d();
	const sint8 z = gr->get_pos().z;
	const planquadrat_t *plan = welt->access(k);
	if(  plan==NULL  ||  welt->lookup_hgt(k) < welt->get_water_hgt(k)  ) {
		// outside the map or no suitable ground below (deep water)
		return false;
	}
	const sint8 clearance = welt->get_settings().get_way_height_clearance();
	// room needed between our way and a ground above it
	const sint8 clearance_above = desc->get_topspeed()>0  ||  (bautyp&bautyp_mask)==leitung ? clearance : 1;

	for(  uint32 i=0;  i<plan->get_boden_count();  i++  ) {
		const grund_t *g = plan->get_boden_bei(i);
		const sint8 gz = g->get_pos().z;
		if(  gz==z  ||  g->ist_im_tunnel()  ) {
			// the ground at our height is checked by is_fixed_height_ground_usable();
			// grounds inside tunnels are below the surface and therefore below us
			// (tunnel portals are surface grounds and are checked like any other ground)
			continue;
		}
		if(  gz > z  ) {
			// we must stay above the surface
			if(  g->ist_karten_boden()  ||  gz - z < clearance_above  ) {
				return false;
			}
			continue;
		}

		// a ground below the way
		if(  g->hat_weg(air_wt)  ) {
			return false;
		}
		// the slope of the ground is ignored as long as its highest point stays below the way:
		// both the ground slope and the slope of a way on it (incl. a bridge ramp lifted on
		// sloped terrain) must not reach the way height
		const int way_top = gz + slope_t::max_diff(g->get_weg_hang()) + g->get_bridge_slope_extra_height();
		const int ground_top = max( gz + (int)slope_t::max_diff(g->get_grund_hang()), way_top );
		if(  ground_top >= z  ) {
			return false;
		}
		// ways with vehicles and powerlines below need the way height clearance
		const bool has_traffic = has_way_with_traffic(g);
		const bool has_powerline = g->get_leitung()!=NULL;
		if(  (has_traffic  ||  has_powerline)  &&  z - way_top < clearance  ) {
			return false;
		}
		// powerlines close below the way can only be crossed straight
		if(  z - way_top <= clearance  &&  !check_powerline( zv, g )  ) {
			return false;
		}
		// buildings below need their height clearance
		gebaeude_t *gb = g->find<gebaeude_t>();
		if(  gb==NULL  ) {
			// but depots might be overlooked ...
			gb = g->get_depot();
		}
		if(  gb  ) {
			if(  gb->get_tile()->get_desc()->get_height_clearance() > z - gz  ) {
				return false;
			}
			// no halt => citybuilding => do not touch
			if(  !check_owner(gb->get_owner(),player_builder)  ) {
				if(  !welt->get_settings().get_allow_elevated_way_over_others_halt()  ||  !g->get_halt().is_bound()  ) {
					return false;
				}
			}
			// building above houses is expensive ... avoid it!
			*costs += 4;
		}
	}
	return true;
}


/** This is the core routine for the way search
 * it will check
 * A) allowed step
 * B) if allowed, calculate the cost for the step from from to to
 */
bool way_builder_t::is_allowed_step(const grund_t *from, const grund_t *to, sint32 *costs, bool is_upperlayer ) const
{
	const koord from_pos=from->get_pos().get_2d();
	const koord to_pos=to->get_pos().get_2d();
	const koord zv=to_pos-from_pos;
	// fake empty elevated tiles
	static monorailboden_t to_dummy(koord3d::invalid, slope_t::flat);
	static monorailboden_t from_dummy(koord3d::invalid, slope_t::flat);

	if(bautyp==luft) {
		// absolutely no slopes for runways, neither other ways -- except a different
		// waytype's way that is a disjoint diagonal bend, which never shares the tile
		// center with the runway/taxiway (mirrors check_crossing's bend exception, and
		// the equivalent exception in the "case luft" switch below).
		// gr is entered via direction step_zv; its own local ribi bit there is the
		// reverse of the travel direction, i.e. the side it was entered from.
		auto blocks_air = [&](const grund_t* gr, koord step_zv) {
			if(  !gr->hat_wege()  ||  gr->hat_weg(air_wt)  ) {
				return false;
			}
			if(  !allow_closed_diagonal  ) {
				// no closed diagonal with the other way allowed
				return true;
			}
			ribi_t::ribi other_ribi = gr->get_weg_nr(0)->get_ribi_unmasked();
			if(  step_zv == koord(0,0)  ) {
				// standalone tile-validity check (from==to, e.g. as a route start/end
				// candidate) -- no direction to test the bend exception against yet, so
				// just admit bends as possible candidates; the real per-edge steps of
				// the search will validate the exact direction once known
				return !ribi_t::is_bend(other_ribi);
			}
			ribi_t::ribi entry_ribi = ribi_t::backward(ribi_type(step_zv));
			return !( ribi_t::is_bend(other_ribi)  &&  (other_ribi & entry_ribi)==0 );
		};
		if(  from->get_grund_hang()+to->get_grund_hang()!=0  ||  blocks_air(from,-zv)  ||  blocks_air(to,zv)  ) {
			return false;
		}
	}

	bool to_flat = false; // to tile will be flattened
	if(from==to) {
		if((bautyp&tunnel_flag)  &&  !slope_t::is_way(from->get_weg_hang())) {
			return false;
		}
	}
	else {
		// check slopes
		bool ok_slope = from->get_weg_hang() == slope_t::flat  ||  ribi_t::doubles(ribi_type(from->get_weg_hang()))==ribi_t::doubles(ribi_type(zv));
		ok_slope &= to->get_weg_hang() == slope_t::flat  ||  ribi_t::doubles(ribi_type(to->get_weg_hang()))==ribi_t::doubles(ribi_type(zv));

		// try terraforming
		if (!ok_slope) {
			uint8 dummy,to_slope;
			if (  (bautyp & terraform_flag) != 0  &&  from->ist_natur()  &&  to->ist_natur()  &&  check_terraforming(from,to,&dummy,&to_slope) ) {
				to_flat = to_slope == slope_t::flat;
			}
			else {
				// slopes not ok and no terraforming possible
				return false;
			}
		}
	}

	// ok, slopes are ok
	bool ok = true;

	// check scenario conditions
	if (welt->get_scenario()->is_work_allowed_here(player_builder, (bautyp&tunnel_flag ? TOOL_BUILD_TUNNEL : TOOL_BUILD_WAY)|GENERAL_TOOL, bautyp&bautyp_mask, to->get_pos()) != NULL) {
		return false;
	}

	// universal check for elevated things ...
	if(bautyp&elevated_flag) {
		if(  fixed_height  ) {
			// 'from' and 'to' are already the grounds at the fixed way height (or simulated
			// empty elevated tiles, see get_fixed_height_ground()); the grounds below are ignored
			// except for the clearance checks
			const ribi_t::ribi exit_ribi  = zv==koord(0,0) ? (ribi_t::ribi)ribi_t::none : ribi_type(zv);
			const ribi_t::ribi entry_ribi = ribi_t::backward(exit_ribi);
			if(  !is_fixed_height_ground_usable(to, entry_ribi)  ||  !is_fixed_height_ground_usable(from, exit_ribi)  ) {
				return false;
			}
			sint32 dummy_cost = 0;
			if(  !check_fixed_height_clearance(to, -zv, costs)  ||  (from!=to  &&  !check_fixed_height_clearance(from, zv, &dummy_cost))  ) {
				return false;
			}
		}
		else if(  is_upperlayer  ) {
			// we leave 'from' towards zv and enter 'to' from the opposite side
			const ribi_t::ribi exit_ribi  = zv==koord(0,0) ? (ribi_t::ribi)ribi_t::none : ribi_type(zv);
			const ribi_t::ribi entry_ribi = ribi_t::backward(exit_ribi);
			if(  !is_elevated_ground_usable(to, entry_ribi)  ||  !is_elevated_ground_usable(from, exit_ribi)  ) {
				return false;
			}
		}
		else {
			if(  to->hat_weg(air_wt)  ||  welt->lookup_hgt( to_pos ) < welt->get_water_hgt( to_pos )  ||  !check_powerline( zv, to )  ||  (!to->ist_karten_boden()  &&  to->get_typ() != grund_t::monorailboden  &&  to->get_typ() != grund_t::brueckenboden)  ||  to->get_typ() == grund_t::tunnelboden  ) {
				// no suitable ground below!
				return false;
			}
			gebaeude_t *gb = to->find<gebaeude_t>();
			if(gb==NULL) {
				// but depots might be overlooked ...
				gb = to->get_depot();
			}
			if(gb) {
				// no halt => citybuilding => do not touch
				// also check for too high buildings ...
				if(gb->get_tile()->get_desc()->get_height_clearance() > get_way_height_offset(to)) {
					return false;
				}
				if(!check_owner(gb->get_owner(),player_builder)) {
					if(!welt->get_settings().get_allow_elevated_way_over_others_halt()  ||  !to->get_halt().is_bound()) {
						return false;
					}
				}
				// building above houses is expensive ... avoid it!
				*costs += 4;
			}
			// up to now 'to' and 'from' referred to the ground one height step below the elevated way
			// now get the grounds at the right height
			koord3d pos = to->get_pos() + koord3d( 0, 0, get_way_height_offset(to) );
			grund_t *to2 = welt->lookup(pos);
			if(to2) {
				if(to2->get_weg_nr(0)) {
					// already an elevated ground here => it will have always a way object, that indicates ownership
					// (our waytype, or another one on the opposite diagonal bend: closed diagonal)
					ok = is_elevated_ground_usable(to2, zv==koord(0,0) ? (ribi_t::ribi)ribi_t::none : ribi_t::backward(ribi_type(zv)));
				}
				else {
					ok = to2->find<leitung_t>()==NULL;
				}
				if (!ok) {
					return false;
				}
				to = to2;
			}
			else {
				// simulate empty elevated tile
				to_dummy.set_pos(pos);
				to_dummy.set_grund_hang(to->get_weg_hang());
				to = &to_dummy;
			}

			pos = from->get_pos() + koord3d( 0, 0, get_way_height_offset(from) );
			grund_t *from2 = welt->lookup(pos);
			if(from2) {
				from = from2;
			}
			else {
				// simulate empty elevated tile
				from_dummy.set_pos(pos);
				from_dummy.set_grund_hang(from->get_weg_hang());
				from = &from_dummy;
			}
			// now 'from' and 'to' point to grounds at the right height
		}
	}

	if(  welt->get_settings().get_way_height_clearance()==2  ) {
		// cannot build if conversion factor 2, we aren't powerline and way with maximum speed > 0 or powerline 1 tile below
		// we check 1 tile below.
		grund_t *to2 = welt->lookup( to->get_pos() + koord3d(0, 0, -1) );
		if(  to2 && (((bautyp&bautyp_mask)!=leitung  &&  has_way_with_traffic(to2)) || to2->get_leitung())  ) {
			return false;
		}
		if(  height_offset==-1  ) {
			// we need extra check for bridge tile!
			to2 = welt->lookup( to->get_pos() + koord3d(0,0,-2) );
			if(  to2  &&  (to2->get_bridge_slope_extra_height()==2 || (to2->get_bridge_slope_extra_height()==1  &&  has_way_with_traffic(to2)))  ) {
				// we find bridge here! false
				return false;
			}
			to2 = welt->lookup( to->get_pos() + koord3d(0,0,-3) );
			if(  to2  &&  to2->get_bridge_slope_extra_height()>1  &&  has_way_with_traffic(to2)  ) {
				// we find bridge here! false
				return false;
			}
		}
		// tile above cannot have way unless we are a way (not powerline) with a maximum speed of 0, or be surface if we are underground
		// we check 1 tile above.
		to2 = welt->lookup( to->get_pos() + koord3d(0, 0, 1) );
		if(  to2  &&  ((to2->get_weg_nr(0)  &&  (desc->get_topspeed()>0  ||  (bautyp&bautyp_mask)==leitung))  ||  (bautyp & tunnel_flag) != 0)  ) {
			return false;
		}
	}

	// universal check for depots/stops/...
	if(  !check_building( from, zv )  ||  !check_building( to, -zv )  ) {
		return false;
	}

	// universal check for bridges: enter bridges in bridge direction
	if( to->get_typ()==grund_t::brueckenboden ) {
		ribi_t::ribi br = ribi_type(zv);
		br  = to->hat_wege()    ? to->get_weg_nr(0)->get_ribi_unmasked() : (ribi_t::ribi)ribi_t::none;
		br |= to->get_leitung() ? to->get_leitung()->get_ribi()          : (ribi_t::ribi)ribi_t::none;
		if(!ribi_t::is_straight(br)) {
			return false;
		}
	}
	if( from->get_typ()==grund_t::brueckenboden ) {
		ribi_t::ribi br = ribi_type(zv);
		br  = from->hat_wege()    ? from->get_weg_nr(0)->get_ribi_unmasked() : (ribi_t::ribi)ribi_t::none;
		br |= from->get_leitung() ? from->get_leitung()->get_ribi()          : (ribi_t::ribi)ribi_t::none;
		if(!ribi_t::is_straight(br)) {
			return false;
		}
	}

	// universal check: do not switch to tunnel through cliffs!
	if( from->get_typ() == grund_t::tunnelboden  &&  to->get_typ() != grund_t::tunnelboden  &&  !from->ist_karten_boden() ) {
		return false;
	}
	if( to->get_typ()==grund_t::tunnelboden  &&  from->get_typ() != grund_t::tunnelboden   &&  !to->ist_karten_boden() ) {
		return false;
	}

	// universal check for crossings
	if (to!=from  &&  (bautyp&bautyp_mask)!=leitung) {
		waytype_t const wtyp = (bautyp == river) ? water_wt : (waytype_t)(bautyp & bautyp_mask);
		if(!check_crossing(zv,to,desc,player_builder)  ||  !check_crossing(-zv,from, desc,player_builder)) {
			return false;
		}
	}

	// universal check for building under powerlines
	if ((bautyp&bautyp_mask)!=leitung) {
		if (!check_powerline(zv,to)  ||  !check_powerline(-zv,from)) {
			return false;
		}
	}

	bool fundament = to->get_typ()==grund_t::fundament;

	// now check way specific stuff
	settings_t const& s = welt->get_settings();
	switch(bautyp&bautyp_mask) {

		case strasse:
		{
			const weg_t *str=to->get_weg(road_wt);

			// we allow connection to any road
			ok = (str  ||  !fundament)  &&  !to->is_water();
			if(!ok) {
				return false;
			}
			// check for end/start of bridge or tunnel
			// fail if no proper way exists, or the way's ribi are not 0 and are not matching the slope type
			ribi_t::ribi test_ribi = (str ? str->get_ribi_unmasked() : 0) | ribi_type(zv);
			if(to->get_weg_hang()!=to->get_grund_hang()  &&  (str==NULL  ||  !(ribi_t::is_straight(test_ribi) || test_ribi==0 ))) {
				return false;
			}
			// calculate costs
			*costs = str ? 0 : s.way_count_straight;
			if((str==NULL  &&  to->hat_wege())  ||  (str  &&  to->has_two_ways())) {
				*costs += 4; // avoid crossings
			}
			if(to->get_weg_hang()!=0  &&  !to_flat) {
				*costs += s.way_count_slope;
			}
		}
		break;

		case schiene:
		default:
		{
			const weg_t *sch=to->get_weg(desc->get_wtyp());
			// extra check for AI construction (not adding to existing tracks!)
			if((bautyp&bot_flag)!=0  &&  (sch  ||  to->get_halt().is_bound())) {
				return false;
			}
			// ok, regular construction here
			// if no way there: check for right ground type, otherwise check owner
			ok = sch==NULL  ?  (!fundament  &&  !to->is_water())  :  check_owner(sch->get_owner(),player_builder);
			if(!ok) {
				return false;
			}
			// check for end/start of bridge or tunnel
			// fail if no proper way exists, or the way's ribi are not 0 and are not matching the slope type
			ribi_t::ribi test_ribi = (sch ? sch->get_ribi_unmasked() : 0) | ribi_type(zv);
			if(to->get_weg_hang()!=to->get_grund_hang()  &&  (sch==NULL  ||  !(ribi_t::is_straight(test_ribi) || test_ribi==0 ))) {
				return false;
			}
			// calculate costs
			*costs = s.way_count_straight;
			if (!sch) *costs += 1; // only prefer existing rails a little
			if((sch  &&  to->has_two_ways())  ||  (sch==NULL  &&  to->hat_wege())) {
				*costs += 4; // avoid crossings
			}
			if(to->get_weg_hang()!=0  &&  !to_flat) {
				*costs += s.way_count_slope;
			}
		}
		break;

		case schiene_tram: // Dario: Tramway
		{
			const weg_t *sch=to->get_weg(track_wt);
			// roads are checked in check_crossing
			// if no way there: check for right ground type, otherwise check owner
			ok = sch==NULL  ?  (!fundament  &&  !to->is_water())  :  check_owner(sch->get_owner(),player_builder);
			// tram track allowed in road and tracks tunnels
			if(ok) {
				// calculate costs
				*costs = s.way_count_straight;
				if (!to->hat_weg(track_wt)) { *costs += 1; } // only prefer existing rails a little
				// prefer own track
				else {
					*costs += s.way_count_straight;
				}
				if(to->get_weg_hang()!=0  &&  !to_flat) {
					*costs += s.way_count_slope;
				}
			}
		}
		break;

		case leitung:
			ok = !to->is_water()  &&  (to->get_weg(air_wt)==NULL);
			ok &= !(to->ist_tunnel() && to->hat_wege());
			// only 90 deg crossings of every way (a second way and tram tracks as third or fourth way included)
			for(  uint8 i=0;  i<to->get_way_count();  i++  ) {
				ribi_t::ribi w_ribi= to->get_weg_nr(i)->get_ribi_unmasked();
				ok &= ribi_t::is_straight(w_ribi)  &&  !ribi_t::is_single(w_ribi)  &&  ribi_t::is_straight(ribi_type(zv))  &&  (w_ribi&ribi_type(zv))==0;
			}
			// do not connect to other powerlines
			{
				leitung_t *lt = to->get_leitung();
				ok &= (lt==NULL)  ||  check_owner(player_builder, lt->get_owner());
			}

			if(to->get_typ()!=grund_t::tunnelboden) {
				// only fields are allowed
				if(to->get_typ()==grund_t::fundament) {
					ok &= to->find<field_t>()!=NULL;
				}
				// no bridges and monorails here in the air
				ok &= (welt->access(to_pos)->get_boden_in_hoehe(to->get_pos().z+1)==NULL);
			}

			// calculate costs
			if(ok) {
				*costs = s.way_count_straight;
				if(  !to->get_leitung()  ) {
					// extra malus for not following an existing line or going on ways
					*costs += s.way_count_double_curve + (to->hat_wege() ? 8 : 0); // prefer existing powerlines
				}
			}
		break;

		case wasser:
		{
			const weg_t *canal = to->get_weg(water_wt);
			// if no way there: check for right ground type, otherwise check owner
			ok = canal  ||  !fundament;
			// calculate costs
			if(ok) {
				*costs = to->is_water() ||  canal  ? s.way_count_straight : s.way_count_leaving_road; // prefer water very much
				if(to->get_weg_hang()!=0  &&  !to_flat) {
					*costs += s.way_count_slope * 2;
				}
			}
			break;
		}

		case river:
			if(  to->is_water()  ) {
				ok = true;
				// do not care while in ocean
				*costs = 1;
			}
			else {
				// only downstream
				ok = from->get_pos().z>=to->get_pos().z  &&  (to->hat_weg(water_wt)  ||  !to->hat_wege());
				// calculate costs
				if(ok) {
					// prefer existing rivers:
					*costs = to->hat_weg(water_wt) ? 10 : 10+simrand(s.way_count_90_curve);
					if(to->get_weg_hang()!=0  &&  !to_flat) {
						*costs += s.way_count_slope * 10;
					}
				}
			}
			break;

		case luft: // runway
			{
				const weg_t *w = to->get_weg(air_wt);
				if(  w  &&  w->get_desc()->get_styp()==type_runway  &&  desc->get_styp()!=type_runway  &&  ribi_t::is_single(w->get_ribi_unmasked())  ) {
					// cannot go over the end of a runway with a taxiway
					return false;
				}
				// a different waytype's way is normally fatal for air ways, unless it is a
				// disjoint diagonal bend that never shares the tile center with the air way
				bool other_way_ok = !to->hat_wege();
				if(  !other_way_ok  ) {
					const weg_t *other = to->get_weg_nr(0);
					if(  other  &&  other->get_waytype()!=air_wt  &&  ribi_t::is_bend(other->get_ribi_unmasked())  &&  allow_closed_diagonal  ) {
						if(  zv==koord(0,0)  ) {
							// standalone tile-validity check (from==to, e.g. as a route
							// start/end candidate) -- no direction to test the bend
							// exception against yet, so admit the bend as a possible
							// candidate; the real per-edge steps validate the exact direction
							other_way_ok = true;
						}
						else {
							ribi_t::ribi entry_ribi = ribi_t::backward(ribi_type(zv));
							other_way_ok = (other->get_ribi_unmasked() & entry_ribi)==0;
						}
					}
				}
				ok = !to->is_water() && (w  ||  other_way_ok)  &&  to->find<leitung_t>()==NULL  &&  !fundament;
				// calculate costs
				*costs = s.way_count_straight;
			}
			break;
	}
	return ok;
}

bool way_builder_t::check_terraforming( const grund_t *from, const grund_t *to, uint8* new_from_slope, uint8* new_to_slope) const
{
	// only for normal green tiles
	const slope_t::type from_slope = from->get_weg_hang();
	const slope_t::type to_slope = to->get_weg_hang();
	const sint8 from_hgt = from->get_hoehe();
	const sint8 to_hgt = to->get_hoehe();
	// we may change slope of a tile if it is sloped already
	if(  (from_slope == slope_t::flat  ||  from->get_hoehe() == welt->get_water_hgt( from->get_pos().get_2d() ))
	  &&  (to_slope == slope_t::flat  ||  to->get_hoehe() == welt->get_water_hgt( to->get_pos().get_2d() ))  ) {
		return false;
	}
	else if(  abs( from_hgt - to_hgt ) <= 2  ) {
		// extra check for double heights
		if(  abs( from_hgt - to_hgt) == 2  &&  (welt->lookup( from->get_pos() - koord3d(0,0,2) ) != NULL  ||  welt->lookup( from->get_pos() + koord3d(0, 0, 2) ) != NULL
		  ||  welt->lookup( to->get_pos() - koord3d(0, 0, 2) ) != NULL  ||  welt->lookup( to->get_pos() + koord3d(0, 0, 2) ) != NULL)  ) {
			return false;
		}
		// monorail above / tunnel below
		if (welt->lookup(from->get_pos() - koord3d(0,0,1))!=NULL  ||  welt->lookup(from->get_pos() + koord3d(0,0,1))!=NULL
			||  welt->lookup(to->get_pos() - koord3d(0,0,1))!=NULL  ||  welt->lookup(to->get_pos() + koord3d(0,0,1))!=NULL) {
				return false;
		}
		// can safely change slope of at least one of the tiles
		if (new_from_slope == NULL) {
			return true;
		}
		// now calculate new slopes
		assert(new_from_slope);
		assert(new_to_slope);
		// direction of way
		const koord dir = (to->get_pos() - from->get_pos()).get_2d();
		sint8 start  = from_hgt * 2;
		sint8 middle = from_hgt * 2;
		sint8 end    = to_hgt * 2;
		// get 3 heights - start (min start from, but should be same), middle (average end from/average start to), end (min end to)
		if(  dir == koord::north  ) {
			start  += corner_sw(from_slope) + corner_se(from_slope);
			middle += corner_ne(from_slope) + corner_nw(from_slope);
			end    += corner_ne(to_slope) + corner_nw(to_slope);
		}
		else if(  dir == koord::east  ) {
			start  += corner_sw(from_slope) + corner_nw(from_slope);
			middle += corner_se(from_slope) + corner_ne(from_slope);
			end    += corner_se(to_slope) + corner_ne(to_slope);
		}
		else if(  dir == koord::south  ) {
			start  += corner_ne(from_slope) + corner_nw(from_slope);
			middle += corner_sw(from_slope) + corner_se(from_slope);
			end    += corner_sw(to_slope) + corner_se(to_slope);
		}
		else if(  dir == koord::west  ) {
			start  += corner_se(from_slope) + corner_ne(from_slope);
			middle += corner_sw(from_slope) + corner_nw(from_slope);
			end    += corner_sw(to_slope) + corner_nw(to_slope);
		}
		// work out intermediate height:
		if(  end == start  ) {
			middle = start;
		}
		else {
			//  end < start   to ist wegbar?assert from ist_wegbar:middle = end + 1
			//  end > start   to ist wegbar?assert from ist_wegbar:middle = end - 1
			if(  !slope_t::is_way( to_slope )  ) {
				middle = (start + end) / 2;
			}
		}
		// prevent middle being invalid
		if(  middle >> 1 > from_hgt + 2  ) {
			middle = (from_hgt + 2) * 2;
		}
		if(  middle >> 1 > to_hgt + 2  ) {
			middle = (to_hgt + 2) * 2;
		}
		if(  middle >> 1 < from_hgt  ) {
			middle = from_hgt * 2;
		}
		if(  middle >> 1 < to_hgt  ) {
			middle = to_hgt * 2;
		}
		const uint8 m_from = (middle >> 1) - from_hgt;
		const uint8 m_to = (middle >> 1) - to_hgt;

		// write middle heights
		if(  dir == koord::north  ) {
			*new_from_slope = encode_corners(corner_sw(from_slope), corner_se(from_slope), m_from, m_from);
			*new_to_slope =   encode_corners(m_to, m_to, corner_ne(to_slope), corner_nw(to_slope));
		}
		else if(  dir == koord::east  ) {
			*new_from_slope = encode_corners(corner_sw(from_slope), m_from, m_from, corner_nw(from_slope));
			*new_to_slope =   encode_corners(m_to, corner_se(to_slope), corner_ne(to_slope), m_to);
		}
		else if(  dir == koord::south  ) {
			*new_from_slope = encode_corners(m_from, m_from, corner_ne(from_slope), corner_nw(from_slope));
			*new_to_slope =   encode_corners(corner_sw(to_slope), corner_se(to_slope), m_to, m_to);
		}
		else if(  dir == koord::west  ) {
			*new_from_slope = encode_corners(m_from, corner_se(from_slope), corner_ne(from_slope), m_from);
			*new_to_slope =   encode_corners(corner_sw(to_slope), m_to, m_to, corner_nw(to_slope));
		}
		return true;
	}
	return false;
}

void way_builder_t::do_terraforming()
{
	uint32 last_terraformed = terraform_index.get_count();

	FOR(vector_tpl<uint32>, const i, terraform_index) { // index in route
		grund_t *from = welt->lookup(route[i]);
		uint8 from_slope = from->get_grund_hang();

		grund_t *to = welt->lookup(route[i+1]);
		uint8 to_slope = to->get_grund_hang();
		// calculate new slopes
		check_terraforming(from, to, &from_slope, &to_slope);
		bool changed = false;
		// change slope of from
		if(  from_slope != from->get_grund_hang()  ) {
			if(  from_slope == slope_t::all_up_two  ) {
				from->set_hoehe( from->get_hoehe() + 2 );
				from->set_grund_hang( slope_t::flat );
				route[i].z = from->get_hoehe();
			}
			else if(  from_slope != slope_t::all_up_one  ) {
				// bit of a hack to recognise single height slopes shifted up 1
				if(  from_slope > slope_t::all_up_one  &&  slope_t::is_single( from_slope-slope_t::all_up_one )  ) {
					from->set_hoehe( from->get_hoehe() + 1 );
					from_slope -= slope_t::all_up_one;
					route[i].z = from->get_hoehe();
				}
				from->set_grund_hang( from_slope );
			}
			else {
				from->set_hoehe( from->get_hoehe() + 1 );
				from->set_grund_hang( slope_t::flat );
				route[i].z = from->get_hoehe();
			}
			changed = true;
			if (last_terraformed != i) {
				// charge player
				player_t::book_construction_costs(player_builder, welt->get_settings().cst_set_slope, from->get_pos().get_2d(), ignore_wt);
			}
		}
		// change slope of to
		if(  to_slope != to->get_grund_hang()  ) {
			if(  to_slope == slope_t::all_up_two  ) {
				to->set_hoehe( to->get_hoehe() + 2 );
				to->set_grund_hang( slope_t::flat );
				route[i + 1].z = to->get_hoehe();
			}
			else if(  to_slope != slope_t::all_up_one  ) {
				// bit of a hack to recognise single height slopes shifted up 1
				if(  to_slope > slope_t::all_up_one  &&  slope_t::is_single( to_slope-slope_t::all_up_one )  ) {
					to->set_hoehe( to->get_hoehe() + 1 );
					to_slope -= slope_t::all_up_one;
					route[i + 1].z = to->get_hoehe();
				}
				to->set_grund_hang(to_slope);
			}
			else {
				to->set_hoehe( to->get_hoehe() + 1);
				to->set_grund_hang(slope_t::flat);
				route[i+1].z = to->get_hoehe();
			}
			changed = true;
			// charge player
			player_t::book_construction_costs(player_builder, welt->get_settings().cst_set_slope, to->get_pos().get_2d(), ignore_wt);
			last_terraformed = i+1; // do not pay twice for terraforming one tile
		}
		// recalc slope image of neighbors
		if (changed) {
			for(uint8 j=0; j<2; j++) {
				for(uint8 x=0; x<2; x++) {
					for(uint8 y=0; y<2; y++) {
						grund_t *gr = welt->lookup_kartenboden(route[i+j].get_2d()+koord(x,y));
						if (gr) {
							gr->calc_image();
						}
					}
				}
			}
		}
	}
}

void way_builder_t::check_for_bridge(const grund_t* parent_from, const grund_t* from, const vector_tpl<koord3d> &ziel)
{
	// wrong starting slope or tile already occupied with a way ...
	if (!slope_t::is_way(from->get_grund_hang())) {
		return;
	}

	/*
	 * now check existing ways:
	 * no tunnels/bridges at crossings and no track tunnels/bridges on roads (but road tunnels/bridges on tram are allowed).
	 * (keep in mind, that our waytype isn't currently on the tile and will be built later)
	 */
	const weg_t *way0 = from->get_weg_nr(0);
	const weg_t *way1 = from->get_weg_nr(1);
	if(  way0  ) {
		switch(  bautyp&bautyp_mask  ) {
			case schiene_tram:
			case strasse: {
				const weg_t *other = way1;
				if (  way0->get_waytype() != desc->get_wtyp()  ) {
					if (  way1  ) {
						// two different ways
						return;
					}
					other = way0;
				}
				if (  other  ) {
					if (  (bautyp&bautyp_mask) == strasse  ) {
						if (  other->get_waytype() != track_wt  ||  other->get_desc()->get_styp()!=type_tram  ) {
							// road only on tram
							return;
						}
					}
					else {
						if (  other->get_waytype() != road_wt  ) {
							// tram only on road
							return;
						}
					}
				}
			}
			/* FALLTHROUGH */

			default:
				if (way0->get_waytype()!=desc->get_wtyp()  ||  way1!=NULL) {
					// no other ways allowed
					return;
				}
		}
	}

	const koord zv=from->get_pos().get_2d()-parent_from->get_pos().get_2d();
	const ribi_t::ribi ribi = ribi_type(zv);

	// now check ribis of existing ways
	const ribi_t::ribi wayribi = way0 ? way0->get_ribi_unmasked() | (way1 ? way1->get_ribi_unmasked() : (ribi_t::ribi)ribi_t::none) : (ribi_t::ribi)ribi_t::none;
	if (  wayribi & (~ribi)  ) {
		// curves at bridge start
		return;
	}

	// ok, so now we do a closer investigation
	if(  bridge_desc  && (  ribi_type(from->get_grund_hang()) == ribi_t::backward(ribi_type(zv))  ||  from->get_grund_hang() == 0  )
		&&  bridge_builder_t::can_place_ramp(player_builder, from, desc->get_wtyp(),ribi_t::backward(ribi_type(zv)))  ) {
		// Try a bridge.
		const sint32 cost_difference = desc->get_maintenance() > 0 ? (bridge_desc->get_maintenance() * 4l + 3l) / desc->get_maintenance() : 16;
		// try eight possible lengths ..
		uint32 min_length = 1;
		for (uint8 i = 0; i < 8 && min_length <= welt->get_settings().way_max_bridge_len; ++i) {
			sint8 bridge_height;
			const char *error = NULL;
			koord3d end = bridge_builder_t::find_end_pos( player_builder, from->get_pos(), zv, bridge_desc, error, bridge_height, true, min_length );
			const grund_t* gr_end = welt->lookup(end);
			if(  gr_end == NULL) {
				// no valid end point found
				min_length++;
				continue;
			}
			uint32 length = koord_distance(from->get_pos(), end);
			if(!ziel.is_contained(end)  &&  bridge_builder_t::can_place_ramp(player_builder, gr_end, desc->get_wtyp(), ribi_type(zv))) {
				// If there is a slope on the starting tile, it's taken into account in is_allowed_step, but a bridge will be flat!
				sint8 num_slopes = (from->get_grund_hang() == slope_t::flat) ? 1 : -1;
				// On the end tile, we haven't to subtract way_count_slope, since is_allowed_step isn't called with this tile.
				num_slopes += (gr_end->get_grund_hang() == slope_t::flat) ? 1 : 0;
				next_gr.append(next_gr_t(welt->lookup(end), length * cost_difference + num_slopes*welt->get_settings().way_count_slope, build_straight | build_tunnel_bridge));
				min_length = length+1;
			}
			else {
				break;
			}
		}
		return;
	}

	if(  tunnel_desc  &&  ribi_type(from->get_grund_hang()) == ribi_type(zv)  ) {
		// uphill hang ... may be tunnel?
		const sint32 cost_difference = desc->get_maintenance() > 0 ? (tunnel_desc->get_maintenance() * 4l + 3l) / desc->get_maintenance() : 16;
		koord3d end = tunnel_builder_t::find_end_pos( player_builder, from->get_pos(), zv, tunnel_desc);
		if(  end != koord3d::invalid  &&  !ziel.is_contained(end)  ) {
			uint32 length = koord_distance(from->get_pos(), end);
			next_gr.append(next_gr_t(welt->lookup(end), length * cost_difference, build_straight | build_tunnel_bridge ));
			return;
		}
	}
}


way_builder_t::way_builder_t(player_t* player) : next_gr(32)
{
	player_builder     = player;
	bautyp = strasse;   // kann mit init_builder() gesetzt werden
	maximum = 2000;// CA $ PER TILE
	overtaking_mode = twoway_mode;
	street_flag = 0;
	height_offset = 0;
	fixed_height = false;
	fixed_height_z = 0;
	route_reversed = false;

	keep_existing_ways = false;
	keep_existing_city_roads = false;
	keep_existing_faster_ways = false;
	build_sidewalk = false;
	straight_route_mode = false;
	tunnel_dual_leg_allowed = false;
	allow_closed_diagonal = false;

	vehicle_offset = 0;
}


/**
 * If a way is built on top of another way, should the type
 * of the former way be kept or replaced (true == keep)
 */
void way_builder_t::set_keep_existing_ways(bool yesno)
{
	keep_existing_ways = yesno;
	keep_existing_faster_ways = false;
}


void way_builder_t::set_keep_existing_faster_ways(bool yesno)
{
	keep_existing_ways = false;
	keep_existing_faster_ways = yesno;
}


void way_builder_t::init_builder(bautyp_t wt, const way_desc_t *b, const tunnel_desc_t *tunnel, const bridge_desc_t *br)
{
	bautyp = wt;
	desc = b;
	bridge_desc = br;
	tunnel_desc = tunnel;
	if(wt&tunnel_flag  &&  tunnel==NULL) {
		dbg->fatal("way_builder_t::init_builder()","needs a tunnel description for an underground route!");
	}
	if((wt&bautyp_mask)==luft) {
		wt &= bautyp_mask | bot_flag;
	}
	if(player_builder==NULL) {
		bridge_desc = NULL;
		tunnel_desc = NULL;
	}
	else if(  bautyp != river  ) {
#ifdef AUTOMATIC_BRIDGES
		if(  bridge_desc == NULL  ) {
			bridge_desc = bridge_builder_t::find_bridge(b->get_wtyp(), 25, welt->get_timeline_year_month());
		}
#endif
#ifdef AUTOMATIC_TUNNELS
		if(  tunnel_desc == NULL  ) {
			tunnel_desc = tunnel_builder_t::get_tunnel_desc(b->get_wtyp(), 25, welt->get_timeline_year_month());
		}
#endif
	}
	DBG_MESSAGE("way_builder_t::init_builder()", "setting way type to %d, desc=%s, bridge_desc=%s, tunnel_desc=%s",
			bautyp,
			desc ? desc->get_name() : "NULL",
			bridge_desc ? bridge_desc->get_name() : "NULL",
			tunnel_desc ? tunnel_desc->get_name() : "NULL"
		);
}


void get_mini_maxi( const vector_tpl<koord3d> &ziel, koord3d &mini, koord3d &maxi )
{
	mini = maxi = ziel[0];
	FOR(vector_tpl<koord3d>, const& current, ziel) {
		if( current.x < mini.x ) {
			mini.x = current.x;
		} else if( current.x > maxi.x ) {
			maxi.x = current.x;
		}
		if( current.y < mini.y ) {
			mini.y = current.y;
		} else if( current.y > maxi.y ) {
			maxi.y = current.y;
		}
		if( current.z < mini.z ) {
			mini.z = current.z;
		} else if( current.z > maxi.z ) {
			maxi.z = current.z;
		}
	}
}


/* this routine uses A* to calculate the best route
 * beware: change the cost and you will mess up the system!
 * (but you can try, look at simuconf.tab)
 */
sint32 way_builder_t::intern_calc_route(const vector_tpl<koord3d> &start, const vector_tpl<koord3d> &ziel)
{
	// we clear it here probably twice: does not hurt ...
	route.clear();
	terraform_index.clear();

	// check for existing koordinates
	bool has_target_ground = false;
	FOR(vector_tpl<koord3d>, const& i, ziel) {
		has_target_ground |= welt->lookup(i) != 0;
	}
	if( !has_target_ground ) {
		return -1;
	}

	// calculate the minimal cuboid containing 'ziel'
	koord3d mini, maxi;
	get_mini_maxi( ziel, mini, maxi );

	// memory in static list ...
	if(route_t::nodes==NULL) {
		route_t::MAX_STEP = welt->get_settings().get_max_route_steps(); // may need very much memory => configurable
		route_t::nodes = new route_t::ANode[route_t::MAX_STEP+4+1];
	}

	static binary_heap_tpl <route_t::ANode *> queue;

	// initialize marker field
	marker_t& marker = marker_t::instance(welt->get_size().x, welt->get_size().y);

	// clear the queue (should be empty anyhow)
	queue.clear();

	// some thing for the search
	grund_t *to;
	koord3d gr_pos; // just the last valid pos ...
	route_t::ANode *tmp=NULL;
	uint32 step = 0;
	const grund_t* gr=NULL;

	FOR(vector_tpl<koord3d>, const& i, start) {
		gr = welt->lookup(i);

		// is valid ground?
		sint32 dummy;
		if( !gr || !is_allowed_step(gr,gr,&dummy) ) {
			// DBG_MESSAGE("way_builder_t::intern_calc_route()","cannot start on (%i,%i,%i)",start.x,start.y,start.z);
			continue;
		}
		tmp = &(route_t::nodes[step]);
		step ++;

		tmp->parent = NULL;
		tmp->gr = gr;
		tmp->f = calc_distance(i, mini, maxi);
		tmp->g = 0;
		tmp->dir = 0;
		tmp->count = 0;

		queue.insert(tmp);
	}

	if( queue.empty() ) {
		// no valid ground to start.
		return -1;
	}

	INT_CHECK("wegbauer 347");

	// get exclusively the tile list
	route_t::GET_NODE();

	// to speed up search, but may not find all shortest ways
	uint32 min_dist = 99999999;

//DBG_MESSAGE("route_t::itern_calc_route()","calc route from %d,%d,%d to %d,%d,%d",ziel.x, ziel.y, ziel.z, start.x, start.y, start.z);
	do {
		route_t::ANode *test_tmp = queue.pop();

		if(marker.test_and_mark(test_tmp->gr)) {
			// we were already here on a faster route, thus ignore this branch
			// (trading speed against memory consumption)
			continue;
		}

		tmp = test_tmp;
		gr = tmp->gr;
		gr_pos = gr->get_pos();

#ifdef DEBUG_ROUTES
DBG_DEBUG("insert to close","(%i,%i,%i)  f=%i",gr->get_pos().x,gr->get_pos().y,gr->get_pos().z,tmp->f);
#endif

		// already there
		if(  ziel.is_contained(gr_pos)  ||  tmp->g>maximum) {
			// we added a target to the closed list: we are finished
			break;
		}

		// the four possible directions plus any additional stuff due to already existing brides plus new ones ...
		next_gr.clear();

		// only one direction allowed ...
		const ribi_t::ribi straight_dir = tmp->parent!=NULL ? ribi_type(gr->get_pos() - tmp->parent->gr->get_pos()) : (ribi_t::ribi)ribi_t::all;

		// test directions
		// .. use only those that are allowed by current slope
		// .. do not go backward
		const ribi_t::ribi slope_dir = (slope_t::is_way_ns(gr->get_weg_hang()) ? ribi_t::northsouth : ribi_t::none) | (slope_t::is_way_ew(gr->get_weg_hang()) ? ribi_t::eastwest : ribi_t::none);
		const ribi_t::ribi test_dir = (tmp->count & build_straight)==0  ?  slope_dir  & ~ribi_t::backward(straight_dir)
		                                                                :  straight_dir;

		// testing all four possible directions
		for(ribi_t::ribi r=1; (r&16)==0; r<<=1) {
			if((r & test_dir)==0) {
				// not allowed to go this direction
				continue;
			}

			bool do_terraform = false;
			const koord zv(r);
			if(!gr->get_neighbour(to,invalid_wt,r)  ||  !check_slope(gr, to)) {
				// slopes do not match
				// terraforming enabled?
				if (bautyp==river  ||  (bautyp & terraform_flag) == 0) {
					continue;
				}
				// check terraforming (but not in curves)
				if (gr->get_grund_hang()==0  ||  (tmp->parent!=NULL  &&  tmp->parent->parent!=NULL  &&  r==straight_dir)) {
					to = welt->lookup_kartenboden(gr->get_pos().get_2d() + zv);
					if (to==NULL  ||  (check_slope(gr, to)  &&  gr->get_vmove(r)!=to->get_vmove(ribi_t::backward(r)))) {
						continue;
					}
					else {
						do_terraform = true;
					}
				}
				else {
					continue;
				}
			}

			// something valid?
			if(marker.is_marked(to)) {
				continue;
			}

			sint32 new_cost = 0;
			bool is_ok = is_allowed_step(gr,to,&new_cost);

			if(is_ok) {
				// now add it to the array ...
				next_gr.append(next_gr_t(to, new_cost, do_terraform ? build_straight | terraform : 0));
			}
			else if(tmp->parent!=NULL  &&  r==straight_dir  &&  (tmp->count & build_tunnel_bridge)==0) {
				// try to build a bridge or tunnel here, since we cannot go here ...
				check_for_bridge(tmp->parent->gr,gr,ziel);
			}
		}

		// now check all valid ones ...
		FOR(vector_tpl<next_gr_t>, const& r, next_gr) {
			to = r.gr;

			if(  to==NULL) {
				continue;
			}

			// new values for cost g
			uint32 new_g = tmp->g + r.cost;

			settings_t const& s = welt->get_settings();
			// check for curves (usually, one would need the lastlast and the last;
			// if not there, then we could just take the last
			uint8 current_dir;
			if(tmp->parent!=NULL) {
				current_dir = ribi_type( tmp->parent->gr->get_pos(), to->get_pos() );
				if(tmp->dir!=current_dir) {
					new_g += s.way_count_curve;
					if(tmp->parent->dir!=tmp->dir) {
						// discourage double turns
						new_g += s.way_count_double_curve;
					}
					else if(ribi_t::is_perpendicular(tmp->dir,current_dir)) {
						// discourage v turns heavily
						new_g += s.way_count_90_curve;
					}
				}
				else if(bautyp==leitung  &&  ribi_t::is_bend(current_dir)) {
					new_g += s.way_count_double_curve;
				}
				// extra malus leave an existing road after only one tile
				waytype_t const wt = desc->get_wtyp();
				if (tmp->parent->gr->hat_weg(wt) && !gr->hat_weg(wt) && to->hat_weg(wt)) {
					// but only if not straight track
					if(!ribi_t::is_straight(tmp->dir)) {
						new_g += s.way_count_leaving_road;
					}
				}
			}
			else {
				 current_dir = ribi_type( gr->get_pos(), to->get_pos() );
			}

			const uint32 new_dist = calc_distance( to->get_pos(), mini, maxi );

			// special check for kinks at the end
			if(new_dist==0  &&  current_dir!=tmp->dir) {
				// discourage turn on last tile
				new_g += s.way_count_double_curve;
			}

			if (new_dist == 0 && r.flag & terraform) {
				// no terraforming near target
				continue;
			}
			if(new_dist<min_dist) {
				min_dist = new_dist;
			}
			else if(new_dist>min_dist+50) {
				// skip, if too far from current minimum tile
				// will not find some ways, but will be much faster ...
				// also it will avoid too big detours, which is probably also not the way, the builder intended
				continue;
			}


			const uint32 new_f = new_g+new_dist;

			if((step&0x03)==0) {
				INT_CHECK( "wegbauer 1347" );
#ifdef DEBUG_ROUTES
				if((step&1023)==0) {minimap_t::get_instance()->calc_map();}
#endif
			}

			// not in there or taken out => add new
			route_t::ANode *k=&(route_t::nodes[step]);
			step++;

			k->parent = tmp;
			k->gr = to;
			k->g = new_g;
			k->f = new_f;
			k->dir = current_dir;
			// count is unused here, use it as flag-variable instead
			k->count = r.flag;

			queue.insert( k );

#ifdef DEBUG_ROUTES
DBG_DEBUG("insert to open","(%i,%i,%i)  f=%i",to->get_pos().x,to->get_pos().y,to->get_pos().z,k->f);
#endif
		}

	} while (!queue.empty() && step < route_t::MAX_STEP);

#ifdef DEBUG_ROUTES
DBG_DEBUG("way_builder_t::intern_calc_route()","steps=%i  (max %i) in route, open %i, cost %u",step,route_t::MAX_STEP,queue.get_count(),tmp->g);
#endif
	INT_CHECK("wegbauer 194");

	route_t::RELEASE_NODE();

	// target reached?
	if(  !ziel.is_contained(gr->get_pos())  ||  step>=route_t::MAX_STEP  ||  tmp->parent==NULL  ||  tmp->g > maximum  ) {
		if (step>=route_t::MAX_STEP) {
			dbg->warning("way_builder_t::intern_calc_route()","Too many steps (%i>=max %i) in route (too long/complex)",step,route_t::MAX_STEP);
		}
		return -1;
	}
	else {
		const sint32 cost = tmp->g;
		// reached => construct route
		while(tmp != NULL) {
			route.append(tmp->gr->get_pos());
			if (tmp->count & terraform) {
				terraform_index.append(route.get_count()-1);
			}
			tmp = tmp->parent;
		}
		return cost;
	}
}


void way_builder_t::intern_calc_straight_route(const koord3d start, const koord3d ziel)
{
	bool ok = true;

	sint32 dummy_cost;
	const grund_t *start_gr = welt->lookup(start);
	const grund_t *test_bd = start_gr;
	if(  start==ziel  &&  (bautyp&elevated_flag)==0  &&  (bautyp&tunnel_flag)==0  ) {
		// we need to check crossing
		if(!check_crossing(koord(0,0), test_bd, desc, player_builder)) {
			return;
		}
	}
	ok = false;
	if (test_bd  &&  is_allowed_step(test_bd,test_bd,&dummy_cost)  ) {
		//there is a legal ground at the start
		ok = true;
	}
	if (ok  &&  (bautyp&tunnel_flag) && !test_bd->ist_tunnel()) {
		// start tunnelbuilding in tunnels
		return;
	}
	if (bautyp&elevated_flag) {
		test_bd = welt->lookup(start + koord3d(0, 0, get_way_height_offset(start_gr)));
		if (test_bd  &&  is_allowed_step(test_bd,test_bd,&dummy_cost, true)  ) {
			//there is a legal way at the upper layer of start
			ok = true;
		}
	}
	if (!ok) {
		//target is not suitable
		return;
	}
	const grund_t *ziel_gr = welt->lookup(ziel);
	test_bd = ziel_gr;
	// we have to reach target height if no tunnel building or (target ground does not exists or is underground).
	// in full underground mode if there is no tunnel under cursor, kartenboden gets selected
	const bool target_3d = (bautyp&tunnel_flag)==0  ||  test_bd==NULL  ||  !test_bd->ist_karten_boden();
	if((bautyp&tunnel_flag)==0) {
		//same thing to the target point
		ok = false;
		if (test_bd  &&  is_allowed_step(test_bd,test_bd,&dummy_cost)  ) {
			//there is a legal ground at the target
			ok = true;
		}
		if (bautyp&elevated_flag) {
			test_bd = welt->lookup(ziel + koord3d(0, 0, get_way_height_offset(ziel_gr)));
			if (test_bd  &&  is_allowed_step(test_bd,test_bd,&dummy_cost, true)  ) {
				//there is a legal way at the upper layer of the target
				ok = true;
			}
		}
		if(!ok) {
			return;
		}
	}

	koord3d pos=start;

	route.clear();
	route.append(start);
	terraform_index.clear();
	bool check_terraform = start.x==ziel.x  ||  start.y==ziel.y;

	while(pos.get_2d()!=ziel.get_2d()  &&  ok) {

		bool do_terraform = false;
		// shortest way
		ribi_t::ribi diff;
		if(abs(pos.x-ziel.x)>=abs(pos.y-ziel.y)) {
			diff = (pos.x>ziel.x) ? ribi_t::west : ribi_t::east;
		}
		else {
			diff = (pos.y>ziel.y) ? ribi_t::north : ribi_t::south;
		}
		if(bautyp&tunnel_flag) {
			// create fake tunnel grounds if needed
			bool bd_von_new = false, bd_nach_new = false;
			grund_t *bd_von = welt->lookup(pos);
			if(  bd_von == NULL ) {
				bd_von = new tunnelboden_t(pos, slope_t::flat);
				bd_von_new = true;
			}
			// take care of slopes
			pos.z = bd_von->get_vmove(diff);

			// check next tile
			grund_t *bd_nach = welt->lookup(pos + diff);
			if(  !bd_nach  ) {
				// check for slope down ...
				bd_nach = welt->lookup(pos + diff + koord3d(0,0,-1));
				if(  !bd_nach  ) {
					bd_nach = welt->lookup(pos + diff + koord3d(0,0,-2));
				}
				if(  bd_nach  &&  bd_nach->get_weg_hang() == slope_t::flat  ) {
					// Don't care about _flat_ tunnels below.
					bd_nach = NULL;
				}
			}
			if(  bd_nach == NULL  ){
				bd_nach = new tunnelboden_t(pos + diff, slope_t::flat);
				bd_nach_new = true;
			}
			// check for tunnel and right slope
			ok = ok && bd_nach->ist_tunnel() && bd_nach->get_vmove(ribi_t::backward(diff))==pos.z;
			// all other checks are done here (crossings, stations etc)
			ok = ok && is_allowed_step(bd_von, bd_nach, &dummy_cost);

			// advance position
			pos = bd_nach->get_pos();

			// check new tile: ground must be above tunnel and below sea
			grund_t *gr = welt->lookup_kartenboden(pos.get_2d());
			ok = ok  &&  (gr->get_hoehe() > pos.z)  &&  (!gr->is_water()  ||  (welt->lookup_hgt(pos.get_2d()) > pos.z) );

			if (bd_von_new) {
				delete bd_von;
			}
			if (bd_nach_new) {
				delete bd_nach;
			}
		}
		else {
			grund_t *bd_von = welt->lookup(pos);
			ok = false;
			grund_t *bd_nach = NULL;
			if ( bd_von ) {
				if (bd_von->get_neighbour(bd_nach, invalid_wt, diff) && check_slope(bd_von, bd_nach)) {
					ok = true;
				}
				else {
					// slopes do not match
					// terraforming enabled?  or able to follow upper layer?
					if ((bautyp==river  ||  (bautyp & terraform_flag) == 0)  &&  (bautyp&elevated_flag) == 0  ) {
						break;
					}
					// check terraforming (but not in curves)
					if (check_terraform) {
						bd_nach = welt->lookup_kartenboden(bd_von->get_pos().get_2d() + diff);
						if (bd_nach==NULL  ||  (check_slope(bd_von, bd_nach)  &&  bd_von->get_vmove(diff)!=bd_nach->get_vmove(ribi_t::backward(diff)))) {
							ok = false;
						}
						else {
							do_terraform = true;
							ok = true;
						}
					}
				}
				// allowed ground?
				ok = ok  &&  bd_nach  &&  is_allowed_step(bd_von,bd_nach,&dummy_cost);
				if (ok) {
					pos = bd_nach->get_pos();
				}
			}
			// if failed
			if (!ok  &&  bautyp&elevated_flag) {
				//search following the upper layer
				const grund_t *base_von = welt->lookup(pos);
				bd_von = welt->lookup(pos + koord3d(0, 0, get_way_height_offset(base_von)));
				if(bd_von  &&  bd_von->get_neighbour(bd_nach, invalid_wt, diff)  &&  check_slope(bd_von, bd_nach)  &&  is_allowed_step(bd_von, bd_nach, &dummy_cost, true)  ) {
					ok = true;
					grund_t *base_nach = find_base_for_elevated(bd_nach->get_pos());
					pos = base_nach ? base_nach->get_pos() : bd_nach->get_pos() - koord3d(0, 0, get_way_height_offset(base_von));
				}
			}
			check_terraform = pos.x==ziel.x  ||  pos.y==ziel.y;
		}

		route.append(pos);
		if (do_terraform) {
			terraform_index.append(route.get_count()-2);
		}
		DBG_MESSAGE("way_builder_t::calc_straight_route()","step %s = %i",koord(diff).get_str(),ok);
	}
	ok = ok && ( target_3d ? pos==ziel : pos.get_2d()==ziel.get_2d() );

	// we can built a straight route?
	if(ok) {
DBG_MESSAGE("way_builder_t::intern_calc_straight_route()","found straight route max_n=%i",get_count()-1);
	}
	else {
		route.clear();
		terraform_index.clear();
	}
}

/* this routine uses A* to calculate the best route
 * beware: change the cost and you will mess up the system!
 * (but you can try, look at simuconf.tab)
 */
/* It should not be river/airport/tunnel/bridge/terraformable
 */
sint32 way_builder_t::intern_calc_route_elevated(const koord3d start, const koord3d ziel)
{
	// we clear it here probably twice: does not hurt ...
	route.clear();
	terraform_index.clear();

	const koord3d koordup(0, 0, welt->get_settings().get_way_height_clearance() + height_offset);

	// check for existing koordinates
	const grund_t *ziel_gr = welt->lookup(ziel);
	bool has_target_ground = ziel_gr || welt->lookup(ziel + koord3d(0, 0, get_way_height_offset(ziel_gr)));
	if( !has_target_ground ) {
		return -1;
	}


	// memory in static list ...
	if(route_t::nodes==NULL) {
		route_t::MAX_STEP = welt->get_settings().get_max_route_steps(); // may need very much memory => configurable
		route_t::nodes = new route_t::ANode[route_t::MAX_STEP+4+1];
	}

	static binary_heap_tpl <route_t::ANode *> queue;

	// initialize marker field
	marker_t& markerbelow = marker_t::instance(welt->get_size().x, welt->get_size().y);
	marker_t& markerabove = marker_t::instance_second(welt->get_size().x, welt->get_size().y);

	// clear the queue (should be empty anyhow)
	queue.clear();

	// some thing for the search
	grund_t *to;
	koord3d gr_pos; // just the last valid pos ...
	route_t::ANode *tmp=NULL;
	uint32 step = 0;
	const grund_t *gr=NULL, *gu = NULL;

	gr = welt->lookup(start);
		// is valid ground?
	sint32 dummy;
	if( gr && is_allowed_step(gr,gr,&dummy) ) {
		// DBG_MESSAGE("way_builder_t::intern_calc_route()","cannot start on (%i,%i,%i)",start.x,start.y,start.z);
		tmp = &(route_t::nodes[step]);
		step ++;
		tmp->parent = NULL;
		tmp->gr = gr;
		tmp->f = calc_distance(start, ziel, ziel);
		tmp->g = 0;
		tmp->dir = 0;

		tmp->count = 0;

		queue.insert(tmp);
	}

	gu = welt->lookup(start + koord3d(0, 0, get_way_height_offset(gr)));
	if( gu && is_allowed_step(gu,gu,&dummy, true) ) {
		// DBG_MESSAGE("way_builder_t::intern_calc_route()","cannot start on (%i,%i,%i)",start.x,start.y,start.z);
		tmp = &(route_t::nodes[step]);
		step ++;
		tmp->parent = NULL;
		tmp->gr = gu;
		tmp->f = calc_distance(start, ziel, ziel);
		tmp->g = 0;
		tmp->dir = 0;

		tmp->count = is_upperlayer;

		queue.insert(tmp);
	}


	if( queue.empty() ) {
		// no valid ground to start.
		return -1;
	}

	INT_CHECK("wegbauer 347");

	// get exclusively the tile list
	route_t::GET_NODE();

	// to speed up search, but may not find all shortest ways
	uint32 min_dist = 99999999;

//DBG_MESSAGE("route_t::itern_calc_route()","calc route from %d,%d,%d to %d,%d,%d",ziel.x, ziel.y, ziel.z, start.x, start.y, start.z);
	do {
		route_t::ANode *test_tmp = queue.pop();

		if(  (test_tmp->count&is_upperlayer?markerabove:markerbelow).test_and_mark(test_tmp->gr)  ) {
			// we were already here on a faster route, thus ignore this branch
			// (trading speed against memory consumption)
			continue;
		}

		tmp = test_tmp;
		if(test_tmp->count & is_upperlayer) {
			gu = tmp->gr;
			gr = find_base_for_elevated(gu->get_pos());
			gr_pos = gr ? gr->get_pos() : gu->get_pos() - koordup;
		}
		else {
			gr = tmp->gr;
			gr_pos = gr->get_pos();
			gu = welt->lookup(gr_pos + koord3d(0, 0, get_way_height_offset(gr)));
		}

#ifdef DEBUG_ROUTES
DBG_DEBUG("insert to close","(%i,%i,%i)  f=%i",gr->get_pos().x,gr->get_pos().y,gr->get_pos().z,tmp->f);
#endif

		// already there
		if(  ziel == gr_pos  ||  tmp->g>maximum) {
			// we added a target to the closed list: we are finished
			break;
		}

		// the four possible directions plus any additional stuff due to already existing brides plus new ones ...
		next_gr.clear();

		//search following the lower layer
		if(gr) {

			// only one direction allowed ...
			const ribi_t::ribi straight_dir = tmp->parent!=NULL ? ribi_type(gr->get_pos() - tmp->parent->gr->get_pos()) : (ribi_t::ribi)ribi_t::all;

			// test directions
			// .. use only those that are allowed by current slope
			// .. do not go backward
			const ribi_t::ribi slope_dir = (slope_t::is_way_ns(gr->get_weg_hang()) ? ribi_t::northsouth : ribi_t::none) | (slope_t::is_way_ew(gr->get_weg_hang()) ? ribi_t::eastwest : ribi_t::none);
			const ribi_t::ribi test_dir = (tmp->count & build_straight)==0  ?  slope_dir  & ~ribi_t::backward(straight_dir)
		                                                                :  straight_dir;

			// testing all four possible directions
			for(ribi_t::ribi r=1; (r&16)==0; r<<=1) {
				if((r & test_dir)==0) {
					// not allowed to go this direction
					continue;
				}

				const koord zv(r);
				if(!gr->get_neighbour(to,invalid_wt,r)  ||  !check_slope(gr, to)) {
					// slopes do not match
					continue;
				}

				// something valid?
				if(markerbelow.is_marked(to)) {
					continue;
				}

				sint32 new_cost = 0;
				bool is_ok = is_allowed_step(gr,to,&new_cost);

				if(is_ok) {
					// now add it to the array ...
					next_gr.append(next_gr_t(to, new_cost, 0));
				}
			}
		}

		//search following the upper layer
		if(gu) {

			// only one direction allowed ...
			const ribi_t::ribi straight_dir = tmp->parent!=NULL ? ribi_type(gu->get_pos() - tmp->parent->gr->get_pos()) : (ribi_t::ribi)ribi_t::all;

			// test directions
			// .. use only those that are allowed by current slope
			// .. do not go backward
			const ribi_t::ribi slope_dir = (slope_t::is_way_ns(gu->get_weg_hang()) ? ribi_t::northsouth : ribi_t::none) | (slope_t::is_way_ew(gu->get_weg_hang()) ? ribi_t::eastwest : ribi_t::none);
			const ribi_t::ribi test_dir = (tmp->count & build_straight)==0  ?  slope_dir  & ~ribi_t::backward(straight_dir)
		                                                                :  straight_dir;

			// testing all four possible directions
			for(ribi_t::ribi r=1; (r&16)==0; r<<=1) {
				if((r & test_dir)==0) {
					// not allowed to go this direction
					continue;
				}

				const koord zv(r);
				if(!gu->get_neighbour(to,invalid_wt,r)  ||  !check_slope(gu, to)) {
					// slopes do not match
					continue;
				}

				// something valid?
				if(markerabove.is_marked(to)) {
					continue;
				}

				sint32 new_cost = 0;
				bool is_ok = is_allowed_step(gu,to,&new_cost, true);

				if(is_ok) {
					// now add it to the array ...
					next_gr.append(next_gr_t(to, new_cost, is_upperlayer));
				}
			}
		}

		// now check all valid ones ...
		FOR(vector_tpl<next_gr_t>, const& r, next_gr) {
			to = r.gr;

			if(  to==NULL) {
				continue;
			}

			// new values for cost g
			uint32 new_g = tmp->g + r.cost;

			settings_t const& s = welt->get_settings();
			// check for curves (usually, one would need the lastlast and the last;
			// if not there, then we could just take the last
			uint8 current_dir;
			if(tmp->parent!=NULL) {
				current_dir = ribi_type( tmp->parent->gr->get_pos(), to->get_pos() );
				if(tmp->dir!=current_dir) {
					new_g += s.way_count_curve;
					if(tmp->parent->dir!=tmp->dir) {
						// discourage double turns
						new_g += s.way_count_double_curve;
					}
					else if(ribi_t::is_perpendicular(tmp->dir,current_dir)) {
						// discourage v turns heavily
						new_g += s.way_count_90_curve;
					}
				}
				else if(bautyp==leitung  &&  ribi_t::is_bend(current_dir)) {
					new_g += s.way_count_double_curve;
				}
				// extra malus leave an existing road after only one tile
				waytype_t const wt = desc->get_wtyp();
				if (tmp->parent->gr->hat_weg(wt) && !(gr? gr: gu)->hat_weg(wt) && to->hat_weg(wt)) {
					// but only if not straight track
					if(!ribi_t::is_straight(tmp->dir)) {
						new_g += s.way_count_leaving_road;
					}
				}
			}
			else {
				 current_dir = ribi_type( gr_pos, to->get_pos() );
			}

			const uint32 new_dist = calc_distance( to->get_pos(), ziel, ziel );

			// special check for kinks at the end
			if(new_dist==0  &&  current_dir!=tmp->dir) {
				// discourage turn on last tile
				new_g += s.way_count_double_curve;
			}

			if(new_dist<min_dist) {
				min_dist = new_dist;
			}
			else if(new_dist>min_dist+50) {
				// skip, if too far from current minimum tile
				// will not find some ways, but will be much faster ...
				// also it will avoid too big detours, which is probably also not the way, the builder intended
				continue;
			}


			const uint32 new_f = new_g+new_dist;

			if((step&0x03)==0) {
				INT_CHECK( "wegbauer 1347" );
#ifdef DEBUG_ROUTES
				if((step&1023)==0) {minimap_t::get_instance()->calc_map();}
#endif
			}

			// not in there or taken out => add new
			route_t::ANode *k=&(route_t::nodes[step]);
			step++;

			k->parent = tmp;
			k->gr = to;
			k->g = new_g;
			k->f = new_f;
			k->dir = current_dir;
			// count is unused here, use it as flag-variable instead
			k->count = r.flag;

			queue.insert( k );

#ifdef DEBUG_ROUTES
DBG_DEBUG("insert to open","(%i,%i,%i)  f=%i",to->get_pos().x,to->get_pos().y,to->get_pos().z,k->f);
#endif
		}

	} while (!queue.empty() && step < route_t::MAX_STEP);

#ifdef DEBUG_ROUTES
DBG_DEBUG("way_builder_t::intern_calc_route()","steps=%i  (max %i) in route, open %i, cost %u",step,route_t::MAX_STEP,queue.get_count(),tmp->g);
#endif
	INT_CHECK("wegbauer 194");

	route_t::RELEASE_NODE();

	// target reached?
	if(  !(ziel == gr_pos)  ||  step>=route_t::MAX_STEP  ||  tmp->parent==NULL  ||  tmp->g > maximum  ) {
		if (step>=route_t::MAX_STEP) {
			dbg->warning("way_builder_t::intern_calc_route()","Too many steps (%i>=max %i) in route (too long/complex)",step,route_t::MAX_STEP);
		}
		return -1;
	}
	else {
		const sint32 cost = tmp->g;
		// reached => construct route
		while(tmp != NULL) {
			if(tmp->count & is_upperlayer) {
				grund_t *base = find_base_for_elevated(tmp->gr->get_pos());
				route.append(base ? base->get_pos() : tmp->gr->get_pos() - koordup);
			} else {
				route.append(tmp->gr->get_pos() );
			}
			tmp = tmp->parent;
		}
		return cost;
	}
}


/* A* route search for an elevated way at the fixed height fixed_height_z:
 * the search runs on the 2D map, the surface ground of each tile serves as tile handle
 * in the nodes and the marker (the grounds at the way height might not exist yet).
 */
sint32 way_builder_t::intern_calc_route_fixed_height(const koord3d start, const koord3d ziel)
{
	route.clear();
	terraform_index.clear();

	const sint8 z = fixed_height_z;
	const koord start2d = start.get_2d();
	const koord ziel2d = ziel.get_2d();
	const koord3d ziel3d(ziel2d, z);

	// fake empty elevated tiles
	static monorailboden_t from_dummy(koord3d::invalid, slope_t::flat);
	static monorailboden_t to_dummy(koord3d::invalid, slope_t::flat);

	grund_t *start_handle = welt->lookup_kartenboden(start2d);
	if(  start_handle==NULL  ||  welt->lookup_kartenboden(ziel2d)==NULL  ) {
		return -1;
	}
	{
		grund_t *gr = get_fixed_height_ground(start2d, from_dummy);
		sint32 dummy = 0;
		if(  !is_allowed_step(gr, gr, &dummy)  ) {
			return -1;
		}
	}

	// memory in static list ...
	if(route_t::nodes==NULL) {
		route_t::MAX_STEP = welt->get_settings().get_max_route_steps(); // may need very much memory => configurable
		route_t::nodes = new route_t::ANode[route_t::MAX_STEP+4+1];
	}

	static binary_heap_tpl <route_t::ANode *> queue;

	// initialize marker field
	marker_t& marker = marker_t::instance(welt->get_size().x, welt->get_size().y);

	// clear the queue (should be empty anyhow)
	queue.clear();

	route_t::ANode *tmp = NULL;
	uint32 step = 0;
	koord pos = start2d;

	// get exclusively the tile list
	route_t::GET_NODE();

	tmp = &(route_t::nodes[step]);
	step ++;
	tmp->parent = NULL;
	tmp->gr = start_handle;
	tmp->f = calc_distance(koord3d(start2d, z), ziel3d, ziel3d);
	tmp->g = 0;
	tmp->dir = 0;
	tmp->count = 0;
	queue.insert(tmp);

	INT_CHECK("wegbauer fixed height 1");

	// to speed up search, but may not find all shortest ways
	uint32 min_dist = 99999999;
	settings_t const& s = welt->get_settings();

	do {
		route_t::ANode *test_tmp = queue.pop();

		if(  marker.test_and_mark(test_tmp->gr)  ) {
			// we were already here on a faster route, thus ignore this branch
			continue;
		}

		tmp = test_tmp;
		pos = tmp->gr->get_pos().get_2d();

		if(  pos==ziel2d  ||  tmp->g>maximum  ) {
			// we added a target to the closed list: we are finished
			break;
		}

		grund_t *from = get_fixed_height_ground(pos, from_dummy);

		// do not go backward; on an existing sloped elevated tile only along the slope
		const ribi_t::ribi straight_dir = tmp->parent!=NULL ? ribi_type(pos - tmp->parent->gr->get_pos().get_2d()) : (ribi_t::ribi)ribi_t::all;
		const ribi_t::ribi slope_dir = (slope_t::is_way_ns(from->get_weg_hang()) ? ribi_t::northsouth : ribi_t::none) | (slope_t::is_way_ew(from->get_weg_hang()) ? ribi_t::eastwest : ribi_t::none);
		const ribi_t::ribi test_dir = slope_dir & ~ribi_t::backward(straight_dir);

		next_gr.clear();
		for(ribi_t::ribi r=1; (r&16)==0; r<<=1) {
			if((r & test_dir)==0) {
				continue;
			}
			grund_t *handle = welt->lookup_kartenboden(pos + koord(r));
			if(  handle==NULL  ||  marker.is_marked(handle)  ) {
				continue;
			}
			grund_t *to = get_fixed_height_ground(pos + koord(r), to_dummy);
			// the way must stay at the same height across the tile border
			if(  from->get_vmove(r)!=to->get_vmove(ribi_t::backward(r))  ||  !check_slope(from, to)  ) {
				continue;
			}
			sint32 new_cost = 0;
			if(  is_allowed_step(from, to, &new_cost)  ) {
				next_gr.append(next_gr_t(handle, new_cost, 0));
			}
		}

		// now check all valid ones ...
		FOR(vector_tpl<next_gr_t>, const& r, next_gr) {
			const koord to_pos = r.gr->get_pos().get_2d();

			// new values for cost g
			uint32 new_g = tmp->g + r.cost;

			// check for curves
			uint8 current_dir;
			if(tmp->parent!=NULL) {
				current_dir = ribi_type( tmp->parent->gr->get_pos().get_2d(), to_pos );
				if(tmp->dir!=current_dir) {
					new_g += s.way_count_curve;
					if(tmp->parent->dir!=tmp->dir) {
						// discourage double turns
						new_g += s.way_count_double_curve;
					}
					else if(ribi_t::is_perpendicular(tmp->dir,current_dir)) {
						// discourage v turns heavily
						new_g += s.way_count_90_curve;
					}
				}
			}
			else {
				current_dir = ribi_type( pos, to_pos );
			}

			const uint32 new_dist = calc_distance( koord3d(to_pos, z), ziel3d, ziel3d );

			// special check for kinks at the end
			if(new_dist==0  &&  current_dir!=tmp->dir) {
				// discourage turn on last tile
				new_g += s.way_count_double_curve;
			}

			if(new_dist<min_dist) {
				min_dist = new_dist;
			}
			else if(new_dist>min_dist+50) {
				// skip, if too far from current minimum tile
				continue;
			}

			if((step&0x03)==0) {
				INT_CHECK( "wegbauer fixed height 2" );
			}

			route_t::ANode *k=&(route_t::nodes[step]);
			step++;

			k->parent = tmp;
			k->gr = r.gr;
			k->g = new_g;
			k->f = new_g+new_dist;
			k->dir = current_dir;
			k->count = 0;

			queue.insert( k );
		}

	} while (!queue.empty() && step < route_t::MAX_STEP);

	INT_CHECK("wegbauer fixed height 3");

	route_t::RELEASE_NODE();

	// target reached?
	if(  pos!=ziel2d  ||  step>=route_t::MAX_STEP  ||  tmp->parent==NULL  ||  tmp->g > maximum  ) {
		if (step>=route_t::MAX_STEP) {
			dbg->warning("way_builder_t::intern_calc_route_fixed_height()","Too many steps (%i>=max %i) in route (too long/complex)",step,route_t::MAX_STEP);
		}
		return -1;
	}

	const sint32 cost = tmp->g;
	// reached => construct route (positions of the elevated tiles)
	while(tmp != NULL) {
		route.append( koord3d(tmp->gr->get_pos().get_2d(), z) );
		tmp = tmp->parent;
	}
	return cost;
}


void way_builder_t::intern_calc_straight_route_fixed_height(const koord3d start, const koord3d ziel)
{
	route.clear();
	terraform_index.clear();

	const sint8 z = fixed_height_z;
	koord pos = start.get_2d();
	const koord ziel2d = ziel.get_2d();
	if(  !welt->is_within_limits(pos)  ||  !welt->is_within_limits(ziel2d)  ) {
		return;
	}

	// fake empty elevated tiles
	static monorailboden_t from_dummy(koord3d::invalid, slope_t::flat);
	static monorailboden_t to_dummy(koord3d::invalid, slope_t::flat);

	sint32 dummy_cost = 0;
	grund_t *from = get_fixed_height_ground(pos, from_dummy);
	bool ok = is_allowed_step(from, from, &dummy_cost);
	route.append( koord3d(pos, z) );

	while(  ok  &&  pos!=ziel2d  ) {
		// shortest way
		ribi_t::ribi diff;
		if(abs(pos.x-ziel2d.x)>=abs(pos.y-ziel2d.y)) {
			diff = (pos.x>ziel2d.x) ? ribi_t::west : ribi_t::east;
		}
		else {
			diff = (pos.y>ziel2d.y) ? ribi_t::north : ribi_t::south;
		}
		grund_t *to = get_fixed_height_ground(pos + koord(diff), to_dummy);
		// the way must stay at the same height across the tile border
		ok = from->get_vmove(diff)==to->get_vmove(ribi_t::backward(diff))  &&  check_slope(from, to)  &&  is_allowed_step(from, to, &dummy_cost);

		pos += koord(diff);
		route.append( koord3d(pos, z) );
		// the next step starts here (from_dummy must not alias to_dummy)
		from = get_fixed_height_ground(pos, from_dummy);
		DBG_MESSAGE("way_builder_t::intern_calc_straight_route_fixed_height()","step %s = %i",koord(diff).get_str(),ok);
	}

	if(  !ok  ) {
		route.clear();
		terraform_index.clear();
	}
}


// special for starting/landing runways
bool way_builder_t::intern_calc_route_runways(koord3d start3d, const koord3d ziel3d)
{
	route.clear();
	terraform_index.clear();

	const koord start=start3d.get_2d();
	const koord ziel=ziel3d.get_2d();
	// check for straight line!
	const ribi_t::ribi ribi = ribi_type( start, ziel );
	if(  !ribi_t::is_straight(ribi)  ) {
		// only straight runways!
		return false;
	}
	const ribi_t::ribi ribi_straight = ribi_t::doubles(ribi);

	// not too close to the border?
	// if(  !(welt->is_within_limits(start-koord(5,5))  &&  welt->is_within_limits(start+koord(5,5)))  ||
	    //  !(welt->is_within_limits(ziel-koord(5,5))  &&  welt->is_within_limits(ziel+koord(5,5)))  ) {
	const uint16 border=15;
	if(	 !(welt->is_within_limits(start-koord(border,border))  &&  welt->is_within_limits(start+koord(border,border)))  ||
		 !(welt->is_within_limits(ziel-koord(border,border))  &&  welt->is_within_limits(ziel+koord(border,border)))  ) {
		if(player_builder==welt->get_active_player()) {
			news_img* const win = new news_img("Zu nah am Kartenrand");
			create_win( win, w_time_delete, magic_none);
			return false;
		}
	}

	// now try begin and endpoint
	const koord zv(ribi);
	// end start
	const grund_t *gr = welt->lookup_kartenboden(start);
	const weg_t *weg = gr->get_weg(air_wt);
	if(weg  &&  !ribi_t::is_straight(weg->get_ribi()|ribi_straight)  ) {
		// cannot connect with curve at the end
		return false;
	}
	if(  weg  &&  weg->get_desc()->get_styp()==type_flat  ) {
		//  could not continue taxiway with runway
		return false;
	}
	// check end
	gr = welt->lookup_kartenboden(ziel);
	weg = gr->get_weg(air_wt);
	if(weg  &&  !ribi_t::is_straight(weg->get_ribi()|ribi_straight)  ) {
		// cannot connect with curve at the end
		return false;
	}
	if(  weg  &&  weg->get_desc()->get_styp()==type_flat  ) {
		//  could not continue taxiway with runway
		return false;
	}
	// now try a straight line with no crossings and no curves at the end
	const int dist=koord_distance( ziel, start );
	grund_t *from = welt->lookup_kartenboden(start);
	for(  int i=0;  i<=dist;  i++  ) {
		grund_t *to = welt->lookup_kartenboden(start+zv*i);
		sint32 dummy;
		if (!is_allowed_step(from, to, &dummy)) {
			return false;
		}
		weg = to->get_weg(air_wt);
		if(  weg  &&  weg->get_desc()->get_styp()==type_runway  &&  (ribi_t::is_threeway(weg->get_ribi_unmasked()|ribi_straight))  &&  (weg->get_ribi_unmasked()|ribi_straight)!=ribi_t::all  ) {
			// only fourway crossings of runways allowed, no threeways => fail
			return false;
		}
		from = to;
	}
	// now we can build here
	route.clear();
	terraform_index.clear();
	route.resize(dist + 2);
	for(  int i=0;  i<=dist;  i++  ) {
		route.append(welt->lookup_kartenboden(start + zv * i)->get_pos());
	}
	return true;
}


/*
 * calc_straight_route (maximum one curve, including diagonals)
 */
void way_builder_t::check_dual_leg_merges()
{
	if(  desc==NULL  ) {
		return;
	}
	const waytype_t wtyp = desc->get_wtyp();
	for(  uint32 i=0;  i<get_count();  i++  ) {
		const grund_t *gr = welt->lookup(route[i]);
		if(  gr==NULL  ||  !gr->would_merge_same_waytype_legs(wtyp, route.get_short_ribi(i))  ) {
			continue;
		}
		// merging rebuilds both legs into one way: both must be ours, and no halt may be here
		// (a halt cannot sit on the resulting junction)
		if(  gr->is_halt()
		  ||  !check_owner(gr->get_weg_leg(wtyp, 0)->get_owner(), player_builder)
		  ||  !check_owner(gr->get_weg_leg(wtyp, 1)->get_owner(), player_builder)  ) {
			route.clear();
			terraform_index.clear();
			return;
		}
	}
}


void way_builder_t::calc_straight_route(koord3d start, const koord3d ziel)
{
	DBG_MESSAGE("way_builder_t::calc_straight_route()","from %d,%d,%d to %d,%d,%d",start.x,start.y,start.z, ziel.x,ziel.y,ziel.z );
	straight_route_mode = true;
	if(bautyp==luft  &&  desc->get_styp()==type_runway) {
		// these are straight anyway ...
		intern_calc_route_runways(start, ziel);
	}
	else if(  fixed_height  &&  (bautyp&elevated_flag)  ) {
		intern_calc_straight_route_fixed_height(start,ziel);
		if (route.empty()) {
			intern_calc_straight_route_fixed_height(ziel,start);
			route_reversed = true;
		}
	}
	else {
		intern_calc_straight_route(start,ziel);
		if (route.empty()) {
			intern_calc_straight_route(ziel,start);
			route_reversed = true;
		}
	}
	check_dual_leg_merges();
}


bool way_builder_t::calc_route(const koord3d &start, const koord3d &ziel)
{
	vector_tpl<koord3d> start_vec(1), ziel_vec(1);
	start_vec.append(start);
	ziel_vec.append(ziel);
	return calc_route(start_vec, ziel_vec);
}

/* calc_route
 *
 */
bool way_builder_t::calc_route(const vector_tpl<koord3d> &start, const vector_tpl<koord3d> &ziel)
{
#ifdef DEBUG_ROUTES
uint32 ms = dr_time();
#endif
	straight_route_mode = false;
	INT_CHECK("simbau 740");

	if(bautyp==luft  &&  desc->get_styp()==type_runway) {
		assert( start.get_count() == 1  &&  ziel.get_count() == 1 );
		intern_calc_route_runways(start[0], ziel[0]);
	}
	else if(bautyp==river) {
		assert( start.get_count() == 1  &&  ziel.get_count() == 1 );
		// river only go downwards => start and end are clear ...
		if(  start[0].z > ziel[0].z  ) {
			intern_calc_route( start, ziel );
		}
		else {
			intern_calc_route( ziel, start );
		}
		while (route.get_count()>1  &&  welt->lookup(route[0])->get_grund_hang() == slope_t::flat  &&  welt->lookup(route[1])->is_water()) {
			// remove leading water ...
			route.remove_at(0);
		}
	}
	else {
		route_reversed = false;
		keep_existing_city_roads |= (bautyp&bot_flag)!=0;
		sint32 cost2;
		if(  fixed_height  &&  (bautyp&elevated_flag)  ) {
			cost2 = intern_calc_route_fixed_height(start[0], ziel[0]);
			INT_CHECK("wegbauer 1165");
			if(cost2 < 0) {
				intern_calc_route_fixed_height(ziel[0], start[0]);
				route_reversed = true;
				check_dual_leg_merges();
				return route_reversed;
			}
		}
		else if(desc->get_styp() == type_elevated) {
			cost2 = intern_calc_route_elevated(start[0], ziel[0]);
			INT_CHECK("wegbauer 1165");
			if(cost2 < 0) {
				intern_calc_route_elevated(ziel[0], start[0]);
				route_reversed = true;
				check_dual_leg_merges();
				return route_reversed;
			}
		}
		else {
			cost2 = intern_calc_route( start, ziel );
			INT_CHECK("wegbauer 1165");
			if(cost2 < 0) {
				intern_calc_route( ziel, start );
				route_reversed = true;
				check_dual_leg_merges();
				return route_reversed;
			}
		}

#ifdef REVERSE_CALC_ROUTE_TOO
		vector_tpl<koord3d> route2(0);
		vector_tpl<uint32> terraform_index2(0);
		swap(route, route2);
		swap(terraform_index, terraform_index2);
		route_reversed = true;
		sint32 cost;
		if(  fixed_height  &&  (bautyp&elevated_flag)  ) {
			cost = intern_calc_route_fixed_height(start[0], ziel[0]);
		}
		else if(desc->get_styp() == type_elevated) {
			cost = intern_calc_route_elevated(start[0], ziel[0]);
		}
		else {
			cost = intern_calc_route( start, ziel );
		}
		INT_CHECK("wegbauer 1165");

		// the cheaper will survive ...
		if(  cost2 < cost  ||  cost < 0  ) {
			swap(route, route2);
			swap(terraform_index, terraform_index2);
			route_reversed = false;
		}
#endif
	}
	INT_CHECK("wegbauer 778");
	check_dual_leg_merges();
#ifdef DEBUG_ROUTES
DBG_MESSAGE("calc_route::calc_route", "took %u ms", dr_time() - ms );
#endif
	return route_reversed;
}


void way_builder_t::build_tunnel_and_bridges()
{
	if(bridge_desc==NULL  &&  tunnel_desc==NULL) {
		return;
	}
	// check for bridges and tunnels (no tunnel/bridge at last/first tile)
	for(uint32 i=1; i<get_count()-2; i++) {
		koord d = (route[i + 1] - route[i]).get_2d();
		const koord zv(ribi_type(d));

		// ok, here is a gap ...
		if(d.x > 1 || d.y > 1 || d.x < -1 || d.y < -1) {

			if(d.x*d.y!=0) {
				dbg->error("way_builder_t::build_tunnel_and_bridges()","cannot built a bridge between %s (n=%i, max_n=%i) and %s", route[i].get_str(),i,get_count()-1,route[i+1].get_str());
				continue;
			}

			DBG_MESSAGE("way_builder_t::build_tunnel_and_bridges", "built bridge %p between %s and %s", bridge_desc, route[i].get_str(), route[i + 1].get_str());

			const grund_t* start = welt->lookup(route[i]);
			const grund_t* end   = welt->lookup(route[i + 1]);

			if(start->get_weg_hang()!=start->get_grund_hang()) {
				// already a bridge/tunnel there ...
				continue;
			}
			if(end->get_weg_hang()!=end->get_grund_hang()) {
				// already a bridge/tunnel there ...
				continue;
			}

			if(start->get_grund_hang()==slope_t::flat  ||  start->get_grund_hang()==slope_type(zv*(-1))  ||  start->get_grund_hang()==2*slope_type(zv*(-1))) {
				// code derived from simtool

				sint8 bridge_height = 0;
				const char *error;

				koord3d end = bridge_builder_t::find_end_pos(player_builder, route[i], zv, bridge_desc, error, bridge_height, false, koord_distance(route[i], route[i+1]), false);
				if (end == route[i+1]) {
					bridge_builder_t::build_bridge( player_builder, route[i], route[i+1], zv, bridge_height, bridge_desc, way_builder_t::weg_search(bridge_desc->get_waytype(), bridge_desc->get_topspeed(), welt->get_timeline_year_month(), type_flat), overtaking_mode, street_flag, vehicle_offset);
				}
			}
			else {
				// tunnel
				tunnel_builder_t::build( player_builder, route[i].get_2d(), tunnel_desc, true, overtaking_mode, street_flag, vehicle_offset );
			}
			INT_CHECK( "wegbauer 1584" );
		}
		// Don't build short tunnels/bridges if they block a bridge/tunnel behind!
		else if(  bautyp != leitung  &&  koord_distance(route[i + 2], route[i + 1]) == 1  ) {
			grund_t *gr_i = welt->lookup(route[i]);
			grund_t *gr_i1 = welt->lookup(route[i+1]);
			if(  gr_i->get_weg_hang() != gr_i->get_grund_hang()  ||  gr_i1->get_weg_hang() != gr_i1->get_grund_hang()  ) {
				// Here is already a tunnel or a bridge.
				continue;
			}
			slope_t::type h = gr_i->get_weg_hang();
			waytype_t const wt = desc->get_wtyp();
			if(h!=slope_t::flat  &&  slope_t::opposite(h)==gr_i1->get_weg_hang()) {
				// either a short mountain or a short dip ...
				// now: check ownership
				weg_t *wi = gr_i->get_weg(wt);
				weg_t *wi1 = gr_i1->get_weg(wt);
				if(wi->get_owner()==player_builder  &&  wi1->get_owner()==player_builder) {
					// we are the owner
					if(  h != slope_type(zv)  ) {
						// its a bridge
						if( bridge_desc ) {
							wi->set_ribi(ribi_type(h));
							wi1->set_ribi(ribi_type(slope_t::opposite(h)));
							bridge_builder_t::build( player_builder, route[i], bridge_desc, overtaking_mode, street_flag, vehicle_offset );
						}
					}
					else if( tunnel_desc ) {
						// make a short tunnel
						wi->set_ribi(ribi_type(slope_t::opposite(h)));
						wi1->set_ribi(ribi_type(h));
						tunnel_builder_t::build( player_builder, route[i].get_2d(), tunnel_desc, true, overtaking_mode, street_flag, vehicle_offset );
					}
					INT_CHECK( "wegbauer 1584" );
				}
			}
		}
	}
}


static bool is_direction_already_built(const grund_t *gr, waytype_t wt, ribi_t::ribi ribi);


/*
 * returns the amount needed to built this way (positive: expenses)
 */
sint64 way_builder_t::calc_costs()
{
	build_cost_t c;
	calc_cost_details(c);
	return c.total();
}


/*
 * Calculates the costs build() would book, split into its parts.
 * This must follow build(), do_terraforming(), build_tunnel_tile(), build_road(),
 * build_track() and build_powerline() exactly: change them together!
 */
void way_builder_t::calc_cost_details(build_cost_t &c)
{
	if(  get_count()==0  ) {
		return;
	}
	const bool is_elevated = (bautyp & elevated_flag) != 0;

	// terraforming (see do_terraforming())
	if(  (bautyp&terraform_flag)!=0  &&  (bautyp&(tunnel_flag|elevated_flag))==0  &&  bautyp!=river  ) {
		uint32 last_terraformed = terraform_index.get_count();
		FOR(vector_tpl<uint32>, const i, terraform_index) { // index in route
			grund_t *from = welt->lookup(route[i]);
			uint8 from_slope = from->get_grund_hang();

			grund_t *to = welt->lookup(route[i+1]);
			uint8 to_slope = to->get_grund_hang();
			// calculate new slopes
			check_terraforming(from, to, &from_slope, &to_slope);
			if(  from_slope != from->get_grund_hang()  &&  last_terraformed != i  ) {
				c.terraforming -= welt->get_settings().cst_set_slope;
			}
			if(  to_slope != to->get_grund_hang()  ) {
				c.terraforming -= welt->get_settings().cst_set_slope;
				last_terraformed = i+1; // do not pay twice for terraforming one tile
			}
		}
	}

	if(  bautyp&tunnel_flag  ) {
		// see build_tunnel_tile()
		const way_desc_t *wb = tunnel_desc->get_way_desc();
		if(  wb==NULL  ) {
			wb = way_builder_t::weg_search( tunnel_desc->get_waytype(), tunnel_desc->get_topspeed(), 0, type_flat );
		}
		for(  uint32 i=0;  i<get_count();  i++  ) {
			const grund_t* gr = welt->lookup(route[i]);
			if(  gr==NULL  ) {
				c.building += tunnel_desc->get_price();
				c.count++;
			}
			else if(  is_tunnel_dual_leg( gr, route.get_ribi(i) )  ) {
				c.building += wb->get_price();
				c.count++;
			}
			else if(  gr->get_typ() == grund_t::tunnelboden  &&  tunnel_desc->get_waytype() != powerline_wt  ) {
				const waytype_t wt = tunnel_desc->get_waytype();
				const tunnel_t *tunnel = gr->find<tunnel_t>();
				if(  tunnel  &&  gr->get_weg(wt)
				  &&  tunnel->get_desc()->get_waytype()==wt
				  &&  (!keep_existing_faster_ways  ||  (tunnel->get_desc()->get_topspeed() < tunnel_desc->get_topspeed()))  ) {
					c.building += tunnel_desc->get_price();
					c.count++;
				}
			}
		}
		return;
	}

	switch(  bautyp&bautyp_mask  ) {
		case wasser:
		case schiene:
		case schiene_tram:
		case monorail:
		case maglev:
		case narrowgauge:
		case luft:
		case strasse: {
			const bool is_road = (bautyp&bautyp_mask)==strasse;
			const waytype_t wt = desc->get_wtyp();
			if(  is_road  &&  build_sidewalk  &&  (player_builder==NULL  ||  player_builder->is_public_service())  ) {
				// city roads with sidewalk are built without owner and therefore for free
				return;
			}
			if(  player_builder==NULL  ) {
				// nobody pays
				return;
			}
			for(  uint32 i=0;  i<get_count();  i++  ) {
				koord3d pos = route[i];
				if(  is_elevated  &&  !fixed_height  ) {
					// see build_elevated(): fixed height routes already hold the elevated positions
					pos.z += get_way_height_offset( welt->lookup(route[i]) );
				}
				const grund_t* gr = welt->lookup(pos);
				if(  gr==NULL  ) {
					// new elevated ground (see build_elevated()): a new way without anything to remove
					c.building += desc->get_price();
					c.count++;
					continue;
				}
				if(  !is_road  &&  gr->get_typ()==grund_t::wasser  ) {
					// not building on the sea ...
					continue;
				}
				const ribi_t::ribi ribi = route.get_short_ribi(i);
				const bool dual_leg = straight_route_mode  &&  allow_closed_diagonal;
				weg_t *weg = NULL;
				if(  is_direction_already_built(gr, wt, ribi)  ) {
					weg = gr->get_weg(wt, ribi);
				}
				else {
					weg = gr->get_weg_to_extend(wt, ribi, desc, dual_leg);
				}

				// bridges/tunnels have their own way type and must not upgrade
				if(  is_road  ) {
					if(  gr->get_typ()==grund_t::brueckenboden  ||  gr->get_typ()==grund_t::tunnelboden  ) {
						continue;
					}
				}
				else if(  (gr->get_typ()==grund_t::brueckenboden  ||  gr->get_typ()==grund_t::tunnelboden)  &&  gr->get_weg_nr(0)->get_waytype()==wt  ) {
					continue;
				}

				if(  weg  ) {
					// extend an existing way: pay only, if it gets the new descriptor
					bool change_desc;
					if(  is_road  ) {
						strasse_t *str = (strasse_t *)weg;
						change_desc = !(
							(gr->get_typ()==grund_t::monorailboden  &&  (bautyp&elevated_flag)==0)
							||  (str->get_desc()==desc  &&  str->get_overtaking_mode_raw()==overtaking_mode  &&  str->get_street_flag()==street_flag)
							||  keep_existing_ways
							||  (keep_existing_city_roads  &&  str->hat_gehweg())
							||  (keep_existing_faster_ways  &&  str->get_desc()->get_topspeed()>desc->get_topspeed())
							||  str->is_deletable(player_builder)!=NULL
							||  (gr->has_two_ways()  &&  gr->get_weg_nr(1)!=str  &&  gr->get_weg_nr(1)->is_deletable(player_builder)!=NULL) );
					}
					else {
						change_desc = !(
							weg->get_desc() == desc
							||  (desc->get_styp() == 0  &&  weg->get_desc()->get_styp() == type_tram  &&  gr->has_two_ways())
							||  keep_existing_ways
							||  (keep_existing_faster_ways  &&  weg->get_desc()->get_topspeed() > desc->get_topspeed())
							||  (gr->get_typ() == grund_t::monorailboden  &&  !(bautyp & elevated_flag)  &&  gr->get_weg_nr(0)->get_waytype()==wt) );
						// a tram track over a crossing removes the crossing (for free)
						// (only a crossing with this track; a tram track on the road of another crossing stays)
						if(  gr->has_two_ways()  &&  (desc->get_styp() == type_tram  ||  weg->get_desc()->get_styp() == type_tram)  &&  gr->get_crossing()
						  &&  (gr->get_weg_nr(0)==weg  ||  gr->get_weg_nr(1)==weg)  ) {
							change_desc = true;
						}
					}
					if(  change_desc  ) {
						// the more expensive one, so downgrading is between removing and new building
						c.building += max( weg->get_desc()->get_price(), desc->get_price() );
						c.count++;
					}
				}
				else {
					// new way: grund_t::neuen_weg_bauen() clears trees only for the first way of a tile
					c.building += desc->get_price();
					if(  gr->get_weg_nr(0)==NULL  ) {
						c.removing += gr->get_remove_trees_cost();
					}
					c.count++;
				}
			}
			break;
		}

		case leitung:
			// see build_powerline()
			for(  uint32 i=0;  i<get_count();  i++  ) {
				const grund_t* gr = welt->lookup(route[i]);
				leitung_t* lt = gr->get_leitung();
				if(  lt==NULL  ) {
					if(  gr->ist_natur()  ) {
						c.removing += gr->get_remove_trees_cost();
					}
					c.building += desc->get_price();
					c.count++;
				}
				else if(  lt->get_typ() == obj_t::leitung  &&  (!keep_existing_faster_ways  ||  lt->get_desc()->get_topspeed() < desc->get_topspeed())  ) {
					c.building += desc->get_price();
					c.count++;
				}
			}
			break;

		default:
			// rivers are free
			break;
	}

	// bridges and tunnels at gaps in the route (see build_tunnel_and_bridges())
	// only rough estimates: the actual bridge/tunnel may differ in length
	if(  bridge_desc  ||  tunnel_desc  ) {
		for(  uint32 i=1;  i+2<get_count();  i++  ) {
			koord d = (route[i + 1] - route[i]).get_2d();
			if(  d.x > 1 || d.y > 1 || d.x < -1 || d.y < -1  ) {
				if(  d.x*d.y!=0  ) {
					continue;
				}
				const koord zv(ribi_type(d));
				const grund_t* start = welt->lookup(route[i]);
				const grund_t* end   = welt->lookup(route[i + 1]);
				if(  start->get_weg_hang()!=start->get_grund_hang()  ||  end->get_weg_hang()!=end->get_grund_hang()  ) {
					// already a bridge/tunnel there ...
					continue;
				}
				const sint64 len = koord_distance(route[i], route[i+1])+1;
				if(  start->get_grund_hang()==slope_t::flat  ||  start->get_grund_hang()==slope_type(zv*(-1))  ||  start->get_grund_hang()==2*slope_type(zv*(-1))  ) {
					if(  bridge_desc  ) {
						c.building += bridge_desc->get_price()*len;
					}
				}
				else if(  tunnel_desc  ) {
					c.building += tunnel_desc->get_price()*len;
				}
			}
		}
	}
	DBG_MESSAGE("way_builder_t::calc_cost_details()","construction estimate: %f",c.total()/100.0);
}


static bool is_direction_already_built(const grund_t *gr, waytype_t wt, ribi_t::ribi ribi);


bool way_builder_t::is_tunnel_dual_leg(const grund_t *gr, ribi_t::ribi ribi) const
{
	if(  !allow_closed_diagonal  ||  !(bautyp&tunnel_flag)  ||  !tunnel_desc  ||  tunnel_desc->get_waytype()==powerline_wt
	  ||  gr==NULL  ||  gr->get_typ()!=grund_t::tunnelboden  ||  gr->has_two_ways()  ||  ribi==ribi_t::none  ) {
		return false;
	}
	const weg_t *weg = gr->get_weg_nr(0);
	if(  weg==NULL  ||  !ribi_t::is_bend( weg->get_ribi_unmasked() )  ||  (ribi & weg->get_ribi_unmasked())!=0  ) {
		return false;
	}
	// a different waytype on the opposite diagonal bend never meets ours at the tile center
	// (see check_crossing()), so it is always added as the second way - as on the ground.
	// The same waytype is joined into a junction unless ctrl is pressed
	// (same condition as in grund_t::weg_erweitern()/neuen_weg_bauen()).
	return  weg->get_waytype()!=tunnel_desc->get_waytype()  ||  tunnel_dual_leg_allowed;
}


// adds the ground before underground construction
bool way_builder_t::build_tunnel_tile()
{
	sint64 cost = 0;
	for(uint32 i=0; i<get_count(); i++) {

		grund_t* gr = welt->lookup(route[i]);

		const way_desc_t *wb = tunnel_desc->get_way_desc();
		if(wb==NULL) {
			// now we search a matching way for the tunnels top speed
			// ignore timeline to get consistent results
			wb = way_builder_t::weg_search( tunnel_desc->get_waytype(), tunnel_desc->get_topspeed(), 0, type_flat );
		}

		if(gr==NULL) {
			// make new tunnelboden
			tunnelboden_t* tunnel = new tunnelboden_t(route[i], 0);
			welt->access(route[i].get_2d())->boden_hinzufuegen(tunnel);
			if(  tunnel_desc->get_waytype() != powerline_wt  ) {
				weg_t *weg = weg_t::alloc(tunnel_desc->get_waytype());
				weg->set_desc( wb );
				tunnel->neuen_weg_bauen(weg, route.get_ribi(i), player_builder);
				tunnel->obj_add(new tunnel_t(route[i], player_builder, tunnel_desc));
				weg->set_max_speed(tunnel_desc->get_topspeed());
				if(  tunnel_desc->get_waytype()==road_wt  ) {
					strasse_t* str = (strasse_t*) weg;
					assert(str);
					str->set_overtaking_mode(overtaking_mode);
					update_ribi_mask_oneway(str,i);
					str->set_street_flag(street_flag);
				}
				weg->set_vehicle_offset(vehicle_offset);
				player_t::add_maintenance( player_builder, -weg->get_desc()->get_maintenance(), weg->get_desc()->get_finance_waytype());
			}
			else {
				tunnel->obj_add(new tunnel_t(route[i], player_builder, tunnel_desc));
				leitung_t *lt = new leitung_t(tunnel->get_pos(), player_builder);
				lt->set_desc( wb );
				tunnel->obj_add( lt );
				lt->finish_rd( OTRP_VERSION_MAJOR );
			}
			tunnel->calc_image();
			cost -= tunnel_desc->get_price();
			player_t::add_maintenance( player_builder,  tunnel_desc->get_maintenance(), tunnel_desc->get_finance_waytype() );
		}
		else if(  is_tunnel_dual_leg( gr, route.get_ribi(i) )  ) {
			// the way is disjoint from the existing diagonal bend here (a different waytype, or
			// the same waytype with ctrl pressed), so it becomes an independent second way
			// (closed diagonal) inside the same tunnel
			weg_t *weg = weg_t::alloc(tunnel_desc->get_waytype());
			weg->set_desc( wb );
			gr->neuen_weg_bauen(weg, route.get_ribi(i), player_builder, true);
			weg->set_max_speed(tunnel_desc->get_topspeed());
			if(  tunnel_desc->get_waytype()==road_wt  ) {
				strasse_t* str = (strasse_t*) weg;
				str->set_overtaking_mode(overtaking_mode);
				update_ribi_mask_oneway(str,i);
				str->set_street_flag(street_flag);
			}
			weg->set_vehicle_offset(vehicle_offset);
			// the maintenance of the second way is not covered by the tunnel
			// (tunnel_t only takes over the maintenance of one way of its own waytype, also
			// when loading); the tunnel_t of this tile is kept as it is
			gr->calc_image();
			cost -= wb->get_price();
		}
		else if(  gr->get_typ() == grund_t::tunnelboden  ) {
			// check for extension only ...
			if(  tunnel_desc->get_waytype() != powerline_wt  ) {
				const waytype_t wt = tunnel_desc->get_waytype();
				const ribi_t::ribi ribi = route.get_ribi(i);
				// a leg already owning this direction counts as extended
				if(  !is_direction_already_built( gr, wt, ribi )  ) {
					gr->weg_erweitern( wt, ribi );
				}

				tunnel_t *tunnel = gr->find<tunnel_t>();
				assert( tunnel );
				// pick the leg we are on when two same-waytype legs coexist here
				weg_t *weg = gr->get_weg(wt, ribi);
				if(  weg==NULL  ) {
					// no way of our waytype here (should have been refused by the route search)
					continue;
				}
				// take the faster way; a tunnel_t of another waytype (closed diagonal with a
				// different waytype) belongs to the other way and is never replaced
				if(  tunnel->get_desc()->get_waytype()==wt
				  &&  (!keep_existing_faster_ways  ||  (tunnel->get_desc()->get_topspeed() < tunnel_desc->get_topspeed()))  ) {
					player_t::add_maintenance(player_builder, -tunnel->get_desc()->get_maintenance(), tunnel->get_desc()->get_finance_waytype());
					player_t::add_maintenance(player_builder,  tunnel_desc->get_maintenance(), tunnel->get_desc()->get_finance_waytype() );

					tunnel->set_desc(tunnel_desc);
					weg->set_desc(wb);
					weg->set_max_speed(tunnel_desc->get_topspeed());
					if(  tunnel_desc->get_waytype()==road_wt  ) {
						strasse_t* str = (strasse_t*)weg;
						assert(str);
						str->set_overtaking_mode(overtaking_mode);
						str->set_street_flag(street_flag);
					}
					weg->set_vehicle_offset(vehicle_offset);
					// respect max speed of catenary
					waytype_t waytype = tunnel_desc->get_waytype();
					wayobj_t const* const wo = gr->get_wayobj(waytype);
					if(wo && (waytype != water_wt && waytype != air_wt)){
						weg->set_max_wayobj_speed(wo->get_desc()->get_topspeed());
					}
					else if (wo  &&  wo->get_desc()->get_topspeed() < weg->get_max_speed()) {
						weg->set_max_speed( wo->get_desc()->get_topspeed() );
					}
					gr->calc_image();
					// respect speed limit of crossing
					weg->count_sign();

					cost -= tunnel_desc->get_price();
				}
				if(  tunnel_desc->get_waytype()==road_wt  ) {
					strasse_t *str = (strasse_t*)weg;
					update_ribi_mask_oneway(str,i);
				}
			}
			else {
				leitung_t *lt = gr->get_leitung();
				if(!lt) {
					lt = new leitung_t(gr->get_pos(), player_builder);
					lt->set_desc( wb );
					gr->obj_add( lt );
				}
			}
		}
	}
	player_t::book_construction_costs(player_builder, cost, route[0].get_2d(), tunnel_desc->get_waytype());
	return true;
}



void way_builder_t::build_elevated()
{
	if(  fixed_height  ) {
		// the route already holds the positions of the elevated tiles: all flat
		FOR(koord3d_vector_t, const& i, route) {
			planquadrat_t* const plan = welt->access(i.get_2d());
			if(  plan->get_boden_in_hoehe(i.z)==NULL  ) {
				monorailboden_t* const monorail = new monorailboden_t(i, slope_t::flat);
				plan->boden_hinzufuegen(monorail);
				monorail->calc_image();
			}
		}
		return;
	}
	FOR(koord3d_vector_t, & i, route) {
		planquadrat_t* const plan = welt->access(i.get_2d());

		grund_t* const gr0 = plan->get_boden_in_hoehe(i.z);
		i.z += (gr0 ? gr0->get_bridge_slope_extra_height() : 0) + welt->get_settings().get_way_height_clearance() + height_offset;
		grund_t* const gr  = plan->get_boden_in_hoehe(i.z);

		if(gr==NULL) {
			slope_t::type hang = gr0 ? gr0->get_weg_hang() : 0;
			// add new elevated ground
			monorailboden_t* const monorail = new monorailboden_t(i, hang);
			plan->boden_hinzufuegen(monorail);
			monorail->calc_image();
		}
	}
}



/**
 * true when two same-waytype disjoint diagonal legs coexist on @p gr and one of them already
 * owns every direction in @p ribi. The tile is then already connected that way, so the caller
 * must not hand the ribi to weg_erweitern(): its leg choice could add the same direction to
 * the OTHER leg too (e.g. when that leg's descriptor matches the new one), leaving two ways
 * leaving the tile in the same direction.
 */
static bool is_direction_already_built(const grund_t *gr, waytype_t wt, ribi_t::ribi ribi)
{
	if(  ribi==ribi_t::none  ||  !gr->has_two_same_waytype_ways(wt)  ) {
		return false;
	}
	const uint8 count = gr->get_weg_count(wt);
	for(  uint8 i=0;  i<count;  i++  ) {
		if(  (gr->get_weg_leg(wt, i)->get_ribi_unmasked() & ribi)==ribi  ) {
			return true;
		}
	}
	return false;
}


void way_builder_t::build_road()
{
	// only public player or cities (sp==NULL) can build cityroads with sidewalk
	bool add_sidewalk = build_sidewalk  &&  (player_builder==NULL  ||  player_builder->is_public_service());

	if(add_sidewalk) {
		player_builder = NULL;
	}

	// init undo
	if(player_builder!=NULL) {
		// intercity roads have no owner, so we must check for an owner
		player_builder->init_undo(road_wt,get_count());
	}

	for(  uint32 i=0;  i<get_count();  i++  ) {
		if((i&3)==0) {
			INT_CHECK( "wegbauer 1584" );
		}

		const koord k = route[i].get_2d();
		grund_t* gr = welt->lookup(route[i]);
		sint64 cost = 0;

		// a leg already owning this direction counts as extended; get_weg(road_wt, ribi) below picks it
		bool extend = is_direction_already_built(gr, road_wt, route.get_short_ribi(i))
			||  gr->weg_erweitern(road_wt, route.get_short_ribi(i), desc, straight_route_mode  &&  allow_closed_diagonal);

		// bridges/tunnels have their own track type and must not upgrade
		if(gr->get_typ()==grund_t::brueckenboden  ||  gr->get_typ()==grund_t::tunnelboden) {
			// To make changing of overtaking_mode easy, only update overtaking_mode and ribi_mask_oneway
			strasse_t* str = (strasse_t*)gr->get_weg(road_wt);
			str->set_overtaking_mode(overtaking_mode);
			update_ribi_mask_oneway(str,i);
			str->set_street_flag(street_flag);
			str->set_way_building(false);// show ribi
			str->set_vehicle_offset(vehicle_offset);
			continue;
		}

		strasse_t * str;

		if(extend) {
			// disambiguate between two same-waytype disjoint diagonal legs, if present, using
			// the ribi bit weg_erweitern() just added -- only the leg it actually extended has it
			str = (strasse_t*)gr->get_weg(road_wt, route.get_short_ribi(i));

			if(gr->get_typ()==grund_t::monorailboden && (bautyp&elevated_flag)==0) {
				// To make changing of overtaking_mode easy, only update overtaking_mode and ribi_mask_oneway
				str->set_overtaking_mode(overtaking_mode);
				update_ribi_mask_oneway(str,i);
				str->set_street_flag(street_flag);
				str->set_way_building(false);// show ribi
			}
			// keep faster ways or if it is the same way ... (@author prissi)
			else if((str->get_desc()==desc  &&  str->get_overtaking_mode_raw()==overtaking_mode  &&  str->get_street_flag()==street_flag  )
				||  keep_existing_ways
				||  (keep_existing_city_roads  &&  str->hat_gehweg())
				||  (keep_existing_faster_ways  &&  str->get_desc()->get_topspeed()>desc->get_topspeed())
				||  (player_builder!=NULL  &&  str->is_deletable(player_builder)!=NULL)
				||  (gr->has_two_ways()  &&  gr->get_weg_nr(1)!=str  &&  gr->get_weg_nr(1)->is_deletable(player_builder)!=NULL) // do not replace public roads crossing rails of other players
			) {
				str->set_way_building(false);// show ribi	
				//nothing to be done
			}
			else {
				// we take ownership => we take care to maintain the roads completely ...
				player_t *s = str->get_owner();
				player_t::add_maintenance(s, -str->get_desc()->get_maintenance(), str->get_desc()->get_finance_waytype());
				// cost is the more expensive one, so downgrading is between removing and new building
				cost -= max( str->get_desc()->get_price(), desc->get_price() );
				str->set_gehweg(add_sidewalk);
				str->set_desc(desc);
				str->set_overtaking_mode(overtaking_mode);
				str->set_street_flag(street_flag);
				// respect max speed of catenary
				wayobj_t const* const wo = gr->get_wayobj(desc->get_wtyp());
				if (wo  &&  wo->get_desc()->get_topspeed() < str->get_max_speed()) {
					str->set_max_speed( wo->get_desc()->get_topspeed() );
				}
				player_t::add_maintenance( player_builder, str->get_desc()->get_maintenance(), str->get_desc()->get_finance_waytype());
				str->set_owner(player_builder);
				str->set_way_building(false);// show ribi
				if (crossing_t* crossing = gr->get_crossing()) {
					crossing->finish_rd( OTRP_VERSION_MAJOR );
				}
			}
			str->set_vehicle_offset(vehicle_offset);
		}
		else {
			// make new way
			str = new strasse_t();

			str->set_desc(desc);
			str->set_overtaking_mode(overtaking_mode);
			str->set_street_flag(street_flag);
			str->set_gehweg(add_sidewalk);
			str->set_vehicle_offset(vehicle_offset);
			cost = -gr->neuen_weg_bauen(str, route.get_short_ribi(i), player_builder, straight_route_mode  &&  allow_closed_diagonal)-desc->get_price();

			// into UNDO-list, so we can remove it later
			if(player_builder!=NULL) {
				// intercity roads have no owner, so we must check for an owner
				player_builder->add_undo( route[i] );
			}
		}
		//update ribi_mask_oneway if road is oneway_mode.
		update_ribi_mask_oneway(str,i);
		gr->calc_image();	// because it may be a crossing ...
		minimap_t::get_instance()->calc_map_pixel(k);
		player_t::book_construction_costs(player_builder, cost, k, road_wt);
	} // for
}


void way_builder_t::build_track()
{
	if(get_count() > 0) {
		// init undo
		player_builder->init_undo(desc->get_wtyp(), get_count());

		// built tracks
		for(  uint32 i=0;  i<get_count();  i++  ) {
			sint64 cost = 0;
			grund_t* gr = welt->lookup(route[i]);
			ribi_t::ribi ribi = route.get_short_ribi(i);

			if(gr->get_typ()==grund_t::wasser) {
				// not building on the sea ...
				continue;
			}

			// a leg already owning this direction counts as extended; get_weg(wtyp, ribi) below picks it
			bool const extend = is_direction_already_built(gr, desc->get_wtyp(), ribi)
				||  gr->weg_erweitern(desc->get_wtyp(), ribi, desc, straight_route_mode  &&  allow_closed_diagonal);

			// bridges/tunnels have their own track type and must not upgrade
			if((gr->get_typ()==grund_t::brueckenboden ||  gr->get_typ()==grund_t::tunnelboden)  &&  gr->get_weg_nr(0)->get_waytype()==desc->get_wtyp()) {
				continue;
			}

			if(extend) {
				// disambiguate between two same-waytype disjoint diagonal legs, if present,
				// using the ribi bit weg_erweitern() just added -- only the leg it actually
				// extended has it
				weg_t* const weg = gr->get_weg(desc->get_wtyp(), ribi);
				bool change_desc = true;

				// do not touch fences, tram way etc. if there is already same way with different type
				// keep faster ways or if it is the same way
				if (weg->get_desc() == desc                                                               ||
						(desc->get_styp() == 0 && weg->get_desc()->get_styp() == type_tram  && gr->has_two_ways())     ||
						keep_existing_ways                                                                      ||
						(keep_existing_faster_ways && weg->get_desc()->get_topspeed() > desc->get_topspeed()) ||
						(gr->get_typ() == grund_t::monorailboden && !(bautyp & elevated_flag)  &&  gr->get_weg_nr(0)->get_waytype()==desc->get_wtyp())) {
					//nothing to be done
					change_desc = false;
				}

				// build tram track over crossing -> remove crossing
				// (only a crossing with this track; a tram track on the road of another crossing stays)
				if(  gr->has_two_ways()  &&  (desc->get_styp() == type_tram  ||  weg->get_desc()->get_styp() == type_tram)  ) {
					crossing_t *cr = gr->get_crossing();
					if(  cr  &&  (gr->get_weg_nr(0)==weg  ||  gr->get_weg_nr(1)==weg)  ) {
						// change to tram track
						cr->mark_image_dirty( cr->get_image(), 0);
						cr->cleanup(player_builder);
						delete cr;
						change_desc = true;
						// tell way we have no crossing any more, restore speed limit
						gr->get_weg_nr(0)->clear_crossing();
						gr->get_weg_nr(0)->set_desc( gr->get_weg_nr(0)->get_desc() );
						gr->get_weg_nr(1)->clear_crossing();
					}
				}

				if(  change_desc  ) {
					// we take ownership => we take care to maintain the roads completely ...
					player_t *s = weg->get_owner();
					player_t::add_maintenance( s, -weg->get_desc()->get_maintenance(), weg->get_desc()->get_finance_waytype());
					// cost is the more expensive one, so downgrading is between removing and new buidling
					cost -= max( weg->get_desc()->get_price(), desc->get_price() );
					weg->set_desc(desc);
					// respect max speed of catenary
					waytype_t waytype = desc->get_wtyp();
					wayobj_t const* const wo = gr->get_wayobj(waytype);
					if(wo && (waytype != water_wt && waytype != air_wt)){
						weg->set_max_wayobj_speed(wo->get_desc()->get_topspeed());
					}
					else if (wo  &&  wo->get_desc()->get_topspeed() < weg->get_max_speed()) {
						weg->set_max_speed( wo->get_desc()->get_topspeed() );
					}
					player_t::add_maintenance( player_builder, weg->get_desc()->get_maintenance(), weg->get_desc()->get_finance_waytype());
					weg->set_owner(player_builder);
					// respect speed limit of crossing
					weg->count_sign();
					if (crossing_t* crossing = gr->get_crossing()) {
						crossing->finish_rd( OTRP_VERSION_MAJOR );
					}
				}
				weg->set_vehicle_offset(vehicle_offset);
			}
			else {
				weg_t* const sch = weg_t::alloc(desc->get_wtyp());
				sch->set_desc(desc);

				cost = -gr->neuen_weg_bauen(sch, ribi, player_builder, straight_route_mode  &&  allow_closed_diagonal)-desc->get_price();
				sch->set_vehicle_offset(vehicle_offset);

				// connect canals to sea
				if(  desc->get_wtyp() == water_wt  ) {
					// do not connect across slopes
					ribi_t::ribi slope_ribi = ribi_t::all;
					if (gr->get_grund_hang()!=slope_t::flat) {
						slope_ribi = ribi_t::doubles( ribi_type(gr->get_weg_hang()) );
					}

					for(  int j = 0;  j < 4;  j++  ) {
						if (ribi_t::nesw[j] & slope_ribi) {
							grund_t *sea = NULL;
							if (gr->get_neighbour(sea, invalid_wt, ribi_t::nesw[j])  &&  sea->is_water()  ) {
								gr->weg_erweitern( water_wt, ribi_t::nesw[j] );
								sea->calc_image();
							}
						}
					}
				}

				// into UNDO-list, so we can remove it later
				player_builder->add_undo( route[i] );
			}

			gr->calc_image();
			minimap_t::get_instance()->calc_map_pixel( gr->get_pos().get_2d() );
			player_t::book_construction_costs(player_builder, cost, gr->get_pos().get_2d(), desc->get_finance_waytype());

			if((i&3)==0) {
				INT_CHECK( "wegbauer 1584" );
			}
		}
	}
}



void way_builder_t::build_powerline()
{
	if(  get_count() < 1  ) {
		return;
	}

	// no undo
	player_builder->init_undo(powerline_wt,get_count());

	for(  uint32 i=0;  i<get_count();  i++  ) {
		grund_t* gr = welt->lookup(route[i]);

		leitung_t* lt = gr->get_leitung();
		bool build_powerline = false;
		// ok, really no lt here ...
		if(lt==NULL) {
			if(gr->ist_natur()) {
				// remove trees etc.
				sint64 cost = gr->remove_trees();
				player_t::book_construction_costs(player_builder, -cost, gr->get_pos().get_2d(), powerline_wt);
			}
			lt = new leitung_t(route[i], player_builder );
			gr->obj_add(lt);

			// into UNDO-list, so we can remove it later
			player_builder->add_undo( route[i] );
			build_powerline = true;
		}
		else {
			// modernize the network
			if(lt->get_typ() == obj_t::leitung  && (!keep_existing_faster_ways  ||  lt->get_desc()->get_topspeed() < desc->get_topspeed())  ) {
				build_powerline = true;
				player_t::add_maintenance( lt->get_owner(),  -lt->get_maintenance(), powerline_wt );
			}
		}
		if (build_powerline) {
			lt->set_desc(desc);
			player_t::book_construction_costs(player_builder, -desc->get_price(), gr->get_pos().get_2d(), powerline_wt);
			// this adds maintenance
			lt->leitung_t::finish_rd( OTRP_VERSION_MAJOR );
			minimap_t::get_instance()->calc_map_pixel( gr->get_pos().get_2d() );
		}

		if((i&3)==0) {
			INT_CHECK( "wegbauer 1584" );
		}
	}
}



// this can drive any river, even a river that has max_speed=0
class fluss_test_driver_t : public test_driver_t
{
	bool check_next_tile(const grund_t* gr) const OVERRIDE { return gr->get_weg_ribi_unmasked(water_wt)!=0; }
	ribi_t::ribi get_ribi(const grund_t* gr) const OVERRIDE { return gr->get_weg_ribi_unmasked(water_wt); }
	waytype_t get_waytype() const OVERRIDE { return invalid_wt; }
	int get_cost(const grund_t *, const weg_t *, const sint32, ribi_t::ribi) const OVERRIDE { return 1; }
	bool is_target(const grund_t *cur,const grund_t *) const OVERRIDE { return cur->is_water()  &&  cur->get_hoehe()<=world()->get_groundwater(); }
};


// make a river
void way_builder_t::build_river()
{
	/* since the constraints of the wayfinder ensures that a river flows always downwards
	 * we can assume that the first tiles are the ocean.
	 * Usually the wayfinder would find either direction!
	 * route.front() tile at the ocean, route.back() the spring of the river
	 */

	uint32 start_n = 0;
	uint32 end_n = get_count();
	// first find coast ...
	for(  uint32 idx=start_n;  idx<get_count();  idx++  ) {
		if(  welt->lookup(route[idx])->get_hoehe() == welt->get_water_hgt(route[idx].get_2d())  ) {
			start_n = idx;
		}
		else {
			break;
		}
	}
	// Do we join an other river?
	for(  uint32 idx=start_n;  idx<get_count();  idx++  ) {
		if( welt->lookup( route[idx] )->get_weg(water_wt)  ) {
			// river or channel
			start_n = idx;
		}
	}
	// No spring on a slope
	while(  end_n>start_n  ) {
		if(  welt->lookup( route[end_n-1] )->get_grund_hang() == slope_t::flat  ) {
			break;
		}
		end_n --;
	}
	if(  start_n == get_count()-1  ) {
		// completely joined another river => nothing to do
		return;
	}

	// first check then lower riverbed
	sint8 start_h = max(route[start_n].z,welt->get_groundwater());
	vector_tpl<bool> lower_tile( end_n );    // This contains the tiles which can be lowered.
	vector_tpl<sint8> lower_tile_h( end_n ); // to this value

	// first: find possible valley
	for( uint32 i=0;  i < end_n;  i++  ) {

		bool can_lower = true;

		if(  route[i].z < start_h   ) {
			// skip all tiles below last sea level
			can_lower = false;
		}

		grund_t *gr = welt->lookup( route[i] );
		if(  gr->is_water()  ) {
			// not lowering the sea or lakes
			start_h = welt->get_water_hgt( route[i].get_2d() );
			can_lower = false;
		}

		if(  gr->hat_weg(water_wt)  ) {
			// not lowering exiting rivers
			start_h = route[i].z;
			can_lower = false;
		}

		// check
		if(  can_lower  ) {
			can_lower = welt->can_flatten_tile( NULL, route[i].get_2d(), max( route[i].z-1, start_h ) );
		}

		lower_tile.append( can_lower );
		lower_tile_h.append( start_h );

		sint8 current_h = route[i].z+slope_t::max_diff(gr->get_grund_hang());
		if(  current_h > start_h + 1  ) {
			start_h++;
		}
	}

	// now lower all tiles
	for(  uint32 i=start_n;  i<end_n;  i++  ) {
		if(  lower_tile[i]  ) {
			if(  !welt->flatten_tile( NULL, route[i].get_2d(), lower_tile_h[i] ) ) {
				// illegal slope encountered, give up ...
				return;
			}
		}
	}

	// and raise all tiles that resulted in slopes on curves
	for( uint32 i = max(end_n, 2) - 2; i > start_n+1;   i-- ) {
		grund_t *gr = welt->lookup_kartenboden( route[i].get_2d() );
		if(  !gr->get_weg_ribi( water_wt )  &&  gr->get_grund_hang()!=slope_t::flat  ) {
			if(  !ribi_t::is_straight(ribi_type(route[i+1].get_2d()-route[i-1].get_2d()))  ) {
				welt->flatten_tile( NULL, route[i].get_2d(), gr->get_hoehe()+1 );
				DBG_MESSAGE( "wrong river slope", route[i].get_str() );
			}
		}
	}

	// now build the river
	uint32 last_common_water_tile = start_n;
	grund_t *gr_first = NULL;
	for(  uint32 i=start_n;  i<end_n;  i++  ) {
		grund_t* gr = welt->lookup_kartenboden(route[i].get_2d());
		if(  gr_first == NULL) {
			gr_first = gr;
		}
		if(  gr->get_typ()!=grund_t::wasser  ) {
			// get direction
			ribi_t::ribi ribi = i<end_n-1 ? route.get_short_ribi(i) : ribi_type(route[i-1]-route[i]);
			if(  i==start_n  &&  start_n>0  ) {
				// The route may leave a river and join it again: the tiles below start_n are not built,
				// so do not point to a land tile which does not point back.
				const grund_t *gr_below = welt->lookup_kartenboden(route[i-1].get_2d());
				if(  !gr_below->is_water()  &&  !(gr_below->get_weg_ribi_unmasked(water_wt) & ribi_type(route[i]-route[i-1]))  ) {
					ribi &= ~ribi_type(route[i-1]-route[i]);
				}
			}
			if(  gr->weg_erweitern(water_wt, ribi)  ) {
				last_common_water_tile = i;
			}
			else if(  ribi!=ribi_t::none  ) {
				weg_t *river=weg_t::alloc(water_wt);
				river->set_desc(desc);
				gr->neuen_weg_bauen(river, ribi, NULL);
			}
		}
		else {
			dynamic_cast<wasser_t *>(gr)->recalc_water_neighbours();
			last_common_water_tile = i;
		}
	}
	gr_first->calc_image(); // to calculate ribi of water tiles

	// we will make rivers gradually larger by stepping up their width
	// Since we cannot quickly find out, if a lake has another influx, we just assume all rivers after a lake are navigatable
	if(  env_t::river_types>1  ) {
		// now all rivers will end in the sea (or a lake) and thus there must be a valid route!
		// unless weare the first and there is no lake on the way.
		route_t to_the_sea;
		fluss_test_driver_t river_tester;
		if (to_the_sea.calc_route(welt, welt->lookup_kartenboden(route[last_common_water_tile].get_2d())->get_pos(), welt->lookup_kartenboden(route[0].get_2d())->get_pos(), &river_tester, 0, 0x7FFFFFFF)) {
			FOR(koord3d_vector_t, const& i, to_the_sea.get_route()) {
				if (weg_t* const w = welt->lookup(i)->get_weg(water_wt)) {
					int type;
					for(  type=env_t::river_types-1;  type>0;  type--  ) {
						// lookup type
						if(  w->get_desc()==desc_table.get(env_t::river_type[type])  ) {
								break;
						}
					}
					// still room to expand
					if(  type>0  ) {
						// thus we enlarge
						w->set_desc( desc_table.get(env_t::river_type[type-1]) );
						w->calc_image();
					}
				}
			}
		}
	}
}



void way_builder_t::build(bool allow_single_tile)
{
	if(get_count() < (allow_single_tile ? 1u : 2u)  ||  get_count() > maximum) {
DBG_MESSAGE("way_builder_t::build()","called, but no valid route.");
		// no valid route here ...
		return;
	}
	DBG_MESSAGE("way_builder_t::build()", "type=%d max_n=%d start=%d,%d end=%d,%d", bautyp, get_count() - 1, route.front().x, route.front().y, route.back().x, route.back().y);

#ifdef DEBUG_ROUTES
uint32 ms = dr_time();
#endif

	if ( (bautyp&terraform_flag)!=0  &&  (bautyp&(tunnel_flag|elevated_flag))==0  &&  bautyp!=river) {
		// do the terraforming
		do_terraforming();
	}
	// first add all new underground tiles ... (and finished if successful)
	if(bautyp&tunnel_flag) {
		build_tunnel_tile();
		return;
	}

	// add elevated ground for elevated tracks
	if(bautyp&elevated_flag) {
		build_elevated();
	}


INT_CHECK("simbau 1072");
	switch(bautyp&bautyp_mask) {
		case wasser:
		case schiene:
		case schiene_tram: // Dario: Tramway
		case monorail:
		case maglev:
		case narrowgauge:
		case luft:
			DBG_MESSAGE("way_builder_t::build", "schiene");
			build_track();
			break;
		case strasse:
			build_road();
			DBG_MESSAGE("way_builder_t::build", "strasse");
			break;
		case leitung:
			build_powerline();
			break;
		case river:
			build_river();
			break;
		default:
			break;
	}

	INT_CHECK("simbau 1087");
	build_tunnel_and_bridges();

	INT_CHECK("simbau 1087");

#ifdef DEBUG_ROUTES
DBG_MESSAGE("way_builder_t::build", "took %u ms", dr_time() - ms );
#endif
}



/*
 * This function calculates the distance of pos to the cuboid
 * spanned up by mini and maxi.
 * The result is already weighted according to
 * welt->get_settings().get_way_count_{straight,slope}().
 */
uint32 way_builder_t::calc_distance( const koord3d &pos, const koord3d &mini, const koord3d &maxi )
{
	uint32 dist = 0;
	if( pos.x < mini.x ) {
		dist += mini.x - pos.x;
	} else if( pos.x > maxi.x ) {
		dist += pos.x - maxi.x;
	}
	if( pos.y < mini.y ) {
		dist += mini.y - pos.y;
	} else if( pos.y > maxi.y ) {
		dist += pos.y - maxi.y;
	}
	settings_t const& s = welt->get_settings();
	dist *= s.way_count_straight;
	if( pos.z < mini.z ) {
		dist += (mini.z - pos.z) * s.way_count_slope;
	} else if( pos.z > maxi.z ) {
		dist += (pos.z - maxi.z) * s.way_count_slope;
	}
	return dist;
}


void way_builder_t::update_ribi_mask_oneway(strasse_t* str, uint32 i) {
	if(  str->get_overtaking_mode()>oneway_mode  ) {
		str->set_ribi_mask_oneway(ribi_t::none);
	} else if(  overtaking_mode<=oneway_mode  &&  get_count()>1   ){ //of course street is oneway_mode
		if(  i==0  ) {
			if(  route_reversed  ) str->update_ribi_mask_oneway(ribi_type(route[0],route[1]),ribi_t::none);
			if(  !route_reversed  ) str->update_ribi_mask_oneway(ribi_t::none,ribi_type(route[0],route[1]));
		} else if(  i==get_count()-1  ) {
			if(  route_reversed  ) str->update_ribi_mask_oneway(ribi_t::none,ribi_type(route[i],route[i-1]));
			if(  !route_reversed  ) str->update_ribi_mask_oneway(ribi_type(route[i],route[i-1]),ribi_t::none);
		} else {
			if(  route_reversed  )  str->update_ribi_mask_oneway(ribi_type(route[i],route[i+1]),ribi_type(route[i],route[i-1]));
			if(  !route_reversed  )  str->update_ribi_mask_oneway(ribi_type(route[i],route[i-1]),ribi_type(route[i],route[i+1]));
		}
	}
}

