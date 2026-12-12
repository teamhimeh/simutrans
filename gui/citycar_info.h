/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef GUI_CITYCAR_INFO_H
#define GUI_CITYCAR_INFO_H


#include "obj_info.h"
#include "components/action_listener.h"
#include "components/gui_button.h"
#include "../tpl/vector_tpl.h"
#include "../dataobj/koord3d.h"

class private_car_t;

/**
 * Info window for citycars.
 * A citycar with a destination (settings_t::use_route_for_citycars) can show its route on the map.
 */
class citycar_info_t : public obj_infowin_t, public action_listener_t
{
private:
	const private_car_t *car;
	button_t route_show_button;
	bool is_route_show;

	/// tiles currently marked on the map
	vector_tpl<koord3d> marked;
	/// state of the route when it was marked (to mark it again only after changes)
	uint32 marked_index;
	uint32 marked_count;
	koord3d marked_target;

	void unmark_route();
	void mark_route();

	static void hide_route_display(void *owner);

public:
	citycar_info_t(const private_car_t *car);
	~citycar_info_t();

	bool action_triggered(gui_action_creator_t*, value_t) OVERRIDE;

	void draw(scr_coord pos, scr_size size) OVERRIDE;
};

#endif
