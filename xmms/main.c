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
#include "xmms.h"

#include <gdk/x11/gdkx.h>
#include <gdk/gdk.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/shape.h>
#include <getopt.h>
#include <signal.h>
#include <ctype.h>
#include <fcntl.h>
#ifdef HAVE_SCHED_H
# include <sched.h>
#elif defined HAVE_SYS_SCHED_H
# include <sys/sched.h>
#endif
#include "libxmms/configfile.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/util.h"
#include "libxmms/dirbrowser.h"
#include "outputplugin.h"
#include "xmms_mini.xpm"
#include "xmms_icon_32.xpm"
#include "xmms_icon_48.xpm"
#include "xmms_icon_64.xpm"
#include "xmms_icon_128.xpm"

#define RANDTABLE_SIZE 128

GtkWidget *mainwin, *mainwin_url_window = NULL, *mainwin_dir_browser = NULL;
GtkWidget *mainwin_jtt = NULL, *mainwin_jtf = NULL, *mainwin_qm = NULL;
GMenu *mainwin_options_menu, *mainwin_songname_menu, *mainwin_vis_menu;
GMenu *mainwin_general_menu;
/* The player's 1x composition surface and the GtkDrawingArea that paints
 * it at the skin scale. This replaces the GdkPixmap backing store, its
 * hand-scaled copy and gdk_window_set_back_pixmap(). */
cairo_surface_t *mainwin_bg = NULL;
static GtkWidget *mainwin_area = NULL;
/* Scale the DoubleSize toggle switches to when turned on: the startup
 * decision, or 2x when startup was 1x. */
static gint skin_scale_target = 2;
/* Set by read_config() when ~/.xmms/config did not exist; main()
 * finalizes the first-run window layout once the startup scale is
 * known. */
static gboolean xmms_first_run = FALSE;
/* Set by read_config() when the config carried a playlist_font_scale;
 * main() seeds the skin-scale-relative default only when it did not, so
 * an explicit value is never overwritten. */
static gboolean playlist_font_scale_from_config = FALSE;

gboolean mainwin_focus = FALSE;
gboolean setting_volume = FALSE;
gint mainwin_timeout_tag;

PButton *mainwin_menubtn, *mainwin_minimize, *mainwin_shade, *mainwin_close;
PButton *mainwin_rew, *mainwin_play, *mainwin_pause, *mainwin_stop, *mainwin_fwd,
	*mainwin_eject;
SButton *mainwin_srew, *mainwin_splay, *mainwin_spause, *mainwin_sstop,
	*mainwin_sfwd, *mainwin_seject, *mainwin_about;
TButton *mainwin_shuffle, *mainwin_repeat, *mainwin_eq, *mainwin_pl;
TextBox *mainwin_info, *mainwin_rate_text, *mainwin_freq_text, *mainwin_stime_min,
	*mainwin_stime_sec;
MenuRow *mainwin_menurow;
HSlider *mainwin_volume, *mainwin_balance, *mainwin_position, *mainwin_sposition = NULL;
MonoStereo *mainwin_monostereo;
PlayStatus *mainwin_playstatus;
Number *mainwin_minus_num, *mainwin_10min_num, *mainwin_min_num, *mainwin_10sec_num,
	*mainwin_sec_num;
Vis *mainwin_vis;
SVis *mainwin_svis;

GList *mainwin_wlist = NULL;
GList *disabled_iplugins = NULL;

GList *dock_window_list = NULL;

static int bitrate = 0, frequency = 0, numchannels = 0;

Config cfg;

static gboolean mainwin_force_redraw = FALSE;
static gchar *mainwin_title_text = NULL;
static gboolean mainwin_info_text_locked = FALSE;

/* For x11r5 session management */
static char **restart_argv;
static int restart_argc;

Vis *active_vis;
static gint balance;
gboolean pposition_broken = FALSE;
static pthread_mutex_t title_mutex = PTHREAD_MUTEX_INITIALIZER;

extern gchar *plugin_dir_list[];

enum
{
	VOLSET_STARTUP, VOLSET_UPDATE, VOLUME_ADJUSTED, VOLUME_SET
};

void read_volume(gint when);

void mainwin_options_menu_callback(gpointer cb_data, guint action, GtkWidget * w);
void mainwin_volume_motioncb(gint pos);
static void set_timer_mode_menu_cb(TimerMode mode);
static void mainwin_queue_manager_queue_refresh(GtkWidget * widget, gpointer userdata);

enum
{
	MAINWIN_OPT_PREFS, MAINWIN_OPT_SKIN, MAINWIN_OPT_RELOADSKIN,
	MAINWIN_OPT_REPEAT, MAINWIN_OPT_SHUFFLE, MAINWIN_OPT_NPA,
	MAINWIN_OPT_TELAPSED, MAINWIN_OPT_TREMAINING, MAINWIN_OPT_TDISPLAY,
	MAINWIN_OPT_ALWAYS, MAINWIN_OPT_STICKY, MAINWIN_OPT_WS, MAINWIN_OPT_PWS,
	MAINWIN_OPT_EQWS, MAINWIN_OPT_DOUBLESIZE, MAINWIN_OPT_EASY_MOVE
};

void mainwin_songname_menu_callback(gpointer cb_data, guint action, GtkWidget * w);

enum
{
	MAINWIN_SONGNAME_FILEINFO, MAINWIN_SONGNAME_JTF, MAINWIN_SONGNAME_JTT, MAINWIN_SONGNAME_SCROLL
};

void mainwin_vis_menu_callback(gpointer cb_data, guint action, GtkWidget * w);

enum
{
	MAINWIN_VIS_ANALYZER, MAINWIN_VIS_SCOPE, MAINWIN_VIS_OFF,
	MAINWIN_VIS_ANALYZER_NORMAL, MAINWIN_VIS_ANALYZER_FIRE, MAINWIN_VIS_ANALYZER_VLINES,
	MAINWIN_VIS_ANALYZER_LINES, MAINWIN_VIS_ANALYZER_BARS, MAINWIN_VIS_ANALYZER_PEAKS,
	MAINWIN_VIS_SCOPE_DOT, MAINWIN_VIS_SCOPE_LINE, MAINWIN_VIS_SCOPE_SOLID,
	MAINWIN_VIS_VU_NORMAL, MAINWIN_VIS_VU_SMOOTH,
	MAINWIN_VIS_REFRESH_FULL, MAINWIN_VIS_REFRESH_HALF, MAINWIN_VIS_REFRESH_QUARTER, MAINWIN_VIS_REFRESH_EIGHTH,
	MAINWIN_VIS_AFALLOFF_SLOWEST, MAINWIN_VIS_AFALLOFF_SLOW, MAINWIN_VIS_AFALLOFF_MEDIUM, MAINWIN_VIS_AFALLOFF_FAST, MAINWIN_VIS_AFALLOFF_FASTEST,
	MAINWIN_VIS_PFALLOFF_SLOWEST, MAINWIN_VIS_PFALLOFF_SLOW, MAINWIN_VIS_PFALLOFF_MEDIUM, MAINWIN_VIS_PFALLOFF_FAST, MAINWIN_VIS_PFALLOFF_FASTEST,
	MAINWIN_VIS_PLUGINS
};

enum
{
	MAINWIN_GENERAL_ABOUT, MAINWIN_GENERAL_PLAYFILE, MAINWIN_GENERAL_PLAYDIRECTORY,
	MAINWIN_GENERAL_PLAYLOCATION, MAINWIN_GENERAL_FILEINFO,
	MAINWIN_GENERAL_SHOWMWIN, MAINWIN_GENERAL_SHOWPLWIN,
	MAINWIN_GENERAL_SHOWEQWIN, MAINWIN_GENERAL_PREV, MAINWIN_GENERAL_PLAY,
	MAINWIN_GENERAL_PAUSE, MAINWIN_GENERAL_STOP, MAINWIN_GENERAL_NEXT,
	MAINWIN_GENERAL_STOPFADE, MAINWIN_GENERAL_BACK5SEC,
	MAINWIN_GENERAL_FWD5SEC, MAINWIN_GENERAL_START, MAINWIN_GENERAL_BACK10,
	MAINWIN_GENERAL_FWD10, MAINWIN_GENERAL_JTT, MAINWIN_GENERAL_JTF,
	MAINWIN_GENERAL_CQUEUE, MAINWIN_GENERAL_EXIT
};

void mainwin_general_menu_callback(gpointer cb_data, guint action, GtkWidget * w);
/* --- GTK4 menu machinery (xmms-gtk4-nt4) ------------------------------
 *
 * GtkItemFactory and its entry tables are gone. Each menu is a GMenu
 * model whose items are GSimpleActions in one group, "mw",
 * util_menu_popup() installs on the window the menu is popped on, so
 * the models resolve their action names through that window's widget
 * hierarchy - the popover may sit on the playlist or the equalizer,
 * not only on the player. Three shapes replace the three ItemFactory
 * item types:
 *
 *   plain item   no state; activation dispatches the item's enum.
 *   <ToggleItem> a stateful boolean action. GTK2's GtkCheckMenuItem had
 *                already flipped ->active by the time its callback read
 *                the item, so the handler flips the state first and
 *                dispatches second.
 *   <RadioItem>  one stateful int32 action per group, its state the
 *                selected item's enum; every item of the group carries
 *                its enum as the target, which is what makes
 *                GtkPopoverMenu draw the radio dot (GtkActionHelper:
 *                state plus target = radio, boolean state without
 *                target = check).
 *
 * The four enums and the four mainwin_*_menu_callback() switches are
 * unchanged; only how the state is read and written moved. */

enum
{
	MAINWIN_MENU_OPTIONS, MAINWIN_MENU_SONGNAME, MAINWIN_MENU_VIS,
	MAINWIN_MENU_GENERAL
};

/* Dispatch data of a plain or toggle item: (menu << 16) | item; the
 * four enums all fit below 16 bits. */
#define MAINWIN_MENU_ITEM(menu, item) \
	GUINT_TO_POINTER((((guint) (menu)) << 16) | (guint) (item))
#define MAINWIN_MENU_OF(data) ((guint) GPOINTER_TO_UINT(data) >> 16)
#define MAINWIN_ITEM_OF(data) ((guint) GPOINTER_TO_UINT(data) & 0xffff)
/* Menu items address their action with the group prefix; the state
 * helpers below take the bare name, so callers read like the old menu
 * paths did. */
#define MW(name) "mw." #name

static GSimpleActionGroup *mainwin_menu_actions = NULL;

static void mainwin_menu_dispatch(guint menu, guint item)
{
	switch (menu)
	{
		case MAINWIN_MENU_OPTIONS:
			mainwin_options_menu_callback(NULL, item, NULL);
			break;
		case MAINWIN_MENU_SONGNAME:
			mainwin_songname_menu_callback(NULL, item, NULL);
			break;
		case MAINWIN_MENU_VIS:
			mainwin_vis_menu_callback(NULL, item, NULL);
			break;
		case MAINWIN_MENU_GENERAL:
			mainwin_general_menu_callback(NULL, item, NULL);
			break;
	}
}

static void mainwin_menu_plain_cb(GSimpleAction * action, GVariant * parameter,
				  gpointer data)
{
	mainwin_menu_dispatch(MAINWIN_MENU_OF(data), MAINWIN_ITEM_OF(data));
}

static void mainwin_menu_toggle_cb(GSimpleAction * action, GVariant * parameter,
				   gpointer data)
{
	GVariant *state;
	gboolean on = TRUE;

	state = g_action_get_state(G_ACTION(action));
	if (state)
	{
		on = !g_variant_get_boolean(state);
		g_variant_unref(state);
	}
	/* The old callback read the check item after GtkCheckMenuItem
	 * had flipped it, so flip first and dispatch second. */
	g_simple_action_set_state(action, g_variant_new_boolean(on));
	mainwin_menu_dispatch(MAINWIN_MENU_OF(data), MAINWIN_ITEM_OF(data));
}

static void mainwin_menu_radio_cb(GSimpleAction * action, GVariant * parameter,
				  gpointer data)
{
	if (!parameter)
		return;
	/* The parameter is the activated item's enum, which is also the
	 * group's new state: the indicator and the callback read the
	 * same value, as the check item did in GTK2. */
	g_simple_action_set_state(action,
				  g_variant_new_int32(g_variant_get_int32(parameter)));
	mainwin_menu_dispatch(MAINWIN_MENU_OF(data),
			      (guint) g_variant_get_int32(parameter));
}

static GAction *mainwin_menu_action(const gchar * name)
{
	GAction *action;

	if (!mainwin_menu_actions)
		return NULL;
	/* The group holds plain names: util_menu_popup() inserts it with
	 * the "mw" prefix, and the action muxer strips that prefix off
	 * the items' "mw.*" ids before the lookup. Registering the full
	 * id instead made every lookup - and every menu click - miss. */
	action = g_action_map_lookup_action(G_ACTION_MAP(mainwin_menu_actions),
					    name);
	return action;
}

static gboolean mainwin_menu_get_checked(const gchar * name)
{
	GAction *action = mainwin_menu_action(name);
	GVariant *state;
	gboolean on = FALSE;

	if (!action || !G_IS_SIMPLE_ACTION(action))
		return FALSE;
	state = g_action_get_state(action);
	if (state && g_variant_is_of_type(state, G_VARIANT_TYPE_BOOLEAN))
		on = g_variant_get_boolean(state);
	g_clear_pointer(&state, g_variant_unref);
	return on;
}

void mainwin_menu_set_checked(const gchar * name, gboolean checked)
{
	GAction *action = mainwin_menu_action(name);

	/* g_simple_action_set_state() only stores the value: no
	 * "activate", so no callback runs - the GTK2 code relied on the
	 * same property of gtk_check_menu_item_set_active() when it
	 * re-set an item its own callback had just handled. */
	if (action && G_IS_SIMPLE_ACTION(action))
		g_simple_action_set_state(G_SIMPLE_ACTION(action),
					  g_variant_new_boolean(checked));
}

static void mainwin_menu_set_radio(const gchar * name, gint value)
{
	GAction *action = mainwin_menu_action(name);

	if (action && G_IS_SIMPLE_ACTION(action))
		g_simple_action_set_state(G_SIMPLE_ACTION(action),
					  g_variant_new_int32(value));
}

static gint mainwin_menu_get_radio(const gchar * name)
{
	GAction *action = mainwin_menu_action(name);
	GVariant *state;
	gint value = -1;

	if (!action || !G_IS_SIMPLE_ACTION(action))
		return -1;
	state = g_action_get_state(action);
	if (state && g_variant_is_of_type(state, G_VARIANT_TYPE_INT32))
		value = g_variant_get_int32(state);
	g_clear_pointer(&state, g_variant_unref);
	return value;
}

/* gtk_check_menu_item_set_active() ran the item's callback whenever the
 * state really changed, and that is how every setter below reached its
 * handler - including the CHECK_SET() rows that initialized the menus
 * from the config at startup. mainwin_menu_set_checked() is silent
 * (setting a state never activates), so these two dispatch on a change,
 * which keeps the startup side effects and the double-click paths
 * exactly where GTK2 left them. The starting states are the ones
 * build_menus() creates, i.e. the old ItemFactory defaults: unchecked
 * toggles and Time Elapsed. */
static void mainwin_menu_sync(const gchar * name, guint menu, guint item,
			      gboolean checked)
{
	gboolean was = mainwin_menu_get_checked(name);

	mainwin_menu_set_checked(name, checked);
	if (was != checked)
		mainwin_menu_dispatch(menu, item);
}

static void mainwin_menu_sync_radio(const gchar * name, guint menu, gint value)
{
	gint was = mainwin_menu_get_radio(name);

	mainwin_menu_set_radio(name, value);
	if (was != value)
		mainwin_menu_dispatch(menu, (guint) value);
}

/* gtk_widget_destroyed() is gone; GtkWidget::destroy survives, so this
 * is its body: clear a static widget pointer when the widget dies. */
static void mainwin_widget_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

/* target >= 0 marks a radio item: its enum is the action's target. */
static void mainwin_menu_append(GMenu * menu, const gchar * label,
				const gchar * action, gint target)
{
	GMenuItem *item = g_menu_item_new(label, action);

	if (target >= 0)
		g_menu_item_set_attribute_value(item, "target",
						g_variant_new_int32(target));
	g_menu_append_item(menu, item);
	g_object_unref(item);
}

static void mainwin_menu_add(const gchar * name, guint menu, guint item,
			     GCallback activate, const GVariantType * state_type,
			     gint initial)
{
	GSimpleAction *action;

	/* Call sites pass MW(...) ("mw.*"), but the group is inserted
	 * with the "mw" prefix, so the muxer strips it off the item ids
	 * and looks up the plain name - see mainwin_menu_action(). */
	if (!strncmp(name, "mw.", 3))
		name += 3;

	if (state_type)
	{
		/* g_simple_action_new_stateful() takes (name,
		 * parameter_type, state): the state seed defines the
		 * state's type, and an int32 seed on a boolean action
		 * poisons every later set_state() - GLib keeps the int32
		 * and get_checked() reads FALSE forever, which made the
		 * startup sync dispatch DoubleSize with FALSE and undo the
		 * autoscaled start. Check items activate with no parameter;
		 * radios take the selected item's enum as theirs. */
		GVariant *seed;
		const GVariantType *parameter_type = NULL;

		if (g_variant_type_equal(state_type, G_VARIANT_TYPE_BOOLEAN))
			seed = g_variant_new_boolean(initial != 0);
		else
		{
			parameter_type = G_VARIANT_TYPE_INT32;
			seed = g_variant_new_int32(initial);
		}
		action = g_simple_action_new_stateful(name, parameter_type,
						      seed);
	}
	else
		action = g_simple_action_new(name, NULL);
	g_signal_connect(action, "activate", activate,
			 MAINWIN_MENU_ITEM(menu, item));
	g_action_map_add_action(G_ACTION_MAP(mainwin_menu_actions),
				G_ACTION(action));
	g_object_unref(action);
}

static void mainwin_menu_add_toggle(const gchar * name, guint menu, guint item)
{
	mainwin_menu_add(name, menu, item,
			 G_CALLBACK(mainwin_menu_toggle_cb),
			 G_VARIANT_TYPE_BOOLEAN, FALSE);
}

/* A radio group shares one action; MAINWIN_MENU_ITEM() carries the menu
 * only, the item enum arrives with the activation's target. */
static void mainwin_menu_add_radio(const gchar * name, guint menu, gint initial)
{
	mainwin_menu_add(name, menu, 0,
			 G_CALLBACK(mainwin_menu_radio_cb),
			 G_VARIANT_TYPE_INT32, initial);
}

static void mainwin_build_menus(void)
{
	GMenu *menu, *section, *branch;

	mainwin_menu_actions = g_simple_action_group_new();

	/* Options: prefs/skin/reload, playback toggles, the time
	 * radios, the window toggles - separated as the entry table's
	 * "<Separator>" rows were. */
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

	/* Song name (right-click on the title box) */
	menu = g_menu_new();
	mainwin_menu_append(menu, _("File Info"), MW(song-file-info), -1);
	mainwin_menu_append(menu, _("Jump To File"), MW(song-jump-to-file), -1);
	mainwin_menu_append(menu, _("Jump To Time"), MW(song-jump-to-time), -1);
	mainwin_menu_append(menu, _("Autoscroll Song Name"),
			    MW(song-autoscroll), -1);
	mainwin_songname_menu = menu;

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

	/* Visualization: every "<Branch>" becomes a labelled submenu,
	 * every "<RadioItem>" group one stateful action. */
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

	/* General: the toplevel menu, with Options and Visualization
	 * attached as the two "<Item>" entries whose submenu the old
	 * code set after creation. */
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

	/* The models address the group by name, so the group has to be
	 * reachable from wherever util_menu_popup() parents the
	 * popover; it installs it on that window on every pop. */
	util_menu_set_action_group("mw", G_ACTION_GROUP(mainwin_menu_actions));
}

/* --- Menu accelerators -------------------------------------------------
 * GTK2 kept every menu accelerator in one GtkAccelGroup that was
 * attached to the player window (gtk_window_add_accel_group), so the
 * menu keys worked whenever the player had focus. GTK4 has no accel
 * groups: a GtkShortcutController on the window does the same job, one
 * shortcut per old entry-table accelerator. Plain and toggle items are
 * activated by name - that flips the state and dispatches, exactly like
 * a click; radio items carry their enum as the activation's target.
 *
 * <Control>E is registered twice, as the entry table listed it for Time
 * Elapsed and for Easy Move; both are kept in table order. */

typedef struct
{
	const gchar *accel;
	const gchar *action;
	gint target;		/* >= 0: radio item activated with it */
} MainwinAccel;

static const MainwinAccel mainwin_accelerators[] =
{
	{ "<Control>P", MW(opt-prefs), -1 },
	{ "<Alt>S", MW(opt-skin), -1 },
	{ "F5", MW(opt-reload-skin), -1 },
	{ "R", MW(opt-repeat), -1 },
	{ "S", MW(opt-shuffle), -1 },
	{ "<Control>N", MW(opt-npa), -1 },
	{ "<Control>E", MW(opt-timer), MAINWIN_OPT_TELAPSED },
	{ "<Control>R", MW(opt-timer), MAINWIN_OPT_TREMAINING },
	{ "<Shift><Control>L", MW(opt-timer-display), -1 },
	{ "<Control>A", MW(opt-always-on-top), -1 },
	{ "<Control>S", MW(opt-sticky), -1 },
	{ "<Control>W", MW(opt-main-shade), -1 },
	{ "<Control><Shift>W", MW(opt-playlist-shade), -1 },
	{ "<Control><Alt>W", MW(opt-eq-shade), -1 },
	{ "<Control>D", MW(opt-double-size), -1 },
	{ "<Control>E", MW(opt-easy-move), -1 },
	{ "J", MW(song-jump-to-file), -1 },
	{ "<Control>J", MW(song-jump-to-time), -1 },
	{ "<Control>V", MW(vis-plugins), -1 },
	{ "L", MW(gen-play-file), -1 },
	{ "<Shift>L", MW(gen-play-directory), -1 },
	{ "<Control>L", MW(gen-play-location), -1 },
	{ "<Control>3", MW(gen-file-info), -1 },
	{ "<Alt>W", MW(gen-show-main), -1 },
	{ "<Alt>E", MW(gen-show-playlist), -1 },
	{ "<Alt>G", MW(gen-show-eq), -1 },
	{ "Z", MW(gen-prev), -1 },
	{ "X", MW(gen-play), -1 },
	{ "C", MW(gen-pause), -1 },
	{ "V", MW(gen-stop), -1 },
	{ "B", MW(gen-next), -1 },
	{ "<Control>Z", MW(gen-start), -1 },
	{ "<Control>J", MW(gen-jump-to-time), -1 },
	{ "J", MW(gen-jump-to-file), -1 },
	{ "<Shift>Q", MW(gen-clear-queue), -1 },
	{ "<Control>Q", MW(gen-exit), -1 }
};

static gboolean mainwin_accelerator_cb(GtkWidget * widget, GVariant * args,
				       gpointer data)
{
	const MainwinAccel *accel = data;
	const gchar *name = accel->action;

	if (!mainwin_menu_actions)
		return TRUE;
	/* The table carries MW(...) ids; the group holds plain names. */
	if (!strncmp(name, "mw.", 3))
		name += 3;
	g_action_group_activate_action(G_ACTION_GROUP(mainwin_menu_actions),
				       name,
				       accel->target >= 0 ?
				       g_variant_new_int32(accel->target) :
				       NULL);
	return TRUE;
}

static void mainwin_install_accelerators(void)
{
	GtkEventController *controller;
	GtkShortcutController *shortcuts;
	guint i;

	controller = gtk_shortcut_controller_new();
	shortcuts = GTK_SHORTCUT_CONTROLLER(controller);
	gtk_shortcut_controller_set_scope(shortcuts, GTK_SHORTCUT_SCOPE_MANAGED);
	for (i = 0; i < G_N_ELEMENTS(mainwin_accelerators); i++)
	{
		guint key;
		GdkModifierType mods;

		if (!gtk_accelerator_parse(mainwin_accelerators[i].accel,
					    &key, &mods))
			continue;
		/* gtk_shortcut_new() and add_shortcut() both consume
		 * their arguments (transfer full). */
		gtk_shortcut_controller_add_shortcut(shortcuts,
						     gtk_shortcut_new(
							     gtk_keyval_trigger_new(key, mods),
							     gtk_callback_action_new(mainwin_accelerator_cb,
											(gpointer) &mainwin_accelerators[i],
											NULL)));
	}
	gtk_widget_add_controller(mainwin, GTK_EVENT_CONTROLLER(controller));
}


