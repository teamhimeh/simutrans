/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "citycar_list_frame.h"
#include "gui_theme.h"

#include "../simcolor.h"
#include "../simmenu.h"
#include "../simworld.h"

#include "../dataobj/loadsave.h"
#include "../dataobj/translator.h"

#include "../display/simgraph.h"
#include "../display/viewport.h"

#include "../utils/cbuffer_t.h"

#include "../vehicle/simroadtraffic.h"


// widest texts of the columns
#define POS_COLUMN_WIDTH  (proportional_string_width("(8888,8888,-88)") + D_H_SPACE*2)
#define LIFE_COLUMN_WIDTH (proportional_string_width("8888.8 months") + D_H_SPACE*2)


scr_size gui_citycar_list_t::get_min_size() const
{
	return scr_size( POS_COLUMN_WIDTH*2 + LIFE_COLUMN_WIDTH, private_car_t::get_all_cars().get_count()*LINESPACE );
}


void gui_citycar_list_t::draw(scr_coord offset)
{
	const scr_coord p = get_pos() + offset;
	const vector_tpl<private_car_t*> &cars = private_car_t::get_all_cars();

	// only draw the visible lines
	const clip_dimension clip = display_get_clip_wh();
	const sint32 first = max( 0, (clip.y - p.y) / LINESPACE );
	const sint32 last = min( (sint32)cars.get_count(), (clip.yy - p.y) / LINESPACE + 1 );

	cbuffer_t buf;
	for(  sint32 i=first;  i<last;  i++  ) {
		const private_car_t *const car = cars[i];
		const scr_coord_val y = p.y + i*LINESPACE;

		const koord3d pos = car->get_pos();
		buf.clear();
		buf.printf( "(%i,%i,%i)", pos.x, pos.y, pos.z );
		display_proportional_clip_rgb( p.x + D_H_SPACE, y, buf, ALIGN_LEFT, SYSCOL_TEXT, true );

		// same unit as the citycar life setting
		buf.clear();
		buf.printf( "%.1f %s", car->get_time_to_life() / (double)(1<<20), translator::translate("months") );
		display_proportional_clip_rgb( p.x + POS_COLUMN_WIDTH, y, buf, ALIGN_LEFT, SYSCOL_TEXT, true );

		buf.clear();
		if(  car->has_target()  ) {
			const koord3d target = car->get_target();
			buf.printf( "-> (%i,%i,%i)", target.x, target.y, target.z );
		}
		else {
			buf.append( "-" );
		}
		display_proportional_clip_rgb( p.x + POS_COLUMN_WIDTH + LIFE_COLUMN_WIDTH, y, buf, ALIGN_LEFT, SYSCOL_TEXT, true );
	}
}


bool gui_citycar_list_t::infowin_event(const event_t *ev)
{
	if(  IS_LEFTRELEASE(ev)  &&  ev->my>=0  ) {
		const uint32 line = ev->my / LINESPACE;
		if(  line < private_car_t::get_all_cars().get_count()  ) {
			private_car_t *const car = private_car_t::get_all_cars()[line];
			world()->get_viewport()->change_world_position( car->get_pos() );
			car->show_info();
			return true;
		}
	}
	return false;
}


citycar_list_frame_t::citycar_list_frame_t() :
	gui_frame_t( translator::translate("city car list") ),
	scrolly(&list, true)
{
	last_count = 0;

	set_table_layout(1,0);

	add_table(2,1);
	{
		add_component(&count_label);

		remove_all_button.init( button_t::roundbox | button_t::flexible, "remove all citycar" );
		remove_all_button.add_listener(this);
		add_component(&remove_all_button);
	}
	end_table();

	scrolly.set_maximize(true);
	add_component(&scrolly);

	update_count();

	set_resizemode(diagonal_resize);
	reset_min_windowsize();
}


void citycar_list_frame_t::update_count()
{
	last_count = private_car_t::get_all_cars().get_count();
	count_label.buf().printf( "%s: %u", translator::translate("city car"), last_count );
	count_label.update();
}


bool citycar_list_frame_t::action_triggered( gui_action_creator_t *comp, value_t )
{
	if(  comp == &remove_all_button  ) {
		// via a tool, so that all clients of a network game remove their cars
		welt->set_tool( tool_t::simple_tool[TOOL_REMOVE_ALL_CITYCARS], welt->get_active_player() );
	}
	return true;
}


void citycar_list_frame_t::draw(scr_coord pos, scr_size size)
{
	if(  private_car_t::get_all_cars().get_count() != last_count  ) {
		update_count();
		// adjust the scrollbar to the new length
		scrolly.set_size( scrolly.get_size() );
	}

	gui_frame_t::draw(pos, size);
}


void citycar_list_frame_t::rdwr(loadsave_t* file)
{
	scr_size size = get_windowsize();
	size.rdwr(file);
	if(  file->is_loading()  ) {
		set_windowsize(size);
	}
}
