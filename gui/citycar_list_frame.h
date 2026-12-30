/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef GUI_CITYCAR_LIST_FRAME_H
#define GUI_CITYCAR_LIST_FRAME_H


#include "gui_frame.h"
#include "simwin.h"
#include "components/action_listener.h"
#include "components/gui_button.h"
#include "components/gui_label.h"
#include "components/gui_scrollpane.h"


/**
 * One line per city car: position, remaining life and destination.
 * City cars appear and vanish all the time, so this component keeps no pointers to
 * them, but reads the list of cars again whenever it draws or is clicked.
 */
class gui_citycar_list_t : public gui_component_t
{
public:
	scr_size get_min_size() const OVERRIDE;
	scr_size get_max_size() const OVERRIDE { return scr_size::inf; }

	void draw(scr_coord offset) OVERRIDE;

	bool infowin_event(const event_t *) OVERRIDE;
};


/**
 * Window listing all city cars.
 */
class citycar_list_frame_t : public gui_frame_t, private action_listener_t
{
private:
	gui_label_buf_t count_label;
	button_t remove_all_button;
	gui_citycar_list_t list;
	gui_scrollpane_t scrolly;

	uint32 last_count;

	void update_count();

public:
	citycar_list_frame_t();

	bool action_triggered(gui_action_creator_t*, value_t) OVERRIDE;

	void draw(scr_coord pos, scr_size size) OVERRIDE;

	bool has_min_sizer() const OVERRIDE { return true; }

	void rdwr(loadsave_t* file) OVERRIDE;

	uint32 get_rdwr_id() OVERRIDE { return magic_citycar_list; }
};

#endif
