/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "../display/simgraph.h"
#include "../display/viewport.h"
#include "../simworld.h"
#include "../dataobj/translator.h"
#include "obj_info.h"
#include "halt_info.h"
#include "simwin.h"
#include "components/gui_button.h"
#include "components/gui_label.h"
#include "components/gui_image.h"
#include "../simskin.h"
#include "../descriptor/skin_desc.h"
#include "../simhalt.h"
#include "../player/simplay.h"
#include "../dataobj/environment.h"
#include "../simplan.h"
#include <string>
#include "../obj/gebaeude.h"
#include "../boden/grund.h"
#include "../dataobj/koord.h"



namespace {

/// arrow button: jumps to the station tile
class halt_jump_button_t : public button_t, public action_listener_t
{
	karte_ptr_t welt;
	koord3d pos;
public:
	halt_jump_button_t(koord3d pos_) : pos(pos_)
	{
		init(button_t::posbutton, NULL);
		add_listener(this);
	}

	bool action_triggered(gui_action_creator_t*, value_t) OVERRIDE
	{
		welt->get_viewport()->change_world_position(pos);
		return true;
	}
};

/// button labelled with the station name: opens the station info
class halt_name_button_t : public button_t, public action_listener_t
{
	halthandle_t halt;
	/// own copy: the halt may be renamed, which would invalidate halt->get_name()
	std::string name;
	/// flag of the owning window, set when the name changed so that it recalculates its size
	bool *changed_flag;
public:
	halt_name_button_t(halthandle_t halt_, bool *changed_flag_) : halt(halt_), name(halt_->get_name()), changed_flag(changed_flag_)
	{
		set_no_translate(true);
		init(button_t::box | button_t::flexible, name.c_str());
		set_no_translate(true);
		set_text(name.c_str());
		if(  const player_t *owner = halt->get_owner()  ) {
			background_color = color_idx_to_rgb(owner->get_player_color1() + env_t::gui_player_color_dark);
		}
		add_listener(this);
	}

	bool action_triggered(gui_action_creator_t*, value_t) OVERRIDE
	{
		if(  halt.is_bound()  ) {
			create_win(new halt_info_t(halt), w_info, magic_halt_info);
		}
		return true;
	}

	void draw(scr_coord offset) OVERRIDE
	{
		if(  halt.is_bound()  &&  name != halt->get_name()  ) {
			name = halt->get_name();
			set_text(name.c_str());
			*changed_flag = true;
		}
		button_t::draw(offset);
	}
};

/// the passenger/mail/freight icons of a station, kept up to date while drawing
class halt_goods_icons_t : public gui_aligned_container_t
{
	halthandle_t halt;
	gui_image_t img[3];
public:
	halt_goods_icons_t(halthandle_t halt_) : halt(halt_)
	{
		set_table_layout(3,1);
		set_spacing(scr_size(0,0));
		const skin_desc_t *skins[3] = { skinverwaltung_t::passengers, skinverwaltung_t::mail, skinverwaltung_t::goods };
		for(  int k = 0;  k < 3;  k++  ) {
			if(  skins[k]  ) {
				img[k].set_image(skins[k]->get_image_id(0), true);
			}
			img[k].set_rigid(true);
			add_component(&img[k]);
		}
	}

	void draw(scr_coord offset) OVERRIDE
	{
		if(  halt.is_bound()  ) {
			img[0].set_visible(halt->get_pax_enabled());
			img[1].set_visible(halt->get_mail_enabled());
			img[2].set_visible(halt->get_ware_enabled());
		}
		gui_aligned_container_t::draw(offset);
	}
};

struct halt_entry_t
{
	halthandle_t halt;
	uint32 dist;
	koord3d jump_pos;
};

}


obj_infowin_t::obj_infowin_t(const obj_t* obj) :
	base_infowin_t(translator::translate( obj->get_name() ), obj->get_owner()),
	view(obj, scr_size( max(64, get_base_tile_raster_width()), max(56, (get_base_tile_raster_width()*7)/8) ))
{
	textarea.set_width( textarea.get_size().w + get_base_tile_raster_width() - 64);
	fill_buffer();
	set_embedded(&view);

	name_changed = false;
	halt_revision = planquadrat_t::get_haltlist_revision() - 1; // force the first update
	halt_container.set_table_layout(4,0);
	add_component(&halt_container);
	update_halt_list();
}