static void make_xmms_dir(void)
{
	gchar *filename;

	filename = g_strconcat(g_get_home_dir(), "/.xmms", NULL);
	mkdir(filename, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
	g_free(filename);
	filename = g_strconcat(g_get_home_dir(), "/.xmms/Skins", NULL);
	mkdir(filename, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
	g_free(filename);
	filename = g_strconcat(g_get_home_dir(), "/.xmms/Plugins", NULL);
	mkdir(filename, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
	g_free(filename);
}

/* First run: ~/.xmms/config does not exist yet, so create it right
 * away with the seeded skin-scale keys. make_xmms_dir() must run first
 * because read_config() executes before main() creates ~/.xmms.
 * save_config() fills in the remaining keys on exit. */
static void write_first_run_config(const gchar *filename)
{
	ConfigFile *cfgfile;

	make_xmms_dir();
	cfgfile = xmms_cfg_new();
	xmms_cfg_write_boolean(cfgfile, "xmms", "doublesize",
			       cfg.doublesize != 0);
	xmms_cfg_write_boolean(cfgfile, "xmms", "skin_autoscale",
			       cfg.skin_autoscale);
	xmms_cfg_write_float(cfgfile, "xmms", "skin_scale", cfg.skin_scale);
	xmms_cfg_write_file(cfgfile, filename);
	xmms_cfg_free(cfgfile);
}

static void read_config(void)
{
	ConfigFile *cfgfile;
	gchar *filename;
	gint i, length;
	gboolean doublesize_flag = FALSE;

	memset(&cfg, 0, sizeof (Config));
	cfg.autoscroll = TRUE;
	cfg.player_x = 20;
	cfg.player_y = 20;
	cfg.always_on_top = FALSE;
	cfg.sticky = FALSE;
	cfg.always_show_cb = TRUE;
	cfg.convert_underscore = TRUE;
	cfg.convert_twenty = TRUE;
	cfg.show_numbers_in_pl = TRUE;
	cfg.snap_windows = TRUE;
	cfg.save_window_position = TRUE;
	cfg.dim_titlebar = TRUE;
	cfg.get_info_on_load = FALSE;
	cfg.get_info_on_demand = TRUE;
	cfg.eq_doublesize_linked = TRUE;
	cfg.skin_autoscale = TRUE;
	cfg.skin_scale = 0;
	cfg.player_visible = TRUE;
	cfg.no_playlist_advance = FALSE;
	cfg.smooth_title_scroll = TRUE;
	cfg.random_skin_on_play = FALSE;
	cfg.mainwin_use_xfont = FALSE;
	cfg.use_pl_metadata = TRUE;

	cfg.playlist_x = 295;
	cfg.playlist_y = 20;
	cfg.playlist_width = 300;
	cfg.playlist_height = 232;
	cfg.playlist_transparent = FALSE;

	cfg.filesel_path = NULL;
	cfg.playlist_path = NULL;

	cfg.equalizer_x = 20;
	cfg.equalizer_y = 136;

	cfg.snap_distance = 10;
	cfg.pause_between_songs_time = 2;

	cfg.vis_type = VIS_ANALYZER;
	cfg.analyzer_mode = ANALYZER_NORMAL;
	cfg.analyzer_type = ANALYZER_BARS;
	cfg.analyzer_peaks = TRUE;
	cfg.scope_mode = SCOPE_DOT;
	cfg.vu_mode = VU_SMOOTH;
	cfg.vis_refresh = REFRESH_FULL;
	cfg.analyzer_falloff = FALLOFF_FAST;
	cfg.peaks_falloff = FALLOFF_SLOW;
	cfg.disabled_iplugins = NULL;
	cfg.enabled_gplugins = NULL;
	cfg.mouse_change = 8;
	cfg.playlist_font_scale = XMMS_DEFAULT_PLAYLIST_FONT_SCALE;
	playlist_font_scale_from_config = FALSE;

	cfg.gentitle_format = NULL;

	filename = g_strconcat(g_get_home_dir(), "/.xmms/config", NULL);
	cfgfile = xmms_cfg_open_file(filename);
	if (cfgfile)
	{
		xmms_cfg_read_boolean(cfgfile, "xmms", "allow_multiple_instances", &cfg.allow_multiple_instances);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_realtime", &cfg.use_realtime);
		xmms_cfg_read_boolean(cfgfile, "xmms", "always_show_cb", &cfg.always_show_cb);
		xmms_cfg_read_boolean(cfgfile, "xmms", "convert_underscore", &cfg.convert_underscore);
		xmms_cfg_read_boolean(cfgfile, "xmms", "convert_%20", &cfg.convert_twenty);
		xmms_cfg_read_boolean(cfgfile, "xmms", "show_numbers_in_pl", &cfg.show_numbers_in_pl);
		xmms_cfg_read_boolean(cfgfile, "xmms", "snap_windows", &cfg.snap_windows);
		xmms_cfg_read_boolean(cfgfile, "xmms", "save_window_positions", &cfg.save_window_position);
		xmms_cfg_read_boolean(cfgfile, "xmms", "dim_titlebar", &cfg.dim_titlebar);
		xmms_cfg_read_boolean(cfgfile, "xmms", "get_info_on_load", &cfg.get_info_on_load);
		xmms_cfg_read_boolean(cfgfile, "xmms", "get_info_on_demand", &cfg.get_info_on_demand);
		xmms_cfg_read_boolean(cfgfile, "xmms", "eq_doublesize_linked", &cfg.eq_doublesize_linked);
		xmms_cfg_read_boolean(cfgfile, "xmms", "no_playlist_advance", &cfg.no_playlist_advance);
		xmms_cfg_read_boolean(cfgfile, "xmms", "sort_jump_to_file", &cfg.sort_jump_to_file);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_pl_metadata", &cfg.use_pl_metadata);
		xmms_cfg_read_boolean(cfgfile, "xmms", "smooth_title_scroll", &cfg.smooth_title_scroll);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_backslash_as_dir_delimiter", &cfg.use_backslash_as_dir_delimiter);
		xmms_cfg_read_int(cfgfile, "xmms", "player_x", &cfg.player_x);
		xmms_cfg_read_int(cfgfile, "xmms", "player_y", &cfg.player_y);
		xmms_cfg_read_boolean(cfgfile, "xmms", "player_shaded", &cfg.player_shaded);
		xmms_cfg_read_boolean(cfgfile, "xmms", "player_visible", &cfg.player_visible);
		xmms_cfg_read_boolean(cfgfile, "xmms", "shuffle", &cfg.shuffle);
		xmms_cfg_read_boolean(cfgfile, "xmms", "repeat", &cfg.repeat);
		xmms_cfg_read_boolean(cfgfile, "xmms", "doublesize", &doublesize_flag);
		cfg.doublesize = doublesize_flag;
		xmms_cfg_read_boolean(cfgfile, "xmms", "skin_autoscale", &cfg.skin_autoscale);
		xmms_cfg_read_float(cfgfile, "xmms", "skin_scale", &cfg.skin_scale);
		xmms_cfg_read_boolean(cfgfile, "xmms", "autoscroll_songname", &cfg.autoscroll);
		xmms_cfg_read_int(cfgfile, "xmms", "timer_mode", &cfg.timer_mode);
		xmms_cfg_read_boolean(cfgfile, "xmms", "timer_minutes_only", &cfg.timer_minutes_only);
		xmms_cfg_read_int(cfgfile, "xmms", "vis_type", &cfg.vis_type);
		xmms_cfg_read_int(cfgfile, "xmms", "analyzer_mode", &cfg.analyzer_mode);
		xmms_cfg_read_int(cfgfile, "xmms", "analyzer_type", &cfg.analyzer_type);
		xmms_cfg_read_boolean(cfgfile, "xmms", "analyzer_peaks", &cfg.analyzer_peaks);
		xmms_cfg_read_int(cfgfile, "xmms", "scope_mode", &cfg.scope_mode);
		xmms_cfg_read_int(cfgfile, "xmms", "vu_mode", &cfg.vu_mode);
		xmms_cfg_read_int(cfgfile, "xmms", "vis_refresh_rate", &cfg.vis_refresh);
		xmms_cfg_read_int(cfgfile, "xmms", "analyzer_falloff", &cfg.analyzer_falloff);
		xmms_cfg_read_int(cfgfile, "xmms", "peaks_falloff", &cfg.peaks_falloff);
		xmms_cfg_read_int(cfgfile, "xmms", "playlist_x", &cfg.playlist_x);
		xmms_cfg_read_int(cfgfile, "xmms", "playlist_y", &cfg.playlist_y);
		xmms_cfg_read_int(cfgfile, "xmms", "playlist_width", &cfg.playlist_width);
		xmms_cfg_read_int(cfgfile, "xmms", "playlist_height", &cfg.playlist_height);
		xmms_cfg_read_boolean(cfgfile, "xmms", "playlist_shaded", &cfg.playlist_shaded);
		xmms_cfg_read_boolean(cfgfile, "xmms", "playlist_visible", &cfg.playlist_visible);
		xmms_cfg_read_boolean(cfgfile, "xmms", "playlist_transparent", &cfg.playlist_transparent);
		xmms_cfg_read_string(cfgfile, "xmms", "playlist_font", &cfg.playlist_font);
		playlist_font_scale_from_config =
			xmms_cfg_read_int(cfgfile, "xmms", "playlist_font_scale",
					  &cfg.playlist_font_scale);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_fontsets", &cfg.use_fontsets);
		xmms_cfg_read_boolean(cfgfile, "xmms", "mainwin_use_xfont", &cfg.mainwin_use_xfont);
		xmms_cfg_read_string(cfgfile, "xmms", "mainwin_font", &cfg.mainwin_font);
		xmms_cfg_read_int(cfgfile, "xmms", "playlist_position", &cfg.playlist_position);
		xmms_cfg_read_int(cfgfile, "xmms", "equalizer_x", &cfg.equalizer_x);
		xmms_cfg_read_int(cfgfile, "xmms", "equalizer_y", &cfg.equalizer_y);
		xmms_cfg_read_int(cfgfile, "xmms", "snap_distance", &cfg.snap_distance);
		xmms_cfg_read_boolean(cfgfile, "xmms", "equalizer_visible", &cfg.equalizer_visible);
		xmms_cfg_read_boolean(cfgfile, "xmms", "equalizer_active", &cfg.equalizer_active);
		xmms_cfg_read_boolean(cfgfile, "xmms", "equalizer_shaded", &cfg.equalizer_shaded);
		xmms_cfg_read_boolean(cfgfile, "xmms", "equalizer_autoload", &cfg.equalizer_autoload);
		xmms_cfg_read_boolean(cfgfile, "xmms", "easy_move", &cfg.easy_move);
		xmms_cfg_read_float(cfgfile, "xmms", "equalizer_preamp", &cfg.equalizer_preamp);
		for (i = 0; i < 10; i++)
		{
			gchar eqtext[18];

			sprintf(eqtext, "equalizer_band%d", i);
			xmms_cfg_read_float(cfgfile, "xmms", eqtext, &cfg.equalizer_bands[i]);
		}
		xmms_cfg_read_string(cfgfile, "xmms", "eqpreset_default_file", &cfg.eqpreset_default_file);
		xmms_cfg_read_string(cfgfile, "xmms", "eqpreset_extension", &cfg.eqpreset_extension);
		xmms_cfg_read_string(cfgfile, "xmms", "skin", &cfg.skin);
		xmms_cfg_read_string(cfgfile, "xmms", "output_plugin", &cfg.outputplugin);
		xmms_cfg_read_string(cfgfile, "xmms", "enabled_gplugins", &cfg.enabled_gplugins);
		xmms_cfg_read_string(cfgfile, "xmms", "enabled_vplugins", &cfg.enabled_vplugins);
		xmms_cfg_read_string(cfgfile, "xmms", "enabled_eplugins", &cfg.enabled_eplugins);
		xmms_cfg_read_string(cfgfile, "xmms", "filesel_path", &cfg.filesel_path);
		xmms_cfg_read_string(cfgfile, "xmms", "playlist_path", &cfg.playlist_path);
		xmms_cfg_read_string(cfgfile, "xmms", "disabled_iplugins", &cfg.disabled_iplugins);
		xmms_cfg_read_boolean(cfgfile, "xmms", "use_eplugins", &cfg.use_eplugins);
		xmms_cfg_read_boolean(cfgfile, "xmms", "always_on_top", &cfg.always_on_top);
		xmms_cfg_read_boolean(cfgfile, "xmms", "sticky", &cfg.sticky);
		xmms_cfg_read_boolean(cfgfile, "xmms", "random_skin_on_play", &cfg.random_skin_on_play);
		xmms_cfg_read_boolean(cfgfile, "xmms", "pause_between_songs", &cfg.pause_between_songs);
		xmms_cfg_read_int(cfgfile, "xmms", "pause_between_songs_time", &cfg.pause_between_songs_time);
		xmms_cfg_read_int(cfgfile, "xmms", "mouse_wheel_change", &cfg.mouse_change);
		xmms_cfg_read_boolean(cfgfile, "xmms", "show_wm_decorations", &cfg.show_wm_decorations);
		if (xmms_cfg_read_int(cfgfile, "xmms", "url_history_length", &length))
		{
			for(i = 1; i <= length; i++)
			{
				gchar str[19], *temp;

				sprintf(str, "url_history%d", i);
				if (xmms_cfg_read_string(cfgfile, "xmms", str, &temp))
					cfg.url_history = g_list_append(cfg.url_history, temp);
			}
		}
		xmms_cfg_read_string(cfgfile, "xmms", "generic_title_format", &cfg.gentitle_format);

		xmms_cfg_free(cfgfile);
	}
	else
	{
		/* First run: seed the skin-scale defaults and create the
		 * config file immediately, so the first write already
		 * pins DoubleSize on every display (skin_scale=1.5
		 * rounds up to 2x). Existing configs are never touched
		 * here; save_config() adds the remaining keys on exit. */
		cfg.doublesize = 1;
		cfg.skin_autoscale = TRUE;
		cfg.skin_scale = XMMS_DEFAULT_SKIN_SCALE;
		/* Classic first-run arrangement: equalizer docked to the
		 * right of the player, the playlist spanning their
		 * combined width below. The offsets are 1x-relative to
		 * the player; first_run_layout() centers the group once
		 * the startup scale is known. */
		cfg.equalizer_visible = TRUE;
		cfg.playlist_visible = TRUE;
		cfg.playlist_width = XMMS_FIRST_RUN_PLAYLIST_WIDTH;
		xmms_first_run = TRUE;
		write_first_run_config(filename);
	}

	if (cfg.playlist_font && strlen(cfg.playlist_font) == 0)
	{
		g_free(cfg.playlist_font);
		cfg.playlist_font = NULL;
	}
	if (cfg.mainwin_font && strlen(cfg.mainwin_font) == 0)
	{
		g_free(cfg.mainwin_font);
		cfg.mainwin_font = NULL;
	}
	if (cfg.playlist_font == NULL ||
	    !strcmp(cfg.playlist_font, XMMS_LEGACY_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_FIXED_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_PROPORTIONAL_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_SEMICONDENSED_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_LATIN1_PLAYLIST_FONT) ||
	    !strcmp(cfg.playlist_font, XMMS_INTERIM_CLASSIC_FONT))
	{
		g_free(cfg.playlist_font);
		cfg.playlist_font = g_strdup(XMMS_DEFAULT_PLAYLIST_FONT);
		/* 90 shipped as the default scale with the interim font;
		 * move it to the native-size default along with the font. */
		if (cfg.playlist_font_scale == XMMS_INTERIM_PLAYLIST_FONT_SCALE)
			cfg.playlist_font_scale = XMMS_DEFAULT_PLAYLIST_FONT_SCALE;
	}
	cfg.playlist_font_scale = CLAMP(cfg.playlist_font_scale,
					XMMS_MIN_PLAYLIST_FONT_SCALE,
					XMMS_MAX_PLAYLIST_FONT_SCALE);
	if (cfg.mainwin_font == NULL ||
	    !strcmp(cfg.mainwin_font, XMMS_LEGACY_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_FIXED_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_PROPORTIONAL_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_LATIN1_MAINWIN_FONT) ||
	    !strcmp(cfg.mainwin_font, XMMS_INTERIM_CLASSIC_FONT))
	{
		g_free(cfg.mainwin_font);
		cfg.mainwin_font = g_strdup(XMMS_DEFAULT_MAINWIN_FONT);
	}
	if (cfg.gentitle_format == NULL)
		cfg.gentitle_format = g_strdup("%p - %t");
	/* Migrate the old automatic OSS default when this system has no OSS device. */
	if (output_plugin_is_unavailable_oss(cfg.outputplugin))
	{
		gchar *alsa_plugin = output_plugin_find_alsa(plugin_dir_list[0]);

		if (alsa_plugin)
		{
			g_free(cfg.outputplugin);
			cfg.outputplugin = alsa_plugin;
		}
	}
	if (cfg.outputplugin == NULL)
		cfg.outputplugin = output_plugin_find_alsa(plugin_dir_list[0]);
	if (cfg.outputplugin == NULL)
	{
#ifdef HAVE_OSS
		cfg.outputplugin = g_strdup_printf("%s/%s/libOSS.so", PLUGIN_DIR, plugin_dir_list[0]);
#elif defined(sun)
		cfg.outputplugin = g_strdup_printf("%s/%s/libSolaris.so", PLUGIN_DIR, plugin_dir_list[0]);
#else
		/*
		 * FIXME: This implisitly means the output plugin that is first
		 * in the alphabet will be used (usually the disk writer plugin)
		 */
		cfg.outputplugin = g_strdup("");
#endif
	}
	if (cfg.eqpreset_default_file == NULL)
		cfg.eqpreset_default_file = g_strdup("dir_default.preset");
	if (cfg.eqpreset_extension == NULL)
		cfg.eqpreset_extension = g_strdup("preset");

	g_free(filename);
}

void save_config(void)
{
	GList *d_iplist, *node;
	gchar *temp;
	gchar *filename, *str;
	gint i;
	ConfigFile *cfgfile;

	if (cfg.disabled_iplugins)
		g_free(cfg.disabled_iplugins);
	if (disabled_iplugins && (g_list_length(disabled_iplugins) > 0))
	{
		d_iplist = disabled_iplugins;
		cfg.disabled_iplugins = g_strdup(g_basename(((InputPlugin *) d_iplist->data)->filename));
		d_iplist = d_iplist->next;
		while (d_iplist != NULL)
		{
			temp = cfg.disabled_iplugins;
			cfg.disabled_iplugins = g_strconcat(temp, ",", g_basename(((InputPlugin *) d_iplist->data)->filename), NULL);
			g_free(temp);
			d_iplist = d_iplist->next;
		}
	}
	else
		cfg.disabled_iplugins = g_strdup("");
	filename = g_strconcat(g_get_home_dir(), "/.xmms/config", NULL);
	cfgfile = xmms_cfg_open_file(filename);
	if (!cfgfile)
		cfgfile = xmms_cfg_new();
	xmms_cfg_write_boolean(cfgfile, "xmms", "allow_multiple_instances", cfg.allow_multiple_instances);
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_realtime", cfg.use_realtime);
	xmms_cfg_write_boolean(cfgfile, "xmms", "always_show_cb", cfg.always_show_cb);
	xmms_cfg_write_boolean(cfgfile, "xmms", "convert_underscore", cfg.convert_underscore);
	xmms_cfg_write_boolean(cfgfile, "xmms", "convert_%20", cfg.convert_twenty);
	xmms_cfg_write_boolean(cfgfile, "xmms", "show_numbers_in_pl", cfg.show_numbers_in_pl);
	xmms_cfg_write_boolean(cfgfile, "xmms", "snap_windows", cfg.snap_windows);
	xmms_cfg_write_boolean(cfgfile, "xmms", "save_window_positions", cfg.save_window_position);
	xmms_cfg_write_boolean(cfgfile, "xmms", "dim_titlebar", cfg.dim_titlebar);
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_pl_metadata", cfg.use_pl_metadata);
	xmms_cfg_write_boolean(cfgfile, "xmms", "get_info_on_load", cfg.get_info_on_load);
	xmms_cfg_write_boolean(cfgfile, "xmms", "get_info_on_demand", cfg.get_info_on_demand);
	xmms_cfg_write_boolean(cfgfile, "xmms", "eq_doublesize_linked", cfg.eq_doublesize_linked);
	xmms_cfg_write_boolean(cfgfile, "xmms", "no_playlist_advance", cfg.no_playlist_advance);
	xmms_cfg_write_boolean(cfgfile, "xmms", "sort_jump_to_file", cfg.sort_jump_to_file);
	xmms_cfg_write_boolean(cfgfile, "xmms", "smooth_title_scroll", cfg.smooth_title_scroll);
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_backslash_as_dir_delimiter", cfg.use_backslash_as_dir_delimiter);
	/*  dock_get_widget_pos(mainwin, &cfg.player_x, &cfg.player_y); */
	xmms_cfg_write_int(cfgfile, "xmms", "player_x", cfg.player_x);
	xmms_cfg_write_int(cfgfile, "xmms", "player_y", cfg.player_y);
	xmms_cfg_write_boolean(cfgfile, "xmms", "player_shaded", cfg.player_shaded);
	xmms_cfg_write_boolean(cfgfile, "xmms", "player_visible", cfg.player_visible);
	xmms_cfg_write_boolean(cfgfile, "xmms", "shuffle", mainwin_shuffle->tb_selected);
	xmms_cfg_write_boolean(cfgfile, "xmms", "repeat", mainwin_repeat->tb_selected);
	xmms_cfg_write_boolean(cfgfile, "xmms", "doublesize", cfg.doublesize != 0);
	xmms_cfg_write_boolean(cfgfile, "xmms", "skin_autoscale", cfg.skin_autoscale);
	xmms_cfg_write_float(cfgfile, "xmms", "skin_scale", cfg.skin_scale);
	xmms_cfg_write_boolean(cfgfile, "xmms", "autoscroll_songname", cfg.autoscroll);
	xmms_cfg_write_int(cfgfile, "xmms", "timer_mode", cfg.timer_mode);
	xmms_cfg_write_boolean(cfgfile, "xmms", "timer_minutes_only", cfg.timer_minutes_only);
	xmms_cfg_write_int(cfgfile, "xmms", "vis_type", cfg.vis_type);
	xmms_cfg_write_int(cfgfile, "xmms", "analyzer_mode", cfg.analyzer_mode);
	xmms_cfg_write_int(cfgfile, "xmms", "analyzer_type", cfg.analyzer_type);
	xmms_cfg_write_boolean(cfgfile, "xmms", "analyzer_peaks", cfg.analyzer_peaks);
	xmms_cfg_write_int(cfgfile, "xmms", "scope_mode", cfg.scope_mode);
	xmms_cfg_write_int(cfgfile, "xmms", "vu_mode", cfg.vu_mode);
	xmms_cfg_write_int(cfgfile, "xmms", "vis_refresh_rate", cfg.vis_refresh);
	xmms_cfg_write_int(cfgfile, "xmms", "analyzer_falloff", cfg.analyzer_falloff);
	xmms_cfg_write_int(cfgfile, "xmms", "peaks_falloff", cfg.peaks_falloff);
	/*  dock_get_widget_pos(playlistwin, &cfg.playlist_x, &cfg.playlist_y); */
	xmms_cfg_write_int(cfgfile, "xmms", "playlist_x", cfg.playlist_x);
	xmms_cfg_write_int(cfgfile, "xmms", "playlist_y", cfg.playlist_y);
	xmms_cfg_write_int(cfgfile, "xmms", "playlist_width", cfg.playlist_width);
	xmms_cfg_write_int(cfgfile, "xmms", "playlist_height", cfg.playlist_height);
	xmms_cfg_write_boolean(cfgfile, "xmms", "playlist_shaded", cfg.playlist_shaded);
	xmms_cfg_write_boolean(cfgfile, "xmms", "playlist_visible", cfg.playlist_visible);
	xmms_cfg_write_boolean(cfgfile, "xmms", "playlist_transparent", cfg.playlist_transparent);
	xmms_cfg_write_string(cfgfile, "xmms", "playlist_font", cfg.playlist_font);
	xmms_cfg_write_int(cfgfile, "xmms", "playlist_font_scale", cfg.playlist_font_scale);
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_fontsets", cfg.use_fontsets);
	xmms_cfg_write_boolean(cfgfile, "xmms", "mainwin_use_xfont", cfg.mainwin_use_xfont);
	xmms_cfg_write_string(cfgfile, "xmms", "mainwin_font", cfg.mainwin_font);
	xmms_cfg_write_int(cfgfile, "xmms", "playlist_position", get_playlist_position());
	/*  dock_get_widget_pos(equalizerwin, &cfg.equalizer_x, &cfg.equalizer_y); */
	xmms_cfg_write_int(cfgfile, "xmms", "equalizer_x", cfg.equalizer_x);
	xmms_cfg_write_int(cfgfile, "xmms", "equalizer_y", cfg.equalizer_y);
	xmms_cfg_write_int(cfgfile, "xmms", "snap_distance", cfg.snap_distance);
	xmms_cfg_write_boolean(cfgfile, "xmms", "equalizer_visible", cfg.equalizer_visible);
	xmms_cfg_write_boolean(cfgfile, "xmms", "equalizer_shaded", cfg.equalizer_shaded);
	xmms_cfg_write_boolean(cfgfile, "xmms", "equalizer_active", cfg.equalizer_active);
	xmms_cfg_write_boolean(cfgfile, "xmms", "equalizer_autoload", cfg.equalizer_autoload);
	xmms_cfg_write_boolean(cfgfile, "xmms", "easy_move", cfg.easy_move);
	xmms_cfg_write_boolean(cfgfile, "xmms", "use_eplugins", cfg.use_eplugins);
	xmms_cfg_write_boolean(cfgfile, "xmms", "always_on_top", cfg.always_on_top);
	xmms_cfg_write_boolean(cfgfile, "xmms", "sticky", cfg.sticky);
	xmms_cfg_write_float(cfgfile, "xmms", "equalizer_preamp", cfg.equalizer_preamp);
	xmms_cfg_write_boolean(cfgfile, "xmms", "random_skin_on_play", cfg.random_skin_on_play);
	xmms_cfg_write_boolean(cfgfile, "xmms", "pause_between_songs", cfg.pause_between_songs);
	xmms_cfg_write_int(cfgfile, "xmms", "pause_between_songs_time", cfg.pause_between_songs_time);
	xmms_cfg_write_int(cfgfile, "xmms", "mouse_wheel_change", cfg.mouse_change);
	xmms_cfg_write_boolean(cfgfile, "xmms", "show_wm_decorations", cfg.show_wm_decorations);
	xmms_cfg_write_string(cfgfile, "xmms", "eqpreset_default_file", cfg.eqpreset_default_file);
	xmms_cfg_write_string(cfgfile, "xmms", "eqpreset_extension", cfg.eqpreset_extension);
	for (i = 0; i < 10; i++)
	{
		str = g_strdup_printf("equalizer_band%d", i);
		xmms_cfg_write_float(cfgfile, "xmms", str, cfg.equalizer_bands[i]);
		g_free(str);
	}
	if (skin->path)
		xmms_cfg_write_string(cfgfile, "xmms", "skin", skin->path);
	else
		xmms_cfg_remove_key(cfgfile, "xmms", "skin");
	if (get_current_output_plugin())
		xmms_cfg_write_string(cfgfile, "xmms", "output_plugin", get_current_output_plugin()->filename);
	else
		xmms_cfg_remove_key(cfgfile, "xmms", "output_plugin");

	str = general_stringify_enabled_list();
	if (str)
	{
		xmms_cfg_write_string(cfgfile, "xmms", "enabled_gplugins", str);
		g_free(str);
	}
	else
		xmms_cfg_remove_key(cfgfile, "xmms", "enabled_gplugins");

	str = vis_stringify_enabled_list();
	if (str)
	{
		xmms_cfg_write_string(cfgfile, "xmms", "enabled_vplugins", str);
		g_free(str);
	}
	else
		xmms_cfg_remove_key(cfgfile, "xmms", "enabled_vplugins");

	str = effect_stringify_enabled_list();
	if (str)
	{
		xmms_cfg_write_string(cfgfile, "xmms", "enabled_eplugins", str);
		g_free(str);
	}
	else
		xmms_cfg_remove_key(cfgfile, "xmms", "enabled_eplugins");

	xmms_cfg_write_string(cfgfile, "xmms", "disabled_iplugins", cfg.disabled_iplugins);
	if (cfg.filesel_path)
		xmms_cfg_write_string(cfgfile, "xmms", "filesel_path", cfg.filesel_path);
	if (cfg.playlist_path)
		xmms_cfg_write_string(cfgfile, "xmms", "playlist_path", cfg.playlist_path);
	xmms_cfg_write_int(cfgfile, "xmms", "url_history_length", g_list_length(cfg.url_history));
	for (node = cfg.url_history, i = 1; node; node = g_list_next(node), i++)
	{
		str = g_strdup_printf("url_history%d", i);
		xmms_cfg_write_string(cfgfile, "xmms", str, node->data);
		g_free(str);
	}
	xmms_cfg_write_string(cfgfile, "xmms", "generic_title_format", cfg.gentitle_format);

	xmms_cfg_write_file(cfgfile, filename);
	xmms_cfg_free(cfgfile);

	g_free(filename);
	filename = g_strconcat(g_get_home_dir(), "/.xmms/xmms.m3u", NULL);
	playlist_save(filename, FALSE);
	g_free(filename);
}

gchar *xmms_get_gentitle_format(void)
{
	return cfg.gentitle_format;
}

void mainwin_set_always_on_top(gboolean always)
{
	/* GTK2 set the Options check item from the menurow's flag (the
	 * argument was never read) and the item's callback then applied
	 * the value to the config, the menurow and the WM hint. */
	mainwin_menu_sync("opt-always-on-top", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_ALWAYS,
			  mainwin_menurow->mr_always_selected);
}

/* gdk_window_raise() is gone; XRaiseWindow stacks without the focus
 * change gtk_window_present() makes, which is what the old handlers
 * relied on (the window is raised from a button press that has already
 * focused it). */
static void mainwin_raise_widget(GtkWidget * widget)
{
	GdkSurface *surface;

	surface = gtk_native_get_surface(GTK_NATIVE(widget));
	if (surface)
		XRaiseWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
			     GDK_SURFACE_XID(surface));
}

void mainwin_set_shape_mask(void)
{
	/* The A1 raster from skin_get_mask() is the window's region;
	 * gtk_widget_shape_combine_mask() applied it through XShape under
	 * GTK2, and GTK4 has no shape API at all, so dock_apply_shape_mask()
	 * puts the same region on the X window. Until the skin is loaded
	 * (or the window has no surface) the region stays the default X
	 * shape, which is what the window had before this landed. */
	if (!cfg.player_visible || cfg.show_wm_decorations)
		return;
	dock_apply_shape_mask(mainwin,
			      skin_get_mask(SKIN_MASK_MAIN,
					    cfg.doublesize + 1,
					    cfg.player_shaded));
}


typedef struct
{
	gint x, y, w, h;
} DockGeom;

/* Re-dock FOLLOWER across a scale change when it was flush docked to
 * LEADER before it.  dock_resize() only keeps windows docked directly
 * to the one being resized, so rescaling a docked chain (player ->
 * equalizer -> playlist) detaches or overlaps later windows: every step
 * recomputes docking from the intermediate geometry.  (fx, fy) is the
 * follower's pre-rescale position; (fw, fh) its post-rescale size.  On
 * success the follower's new position is stored in (fx, fy).  All leader
 * dimensions are computed from the skin geometry rather than read back
 * from the X server, because window resizes land asynchronously and a
 * mid-transition read returns stale dimensions. */
static gboolean dock_resnap_pair(GtkWidget *follower, gint *fx, gint *fy,
				 gint fw, gint fh,
				 const DockGeom *leader_old,
				 const DockGeom *leader_new)
{
	gint nx = *fx, ny = *fy;

	if (abs(*fx - leader_old->x) <= cfg.snap_distance)
	{
		if (abs(*fy - (leader_old->y + leader_old->h)) <= cfg.snap_distance)
			ny = leader_new->y + leader_new->h;
		else if (abs((*fy + fh) - leader_old->y) <= cfg.snap_distance)
			ny = leader_new->y - fh;
	}
	if (abs(*fy - leader_old->y) <= cfg.snap_distance)
	{
		if (abs(*fx - (leader_old->x + leader_old->w)) <= cfg.snap_distance)
			nx = leader_new->x + leader_new->w;
		else if (abs((*fx + fw) - leader_old->x) <= cfg.snap_distance)
			nx = leader_new->x - fw;
	}
	if (nx == *fx && ny == *fy)
		return FALSE;
	*fx = nx;
	*fy = ny;
	dock_set_uposition(follower, nx, ny);
	return TRUE;
}

/* Re-snap the docked skinned windows after a whole-group rescale.  The
 * leader chain is player -> equalizer -> playlist; the playlist falls
 * back to the player when it was not docked to the equalizer.  The main
 * window anchors the group; every other window keeps its pre-rescale
 * position relative to its leader's new edge.  The playlist rescales
 * with the group (it always follows the player's scale), so its new
 * size is computed the same way as the other windows. */
static void resnap_dock_group(const DockGeom *main_old, const DockGeom *eq_old,
			      const DockGeom *pl_old, gboolean eq_resized)
{
	gint ms = cfg.doublesize + 1;
	gint playlist_h = PLAYLIST_HEIGHT;
	DockGeom main_new, eq_new, pl_new;

	main_new = *main_old;
	main_new.w = 275 * ms;
	main_new.h = (cfg.player_shaded ? 14 : 116) * ms;

	eq_new = *eq_old;
	if (eq_resized)
	{
		eq_new.w = 275 * ms;
		eq_new.h = (cfg.equalizer_shaded ? 14 : 116) * ms;
	}

	pl_new = *pl_old;
	pl_new.w = PLAYLIST_WIDTH;
	pl_new.h = playlist_h;

	if (eq_resized)
		dock_resnap_pair(equalizerwin, &eq_new.x, &eq_new.y,
				 eq_new.w, eq_new.h, main_old, &main_new);
	if (eq_resized &&
	    dock_resnap_pair(playlistwin, &pl_new.x, &pl_new.y,
			     pl_new.w, pl_new.h, eq_old, &eq_new))
		return;
	dock_resnap_pair(playlistwin, &pl_new.x, &pl_new.y,
			 pl_new.w, pl_new.h, main_old, &main_new);
}

void set_doublesize(gboolean ds)
{
	gint height, old_scale, new_scale;
	DockGeom main_old, eq_old, pl_old;
	gboolean eq_resized;

	old_scale = cfg.doublesize + 1;
	new_scale = ds ? skin_scale_target : 1;
	cfg.doublesize = new_scale - 1;
	eq_resized = cfg.eq_doublesize_linked;

	if (cfg.player_shaded)
		height = 14;
	else
		height = 116;

	/* Positions come from the dock bookkeeping (synchronous); sizes
	 * are computed because X resizes land asynchronously. */
	dock_get_widget_pos(mainwin, &main_old.x, &main_old.y);
	main_old.w = 275 * old_scale;
	main_old.h = height * old_scale;
	dock_get_widget_pos(equalizerwin, &eq_old.x, &eq_old.y);
	eq_old.w = 275 * old_scale;
	eq_old.h = (cfg.equalizer_shaded ? 14 : 116) * old_scale;
	dock_get_widget_pos(playlistwin, &pl_old.x, &pl_old.y);
	pl_old.w = cfg.playlist_width * old_scale;
	pl_old.h = (cfg.playlist_shaded ? 14 : cfg.playlist_height) * old_scale;

	if (cfg.doublesize)
		dock_resize(dock_window_list, mainwin, 275 * new_scale, height * new_scale);
	else
		dock_resize(dock_window_list, mainwin, 275, height);
	/* Apply the shape mask only after the resize: XWayland compositors
	 * (mutter) keep the pre-resize shape region if the mask changes
	 * while the window still has its old size, which makes a doubled
	 * window render cropped to the previous mask. */
	mainwin_set_shape_mask();
	draw_main_window(TRUE);

	if (eq_resized)
		equalizerwin_set_scale(cfg.doublesize);

	/* The playlist always follows the player's scale. */
	playlistwin_set_scale(cfg.doublesize);

	resnap_dock_group(&main_old, &eq_old, &pl_old, eq_resized);
}

void mainwin_set_shade(gboolean shaded)
{
	/* GTK2 set the Options check item and the item's callback ran
	 * mainwin_set_shade_menu_cb(), which is what makes the titlebar
	 * double-click and the shade button work. */
	mainwin_menu_sync("opt-main-shade", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_WS, shaded);
}

void mainwin_set_shade_menu_cb(gboolean shaded)
{
	cfg.player_shaded = shaded;

	if (shaded)
	{
		dock_shade(dock_window_list, mainwin, 14 * (cfg.doublesize + 1));

		show_widget(mainwin_svis);
		vis_clear_data(mainwin_vis);

		show_widget(mainwin_srew);
		show_widget(mainwin_splay);
		show_widget(mainwin_spause);
		show_widget(mainwin_sstop);
		show_widget(mainwin_sfwd);
		show_widget(mainwin_seject);

		show_widget(mainwin_stime_min);
		show_widget(mainwin_stime_sec);

		if (get_input_playing() && playlist_get_current_length() != -1)
			show_widget(mainwin_sposition);

		mainwin_shade->pb_ny = mainwin_shade->pb_py = 27;

	}
	else
	{
		dock_shade(dock_window_list, mainwin, 116 * (cfg.doublesize + 1));

		hide_widget(mainwin_svis);
		svis_clear_data(mainwin_svis);

		hide_widget(mainwin_srew);
		hide_widget(mainwin_splay);
		hide_widget(mainwin_spause);
		hide_widget(mainwin_sstop);
		hide_widget(mainwin_sfwd);
		hide_widget(mainwin_seject);

		hide_widget(mainwin_stime_min);
		hide_widget(mainwin_stime_sec);
		hide_widget(mainwin_sposition);

		mainwin_shade->pb_ny = mainwin_shade->pb_py = 18;
	}

	/* After dock_shade() resized the window (see set_doublesize()):
	 * XWayland compositors keep the pre-resize shape region when the
	 * mask changes before the resize. */
	mainwin_set_shape_mask();
	draw_main_window(TRUE);
}

enum
{
	MAINWIN_VIS_ACTIVE_MAINWIN, MAINWIN_VIS_ACTIVE_PLAYLISTWIN
};

void mainwin_vis_set_active_vis(gint new_vis)
{
	switch (new_vis)
	{
		case MAINWIN_VIS_ACTIVE_MAINWIN:
			playlistwin_vis_disable();
			active_vis = mainwin_vis;
			break;
		case MAINWIN_VIS_ACTIVE_PLAYLISTWIN:
			playlistwin_vis_enable();
			active_vis = playlistwin_vis;
			break;
	}
}

void mainwin_vis_set_refresh(RefreshRate rate)
{
	cfg.vis_refresh = rate;
}

void mainwin_vis_set_afalloff(FalloffSpeed speed)
{
	cfg.analyzer_falloff = speed;
}

void mainwin_vis_set_pfalloff(FalloffSpeed speed)
{
	cfg.peaks_falloff = speed;
}

void mainwin_vis_set_analyzer_mode(AnalyzerMode mode)
{
	cfg.analyzer_mode = mode;
}

void mainwin_vis_set_analyzer_type(AnalyzerType mode)
{
	cfg.analyzer_type = mode;
}

void mainwin_vis_set_type(VisType mode)
{
	/* GTK2 checked the mode's radio item; its callback stored the
	 * mode and cleared the analyzer, which is the point of the call
	 * (mainwin_press and playlistwin_press cycle the mode with it). */
	mainwin_menu_sync_radio("vis-mode", MAINWIN_MENU_VIS, mode);
}

static void mainwin_vis_set_type_menu_cb(VisType mode)
{
	cfg.vis_type = mode;

	if (mode == VIS_OFF)
	{
		if (cfg.player_shaded && cfg.player_visible)
			svis_clear(mainwin_svis);
		else
			vis_clear(active_vis);
	}
	if (mode == VIS_ANALYZER)
	{
		vis_clear_data(active_vis);
		svis_clear_data(mainwin_svis);
	}
}

void mainwin_menubtn_cb(void)
{
	gint x, y;
	dock_get_widget_pos(mainwin, &x, &y);
	util_menu_popup(mainwin_general_menu,
			x + 6 * (1 + cfg.doublesize),
			y + 14 * (1 + cfg.doublesize));
}

void mainwin_minimize_cb(void)
{
	GdkSurface *surface;

	surface = gtk_native_get_surface(GTK_NATIVE(mainwin));
	if (!surface)
		return;
	/* GTK4 has no gdk_window_iconify(); iconifying is XIconifyWindow
	 * on the native surface, the direct-Xlib route the rest of the
	 * migration takes. */
	XIconifyWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
		       GDK_SURFACE_XID(surface),
		       DefaultScreen(GDK_DISPLAY_XDISPLAY(gdk_display_get_default())));
}

void mainwin_shade_toggle(void)
{
	mainwin_set_shade(!cfg.player_shaded);
}

void mainwin_quit_cb(void)
{
	input_stop();
	gtk_widget_hide(equalizerwin);
	gtk_widget_hide(playlistwin);
	gtk_widget_hide(mainwin);
	util_dump_menu_rc();
	g_source_remove(mainwin_timeout_tag);
	util_set_cursor(NULL);
	save_config();
	cleanup_ctrlsocket();
	playlist_stop_get_info_thread();
	playlist_clear();
	cleanup_plugins();
	sm_cleanup();
	/* gtk_exit() is gone; it only ever ran the GTK teardown and
	 * exited, which exit() does after the cleanup above. */
	exit(0);
}

void mainwin_destroy(GtkWidget * widget, gpointer data)
{
	mainwin_quit_cb();
}

static void mainwin_paint_titlebar(cairo_t *cr, int focus)
{
	if (focus || !cfg.dim_titlebar)
		skin_draw_pixmap(cr, SKIN_TITLEBAR,
				 27, 29 * cfg.player_shaded, 0, 0, 275, 14);
	else
		skin_draw_pixmap(cr, SKIN_TITLEBAR,
				 27, (27 * cfg.player_shaded) + 15, 0, 0, 275, 14);
}

void draw_mainwin_titlebar(int focus)
{
	cairo_t *cr = cairo_create(mainwin_bg);

	mainwin_paint_titlebar(cr, focus);
	cairo_destroy(cr);
}

void draw_main_window(gboolean force)
{
	GList *wl;
	Widget *w;
	gboolean redraw;

	if (!cfg.player_visible)
		return;
	lock_widget_list(mainwin_wlist);
	if (force)
	{
		cairo_t *cr = cairo_create(mainwin_bg);

		skin_draw_pixmap(cr, SKIN_MAIN,
				 0, 0, 0, 0, 275, cfg.player_shaded ? 14 : 116);
		mainwin_paint_titlebar(cr, mainwin_focus);
		cairo_destroy(cr);
		draw_widget_list(mainwin_wlist, &redraw, TRUE);
	}
	else
		draw_widget_list(mainwin_wlist, &redraw, FALSE);

	if (redraw || force)
	{
		gint scale = cfg.doublesize + 1;

		if (force)
			widget_queue_draw_area(mainwin_area, 0, 0, 275,
					       cfg.player_shaded ? 14 : 116, scale);
		else
		{
			/* Only the widgets that actually redrew recompose
			 * their rect; everything else in the surface is
			 * already current. */
			wl = mainwin_wlist;
			while (wl)
			{
				w = (Widget *) wl->data;
				if (w->redraw && w->visible)
				{
					widget_queue_draw_area(mainwin_area,
							       w->x, w->y,
							       w->width, w->height,
							       scale);
					w->redraw = FALSE;
				}
				wl = wl->next;
			}
		}
	}
	unlock_widget_list(mainwin_wlist);
}

static void mainwin_update_title_text(void)
{
	char *tmp = NULL;

	tmp = playlist_get_info_text();

	pthread_mutex_lock(&title_mutex);
	g_free(mainwin_title_text);
	if (tmp != NULL)
	{
		mainwin_title_text = g_strdup_printf("XMMS - %s", tmp);
		g_free(tmp);
	}
	else
		mainwin_title_text = g_strdup("XMMS");
	pthread_mutex_unlock(&title_mutex);

}

void mainwin_set_info_text(void)
{
	char *text;

	if (get_input_playing())
		mainwin_update_title_text();

	if (mainwin_info_text_locked)
		return;

	if ((text = input_get_info_text()) != NULL)
	{
		textbox_set_text(mainwin_info, text);
	}
	else if ((text = playlist_get_info_text()) != NULL)
	{
		textbox_set_text(mainwin_info, text);
		g_free(text);
	}
	else
	{
		text = g_strdup_printf("%s %s", PACKAGE, VERSION);
		textbox_set_text(mainwin_info, text);
		g_free(text);
	}
}

void mainwin_lock_info_text(char *text)
{
	mainwin_info_text_locked = TRUE;
	textbox_set_text(mainwin_info, text);
}

void mainwin_release_info_text(void)
{
	mainwin_info_text_locked = FALSE;
	mainwin_set_info_text();
}

void mainwin_set_song_info(int rate, int freq, int nch)
{
	bitrate = rate;
	frequency = freq;
	numchannels = nch;
	mainwin_set_info_text();
}

void mainwin_get_song_info(int *rate, int *freq, int *nch)
{
	*rate = bitrate;
	*freq = frequency;
	*nch = numchannels;
}

static void mainwin_update_song_info(void)
{
	char text[10];

	if (bitrate != -1)
	{
		int rate = bitrate / 1000;
		if (rate < 1000)
		{
			sprintf(text, "%3d", rate);
			textbox_set_text(mainwin_rate_text, text);
		}
		else
		{
			rate /= 100;
			sprintf(text, "%2dH", rate);
			textbox_set_text(mainwin_rate_text, text);
		}
	}
	else
		textbox_set_text(mainwin_rate_text, "VBR");

	sprintf(text, "%2d", frequency / 1000);
	textbox_set_text(mainwin_freq_text, text);
	monostereo_set_num_channels(mainwin_monostereo, numchannels);

	show_widget(mainwin_minus_num);
	show_widget(mainwin_10min_num);
	show_widget(mainwin_min_num);
	show_widget(mainwin_10sec_num);
	show_widget(mainwin_sec_num);
	if (!get_input_paused())
		playstatus_set_status(mainwin_playstatus, STATUS_PLAY);
	if (playlist_get_current_length() != -1)
	{
		if (cfg.player_shaded)
			show_widget(mainwin_sposition);
		show_widget(mainwin_position);
	}
	else
	{
		hide_widget(mainwin_position);
		hide_widget(mainwin_sposition);
		mainwin_force_redraw = TRUE;
	}
}

void mainwin_clear_song_info(void)
{
	pthread_mutex_lock(&title_mutex);
	g_free(mainwin_title_text);
	mainwin_title_text = NULL;
	pthread_mutex_unlock(&title_mutex);

	bitrate = 0;
	frequency = 0;
	numchannels = 0;

	mainwin_position->hs_pressed = FALSE;
	mainwin_sposition->hs_pressed = FALSE;
	textbox_set_text(mainwin_rate_text, "   ");
	textbox_set_text(mainwin_freq_text, "  ");
	monostereo_set_num_channels(mainwin_monostereo, 0);
	playstatus_set_status(mainwin_playstatus, STATUS_STOP);
	hide_widget(mainwin_minus_num);
	hide_widget(mainwin_10min_num);
	hide_widget(mainwin_min_num);
	hide_widget(mainwin_10sec_num);
	hide_widget(mainwin_sec_num);
	textbox_set_text(mainwin_stime_min, "   ");
	textbox_set_text(mainwin_stime_sec, "  ");
	hide_widget(mainwin_position);
	hide_widget(mainwin_sposition);
	playlistwin_hide_timer();
	draw_main_window(TRUE);
	vis_clear(active_vis);
	gtk_window_set_title(GTK_WINDOW(mainwin), "XMMS");
}

void mainwin_disable_seekbar(void)
{
	/*
	 * We dont call draw_main_window() here so this will not
	 * remove them visually.  It will only prevent us from sending
	 * any seek calls to the input plugin before the input plugin
	 * calls ->set_info().
	 */
	hide_widget(mainwin_position);
	hide_widget(mainwin_sposition);
}

void mainwin_release(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	/* GTK2 called gdk_pointer_ungrab() + gdk_flush() here so the grab
	 * was gone before the button callbacks ran. GTK4 has no public
	 * grab API (gdk_seat_grab was removed by 4.22) and nothing was
	 * grabbed in mainwin_press(), so there is nothing to release;
	 * gdk_flush() has no equivalent either - GDK4 has no client-side
	 * request queue to flush. See widget.c for the full grab note. */

	if (dock_is_moving(mainwin))
	{
		dock_move_release(mainwin);
	}
	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);
	handle_release_cb(mainwin_wlist, widget, event);

	draw_main_window(FALSE);

}

