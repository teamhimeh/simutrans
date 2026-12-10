/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "citycar_info.h"
#include "route_display.h"
#include "minimap.h"
#include "../simworld.h"
#include "../boden/grund.h"
#include "../vehicle/simroadtraffic.h"


citycar_info_t::citycar_info_t(const private_car_t *car_) :
	obj_infowin_t(car_),
	car(car_),
	is_route_show(false),
	marked_index(0),
	marked_count(0),
	marked_target(koord3d::invalid)
{
	if(  car->has_target()  ) {
		route_show_button.init( button_t::roundbox_state, "show route" );
		route_show_button.set_tooltip( "show route of this car." );
		route_show_button.add_listener( this );
		add_component( &route_show_button );
	}
	recalc_size();
}


citycar_info_t::~citycar_info_t()
{
	// the car may be already deleted here: do not access it
	unmark_route();
	route_display_t::deactivate(this);
}


void citycar_info_t::hide_route_display(void *owner)
{
	citycar_info_t *win = static_cast<citycar_info_t*>(owner);
	win->is_route_show = false;
	win->route_show_button.pressed = false;
	win->unmark_route();
}


void citycar_info_t::unmark_route()
{
	if(  marked.empty()  ) {
		return;
	}
	FOR(vector_tpl<koord3d>, const& k, marked) {
		if(  grund_t *gr = welt->lookup(k)  ) {
			for(  uint8 idx=0;  idx<gr->get_top();  idx++  ) {
				gr->obj_bei(idx)->clear_flag( obj_t::convoy_way );
			}
			gr->set_flag( grund_t::dirty );
		}
	}
	marked.clear();
	minimap_t::get_instance()->clear_highlighted_route();
}


void citycar_info_t::mark_route()
{
	unmark_route();
	const koord3d_vector_t &route = car->get_full_route();
	// show the rest of the route, starting at the current tile
	const uint32 start = car->get_full_route_index()>0 ? car->get_full_route_index()-1 : 0;
	for(  uint32 i=start;  i<route.get_count();  i++  ) {
		marked.append( route[i] );
	}
	FOR(vector_tpl<koord3d>, const& k, marked) {
		if(  grund_t *gr = welt->lookup(k)  ) {
			for(  uint8 idx=0;  idx<gr->get_top();  idx++  ) {
				obj_t *obj = gr->obj_bei(idx);
				if(  !obj->is_moving()  ) {
					obj->set_flag( obj_t::convoy_way );
				}
			}
			gr->set_flag( grund_t::dirty );
		}
	}
	minimap_t::get_instance()->set_highlighted_route(marked);
	marked_index = car->get_full_route_index();
	marked_count = route.get_count();
	marked_target = car->get_target();
}


bool citycar_info_t::action_triggered( gui_action_creator_t *comp, value_t )
{
	if(  comp==&route_show_button  ) {
		is_route_show = !is_route_show;
		route_show_button.pressed = is_route_show;
		if(  is_route_show  ) {
			route_display_t::activate(this, &citycar_info_t::hide_route_display);
			mark_route();
		}
		else {
			unmark_route();
			route_display_t::deactivate(this);
		}
		return true;
	}
	return false;
}


void citycar_info_t::draw(scr_coord pos, scr_size size)
{
	if(  is_route_show  ) {
		// the car moved or got a new route => mark the rest of the route again
		if(  car->get_full_route_index()!=marked_index  ||  car->get_full_route().get_count()!=marked_count  ||  car->get_target()!=marked_target  ) {
			mark_route();
		}
	}
	obj_infowin_t::draw(pos, size);
}
