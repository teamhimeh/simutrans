/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "gui_frame.h"
#include "components/gui_button.h"
#include "components/gui_divider.h"
#include "components/action_listener.h"

#include "../simworld.h"
#include "../simmenu.h"
#include "simwin.h"
#include "optionen.h"
#include "display_settings.h"
#include "sprachen.h"
#include "player_frame_t.h"
#include "kennfarbe.h"
#include "sound_frame.h"
#include "scenario_info.h"
#include "pakinstaller.h"
#include "../dataobj/scenario.h"
#include "../dataobj/translator.h"
#include "server_frame.h"
#include "../dataobj/environment.h"
#include "../sys/simsys.h"

enum BUTTONS {
	BUTTON_LANGUAGE = 0,
	BUTTON_NEW_GAME,
	BUTTON_PLAYERS,
	BUTTON_LOAD_GAME,
	BUTTON_PLAYER_COLORS,
	BUTTON_SAVE_GAME,
	BUTTON_DISPLAY,
	BUTTON_JOIN_GAME,
	BUTTON_SOUND,
	BUTTON_SCENARIO_INFO,
	BUTTON_LOAD_SCENARIO,
	BUTTON_INSTALL,
	BUTTON_QUIT
};

static char const *const option_buttons_text[] =
{
	"Sprache", "Neue Karte",
	"Spieler(mz)", "Load game",
	"Farbe", "Speichern",
	"Helligk.", "join game",
	"Sound", "Scenario information",
	"Load scenario",
	"Install", "Beenden"
};


optionen_gui_t::optionen_gui_t() :
	gui_frame_t( translator::translate("Einstellungen aendern"))
{
	assert(  lengthof(option_buttons)==lengthof(option_buttons_text)  );
	assert(  lengthof(option_buttons)==BUTTON_QUIT+1  );

	set_table_layout(2,0);
	set_force_equal_columns(true);

	for(  uint i=0;  i<lengthof(option_buttons);  i++  ) {
		// Classic Simutrans offers scenario loading on the start screen.
		if (i == BUTTON_LOAD_SCENARIO && env_t::classic_2d) continue;
		if (i == BUTTON_INSTALL) new_component_span<gui_divider_t>(2);
		const char *label = i == BUTTON_SCENARIO_INFO && env_t::classic_2d ? "Scenario" : option_buttons_text[i];
		add_component(option_buttons + i, i == BUTTON_LOAD_SCENARIO ? 2 : 1);
		option_buttons[i].init(button_t::roundbox | button_t::flexible, label);
		option_buttons[i].add_listener(this);

		if (env_t::is_traffic_viewer() && (i == BUTTON_SAVE_GAME || i == BUTTON_JOIN_GAME)) {
			option_buttons[i].disable();
		}
		if (i == BUTTON_SCENARIO_INFO && !welt->get_scenario()->active()) {
			option_buttons[i].disable();
		}
	}

	reset_min_windowsize();
	set_windowsize(get_min_windowsize());
	set_resizemode(gui_frame_t::horizontal_resize);
}


// helper for pakinstall
static bool finish_install() { return pakinstaller_t::finish_install; }


/**
 * This method is called if an action is triggered
 */
bool optionen_gui_t::action_triggered( gui_action_creator_t *comp,value_t /* */)
{
	if(  comp == option_buttons + BUTTON_LANGUAGE  ) {
		create_win(new sprachengui_t(), w_info, magic_sprachengui_t);
	}
	else if(  comp == option_buttons + BUTTON_PLAYER_COLORS  ) {
		create_win(new farbengui_t(welt->get_active_player()), w_info, magic_farbengui_t);
	}
	else if(  comp == option_buttons + BUTTON_DISPLAY  ) {
		create_win(new color_gui_t(), w_info, magic_color_gui_t);
	}
	else if(  comp == option_buttons + BUTTON_SOUND  ) {
		create_win(new sound_frame_t(), w_info, magic_sound_kontroll_t);
	}
	else if(  comp == option_buttons + BUTTON_PLAYERS  ) {
		create_win(new ki_kontroll_t(), w_info, magic_ki_kontroll_t);
	}
	else if(  comp == option_buttons + BUTTON_SCENARIO_INFO  ) {
		create_win(new scenario_info_t(), w_info, magic_scenario_info);
	}
	else if(  comp == option_buttons + BUTTON_LOAD_GAME  ) {
		destroy_win(this);
		tool_t *tmp_tool = create_tool( DIALOG_LOAD | DIALOGE_TOOL );
		welt->set_tool( tmp_tool, welt->get_active_player() );
		// since init always returns false, it is safe to delete immediately
		delete tmp_tool;
	}
	else if(  comp == option_buttons + BUTTON_LOAD_SCENARIO  ) {
		welt->set_tool(tool_t::dialog_tool[DIALOG_SCENARIO], welt->get_active_player());
	}
	else if(  comp == option_buttons + BUTTON_JOIN_GAME  ) {
		destroy_win(this);
		create_win( new server_frame_t(), w_info, magic_server_frame_t );
	}
	else if(  comp == option_buttons + BUTTON_SAVE_GAME  ) {
		destroy_win(this);
		tool_t *tmp_tool = create_tool( DIALOG_SAVE | DIALOGE_TOOL );
		welt->set_tool( tmp_tool, welt->get_active_player() );
		// since init always returns false, it is safe to delete immediately
		delete tmp_tool;
	}
	else if (comp == option_buttons + BUTTON_NEW_GAME) {
		destroy_all_win(true);
		welt->stop(false);
	}
	else if (comp == option_buttons + BUTTON_INSTALL) {
#if !defined(USE_OWN_PAKINSTALL)  &&  defined(_WIN32)
		dr_download_pakset(env_t::data_dir, env_t::data_dir == env_t::user_dir);  // windows
#else
		pakinstaller_t* sel = new pakinstaller_t();

		// notify gui to load list of paksets
		event_t ev;
		ev.ev_class = INFOWIN;
		ev.ev_code = WIN_OPEN;
		sel->infowin_event(&ev);

		destroy_all_win(true); // since eventually the successful load message is still there ....
		modal_dialogue(sel, magic_pakinstall, NULL, finish_install);

		destroy_win(sel);
#endif
	}
	else if(  comp == option_buttons + BUTTON_QUIT  ) {
		welt->stop(true);
	}
	else {
		// not our?
		return false;
	}
	return true;
}