void mainwin_motion(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	/* GTK2 drained X's pending MotionNotify queue here (XSync +
	 * XCheckTypedEvent overwriting event->x/event->y) so a drag always
	 * used the newest pointer position. Under GTK4 the queue belongs
	 * to GDK: reading it with XCheckTypedEvent would steal events GDK
	 * has not dispatched yet. The same "newest position wins" behaviour
	 * now comes from asking GDK where the pointer is at this moment,
	 * which is what the drain was after; x_root/y_root are recomputed
	 * with it so they stay consistent. */
	widget_event_update_pointer(widget, event);

	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);
	if (dock_is_moving(mainwin))
	{
		dock_move_motion(mainwin, event);
	}
	else
	{
		handle_motion_cb(mainwin_wlist, widget, event);
		draw_main_window(FALSE);
	}

}

static gboolean inside_sensitive_widgets(gint x, gint y)
{
	return (inside_widget(x, y, mainwin_menubtn) || inside_widget(x, y, mainwin_minimize) ||
		inside_widget(x, y, mainwin_shade) || inside_widget(x, y, mainwin_close) ||
		inside_widget(x, y, mainwin_rew) || inside_widget(x, y, mainwin_play) ||
		inside_widget(x, y, mainwin_pause) || inside_widget(x, y, mainwin_stop) ||
		inside_widget(x, y, mainwin_fwd) || inside_widget(x, y, mainwin_eject) ||
		inside_widget(x, y, mainwin_shuffle) || inside_widget(x, y, mainwin_repeat) ||
		inside_widget(x, y, mainwin_pl) || inside_widget(x, y, mainwin_eq) ||
		inside_widget(x, y, mainwin_info) || inside_widget(x, y, mainwin_menurow) ||
		inside_widget(x, y, mainwin_volume) || inside_widget(x, y, mainwin_balance) ||
		(inside_widget(x, y, mainwin_position) && ((Widget *) mainwin_position)->visible) ||
		inside_widget(x, y, mainwin_minus_num) || inside_widget(x, y, mainwin_10min_num) ||
		inside_widget(x, y, mainwin_min_num) || inside_widget(x, y, mainwin_10sec_num) ||
		inside_widget(x, y, mainwin_sec_num) || inside_widget(x, y, mainwin_vis) ||
		inside_widget(x, y, mainwin_minimize) || inside_widget(x, y, mainwin_shade) ||
		inside_widget(x, y, mainwin_close) || inside_widget(x, y, mainwin_menubtn) ||
		inside_widget(x, y, mainwin_sposition) || inside_widget(x, y, mainwin_stime_min) ||
		inside_widget(x, y, mainwin_stime_sec) || inside_widget(x, y, mainwin_srew) ||
		inside_widget(x, y, mainwin_splay) || inside_widget(x, y, mainwin_spause) ||
		inside_widget(x, y, mainwin_sstop) || inside_widget(x, y, mainwin_sfwd) ||
		inside_widget(x, y, mainwin_seject) || inside_widget(x, y, mainwin_svis) ||
		inside_widget(x, y, mainwin_about));
}

/* Mouse wheel events arrive as GDK scroll events under GTK2 (the X
 * wheel buttons never surface as button presses), so this keeps the
 * GTK1 wheel path alive: vertical adjusts the volume, horizontal
 * seeks. */
static gboolean mainwin_scroll_event(GtkWidget * widget,
				     WidgetEvent * event,
				     gpointer callback_data)
{
	switch (event->direction)
	{
		case GDK_SCROLL_UP:
			mainwin_set_volume_diff(cfg.mouse_change);
			break;
		case GDK_SCROLL_DOWN:
			mainwin_set_volume_diff(-cfg.mouse_change);
			break;
		case GDK_SCROLL_RIGHT:
			if (playlist_get_current_length() != -1)
				input_seek(CLAMP(input_get_time() +
						 cfg.mouse_change * 1000,
						 0,
						 playlist_get_current_length()) / 1000);
			break;
		case GDK_SCROLL_LEFT:
			if (playlist_get_current_length() != -1)
				input_seek(CLAMP(input_get_time() -
						 cfg.mouse_change * 1000,
						 0,
						 playlist_get_current_length()) / 1000);
			break;
		default:
			return FALSE;
	}
	return TRUE;
}

