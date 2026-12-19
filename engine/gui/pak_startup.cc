/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "pak_startup.h"

#include "components/gui_divider.h"
#include "components/gui_label.h"
#include "gui_frame.h"
#include "simwin.h"
#include "../dataobj/environment.h"

namespace pak_startup {
namespace {

struct mode_info_t {
	Mode mode;
	const char *name;
	const char *description;
};

constexpr mode_info_t modes[] = {
	{Mode::Full,    "3Dモード",        "3Dで全てのシミュレーションを実行します。"},
	{Mode::Viewer,  "3D viewerモード", "運行を観察します。旅客・貨物の流動、収支計算、保存は行いません。"},
	{Mode::Classic, "2Dモード",        "通常のSimutransです。3Dモデルは読み込みません。"}
};

class startup_frame_t final : public gui_frame_t, private action_listener_t
{
	// The caller owns the result. The window manager can delete this frame
	// as soon as the input event finishes. Errors need only a close button.
	Mode *result;
	size_t selected = 0;
	button_t *options[lengthof(modes)] = {};
	gui_aligned_container_t *descriptions[lengthof(modes)] = {};
	button_t *cancel = nullptr;

	button_t *button(const char *caption, enum button_t::type type = button_t::roundbox)
	{
		button_t *b = new_component<button_t>();
		b->init(type, caption);
		b->add_listener(this);
		return b;
	}

	void select(size_t index)
	{
		selected = index;
		for (size_t i = 0; i < lengthof(modes); ++i) {
			options[i]->pressed = i == selected;
		}
		set_dirty();
	}

	bool close(bool accept)
	{
		if (accept && result) *result = modes[selected].mode;
		destroy_win(this);
		return true;
	}

	bool action_triggered(gui_action_creator_t *source, value_t) OVERRIDE
	{
		for (size_t i = 0; i < lengthof(modes); ++i) {
			if (source == options[i]) {
				select(i);
				return true;
			}
		}
		return close(source != cancel);
	}

	bool infowin_event(const event_t *ev) OVERRIDE
	{
		// The mode's caption and its explanation form one click target.
		if (result && IS_LEFTRELEASE(ev)) {
			for (size_t i = 0; i < lengthof(modes); ++i) {
				const int top = options[i]->get_pos().y;
				const int end = descriptions[i]->get_pos().y + descriptions[i]->get_size().h;
				if (top <= ev->cy && ev->cy < end && top <= ev->my && ev->my < end &&
				    ev->mx >= 0 && ev->mx < get_windowsize().w) {
					select(i);
					set_focus(options[i]);
					return true;
				}
			}
		}
		if (ev->ev_class == EVENT_KEYBOARD) {
			if (ev->ev_code == SIM_KEY_ESCAPE) return close(false);
			if (ev->ev_code == SIM_KEY_ENTER) {
				auto *focus = get_focus();
				if (focus && focus == cancel) return close(false);
				for (size_t i = 0; i < lengthof(modes); ++i) {
					if (focus && focus == options[i]) select(i);
				}
				return close(true);
			}
			if (result && (ev->ev_code == SIM_KEY_UP || ev->ev_code == SIM_KEY_DOWN)) {
				const size_t step = ev->ev_code == SIM_KEY_UP ? lengthof(modes) - 1 : 1;
				select((selected + step) % lengthof(modes));
				set_focus(options[selected]);
				return true;
			}
		}
		return gui_frame_t::infowin_event(ev);
	}

public:
	startup_frame_t(const char *heading, Mode *out = nullptr) : gui_frame_t(heading), result(out)
	{
		set_table_layout(1, 0);
		set_margin(scr_size(D_MARGIN_LEFT + D_H_SPACE, D_MARGIN_TOP + D_V_SPACE),
		           scr_size(D_MARGIN_RIGHT + D_H_SPACE, D_MARGIN_BOTTOM + D_V_SPACE));
		add_table(3, 1);
		new_component<gui_label_t>("Simutrans Pak 3D", SYSCOL_TEXT_HIGHLIGHT);
		new_component<gui_fill_t>();
		new_component<gui_label_t>(heading);
		end_table();
		new_component<gui_divider_t>();
	}

	bool has_title() const OVERRIDE { return false; }

	// Wrap descriptions and error details using the actual font's UTF-8
	// metrics so a long path cannot push the buttons off the screen.
	void message(const std::string &text, int indent = 0)
	{
		const int width = min(display_get_width() - 2 * D_MARGINS_X - indent, max(D_DEFAULT_WIDTH, 34 * LINESPACE));
		int rows = max(2, (display_get_height() - 2 * D_MARGINS_Y - 6 * D_BUTTON_HEIGHT) / max(1, D_LABEL_HEIGHT + D_V_SPACE));
		size_t pos = 0;
		while (pos < text.size()) {
			if (text[pos] == '\n') {
				++pos;
				continue;
			}
			size_t count = display_fit_proportional(text.c_str() + pos, width);
			if (count == 0) break;
			gui_label_buf_t *label = new_component<gui_label_buf_t>();
			if (--rows == 0 && pos + count < text.size()) {
				label->buf().append("…");
				label->update();
				break;
			}
			label->buf().append(text.substr(pos, count).c_str());
			label->update();
			pos += count;
		}
	}

	void mode_options(Mode initial)
	{
		for (size_t i = 0; i < lengthof(modes); ++i) {
			if (modes[i].mode == initial) selected = i;
			if (i) new_component<gui_margin_t>(0, D_V_SPACE);
			options[i] = button(modes[i].name, button_t::square_state | button_t::flexible);
			auto *row = descriptions[i] = add_table(2, 1);
			row->set_spacing(scr_size(0, 0));
			const int indent = gui_theme_t::gui_checkbox_size.w + D_H_SPACE;
			new_component<gui_margin_t>(indent, 0);
			add_table(1, 0);
			message(modes[i].description, indent);
			end_table();
			end_table();
		}
		select(selected);
	}

	void finish_layout()
	{
		new_component<gui_divider_t>();
		add_table(0, 1);
		if (result) cancel = button("キャンセル");
		new_component<gui_fill_t>();
		button(result ? "次へ" : "OK");
		end_table();

		reset_min_windowsize();
		scr_size size = get_min_windowsize();
		size.w = max(size.w, min(display_get_width() - D_MARGINS_X, D_DEFAULT_WIDTH));
		set_windowsize(size);
	}
};

void show(startup_frame_t *dialog)
{
	dialog->finish_layout();
	modal_dialogue(dialog, magic_none, nullptr, [] { return false; });
	// A system quit leaves the frame open. Button actions close it.
	if (env_t::quit_simutrans && win_is_open(dialog)) destroy_win(dialog);
}

} // namespace

Mode chooseMode(Mode initial)
{
	Mode result = Mode::Cancel;
	auto *dialog = new startup_frame_t("起動モードの選択", &result);
	dialog->mode_options(initial);
	show(dialog);
	return result;
}

void showError(const std::string &message)
{
	auto *dialog = new startup_frame_t("起動できません");
	dialog->message(message);
	show(dialog);
}

} // namespace pak_startup
