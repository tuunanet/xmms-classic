/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include "main_internal.h"

SkinnedWindow *main_sw;
GtkWidget *mainwin_area = NULL;

void mainwin_show(gboolean show)
{
	mainwin_menu_set_checked("gen-show-main", show);
	skinnedwin_show(main_sw, show);
}

static void player_before_show(SkinnedWindow * sw)
{
	(void) sw;

	if (cfg.player_shaded)
		vis_clear_data(active_vis);
	mainwin_vis_set_active_vis(MAINWIN_VIS_ACTIVE_MAINWIN);
}

static void player_before_hide(SkinnedWindow * sw)
{
	(void) sw;

	if (cfg.player_shaded)
	{
		svis_clear_data(mainwin_svis);
		vis_clear_data(playlistwin_vis);
	}
}

static void player_hidden(SkinnedWindow * sw)
{
	(void) sw;

	mainwin_vis_set_active_vis(MAINWIN_VIS_ACTIVE_PLAYLISTWIN);
}

void mainwin_real_show(void)
{
	skinnedwin_real_show(main_sw);
}

void mainwin_real_hide(void)
{
	skinnedwin_real_hide(main_sw);
}

void create_popups(void)
{
	mainwin_build_menus();

	mainwin_menu_sync("opt-shuffle", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_SHUFFLE, cfg.shuffle);
	mainwin_menu_sync("opt-repeat", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_REPEAT, cfg.repeat);
	mainwin_menu_sync("opt-easy-move", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_EASY_MOVE, cfg.easy_move);
	mainwin_menu_sync("opt-npa", MAINWIN_MENU_OPTIONS, MAINWIN_OPT_NPA,
			  cfg.no_playlist_advance);
	mainwin_menu_sync_radio("opt-timer", MAINWIN_MENU_OPTIONS,
				cfg.timer_mode == TIMER_ELAPSED ?
				MAINWIN_OPT_TELAPSED : MAINWIN_OPT_TREMAINING);
	mainwin_menu_sync("opt-timer-display", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_TDISPLAY, cfg.timer_minutes_only);
	mainwin_menu_sync("opt-always-on-top", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_ALWAYS, cfg.always_on_top);
	mainwin_menu_sync("opt-sticky", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_STICKY, cfg.sticky);
	mainwin_menu_sync("opt-double-size", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_DOUBLESIZE, cfg.doublesize);
	mainwin_menu_sync("opt-main-shade", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_WS, cfg.player_shaded);
	mainwin_menu_sync("opt-playlist-shade", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_PWS, cfg.playlist_shaded);
	mainwin_menu_sync("opt-eq-shade", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_EQWS, cfg.equalizer_shaded);

	mainwin_menu_sync("song-autoscroll", MAINWIN_MENU_SONGNAME,
			  MAINWIN_SONGNAME_SCROLL, cfg.autoscroll);

	mainwin_menu_sync_radio("vis-mode", MAINWIN_MENU_VIS, cfg.vis_type);
	mainwin_menu_sync_radio("vis-analyzer-mode", MAINWIN_MENU_VIS,
				MAINWIN_VIS_ANALYZER_NORMAL + cfg.analyzer_mode);
	mainwin_menu_sync_radio("vis-analyzer-type", MAINWIN_MENU_VIS,
				MAINWIN_VIS_ANALYZER_LINES + cfg.analyzer_type);
	mainwin_menu_sync("vis-analyzer-peaks", MAINWIN_MENU_VIS,
			  MAINWIN_VIS_ANALYZER_PEAKS, cfg.analyzer_peaks);
	mainwin_menu_sync_radio("vis-scope-mode", MAINWIN_MENU_VIS,
				MAINWIN_VIS_SCOPE_DOT + cfg.scope_mode);
	mainwin_menu_sync_radio("vis-vu-mode", MAINWIN_MENU_VIS,
				MAINWIN_VIS_VU_NORMAL + cfg.vu_mode);
	mainwin_menu_sync_radio("vis-refresh", MAINWIN_MENU_VIS,
				MAINWIN_VIS_REFRESH_FULL + cfg.vis_refresh);
	mainwin_menu_sync_radio("vis-afalloff", MAINWIN_MENU_VIS,
				MAINWIN_VIS_AFALLOFF_SLOWEST + cfg.analyzer_falloff);
	mainwin_menu_sync_radio("vis-pfalloff", MAINWIN_MENU_VIS,
				MAINWIN_VIS_PFALLOFF_SLOWEST + cfg.peaks_falloff);
}