void mainwin_press(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	/*
	 * A hack to make doublesize transparent to callbacks.
	 * We should make a copy of this data instead of
	 * tampering with the data we get from gtk+
	 *
	 * GTK4 reports positions in logical pixels while the widget
	 * list is laid out in 1x skin pixels, so the divisor is the
	 * logical size of one skin pixel - not the skin scale itself,
	 * which only agrees with it at surface scale 1.
	 */
	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);

	if ((event->button == 4 || event->button == 5) &&
	    event->n_press == 1)
	{
		/* Handle mouse wheel events */
		int d = cfg.mouse_change;
		if (event->button == 5)
			d *= -1;
		mainwin_set_volume_diff(d);
	}

	if ((event->button == 6 || event->button == 7) &&
	    event->n_press == 1 &&
	    playlist_get_current_length() != -1)
	{
		/* Horizontal scrolling seeks */
		int d = cfg.mouse_change * 1000;
		if (event->button == 6)
			d *= -1;

		input_seek(CLAMP(input_get_time() + d, 0,
				 playlist_get_current_length()) / 1000);
	}

	if (event->button == 1 && event->n_press == 1 &&
	    !inside_sensitive_widgets(event->x, event->y) &&
	    (cfg.easy_move || event->y < 14))
	{
		if (0 && hint_move_resize_available())
		{
			hint_move_resize(mainwin, event->x_root,
					 event->y_root, TRUE);
		}
		else
		{
			mainwin_raise_widget(mainwin);
			equalizerwin_raise();
			playlistwin_raise();
			dock_move_press(dock_window_list, mainwin, event, TRUE);
		}
	}
	else if (event->button == 1 && event->n_press == 2 &&
		 event->y < 14 && !inside_sensitive_widgets(event->x, event->y))
	{
		mainwin_set_shade(!cfg.player_shaded);
		if (dock_is_moving(mainwin))
			dock_move_release(mainwin);
	}
	else if (event->button == 1 && event->n_press == 2 &&
		 inside_widget(event->x, event->y, mainwin_info))
	{
		playlist_fileinfo_current();
	}
	else
	{
		handle_press_cb(mainwin_wlist, widget, event);
		draw_main_window(FALSE);
	}

	if ((event->button == 1) && event->n_press != 2 &&
	    (inside_widget(event->x, event->y, mainwin_vis) ||
	     inside_widget(event->x, event->y, mainwin_svis)))
	{
		cfg.vis_type++;
		if (cfg.vis_type > VIS_OFF)
			cfg.vis_type = VIS_ANALYZER;
		mainwin_vis_set_type(cfg.vis_type);
	}
	if (event->button == 3)
	{
		if (inside_widget(event->x, event->y, mainwin_info))
		{
			util_menu_popup(mainwin_songname_menu,
					event->x_root, event->y_root);
		}
		else if (inside_widget(event->x, event->y, mainwin_vis) ||
			 inside_widget(event->x, event->y, mainwin_svis))
		{
			util_menu_popup(mainwin_vis_menu, event->x_root,
					event->y_root);
		}
		else
		{
			/*
			 * Pop up the main menu a few pixels down.
			 * This will avoid that anything is selected
			 * if one right-clicks to focus the window
			 * without raising it.
			 */
			util_menu_popup(mainwin_general_menu,
					event->x_root, event->y_root + 2);
		}
	}
	if (event->button == 1)
	{
		if ((event->x > 35 && event->x < 100 &&
		     event->y > 25 && event->y < 40) ||
		    inside_widget(event->x, event->y, mainwin_stime_min) ||
		    inside_widget(event->x, event->y, mainwin_stime_sec))
		{
			if (cfg.timer_mode == TIMER_ELAPSED)
				set_timer_mode(TIMER_REMAINING);
			else
				set_timer_mode(TIMER_ELAPSED);
		}

	}
	/* GTK2 grabbed the pointer here unless a menu was popping up, so
	 * motion and release kept arriving while the button was held
	 * outside the window. GTK4.22 has no public grab API at all
	 * (gdk_seat_grab was removed); inside the window its implicit
	 * pointer-focus grab does the same job, and xmms's drags move the
	 * window under the pointer. See widget.c for the residual. */
}

void mainwin_focus_in(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	mainwin_focus = 1;
	if (!cfg.player_visible)
	{
		if (cfg.playlist_visible)
			playlistwin_raise();
		else if (cfg.equalizer_visible)
			equalizerwin_raise();
	}
	mainwin_menubtn->pb_allow_draw = TRUE;
	mainwin_minimize->pb_allow_draw = TRUE;
	mainwin_shade->pb_allow_draw = TRUE;
	mainwin_close->pb_allow_draw = TRUE;
	draw_main_window(TRUE);
}

void mainwin_focus_out(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	mainwin_focus = 0;
	mainwin_menubtn->pb_allow_draw = FALSE;
	mainwin_minimize->pb_allow_draw = FALSE;
	mainwin_shade->pb_allow_draw = FALSE;
	mainwin_close->pb_allow_draw = FALSE;
	draw_main_window(TRUE);
}

gboolean mainwin_keypress(GtkWidget * w, WidgetEvent * event, gpointer data)
{

	switch(event->keyval)
	{
	case GDK_KEY_Up:
	case GDK_KEY_KP_Up:
		mainwin_set_volume_diff(2);
		break;
	case GDK_KEY_Down:
	case GDK_KEY_KP_Down:
		mainwin_set_volume_diff(-2);
		break;
	case GDK_KEY_Left:
	case GDK_KEY_KP_Left:
		if(playlist_get_current_length() != -1)
			input_seek(CLAMP(input_get_time() - 5000, 0, playlist_get_current_length()) / 1000);
		break;
	case GDK_KEY_Right:
	case GDK_KEY_KP_Right:
		if(playlist_get_current_length() != -1)
			input_seek(CLAMP(input_get_time() + 5000, 0, playlist_get_current_length()) / 1000);
		break;
	default:
		return FALSE;

	}

	return TRUE;
}

void mainwin_jump_to_time_cb(GtkWidget * widget, GtkWidget * entry)
{
	guint min = 0, sec = 0, params, time;
	gchar timestr[6];

	/* g_strlcpy, not strcpy: the entry can hold more than the six
	 * bytes of timestr, and the reference overflowed here. */
	g_strlcpy(timestr, gtk_editable_get_text(GTK_EDITABLE(entry)),
		  sizeof(timestr));

	params = sscanf(timestr, "%u:%u", &min, &sec);
	if (params == 2)
		time = (min * 60) + sec;
	else if (params == 1)
		time = min;
	else
		return;

	if (playlist_get_current_length() > -1 &&
	    time <= (playlist_get_current_length() / 1000))
	{
		input_seek(time);
		gtk_window_destroy(GTK_WINDOW(mainwin_jtt));
	}
}

static void mainwin_dialog_cancel_clicked(GtkWidget * button, gpointer data)
{
	gtk_window_destroy(GTK_WINDOW(data));
}

void mainwin_jump_to_time(void)
{
	GtkWidget *vbox, *frame, *vbox_inside, *hbox_new, *hbox_total;
	GtkWidget *time_entry, *label, *bbox, *jump, *cancel;
	guint len, tindex;
	gchar timestr[10];

	if (!get_input_playing())
		return;

	mainwin_jtt = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(mainwin_jtt), _("Jump to time"));
	/* gtk_window_set_policy(shrink, grow, resizable): GTK2 honoured
	 * only the resizable flag. */
	gtk_window_set_resizable(GTK_WINDOW(mainwin_jtt), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(mainwin_jtt), GTK_WINDOW(mainwin));
	g_signal_connect(mainwin_jtt, "destroy",
			 G_CALLBACK(mainwin_widget_destroyed), &mainwin_jtt);
	widget_connect_key(mainwin_jtt, util_dialog_keypress_cb, NULL);
	gtk_widget_set_margin_start(mainwin_jtt, 10);
	gtk_widget_set_margin_end(mainwin_jtt, 10);
	gtk_widget_set_margin_top(mainwin_jtt, 10);
	gtk_widget_set_margin_bottom(mainwin_jtt, 10);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_window_set_child(GTK_WINDOW(mainwin_jtt), vbox);
	frame = gtk_frame_new(_("Jump to:"));
	gtk_box_append(GTK_BOX(vbox), frame);
	gtk_widget_set_size_request(frame, 250, -1);
	vbox_inside = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_frame_set_child(GTK_FRAME(frame), vbox_inside);

	hbox_new = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(vbox_inside), hbox_new);
	gtk_widget_set_hexpand(hbox_new, TRUE);
	time_entry = gtk_entry_new();
	gtk_box_append(GTK_BOX(hbox_new), time_entry);
	g_signal_connect(time_entry, "activate",
			 G_CALLBACK(mainwin_jump_to_time_cb), time_entry);
	gtk_widget_set_size_request(time_entry, 70, -1);
	label = gtk_label_new(_("minutes:seconds"));
	gtk_box_append(GTK_BOX(hbox_new), label);

	hbox_total = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(vbox_inside), hbox_total);
	gtk_widget_set_hexpand(hbox_total, TRUE);
	label = gtk_label_new(_("Track length:"));
	gtk_box_append(GTK_BOX(hbox_total), label);
	len = playlist_get_current_length() / 1000;
	sprintf(timestr, "%u:%2.2u", len / 60, len % 60);
	label = gtk_label_new(timestr);
	gtk_box_append(GTK_BOX(hbox_total), label);

	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_END is a centered,
	 * spaced button row in GTK4. */
	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_widget_set_hexpand(bbox, TRUE);
	gtk_box_append(GTK_BOX(vbox), bbox);
	jump = gtk_button_new_with_label(_("Jump"));
	gtk_box_append(GTK_BOX(bbox), jump);
	g_signal_connect(jump, "clicked",
			 G_CALLBACK(mainwin_jump_to_time_cb), time_entry);
	cancel = gtk_button_new_with_label(_("Cancel"));
	gtk_box_append(GTK_BOX(bbox), cancel);
	g_signal_connect(cancel, "clicked",
			 G_CALLBACK(mainwin_dialog_cancel_clicked),
			 mainwin_jtt);
	gtk_window_set_default_widget(GTK_WINDOW(mainwin_jtt), jump);

	tindex = input_get_time() / 1000;
	sprintf(timestr, "%u:%2.2u", tindex / 60, tindex % 60);
	gtk_editable_set_text(GTK_EDITABLE(time_entry), timestr);
	gtk_editable_select_region(GTK_EDITABLE(time_entry), 0, strlen(timestr));

	gtk_window_set_modal(GTK_WINDOW(mainwin_jtt), TRUE);
	gtk_widget_show(mainwin_jtt);
	gtk_widget_grab_focus(time_entry);
}

/* --- The jump-to-file and queue-manager lists --------------------------
 *
 * GtkCList has no GTK4 successor (GtkColumnView would be a different
 * widget with a different model), so both lists are GtkListBoxes with
 * two labels per row - the queue number right-aligned over a fixed
 * width, the title taking the rest, which is what the two clist
 * columns looked like. What GtkCList provided by way of row data,
 * selection and focus now comes from:
 *
 *   row data      the playlist (or queue) position, stored on the row
 *                 as pos + 1, because GINT_TO_POINTER(0) is NULL and
 *                 position 0 is the first track;
 *   selection     GTK_SELECTION_BROWSE meant "one row is always
 *                 selected"; that is GTK_SELECTION_SINGLE plus an
 *                 explicit selection after every rebuild;
 *   focus_row     the selected row's position, which is what the old
 *                 code read back through clist->selection anyway;
 *   sort          cfg.sort_jump_to_file sorts the collected matches
 *                 before the rows are built, because GtkListBox has no
 *                 sort function (GTK4 sorts through GtkSortListModel);
 *   row-move      drag reordering is gone with GtkCList; the Move
 *                 up/Move down buttons are the reorder path now. */

typedef struct
{
	gint pos;
	const gchar *queue;
	const gchar *title;
} MainwinListEntry;

static void mainwin_list_entry_free(gpointer data)
{
	MainwinListEntry *entry = data;

	g_free((gchar *) entry->queue);
	g_free((gchar *) entry->title);
	g_free(entry);
}

/* Row data: pos + 1, so 0 still means "no row". */
static gint mainwin_list_row_pos(GtkListBoxRow * row)
{
	if (!row)
		return -1;
	return GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row),
						 "xmms-list-pos")) - 1;
}

static GtkListBoxRow *mainwin_list_row_new(const gchar * queue,
					   const gchar * title, gint pos)
{
	GtkWidget *row, *box, *queue_label, *title_label;

	row = gtk_list_box_row_new();
	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	queue_label = gtk_label_new(queue);
	gtk_label_set_xalign(GTK_LABEL(queue_label), 1.0);
	gtk_widget_set_size_request(queue_label, 40, -1);
	title_label = gtk_label_new(title);
	gtk_label_set_xalign(GTK_LABEL(title_label), 0.0);
	gtk_widget_set_hexpand(title_label, TRUE);
	gtk_label_set_ellipsize(GTK_LABEL(title_label), PANGO_ELLIPSIZE_END);
	gtk_box_append(GTK_BOX(box), queue_label);
	gtk_box_append(GTK_BOX(box), title_label);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
	g_object_set_data(G_OBJECT(row), "xmms-list-pos",
			  GINT_TO_POINTER(pos + 1));
	return GTK_LIST_BOX_ROW(row);
}

static GtkScrolledWindow *mainwin_list_scrolled(GtkListBox * list)
{
	GtkWidget *ancestor;

	ancestor = gtk_widget_get_ancestor(GTK_WIDGET(list),
					   GTK_TYPE_SCROLLED_WINDOW);
	return ancestor ? GTK_SCROLLED_WINDOW(ancestor) : NULL;
}

/* Keep the selection on screen; GTK2 did this with
 * gtk_clist_moveto(row, 0.5), i.e. centred. */
static void mainwin_list_scroll_into_view(GtkListBox * list)
{
	GtkScrolledWindow *scroll;
	GtkListBoxRow *row;
	GtkAdjustment *adjustment;
	GtkAllocation allocation;
	gdouble value;

	scroll = mainwin_list_scrolled(list);
	row = scroll ? gtk_list_box_get_selected_row(list) : NULL;
	if (!scroll || !row)
		return;
	adjustment = gtk_scrolled_window_get_vadjustment(scroll);
	gtk_widget_get_allocation(GTK_WIDGET(row), &allocation);
	value = allocation.y + allocation.height / 2 -
		gtk_adjustment_get_page_size(adjustment) / 2;
	gtk_adjustment_set_value(adjustment,
				 CLAMP(value,
				       gtk_adjustment_get_lower(adjustment),
				       gtk_adjustment_get_upper(adjustment) -
				       gtk_adjustment_get_page_size(adjustment)));
}

static void mainwin_list_move_selection(GtkListBox * list, gint step)
{
	GtkListBoxRow *row, *next;
	gint index, last;

	row = gtk_list_box_get_selected_row(list);
	index = row ? gtk_list_box_row_get_index(row) : 0;
	last = index;
	while (gtk_list_box_get_row_at_index(list, last + 1))
		last++;
	index = CLAMP(index + step, 0, last);
	next = gtk_list_box_get_row_at_index(list, index);
	if (next)
		gtk_list_box_select_row(list, next);
}

static void mainwin_jump_to_file_real_cb(GtkListBox * list)
{
	GtkListBoxRow *row;
	gint pos;

	row = gtk_list_box_get_selected_row(list);
	pos = mainwin_list_row_pos(row);
	if (pos < 0)
		return;
	if (get_input_playing())
		input_stop();
	playlist_set_position(pos);
	playlist_play();
	gtk_window_destroy(GTK_WINDOW(mainwin_jtf));
}

static void mainwin_jtf_set_qbtn_label(GtkListBox * list, GtkWidget * button)
{
	const char *label = _("Queue");
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(list));
	if (pos >= 0 && playlist_is_position_queued(pos))
		label = _("Unqueue");
	gtk_button_set_label(GTK_BUTTON(button), label);
}

static void mainwin_jump_to_file_row_selected(GtkListBox * list,
					      GtkListBoxRow * row,
					      gpointer cb_data)
{
	mainwin_jtf_set_qbtn_label(list, GTK_WIDGET(cb_data));
}

/* row-activated is a double click or Return - both of which used to
 * arrive as select_row with n_press == 2 or a Return keypress. */
static void mainwin_jump_to_file_row_activated(GtkListBox * list,
					       GtkListBoxRow * row,
					       gpointer cb_data)
{
	mainwin_jump_to_file_real_cb(list);
}

static gboolean mainwin_jump_to_file_keypress_cb(GtkWidget * widget,
						 WidgetEvent * event,
						 gpointer userdata)
{
	if (!event)
		return FALSE;
	if (event->keyval == GDK_KEY_Return)
	{
		mainwin_jump_to_file_real_cb(GTK_LIST_BOX(widget));
		return TRUE;
	}
	if (event->keyval == GDK_KEY_Escape)
	{
		gtk_window_destroy(GTK_WINDOW(mainwin_jtf));
		return TRUE;
	}
	return FALSE;
}

/* A "page" is ten rows: GtkCList scrolled by its visible page height,
 * which GtkListBox does not expose. */
#define MAINWIN_LIST_PAGE 10

static gboolean mainwin_jump_to_file_entry_keypress_cb(GtkWidget * widget,
						       WidgetEvent * event,
						       gpointer userdata)
{
	GtkListBox *clist = GTK_LIST_BOX(userdata);
	gboolean stop = FALSE;

	if (!event)
		return FALSE;

	switch (event->keyval)
	{
		case GDK_KEY_Return:
			mainwin_jump_to_file_real_cb(clist);
			break;
		case GDK_KEY_Escape:
			gtk_window_destroy(GTK_WINDOW(mainwin_jtf));
			break;
		case GDK_KEY_Up:
			mainwin_list_move_selection(clist, -1);
			stop = TRUE;
			break;
		case GDK_KEY_Down:
			mainwin_list_move_selection(clist, 1);
			stop = TRUE;
			break;
		case GDK_KEY_Page_Up:
			mainwin_list_move_selection(clist, -MAINWIN_LIST_PAGE);
			stop = TRUE;
			break;
		case GDK_KEY_Page_Down:
			mainwin_list_move_selection(clist, MAINWIN_LIST_PAGE);
			stop = TRUE;
			break;
		case GDK_KEY_BackSpace:
		case GDK_KEY_Delete:
			if (strlen(gtk_editable_get_text(GTK_EDITABLE(widget))) == 0)
				/* Optimization: Ignore delete keys if
				 * the string already is empty */
				stop = TRUE;
			break;
		default:
			return FALSE;
	}

	return stop;
}

static void mainwin_jump_to_file_jump_cb(GtkButton * widget, gpointer userdata)
{
	mainwin_jump_to_file_real_cb(GTK_LIST_BOX(userdata));
}

static int mainwin_jump_to_file_match(gchar * song, gchar * keys[], gint nw)
{
	gint i;

	for (i = 0; i < nw; i++)
	{
		if (!strstr(song, keys[i]))
			return 0;
	}

	return 1;
}

static gint mainwin_list_entry_compare(gconstpointer a, gconstpointer b)
{
	const MainwinListEntry *ea = *(const MainwinListEntry * const *) a;
	const MainwinListEntry *eb = *(const MainwinListEntry * const *) b;

	return strcmp(ea->title, eb->title);
}

static void mainwin_jump_to_file_edit_real(GtkWidget * widget,
					   gpointer userdata)
{
	char *key;
	GtkListBox *clist;
	GList *playlist;
	GPtrArray *entries;
	gint songnr = 0, i;
	char *words[20];
	gint nw = 0;
	char *ptr;

	PL_LOCK();
	playlist = get_playlist();
	key = g_strdup(gtk_editable_get_text(GTK_EDITABLE(widget)));
	clist = GTK_LIST_BOX(userdata);

	/* The row the rebuild has to keep selected: the one that held
	 * the selection, as clist->focus_row did. */
	gint row_to_select = -1;
	gint prev_focus = -1;

	prev_focus = mainwin_list_row_pos(gtk_list_box_get_selected_row(clist));

	/* lowercase the key string */
	g_strdown(key);

	/* Chop the key string into ' '-separeted key words */
	for (ptr = key; nw < 20; ptr = strchr(ptr, ' '))
	{
		if (!ptr)
			break;
		else if (*ptr == ' ')
		{
			while (*ptr == ' ')
			{
				*ptr = '\0';
				ptr++;
			}
			words[nw++] = ptr;
		}
		else
		{
			words[nw++] = ptr;
		}
	}

	entries = g_ptr_array_new_with_free_func(mainwin_list_entry_free);

	while (playlist)
	{
		int match = 0;
		char *title, *filename;

		title = ((PlaylistEntry *) playlist->data)->title;
		filename = ((PlaylistEntry *) playlist->data)->filename;

		if (title)
			;
		else if (strchr(filename, '/'))
			title = strrchr(filename, '/') + 1;
		else
			title = filename;

		/*
		 * Optimize a little since the delay when beginning to
		 * type is annoying.  We'll drop through if the key is
		 * zero length, and if it is a single letter, we'll
		 * take a shortcut and use strchr. This'll save us
		 * from constructing the lowercased song name to
		 * compare.
		 *
		 * These (admittedly ugly) hacks help noticeably.
		 *
		 * A further optimization would be to save the
		 * lowercased versions of the filenames rather than
		 * constructing them everytime. This'd take memory, so
		 * I won't do it this time.
		 */

		if (nw == 0 ||                           /* zero char key */
		    (nw == 1 && words[0][0] == '\0') ||  /* zero char key */
		    (nw == 1 && strlen(words[0]) == 1 && /* one char key */
		     ((title && (strchr(title, tolower(words[0][0])) ||
		      strchr(title, toupper(words[0][0])))) ||
		      strchr(filename, tolower(words[0][0])) ||
		      strchr(filename, toupper(words[0][0])))))
			match = 1;
		else if (nw == 1 && strlen(words[0]) == 1)
			match = 0;
		else
		{
			char song[256];

			/* Cook up a lowercased string that contains
			 * the filename and the (possible) title
			 */
			for (ptr = (char *) title, i = 0; ptr && *ptr && i < 254;
			     i++, ptr++)
				song[i] = tolower(*ptr);
			for (ptr = filename; *ptr && i < 254; i++, ptr++)
				song[i] = tolower(*ptr);
			song[i] = '\0';

			/* Compare the key words to the string - if
			 * all the words match, add to the clist
			 */
			match = mainwin_jump_to_file_match(song, words, nw);
		}

		if (match)
		{
			MainwinListEntry *entry;
			gint queue_pos;

			queue_pos = playlist_get_queue_position((PlaylistEntry *) playlist->data);
			entry = g_new0(MainwinListEntry, 1);
			entry->pos = songnr;
			entry->queue = queue_pos != -1 ?
				g_strdup_printf("%i", queue_pos + 1) :
				g_strdup(" ");
			entry->title = g_strdup(title);
			g_ptr_array_add(entries, entry);
		}

		songnr++;
		playlist = playlist->next;
	}

	PL_UNLOCK();

	/* GtkCList sorted its rows in place when cfg.sort_jump_to_file
	 * was set; sort the collected matches before the rows exist. */
	if (cfg.sort_jump_to_file)
		g_ptr_array_sort(entries, mainwin_list_entry_compare);

	gtk_list_box_remove_all(clist);
	for (i = 0; i < (gint) entries->len; i++)
	{
		MainwinListEntry *entry = g_ptr_array_index(entries, i);
		GtkListBoxRow *row;

		row = mainwin_list_row_new(entry->queue, entry->title,
					   entry->pos);
		/* gtk_list_box_append() sinks the row's floating
		 * reference, so the array keeps a borrowed pointer and
		 * must not free it. */
		gtk_list_box_append(clist, GTK_WIDGET(row));
		if (entry->pos == prev_focus)
			row_to_select = i;
	}
	g_ptr_array_free(entries, TRUE);

	gtk_list_box_select_row(clist, row_to_select >= 0 ?
				gtk_list_box_get_row_at_index(clist,
							     row_to_select) :
				gtk_list_box_get_row_at_index(clist, 0));

	g_free(key);
}

static void mainwin_jump_to_file_edit_cb(GtkWidget * widget, gpointer userdata)
{
	mainwin_jump_to_file_edit_real(widget, userdata);
	mainwin_list_scroll_into_view(GTK_LIST_BOX(userdata));
}

static void mainwin_jump_to_file_clist_refresh(GtkWidget * widget,
					       gpointer userdata)
{
	GtkListBox *clist = GTK_LIST_BOX(userdata);
	GtkScrolledWindow *scroll;
	GtkAdjustment *adjustment;
	gdouble value = 0;

	scroll = mainwin_list_scrolled(clist);
	if (scroll)
	{
		adjustment = gtk_scrolled_window_get_vadjustment(scroll);
		value = gtk_adjustment_get_value(adjustment);
	}
	mainwin_jump_to_file_edit_real(widget, userdata);
	if (scroll)
	{
		adjustment = gtk_scrolled_window_get_vadjustment(scroll);
		gtk_adjustment_set_value(adjustment, value);
	}
}

static void mainwin_jump_to_file_queue_toggle(gint pos, gpointer userdata)
{
	GtkWidget **data = (GtkWidget **) userdata;
	GtkEditable *edit = GTK_EDITABLE(data[0]);
	GtkListBox *clist = GTK_LIST_BOX(data[1]);
	gpointer qlist = data[2];

	playlist_queue_position(pos);
	if (strlen(gtk_editable_get_text(edit)) > 0) {
		/*
		 * XXX: It might be a good idea to add a setting such as
		 *		cfg.reset_search_on_queue or something and check for it here.
		 */
		gtk_editable_delete_text(edit, 0, -1);
	} else {
		mainwin_jump_to_file_clist_refresh(GTK_WIDGET(edit), clist);
		if (qlist != NULL)
			mainwin_queue_manager_queue_refresh(GTK_WIDGET(edit),
							    GTK_LIST_BOX(qlist));
	}
}