void obj_infowin_t::update_halt_list()
{
	// the coverage can only change if some haltlist changed
	if(  halt_revision == planquadrat_t::get_haltlist_revision()  ) {
		return;
	}
	halt_revision = planquadrat_t::get_haltlist_revision();

	const obj_t *obj = get_obj();
	if(  !obj  ) {
		return;
	}

	// tiles to check: all tiles for multi-tile buildings, otherwise the tile of the object
	vector_tpl<koord3d> tiles;
	if(  const gebaeude_t *gb = dynamic_cast<const gebaeude_t *>(obj)  ) {
		vector_tpl<grund_t *> grs;
		gb->get_tile_list(grs);
		FOR(vector_tpl<grund_t *>, gr, grs) {
			tiles.append(gr->get_pos());
		}
	}
	if(  tiles.empty()  ) {
		tiles.append(obj->get_pos());
	}

	vector_tpl<halt_entry_t> entries;
	for(  uint32 i = 0;  i < tiles.get_count();  i++  ) {
		const koord3d tpos = tiles[i];
		const planquadrat_t *plan = welt->access(tpos.get_2d());
		if(  !plan  ) {
			continue;
		}
		const halthandle_t *list = plan->get_haltlist();
		for(  uint8 h = 0;  h < plan->get_haltlist_count();  h++  ) {
			halthandle_t halt = list[h];
			if(  !halt.is_bound()  ) {
				continue;
			}
			const koord next = halt->get_next_pos(tpos.get_2d());
			if(  next == koord::invalid  ) {
				continue;
			}
			const uint32 dist = shortest_distance(tpos.get_2d(), next);
			bool found = false;
			for(  uint32 j = 0;  j < entries.get_count();  j++  ) {
				if(  entries[j].halt == halt  ) {
					found = true;
					if(  dist < entries[j].dist  ) {
						entries[j].dist = dist;
						grund_t *gr = halt->get_ground_closest_to(tpos.get_2d());
						if(  gr  ) entries[j].jump_pos = gr->get_pos();
					}
					break;
				}
			}
			if(  !found  ) {
				halt_entry_t e;
				e.halt = halt;
				e.dist = dist;
				grund_t *gr = halt->get_ground_closest_to(tpos.get_2d());
				e.jump_pos = gr ? gr->get_pos() : koord3d(next, tpos.z);
				entries.append(e);
			}
		}
	}

	// sort by distance (few entries, insertion sort)
	for(  uint32 i = 1;  i < entries.get_count();  i++  ) {
		for(  uint32 j = i;  j > 0  &&  entries[j].dist < entries[j-1].dist;  j--  ) {
			halt_entry_t tmp = entries[j];
			entries[j] = entries[j-1];
			entries[j-1] = tmp;
		}
	}

	// unchanged?
	bool same = entries.get_count() == shown_halts.get_count();
	for(  uint32 i = 0;  same  &&  i < entries.get_count();  i++  ) {
		same = entries[i].halt == shown_halts[i].halt
			&&  entries[i].dist == shown_halts[i].dist
			&&  entries[i].jump_pos == shown_halts[i].jump_pos;
	}
	if(  same  ) {
		return;
	}

	shown_halts.clear();
	halt_container.remove_all();
	if(  !entries.empty()  ) {
		halt_container.new_component_span<gui_label_t>("Stations covering this tile", 4);
		for(  uint32 i = 0;  i < entries.get_count();  i++  ) {
			shown_halt_t sh;
			sh.halt = entries[i].halt;
			sh.dist = entries[i].dist;
			sh.jump_pos = entries[i].jump_pos;
			shown_halts.append(sh);
			halt_container.new_component<halt_jump_button_t>(entries[i].jump_pos);
			halt_container.new_component<halt_name_button_t>(entries[i].halt, &name_changed);
			// goods icons (passengers, mail, freight); hidden ones keep their space
			halt_container.new_component<halt_goods_icons_t>(entries[i].halt);
			gui_label_buf_t *lb = halt_container.new_component<gui_label_buf_t>();
			lb->buf().printf("%u %s", entries[i].dist, translator::translate("tiles"));
			lb->update();
		}
	}
	recalc_size();
}


void obj_infowin_t::fill_buffer()
{
	buf.clear();
	get_obj()->info(buf);
}


/**
 * Draw new component. The values to be passed refer to the window
 * i.e. It's the screen coordinates of the window where the
 * component is displayed.
 */
void obj_infowin_t::draw(scr_coord pos, scr_size size)
{
	const cbuffer_t old_buf(buf);
	update_halt_list();
	if(  name_changed  ) {
		// a station was renamed (set while drawing the buttons): resize outside of child drawing
		name_changed = false;
		recalc_size();
	}
	fill_buffer();
	if(  strcmp( buf, old_buf )  ) {
		recalc_size();
	}

	base_infowin_t::draw( pos, size );
}


bool obj_infowin_t::is_weltpos()
{
	return ( welt->get_viewport()->is_on_center(get_obj()->get_pos()));
}