static void mainwin_create_widgets(void)
{

	mainwin_menubtn = create_pbutton(&mainwin_wlist, mainwin_bg, 6, 3, 9, 9, 0, 0, 0, 9, mainwin_menubtn_cb, SKIN_TITLEBAR);
	mainwin_menubtn->pb_allow_draw = FALSE;
	mainwin_minimize = create_pbutton(&mainwin_wlist, mainwin_bg, 244, 3, 9, 9, 9, 0, 9, 9, mainwin_minimize_cb, SKIN_TITLEBAR);
	mainwin_minimize->pb_allow_draw = FALSE;
	mainwin_shade = create_pbutton(&mainwin_wlist, mainwin_bg, 254, 3, 9, 9, 0, cfg.player_shaded ? 27 : 18, 9, cfg.player_shaded ? 27 : 18, mainwin_shade_toggle, SKIN_TITLEBAR);
	mainwin_shade->pb_allow_draw = FALSE;
	mainwin_close = create_pbutton(&mainwin_wlist, mainwin_bg, 264, 3, 9, 9, 18, 0, 18, 9, mainwin_quit_cb, SKIN_TITLEBAR);
	mainwin_close->pb_allow_draw = FALSE;

	mainwin_rew = create_pbutton(&mainwin_wlist, mainwin_bg, 16, 88, 23, 18, 0, 0, 0, 18, playlist_prev, SKIN_CBUTTONS);
	mainwin_play = create_pbutton(&mainwin_wlist, mainwin_bg, 39, 88, 23, 18, 23, 0, 23, 18, mainwin_play_pushed, SKIN_CBUTTONS);
	mainwin_pause = create_pbutton(&mainwin_wlist, mainwin_bg, 62, 88, 23, 18, 46, 0, 46, 18, input_pause, SKIN_CBUTTONS);
	mainwin_stop = create_pbutton(&mainwin_wlist, mainwin_bg, 85, 88, 23, 18, 69, 0, 69, 18, mainwin_stop_pushed, SKIN_CBUTTONS);
	mainwin_fwd = create_pbutton(&mainwin_wlist, mainwin_bg, 108, 88, 22, 18, 92, 0, 92, 18, playlist_next, SKIN_CBUTTONS);
	mainwin_eject = create_pbutton(&mainwin_wlist, mainwin_bg, 136, 89, 22, 16, 114, 0, 114, 16, mainwin_eject_pushed, SKIN_CBUTTONS);

	mainwin_srew = create_sbutton(&mainwin_wlist, mainwin_bg, 169, 4, 8, 7, playlist_prev);
	mainwin_splay = create_sbutton(&mainwin_wlist, mainwin_bg, 177, 4, 10, 7, mainwin_play_pushed);
	mainwin_spause = create_sbutton(&mainwin_wlist, mainwin_bg, 187, 4, 10, 7, input_pause);
	mainwin_sstop = create_sbutton(&mainwin_wlist, mainwin_bg, 197, 4, 9, 7, mainwin_stop_pushed);
	mainwin_sfwd = create_sbutton(&mainwin_wlist, mainwin_bg, 206, 4, 8, 7, playlist_next);
	mainwin_seject = create_sbutton(&mainwin_wlist, mainwin_bg, 216, 4, 9, 7, mainwin_eject_pushed);

	mainwin_shuffle = create_tbutton(&mainwin_wlist, mainwin_bg, 164, 89, 46, 15, 28, 0, 28, 15, 28, 30, 28, 45, mainwin_shuffle_pushed, SKIN_SHUFREP);
	mainwin_repeat = create_tbutton(&mainwin_wlist, mainwin_bg, 210, 89, 28, 15, 0, 0, 0, 15, 0, 30, 0, 45, mainwin_repeat_pushed, SKIN_SHUFREP);

	mainwin_eq = create_tbutton(&mainwin_wlist, mainwin_bg, 219, 58, 23, 12, 0, 61, 46, 61, 0, 73, 46, 73, equalizerwin_show, SKIN_SHUFREP);
	tbutton_set_toggled(mainwin_eq, cfg.equalizer_visible);
	mainwin_pl = create_tbutton(&mainwin_wlist, mainwin_bg, 242, 58, 23, 12, 23, 61, 69, 61, 23, 73, 69, 73, mainwin_pl_pushed, SKIN_SHUFREP);
	tbutton_set_toggled(mainwin_pl, cfg.playlist_visible);

	mainwin_info = create_textbox(&mainwin_wlist, mainwin_bg, 112, 27, 153, 1, SKIN_TEXT);
	textbox_set_scroll(mainwin_info, cfg.autoscroll);
	textbox_set_xfont(mainwin_info, cfg.mainwin_use_xfont, cfg.mainwin_font);
	mainwin_rate_text = create_textbox(&mainwin_wlist, mainwin_bg, 111, 43, 15, 0, SKIN_TEXT);
	mainwin_freq_text = create_textbox(&mainwin_wlist, mainwin_bg, 156, 43, 10, 0, SKIN_TEXT);

	mainwin_menurow = create_menurow(&mainwin_wlist, mainwin_bg, 10, 22, 304, 0, 304, 44, mainwin_mr_change, mainwin_mr_release, SKIN_TITLEBAR);
	mainwin_menurow->mr_doublesize_selected = (cfg.doublesize != 0);
	mainwin_menurow->mr_always_selected = cfg.always_on_top;

	mainwin_volume = create_hslider(&mainwin_wlist, mainwin_bg, 107, 57, 68, 13, 15, 422, 0, 422, 14, 11, 15, 0, 0, 51, mainwin_volume_framecb, mainwin_volume_motioncb, mainwin_volume_releasecb, SKIN_VOLUME);
	mainwin_balance = create_hslider(&mainwin_wlist, mainwin_bg, 177, 57, 38, 13, 15, 422, 0, 422, 14, 11, 15, 9, 0, 24, mainwin_balance_framecb, mainwin_balance_motioncb, mainwin_balance_releasecb, SKIN_BALANCE);

	mainwin_monostereo = create_monostereo(&mainwin_wlist, mainwin_bg, 212, 41, SKIN_MONOSTEREO);

	mainwin_playstatus = create_playstatus(&mainwin_wlist, mainwin_bg, 24, 28);

	mainwin_minus_num = create_number(&mainwin_wlist, mainwin_bg, 36, 26, SKIN_NUMBERS);
	hide_widget(mainwin_minus_num);
	mainwin_10min_num = create_number(&mainwin_wlist, mainwin_bg, 48, 26, SKIN_NUMBERS);
	hide_widget(mainwin_10min_num);
	mainwin_min_num = create_number(&mainwin_wlist, mainwin_bg, 60, 26, SKIN_NUMBERS);
	hide_widget(mainwin_min_num);
	mainwin_10sec_num = create_number(&mainwin_wlist, mainwin_bg, 78, 26, SKIN_NUMBERS);
	hide_widget(mainwin_10sec_num);
	mainwin_sec_num = create_number(&mainwin_wlist, mainwin_bg, 90, 26, SKIN_NUMBERS);
	hide_widget(mainwin_sec_num);

	mainwin_about = create_sbutton(&mainwin_wlist, mainwin_bg, 247, 83, 20, 25, show_about_window);

	mainwin_vis = create_vis(&mainwin_wlist, mainwin_bg, 24, 43, 76);
	mainwin_vis->vs_clear_cb = mainwin_restore_background;
	mainwin_svis = create_svis(&mainwin_wlist, mainwin_bg, 79, 5);
	mainwin_svis->vs_clear_cb = mainwin_restore_background;
	active_vis = mainwin_vis;

	mainwin_position = create_hslider(&mainwin_wlist, mainwin_bg, 16, 72, 248, 10, 248, 0, 278, 0, 29, 10, 10, 0, 0, 219, NULL, mainwin_position_motioncb, mainwin_position_releasecb, SKIN_POSBAR);
	hide_widget(mainwin_position);

	mainwin_sposition = create_hslider(&mainwin_wlist, mainwin_bg, 226, 4, 17, 7, 17, 36, 17, 36, 3, 7, 36, 0, 1, 13, mainwin_spos_frame_cb, mainwin_spos_motion_cb, mainwin_spos_release_cb, SKIN_TITLEBAR);
	hide_widget(mainwin_sposition);

	mainwin_stime_min = create_textbox(&mainwin_wlist, mainwin_bg, 130, 4, 15, FALSE, SKIN_TEXT);
	mainwin_stime_sec = create_textbox(&mainwin_wlist, mainwin_bg, 147, 4, 10, FALSE, SKIN_TEXT);

	if (!cfg.player_shaded)
	{
		hide_widget(mainwin_svis);
		hide_widget(mainwin_srew);
		hide_widget(mainwin_splay);
		hide_widget(mainwin_spause);
		hide_widget(mainwin_sstop);
		hide_widget(mainwin_sfwd);
		hide_widget(mainwin_seject);
		hide_widget(mainwin_stime_min);
		hide_widget(mainwin_stime_sec);
	}

}