static void mainwin_jump_to_file_queue_cb(GtkButton * widget, gpointer userdata)
{
	GtkWidget **data = (GtkWidget **) userdata;
	GtkListBox *clist = GTK_LIST_BOX(data[1]);
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(clist));
	if (pos >= 0)
		mainwin_jump_to_file_queue_toggle(pos, userdata);
	mainwin_jtf_set_qbtn_label(clist, GTK_WIDGET(widget));
}

static void mainwin_jump_to_file_cleanup(GtkWidget * window, gpointer userdata)
{
	mainwin_widget_destroyed(window, &window);
	/* Free memory allocated for edit_clist_qlist_and_queue
	   in mainwin_jump_to_file  */
	g_free(userdata);
}

static void mainwin_jump_to_file(void)
{
	GtkWidget *vbox, *scrollwin, *clist, *sep, *bbox, *jump, *queue, *cancel, *edit, *search_label, *hbox;
	GtkListBox *list;
	/*
	 * This little bugger is because I need all these widgets in some of
	 * the signal handlers. It will be freed when the window
	 * is destroyed. Better solutions are very much welcomed.
	 */
	GtkWidget **edit_clist_qlist_and_queue = g_malloc(sizeof(GtkWidget *)*4);

	mainwin_jtf = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(mainwin_jtf), _("Jump to file"));
	gtk_window_set_transient_for(GTK_WINDOW(mainwin_jtf),
				     GTK_WINDOW(mainwin));
	g_signal_connect(mainwin_jtf, "destroy",
			 G_CALLBACK(mainwin_jump_to_file_cleanup),
			 edit_clist_qlist_and_queue);
	gtk_widget_set_margin_start(mainwin_jtf, 10);
	gtk_widget_set_margin_end(mainwin_jtf, 10);
	gtk_widget_set_margin_top(mainwin_jtf, 10);
	gtk_widget_set_margin_bottom(mainwin_jtf, 10);
	gtk_window_set_default_size(GTK_WINDOW(mainwin_jtf), 300, 350);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_window_set_child(GTK_WINDOW(mainwin_jtf), vbox);

	queue = gtk_button_new_with_label(_("Queue"));

	/* The two clist columns: a right-aligned queue number over a
	 * fixed width, then the title. */
	clist = gtk_list_box_new();
	list = GTK_LIST_BOX(clist);
	gtk_list_box_set_selection_mode(list, GTK_SELECTION_SINGLE);
	gtk_widget_set_focusable(clist, TRUE);

	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
	gtk_box_append(GTK_BOX(vbox), hbox);
	gtk_widget_set_margin_top(hbox, 3);
	gtk_widget_set_margin_bottom(hbox, 3);

	search_label = gtk_label_new(_("Search: "));
	gtk_box_append(GTK_BOX(hbox), search_label);

	edit = gtk_entry_new();
	gtk_editable_set_editable(GTK_EDITABLE(edit), TRUE);
	g_signal_connect(edit, "changed",
			 G_CALLBACK(mainwin_jump_to_file_edit_cb), clist);
	widget_connect_key(edit, mainwin_jump_to_file_entry_keypress_cb, clist);
	gtk_box_append(GTK_BOX(hbox), edit);
	gtk_widget_set_hexpand(edit, TRUE);
	gtk_widget_set_margin_start(edit, 3);
	gtk_widget_set_margin_end(edit, 3);

	/* looks messy putting them down here, but edit isn't
	   defined until just above */
	edit_clist_qlist_and_queue[0] = edit;
	edit_clist_qlist_and_queue[1] = clist;
	edit_clist_qlist_and_queue[2] = NULL;
	edit_clist_qlist_and_queue[3] = queue;

	scrollwin = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrollwin), clist);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrollwin),
				       GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_box_append(GTK_BOX(vbox), scrollwin);
	gtk_widget_set_vexpand(scrollwin, TRUE);
	gtk_widget_set_size_request(scrollwin, 330, 200);

	sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(vbox), sep);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	jump = gtk_button_new_with_label(_("Jump"));
	gtk_box_append(GTK_BOX(bbox), jump);
	g_signal_connect(jump, "clicked",
			 G_CALLBACK(mainwin_jump_to_file_jump_cb), clist);

	gtk_box_append(GTK_BOX(bbox), queue);
	g_signal_connect(queue, "clicked",
			 G_CALLBACK(mainwin_jump_to_file_queue_cb),
			 edit_clist_qlist_and_queue);

	cancel = gtk_button_new_with_label(_("Close"));
	gtk_box_append(GTK_BOX(bbox), cancel);
	g_signal_connect(cancel, "clicked",
			 G_CALLBACK(mainwin_dialog_cancel_clicked),
			 mainwin_jtf);
	gtk_window_set_default_widget(GTK_WINDOW(mainwin_jtf), jump);

	g_signal_connect(clist, "row-selected",
			 G_CALLBACK(mainwin_jump_to_file_row_selected), queue);
	g_signal_connect(clist, "row-activated",
			 G_CALLBACK(mainwin_jump_to_file_row_activated), NULL);
	widget_connect_key(clist, mainwin_jump_to_file_keypress_cb, NULL);

	/* Initial read of playlist (will take care of locking by itself) */
	mainwin_jump_to_file_edit_cb(GTK_WIDGET(edit), clist);

	gtk_list_box_select_row(list,
				gtk_list_box_get_row_at_index(list,
							      get_playlist_position()));

	gtk_window_set_modal(GTK_WINDOW(mainwin_jtf), TRUE);
	gtk_widget_show(mainwin_jtf);
	gtk_widget_grab_focus(edit);
}

static void mainwin_queue_manager_select_row_cb(GtkListBox * list,
						GtkListBoxRow * row,
						gpointer cb_data)
{
	GtkWidget **data = (GtkWidget **) cb_data;
	GtkListBox *clist = GTK_LIST_BOX(data[1]);
	GtkWidget *queue = GTK_WIDGET(data[3]);

	mainwin_jtf_set_qbtn_label(clist, queue);
}

/* Double click or Return on a search result queues it, as select_row
 * with n_press == 2 used to. */
static void mainwin_queue_manager_activate_cb(GtkListBox * list,
					      GtkListBoxRow * row,
					      gpointer cb_data)
{
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(
					   GTK_LIST_BOX(((GtkWidget **) cb_data)[1])));
	if (pos >= 0)
		mainwin_jump_to_file_queue_toggle(pos, cb_data);
	mainwin_queue_manager_select_row_cb(list, row, cb_data);
}

static gboolean mainwin_queue_manager_entry_keypress_cb(GtkWidget * widget,
							WidgetEvent * event,
							gpointer userdata)
{
	GtkWidget **data = (GtkWidget **) userdata;
	GtkListBox *clist = GTK_LIST_BOX(data[1]);
	gboolean stop = FALSE;

	if (!event)
		return FALSE;

	switch (event->keyval)
	{
		case GDK_KEY_Return:
		{
			gint pos;

			pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(clist));
			if (pos >= 0)
				mainwin_jump_to_file_queue_toggle(pos, userdata);
			break;
		}
		case GDK_KEY_Escape:
			gtk_window_destroy(GTK_WINDOW(mainwin_qm));
			break;
		case GDK_KEY_Up:
			mainwin_list_move_selection(clist, -1);
			stop = TRUE;
			break;
		case GDK_KEY_Down:
			mainwin_list_move_selection(clist, 1);
			stop = TRUE;
			break;
		case GDK_KEY_Page_Up:
			mainwin_list_move_selection(clist, -MAINWIN_LIST_PAGE);
			stop = TRUE;
			break;
		case GDK_KEY_Page_Down:
			mainwin_list_move_selection(clist, MAINWIN_LIST_PAGE);
			stop = TRUE;
			break;
		case GDK_KEY_BackSpace:
		case GDK_KEY_Delete:
			if (strlen(gtk_editable_get_text(GTK_EDITABLE(widget))) == 0)
				stop = TRUE;
			break;
		default:
			return FALSE;
	}

	return stop;
}

static void mainwin_queue_manager_queue_refresh(GtkWidget * widget,
						gpointer userdata)
{
	GtkListBox *qlist = GTK_LIST_BOX(userdata);
	GList *queue;
	GtkScrolledWindow *scroll;
	GtkAdjustment *adjustment;
	gdouble value = 0;
	gint pos = 0;
	gint row_to_select = -1;
	gint prev_focus;

	scroll = mainwin_list_scrolled(qlist);
	if (scroll)
	{
		adjustment = gtk_scrolled_window_get_vadjustment(scroll);
		value = gtk_adjustment_get_value(adjustment);
	}

	prev_focus = mainwin_list_row_pos(gtk_list_box_get_selected_row(qlist));

	PL_LOCK();

	gtk_list_box_remove_all(qlist);

	for (queue = get_queue(); queue; queue = queue->next) {
		GtkListBoxRow *row;
		char *title, *filename, *tmp_buf;

		title = ((PlaylistEntry *) queue->data)->title;
		filename = ((PlaylistEntry *) queue->data)->filename;
		if (title)
			;
		else if (strchr(filename, '/'))
			title = strrchr(filename, '/') + 1;
		else
			title = filename;

		tmp_buf = g_strdup_printf("%i", pos + 1);
		/* Row data is the queue index, which is what the
		 * Move up/Move down/Remove handlers read; the queue
		 * index is also the row index. */
		row = mainwin_list_row_new(tmp_buf, title, pos);
		g_free(tmp_buf);
		gtk_list_box_append(qlist, GTK_WIDGET(row));

		if (prev_focus != -1 &&
		    prev_focus == playlist_get_playlist_position_from_playqueue_position(pos))
			row_to_select = pos;

		++pos;
	}

	PL_UNLOCK();

	gtk_list_box_select_row(qlist, row_to_select != -1 ?
				gtk_list_box_get_row_at_index(qlist,
							     row_to_select) :
				gtk_list_box_get_row_at_index(qlist, 0));

	/* make sure we don't scroll out of the list */
	if (scroll)
	{
		adjustment = gtk_scrolled_window_get_vadjustment(scroll);
		if (value + gtk_adjustment_get_page_size(adjustment) >
		    gtk_adjustment_get_upper(adjustment))
			value = gtk_adjustment_get_upper(adjustment) -
				gtk_adjustment_get_page_size(adjustment);
		gtk_adjustment_set_value(adjustment, value);
	}
}

static void mainwin_queue_manager_reorder_real(GtkListBox * widget,
					       gint arg1, gint arg2,
					       gpointer userdata)
{
	GtkWidget **data = (GtkWidget **) userdata;
	GtkEditable *edit = GTK_EDITABLE(data[0]);
	GtkListBox *clist = GTK_LIST_BOX(data[1]);
	GtkListBox *qlist = GTK_LIST_BOX(data[2]);

	/* move and adjust qlist selection accordingly */
	playlist_queue_move(arg1, arg2);
	gtk_list_box_select_row(qlist,
				gtk_list_box_get_row_at_index(qlist, arg2));
	/* refresh qlist */
	mainwin_queue_manager_queue_refresh(GTK_WIDGET(widget), qlist);
	/* refresh clist */
	mainwin_jump_to_file_clist_refresh(GTK_WIDGET(edit), clist);
}

static void mainwin_queue_manager_move_up_cb(GtkWidget * widget,
					     gpointer userdata)
{
	GtkWidget **data = (GtkWidget **) userdata;
	GtkListBox *qlist = GTK_LIST_BOX(data[2]);
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(qlist));
	if (pos > 0)
		mainwin_queue_manager_reorder_real(qlist, pos, pos - 1,
						   userdata);
}

static void mainwin_queue_manager_move_down_cb(GtkWidget * widget,
					       gpointer userdata)
{
	GtkWidget **data = (GtkWidget **) userdata;
	GtkListBox *qlist = GTK_LIST_BOX(data[2]);
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(qlist));
	if (pos >= 0 && pos < get_playlist_queue_length() - 1)
		mainwin_queue_manager_reorder_real(qlist, pos, pos + 1,
						   userdata);
}

static void mainwin_queue_manager_remove_cb(GtkWidget * widget,
					    gpointer userdata)
{
	GtkWidget **data = (GtkWidget **) userdata;
	GtkListBox *qlist = GTK_LIST_BOX(data[2]);
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(qlist));
	if (pos >= 0)
		mainwin_jump_to_file_queue_toggle(
			playlist_get_playlist_position_from_playqueue_position(pos),
			userdata);
}

static gboolean mainwin_queue_manager_search_keypress_cb(GtkWidget * widget,
							  WidgetEvent * event,
							  gpointer userdata)
{
	if (event && event->keyval == GDK_KEY_Escape)
	{
		gtk_window_destroy(GTK_WINDOW(mainwin_qm));
		return TRUE;
	}
	return FALSE;
}

static gboolean mainwin_queue_manager_qlist_keypress_cb(GtkWidget * widget,
							WidgetEvent * event,
							gpointer userdata)
{
	if (!event)
		return FALSE;
	if (event->keyval == GDK_KEY_Escape)
	{
		gtk_window_destroy(GTK_WINDOW(mainwin_qm));
		return TRUE;
	}
	/* Delete removes the queued row, as GtkCList's Delete binding
	 * did; Return does nothing here (GtkCList's row-move binding
	 * went with it). */
	if (event->keyval == GDK_KEY_Delete)
	{
		mainwin_queue_manager_remove_cb(widget, userdata);
		return TRUE;
	}
	return FALSE;
}

void mainwin_queue_manager(void)
{
	GtkWidget *bigbox, *lbox, *vbox, *qscrollwin, *scrollwin, *qlist, *clist, *qsep, *sep, *bbox, *qbox, *queue, *cancel, *edit, *queue_label, *search_label, *hbox, *move_up, *move_down, *remove;
	/*
	 * This little bugger is because I need all these widgets in some of
	 * the signal handlers. It will be freed when the window
	 * is destroyed. Better solutions are very much welcomed.
	 */
	GtkWidget **edit_clist_qlist_and_queue = g_malloc(sizeof(GtkWidget *)*4);

	mainwin_qm = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(mainwin_qm), _("Jump to file"));
	gtk_window_set_transient_for(GTK_WINDOW(mainwin_qm),
				     GTK_WINDOW(mainwin));
	g_signal_connect(mainwin_qm, "destroy",
			 G_CALLBACK(mainwin_jump_to_file_cleanup),
			 edit_clist_qlist_and_queue);
	gtk_widget_set_margin_start(mainwin_qm, 10);
	gtk_widget_set_margin_end(mainwin_qm, 10);
	gtk_widget_set_margin_top(mainwin_qm, 10);
	gtk_widget_set_margin_bottom(mainwin_qm, 10);
	gtk_window_set_default_size(GTK_WINDOW(mainwin_qm), 600, 350);

	bigbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_window_set_child(GTK_WINDOW(mainwin_qm), bigbox);

	lbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_box_append(GTK_BOX(bigbox), lbox);
	gtk_widget_set_hexpand(lbox, TRUE);

	qsep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
	gtk_box_append(GTK_BOX(bigbox), qsep);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_box_append(GTK_BOX(bigbox), vbox);
	gtk_widget_set_hexpand(vbox, TRUE);

	queue = gtk_button_new_with_label(_("Queue"));

	qlist = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(qlist),
					GTK_SELECTION_SINGLE);
	gtk_widget_set_focusable(qlist, TRUE);
	qscrollwin = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(qscrollwin), qlist);
	queue_label = gtk_label_new(_("Queued files: "));
	gtk_box_append(GTK_BOX(lbox), queue_label);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(qscrollwin),
				       GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_box_append(GTK_BOX(lbox), qscrollwin);
	gtk_widget_set_vexpand(qscrollwin, TRUE);
	gtk_widget_set_size_request(qscrollwin, 330, 200);
	widget_connect_key(qlist, mainwin_queue_manager_qlist_keypress_cb,
			   edit_clist_qlist_and_queue);

	sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(lbox), sep);

	qbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(lbox), qbox);

	move_up = gtk_button_new_with_label(_("Move up"));
	gtk_box_append(GTK_BOX(qbox), move_up);
	g_signal_connect(move_up, "clicked",
			 G_CALLBACK(mainwin_queue_manager_move_up_cb),
			 edit_clist_qlist_and_queue);

	move_down = gtk_button_new_with_label(_("Move down"));
	gtk_box_append(GTK_BOX(qbox), move_down);
	g_signal_connect(move_down, "clicked",
			 G_CALLBACK(mainwin_queue_manager_move_down_cb),
			 edit_clist_qlist_and_queue);

	remove = gtk_button_new_with_label(_("Remove"));
	gtk_box_append(GTK_BOX(qbox), remove);
	g_signal_connect(remove, "clicked",
			 G_CALLBACK(mainwin_queue_manager_remove_cb),
			 edit_clist_qlist_and_queue);

	clist = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(clist),
					GTK_SELECTION_SINGLE);
	gtk_widget_set_focusable(clist, TRUE);
	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
	gtk_box_append(GTK_BOX(vbox), hbox);
	gtk_widget_set_margin_top(hbox, 3);
	gtk_widget_set_margin_bottom(hbox, 3);

	search_label = gtk_label_new(_("Search: "));
	gtk_box_append(GTK_BOX(hbox), search_label);

	edit = gtk_entry_new();
	gtk_editable_set_editable(GTK_EDITABLE(edit), TRUE);
	g_signal_connect(edit, "changed",
			 G_CALLBACK(mainwin_jump_to_file_edit_cb), clist);
	/* For updating the queue when people press enter */
	g_signal_connect(edit, "changed",
			 G_CALLBACK(mainwin_queue_manager_queue_refresh), qlist);
	widget_connect_key(edit, mainwin_queue_manager_entry_keypress_cb,
			   edit_clist_qlist_and_queue);
	gtk_box_append(GTK_BOX(hbox), edit);
	gtk_widget_set_hexpand(edit, TRUE);
	gtk_widget_set_margin_start(edit, 3);
	gtk_widget_set_margin_end(edit, 3);

	/* looks messy putting them down here, but edit isn't
	   defined until just above */
	edit_clist_qlist_and_queue[0] = edit;
	edit_clist_qlist_and_queue[1] = clist;
	edit_clist_qlist_and_queue[2] = qlist;
	edit_clist_qlist_and_queue[3] = queue;

	g_signal_connect(clist, "row-selected",
			 G_CALLBACK(mainwin_queue_manager_select_row_cb),
			 edit_clist_qlist_and_queue);
	g_signal_connect(clist, "row-activated",
			 G_CALLBACK(mainwin_queue_manager_activate_cb),
			 edit_clist_qlist_and_queue);
	widget_connect_key(clist, mainwin_queue_manager_search_keypress_cb,
			   NULL);

	scrollwin = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrollwin), clist);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrollwin),
				       GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_box_append(GTK_BOX(vbox), scrollwin);
	gtk_widget_set_vexpand(scrollwin, TRUE);
	gtk_widget_set_size_request(scrollwin, 330, 200);

	sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(vbox), sep);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	gtk_box_append(GTK_BOX(bbox), queue);
	g_signal_connect(queue, "clicked",
			 G_CALLBACK(mainwin_jump_to_file_queue_cb),
			 edit_clist_qlist_and_queue);

	cancel = gtk_button_new_with_label(_("Close"));
	gtk_box_append(GTK_BOX(bbox), cancel);
	g_signal_connect(cancel, "clicked",
			 G_CALLBACK(mainwin_dialog_cancel_clicked),
			 mainwin_qm);
	gtk_window_set_default_widget(GTK_WINDOW(mainwin_qm), queue);

	/* Initial read of playlist and queue */
	mainwin_jump_to_file_edit_cb(GTK_WIDGET(edit), clist);
	mainwin_queue_manager_queue_refresh(GTK_WIDGET(clist), qlist);

	gtk_list_box_select_row(GTK_LIST_BOX(clist),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(clist),
					get_playlist_position()));

	gtk_window_set_modal(GTK_WINDOW(mainwin_qm), TRUE);
	gtk_widget_show(mainwin_qm);
	gtk_widget_grab_focus(edit);
}

/* Records the player's root position. The resize adapter and the
 * ConfigureNotify branch of mainwin_xevent both call it; the hook is what
 * a plain WM move reaches, since GTK4 has no move notification of its
 * own. */
void mainwin_record_position(void)
{
	if (!gtk_widget_get_visible(mainwin))
		return;
	/* gdk_window_get_deskrelative_origin() is gone: it subtracted the
	 * screen viewport offset, which is zero on a viewport-less
	 * desktop, so the root origin is what it returned there - the
	 * call the decorated and undecorated branches both make. */
	widget_surface_root_origin(mainwin, &cfg.player_x, &cfg.player_y);
}

static gboolean mainwin_configure(GtkWidget * window, WidgetEvent *event, gpointer data)
{
	/* Fires on resize only: the move half of the old configure-event
	 * arrives through the ConfigureNotify branch of mainwin_xevent,
	 * the StructureNotify hook this comment used to ask for. Both
	 * paths record through mainwin_record_position(). */
	mainwin_record_position();
	/* The skin shape is applied while the window still exists at an
	 * intermediate size (real_show runs before the map-time grow
	 * lands), and XWayland derives the surface region from the rects
	 * it sees then; mutter keeps that pre-resize region, which crops
	 * the player to its top-left quarter. Re-applying once the
	 * resize has landed refreshes the region at the final size, the
	 * after-resize principle set_doublesize documents. */
	mainwin_set_shape_mask();
	return FALSE;
}

static void mainwin_paint(GtkDrawingArea *area, cairo_t *cr, gint width,
			  gint height, gpointer data)
{
	widget_surface_paint(cr, mainwin_bg,
			     util_to_logical_scale(cfg.doublesize + 1));
}

/* Queues the whole player for display. Replaces the set_back_pixmap() +
 * gdk_window_clear() pair: the window paints its composition surface
 * rather than relying on X's background pixmap. */
void mainwin_queue_redraw(void)
{
	widget_queue_draw_area(mainwin_area, 0, 0, 275,
			       cfg.player_shaded ? 14 : 116,
			       cfg.doublesize + 1);
}

/* Recomposes the player background over one 1x rect and queues it. The vis
 * strips draw over the background surface, so clearing them means putting
 * the skin back; they reach this through WidgetClearCb. */
static void mainwin_restore_background(gint x, gint y, gint width, gint height)
{
	cairo_t *cr;

	if (!mainwin_bg)
		return;
	cr = cairo_create(mainwin_bg);
	cairo_rectangle(cr, x, y, width, height);
	cairo_clip(cr);
	skin_draw_pixmap(cr, SKIN_MAIN, x, y, x, y, width, height);
	if (y < 14)
		mainwin_paint_titlebar(cr, mainwin_focus);
	cairo_destroy(cr);
	widget_queue_draw_area(mainwin_area, x, y, width, height,
			       cfg.doublesize + 1);
}

gint mainwin_client_event(GtkWidget *w,WidgetEvent *event, gpointer data)
{
	/* The message_type is an X11 Atom, not a GdkAtom: GTK4 removed
	 * GdkAtom. Delivery of the ClientMessage itself is xmms-gtk4-gh9's
	 * X11 plumbing - GTK4 has no client-event signal and never sends
	 * _GTK_READ_RCFILES itself. */
	static Atom atom_rcfiles = None;

	if (!atom_rcfiles)
		atom_rcfiles = XInternAtom(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
					   "_GTK_READ_RCFILES", FALSE);
	if(event->message_type == atom_rcfiles)
	{
		mainwin_queue_redraw();
		equalizerwin_queue_redraw();
		playlistwin_queue_redraw();
		return TRUE;

	}
	return FALSE;
}

/* --- ClientMessage delivery (xmms-gtk4-gh9) --------------------------
 * GTK2 delivered _GTK_READ_RCFILES through GdkWindow's client-event
 * signal, fed by a per-window X filter; GTK4 deleted both and never
 * sends the message itself. The replacement is GdkX11Display::xevent,
 * the signal GDK emits for every X event while it dispatches it - the
 * same point in the pipeline where the GTK2 filter ran, so the message
 * is taken before GDK's translators drop what they do not know. An fd
 * scan of the connection cannot do that: gdk_check_xpending() drains the
 * socket in prepare(), ahead of any fd source's poll, and the message
 * would be gone before the source ever woke (verified: an fd source at
 * G_PRIORITY_HIGH never fires for it). */

/* Exported from their files but declared nowhere: the handlers were left
 * signature-ready and unwired by xmms-gtk4-9hg, and
 * playlistwin_client_event was static until this dispatch needed it. */
extern gint playlistwin_client_event(GtkWidget *w, WidgetEvent *event, gpointer data);
extern gint equalizerwin_client_event(GtkWidget *w, WidgetEvent *event, gpointer data);

/* The toplevel's X window, or None while it has no surface. */
static Window toplevel_xid(GtkWidget *w)
{
	GdkSurface *surface;

	if (!GTK_IS_NATIVE(w))
		return None;
	surface = gtk_native_get_surface(GTK_NATIVE(w));
	if (!surface || !GDK_IS_X11_SURFACE(surface))
		return None;
	return GDK_SURFACE_XID(surface);
}

