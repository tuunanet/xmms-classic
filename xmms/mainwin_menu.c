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

static GSimpleActionGroup *menu_actions = NULL;
MenuRow *mainwin_menurow;

void mainwin_menu_create_row(void)
{
	mainwin_menurow = create_menurow(&mainwin_wlist, mainwin_bg, 10, 22, 304, 0, 304, 44, mainwin_mr_change, mainwin_mr_release, SKIN_TITLEBAR);
	mainwin_menurow->mr_doublesize_selected = (cfg.doublesize != 0);
	mainwin_menurow->mr_always_selected = cfg.always_on_top;
}

GSimpleActionGroup *mainwin_menu_action_group(void)
{
	return menu_actions;
}

void mainwin_menu_set_action_group(GSimpleActionGroup *group)
{
	menu_actions = group;
}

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

void mainwin_menu_plain_cb(GSimpleAction * action, GVariant * parameter,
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
	g_simple_action_set_state(action, g_variant_new_boolean(on));
	mainwin_menu_dispatch(MAINWIN_MENU_OF(data), MAINWIN_ITEM_OF(data));
}

static void mainwin_menu_radio_cb(GSimpleAction * action, GVariant * parameter,
				  gpointer data)
{
	if (!parameter)
		return;
	g_simple_action_set_state(action,
				  g_variant_new_int32(g_variant_get_int32(parameter)));
	mainwin_menu_dispatch(MAINWIN_MENU_OF(data),
			      (guint) g_variant_get_int32(parameter));
}

static GAction *mainwin_menu_action(const gchar * name)
{
	GAction *action;

	if (!menu_actions)
		return NULL;
	action = g_action_map_lookup_action(G_ACTION_MAP(menu_actions),
					    name);
	return action;
}

gboolean mainwin_menu_get_checked(const gchar * name)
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

void mainwin_menu_sync(const gchar * name, guint menu, guint item,
			      gboolean checked)
{
	gboolean was = mainwin_menu_get_checked(name);

	mainwin_menu_set_checked(name, checked);
	if (was != checked)
		mainwin_menu_dispatch(menu, item);
}

void mainwin_menu_sync_radio(const gchar * name, guint menu, gint value)
{
	gint was = mainwin_menu_get_radio(name);

	mainwin_menu_set_radio(name, value);
	if (was != value)
		mainwin_menu_dispatch(menu, (guint) value);
}

void mainwin_widget_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

void mainwin_menu_append(GMenu * menu, const gchar * label,
				const gchar * action, gint target)
{
	GMenuItem *item = g_menu_item_new(label, action);

	if (target >= 0)
		g_menu_item_set_attribute_value(item, "target",
						g_variant_new_int32(target));
	g_menu_append_item(menu, item);
	g_object_unref(item);
}

void mainwin_menu_add(const gchar * name, guint menu, guint item,
			     GCallback activate, const GVariantType * state_type,
			     gint initial)
{
	GSimpleAction *action;

	if (!strncmp(name, "mw.", 3))
		name += 3;

	if (state_type)
	{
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
	g_action_map_add_action(G_ACTION_MAP(menu_actions),
				G_ACTION(action));
	g_object_unref(action);
}

void mainwin_menu_add_toggle(const gchar * name, guint menu, guint item)
{
	mainwin_menu_add(name, menu, item,
			 G_CALLBACK(mainwin_menu_toggle_cb),
			 G_VARIANT_TYPE_BOOLEAN, FALSE);
}

void mainwin_menu_add_radio(const gchar * name, guint menu, gint initial)
{
	mainwin_menu_add(name, menu, 0,
			 G_CALLBACK(mainwin_menu_radio_cb),
			 G_VARIANT_TYPE_INT32, initial);
}

typedef struct
{
	const gchar *accel;
	const gchar *action;
	gint target;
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

	if (!menu_actions)
		return TRUE;
	if (!strncmp(name, "mw.", 3))
		name += 3;
	g_action_group_activate_action(G_ACTION_GROUP(menu_actions),
				       name,
				       accel->target >= 0 ?
				       g_variant_new_int32(accel->target) :
				       NULL);
	return TRUE;
}

void mainwin_install_accelerators(void)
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
		gtk_shortcut_controller_add_shortcut(shortcuts,
						     gtk_shortcut_new(
							     gtk_keyval_trigger_new(key, mods),
							     gtk_callback_action_new(mainwin_accelerator_cb,
											(gpointer) &mainwin_accelerators[i],
											NULL)));
	}
	gtk_widget_add_controller(mainwin, GTK_EVENT_CONTROLLER(controller));
}

gboolean mainwin_menu_inside(gint x, gint y)
{
	return inside_widget(x, y, mainwin_menubtn) ||
		inside_widget(x, y, mainwin_minimize) ||
		inside_widget(x, y, mainwin_shade) ||
		inside_widget(x, y, mainwin_close) ||
		inside_widget(x, y, mainwin_menurow);
}
