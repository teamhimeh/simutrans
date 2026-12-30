/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef GUI_OBJ_INFO_H
#define GUI_OBJ_INFO_H


#include "../simdebug.h"
#include "../obj/simobj.h"
#include "base_info.h"
#include "components/gui_obj_view_t.h"
#include "components/gui_aligned_container.h"
#include "../halthandle_t.h"
#include "../tpl/vector_tpl.h"

/**
 * An adapter class to display info windows for things (objects)
 */
class obj_infowin_t : public base_infowin_t
{
protected:
	obj_view_t view;

	/// list of the stations covering this object (or any tile of the building)
	gui_aligned_container_t halt_container;
	struct shown_halt_t {
		halthandle_t halt;
		uint32 dist;
		koord3d jump_pos;
	};
	/// what the rows currently display (halt, distance and jump target)
	vector_tpl<shown_halt_t> shown_halts;
	/// planquadrat_t::get_haltlist_revision() at the last update
	uint32 halt_revision;
	/// set by the name buttons when a station was renamed; the window is resized on next draw
	bool name_changed;

	/// collects the covering stations and rebuilds halt_container if the set has changed
	void update_halt_list();

public:
	obj_infowin_t(const obj_t* obj);

	obj_t const* get_obj() const { return view.get_obj(); }

	koord3d get_weltpos(bool) OVERRIDE { return get_obj()->get_pos(); }

	bool is_weltpos() OVERRIDE;

	// refill buffer
	void fill_buffer();

	/**
	* Draw new component. The values to be passed refer to the window
	* i.e. It's the screen coordinates of the window where the
	* component is displayed.
	*/
	void draw(scr_coord pos, scr_size size) OVERRIDE;
};


#endif