static gboolean mainwin_xevent(GdkDisplay *display, gpointer xevent_data, gpointer data)
{
	XEvent *xevent = xevent_data;
	static Atom atom_rcfiles = None;
	WidgetEvent event;

	if (xevent->type == ConfigureNotify)
	{
		Window moved = xevent->xconfigure.window;

		/* GTK4 has no move notification: the configure adapters fire
		 * on resize only (GtkDrawingArea::resize), so a plain WM move
		 * never reached the handlers that record cfg.*_x/y. This is
		 * the StructureNotify hook those comments asked for, at the
		 * same point in the pipeline where GTK2's window filter ran.
		 * The event is only the trigger: the position comes from
		 * widget_surface_root_origin(), the parent-independent root
		 * translation the resize path uses as well, because x/y in
		 * the event are parent-relative under a reparenting WM. */
		if (mainwin && toplevel_xid(mainwin) == moved)
			mainwin_record_position();
		else if (playlistwin && toplevel_xid(playlistwin) == moved)
			playlistwin_record_position();
		else if (equalizerwin && toplevel_xid(equalizerwin) == moved)
			equalizerwin_record_position();
		return FALSE;
	}

	if (xevent->type != ClientMessage)
		return FALSE;

	if (!atom_rcfiles)
		atom_rcfiles = XInternAtom(GDK_DISPLAY_XDISPLAY(display),
					   "_GTK_READ_RCFILES", FALSE);
	if (xevent->xclient.message_type != atom_rcfiles)
		return FALSE;

	memset(&event, 0, sizeof(event));
	event.type = WIDGET_EVENT_CLIENT;
	event.message_type = xevent->xclient.message_type;

	/* The handlers re-intern their own atom and redraw every window;
	 * a window that does not exist yet is skipped, which is what the
	 * GTK2 per-window filters did by not being attached yet. */
	if (mainwin)
		mainwin_client_event(mainwin, &event, NULL);
	if (playlistwin)
		playlistwin_client_event(playlistwin, &event, NULL);
	if (equalizerwin)
		equalizerwin_client_event(equalizerwin, &event, NULL);

	/* FALSE keeps GDK's own handling running, which is what the
	 * GTK2 filter's GDK_FILTER_CONTINUE meant. */
	return FALSE;
}

/* Installed once from mainwin_create_gtk(); mainwin_recreate() runs that
 * again and must not connect the signal twice. */
void mainwin_client_message_init(void)
{
	static gboolean installed = FALSE;
	GdkDisplay *display = gdk_display_get_default();

	if (installed || !display || !GDK_IS_X11_DISPLAY(display))
		return;
	installed = TRUE;
	g_signal_connect(display, "xevent", G_CALLBACK(mainwin_xevent), NULL);
}

/* Dropping on the player replaces the playlist and starts playing, which
 * is what the old "drag-data-received" handler did with
 * selection_data->data. The payload arrives as a GValue; xmms_drop_text()
 * turns it back into the newline-separated URL list that
 * playlist_ins_url_string() already understands. */
static gboolean mainwin_drop(GtkDropTarget * target, const GValue * value,
			     gdouble x, gdouble y, gpointer user_data)
{
	gchar *text = xmms_drop_text(value);

	if (!text)
		return FALSE;

	playlist_clear();
	playlist_add_url_string(text);
	playlist_play();
	g_free(text);
	return TRUE;
}

void mainwin_add_dir_handler(gchar * dir)
{
	if (cfg.filesel_path)
		g_free(cfg.filesel_path);
	cfg.filesel_path = g_strdup(dir);
	playlist_clear();
	playlist_add_dir(dir);
	playlist_play();
}

void mainwin_show_dirbrowser(void)
{
	if (!mainwin_dir_browser)
	{
		mainwin_dir_browser = xmms_create_dir_browser(_("Select directory to add:"), cfg.filesel_path, GTK_SELECTION_SINGLE, mainwin_add_dir_handler);
		g_signal_connect(mainwin_dir_browser, "destroy",
				 G_CALLBACK(mainwin_widget_destroyed),
				 &mainwin_dir_browser);
		widget_connect_key(mainwin_dir_browser, util_dialog_keypress_cb,
				   NULL);
		gtk_window_set_transient_for(GTK_WINDOW(mainwin_dir_browser), GTK_WINDOW(mainwin));
	}
	if (!gtk_widget_get_visible(mainwin_dir_browser))
		gtk_widget_show(mainwin_dir_browser);

}

void mainwin_url_ok_clicked(GtkWidget * w, GtkWidget * entry)
{
	const char *raw = gtk_editable_get_text(GTK_EDITABLE(entry));
	char *text;

	if (raw && *raw)
	{
		playlist_clear();
		/* gtk_entry_get_text() handed back the entry's own
		 * buffer, which g_strstrip() edited in place; the GTK4
		 * accessor is const, so strip a copy. */
		text = g_strdup(raw);
		g_strstrip(text);
		if (strstr(text, ":/") == NULL && text[0] != '/')
		{
			char *temp = g_strconcat("http://", text, NULL);
			playlist_add_url_string(temp);
			g_free(temp);
		}
		else
			playlist_add_url_string(text);
		playlist_play();
		g_free(text);
	}
	gtk_window_destroy(GTK_WINDOW(mainwin_url_window));
}

void mainwin_url_enqueue_clicked(GtkWidget * w, GtkWidget * entry)
{
	const char *text;

	text = gtk_editable_get_text(GTK_EDITABLE(entry));
	if (text && *text)
		playlist_add_url_string(text);
	gtk_window_destroy(GTK_WINDOW(mainwin_url_window));
}

void mainwin_show_add_url_window(void)
{
	if (mainwin_url_window)
		return;

	mainwin_url_window =
		util_create_add_url_window(_("Enter location to play:"),
					   mainwin_url_ok_clicked,
					   mainwin_url_enqueue_clicked);
	gtk_window_set_transient_for(GTK_WINDOW(mainwin_url_window),
				     GTK_WINDOW(mainwin));
	g_signal_connect(mainwin_url_window, "destroy",
			 G_CALLBACK(mainwin_widget_destroyed),
			 &mainwin_url_window);
	widget_connect_key(mainwin_url_window, util_dialog_keypress_cb, NULL);
	gtk_widget_show(mainwin_url_window);
}

void mainwin_eject_pushed(void)
{
	static GtkWidget *filebrowser;
	if (filebrowser != NULL)
	{
		mainwin_raise_widget(filebrowser);
		return;
	}
	filebrowser = util_create_filebrowser(TRUE);
	g_signal_connect(filebrowser, "destroy",
			 G_CALLBACK(mainwin_widget_destroyed), &filebrowser);
	widget_connect_key(filebrowser, util_dialog_keypress_cb, NULL);
}

void mainwin_play_pushed(void)
{
	if (get_input_paused())
	{
		input_pause();
		return;
	}
	if (get_playlist_length())
		playlist_play();
	else
		mainwin_eject_pushed();
}

void mainwin_stop_pushed(void)
{
	mainwin_clear_song_info();
	input_stop();
}

void mainwin_shuffle_pushed(gboolean toggled)
{
	mainwin_menu_sync("opt-shuffle", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_SHUFFLE, toggled);
}

void mainwin_repeat_pushed(gboolean toggled)
{
	mainwin_menu_sync("opt-repeat", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_REPEAT, toggled);
}

void mainwin_advance_pushed(gboolean toggled)
{
	/* there isn't really an advance button, but it's easier to handle
	   the advance command in the same way as the shuffle and repeat cases
	   if we pretend that there is. */
	mainwin_menu_sync("opt-npa", MAINWIN_MENU_OPTIONS, MAINWIN_OPT_NPA,
			  toggled);
}

void mainwin_pl_pushed(gboolean toggled)
{
	playlistwin_show(toggled);
}

gint mainwin_spos_frame_cb(gint pos)
{
	if (mainwin_sposition)
	{
		if (pos < 6)
			mainwin_sposition->hs_knob_nx = mainwin_sposition->hs_knob_px = 17;
		else if (pos < 9)
			mainwin_sposition->hs_knob_nx = mainwin_sposition->hs_knob_px = 20;
		else
			mainwin_sposition->hs_knob_nx = mainwin_sposition->hs_knob_px = 23;
	}
	return 1;
}

void mainwin_spos_motion_cb(gint pos)
{
	gint time;
	gchar *tmp;

	pos--;

	time = ((playlist_get_current_length() / 1000) * pos) / 12;
	if (cfg.timer_mode == TIMER_REMAINING)
	{
		time = (playlist_get_current_length() / 1000) - time;
		tmp = g_strdup_printf("-%2.2d", time / 60);
		textbox_set_text(mainwin_stime_min, tmp);
		g_free(tmp);
	}
	else
	{
		tmp = g_strdup_printf(" %2.2d", time / 60);
		textbox_set_text(mainwin_stime_min, tmp);
		g_free(tmp);
	}
	tmp = g_strdup_printf("%2.2d", time % 60);
	textbox_set_text(mainwin_stime_sec, tmp);
	g_free(tmp);
}

void mainwin_spos_release_cb(gint pos)
{
	input_seek(((playlist_get_current_length() / 1000) * (pos - 1)) / 12);
}

void mainwin_position_motioncb(gint pos)
{
	gint length, time;
	gchar *buf;

	length = playlist_get_current_length() / 1000;
	time = (length * pos) / 219;
	buf = g_strdup_printf(_("SEEK TO: %d:%-2.2d/%d:%-2.2d (%d%%)"), time / 60, time % 60, length / 60, length % 60, (length != 0) ? (time * 100) / length : 0);
	mainwin_lock_info_text(buf);
	g_free(buf);
}

void mainwin_position_releasecb(gint pos)
{
	int length, time;

	length = playlist_get_current_length() / 1000;
	time = (length * pos) / 219;
	input_seek(time);
	mainwin_release_info_text();
}

gint mainwin_volume_framecb(gint pos)
{
	return (int) rint((pos / 52.0) * 28);
}

void mainwin_adjust_volume_motion(gint v)
{
	gchar *tmp;

	setting_volume = TRUE;
	tmp = g_strdup_printf(_("VOLUME: %d%%"), v);
	mainwin_lock_info_text(tmp);
	g_free(tmp);
	if (balance < 0)
		input_set_volume(v, (v * (100 - abs(balance))) / 100);
	else if (balance > 0)
		input_set_volume((v * (100 - abs(balance))) / 100, v);
	else
		input_set_volume(v, v);
}

void mainwin_adjust_volume_release(void)
{
	mainwin_release_info_text();
	setting_volume = FALSE;
	read_volume(VOLUME_ADJUSTED);
}

void mainwin_adjust_balance_motion(gint b)
{
	char *tmp;
	gint v, pvl, pvr;

	setting_volume = TRUE;
	balance = b;
	input_get_volume(&pvl, &pvr);
	v = MAX(pvl, pvr);
	if (b < 0)
	{
		tmp = g_strdup_printf(_("BALANCE: %d%% LEFT"), -b);
		input_set_volume(v, (int) rint(((100 + b) / 100.0) * v));
	}
	else if (b == 0)
	{
		tmp = g_strdup_printf(_("BALANCE: CENTER"));
		input_set_volume(v, v);
	}
	else /* (b > 0) */
	{
		tmp = g_strdup_printf(_("BALANCE: %d%% RIGHT"), b);
		input_set_volume((int) rint(((100 - b) / 100.0) * v), v);
	}
	mainwin_lock_info_text(tmp);
	g_free(tmp);
}

void mainwin_adjust_balance_release(void)
{
	mainwin_release_info_text();
	setting_volume = FALSE;
	read_volume(VOLUME_ADJUSTED);
}

void mainwin_set_volume_slider(gint percent)
{
	hslider_set_position(mainwin_volume, (gint) rint((percent * 51) / 100.0));
}

void mainwin_set_balance_slider(gint percent)
{
	hslider_set_position(mainwin_balance, (gint) rint(((percent * 12) / 100.0) + 12));
}

void mainwin_volume_motioncb(gint pos)
{
	gint vol=(pos * 100) / 51;
	mainwin_adjust_volume_motion(vol);
	equalizerwin_set_volume_slider(vol);
}

void mainwin_volume_releasecb(gint pos)
{
	mainwin_adjust_volume_release();
}

gint mainwin_balance_framecb(gint pos)
{
	return ((abs(pos - 12) * 28) / 13);
}

void mainwin_balance_motioncb(gint pos)
{
	gint bal=((pos - 12) * 100) / 12;
	mainwin_adjust_balance_motion(bal);
	equalizerwin_set_balance_slider(bal);
}

void mainwin_balance_releasecb(gint pos)
{
	mainwin_adjust_volume_release();
}

void mainwin_set_volume_diff(gint diff)
{
	gint vl, vr, vol;
	input_get_volume(&vl, &vr);
	vol = MAX(vl,vr);
	vol = CLAMP(vol + diff, 0, 100);
	mainwin_adjust_volume_motion(vol);
	setting_volume = FALSE;
	mainwin_set_volume_slider(vol);
	equalizerwin_set_volume_slider(vol);
	read_volume(VOLUME_SET);
}

void mainwin_set_balance_diff(gint diff)
{
	gint b;
	b = CLAMP(balance + diff, -100, 100);
	mainwin_adjust_balance_motion(b);
	setting_volume = FALSE;
	mainwin_set_balance_slider(b);
	equalizerwin_set_balance_slider(b);
	read_volume(VOLUME_SET);
}

void mainwin_show(gboolean show)
{
	/* GTK2 set the General menu's "Main Window" check item and the
	 * item's callback ran real_show()/real_hide(); setting the
	 * state is silent now, so the work runs here. */
	mainwin_menu_set_checked("gen-show-main", show);
	if (show)
		mainwin_real_show();
	else
		mainwin_real_hide();
}

void mainwin_real_show(void)
{
	cfg.player_visible = TRUE;

	if (cfg.player_shaded)
		vis_clear_data(active_vis);

	mainwin_vis_set_active_vis(MAINWIN_VIS_ACTIVE_MAINWIN);
	mainwin_set_shape_mask();
	if (cfg.show_wm_decorations)
	{
		if (!pposition_broken && cfg.player_x != -1 && cfg.save_window_position)
			dock_set_uposition(mainwin, cfg.player_x, cfg.player_y);
		gtk_widget_show(mainwin);
		if (pposition_broken && cfg.player_x != -1 && cfg.save_window_position)
			dock_set_uposition(mainwin, cfg.player_x, cfg.player_y);
		return;
	}
	/* GTK2 un-shaped the window (the nullmask), resized it back to
	 * the player size and raised it. GTK4 has no shape API, so the
	 * window is mapped and raised instead; the shape half is
	 * xmms-gtk4-gh9's, like mainwin_set_shape_mask(). The startup
	 * guard the nullmask stood in for is gone: mapping a mapped
	 * window is a no-op, so the first call from main() costs
	 * nothing. */
	gtk_widget_show(mainwin);
	draw_main_window(TRUE);
	mainwin_raise_widget(mainwin);
}

void mainwin_real_hide(void)
{
/*  	if (!cfg.player_visible) */
/*  		return; */

	if (cfg.player_shaded)
	{
		svis_clear_data(mainwin_svis);
		vis_clear_data(playlistwin_vis);
	}
	/* The undecorated path used to shape the window to an empty
	 * raster (nullmask) and shrink it to 0x0, leaving an invisible
	 * mapped X window; GTK4 has no shape API, so both branches
	 * unmap the window, which is what the decorated branch already
	 * did. Applying the real rasters is xmms-gtk4-gh9's. */
	gtk_widget_hide(mainwin);
	mainwin_vis_set_active_vis(MAINWIN_VIS_ACTIVE_PLAYLISTWIN);
	cfg.player_visible = FALSE;
}

void mainwin_songname_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
		case MAINWIN_SONGNAME_FILEINFO:
			playlist_fileinfo_current();
			break;
		case MAINWIN_SONGNAME_JTF:
			mainwin_jump_to_file();
			break;
		case MAINWIN_SONGNAME_JTT:
			mainwin_jump_to_time();
			break;
		case MAINWIN_SONGNAME_SCROLL:
			cfg.autoscroll = mainwin_menu_get_checked("song-autoscroll");
			textbox_set_scroll(mainwin_info, cfg.autoscroll);
			break;
	}
}

void mainwin_options_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
	case MAINWIN_OPT_PREFS:
		show_prefs_window();
		break;
	case MAINWIN_OPT_SKIN:
		show_skin_window();
		break;
	case MAINWIN_OPT_RELOADSKIN:
		reload_skin();
		break;
	case MAINWIN_OPT_SHUFFLE:
	{
		gboolean shuffle;
		shuffle = mainwin_menu_get_checked("opt-shuffle");
		tbutton_set_toggled(mainwin_shuffle, shuffle);
		playlist_set_shuffle(shuffle);
		break;
	}
	case MAINWIN_OPT_REPEAT:
		cfg.repeat = mainwin_menu_get_checked("opt-repeat");
		tbutton_set_toggled(mainwin_repeat, cfg.repeat);
		break;
	case MAINWIN_OPT_TELAPSED:
		set_timer_mode_menu_cb(TIMER_ELAPSED);
		break;
	case MAINWIN_OPT_TREMAINING:
		set_timer_mode_menu_cb(TIMER_REMAINING);
		break;
	case MAINWIN_OPT_TDISPLAY:
		cfg.timer_minutes_only = mainwin_menu_get_checked("opt-timer-display");
		break;
	case MAINWIN_OPT_ALWAYS:
		mainwin_menurow->mr_always_selected = mainwin_menu_get_checked("opt-always-on-top");
		cfg.always_on_top = mainwin_menurow->mr_always_selected;
		draw_widget(mainwin_menurow);
		hint_set_always(cfg.always_on_top);
		break;
	case MAINWIN_OPT_STICKY:
		cfg.sticky = mainwin_menu_get_checked("opt-sticky");
		hint_set_sticky(cfg.sticky);
		break;
	case MAINWIN_OPT_WS:
		mainwin_set_shade_menu_cb(mainwin_menu_get_checked("opt-main-shade"));
		break;
	case MAINWIN_OPT_PWS:
		playlistwin_set_shade_menu_cb(mainwin_menu_get_checked("opt-playlist-shade"));
		break;
	case MAINWIN_OPT_EQWS:
		equalizerwin_set_shade_menu_cb(mainwin_menu_get_checked("opt-eq-shade"));
		break;
	case MAINWIN_OPT_DOUBLESIZE:
		mainwin_menurow->mr_doublesize_selected = mainwin_menu_get_checked("opt-double-size");
		draw_widget(mainwin_menurow);
		set_doublesize(mainwin_menurow->mr_doublesize_selected);
		break;
	case MAINWIN_OPT_EASY_MOVE:
		cfg.easy_move = mainwin_menu_get_checked("opt-easy-move");
		break;
	case MAINWIN_OPT_NPA:
		cfg.no_playlist_advance = mainwin_menu_get_checked("opt-npa");
	}
}

void mainwin_vis_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
	case MAINWIN_VIS_ANALYZER:
	case MAINWIN_VIS_SCOPE:
	case MAINWIN_VIS_OFF:
		mainwin_vis_set_type_menu_cb(action - MAINWIN_VIS_ANALYZER);
		break;
	case MAINWIN_VIS_ANALYZER_NORMAL:
	case MAINWIN_VIS_ANALYZER_FIRE:
	case MAINWIN_VIS_ANALYZER_VLINES:
		mainwin_vis_set_analyzer_mode(action - MAINWIN_VIS_ANALYZER_NORMAL);
		break;
	case MAINWIN_VIS_ANALYZER_LINES:
	case MAINWIN_VIS_ANALYZER_BARS:
		mainwin_vis_set_analyzer_type(action - MAINWIN_VIS_ANALYZER_LINES);
		break;
	case MAINWIN_VIS_ANALYZER_PEAKS:
		cfg.analyzer_peaks = mainwin_menu_get_checked("vis-analyzer-peaks");
		break;
	case MAINWIN_VIS_SCOPE_DOT:
	case MAINWIN_VIS_SCOPE_LINE:
	case MAINWIN_VIS_SCOPE_SOLID:
		cfg.scope_mode = action - MAINWIN_VIS_SCOPE_DOT;
		break;
	case MAINWIN_VIS_VU_NORMAL:
	case MAINWIN_VIS_VU_SMOOTH:
		cfg.vu_mode = action - MAINWIN_VIS_VU_NORMAL;
		break;
	case MAINWIN_VIS_REFRESH_FULL:
	case MAINWIN_VIS_REFRESH_HALF:
	case MAINWIN_VIS_REFRESH_QUARTER:
	case MAINWIN_VIS_REFRESH_EIGHTH:
		mainwin_vis_set_refresh(action - MAINWIN_VIS_REFRESH_FULL);
		break;
	case MAINWIN_VIS_AFALLOFF_SLOWEST:
	case MAINWIN_VIS_AFALLOFF_SLOW:
	case MAINWIN_VIS_AFALLOFF_MEDIUM:
	case MAINWIN_VIS_AFALLOFF_FAST:
	case MAINWIN_VIS_AFALLOFF_FASTEST:
		mainwin_vis_set_afalloff(action - MAINWIN_VIS_AFALLOFF_SLOWEST);
		break;
	case MAINWIN_VIS_PFALLOFF_SLOWEST:
	case MAINWIN_VIS_PFALLOFF_SLOW:
	case MAINWIN_VIS_PFALLOFF_MEDIUM:
	case MAINWIN_VIS_PFALLOFF_FAST:
	case MAINWIN_VIS_PFALLOFF_FASTEST:
		mainwin_vis_set_pfalloff(action - MAINWIN_VIS_PFALLOFF_SLOWEST);
		break;
	case MAINWIN_VIS_PLUGINS:
		show_prefs_window();
		prefswin_show_vis_plugins_page();
		break;
	}
}

void mainwin_general_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
	case MAINWIN_GENERAL_ABOUT:
		show_about_window();
		break;
	case MAINWIN_GENERAL_PLAYFILE:
		mainwin_eject_pushed();
		break;
	case MAINWIN_GENERAL_PLAYDIRECTORY:
		mainwin_show_dirbrowser();
		break;
	case MAINWIN_GENERAL_PLAYLOCATION:
		mainwin_show_add_url_window();
		break;
	case MAINWIN_GENERAL_FILEINFO:
		playlist_fileinfo_current();
		break;
	case MAINWIN_GENERAL_SHOWMWIN:
		if (mainwin_menu_get_checked("gen-show-main"))
			mainwin_real_show();
		else
			mainwin_real_hide();
		break;
	case MAINWIN_GENERAL_SHOWPLWIN:
		if (mainwin_menu_get_checked("gen-show-playlist"))
			playlistwin_real_show();
		else
			playlistwin_real_hide();
		break;
	case MAINWIN_GENERAL_SHOWEQWIN:
		if (mainwin_menu_get_checked("gen-show-eq"))
			equalizerwin_real_show();
		else
			equalizerwin_real_hide();
		break;
	case MAINWIN_GENERAL_PREV:
		playlist_prev();
		break;
	case MAINWIN_GENERAL_PLAY:
		mainwin_play_pushed();
		break;
	case MAINWIN_GENERAL_PAUSE:
		input_pause();
		break;
	case MAINWIN_GENERAL_STOP:
		mainwin_stop_pushed();
		break;
	case MAINWIN_GENERAL_NEXT:
		playlist_next();
		break;
	case MAINWIN_GENERAL_STOPFADE:
		break;
	case MAINWIN_GENERAL_BACK5SEC:
		if (get_input_playing() && playlist_get_current_length() != -1)
			input_seek((((input_get_time() / 1000) - 5 >= 0) ? (input_get_time() / 1000) - 5 : 0));
		break;
	case MAINWIN_GENERAL_FWD5SEC:
		if (get_input_playing() && playlist_get_current_length() != -1)
			input_seek(((((input_get_time() / 1000) + 5) < (playlist_get_current_length() / 1000)) ? ((input_get_time() / 1000) + 5) : ((playlist_get_current_length() / 1000) - 1)));
		break;
	case MAINWIN_GENERAL_START:
		playlist_set_position(0);
		break;
	case MAINWIN_GENERAL_BACK10:
		playlist_set_position((((get_playlist_position() - 10) >= 0) ? get_playlist_position() - 10 : 0));
		break;
	case MAINWIN_GENERAL_FWD10:
		playlist_set_position((((get_playlist_position() + 10) < get_playlist_length())? (get_playlist_position() + 10) : (get_playlist_length() - 1)));
		break;
	case MAINWIN_GENERAL_JTT:
		mainwin_jump_to_time();
		break;
	case MAINWIN_GENERAL_JTF:
		mainwin_jump_to_file();
		break;
	case MAINWIN_GENERAL_CQUEUE:
		playlist_clear_queue();
		break;
	case MAINWIN_GENERAL_EXIT:
		mainwin_quit_cb();
		break;
	}
}

void mainwin_mr_change(MenuRowItem i)
{
	switch (i)
	{
		case MENUROW_NONE:
			mainwin_set_info_text();
			break;
		case MENUROW_OPTIONS:
			mainwin_lock_info_text(_("OPTIONS MENU"));
			break;
		case MENUROW_ALWAYS:
			if (!hint_always_on_top_available())
			{
				if (mainwin_menurow->mr_always_selected)
					mainwin_lock_info_text(_("DISABLE ALWAYS ON TOP (N/A)"));
				else
					mainwin_lock_info_text(_("ENABLE ALWAYS ON TOP (N/A)"));
			}
			else if (mainwin_menurow->mr_always_selected)
				mainwin_lock_info_text(_("DISABLE ALWAYS ON TOP"));
			else
				mainwin_lock_info_text(_("ENABLE ALWAYS ON TOP"));
			break;
		case MENUROW_FILEINFOBOX:
			mainwin_lock_info_text(_("FILE INFO BOX"));
			break;
		case MENUROW_DOUBLESIZE:
			if (mainwin_menurow->mr_doublesize_selected)
				mainwin_lock_info_text(_("DISABLE DOUBLESIZE"));
			else
				mainwin_lock_info_text(_("ENABLE DOUBLESIZE"));
			break;
		case MENUROW_VISUALIZATION:
			mainwin_lock_info_text(_("VISUALIZATION MENU"));
			break;
	}
}

