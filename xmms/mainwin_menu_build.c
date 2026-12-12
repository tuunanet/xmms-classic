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

static GMenu *songname_menu;

GMenu *mainwin_songname_menu_model(void)
{
	return songname_menu;
}

void mainwin_build_menus(void)
{
	GMenu *menu, *section, *branch;

	mainwin_menu_set_action_group(g_simple_action_group_new());

	menu = g_menu_new();
	mainwin_menu_append(menu, _("Preferences"), MW(opt-prefs), -1);
	mainwin_menu_append(menu, _("Skin Browser"), MW(opt-skin), -1);
	mainwin_menu_append(menu, _("Reload skin"), MW(opt-reload-skin), -1);

	section = g_menu_new();
	mainwin_menu_append(section, _("Repeat"), MW(opt-repeat), -1);
	mainwin_menu_append(section, _("Shuffle"), MW(opt-shuffle), -1);
	mainwin_menu_append(section, _("No Playlist Advance"), MW(opt-npa), -1);
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));

	section = g_menu_new();
	mainwin_menu_append(section, _("Time Elapsed"), MW(opt-timer),
			    MAINWIN_OPT_TELAPSED);
	mainwin_menu_append(section, _("Time Remaining"), MW(opt-timer),
			    MAINWIN_OPT_TREMAINING);
	mainwin_menu_append(section, _("Time Display (MMM:SS)"),
			    MW(opt-timer-display), -1);
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));

	section = g_menu_new();
	mainwin_menu_append(section, _("Always On Top"), MW(opt-always-on-top),
			    -1);
	mainwin_menu_append(section, _("Show on all desktops"), MW(opt-sticky),
			    -1);
	mainwin_menu_append(section, _("WindowShade Mode"), MW(opt-main-shade),
			    -1);
	mainwin_menu_append(section, _("Playlist WindowShade Mode"),
			    MW(opt-playlist-shade), -1);
	mainwin_menu_append(section, _("Equalizer WindowShade Mode"),
			    MW(opt-eq-shade), -1);
	mainwin_menu_append(section, _("DoubleSize"), MW(opt-double-size), -1);
	mainwin_menu_append(section, _("Easy Move"), MW(opt-easy-move), -1);
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
	mainwin_options_menu = menu;

	mainwin_menu_add(MW(opt-prefs), MAINWIN_MENU_OPTIONS, MAINWIN_OPT_PREFS,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(opt-skin), MAINWIN_MENU_OPTIONS, MAINWIN_OPT_SKIN,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(opt-reload-skin), MAINWIN_MENU_OPTIONS,
			 MAINWIN_OPT_RELOADSKIN,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add_toggle(MW(opt-repeat), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_REPEAT);
	mainwin_menu_add_toggle(MW(opt-shuffle), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_SHUFFLE);
	mainwin_menu_add_toggle(MW(opt-npa), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_NPA);
	mainwin_menu_add_radio(MW(opt-timer), MAINWIN_MENU_OPTIONS,
			       MAINWIN_OPT_TELAPSED);
	mainwin_menu_add_toggle(MW(opt-timer-display), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_TDISPLAY);
	mainwin_menu_add_toggle(MW(opt-always-on-top), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_ALWAYS);
	mainwin_menu_add_toggle(MW(opt-sticky), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_STICKY);
	mainwin_menu_add_toggle(MW(opt-main-shade), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_WS);
	mainwin_menu_add_toggle(MW(opt-playlist-shade), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_PWS);
	mainwin_menu_add_toggle(MW(opt-eq-shade), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_EQWS);
	mainwin_menu_add_toggle(MW(opt-double-size), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_DOUBLESIZE);
	mainwin_menu_add_toggle(MW(opt-easy-move), MAINWIN_MENU_OPTIONS,
				MAINWIN_OPT_EASY_MOVE);

	menu = g_menu_new();
	mainwin_menu_append(menu, _("File Info"), MW(song-file-info), -1);
	mainwin_menu_append(menu, _("Jump To File"), MW(song-jump-to-file), -1);
	mainwin_menu_append(menu, _("Jump To Time"), MW(song-jump-to-time), -1);
	mainwin_menu_append(menu, _("Autoscroll Song Name"),
			    MW(song-autoscroll), -1);
	songname_menu = menu;
	mainwin_menu_add(MW(song-file-info), MAINWIN_MENU_SONGNAME,
			 MAINWIN_SONGNAME_FILEINFO,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(song-jump-to-file), MAINWIN_MENU_SONGNAME,
			 MAINWIN_SONGNAME_JTF,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(song-jump-to-time), MAINWIN_MENU_SONGNAME,
			 MAINWIN_SONGNAME_JTT,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add_toggle(MW(song-autoscroll), MAINWIN_MENU_SONGNAME,
				MAINWIN_SONGNAME_SCROLL);

	menu = g_menu_new();

	branch = g_menu_new();
	mainwin_menu_append(branch, _("Analyzer"), MW(vis-mode),
			    MAINWIN_VIS_ANALYZER);
	mainwin_menu_append(branch, _("Scope"), MW(vis-mode), MAINWIN_VIS_SCOPE);
	mainwin_menu_append(branch, _("Off"), MW(vis-mode), MAINWIN_VIS_OFF);
	g_menu_append_submenu(menu, _("Visualization Mode"),
			      G_MENU_MODEL(branch));

	branch = g_menu_new();
	section = g_menu_new();
	mainwin_menu_append(section, _("Normal"), MW(vis-analyzer-mode),
			    MAINWIN_VIS_ANALYZER_NORMAL);
	mainwin_menu_append(section, _("Fire"), MW(vis-analyzer-mode),
			    MAINWIN_VIS_ANALYZER_FIRE);
	mainwin_menu_append(section, _("Vertical Lines"), MW(vis-analyzer-mode),
			    MAINWIN_VIS_ANALYZER_VLINES);
	g_menu_append_section(branch, NULL, G_MENU_MODEL(section));
	section = g_menu_new();
	mainwin_menu_append(section, _("Lines"), MW(vis-analyzer-type),
			    MAINWIN_VIS_ANALYZER_LINES);
	mainwin_menu_append(section, _("Bars"), MW(vis-analyzer-type),
			    MAINWIN_VIS_ANALYZER_BARS);
	g_menu_append_section(branch, NULL, G_MENU_MODEL(section));
	section = g_menu_new();
	mainwin_menu_append(section, _("Peaks"), MW(vis-analyzer-peaks), -1);
	g_menu_append_section(branch, NULL, G_MENU_MODEL(section));
	g_menu_append_submenu(menu, _("Analyzer Mode"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	mainwin_menu_append(branch, _("Dot Scope"), MW(vis-scope-mode),
			    MAINWIN_VIS_SCOPE_DOT);
	mainwin_menu_append(branch, _("Line Scope"), MW(vis-scope-mode),
			    MAINWIN_VIS_SCOPE_LINE);
	mainwin_menu_append(branch, _("Solid Scope"), MW(vis-scope-mode),
			    MAINWIN_VIS_SCOPE_SOLID);
	g_menu_append_submenu(menu, _("Scope Mode"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	mainwin_menu_append(branch, _("Normal"), MW(vis-vu-mode),
			    MAINWIN_VIS_VU_NORMAL);
	mainwin_menu_append(branch, _("Smooth"), MW(vis-vu-mode),
			    MAINWIN_VIS_VU_SMOOTH);
	g_menu_append_submenu(menu, _("WindowShade VU Mode"),
			      G_MENU_MODEL(branch));

	branch = g_menu_new();
	mainwin_menu_append(branch, _("Full (~50 fps)"), MW(vis-refresh),
			    MAINWIN_VIS_REFRESH_FULL);
	mainwin_menu_append(branch, _("Half (~25 fps)"), MW(vis-refresh),
			    MAINWIN_VIS_REFRESH_HALF);
	mainwin_menu_append(branch, _("Quarter (~13 fps)"), MW(vis-refresh),
			    MAINWIN_VIS_REFRESH_QUARTER);
	mainwin_menu_append(branch, _("Eighth (~6 fps)"), MW(vis-refresh),
			    MAINWIN_VIS_REFRESH_EIGHTH);
	g_menu_append_submenu(menu, _("Refresh Rate"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	mainwin_menu_append(branch, _("Slowest"), MW(vis-afalloff),
			    MAINWIN_VIS_AFALLOFF_SLOWEST);
	mainwin_menu_append(branch, _("Slow"), MW(vis-afalloff),
			    MAINWIN_VIS_AFALLOFF_SLOW);
	mainwin_menu_append(branch, _("Medium"), MW(vis-afalloff),
			    MAINWIN_VIS_AFALLOFF_MEDIUM);
	mainwin_menu_append(branch, _("Fast"), MW(vis-afalloff),
			    MAINWIN_VIS_AFALLOFF_FAST);
	mainwin_menu_append(branch, _("Fastest"), MW(vis-afalloff),
			    MAINWIN_VIS_AFALLOFF_FASTEST);
	g_menu_append_submenu(menu, _("Analyzer Falloff"),
			      G_MENU_MODEL(branch));

	branch = g_menu_new();
	mainwin_menu_append(branch, _("Slowest"), MW(vis-pfalloff),
			    MAINWIN_VIS_PFALLOFF_SLOWEST);
	mainwin_menu_append(branch, _("Slow"), MW(vis-pfalloff),
			    MAINWIN_VIS_PFALLOFF_SLOW);
	mainwin_menu_append(branch, _("Medium"), MW(vis-pfalloff),
			    MAINWIN_VIS_PFALLOFF_MEDIUM);
	mainwin_menu_append(branch, _("Fast"), MW(vis-pfalloff),
			    MAINWIN_VIS_PFALLOFF_FAST);
	mainwin_menu_append(branch, _("Fastest"), MW(vis-pfalloff),
			    MAINWIN_VIS_PFALLOFF_FASTEST);
	g_menu_append_submenu(menu, _("Peaks Falloff"), G_MENU_MODEL(branch));

	mainwin_menu_append(menu, _("Visualization plugins"),
			    MW(vis-plugins), -1);
	mainwin_vis_menu = menu;

	mainwin_menu_add_radio(MW(vis-mode), MAINWIN_MENU_VIS,
			       MAINWIN_VIS_ANALYZER);
	mainwin_menu_add_radio(MW(vis-analyzer-mode), MAINWIN_MENU_VIS,
			       MAINWIN_VIS_ANALYZER_NORMAL);
	mainwin_menu_add_radio(MW(vis-analyzer-type), MAINWIN_MENU_VIS,
			       MAINWIN_VIS_ANALYZER_LINES);
	mainwin_menu_add_toggle(MW(vis-analyzer-peaks), MAINWIN_MENU_VIS,
				MAINWIN_VIS_ANALYZER_PEAKS);
	mainwin_menu_add_radio(MW(vis-scope-mode), MAINWIN_MENU_VIS,
			       MAINWIN_VIS_SCOPE_DOT);
	mainwin_menu_add_radio(MW(vis-vu-mode), MAINWIN_MENU_VIS,
			       MAINWIN_VIS_VU_NORMAL);
	mainwin_menu_add_radio(MW(vis-refresh), MAINWIN_MENU_VIS,
			       MAINWIN_VIS_REFRESH_FULL);
	mainwin_menu_add_radio(MW(vis-afalloff), MAINWIN_MENU_VIS,
			       MAINWIN_VIS_AFALLOFF_SLOWEST);
	mainwin_menu_add_radio(MW(vis-pfalloff), MAINWIN_MENU_VIS,
			       MAINWIN_VIS_PFALLOFF_SLOWEST);
	mainwin_menu_add(MW(vis-plugins), MAINWIN_MENU_VIS,
			 MAINWIN_VIS_PLUGINS,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);

	menu = g_menu_new();
	mainwin_menu_append(menu, _("About XMMS"), MW(gen-about), -1);

	section = g_menu_new();
	mainwin_menu_append(section, _("Play File"), MW(gen-play-file), -1);
	mainwin_menu_append(section, _("Play Directory"),
			    MW(gen-play-directory), -1);
	mainwin_menu_append(section, _("Play Location"),
			    MW(gen-play-location), -1);
	mainwin_menu_append(section, _("View File Info"), MW(gen-file-info),
			    -1);
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));

	section = g_menu_new();
	mainwin_menu_append(section, _("Main Window"), MW(gen-show-main), -1);
	mainwin_menu_append(section, _("Playlist Editor"),
			    MW(gen-show-playlist), -1);
	mainwin_menu_append(section, _("Graphical EQ"), MW(gen-show-eq), -1);
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));

	g_menu_append_submenu(menu, _("Options"), G_MENU_MODEL(mainwin_options_menu));

	branch = g_menu_new();
	section = g_menu_new();
	mainwin_menu_append(section, _("Previous"), MW(gen-prev), -1);
	mainwin_menu_append(section, _("Play"), MW(gen-play), -1);
	mainwin_menu_append(section, _("Pause"), MW(gen-pause), -1);
	mainwin_menu_append(section, _("Stop"), MW(gen-stop), -1);
	mainwin_menu_append(section, _("Next"), MW(gen-next), -1);
	g_menu_append_section(branch, NULL, G_MENU_MODEL(section));
	section = g_menu_new();
	mainwin_menu_append(section, _("Back 5 Seconds"), MW(gen-back5), -1);
	mainwin_menu_append(section, _("Fwd 5 Seconds"), MW(gen-fwd5), -1);
	mainwin_menu_append(section, _("Start of List"), MW(gen-start), -1);
	mainwin_menu_append(section, _("10 Tracks Back"), MW(gen-back10), -1);
	mainwin_menu_append(section, _("10 Tracks Fwd"), MW(gen-fwd10), -1);
	g_menu_append_section(branch, NULL, G_MENU_MODEL(section));
	section = g_menu_new();
	mainwin_menu_append(section, _("Jump to Time"), MW(gen-jump-to-time),
			    -1);
	mainwin_menu_append(section, _("Jump to File"), MW(gen-jump-to-file),
			    -1);
	mainwin_menu_append(section, _("Clear Queue"), MW(gen-clear-queue),
			    -1);
	g_menu_append_section(branch, NULL, G_MENU_MODEL(section));
	g_menu_append_submenu(menu, _("Playback"), G_MENU_MODEL(branch));

	g_menu_append_submenu(menu, _("Visualization"),
			      G_MENU_MODEL(mainwin_vis_menu));

	section = g_menu_new();
	mainwin_menu_append(section, _("Exit"), MW(gen-exit), -1);
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
	mainwin_general_menu = menu;

	mainwin_menu_add(MW(gen-about), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_ABOUT,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-play-file), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_PLAYFILE,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-play-directory), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_PLAYDIRECTORY,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-play-location), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_PLAYLOCATION,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-file-info), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_FILEINFO,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add_toggle(MW(gen-show-main), MAINWIN_MENU_GENERAL,
				MAINWIN_GENERAL_SHOWMWIN);
	mainwin_menu_add_toggle(MW(gen-show-playlist), MAINWIN_MENU_GENERAL,
				MAINWIN_GENERAL_SHOWPLWIN);
	mainwin_menu_add_toggle(MW(gen-show-eq), MAINWIN_MENU_GENERAL,
				MAINWIN_GENERAL_SHOWEQWIN);
	mainwin_menu_add(MW(gen-prev), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_PREV,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-play), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_PLAY,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-pause), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_PAUSE,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-stop), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_STOP,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-next), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_NEXT,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-stopfade), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_STOPFADE,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-back5), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_BACK5SEC,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-fwd5), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_FWD5SEC,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-start), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_START,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-back10), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_BACK10,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-fwd10), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_FWD10,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-jump-to-time), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_JTT,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-jump-to-file), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_JTF,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-clear-queue), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_CQUEUE,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);
	mainwin_menu_add(MW(gen-exit), MAINWIN_MENU_GENERAL,
			 MAINWIN_GENERAL_EXIT,
			 G_CALLBACK(mainwin_menu_plain_cb), NULL, 0);

	util_menu_set_action_group("mw", G_ACTION_GROUP(mainwin_menu_action_group()));
}