static gint player_skin_width(void)
{
	return 275;
}

static gint player_skin_height(void)
{
	return 116;
}

static gint player_scale(void)
{
	return cfg.doublesize + 1;
}

static void player_connect_events(SkinnedWindow * sw, GtkWidget * window,
				  GtkWidget * area)
{
	(void) sw;

	mainwin = window;
	mainwin_area = area;

	mainwin_set_icon(window);
	mainwin_install_accelerators();
	g_signal_connect(window, "destroy", G_CALLBACK(mainwin_destroy),
			 NULL);
	widget_connect_click(window, mainwin_press, mainwin_release, NULL);
	widget_connect_motion(window, mainwin_motion, NULL);
	widget_connect_scroll(window, mainwin_scroll_event, NULL);
	widget_connect_key(window, mainwin_keypress, NULL);
	widget_connect_focus(window, mainwin_focus_in, mainwin_focus_out, NULL);
	xmms_drop_dest_set(window, G_CALLBACK(mainwin_drop));
	skinnedwin_xevent_init();
}

static const SkinnedWindowSpec player_spec = {
	.title = "XMMS",
	.xclass = "XMMS_Player",
	.role = SKINNED_ROLE_PLAYER,
	.resizable = FALSE,
	.gtk_shade_resize = FALSE,
	.draw_on_decorated_show = FALSE,
	.draw_on_recreate = TRUE,
	.draw_requires_visible = TRUE,
	.shape_on_configure = TRUE,
	.shape_on_show = TRUE,
	.shape_requires_visible = TRUE,
	.raise_on_show = TRUE,
	.raise_requires_visible = FALSE,
	.use_present_for_raise = FALSE,
	.set_default_size_on_show = FALSE,
	.mask = SKINNED_MASK_MAIN,
	.shade_height = 14,
	.skin_width = player_skin_width,
	.skin_height = player_skin_height,
	.scale = player_scale,
	.shaded = &cfg.player_shaded,
	.visible = &cfg.player_visible,
	.pos_x = &cfg.player_x,
	.pos_y = &cfg.player_y,
	.surface = &mainwin_bg,
	.widgets = &mainwin_wlist,
	.paint_bg = player_paint_bg,
	.apply_shade = player_apply_shade,
	.before_show = player_before_show,
	.before_hide = player_before_hide,
	.hidden = player_hidden,
	.connect_events = player_connect_events
};

void mainwin_create(void)
{
	main_sw = skinnedwin_create(&player_spec);
	mainwin_create_widgets();
}

void mainwin_recreate(void)
{
	g_signal_handlers_disconnect_by_func(mainwin, mainwin_destroy, NULL);
	skinnedwin_recreate(main_sw);
}