void mainwin_mr_release(MenuRowItem i)
{
	WidgetEvent event;

	/* gdk_window_get_pointer(NULL, ...) is gone: ask GDK where the
	 * pointer is now, the same way the drag handlers do. */
	memset(&event, 0, sizeof(event));
	widget_event_update_pointer(mainwin, &event);

	switch (i)
	{
		case MENUROW_OPTIONS:
			util_menu_popup(mainwin_options_menu, event.x_root,
					event.y_root);
			break;
		case MENUROW_ALWAYS:
			mainwin_menu_sync("opt-always-on-top",
					  MAINWIN_MENU_OPTIONS,
					  MAINWIN_OPT_ALWAYS,
					  mainwin_menurow->mr_always_selected);
			break;
		case MENUROW_FILEINFOBOX:
			playlist_fileinfo_current();
			break;
		case MENUROW_DOUBLESIZE:
			mainwin_menu_sync("opt-double-size",
					  MAINWIN_MENU_OPTIONS,
					  MAINWIN_OPT_DOUBLESIZE,
					  mainwin_menurow->mr_doublesize_selected);
			break;
		case MENUROW_VISUALIZATION:
			util_menu_popup(mainwin_vis_menu, event.x_root,
					event.y_root);
			break;
		case MENUROW_NONE:
			break;
	}
	mainwin_release_info_text();
}

#define VOLSET_DISP_TIMES 5

void read_volume(gint when)
{
	int vl, vr, b, v;
	static int pvl = 0, pvr = 0, times = VOLSET_DISP_TIMES;
	static gboolean changing = FALSE;

	input_get_volume(&vl, &vr);
	if (when == VOLSET_STARTUP)
	{
		vl = CLAMP(vl, 0, 100);
		vr = CLAMP(vr, 0, 100);
		pvl = vl;
		pvr = vr;
		v = MAX(vl,vr);
		if(vl > vr)
			b = (gint) rint(((gdouble) vr / vl) * 100) - 100;
		else if(vl < vr)
			b = 100 - (gint) rint(((gdouble) vl / vr) * 100);
		else
			b = 0;

		balance = b;
		mainwin_set_volume_slider(v);
		equalizerwin_set_volume_slider(v);
		mainwin_set_balance_slider(b);
		equalizerwin_set_balance_slider(b);
		return;
	}

	else if (when == VOLSET_UPDATE)
	{
		if (vl == -1 || vr == -1)
			return;

		if (setting_volume)
		{
			pvl = vl;
			pvr = vr;
			return;
		}
		else if (pvr == vr && pvl == vl && changing)
		{
			if (times < VOLSET_DISP_TIMES)
				times++;
			else
			{
				mainwin_release_info_text();
				changing = FALSE;
			}
		}
		else if (pvr != vr || pvl != vl)
		{
			gchar *tmp;

			v = MAX(vl,vr);
			if(vl > vr)
				b = (gint) rint(((gdouble) vr / vl) * 100) - 100;
			else if(vl < vr)
				b = 100 - (gint) rint(((gdouble) vl / vr) * 100);
			else
				b = 0;

			if (MAX(vl, vr) != MAX(pvl, pvr))
				tmp = g_strdup_printf(_("VOLUME: %d%%"), v);
			else
			{
				if (vl > vr)
				{
					tmp = g_strdup_printf(_("BALANCE: %d%% LEFT"), -b);
				}
				else if (vr == vl)
					tmp = g_strdup_printf(_("BALANCE: CENTER"));
				else /* (vl < vr) */
				{
					tmp = g_strdup_printf(_("BALANCE: %d%% RIGHT"), b);
				}
			}
			mainwin_lock_info_text(tmp);
			g_free(tmp);

			pvr = vr;
			pvl = vl;
			times = 0;
			changing = TRUE;
			mainwin_set_volume_slider(v);
			equalizerwin_set_volume_slider(v);

			/*
			 * Don't change the balance slider if the volume has been
			 * set to zero.  The balance can be anything, and our best
			 * guess is what is was before.
			 */
			if (v > 0)
			{
				balance = b;
				mainwin_set_balance_slider(b);
				equalizerwin_set_balance_slider(b);
			}
		}
	}
	else if(when == VOLUME_ADJUSTED)
	{
		pvl = vl;
		pvr = vr;
	}
	else if(when == VOLUME_SET)
	{
		times = 0;
		changing = TRUE;
		pvl = vl;
		pvr = vr;
	}

}

void create_popups(void)
{
	mainwin_build_menus();

	/* Initial states, read from the config. GTK2's CHECK_SET() set
	 * each item and gtk_check_menu_item_set_active() ran the item's
	 * callback whenever the state changed, so a config value that
	 * differed from the ItemFactory default also ran the handler -
	 * that is how the shuffle button, the WM hints and a shaded
	 * startup got applied. mainwin_menu_sync() keeps exactly that,
	 * and the defaults are the states build_menus() starts from:
	 * unchecked toggles and Time Elapsed. */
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

/* The window icon in increasing sizes, published as _NET_WM_ICON so that
 * panels pick a size-matched rendition instead of upscaling the 16x16
 * pixmap the legacy WM hints carry. Created once, smallest first. */

static GList *mainwin_icon_pixbufs (void)
{
	static gchar **xpms[] =
		{ xmms_mini_xpm, xmms_icon_32_xpm, xmms_icon_48_xpm,
		  xmms_icon_64_xpm, xmms_icon_128_xpm, NULL };
	static GList *pixbufs = NULL;
	gint i;

	if (!pixbufs)
		for (i = 0; xpms[i]; i++)
		{
			GdkPixbuf *pixbuf = gdk_pixbuf_new_from_xpm_data (
				(const char **) xpms[i]);

			if (pixbuf)
				pixbufs = g_list_append (pixbufs, pixbuf);
		}
	return pixbufs;
}

/* Scales one colour channel into a TrueColor visual's mask layout. */
static unsigned long mainwin_visual_channel(unsigned char value, unsigned long mask)
{
	unsigned long remaining = mask;
	int bits = 0, shift = 0;

	if (!mask)
		return 0;
	while (!(remaining & 1))
	{
		remaining >>= 1;
		shift++;
	}
	while (remaining & 1)
	{
		remaining >>= 1;
		bits++;
	}
	return ((unsigned long) value * ((1UL << bits) - 1) / 255) << shift;
}

/* _NET_WM_ICON: one CARDINAL32 block per size - width, height, then
 * width*height pixels in 0xAARRGGBB order (EWMH). This is what
 * gdk_window_set_icon_list() wrote; GTK4 has no icon-list API. */
static void mainwin_set_net_wm_icon(Display *dpy, Window xwin)
{
	GList *node;
	GArray *data = g_array_new(FALSE, FALSE, sizeof(glong));

	for (node = mainwin_icon_pixbufs(); node; node = node->next)
	{
		GdkPixbuf *pixbuf = node->data;
		gint width = gdk_pixbuf_get_width(pixbuf);
		gint height = gdk_pixbuf_get_height(pixbuf);
		gint n_channels = gdk_pixbuf_get_n_channels(pixbuf);
		gboolean has_alpha = gdk_pixbuf_get_has_alpha(pixbuf);
		gint rowstride = gdk_pixbuf_get_rowstride(pixbuf);
		const guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);
		glong w = width, h = height;
		gint x, y;

		g_array_append_val(data, w);
		g_array_append_val(data, h);
		for (y = 0; y < height; y++)
		{
			const guchar *row = pixels + y * rowstride;

			for (x = 0; x < width; x++)
			{
				const guchar *p = row + x * n_channels;
				glong argb = has_alpha ? p[3] : 0xff;

				argb = (argb << 24) | ((glong) p[0] << 16) |
					((glong) p[1] << 8) | p[2];
				g_array_append_val(data, argb);
			}
		}
	}

	XChangeProperty(dpy, xwin, XInternAtom(dpy, "_NET_WM_ICON", FALSE),
			XA_CARDINAL, 32, PropModeReplace,
			(unsigned char *) data->data, data->len);
	g_array_free(data, TRUE);
}

/* The legacy icon path: KWM_WIN_ICON (icon + mask drawable pair, the
 * property this function used to write by hand) and the WM_HINTS icon
 * pixmap/mask pair gdk_window_set_icon() set. The mini icon's XPM has no
 * "None" colour, so its mask is solid; a transparent pixel would clear
 * the bit, which is what GDK2's mask did with "None". */
static void mainwin_set_legacy_icons(Display *dpy, Window xwin)
{
	static Pixmap icon_pixmap = None;
	static Pixmap mask_pixmap = None;
	GdkPixbuf *mini;
	Window root = DefaultRootWindow(dpy);
	int screen = DefaultScreen(dpy);
	XImage *image;
	XWMHints *wm_hints;
	GC gc;
	gulong property[2];
	Atom atom;
	gint width, height, n_channels, rowstride, x, y;
	gboolean has_alpha;
	const guchar *pixels;

	mini = gdk_pixbuf_new_from_xpm_data((const char **) xmms_mini_xpm);
	if (!mini)
		return;
	width = gdk_pixbuf_get_width(mini);
	height = gdk_pixbuf_get_height(mini);
	n_channels = gdk_pixbuf_get_n_channels(mini);
	rowstride = gdk_pixbuf_get_rowstride(mini);
	has_alpha = gdk_pixbuf_get_has_alpha(mini);
	pixels = gdk_pixbuf_get_pixels(mini);

	if (icon_pixmap == None)
	{
		image = XCreateImage(dpy, DefaultVisual(dpy, screen),
				      DefaultDepth(dpy, screen), ZPixmap, 0,
				      NULL, width, height, 32, 0);
		if (image)
		{
			image->data = g_malloc0(image->bytes_per_line * height);
			for (y = 0; y < height; y++)
			{
				const guchar *row = pixels + y * rowstride;

				for (x = 0; x < width; x++)
				{
					const guchar *p = row + x * n_channels;

					XPutPixel(image, x, y,
						  mainwin_visual_channel(p[0], DefaultVisual(dpy, screen)->red_mask) |
						  mainwin_visual_channel(p[1], DefaultVisual(dpy, screen)->green_mask) |
						  mainwin_visual_channel(p[2], DefaultVisual(dpy, screen)->blue_mask));
				}
			}
			icon_pixmap = XCreatePixmap(dpy, root, width, height,
						    DefaultDepth(dpy, screen));
			gc = XCreateGC(dpy, icon_pixmap, 0, NULL);
			XPutImage(dpy, icon_pixmap, gc, image, 0, 0, 0, 0,
				  width, height);
			XFreeGC(dpy, gc);
			XDestroyImage(image);
		}

		/* Depth-1 mask, X11 bitmap order: first pixel of a byte is
		 * the most significant bit. */
		{
			gint row_bytes = (width + 7) / 8;
			gchar *bits = g_malloc0(row_bytes * height);

			for (y = 0; y < height; y++)
			{
				const guchar *row = pixels + y * rowstride;

				for (x = 0; x < width; x++)
				{
					const guchar *p = row + x * n_channels;
					gboolean opaque = !has_alpha || p[3];

					if (opaque)
						bits[y * row_bytes + (x >> 3)] |= 0x80 >> (x & 7);
				}
			}
			mask_pixmap = XCreateBitmapFromData(dpy, root, bits,
							    width, height);
			g_free(bits);
		}
	}
	g_object_unref(mini);

	if (icon_pixmap == None || mask_pixmap == None)
		return;

	atom = XInternAtom(dpy, "KWM_WIN_ICON", FALSE);
	property[0] = icon_pixmap;
	property[1] = mask_pixmap;
	XChangeProperty(dpy, xwin, atom, atom, 32, PropModeReplace,
			(unsigned char *) property, 2);

	wm_hints = XGetWMHints(dpy, xwin);
	if (!wm_hints)
		wm_hints = XAllocWMHints();
	if (wm_hints)
	{
		wm_hints->flags |= IconPixmapHint | IconMaskHint;
		wm_hints->icon_pixmap = icon_pixmap;
		wm_hints->icon_mask = mask_pixmap;
		XSetWMHints(dpy, xwin, wm_hints);
		XFree(wm_hints);
	}
}

/* The window icon used to be four GTK2 calls: a GdkPixmap+mask from
 * xmms_mini_xpm written as KWM_WIN_ICON, gdk_window_set_icon() (the
 * WM_HINTS icon), gdk_window_set_icon_list() (_NET_WM_ICON) and
 * gdk_window_set_icon_name(). GTK4 kept only the name, so the rest is
 * X property work on the native surface. */

/* Writes the explicit icon properties on the native surface; FALSE when
 * the window has no X11 surface. */
static gboolean mainwin_write_icons(GtkWidget *win)
{
	GdkSurface *surface;
	Display *dpy;
	Window xwin;

	surface = gtk_native_get_surface(GTK_NATIVE(win));
	if (!surface || !GDK_IS_X11_SURFACE(surface))
		return FALSE;
	dpy = GDK_DISPLAY_XDISPLAY(gdk_surface_get_display(surface));
	xwin = GDK_SURFACE_XID(surface);

	mainwin_set_net_wm_icon(dpy, xwin);
	mainwin_set_legacy_icons(dpy, xwin);
	return TRUE;
}

/* Last writer wins: GTK4 rewrites WM_HINTS as part of mapping - with
 * the icon-name renditions when an icon name is set, clearing the icon
 * hints otherwise (verified against GTK 4.22.4: the map signal handlers
 * already see GTK4's write) - so the app re-applies its icons after
 * every map. _NET_WM_ICON comes back too: GTK4 does not republish it at
 * map, but re-applying keeps both properties in the app's hands. */
static void mainwin_map_icons(GtkWidget *win, gpointer data)
{
	(void) data;
	mainwin_write_icons(win);
}

static void mainwin_set_icon (GtkWidget *win)
{
	/* gtk_window_set_icon_name() publishes GTK4's own 12-rendition
	 * _NET_WM_ICON synchronously from the setter (not at map time,
	 * and it does not republish at map/hide/show), so it runs first
	 * and the explicit 5-icon property written next is the last
	 * writer before the map (tests/test-app-icon). The map handler
	 * re-applies both after GTK4's map-time WM_HINTS write. */
	gtk_window_set_icon_name(GTK_WINDOW(win), PACKAGE);
	mainwin_write_icons(win);
	g_signal_connect(win, "map", G_CALLBACK(mainwin_map_icons), NULL);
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

static void mainwin_create_gtk(void)
{
	mainwin = gtk_window_new();
	dock_window_list = dock_add_window(dock_window_list, mainwin);
	/* gtk_window_set_policy(resizable, allow_shrink, allow_grow):
	 * GTK2 honoured only the resizable flag, and the player window
	 * is not user-resizable - its own drag resizes it.
	 * gtk_widget_set_app_paintable() is gone: the drawing area
	 * below paints its content. */
	gtk_window_set_resizable(GTK_WINDOW(mainwin), FALSE);
	gtk_window_set_title(GTK_WINDOW(mainwin), "XMMS");
	if (!cfg.show_wm_decorations)
		gtk_window_set_decorated(GTK_WINDOW(mainwin), FALSE);

	/* GTK4 has no event masks: controllers receive their events
	 * regardless, so gtk_widget_set_events() is gone. */
	if (cfg.player_x != -1 && cfg.save_window_position)
		dock_set_uposition(mainwin, cfg.player_x, cfg.player_y);
	/* The player window renders through one GtkDrawingArea: widgets
	 * compose into mainwin_bg at 1x and this scales it to the skin
	 * scale on paint. It replaces set_back_pixmap(). */
	mainwin_area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(mainwin_area),
				       mainwin_paint, NULL, NULL);
	gtk_window_set_child(GTK_WINDOW(mainwin), mainwin_area);

	gtk_widget_realize(mainwin);

	/* gtk_window_set_wmclass() is gone in GTK4, which derives
	 * WM_CLASS from the program name; the reference set it through
	 * gtk_window_set_wmclass(mainwin, "XMMS_Player", "xmms"), so the
	 * realized window gets the class hint as direct Xlib here. The
	 * launcher's StartupWMClass=xmms matches on it. */
	{
		GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(mainwin));

		if (surface)
		{
			XClassHint class_hint = { "XMMS_Player", "xmms" };

			XSetClassHint(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
				      GDK_SURFACE_XID(surface), &class_hint);
		}
	}

	mainwin_set_icon(mainwin);
	util_set_cursor(mainwin);

	util_set_default_window_size(GTK_WINDOW(mainwin), PLAYER_WIDTH,
				     PLAYER_HEIGHT);
	mainwin_install_accelerators();

	g_signal_connect(mainwin, "destroy", G_CALLBACK(mainwin_destroy),
			 NULL);
	/* The GTK2 event signals are replaced by the WidgetEvent adapters
	 * (widget.c). They sit on the window in bubble phase, so the
	 * events targeted at the drawing area reach them exactly as the
	 * old signals did. The configure adapter hangs on the drawing
	 * area, because GTK4 has no configure-event and the size now
	 * comes from GtkDrawingArea::resize. There is no client-event
	 * signal under GTK4: GTK4 never sends _GTK_READ_RCFILES itself,
	 * and delivery of the message is wired here by
	 * mainwin_client_message_init() (xmms-gtk4-gh9's Xlib scan of
	 * the connection). */
	widget_connect_click(mainwin, mainwin_press, mainwin_release, NULL);
	widget_connect_motion(mainwin, mainwin_motion, NULL);
	widget_connect_scroll(mainwin, mainwin_scroll_event, NULL);
	widget_connect_key(mainwin, mainwin_keypress, NULL);
	widget_connect_focus(mainwin, mainwin_focus_in, mainwin_focus_out, NULL);
	widget_connect_configure(mainwin_area, mainwin_configure, NULL);
	xmms_drop_dest_set(mainwin, G_CALLBACK(mainwin_drop));
	mainwin_client_message_init();

	/* gdk_window_set_group() made the player the leader of its own
	 * window group; GTK4 manages window groups internally and has
	 * no equivalent to set. */
	mainwin_queue_redraw();
}

void mainwin_create(void)
{
	mainwin_bg = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 275, 116);
	mainwin_create_gtk();
	mainwin_create_widgets();
}

void mainwin_recreate(void)
{
	g_signal_handlers_disconnect_by_func(mainwin, mainwin_destroy, NULL);
	dock_window_list = g_list_remove(dock_window_list, mainwin);
	/* Any menu popover is a child of a window and dies with it;
	 * util.c tracks its popover through a weak pointer, so the next
	 * pop builds a fresh one on the new window. */
	gtk_window_destroy(GTK_WINDOW(mainwin));
	mainwin_create_gtk();
	mainwin_set_shape_mask();
	draw_main_window(TRUE);
}


void set_timer_mode(TimerMode mode)
{
	/* GTK2 checked the mode's radio item through CHECK_SET(), whose
	 * callback stored the mode. The radio state is the item's enum,
	 * so convert the TimerMode on the way in. */
	mainwin_menu_sync_radio("opt-timer", MAINWIN_MENU_OPTIONS,
				mode == TIMER_ELAPSED ? MAINWIN_OPT_TELAPSED :
				MAINWIN_OPT_TREMAINING);
}

static void set_timer_mode_menu_cb(TimerMode mode)
{
	cfg.timer_mode = mode;
}

static void output_failed(void)
{
	static GtkWidget *infobox;
	if (!infobox)
	{
		infobox = xmms_show_message(
			_("Couldn't open audio"),
			_("Please check that:\n\n"
			  "Your soundcard is configured properly\n"
			  "You have the correct output plugin selected\n"
			  "No other program is blocking the soundcard"),
			_("OK"), FALSE, NULL, NULL);
		g_signal_connect(infobox, "destroy",
				 G_CALLBACK(mainwin_widget_destroyed), &infobox);
	}
	else
	{
		/* gdk_window_raise() is gone; XRaiseWindow stacks
		 * without the focus change gtk_window_present() makes. */
		GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(infobox));

		if (surface)
			XRaiseWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
				     GDK_SURFACE_XID(surface));
	}

}

gint idle_func(gpointer data)
{
	gint time, t, length;
	gchar stime_prefix, *tmp;
	static gboolean waiting = FALSE;
	static gint count = 0;

	static GTimer *pause_timer = NULL;

	if (get_input_playing())
	{
		/* GDK_THREADS_ENTER/LEAVE are gone: GTK4 has no GTK lock
		 * to take around the drawing and socket calls this timer
		 * makes (xmms-gtk4-9hg). */
		vis_playback_start();
		time = input_get_time();
		if (time == -1)
		{
			if(cfg.pause_between_songs)
			{
				gint timeleft;
				if(!waiting)
				{
					if(!pause_timer)
						pause_timer = g_timer_new();
					else
						g_timer_reset(pause_timer);
					waiting = TRUE;
				}
				timeleft = cfg.pause_between_songs_time -
					(gint)g_timer_elapsed(pause_timer, NULL);
				number_set_number(mainwin_10min_num, timeleft / 600);
				number_set_number(mainwin_min_num, (timeleft / 60) % 10);
				number_set_number(mainwin_10sec_num, (timeleft / 10) % 6);
				number_set_number(mainwin_sec_num, timeleft % 10);
				if (!mainwin_sposition->hs_pressed)
				{
					char temp[3];

					sprintf(temp,"%2.2d", timeleft / 60);
					textbox_set_text(mainwin_stime_min, temp);
					sprintf(temp,"%2.2d", timeleft % 60);
					textbox_set_text(mainwin_stime_sec, temp);
				}

				playlistwin_set_time(timeleft*1000, 0, TIMER_ELAPSED);
			}

			if(!cfg.pause_between_songs ||
			   g_timer_elapsed(pause_timer,NULL) >=
			   cfg.pause_between_songs_time)
			{
				playlist_eof_reached();
				waiting = FALSE;
			}
		}
		else if (time == -2)
		{
			output_failed();
			mainwin_stop_pushed();
		}
		else
		{
			length = playlist_get_current_length();
			playlistwin_set_time(time, length, cfg.timer_mode);
			input_update_vis(time);

			if (cfg.timer_mode == TIMER_REMAINING)
			{
				if (length != -1)
				{
					number_set_number(mainwin_minus_num, 11);
					t = length - time;
					stime_prefix = '-';
				}
				else
				{
					number_set_number(mainwin_minus_num, 10);
					t = time;
					stime_prefix = ' ';
				}
			}
			else
			{
				number_set_number(mainwin_minus_num, 10);
				t = time;
				stime_prefix = ' ';
			}
			t /= 1000;

			if (!cfg.timer_minutes_only)
			{
				/*
				 * Show the time in the format HH:MM when we
				 * have more than 100 minutes.
				 */
				if (t >= 100 * 60)
					t /= 60;
				number_set_number(mainwin_10min_num, t / 600);
				number_set_number(mainwin_min_num, (t / 60) % 10);
				number_set_number(mainwin_10sec_num, (t / 10) % 6);
				number_set_number(mainwin_sec_num, t % 10);
			}
			else
			{
				/*
				 * Show the time in the format MMM:SS when
				 * cfg.timer_minutes_only = TRUE.
				 */
				if ( ((t/(100*60)) % 10) > 0 )
				{
					number_set_number(mainwin_minus_num, (t / (100 * 60)) % 10);
				}
				number_set_number(mainwin_10min_num, (t / (10 * 60)) % 10);
				number_set_number(mainwin_min_num, (t / 60) % 10);
				number_set_number(mainwin_10sec_num, (t / 10) % 6);
				number_set_number(mainwin_sec_num, t % 10);
			}

			if (!mainwin_sposition->hs_pressed)
			{
				tmp = g_strdup_printf("%c%2.2d", stime_prefix, t / 60);
				textbox_set_text(mainwin_stime_min, tmp);
				g_free(tmp);

				tmp = g_strdup_printf("%2.2d", t % 60);
				textbox_set_text(mainwin_stime_sec, tmp);
				g_free(tmp);
			}

			time /= 1000;
			length /= 1000;
			if (length > 0)
			{
				if (time > length)
				{
					hslider_set_position(mainwin_position, 219);
					hslider_set_position(mainwin_sposition, 13);
				}
				else
				{
					hslider_set_position(mainwin_position, (time * 219) / length);
					hslider_set_position(mainwin_sposition, ((time * 12) / length) + 1);
				}
			}
			else
			{
				hslider_set_position(mainwin_position, 0);
				hslider_set_position(mainwin_sposition, 1);
			}
		}

		if(time != -1)
			waiting = FALSE;
	}
	else
	{
		vis_playback_stop();
	}


	check_ctrlsocket();

	draw_main_window(mainwin_force_redraw);
	if(!count)
	{
		read_volume(VOLSET_UPDATE);
		count = 10;
	}
	else
		count--;
	mainwin_force_redraw = FALSE;
	draw_playlist_window(FALSE);
	draw_equalizer_window(FALSE);

	if (mainwin_title_text)
	{
		pthread_mutex_lock(&title_mutex);
		mainwin_update_song_info();
		gtk_window_set_title(GTK_WINDOW(mainwin), mainwin_title_text);
		g_free(mainwin_title_text);
		mainwin_title_text = NULL;
		pthread_mutex_unlock(&title_mutex);
		playlistwin_update_list();
	}

	return TRUE;

}

static struct option long_options[] =
{
	{"help", 0, NULL, 'h'},
	{"session", 1, NULL, 'n'},
	{"rew", 0, NULL, 'r'},
	{"play", 0, NULL, 'p'},
	{"pause", 0, NULL, 'u'},
	{"play-pause", 0, NULL, 't'},
	{"stop", 0, NULL, 's'},
	{"fwd", 0, NULL, 'f'},
	{"enqueue", 0, NULL, 'e'},
	{"queue", 0, NULL, 'Q'},
	{"toggle-shuffle", 2, NULL, 'S'},
	{"toggle-repeat", 2, NULL, 'R'},
	{"toggle-advance", 2, NULL, 'A'},
	{"show-main-window", 0, NULL, 'm'},
	{"version", 0, NULL, 'v'},
	{"quit", 0, NULL, 'q'},
	{"sm-client-id", 1, NULL, 'i'},
	{0, 0, 0, 0}
};

void display_usage(void)
{
	fprintf(stderr, _("Usage: xmms [options] [files] ...\n\n"
			  "Options:\n"
			  "--------\n"));
	fprintf(stderr, "\n  -h, --help			");
	/* I18N: -h, --help switch */
	fprintf(stderr, _("Display this text and exit."));
	fprintf(stderr, "\n  -n, --session			");
	/* I18N: -n, --session switch */
	fprintf(stderr, _("Select XMMS session (Default: 0)"));
	fprintf(stderr, "\n  -r, --rew			");
	/* I18N: -r, --rew switch */
	fprintf(stderr, _("Skip backwards in playlist"));
	fprintf(stderr, "\n  -p, --play			");
	/* I18N: -p, --play switch */
	fprintf(stderr, _("Start playing current playlist"));
	fprintf(stderr, "\n  -u, --pause			");
	/* I18N: -u, --pause switch */
	fprintf(stderr, _("Pause current song"));
	fprintf(stderr, "\n  -s, --stop			");
	/* I18N: -s, --stop switch */
	fprintf(stderr, _("Stop current song"));
	fprintf(stderr, "\n  -t, --play-pause		");
	/* I18N: -t, --play-pause switch */
	fprintf(stderr, _("Pause if playing, play otherwise"));
	fprintf(stderr, "\n  -f, --fwd			");
	/* I18N: -f, --fwd switch */
	fprintf(stderr, _("Skip forward in playlist"));
	fprintf(stderr, "\n  -e, --enqueue			");
	/* I18N: -e, --enqueue switch */
	fprintf(stderr, _("Don't clear the playlist"));
	fprintf(stderr, "\n  -Q, --queue			");
	/* I18N: -Q, --queue switch */
	fprintf(stderr, _("Add file(s) to playlist and queue"));
	fprintf(stderr, "\n\n  -S, --toggle-shuffle%-10s", _("[=SWITCH]"));
	/* I18N: -S, --toggle-shuffle switch */
	fprintf(stderr, _("Toggle the 'shuffle' flag."));
	/* I18N: Only "SWITCH" may be translated */
	fprintf(stderr, "\n  -R, --toggle-repeat%-11s", _("[=SWITCH]"));
	/* I18N: -R, --toggle-repeat switch */
	fprintf(stderr, _("Toggle the 'repeat' flag."));
	/* I18N: Only "SWITCH" may be translated */
	fprintf(stderr, "\n  -A, --toggle-advance%-10s", _("[=SWITCH]"));
	/* I18N: -A, --toggle-advance switch */
	fprintf(stderr, _("Toggle the 'no playlist advance' flag."));
	fprintf(stderr, "\n\n  ");
	/* I18N: "on" and "off" is not translated. */
	fprintf(stderr, _("SWITCH may be either 'on' or 'off'\n"));
	fprintf(stderr, "\n  -m, --show-main-window	");
	/* I18N: -m, --show-main-window switch */
	fprintf(stderr, _("Show the main window."));
	fprintf(stderr, "\n  -i, --sm-client-id		");
	/* I18N: -i, --sm-client-id switch */
	fprintf(stderr, _("Previous session ID"));
	fprintf(stderr, "\n  -v, --version			");
	/* I18N: -v, --version switch */
	fprintf(stderr, _("Print version number and exit."));
	fprintf(stderr, "\n  -q, --quit			");
	/* I18N: -q, --quit switch */
	fprintf(stderr, _("Close remote session."));
	fprintf(stderr, "\n\n");
	fprintf(stderr, "Report bugs to http://bugs.xmms.org\n");

	exit(0);
}

struct cmdlineopt {
	GList *filenames;
	int session;
	gboolean play, stop, pause, fwd, rew, play_pause;
	gboolean toggle_shuffle, toggle_repeat, toggle_advance;
	gboolean enqueue, queue, mainwin, remote, quit;
	char *shuffle, *repeat, *advance;
	char *previous_session_id;
};

void parse_cmd_line(int argc, char **argv, struct cmdlineopt *opt)
{
	int c, i;
	char *filename;

	memset(opt, 0, sizeof(struct cmdlineopt));
	opt->session = -1;
	while ((c = getopt_long(argc, argv, "hn:rpusfeQS::R::A::mi:vtq", long_options, NULL)) != -1)
	{
		switch (c)
		{
			case 'h':
				display_usage();
				break;
			case 'n':
				opt->session = atoi(optarg);
				break;
			case 'r':
				opt->rew = TRUE;
				break;
			case 'p':
				opt->play = TRUE;
				break;
			case 'u':
				opt->pause = TRUE;
				break;
			case 's':
				opt->stop = TRUE;
				break;
			case 'f':
				opt->fwd = TRUE;
				break;
			case 't':
				opt->play_pause = TRUE;
				break;
			case 'S':
				opt->toggle_shuffle = TRUE;
				if(optarg)
					opt->shuffle = g_strdup(optarg);
				break;
			case 'R':
				opt->toggle_repeat = TRUE;
				if(optarg)
					opt->repeat = g_strdup(optarg);
				break;
				break;
			case 'A':
				opt->toggle_advance = TRUE;
				if(optarg)
					opt->advance = g_strdup(optarg);
				break;
				break;
			case 'm':
				opt->mainwin = TRUE;
				break;
			case 'e':
				opt->enqueue = TRUE;
				break;
			case 'Q':
				opt->queue = TRUE;
				break;
			case 'v':
				printf("%s %s\n", PACKAGE, VERSION);
				exit(0);
				break;
			case 'i':
				opt->previous_session_id = g_strdup(optarg);
				break;
			case 'q':
				opt->quit = TRUE;
				break;
		}
	}
	for (i = optind; i < argc; i++)
	{
		if (argv[i][0] == '/' || strstr(argv[i], "://"))
			filename = g_strdup(argv[i]);
		else
		{
			char *tmp = g_get_current_dir();
			filename = g_strconcat(tmp, "/", argv[i], NULL);
			g_free(tmp);
		}
		opt->filenames = g_list_prepend(opt->filenames, filename);
	}
	opt->filenames = g_list_reverse(opt->filenames);
}

void handle_cmd_line_options(struct cmdlineopt *opt, gboolean remote)
{
	int i;

	if (opt->session == -1)
	{
		if (!remote)
			opt->session = ctrlsocket_get_session_id();
		else
			opt->session = 0;
	}

	if (opt->filenames != NULL)
	{
		GList *node;
		int pos = 0;

		if ((opt->enqueue && opt->play) || (opt->queue && !opt->play))
			pos = xmms_remote_get_playlist_length (opt->session);
		if (!opt->enqueue && !opt->queue)
			xmms_remote_playlist_clear(opt->session);
		xmms_remote_playlist_add(opt->session, opt->filenames);
		node = opt->filenames;
		while (node)
		{
			g_free(node->data);
			node = g_list_next(node);
		}
		g_list_free(opt->filenames);
		if (opt->queue && !opt->play &&
		    xmms_remote_get_playlist_length (opt->session) > pos) {
			for(i=pos;i<xmms_remote_get_playlist_length(opt->session);i++)
				xmms_remote_playqueue_add(opt->session, i);
		}
		if (opt->enqueue && opt->play &&
		    xmms_remote_get_playlist_length (opt->session) > pos)
			xmms_remote_set_playlist_pos (opt->session, pos);
		if (!opt->enqueue && !opt->queue)
			xmms_remote_play(opt->session);
	}
	if (opt->rew)
		xmms_remote_playlist_prev(opt->session);
	if (opt->play)
		xmms_remote_play(opt->session);
	if (opt->pause)
		xmms_remote_pause(opt->session);
	if (opt->stop)
		xmms_remote_stop(opt->session);
	if (opt->fwd)
		xmms_remote_playlist_next(opt->session);
	if (opt->play_pause)
		xmms_remote_play_pause(opt->session);
	if (opt->toggle_shuffle)
	{
		if (opt->shuffle)
		{
			if (g_strcasecmp(opt->shuffle, "on") == 0)
			{
				if(!xmms_remote_is_shuffle(opt->session))
		 			xmms_remote_toggle_shuffle(opt->session);
			}
			else if (g_strcasecmp(opt->shuffle, "off") == 0)
			{
				if(xmms_remote_is_shuffle(opt->session))
		 			xmms_remote_toggle_shuffle(opt->session);
			}
			else
				/*
				 * I18N: "on" and "off" is not
				 * translated.
				 */
				fprintf(stderr, _("Value '%s' not understood, "
						  "must be either 'on' or "
						  "'off'.\n"), opt->shuffle);
		}
		else
		{
			xmms_remote_toggle_shuffle(opt->session);
		}
	}
	if (opt->toggle_repeat)
	{
		if (opt->repeat)
		{
			if (g_strcasecmp(opt->repeat, "on") == 0)
			{
				if(!xmms_remote_is_repeat(opt->session))
		 			xmms_remote_toggle_repeat(opt->session);
			}
			else if (g_strcasecmp(opt->repeat, "off") == 0)
			{
				if(xmms_remote_is_repeat(opt->session))
		 			xmms_remote_toggle_repeat(opt->session);
			}
			else
				fprintf(stderr, _("Value '%s' not understood, "
						  "must be either 'on' or "
						  "'off'.\n"), opt->repeat);
		}
		else
		{
			xmms_remote_toggle_repeat(opt->session);
		}
	}
	if (opt->toggle_advance)
	{
		if (opt->advance)
		{
			if (g_strcasecmp(opt->advance, "on") == 0)
			{
				if(!xmms_remote_is_advance(opt->session))
		 			xmms_remote_toggle_advance(opt->session);
			}
			else if (g_strcasecmp(opt->advance, "off") == 0)
			{
				if(xmms_remote_is_advance(opt->session))
		 			xmms_remote_toggle_advance(opt->session);
			}
			else
				fprintf(stderr, _("Value '%s' not understood, must be either 'on' or 'off'.\n"), opt->advance);
		}
		else
		{
			xmms_remote_toggle_advance(opt->session);
		}
	}
	if (opt->mainwin)
		xmms_remote_main_win_toggle(opt->session, TRUE);
	if (opt->quit)
		xmms_remote_quit(opt->session);
}

void segfault_handler(int sig)
{
	printf(_("\nSegmentation fault\n\n"
		 "You've probably found a bug in XMMS, please visit\n"
		 "http://bugs.xmms.org and fill out a bug report.\n\n"));
	exit(1);
}

/* The probe asks the WM where it puts a window: shaped to nothing so it
 * never shows, requested at (0,0), then read back. GTK4 has no
 * configure-event to hang the answer on, so check_pposition() watches
 * the window's position on the X server instead - the same fact
 * pposition_configure() read from the configure event. A WM that left
 * the probe anywhere but (0,0) is what pposition_broken records. */
void check_pposition(void)
{
	GtkWidget *window;
	GdkSurface *surface;
	GdkDisplay *display;
	Display *dpy;
	Window xwin, root, child;
	XClassHint class_hint;
	gint64 deadline;
	int root_x, root_y;

	window = gtk_window_new();
	gtk_widget_realize(window);

	surface = gtk_native_get_surface(GTK_NATIVE(window));
	if (!surface || !GDK_IS_X11_SURFACE(surface))
	{
		gtk_window_destroy(GTK_WINDOW(window));
		return;
	}
	display = gdk_surface_get_display(surface);
	dpy = GDK_DISPLAY_XDISPLAY(display);
	xwin = GDK_SURFACE_XID(surface);
	root = gdk_x11_display_get_xrootwindow(display);

	/* The request the WM has to honour: placed at (0,0), 1x1, without
	 * decorations, under a WM_CLASS placement rules can match.
	 * gtk_window_set_wmclass() is gone, so the class goes through
	 * XSetClassHint. */
	XMoveWindow(dpy, xwin, 0, 0);
	gtk_window_set_default_size(GTK_WINDOW(window), 1, 1);
	gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
	class_hint.res_name = "XMMS_Player";
	class_hint.res_class = "xmms";
	XSetClassHint(dpy, xwin, &class_hint);

	/* An empty bounding shape keeps the probe invisible - the all-zero
	 * 1-bit mask GDK2 shaped it with. */
	XShapeCombineRectangles(dpy, xwin, ShapeBounding, 0, 0, NULL, 0,
				ShapeSet, Unsorted);

	gtk_widget_show(window);

	/* Bounded settle loop: process the main context like the
	 * g_main_iteration() spin this replaced, and watch the position
	 * land. No WM (or one that honours (0,0)) means the probe never
	 * moves and pposition_broken stays FALSE, which is what an
	 * unhonoured configure failing to arrive did before. */
	deadline = g_get_monotonic_time() + G_USEC_PER_SEC / 4;
	while (g_get_monotonic_time() < deadline)
	{
		while (g_main_iteration(FALSE))
			;

		if (XTranslateCoordinates(dpy, xwin, root, 0, 0,
					  &root_x, &root_y, &child) &&
		    (root_x != 0 || root_y != 0))
		{
			pposition_broken = TRUE;
			break;
		}
		g_usleep(1000);
	}

	gtk_window_destroy(GTK_WINDOW(window));
}

#if 0

/* xmms-gtk4-gh9: dead X11 session-management code. A GdkFilterFunc
 * delivers a GdkEvent by contract and gdk_window_add_filter has no GTK4
 * equivalent, so this signature keeps GdkEvent - it is the one remaining
 * GdkEvent* in xmms/, inside #if 0, owned by the X11 ticket. */
static GdkFilterReturn save_yourself_filter(GdkXEvent *xevent, GdkEvent *event, gpointer data)
{
	Atom save_yourself, protocols;

	save_yourself = gdk_atom_intern("WM_SAVE_YOURSELF", FALSE);
	protocols = gdk_atom_intern("WM_PROTOCOLS", FALSE);

	if (((XEvent*)xevent)->type == ClientMessage)
	{
		XClientMessageEvent *cme = (XClientMessageEvent*) xevent;
		if (cme->message_type == protocols &&
		    (Atom) cme->data.l[0] == save_yourself)
		{
			save_config();
			XSetCommand(GDK_DISPLAY(),
				    GDK_WINDOW_XWINDOW(mainwin->window),
				    restart_argv, restart_argc);
			return GDK_FILTER_REMOVE;
		}
	}

	return GDK_FILTER_CONTINUE;
}
#endif

static void enable_x11r5_session_management(int argc, char **argv)
{
	/*
	 * X11R5 Session Management
	 *
	 * Most of xmms' options does not make sense when we are
	 * restarted, so we drop them all.
	 */

	/* GdkAtom save_yourself; */
	/* Atom *temp, *temp2; */
	/* int i, n; */

	restart_argc = 1;
	restart_argv = g_malloc(sizeof (char *));
	restart_argv[0] = g_strdup(argv[0]);

	/* GDK_DISPLAY()/GDK_WINDOW_XWINDOW() are gone; the X11R5
	 * restart command goes out through the native surface. */
	XSetCommand(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
		    GDK_SURFACE_XID(gtk_native_get_surface(GTK_NATIVE(mainwin))),
		    restart_argv, restart_argc);
#if 0
	save_yourself = gdk_atom_intern("WM_SAVE_YOURSELF", FALSE);

	/*
	 * It would be easier if we could call gdk_add_client_message_filter()
	 * here but GDK only allows one filter per message and want's to
	 * filter "WM_PROTOCOLS" itself.
	 */
	gdk_window_add_filter(mainwin->window, save_yourself_filter, NULL);
	if (XGetWMProtocols(GDK_DISPLAY(), GDK_WINDOW_XWINDOW(mainwin->window), &temp, &n))
	{
		for (i = 0; i < n; i++)
			if (temp[i] == save_yourself)
				return;
		temp2 = g_new(Atom, n + 1);
		for (i = 0; i < n; i++)
			temp2[i] = temp[i];
		temp2[i] = save_yourself;
		XSetWMProtocols(GDK_DISPLAY(), GDK_WINDOW_XWINDOW(mainwin->window), temp2, n + 1);
		if (n > 0)
			XFree(temp);
		g_free(temp2);
	}
	else
		XSetWMProtocols(GDK_DISPLAY(), GDK_WINDOW_XWINDOW(mainwin->window), &save_yourself, 1);
#endif
}

/* Startup skin scale for this session, or 0 when no decision signal
 * exists. An explicit skin_scale coefficient (>= 1) in the config
 * overrides every automatic signal; otherwise the strongest automatic
 * signal (display resolution vs. Xft.dpi) decides, and only when
 * skin_autoscale has not opted out. */
/* gdk_screen_width()/gdk_screen_height() are gone; the primary
 * monitor's geometry is the screen size the startup scale decisions
 * were made from. */
static void mainwin_screen_size(gint * width, gint * height)
{
	GdkDisplay *display;
	GdkMonitor *monitor;
	GdkRectangle geometry;

	display = gdk_display_get_default();
	monitor = display ?
		g_list_model_get_item(gdk_display_get_monitors(display), 0) :
		NULL;
	if (!monitor)
	{
		*width = XMMS_SKIN_BASE_WIDTH;
		*height = XMMS_SKIN_BASE_HEIGHT;
		return;
	}
	gdk_monitor_get_geometry(monitor, &geometry);
	*width = geometry.width;
	*height = geometry.height;
	g_object_unref(monitor);
}

static gint startup_skin_scale(void)
{
	if (cfg.skin_scale >= 1.0)
		return util_skin_scale_for_coefficient(cfg.skin_scale);
	if (cfg.skin_autoscale)
	{
		gint width, height;

		mainwin_screen_size(&width, &height);
		return util_skin_scale_for_display(width, height,
						   util_get_xft_dpi());
	}
	return 0;
}

/* First run: center the window group on the screen. The player
 * anchors the group in device pixels; the equalizer and playlist
 * offsets seeded by read_config() are 1x-relative to the player, and
 * the autoscaled-start resnap places them flush at the startup scale
 * (player + equalizer on top, playlist spanning their combined width
 * below). */
static void first_run_layout(gint scale)
{
	gint width, height, x, y;

	mainwin_screen_size(&width, &height);
	x = (width - (2 * 275) * scale) / 2;
	y = (height - (116 + cfg.playlist_height) * scale) / 2;

	if (x < 0)
		x = 0;
	if (y < 0)
		y = 0;

	cfg.player_x = x;
	cfg.player_y = y;
	cfg.equalizer_x = x + 275;
	cfg.equalizer_y = y;
	cfg.playlist_x = x;
	cfg.playlist_y = y + 116;
}

int main(int argc, char **argv)
{
	gboolean skin_autoscaled = FALSE;
	gint scale;
	char *filename;
	const char *sm_client_id;
	struct cmdlineopt options;
#if defined(HAVE_SCHED_SETSCHEDULER) && defined(HAVE_SCHED_GET_PRIORITY_MAX)
	struct sched_param sparam;
#endif

#ifdef ENABLE_NLS
	bindtextdomain(PACKAGE, LOCALEDIR);
	textdomain(PACKAGE);
#endif

	signal(SIGPIPE, SIG_IGN); /* for controlsocket.c */
	signal(SIGSEGV, segfault_handler);
	/* g_thread_init() has been a no-op since GLib 2.32 and
	 * g_thread_supported() has been the constant 1 for as long, so
	 * threads are already initialised on any GLib this GTK4 build can
	 * ship against. The old "GLib does not support threads" abort
	 * could never fire, and g_thread_init() is no longer exported by
	 * libglib at all, which is why the call is gone. */
	setlocale(LC_ALL, "");

	parse_cmd_line(argc, argv, &options);

#ifdef HAVE_SRANDOMDEV
	srandomdev();
#else
	{
		int fd = open("/dev/urandom", O_RDONLY);
		if (fd != -1)
		{
			char randtable[RANDTABLE_SIZE];
			read(fd, randtable, RANDTABLE_SIZE);
			initstate(time(NULL), randtable, RANDTABLE_SIZE);
			close(fd);
		}
		else
			srandom(time(NULL));
	}
#endif

	read_config();

#if defined(HAVE_SCHED_SETSCHEDULER) && defined(HAVE_SCHED_GET_PRIORITY_MAX)
	if (cfg.use_realtime)
	{
		sparam.sched_priority = sched_get_priority_max(SCHED_RR);
		sched_setscheduler(0, SCHED_RR, &sparam);
	}
#endif
	if (geteuid() == 0)
		setuid(getuid());

	/* The UI drives Xlib directly (raise, iconify, hints, dock), so
	 * restrict GDK to the X11 backend: in a Wayland session GTK would
	 * otherwise open a Wayland display and every one of those calls
	 * would get no X connection to work with. */
	gdk_set_allowed_backends("x11");

	if (!gtk_init_check())
	{
		if (argc < 2)
			g_log(NULL, G_LOG_LEVEL_CRITICAL, "Unable to open display");
		handle_cmd_line_options(&options, TRUE);
		exit(0);
	}

	make_xmms_dir();
	if (options.session != -1 || !setup_ctrlsocket())
	{
		handle_cmd_line_options(&options, TRUE);
		exit(0);
	}

	if (options.quit)
		return 0;

	/* The gdk_rgb_* module, default visual and default colormap
	 * setup that used to live here went with GdkPixmap: skin art is
	 * decoded straight into ARGB32 surfaces now. */

	/* The GTK 1.2 version check is gone: configure refuses to build
	 * against anything older than GTK 4.10. */

	check_wm_hints();
	check_pposition();

	sm_client_id = sm_init(argc, argv, options.previous_session_id);
	/* gdk_set_sm_client_id() moved to the X11 backend. */
	gdk_x11_set_sm_client_id(sm_client_id);
	/* Adopt the scale the display calls for: either the resolution
	 * is well above the QHD baseline (e.g. a 32" 4K panel) or
	 * Xft.dpi reports a desktop scale that the compositor leaves
	 * XWayland unscaled for (GNOME/mutter). When a decision signal
	 * exists it is authoritative in both directions — a scale of 2
	 * doubles the windows before creation exactly like the
	 * persisted DoubleSize startup path, and a scale of 1 clears a
	 * stale doublesize=TRUE saved by an earlier doubled session.
	 * Only with no signal at all (skin_autoscale=FALSE and no
	 * skin_scale override) is the persisted bit honored unchanged.
	 * skin_autoscale=FALSE opts out of the automatic signals
	 * persistently (e.g. under KWin, which already upscales X11
	 * clients), while an explicit skin_scale coefficient wins over
	 * both. Done before window creation. */
	scale = startup_skin_scale();
	if (scale > 0)
	{
		cfg.doublesize = scale - 1;
		if (scale >= 2)
			skin_autoscaled = TRUE;
	}
	/* A config that has never set playlist_font_scale gets the value
	 * that keeps the font on its native rung for whatever scale this
	 * display picked. An explicit value is the user's and stays. */
	if (!playlist_font_scale_from_config)
		cfg.playlist_font_scale =
			util_playlist_font_scale_for_skin_scale(cfg.doublesize + 1);
	/* The DoubleSize toggle switches between 1x and this scale. */
	skin_scale_target = (cfg.doublesize >= 1) ? cfg.doublesize + 1 : 2;
	if (xmms_first_run)
		first_run_layout(cfg.doublesize + 1);
	mainwin_create();

	/* GTK4 has no rc files: the gtkrc parse that used to live here
	 * is gone with gtk_rc_parse(). */

	init_plugins();

	playlistwin_create();
	equalizerwin_create();
	if (skin_autoscaled)
	{
		/* Saved positions and sizes are consistent at 1x; the
		 * windows just came up doubled.  Reconstruct the 1x
		 * geometry as the pre-rescale state so the dock chain
		 * starts flush at the doubled scale. */
		DockGeom main_old, eq_old, pl_old;

		main_old.x = cfg.player_x;
		main_old.y = cfg.player_y;
		main_old.w = 275;
		main_old.h = cfg.player_shaded ? 14 : 116;
		eq_old.x = cfg.equalizer_x;
		eq_old.y = cfg.equalizer_y;
		eq_old.w = 275;
		eq_old.h = cfg.equalizer_shaded ? 14 : 116;
		pl_old.x = cfg.playlist_x;
		pl_old.y = cfg.playlist_y;
		pl_old.w = cfg.playlist_width;
		pl_old.h = cfg.playlist_shaded ? 14 : cfg.playlist_height;
		resnap_dock_group(&main_old, &eq_old, &pl_old,
				  cfg.eq_doublesize_linked);
	}
	init_skins();
	load_skin(cfg.skin);
	create_popups();
	create_prefs_window();
	util_read_menu_rc();
	read_volume(VOLSET_STARTUP);

	filename = g_strconcat(g_get_home_dir(), "/.xmms/xmms.m3u", NULL);
	playlist_load(filename);
	g_free(filename);
	playlist_set_position(cfg.playlist_position);
	start_ctrlsocket();
	handle_cmd_line_options(&options, FALSE);
	mainwin_set_info_text();

	gtk_widget_show(mainwin);
	if (pposition_broken && cfg.player_x != -1 && cfg.save_window_position)
		dock_set_uposition(mainwin, cfg.player_x, cfg.player_y);

	if (!cfg.player_visible && (cfg.playlist_visible || cfg.equalizer_visible))
		mainwin_real_hide();
	else
		mainwin_show(TRUE);
	if (cfg.playlist_visible)
		playlistwin_show(TRUE);
	if (cfg.equalizer_visible)
		equalizerwin_show(TRUE);

	draw_main_window(TRUE);

	mainwin_timeout_tag = g_timeout_add(10, idle_func, NULL);
	playlist_start_get_info_thread();

	enable_x11r5_session_management(argc, argv);
	/* gtk_main() is gone; it only ran the default main context,
	 * which is what this loop does. Nothing ever returns from it:
	 * every exit path goes through mainwin_quit_cb() -> exit(). */
	{
		GMainLoop *loop = g_main_loop_new(NULL, FALSE);

		g_main_loop_run(loop);
		g_main_loop_unref(loop);
	}

	return 0;
}

#if 0
/* xmms.desktop comment */
char *comment = _("X Multimedia System");
#endif
