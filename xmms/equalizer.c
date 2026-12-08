/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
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
#include "libxmms/configfile.h"

GtkWidget *equalizerwin;

static GtkWidget *equalizerwin_load_window = NULL;
static GtkWidget *equalizerwin_load_auto_window = NULL;
static GtkWidget *equalizerwin_save_window = NULL, *equalizerwin_save_entry;
static GtkWidget *equalizerwin_save_auto_window = NULL, *equalizerwin_save_auto_entry;
static GtkWidget *equalizerwin_delete_window = NULL;
static GtkWidget *equalizerwin_delete_auto_window = NULL;
static GtkWidget *equalizerwin_configure_window = NULL;

/* One GtkFileDialog at a time, mirroring the static GtkFileSelection
 * pointers the old code kept inside the menu callback. */
static GtkFileDialog *equalizerwin_load_filesel = NULL;
static GtkFileDialog *equalizerwin_load_winamp_filesel = NULL;
static GtkFileDialog *equalizerwin_import_winamp_filesel = NULL;
static GtkFileDialog *equalizerwin_save_filesel = NULL;
static GtkFileDialog *equalizerwin_save_winamp_filesel = NULL;

static GtkWidget *eqconfwin_options_eqdf_entry, *eqconfwin_options_eqef_entry;

/* The equalizer's 1x composition surface and the GtkDrawingArea that
 * paints it at the skin scale; replaces the GdkPixmap backing store, its
 * hand-scaled copy and gdk_window_set_back_pixmap(). */
cairo_surface_t *equalizerwin_bg;
static GtkWidget *equalizerwin_area = NULL;

GList *equalizerwin_wlist = NULL;

static TButton *equalizerwin_on, *equalizerwin_auto;
extern TButton *mainwin_eq;
static PButton *equalizerwin_presets, *equalizerwin_shade;
PButton *equalizerwin_close;
static EqGraph *equalizerwin_graph;
static EqSlider *equalizerwin_preamp, *equalizerwin_bands[10];
static HSlider *equalizerwin_volume, *equalizerwin_balance;

/* The Presets button's menu. GTK2 built it with GtkItemFactory and popped it
 * up through util_item_factory_popup(); GTK4 removed both, so the model, the
 * single action behind every entry and the popover that shows it live here.
 * Dispatch still runs through equalizerwin_presets_menu_cb() below, which
 * keeps the action enum it has always had. */
static GMenu *equalizerwin_presets_menu = NULL;
static GSimpleActionGroup *equalizerwin_presets_actions = NULL;
static GtkWidget *equalizerwin_presets_popover = NULL;

gboolean equalizerwin_focus = FALSE;

typedef struct
{
	gchar *name;
	gfloat preamp, bands[10];
}
EqualizerPreset;

static GList *equalizer_presets = NULL, *equalizer_auto_presets = NULL;

void equalizerwin_presets_menu_cb(gpointer cb_data, guint action, GtkWidget * w);
GtkWidget * equalizerwin_create_conf_window(void);

enum
{
	EQUALIZER_PRESETS_LOAD_PRESET, EQUALIZER_PRESETS_LOAD_AUTOPRESET,
	EQUALIZER_PRESETS_LOAD_DEFAULT,	EQUALIZER_PRESETS_LOAD_ZERO,
	EQUALIZER_PRESETS_LOAD_FROM_FILE, EQUALIZER_PRESETS_LOAD_FROM_WINAMPFILE,
	EQUALIZER_PRESETS_IMPORT_WINAMPFILE,
	EQUALIZER_PRESETS_SAVE_PRESET, EQUALIZER_PRESETS_SAVE_AUTOPRESET,
	EQUALIZER_PRESETS_SAVE_DEFAULT,	EQUALIZER_PRESETS_SAVE_TO_FILE,
	EQUALIZER_PRESETS_SAVE_TO_WINAMPFILE, EQUALIZER_PRESETS_DELETE_PRESET,
	EQUALIZER_PRESETS_DELETE_AUTOPRESET, EQUALIZER_PRESETS_CONFIGURE
};

/* One action ("eq.activate") carries the enum above as its int32 target, so
 * every menu item maps onto the same switch the ItemFactory entries used. */
static void equalizerwin_presets_menu_append(GMenu * menu, const gchar * label,
					     gint action)
{
	GMenuItem *item;

	item = g_menu_item_new(label, NULL);
	g_menu_item_set_action_and_target(item, "eq.activate", "i", action);
	g_menu_append_item(menu, item);
	g_object_unref(item);
}

/* An unlabeled section renders as a separator, which is how the ItemFactory
 * table got its <Separator> rows inside the Load and Save branches. */
static void equalizerwin_presets_menu_append_section(GMenu * parent, GMenu * section)
{
	g_menu_append_section(parent, NULL, G_MENU_MODEL(section));
	g_object_unref(section);
}

/* GMenu takes its own reference on everything appended to it, so each
 * branch is unreferenced once it is full. */
static void equalizerwin_create_presets_menu(void)
{
	GMenu *branch, *section;

	equalizerwin_presets_menu = g_menu_new();

	branch = g_menu_new();
	g_menu_append_submenu(equalizerwin_presets_menu, _("Load"),
			      G_MENU_MODEL(branch));
	section = g_menu_new();
	equalizerwin_presets_menu_append(section, _("Preset"), EQUALIZER_PRESETS_LOAD_PRESET);
	equalizerwin_presets_menu_append(section, _("Auto-load preset"), EQUALIZER_PRESETS_LOAD_AUTOPRESET);
	equalizerwin_presets_menu_append(section, _("Default"), EQUALIZER_PRESETS_LOAD_DEFAULT);
	equalizerwin_presets_menu_append_section(branch, section);
	section = g_menu_new();
	equalizerwin_presets_menu_append(section, _("Zero"), EQUALIZER_PRESETS_LOAD_ZERO);
	equalizerwin_presets_menu_append_section(branch, section);
	section = g_menu_new();
	equalizerwin_presets_menu_append(section, _("From file"), EQUALIZER_PRESETS_LOAD_FROM_FILE);
	equalizerwin_presets_menu_append(section, _("From WinAMP EQF file"), EQUALIZER_PRESETS_LOAD_FROM_WINAMPFILE);
	equalizerwin_presets_menu_append_section(branch, section);
	g_object_unref(branch);

	branch = g_menu_new();
	g_menu_append_submenu(equalizerwin_presets_menu, _("Import"),
			      G_MENU_MODEL(branch));
	equalizerwin_presets_menu_append(branch, _("WinAMP Presets"), EQUALIZER_PRESETS_IMPORT_WINAMPFILE);
	g_object_unref(branch);

	branch = g_menu_new();
	g_menu_append_submenu(equalizerwin_presets_menu, _("Save"),
			      G_MENU_MODEL(branch));
	section = g_menu_new();
	equalizerwin_presets_menu_append(section, _("Preset"), EQUALIZER_PRESETS_SAVE_PRESET);
	equalizerwin_presets_menu_append(section, _("Auto-load preset"), EQUALIZER_PRESETS_SAVE_AUTOPRESET);
	equalizerwin_presets_menu_append(section, _("Default"), EQUALIZER_PRESETS_SAVE_DEFAULT);
	equalizerwin_presets_menu_append_section(branch, section);
	section = g_menu_new();
	equalizerwin_presets_menu_append(section, _("To file"), EQUALIZER_PRESETS_SAVE_TO_FILE);
	equalizerwin_presets_menu_append(section, _("To WinAMP EQF file"), EQUALIZER_PRESETS_SAVE_TO_WINAMPFILE);
	equalizerwin_presets_menu_append_section(branch, section);
	g_object_unref(branch);

	branch = g_menu_new();
	g_menu_append_submenu(equalizerwin_presets_menu, _("Delete"),
			      G_MENU_MODEL(branch));
	equalizerwin_presets_menu_append(branch, _("Preset"), EQUALIZER_PRESETS_DELETE_PRESET);
	equalizerwin_presets_menu_append(branch, _("Auto-load preset"), EQUALIZER_PRESETS_DELETE_AUTOPRESET);
	g_object_unref(branch);

	equalizerwin_presets_menu_append(equalizerwin_presets_menu,
					 _("Configure Equalizer"),
					 EQUALIZER_PRESETS_CONFIGURE);
}

static void equalizerwin_presets_action(GSimpleAction * action, GVariant * parameter,
					gpointer data)
{
	equalizerwin_presets_menu_cb(NULL, (guint) g_variant_get_int32(parameter),
				     NULL);
}

/* Model, action group and popover. Called from equalizerwin_create_gtk(),
 * which runs again from equalizerwin_recreate(): the model and the action
 * group are singletons, the popover is a child of the drawing area and is
 * rebuilt with it. */
static void equalizerwin_create_presets_popup(void)
{
	static const GActionEntry entries[] =
	{
		{ "activate", equalizerwin_presets_action, "i", NULL, NULL }
	};

	if (!equalizerwin_presets_menu)
		equalizerwin_create_presets_menu();
	if (!equalizerwin_presets_actions)
	{
		equalizerwin_presets_actions = g_simple_action_group_new();
		g_action_map_add_action_entries(G_ACTION_MAP(equalizerwin_presets_actions),
						  entries, 1, NULL);
	}
	gtk_widget_insert_action_group(equalizerwin_area, "eq",
				       G_ACTION_GROUP(equalizerwin_presets_actions));

	equalizerwin_presets_popover =
		gtk_popover_menu_new_from_model(G_MENU_MODEL(equalizerwin_presets_menu));
	gtk_widget_set_parent(equalizerwin_presets_popover, equalizerwin_area);
	gtk_popover_set_has_arrow(GTK_POPOVER(equalizerwin_presets_popover), FALSE);
}

void equalizerwin_set_shape_mask(void)
{
	if (cfg.show_wm_decorations)
		return;

	/* The A1 raster skin.c keeps for the equalizer (region.txt,
	 * "Equalizer"/"EqualizerWS" at the current scale and shade) is the
	 * window's region. gtk_widget_shape_combine_mask() applied it
	 * through XShape under GTK2; GTK4 has no shape API, so
	 * dock_apply_shape_mask() puts the same region on the X window -
	 * the decision the handoff in xmms-gtk4-96c left to this ticket. */
	dock_apply_shape_mask(equalizerwin,
			      skin_get_mask(SKIN_MASK_EQ,
					    EQUALIZER_SCALE + 1,
					    cfg.equalizer_shaded));
}

void equalizerwin_set_scale(gint extra_scale)
{
	gint height, scale = extra_scale + 1;

	if(cfg.equalizer_shaded)
		height = 14;
	else
		height = 116;

	if (extra_scale)
		dock_resize(dock_window_list, equalizerwin, 275 * scale, height * scale);
	else
		dock_resize(dock_window_list, equalizerwin, 275, height);
	/* After the resize, for the same XWayland shape-region reason as
	 * set_doublesize(). */
	equalizerwin_set_shape_mask();
	draw_equalizer_window(TRUE);
}

void equalizerwin_set_shade_menu_cb(gboolean shaded)
{
	cfg.equalizer_shaded = shaded;

	if (shaded)
	{
		dock_shade(dock_window_list, equalizerwin, 14 * (EQUALIZER_SCALE + 1));
		pbutton_set_button_data(equalizerwin_shade, -1, 3, -1, 47);
		pbutton_set_skin_index1(equalizerwin_shade, SKIN_EQ_EX);
		pbutton_set_button_data(equalizerwin_close, 11, 38, 11, 47);
		pbutton_set_skin_index(equalizerwin_close, SKIN_EQ_EX);
		show_widget(equalizerwin_volume);
		show_widget(equalizerwin_balance);
	}
	else
	{
		dock_shade(dock_window_list, equalizerwin, 116 * (EQUALIZER_SCALE + 1));
		pbutton_set_button_data(equalizerwin_shade, -1, 137, -1, 38);
		pbutton_set_skin_index1(equalizerwin_shade, SKIN_EQMAIN);
		pbutton_set_button_data(equalizerwin_close, 0, 116, 0, 125);
		pbutton_set_skin_index(equalizerwin_close, SKIN_EQMAIN);
		hide_widget(equalizerwin_volume);
		hide_widget(equalizerwin_balance);
	}

	/* After dock_shade() resized the window (see
	 * equalizerwin_set_doublesize()). */
	equalizerwin_set_shape_mask();
	draw_equalizer_window(TRUE);
}

void equalizerwin_shade_toggle(void)
{
	equalizerwin_set_shade(!cfg.equalizer_shaded);
}

void equalizerwin_set_shade(gboolean shaded)
{
	/* GTK2 routed this through the main window's Options menu check item,
	 * whose callback read the item back and called
	 * equalizerwin_set_shade_menu_cb(). GTK4 has no GtkItemFactory, so the
	 * shade work runs directly here. */
	equalizerwin_set_shade_menu_cb(shaded);
	/* Keep mainwin's Options check item in step, which is what the
	 * GtkCheckMenuItem used to do (xmms-gtk4-nt4). */
	mainwin_menu_set_checked("opt-eq-shade", shaded);
}

void equalizerwin_raise(void)
{
	if (cfg.equalizer_visible)
		/* GTK4 removed gdk_window_raise(): gtk_window_present() is
		 * the only way to stack a window, and it also focuses it -
		 * harmless here, because equalizerwin_raise() only runs on a
		 * button press on this window, which focuses it anyway. */
		gtk_window_present(GTK_WINDOW(equalizerwin));
}

void equalizerwin_eq_changed(void)
{
	int i;

	cfg.equalizer_preamp = eqslider_get_position(equalizerwin_preamp);
	for (i = 0; i < 10; i++)
		cfg.equalizer_bands[i] = eqslider_get_position(equalizerwin_bands[i]);
	input_set_eq(cfg.equalizer_active, cfg.equalizer_preamp, cfg.equalizer_bands);
	draw_widget(equalizerwin_graph);
}

void equalizerwin_on_pushed(gboolean toggled)
{
	cfg.equalizer_active = toggled;
	equalizerwin_eq_changed();
}

void equalizerwin_presets_pushed(void)
{
	WidgetEvent event = { 0};
	gint x_root = 0, y_root = 0, origin_x = 0, origin_y = 0;
	GdkRectangle pointing;

	/* gdk_window_get_pointer(NULL, ...) returned root coordinates;
	 * widget_event_update_pointer() is the GTK4 way to ask where the
	 * pointer is right now (see xmms-gtk4-9hg). */
	widget_event_update_pointer(equalizerwin, &event);
	x_root = (gint) event.x_root;
	y_root = (gint) event.y_root;

	if (!equalizerwin_presets_popover)
		return;

	/* The popover is a child of the drawing area, so it is pointed at
	 * the pointer in drawing-area coordinates; GTK4 has no menu popup
	 * at arbitrary root coordinates. */
	widget_surface_root_origin(equalizerwin, &origin_x, &origin_y);
	pointing.x = x_root - origin_x;
	pointing.y = y_root - origin_y;
	pointing.width = 1;
	pointing.height = 1;
	gtk_popover_set_pointing_to(GTK_POPOVER(equalizerwin_presets_popover),
				    &pointing);
	gtk_popover_popup(GTK_POPOVER(equalizerwin_presets_popover));
}

void equalizerwin_auto_pushed(gboolean toggled)
{
	cfg.equalizer_autoload = toggled;
}

void draw_equalizer_window(gboolean force)
{
	GList *wl;
	Widget *w;
	gboolean redraw;

	lock_widget_list(equalizerwin_wlist);
	if (force)
	{
		cairo_t *cr = cairo_create(equalizerwin_bg);

		skin_draw_pixmap(cr, SKIN_EQMAIN, 0, 0, 0, 0, 275, 116);
		if (equalizerwin_focus || !cfg.dim_titlebar)
		{
			if (!cfg.equalizer_shaded)
				skin_draw_pixmap(cr, SKIN_EQMAIN,
						 0, 134, 0, 0, 275, 14);
			else
				skin_draw_pixmap(cr, SKIN_EQ_EX,
						 0, 0, 0, 0, 275, 14);
		}
		else
		{
			if(!cfg.equalizer_shaded)
				skin_draw_pixmap(cr, SKIN_EQMAIN,
						 0, 149, 0, 0, 275, 14);
			else
				skin_draw_pixmap(cr, SKIN_EQ_EX,
						 0, 15, 0, 0, 275, 14);

		}
		cairo_destroy(cr);
		draw_widget_list(equalizerwin_wlist, &redraw, TRUE);
	}
	else
		draw_widget_list(equalizerwin_wlist, &redraw, FALSE);

	if (force || redraw)
	{
		gint scale = EQUALIZER_SCALE + 1;

		if (force)
			widget_queue_draw_area(equalizerwin_area, 0, 0, 275,
					       116, scale);
		else
		{
			/* Only the widgets that actually redrew recompose
			 * their rect; everything else in the surface is
			 * already current. */
			wl = equalizerwin_wlist;
			while (wl)
			{
				w = (Widget *) wl->data;
				if (w->redraw && w->visible)
				{
					widget_queue_draw_area(equalizerwin_area,
							       w->x, w->y,
							       w->width, w->height,
							       scale);
					w->redraw = FALSE;
				}
				wl = wl->next;
			}
		}
	}
	unlock_widget_list(equalizerwin_wlist);
}

static gboolean inside_sensitive_widgets(gint x, gint y)
{
	return (inside_widget(x, y, equalizerwin_on) ||
		inside_widget(x, y, equalizerwin_auto) ||
		inside_widget(x, y, equalizerwin_presets) ||
		inside_widget(x, y, equalizerwin_close) ||
		inside_widget(x, y, equalizerwin_shade) ||
		inside_widget(x, y, equalizerwin_preamp) ||
		inside_widget(x, y, equalizerwin_bands[0]) ||
		inside_widget(x, y, equalizerwin_bands[1]) ||
		inside_widget(x, y, equalizerwin_bands[2]) ||
		inside_widget(x, y, equalizerwin_bands[3]) ||
		inside_widget(x, y, equalizerwin_bands[4]) ||
		inside_widget(x, y, equalizerwin_bands[5]) ||
		inside_widget(x, y, equalizerwin_bands[6]) ||
		inside_widget(x, y, equalizerwin_bands[7]) ||
		inside_widget(x, y, equalizerwin_bands[8]) ||
		inside_widget(x, y, equalizerwin_bands[9]) ||
		inside_widget(x, y, equalizerwin_volume) ||
		inside_widget(x, y, equalizerwin_balance));
}

/* Mouse wheel events arrive as GDK scroll events under GTK2 (the X
 * wheel buttons 4/5 never surface as button presses), so this keeps
 * the GTK1 wheel path alive: the slider under the pointer steps two
 * pixels per notch. */
static gboolean equalizerwin_scroll_event(GtkWidget * widget,
					  WidgetEvent * event,
					  gpointer callback_data)
{
	EqSlider *sliders[11];
	gint i, dir, x, y;

	if (cfg.equalizer_shaded)
		return FALSE;

	if (event->direction == GDK_SCROLL_UP)
		dir = -1;
	else if (event->direction == GDK_SCROLL_DOWN)
		dir = 1;
	else
		return FALSE;

	x = event->x;
	y = event->y;
	x /= util_to_logical_scale(EQUALIZER_SCALE + 1);
	y /= util_to_logical_scale(EQUALIZER_SCALE + 1);

	sliders[0] = equalizerwin_preamp;
	for (i = 0; i < 10; i++)
		sliders[i + 1] = equalizerwin_bands[i];
	for (i = 0; i < 11; i++)
	{
		if (inside_widget(x, y, &sliders[i]->es_widget))
		{
			eqslider_scroll(sliders[i], dir);
			return TRUE;
		}
	}
	return FALSE;
}

void equalizerwin_press(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	gint mx, my;

	mx = event->x;
	my = event->y;
	event->x /= util_to_logical_scale(EQUALIZER_SCALE + 1);
	event->y /= util_to_logical_scale(EQUALIZER_SCALE + 1);

	if (event->button == 1 && event->n_press == 1 &&
	    ((cfg.easy_move || cfg.equalizer_shaded || event->y < 14) &&
	     !inside_sensitive_widgets(event->x, event->y)))
	{
		if (0 && hint_move_resize_available())
		{
			hint_move_resize(equalizerwin, event->x_root,
					 event->y_root, TRUE);
		}
		else
		{
			equalizerwin_raise();
			dock_move_press(dock_window_list, equalizerwin, event, FALSE);
		}
	}
	else if (event->button == 1 && event->n_press == 2 && event->y < 14)
	{
		equalizerwin_set_shade(!cfg.equalizer_shaded);
		if(dock_is_moving(equalizerwin))
			dock_move_release(equalizerwin);
	}
	else if (event->button == 3 &&
		 !(inside_widget(event->x, event->y, equalizerwin_on) ||
		   inside_widget(event->x, event->y, equalizerwin_auto)))
	{
		/*
		 * Pop up the main menu a few pixels down to avoid
		 * anything to be selected initially.
		 */
		util_menu_popup(mainwin_general_menu, event->x_root, event->y_root + 2);
	}
	else
	{
		handle_press_cb(equalizerwin_wlist, widget, event);
		draw_equalizer_window(FALSE);
	}
	/* No gdk_pointer_grab(): GTK4.22 has no public grab API, and the
	 * implicit pointer-focus grab keeps motion and release on this
	 * window while the button is held. See widget.c. */
}

void equalizerwin_motion(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	event->x /= util_to_logical_scale(EQUALIZER_SCALE + 1);
	event->y /= util_to_logical_scale(EQUALIZER_SCALE + 1);
	if (dock_is_moving(equalizerwin))
	{
		dock_move_motion(equalizerwin, event);
	}
	else
	{
		handle_motion_cb(equalizerwin_wlist, widget, event);
		draw_main_window(FALSE);
	}
	/* GTK2 discarded the backlog of MotionNotify events here
	 * (gdk_flush() + XCheckMaskEvent). GTK4 owns the event queue and
	 * there is nothing to discard: every dispatched motion carries its
	 * own coordinates, so the drag converges on the same final
	 * position. */
}

void equalizerwin_release(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	/* gdk_pointer_ungrab() + gdk_flush() removed with the grab: see
	 * mainwin_release and widget.c. */
	if (dock_is_moving(equalizerwin))
	{
		dock_move_release(equalizerwin);
	}
	else
	{
		handle_release_cb(equalizerwin_wlist, widget, event);
		draw_equalizer_window(FALSE);
	}
}

void equalizerwin_focus_in(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	equalizerwin_close->pb_allow_draw = TRUE;
	equalizerwin_shade->pb_allow_draw = TRUE;
	equalizerwin_focus = TRUE;
	draw_equalizer_window(TRUE);
}

void equalizerwin_focus_out(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	equalizerwin_close->pb_allow_draw = FALSE;
	equalizerwin_shade->pb_allow_draw = FALSE;
	equalizerwin_focus = FALSE;
	draw_equalizer_window(TRUE);
}

#define EQ_SLIDER_DOWN(slider)							\
do {										\
	eqslider_set_position(slider, eqslider_get_position(slider) - 1.6f);	\
	equalizerwin_eq_changed();						\
} while (0)

#define EQ_SLIDER_UP(slider)							\
do {										\
	eqslider_set_position(slider, eqslider_get_position(slider) + 1.6f);	\
	equalizerwin_eq_changed();						\
} while (0)

gboolean equalizerwin_keypress(GtkWidget * w, WidgetEvent * event, gpointer data)
{
	switch (event->keyval)
	{
		case GDK_KEY_Left:
		case GDK_KEY_KP_Left:
			if (cfg.equalizer_shaded)
				mainwin_set_balance_diff(-4);
			else
				mainwin_keypress(mainwin, event, NULL);
			break;
		case GDK_KEY_Right:
		case GDK_KEY_KP_Right:
			if (cfg.equalizer_shaded)
				mainwin_set_balance_diff(4);
			else
				mainwin_keypress(mainwin, event, NULL);
			break;
		case GDK_KEY_quoteleft:
			EQ_SLIDER_UP(equalizerwin_preamp);
			break;
		case GDK_KEY_Tab:
			EQ_SLIDER_DOWN(equalizerwin_preamp);
			break;
		case GDK_KEY_1:
			EQ_SLIDER_UP(equalizerwin_bands[0]);
			break;
		case GDK_KEY_q:
			EQ_SLIDER_DOWN(equalizerwin_bands[0]);
			break;
		case GDK_KEY_2:
			EQ_SLIDER_UP(equalizerwin_bands[1]);
			break;
		case GDK_KEY_w:
			EQ_SLIDER_DOWN(equalizerwin_bands[1]);
			break;
		case GDK_KEY_3:
			EQ_SLIDER_UP(equalizerwin_bands[2]);
			break;
		case GDK_KEY_e:
			EQ_SLIDER_DOWN(equalizerwin_bands[2]);
			break;
		case GDK_KEY_4:
			EQ_SLIDER_UP(equalizerwin_bands[3]);
			break;
		case GDK_KEY_r:
			EQ_SLIDER_DOWN(equalizerwin_bands[3]);
			break;
		case GDK_KEY_5:
			EQ_SLIDER_UP(equalizerwin_bands[4]);
			break;
		case GDK_KEY_t:
			EQ_SLIDER_DOWN(equalizerwin_bands[4]);
			break;
		case GDK_KEY_6:
			EQ_SLIDER_UP(equalizerwin_bands[5]);
			break;
		case GDK_KEY_y:
			EQ_SLIDER_DOWN(equalizerwin_bands[5]);
			break;
		case GDK_KEY_7:
			EQ_SLIDER_UP(equalizerwin_bands[6]);
			break;
		case GDK_KEY_u:
			EQ_SLIDER_DOWN(equalizerwin_bands[6]);
			break;
		case GDK_KEY_8:
			EQ_SLIDER_UP(equalizerwin_bands[7]);
			break;
		case GDK_KEY_i:
			EQ_SLIDER_DOWN(equalizerwin_bands[7]);
			break;
		case GDK_KEY_9:
			EQ_SLIDER_UP(equalizerwin_bands[8]);
			break;
		case GDK_KEY_o:
			EQ_SLIDER_DOWN(equalizerwin_bands[8]);
			break;
		case GDK_KEY_0:
			EQ_SLIDER_UP(equalizerwin_bands[9]);
			break;
		case GDK_KEY_p:
			EQ_SLIDER_DOWN(equalizerwin_bands[9]);
			break;
		default:
			/* The old gtk_accel_group_activate() fell through to
			 * mainwin_keypress() in practice: the equalizer's
			 * accel group only ever carried the presets menu's
			 * accelerators, and the ItemFactory entries had none.
			 * GTK4 has no accel groups at all. */
			mainwin_keypress(mainwin, event, NULL);
			break;
	}

	return TRUE;
}

/* Records cfg.equalizer_x/y from the window's root position. The resize
 * adapter and the ConfigureNotify hook in mainwin_xevent both call it;
 * the hook is what a plain WM move reaches. */
void equalizerwin_record_position(void)
{
	if (!gtk_widget_get_visible(equalizerwin))
		return;
	/* gdk_window_get_deskrelative_origin() is gone (the X11 workarea
	 * offset it subtracted is zero on a viewport-less desktop, which
	 * is every desktop since Xinerama), so the root origin - what it
	 * returned there - is what the window records. */
	widget_surface_root_origin(equalizerwin, &cfg.equalizer_x,
				   &cfg.equalizer_y);
}

static gboolean equalizerwin_configure(GtkWidget * window, WidgetEvent *event, gpointer data)
{
	/* Fires on resize only: the move half of the old configure-event
	 * arrives through the ConfigureNotify branch of mainwin_xevent,
	 * the StructureNotify hook this comment used to ask for. Both
	 * paths record through equalizerwin_record_position(). */
	equalizerwin_record_position();
	return FALSE;
}

static void equalizerwin_paint(GtkDrawingArea *area, cairo_t *cr, gint width,
			       gint height, gpointer data)
{
	widget_surface_paint(cr, equalizerwin_bg,
			     util_to_logical_scale(EQUALIZER_SCALE + 1));
}

/* Queues the whole equalizer for display. Replaces set_back_pixmap() +
 * gdk_window_clear(): the window paints its composition surface. */
void equalizerwin_queue_redraw(void)
{
	widget_queue_draw_area(equalizerwin_area, 0, 0, 275, 116,
			       EQUALIZER_SCALE + 1);
}

gint equalizerwin_client_event(GtkWidget *w, WidgetEvent *event, gpointer data)
{
	/* X11 Atom, not GdkAtom: GTK4 removed GdkAtom. Delivery of the
	 * ClientMessage itself is xmms-gtk4-gh9's X11 plumbing. */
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

void equalizerwin_close_cb(void)
{
	equalizerwin_show(FALSE);
}

int equalizerwin_delete(GtkWidget * w, gpointer data)
{
	equalizerwin_show(FALSE);
	return TRUE;
}

static GList *equalizerwin_read_presets(const gchar * fname)
{
	gchar *filename, *name;
	ConfigFile *cfgfile;
	GList *list = NULL;
	gint i, p = 0;
	EqualizerPreset *preset;

	filename = g_strdup_printf("%s/.xmms/%s", g_get_home_dir(), fname);
	if ((cfgfile = xmms_cfg_open_file(filename)) == NULL)
	{
		g_free(filename);
		return NULL;
	}
	g_free(filename);

	for (;;)
	{
		gchar section[21];

		sprintf(section, "Preset%d", p++);
		if (xmms_cfg_read_string(cfgfile, "Presets", section, &name))
		{
			preset = g_malloc(sizeof (EqualizerPreset));
			preset->name = name;
			xmms_cfg_read_float(cfgfile, name, "Preamp",
					    &preset->preamp);
			for (i = 0; i < 10; i++)
			{
				gchar band[7];
				sprintf(band, "Band%d", i);
				xmms_cfg_read_float(cfgfile, name, band,
						    &preset->bands[i]);
			}
			list = g_list_prepend(list, preset);
		}
		else
			break;
	}
	list = g_list_reverse(list);
	xmms_cfg_free(cfgfile);
	return list;
}

gint equalizerwin_volume_frame_cb(gint pos)
{
	if(equalizerwin_volume)
	{
		if (pos < 32)
			equalizerwin_volume->hs_knob_nx = equalizerwin_volume->hs_knob_px = 1;
		else if (pos < 63)
			equalizerwin_volume->hs_knob_nx = equalizerwin_volume->hs_knob_px = 4;
		else
			equalizerwin_volume->hs_knob_nx = equalizerwin_volume->hs_knob_px = 7;
	}
	return 1;
}

void equalizerwin_volume_motion_cb(gint pos)
{
	gint v = (gint) rint(pos * 100 / 94.0);
	mainwin_adjust_volume_motion(v);
	mainwin_set_volume_slider(v);
}

void equalizerwin_volume_release_cb(gint pos)
{
	mainwin_adjust_volume_release();
}

gint equalizerwin_balance_frame_cb(gint pos)
{
	if(equalizerwin_balance)
	{
		if(pos < 13)
			equalizerwin_balance->hs_knob_nx = equalizerwin_balance->hs_knob_px = 11;
		else if (pos < 26)
			equalizerwin_balance->hs_knob_nx = equalizerwin_balance->hs_knob_px = 14;
		else
			equalizerwin_balance->hs_knob_nx = equalizerwin_balance->hs_knob_px = 17;
	}

	return 1;
}

void equalizerwin_balance_motion_cb(gint pos)
{
	gint b;
	pos = MIN(pos,38); /* The skin uses a even number of pixels
			      for the balance-slider *sigh* */
	b = (gint) rint((pos - 19) * 100 / 19.0);
	mainwin_adjust_balance_motion(b);
	mainwin_set_balance_slider(b);
}

void equalizerwin_balance_release_cb(gint pos)
{
	mainwin_adjust_balance_release();
}

void equalizerwin_set_balance_slider(gint percent)
{
	hslider_set_position(equalizerwin_balance, (gint) rint((percent*19/100.0)+19));
}

void equalizerwin_set_volume_slider(gint percent)
{
	hslider_set_position(equalizerwin_volume, (gint) rint(percent*94/100.0));
}

static void equalizerwin_create_widgets(void)
{
	int i;

	equalizerwin_on = create_tbutton(&equalizerwin_wlist, equalizerwin_bg, 14, 18, 25, 12, 10, 119, 128, 119, 69, 119, 187, 119, equalizerwin_on_pushed, SKIN_EQMAIN);
	tbutton_set_toggled(equalizerwin_on, cfg.equalizer_active);
	equalizerwin_auto = create_tbutton(&equalizerwin_wlist, equalizerwin_bg, 39, 18, 33, 12, 35, 119, 153, 119, 94, 119, 212, 119, equalizerwin_auto_pushed, SKIN_EQMAIN);
	tbutton_set_toggled(equalizerwin_auto, cfg.equalizer_autoload);
	equalizerwin_presets = create_pbutton(&equalizerwin_wlist, equalizerwin_bg, 217, 18, 44, 12, 224, 164, 224, 176, equalizerwin_presets_pushed, SKIN_EQMAIN);
	equalizerwin_close = create_pbutton(&equalizerwin_wlist, equalizerwin_bg, 264, 3, 9, 9, 0, 116, 0, 125, equalizerwin_close_cb, SKIN_EQMAIN);
	equalizerwin_close->pb_allow_draw = FALSE;

	equalizerwin_shade = create_pbutton_ex(&equalizerwin_wlist, equalizerwin_bg, 254, 3, 9, 9, 254, 137, 1, 38, equalizerwin_shade_toggle, SKIN_EQMAIN, SKIN_EQ_EX);
	equalizerwin_shade->pb_allow_draw = FALSE;

	equalizerwin_graph = create_eqgraph(&equalizerwin_wlist, equalizerwin_bg, 86, 17);
	equalizerwin_preamp = create_eqslider(&equalizerwin_wlist, equalizerwin_bg, 21, 38);
	eqslider_set_position(equalizerwin_preamp, cfg.equalizer_preamp);
	for (i = 0; i < 10; i++)
	{
		equalizerwin_bands[i] = create_eqslider(&equalizerwin_wlist, equalizerwin_bg, 78 + (i * 18), 38);
		eqslider_set_position(equalizerwin_bands[i], cfg.equalizer_bands[i]);
	}

	equalizerwin_volume = create_hslider(&equalizerwin_wlist, equalizerwin_bg, 61, 4, 97, 8, 1, 30, 1, 30, 3, 7, 4, 61, 0, 94, equalizerwin_volume_frame_cb, equalizerwin_volume_motion_cb, equalizerwin_volume_release_cb, SKIN_EQ_EX);
	equalizerwin_balance = create_hslider(&equalizerwin_wlist, equalizerwin_bg, 164, 4, 42, 8, 11, 30, 11, 30, 3, 7, 4, 164, 0, 39, equalizerwin_balance_frame_cb, equalizerwin_balance_motion_cb, equalizerwin_balance_release_cb, SKIN_EQ_EX);

	if (!cfg.equalizer_shaded)
	{
		hide_widget(equalizerwin_volume);
		hide_widget(equalizerwin_balance);
	}
	else
	{
		pbutton_set_button_data(equalizerwin_shade, -1, 3, -1, 47);
		pbutton_set_skin_index1(equalizerwin_shade, SKIN_EQ_EX);
		pbutton_set_button_data(equalizerwin_close, 11, 38, 11, 47);
		pbutton_set_skin_index(equalizerwin_close, SKIN_EQ_EX);
	}


}


static void equalizerwin_create_gtk(void)
{
	/* The popover below is a child of the old window's drawing area and
	 * dies with it. */
	equalizerwin_presets_popover = NULL;

	equalizerwin = gtk_window_new();
	dock_add_window(dock_window_list, equalizerwin);
	/* gtk_window_set_policy(FALSE, FALSE, TRUE): no shrinking, no
	 * growing, user-set position. GTK4 has gtk_window_set_resizable()
	 * for the first two; window placement is dock.c's (xmms-gtk4-gh9). */
	gtk_window_set_resizable(GTK_WINDOW(equalizerwin), FALSE);
	gtk_window_set_title(GTK_WINDOW(equalizerwin), _("XMMS Equalizer"));
	gtk_window_set_transient_for(GTK_WINDOW(equalizerwin), GTK_WINDOW(mainwin));
	if (cfg.equalizer_x != -1 && cfg.save_window_position)
		dock_set_uposition(equalizerwin, cfg.equalizer_x, cfg.equalizer_y);
	util_set_default_window_size(GTK_WINDOW(equalizerwin),
				     EQUALIZER_WIDTH, EQUALIZER_HEIGHT);

	/* GTK4 has no event masks: controllers receive their events
	 * regardless, so gtk_widget_set_events() is gone. */
	gtk_widget_realize(equalizerwin);
	/* gtk_window_set_wmclass() is gone in GTK4, which derives
	 * WM_CLASS from the program name; the reference set it through
	 * gtk_window_set_wmclass(equalizerwin, "XMMS_Equalizer", "xmms"),
	 * so the realized window gets the class hint as direct Xlib. */
	{
		GdkSurface *surface =
			gtk_native_get_surface(GTK_NATIVE(equalizerwin));

		if (surface)
		{
			XClassHint class_hint = { "XMMS_Equalizer", "xmms" };

			XSetClassHint(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
				      GDK_SURFACE_XID(surface), &class_hint);
		}
	}
	hint_set_skip_winlist(equalizerwin);
	util_set_cursor(equalizerwin);
	if (!cfg.show_wm_decorations)
		/* gtk_widget_set_app_paintable() and the raw
		 * gdk_window_set_decorations(..., 0) both collapse into the
		 * one GTK4 call: a window is always app-paintable, and
		 * gtk_window_set_decorated(FALSE) clears the same hints. */
		gtk_window_set_decorated(GTK_WINDOW(equalizerwin), FALSE);

	/* The equalizer renders through one GtkDrawingArea: widgets compose
	 * into equalizerwin_bg at 1x and this scales it to the skin scale
	 * on paint. It replaces set_back_pixmap(). */
	equalizerwin_area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(equalizerwin_area),
				       equalizerwin_paint, NULL, NULL);
	gtk_window_set_child(GTK_WINDOW(equalizerwin), equalizerwin_area);
	equalizerwin_queue_redraw();

	/* The Presets button's menu: model, action group and the popover
	 * that shows it (see the top of this file). */
	equalizerwin_create_presets_popup();

	/* The GTK2 event signals are replaced by the WidgetEvent adapters
	 * (widget.c), attached to the window in bubble phase so events
	 * targeted at the drawing area reach them; the configure adapter
	 * hangs on the drawing area. There is no client-event signal
	 * under GTK4 - ClientMessage delivery belongs to xmms-gtk4-gh9. */
	widget_connect_close(equalizerwin, equalizerwin_delete, NULL);
	widget_connect_click(equalizerwin, equalizerwin_press, equalizerwin_release, NULL);
	widget_connect_motion(equalizerwin, equalizerwin_motion, NULL);
	widget_connect_scroll(equalizerwin, equalizerwin_scroll_event, NULL);
	widget_connect_focus(equalizerwin, equalizerwin_focus_in, equalizerwin_focus_out, NULL);
	widget_connect_key(equalizerwin, equalizerwin_keypress, NULL);
	widget_connect_configure(equalizerwin_area, equalizerwin_configure, NULL);
}

void equalizerwin_create(void)
{
	equalizer_presets = equalizerwin_read_presets("eq.preset");
	equalizer_auto_presets = equalizerwin_read_presets("eq.auto_preset");

	equalizerwin_bg = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 275, 116);
	equalizerwin_create_gtk();
	equalizerwin_create_widgets();
}

void equalizerwin_recreate(void)
{
	dock_window_list = g_list_remove(dock_window_list, equalizerwin);
	gtk_window_destroy(GTK_WINDOW(equalizerwin));
	equalizerwin_create_gtk();

	equalizerwin_set_shape_mask();
}

void equalizerwin_show(gboolean show)
{
	/* GTK2 toggled the main window's "Graphical EQ" check item and let
	 * its callback call equalizerwin_real_show()/real_hide(). GTK4 has no
	 * GtkItemFactory, so the show/hide runs directly here. */
	if (show)
		equalizerwin_real_show();
	else
		equalizerwin_real_hide();
	/* Keep mainwin's General check item in step, which is what the
	 * GtkCheckMenuItem used to do (xmms-gtk4-nt4). */
	mainwin_menu_set_checked("gen-show-eq", show);
}

void equalizerwin_real_show(void)
{
	/*
	 * Called from the main menu handler and from
	 * equalizerwin_show().
	 */
	if (!pposition_broken && cfg.equalizer_x != -1 &&
	    cfg.save_window_position && cfg.show_wm_decorations)
		dock_set_uposition(equalizerwin, cfg.equalizer_x, cfg.equalizer_y);
	gtk_widget_set_visible(equalizerwin, TRUE);
	if (pposition_broken && cfg.equalizer_x != -1 && cfg.save_window_position)
		dock_set_uposition(equalizerwin, cfg.equalizer_x, cfg.equalizer_y);
	util_set_default_window_size(GTK_WINDOW(equalizerwin),
				     EQUALIZER_WIDTH, EQUALIZER_HEIGHT);
	draw_equalizer_window(TRUE);
	cfg.equalizer_visible = TRUE;
	tbutton_set_toggled(mainwin_eq, TRUE);
	hint_set_always(cfg.always_on_top);
	hint_set_sticky(cfg.sticky);
	hint_set_skip_winlist(equalizerwin);
}

void equalizerwin_real_hide(void)
{
	/*
	 * Called from the main menu handler and from
	 * equalizerwin_show().
	 */
	gtk_widget_set_visible(equalizerwin, FALSE);
	cfg.equalizer_visible = FALSE;
	tbutton_set_toggled(mainwin_eq, FALSE);
}

static EqualizerPreset *equalizerwin_find_preset(GList * list, const gchar * name)
{
	GList *node = list;
	EqualizerPreset *preset;

	while (node)
	{
		preset = node->data;
		if (!strcasecmp(preset->name, name))
			return preset;
		node = g_list_next(node);
	}
	return NULL;
}

static void equalizerwin_write_preset_file(GList * list, const gchar * fname)
{
	gchar *filename, *tmp;
	gint i, p;
	EqualizerPreset *preset;
	ConfigFile *cfgfile;
	GList *node;

	cfgfile = xmms_cfg_new();
	p = 0;
	node = list;
	while (node)
	{
		preset = node->data;
		tmp = g_strdup_printf("Preset%d", p++);
		xmms_cfg_write_string(cfgfile, "Presets", tmp, preset->name);
		g_free(tmp);
		xmms_cfg_write_float(cfgfile, preset->name, "Preamp", preset->preamp);
		for (i = 0; i < 10; i++)
		{
			tmp = g_strdup_printf("Band%d\n", i);
			xmms_cfg_write_float(cfgfile, preset->name, tmp, preset->bands[i]);
			g_free(tmp);
		}
		node = g_list_next(node);
	}
	filename = g_strdup_printf("%s/.xmms/%s", g_get_home_dir(), fname);
	xmms_cfg_write_file(cfgfile, filename);
	xmms_cfg_free(cfgfile);
	g_free(filename);
}

static gboolean equalizerwin_load_preset(GList * list, const gchar * name)
{
	EqualizerPreset *preset;
	gint i;

	if ((preset = equalizerwin_find_preset(list, name)) != NULL)
	{
		eqslider_set_position(equalizerwin_preamp, preset->preamp);
		for (i = 0; i < 10; i++)
			eqslider_set_position(equalizerwin_bands[i], preset->bands[i]);
		equalizerwin_eq_changed();
		return TRUE;
	}
	return FALSE;
}

static GList *equalizerwin_save_preset(GList * list, const gchar * name, const gchar * fname)
{
	gint i;
	EqualizerPreset *preset;

	if (!(preset = equalizerwin_find_preset(list, name)))
	{
		preset = g_malloc(sizeof (EqualizerPreset));
		preset->name = g_strdup(name);
		list = g_list_append(list, preset);
	}

	preset->preamp = eqslider_get_position(equalizerwin_preamp);
	for (i = 0; i < 10; i++)
		preset->bands[i] = eqslider_get_position(equalizerwin_bands[i]);

	equalizerwin_write_preset_file(list, fname);

	return list;
}

static GList *equalizerwin_delete_preset(GList * list, const gchar * name, const gchar * fname)
{
	EqualizerPreset *preset;
	GList *node;

	if ((preset = equalizerwin_find_preset(list, name)) && (node = g_list_find(list, preset)))
	{
		list = g_list_remove_link(list, node);
		g_free(preset->name);
		g_free(preset);
		g_list_free_1(node);

		equalizerwin_write_preset_file(list, fname);
	}

	return list;
}


static GList *equalizerwin_import_winamp_eqf(FILE *file)
{
	gchar header[31];
	gchar tmp[257];
	gchar bands[11];
	gint i=0;
	GList *list = NULL;
	EqualizerPreset *preset;

	fread(header, 1, 31, file);
	if (!strncmp(header, "Winamp EQ library file v1.1", 27))
	{
		while (fread(tmp, 1, 257, file)) {
			preset = g_malloc(sizeof (EqualizerPreset));

			fread(bands, 1, 11, file);

			preset->name = g_strdup(tmp);
			preset->preamp =  20.0 - ((bands[10] * 40.0) / 64);

			for (i = 0; i < 10; i++)
				preset->bands[i] = 20.0 - ((bands[i] * 40.0) / 64);

			list = g_list_prepend(list, preset);
		}
        }

	list = g_list_reverse(list);
	return list;

}

static void equalizerwin_read_winamp_eqf(FILE *file)
{
	gchar header[31];
	guchar bands[11];
	gint i;

	fread(header, 1, 31, file);
	if (!strncmp(header, "Winamp EQ library file v1.1", 27))
	{
		if (fseek(file, 257, SEEK_CUR) == -1)	/* Skip name */
			return;
		if (fread(bands, 1, 11, file) != 11)
			return;
		eqslider_set_position(equalizerwin_preamp, 20.0 - ((bands[10] * 40.0) / 63.0));
		for (i = 0; i < 10; i++)
			eqslider_set_position(equalizerwin_bands[i], 20.0 - ((bands[i] * 40.0) / 64.0));
	}
	equalizerwin_eq_changed();
}

static void equalizerwin_read_xmms_preset(ConfigFile *cfgfile)
{
	gfloat val;
	gint i;

	if (xmms_cfg_read_float(cfgfile, "Equalizer preset", "Preamp", &val))
		eqslider_set_position(equalizerwin_preamp, val);
	for (i = 0; i < 10; i++)
	{
		gchar tmp[7];
		sprintf(tmp, "Band%d", i);
		if (xmms_cfg_read_float(cfgfile, "Equalizer preset", tmp, &val))
			eqslider_set_position(equalizerwin_bands[i], val);
	}
	equalizerwin_eq_changed();
}

/* --- preset list dialogs ------------------------------------------------
 *
 * GtkCList becomes a GtkListBox. The rows carry the preset names, the sort
 * runs on a copy of the names (GtkCList sorted its display copy too and
 * never the model, so the preset file keeps the order it was written in),
 * and the double click GtkCList reported through select_row with
 * event->n_press == 2 arrives as GtkListBox's "row-activated".
 */

static void equalizerwin_clear_widget_ptr(GtkWidget * widget, gpointer data)
{
	/* Replaces gtk_widget_destroyed(), which GTK4 dropped: the static
	 * window pointers are cleared here instead. */
	*(GtkWidget **) data = NULL;
}

static gint equalizerwin_name_compare(gconstpointer a, gconstpointer b)
{
	return strcasecmp((const gchar *) a, (const gchar *) b);
}

static const gchar *equalizerwin_list_row_name(GtkListBoxRow * row)
{
	GtkWidget *child;

	if (!row)
		return NULL;
	child = gtk_list_box_row_get_child(row);
	if (!child || !GTK_IS_LABEL(child))
		return NULL;
	return gtk_label_get_text(GTK_LABEL(child));
}

/* (Re)fills listbox with the preset names, sorted like the GtkCList was. */
static void equalizerwin_list_fill(GtkListBox * listbox, GList * preset_list)
{
	GList *names = NULL, *node;

	for (node = preset_list; node; node = g_list_next(node))
		names = g_list_prepend(names,
				       ((EqualizerPreset *) node->data)->name);
	names = g_list_sort(names, equalizerwin_name_compare);

	for (node = names; node; node = g_list_next(node))
	{
		GtkWidget *row, *label;

		label = gtk_label_new(node->data);
		gtk_label_set_xalign(GTK_LABEL(label), 0.0);
		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
		gtk_list_box_append(listbox, row);
	}
	g_list_free(names);
}

static void equalizerwin_save_ok(GtkWidget * widget, gpointer data)
{
	const gchar *text;

	text = gtk_editable_get_text(GTK_EDITABLE(equalizerwin_save_entry));
	if (strlen(text) != 0)
		equalizer_presets = equalizerwin_save_preset(equalizer_presets, text, "eq.preset");
	gtk_window_destroy(GTK_WINDOW(equalizerwin_save_window));
}

static void equalizerwin_save_select(GtkListBox * listbox, gpointer data)
{
	const gchar *text;

	text = equalizerwin_list_row_name(gtk_list_box_get_selected_row(listbox));
	if (text)
		gtk_editable_set_text(GTK_EDITABLE(equalizerwin_save_entry), text);
}

static void equalizerwin_save_activate(GtkListBox * listbox, GtkListBoxRow * row, gpointer data)
{
	equalizerwin_save_ok(NULL, NULL);
}

static void equalizerwin_load_ok(GtkWidget * widget, gpointer data)
{
	GtkListBox *listbox = data ? GTK_LIST_BOX(data) : NULL;
	const gchar *text;

	text = equalizerwin_list_row_name(listbox ?
					  gtk_list_box_get_selected_row(listbox) : NULL);
	if (text)
		equalizerwin_load_preset(equalizer_presets, text);
	gtk_window_destroy(GTK_WINDOW(equalizerwin_load_window));
}

static void equalizerwin_load_select(GtkListBox * listbox, GtkListBoxRow * row, gpointer data)
{
	equalizerwin_load_ok(GTK_WIDGET(listbox), listbox);
}

static void equalizerwin_delete_delete(GtkWidget * widget, gpointer data)
{
	GtkListBox *listbox = GTK_LIST_BOX(data);
	GList *rows, *node;

	g_return_if_fail(listbox != NULL);

	/* The names are collected before anything is removed, so the model
	 * and the rows never have to agree on indexes while rows disappear. */
	rows = gtk_list_box_get_selected_rows(listbox);
	for (node = rows; node; node = g_list_next(node))
	{
		const gchar *name = equalizerwin_list_row_name(node->data);

		if (name)
			equalizer_presets = equalizerwin_delete_preset(equalizer_presets,
								       name,
								       "eq.preset");
	}
	g_list_free(rows);

	/* gtk_list_box_remove_all() is GTK4.12; the row-at-index loop does
	 * the same thing with the 4.0 API. */
	for (;;)
	{
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(listbox, 0);

		if (!row)
			break;
		gtk_list_box_remove(listbox, GTK_WIDGET(row));
	}
	equalizerwin_list_fill(listbox, equalizer_presets);
}

static void equalizerwin_save_auto_ok(GtkWidget * widget, gpointer data)
{
	const gchar *text;

	text = gtk_editable_get_text(GTK_EDITABLE(equalizerwin_save_auto_entry));
	if (strlen(text) != 0)
		equalizer_auto_presets = equalizerwin_save_preset(equalizer_auto_presets, text, "eq.auto_preset");
	gtk_window_destroy(GTK_WINDOW(equalizerwin_save_auto_window));
}

static void equalizerwin_save_auto_select(GtkListBox * listbox, gpointer data)
{
	const gchar *text;

	text = equalizerwin_list_row_name(gtk_list_box_get_selected_row(listbox));
	if (text)
		gtk_editable_set_text(GTK_EDITABLE(equalizerwin_save_auto_entry), text);
}

static void equalizerwin_save_auto_activate(GtkListBox * listbox, GtkListBoxRow * row, gpointer data)
{
	equalizerwin_save_auto_ok(NULL, NULL);
}

static void equalizerwin_load_auto_ok(GtkWidget * widget, gpointer data)
{
	GtkListBox *listbox = data ? GTK_LIST_BOX(data) : NULL;
	const gchar *text;

	text = equalizerwin_list_row_name(listbox ?
					  gtk_list_box_get_selected_row(listbox) : NULL);
	if (text)
		equalizerwin_load_preset(equalizer_auto_presets, text);
	gtk_window_destroy(GTK_WINDOW(equalizerwin_load_auto_window));
}

static void equalizerwin_load_auto_select(GtkListBox * listbox, GtkListBoxRow * row, gpointer data)
{
	equalizerwin_load_auto_ok(GTK_WIDGET(listbox), listbox);
}

static void equalizerwin_delete_auto_delete(GtkWidget * widget, gpointer data)
{
	GtkListBox *listbox = GTK_LIST_BOX(data);
	GList *rows, *node;

	g_return_if_fail(listbox != NULL);

	rows = gtk_list_box_get_selected_rows(listbox);
	for (node = rows; node; node = g_list_next(node))
	{
		const gchar *name = equalizerwin_list_row_name(node->data);

		if (name)
			equalizer_auto_presets = equalizerwin_delete_preset(equalizer_auto_presets,
									    name,
									    "eq.auto_preset");
	}
	g_list_free(rows);

	for (;;)
	{
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(listbox, 0);

		if (!row)
			break;
		gtk_list_box_remove(listbox, GTK_WIDGET(row));
	}
	equalizerwin_list_fill(listbox, equalizer_auto_presets);
}

/* --- file dialogs ------------------------------------------------------
 *
 * GTK2's GtkFileSelection handed a path to an "ok" callback and
 * util_filebrowser_is_dir() rejected directories. GTK4's GtkFileDialog is
 * asynchronous: every dialog gets a completion callback, and the static
 * "one dialog at a time" pointer is cleared there - what
 * gtk_widget_destroyed() did through the "destroy" signal.
 */

static gchar *equalizerwin_file_path(GFile * file)
{
	gchar *path;

	if (!file)
		return NULL;
	path = g_file_get_path(file);
	g_object_unref(file);
	if (path && g_file_test(path, G_FILE_TEST_IS_DIR))
	{
		/* util_filebrowser_is_dir() rejected directories.
		 * GtkFileDialog navigates into them instead of returning
		 * them, so this only catches a typed-in path. */
		g_free(path);
		return NULL;
	}
	return path;
}

static void equalizerwin_load_filesel_response(GObject * source, GAsyncResult * result, gpointer data)
{
	gchar *filename;
	ConfigFile *cfgfile;

	filename = equalizerwin_file_path(gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), result, NULL));
	equalizerwin_load_filesel = NULL;
	if (filename)
	{
		if ((cfgfile = xmms_cfg_open_file(filename)) != NULL)
		{
			equalizerwin_read_xmms_preset(cfgfile);
			xmms_cfg_free(cfgfile);
		}
		g_free(filename);
	}
	g_object_unref(source);
}

static void equalizerwin_import_winamp_filesel_response(GObject * source, GAsyncResult * result, gpointer data)
{
	gchar *filename;
	FILE *file;

	filename = equalizerwin_file_path(gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), result, NULL));
	equalizerwin_import_winamp_filesel = NULL;
	if (filename)
	{
		if ((file = fopen(filename, "rb")) != NULL)
		{
			equalizer_presets = g_list_concat(equalizer_presets,
					    equalizerwin_import_winamp_eqf(file));
			equalizerwin_write_preset_file(equalizer_presets, "eq.preset");
			fclose(file);
		}
		g_free(filename);
	}
	g_object_unref(source);
}

static void equalizerwin_load_winamp_filesel_response(GObject * source, GAsyncResult * result, gpointer data)
{
	gchar *filename;
	FILE *file;

	filename = equalizerwin_file_path(gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), result, NULL));
	equalizerwin_load_winamp_filesel = NULL;
	if (filename)
	{
		if ((file = fopen(filename, "rb")) != NULL)
		{
			equalizerwin_read_winamp_eqf(file);
			fclose(file);
		}
		g_free(filename);
	}
	g_object_unref(source);
}

/* The body of the old equalizerwin_save_filesel_ok(): the current slider
 * positions as an xmms preset file. Split out so the format is reachable
 * without a file chooser (tests/test-equalizer-presets.c). */
static void equalizerwin_write_xmms_preset(gchar * filename)
{
	ConfigFile *cfgfile;
	gint i;

	cfgfile = xmms_cfg_new();
	xmms_cfg_write_float(cfgfile, "Equalizer preset", "Preamp", eqslider_get_position(equalizerwin_preamp));
	for (i = 0; i < 10; i++)
	{
		gchar tmp[7];
		sprintf(tmp, "Band%d", i);
		xmms_cfg_write_float(cfgfile, "Equalizer preset", tmp,
				     eqslider_get_position(equalizerwin_bands[i]));
	}
	xmms_cfg_write_file(cfgfile, filename);
	xmms_cfg_free(cfgfile);
}

static void equalizerwin_save_filesel_response(GObject * source, GAsyncResult * result, gpointer data)
{
	gchar *filename;

	filename = equalizerwin_file_path(gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), result, NULL));
	equalizerwin_save_filesel = NULL;
	if (filename)
	{
		equalizerwin_write_xmms_preset(filename);
		g_free(filename);
	}
	g_object_unref(source);
}

/* Same split for the Winamp EQF writer. */
static void equalizerwin_write_winamp_eqf(const gchar * filename)
{
	gchar name[257];
	FILE *file;
	gint i;
	guchar bands[11];

	if ((file = fopen(filename, "wb")) != NULL)
	{
		fwrite("Winamp EQ library file v1.1\x1a!--", 1, 31, file);
		memset(name, 0, 257);
		strcpy(name, "Entry1");
		fwrite(name, 1, 257, file);
		for (i = 0; i < 10; i++)
			bands[i] = 63 - (((eqslider_get_position(equalizerwin_bands[i]) + 20) * 63) / 40);
		bands[10] = 63 - (((eqslider_get_position(equalizerwin_preamp) + 20) * 63) / 40);
		fwrite(bands, 1, 11, file);
		fclose(file);
	}
}

static void equalizerwin_save_winamp_filesel_response(GObject * source, GAsyncResult * result, gpointer data)
{
	gchar *filename;

	filename = equalizerwin_file_path(gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), result, NULL));
	equalizerwin_save_winamp_filesel = NULL;
	if (filename)
	{
		equalizerwin_write_winamp_eqf(filename);
		g_free(filename);
	}
	g_object_unref(source);
}

static GtkWidget *equalizerwin_create_list_window(GList * preset_list,
						  gchar * title,
						  GtkWidget ** window,
						  GtkSelectionMode sel_mode,
						  GtkWidget ** entry,
						  gchar * btn1_caption,
						  gchar * btn2_caption,
						  GCallback btn1_func,
						  GCallback select_func,
						  GCallback activate_func)
{
	GtkWidget *vbox, *scrolled_window, *bbox, *btn1, *btn2, *listbox, *header;

	*window = gtk_window_new();
	g_signal_connect(*window, "destroy",
			 G_CALLBACK(equalizerwin_clear_widget_ptr), window);
	gtk_window_set_transient_for(GTK_WINDOW(*window), GTK_WINDOW(equalizerwin));
	/* GTK_WIN_POS_MOUSE has no GTK4 equivalent: GTK4 removed window
	 * positioning, so the window manager places this dialog. */
	gtk_window_set_title(GTK_WINDOW(*window), title);
	gtk_window_set_default_size(GTK_WINDOW(*window), 350, 300);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(*window), vbox);

	/* GtkCList's "Presets" column title becomes a plain header label;
	 * the list itself sorts the same way below. */
	header = gtk_label_new(_("Presets"));
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(vbox), header);

	scrolled_window = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_window),
				       GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_box_append(GTK_BOX(vbox), scrolled_window);
	gtk_widget_set_vexpand(scrolled_window, TRUE);

	listbox = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(listbox), sel_mode);
	/* The reference's select_row handler got the GdkEventButton and
	 * load/save fired only on GDK_2BUTTON_PRESS: first click selects,
	 * second click activates. row-activated is that activate half, but
	 * GtkListBox activates on a single click by default, so pin it to
	 * the double click the GTK2 code saw. */
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(listbox), FALSE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_window),
				      listbox);
	equalizerwin_list_fill(GTK_LIST_BOX(listbox), preset_list);
	/* GtkCList's select_row becomes the list-level
	 * selected-rows-changed (GtkListBox has no selection-changed);
	 * the save callbacks only act when a row got selected. */
	if (select_func)
		g_signal_connect(listbox, "selected-rows-changed", select_func, NULL);
	if (activate_func)
		g_signal_connect(listbox, "row-activated", activate_func, listbox);

	if (entry)
	{
		*entry = gtk_entry_new();
		g_signal_connect(*entry, "activate", btn1_func, NULL);
		gtk_box_append(GTK_BOX(vbox), *entry);
	}

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	btn1 = gtk_button_new_with_label(btn1_caption);
	g_signal_connect(btn1, "clicked", btn1_func, listbox);
	gtk_box_append(GTK_BOX(bbox), btn1);

	btn2 = gtk_button_new_with_label(btn2_caption);
	g_signal_connect_swapped(btn2, "clicked",
				 G_CALLBACK(gtk_window_destroy), *window);
	gtk_box_append(GTK_BOX(bbox), btn2);

	/* GTK2 flagged both buttons GTK_CAN_DEFAULT and grabbed btn1;
	 * GTK4 has a single default widget per window. It is focused
	 * before the window maps: otherwise GTK4 focuses the first row,
	 * which selects it, and the reference dialogs opened with
	 * nothing selected (and an empty save entry). */
	gtk_window_set_default_widget(GTK_WINDOW(*window), btn1);
	gtk_widget_grab_focus(btn1);
	gtk_window_present(GTK_WINDOW(*window));
	return *window;
}

void equalizerwin_presets_menu_cb(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
		case EQUALIZER_PRESETS_LOAD_PRESET:
			if (!equalizerwin_load_window)
				equalizerwin_create_list_window(equalizer_presets, _("Load preset"), &equalizerwin_load_window, GTK_SELECTION_SINGLE, NULL, _("OK"), _("Cancel"), G_CALLBACK(equalizerwin_load_ok), NULL, G_CALLBACK(equalizerwin_load_select));
			else
				gtk_window_present(GTK_WINDOW(equalizerwin_load_window));
			break;
		case EQUALIZER_PRESETS_LOAD_AUTOPRESET:
			if (!equalizerwin_load_auto_window)
				equalizerwin_create_list_window(equalizer_auto_presets, _("Load auto-preset"), &equalizerwin_load_auto_window, GTK_SELECTION_SINGLE, NULL, _("OK"), _("Cancel"), G_CALLBACK(equalizerwin_load_auto_ok), NULL, G_CALLBACK(equalizerwin_load_auto_select));
			else
				gtk_window_present(GTK_WINDOW(equalizerwin_load_auto_window));
			break;
		case EQUALIZER_PRESETS_LOAD_DEFAULT:
			equalizerwin_load_preset(equalizer_presets, "Default");
			break;
		case EQUALIZER_PRESETS_LOAD_ZERO:
		{
			gint i;

			eqslider_set_position(equalizerwin_preamp, 0);
			for (i = 0; i < 10; i++)
				eqslider_set_position(equalizerwin_bands[i], 0);
			equalizerwin_eq_changed();
			break;
		}
		case EQUALIZER_PRESETS_LOAD_FROM_FILE:
			if (equalizerwin_load_filesel)
				break;
			equalizerwin_load_filesel = gtk_file_dialog_new();
			gtk_file_dialog_set_title(equalizerwin_load_filesel,
						  _("Load equalizer preset"));
			gtk_file_dialog_open(equalizerwin_load_filesel,
					     GTK_WINDOW(equalizerwin), NULL,
					     equalizerwin_load_filesel_response,
					     NULL);
			break;
		case EQUALIZER_PRESETS_LOAD_FROM_WINAMPFILE:
			if (equalizerwin_load_winamp_filesel)
				break;
			equalizerwin_load_winamp_filesel = gtk_file_dialog_new();
			gtk_file_dialog_set_title(equalizerwin_load_winamp_filesel,
						  _("Load equalizer preset"));
			gtk_file_dialog_open(equalizerwin_load_winamp_filesel,
					     GTK_WINDOW(equalizerwin), NULL,
					     equalizerwin_load_winamp_filesel_response,
					     NULL);
			break;
		case EQUALIZER_PRESETS_IMPORT_WINAMPFILE:
			if (equalizerwin_import_winamp_filesel)
				break;
			equalizerwin_import_winamp_filesel = gtk_file_dialog_new();
			gtk_file_dialog_set_title(equalizerwin_import_winamp_filesel,
						  _("Import equalizer presets"));
			gtk_file_dialog_open(equalizerwin_import_winamp_filesel,
					     GTK_WINDOW(equalizerwin), NULL,
					     equalizerwin_import_winamp_filesel_response,
					     NULL);
			break;

		case EQUALIZER_PRESETS_SAVE_PRESET:
			if (!equalizerwin_save_window)
				equalizerwin_create_list_window(equalizer_presets, _("Save preset"), &equalizerwin_save_window, GTK_SELECTION_SINGLE, &equalizerwin_save_entry, _("OK"), _("Cancel"), G_CALLBACK(equalizerwin_save_ok), G_CALLBACK(equalizerwin_save_select), G_CALLBACK(equalizerwin_save_activate));
			else
				gtk_window_present(GTK_WINDOW(equalizerwin_save_window));
			break;
		case EQUALIZER_PRESETS_SAVE_AUTOPRESET:
		{
			gchar *name;

			if (!equalizerwin_save_auto_window)
				equalizerwin_create_list_window(equalizer_auto_presets, _("Save auto-preset"), &equalizerwin_save_auto_window, GTK_SELECTION_SINGLE, &equalizerwin_save_auto_entry, _("OK"), _("Cancel"), G_CALLBACK(equalizerwin_save_auto_ok), G_CALLBACK(equalizerwin_save_auto_select), G_CALLBACK(equalizerwin_save_auto_activate));
			else
				gtk_window_present(GTK_WINDOW(equalizerwin_save_auto_window));
			if ((name = playlist_get_filename(get_playlist_position())) != NULL)
			{
				gtk_editable_set_text(GTK_EDITABLE(equalizerwin_save_auto_entry), g_basename(name));
				g_free(name);
			}
			break;
		}
		case EQUALIZER_PRESETS_SAVE_DEFAULT:
			equalizer_presets = equalizerwin_save_preset(equalizer_presets, "Default", "eq.preset");
			break;
		case EQUALIZER_PRESETS_SAVE_TO_FILE:
		{
			GtkFileDialog *dialog;
			gchar *songname;

			if (equalizerwin_save_filesel)
				break;

			dialog = gtk_file_dialog_new();
			equalizerwin_save_filesel = dialog;
			gtk_file_dialog_set_title(dialog, _("Save equalizer preset"));

			if ((songname = playlist_get_filename(get_playlist_position())) != NULL)
			{
				gchar *eqname = g_strdup_printf("%s.%s", songname, cfg.eqpreset_extension);
				GFile *initial;

				g_free(songname);
				initial = g_file_new_for_path(eqname);
				gtk_file_dialog_set_initial_file(dialog, initial);
				g_object_unref(initial);
				g_free(eqname);
			}

			gtk_file_dialog_save(dialog, GTK_WINDOW(equalizerwin),
					    NULL, equalizerwin_save_filesel_response,
					    NULL);
			break;
		}
		case EQUALIZER_PRESETS_SAVE_TO_WINAMPFILE:
			if (equalizerwin_save_winamp_filesel)
				break;
			equalizerwin_save_winamp_filesel = gtk_file_dialog_new();
			gtk_file_dialog_set_title(equalizerwin_save_winamp_filesel,
						  _("Save equalizer preset"));
			gtk_file_dialog_save(equalizerwin_save_winamp_filesel,
					     GTK_WINDOW(equalizerwin), NULL,
					     equalizerwin_save_winamp_filesel_response,
					     NULL);
			break;
		case EQUALIZER_PRESETS_DELETE_PRESET:
			if (!equalizerwin_delete_window)
				equalizerwin_create_list_window(equalizer_presets, _("Delete preset"), &equalizerwin_delete_window, GTK_SELECTION_MULTIPLE, NULL, _("Delete"), _("Close"), G_CALLBACK(equalizerwin_delete_delete), NULL, NULL);
			break;
		case EQUALIZER_PRESETS_DELETE_AUTOPRESET:
			if (!equalizerwin_delete_auto_window)
				equalizerwin_create_list_window(equalizer_auto_presets, _("Delete auto-preset"), &equalizerwin_delete_auto_window, GTK_SELECTION_MULTIPLE, NULL, _("Delete"), _("Close"), G_CALLBACK(equalizerwin_delete_auto_delete), NULL, NULL);
			break;
	        case EQUALIZER_PRESETS_CONFIGURE:
			if (!equalizerwin_configure_window)
			{
				equalizerwin_configure_window =
					equalizerwin_create_conf_window();
				g_signal_connect(equalizerwin_configure_window, "destroy",
						 G_CALLBACK(equalizerwin_clear_widget_ptr),
						 &equalizerwin_configure_window);
			}

			break;
	}
}

void equalizerwin_load_auto_preset(gchar * filename)
{
	gchar *presetfilename, *directory;
	ConfigFile *cfgfile;

	if (!cfg.equalizer_autoload)
		return;

	g_return_if_fail(filename != NULL);

	presetfilename = g_strdup_printf("%s.%s", filename, cfg.eqpreset_extension);

	/*
	 * First try to find a per file preset file
	 */
	if (strlen(cfg.eqpreset_extension) > 0 &&
	    (cfgfile = xmms_cfg_open_file(presetfilename)) != NULL)
	{
		g_free(presetfilename);
		equalizerwin_read_xmms_preset(cfgfile);
		xmms_cfg_free(cfgfile);
		return;
	}

	directory = g_dirname(filename);
	g_free(presetfilename);
	presetfilename = g_strdup_printf("%s/%s", directory, cfg.eqpreset_default_file);
	g_free(directory);

	/*
	 * Try to find a per directory preset file
	 */
	if (strlen(cfg.eqpreset_default_file) > 0 &&
	    (cfgfile = xmms_cfg_open_file(presetfilename)) != NULL)
	{
		equalizerwin_read_xmms_preset(cfgfile);
		xmms_cfg_free(cfgfile);
	}
	/*
	 * Fall back to the oldstyle auto presets
	 */
	else if (!equalizerwin_load_preset(equalizer_auto_presets, g_basename(filename)))
		equalizerwin_load_preset(equalizer_presets, "Default");
	g_free(presetfilename);
}

void equalizerwin_set_preamp(gfloat preamp)
{
	eqslider_set_position(equalizerwin_preamp, preamp);
	equalizerwin_eq_changed();
}

void equalizerwin_set_band(gint band, gfloat value)
{
	g_return_if_fail(band >= 0 && band < 10);
	eqslider_set_position(equalizerwin_bands[band], value);
}

gfloat equalizerwin_get_preamp(void)
{
	return eqslider_get_position(equalizerwin_preamp);
}

gfloat equalizerwin_get_band(gint band)
{
	g_return_val_if_fail(band >= 0 && band < 10, 0);
	return eqslider_get_position(equalizerwin_bands[band]);
}

static void equalizerwin_conf_apply_changes(void)
{
	gchar *start;

	g_free(cfg.eqpreset_default_file);
	g_free(cfg.eqpreset_extension);

	/* gtk_editable_get_chars() returned a fresh string; GTK4's
	 * gtk_editable_get_text() returns the entry's own buffer, so the
	 * string handed to cfg is copied here. */
	cfg.eqpreset_default_file = g_strdup(gtk_editable_get_text(GTK_EDITABLE(eqconfwin_options_eqdf_entry)));
	cfg.eqpreset_extension = g_strdup(gtk_editable_get_text(GTK_EDITABLE(eqconfwin_options_eqef_entry)));

	g_strstrip(cfg.eqpreset_default_file);
	start = cfg.eqpreset_default_file;
	/* Strip leading '.' */
	while (*start == '.')
		start++;
	if (start != cfg.eqpreset_default_file)
		g_memmove(cfg.eqpreset_default_file, start, strlen(start) + 1);

	g_strstrip(cfg.eqpreset_extension);
	start = cfg.eqpreset_extension;
	while (*start == '.')
		start++;
	if (start != cfg.eqpreset_extension)
		g_memmove(cfg.eqpreset_extension, start, strlen(start) + 1);
}

static void equalizerwin_conf_ok_cb(GtkWidget * w, gpointer data)
{
	equalizerwin_conf_apply_changes();
	gtk_window_destroy(GTK_WINDOW(equalizerwin_configure_window));
}

static void equalizerwin_conf_apply_cb(GtkWidget * w, gpointer data)
{
	equalizerwin_conf_apply_changes();
}

GtkWidget * equalizerwin_create_conf_window(void)
{
	GtkWidget *window, *notebook;
	GtkWidget *options_eqdf_box;
	GtkWidget *options_eqe_box;
	GtkWidget *options_eqdf;
	GtkWidget *options_eqe;
	GtkWidget *options_frame, *options_vbox;
	GtkWidget *options_grid;
	GtkWidget *vbox, *hbox, *instructions;
	GtkWidget *ok, *cancel, *apply;

	window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(window), _("Configure Equalizer"));
	/* gtk_window_set_policy(FALSE, FALSE, FALSE): not resizable. */
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(window), GTK_WINDOW(mainwin));

	/* gtk_container_border_width() has no GTK4 equivalent: the margins
	 * live on the child instead. */
	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(window), vbox);
	notebook = gtk_notebook_new();
	gtk_box_append(GTK_BOX(vbox), notebook);
	gtk_widget_set_hexpand(notebook, TRUE);
	gtk_widget_set_vexpand(notebook, TRUE);

	options_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(options_vbox, 5);
	gtk_widget_set_margin_end(options_vbox, 5);
	gtk_widget_set_margin_top(options_vbox, 5);
	gtk_widget_set_margin_bottom(options_vbox, 5);
	options_frame = gtk_frame_new(_("Options"));
	gtk_box_append(GTK_BOX(options_vbox), options_frame);
	options_grid = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(options_grid), 10);
	gtk_widget_set_margin_start(options_grid, 5);
	gtk_widget_set_margin_end(options_grid, 5);
	gtk_widget_set_margin_top(options_grid, 5);
	gtk_widget_set_margin_bottom(options_grid, 5);
	gtk_frame_set_child(GTK_FRAME(options_frame), options_grid);

	options_eqdf_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	options_eqdf = gtk_label_new(_("Directory preset file:"));
	gtk_box_append(GTK_BOX(options_eqdf_box), options_eqdf);
	eqconfwin_options_eqdf_entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(eqconfwin_options_eqdf_entry), 40);
	gtk_widget_set_size_request(eqconfwin_options_eqdf_entry, 115, -1);
	gtk_box_append(GTK_BOX(options_eqdf_box), eqconfwin_options_eqdf_entry);
	gtk_grid_attach(GTK_GRID(options_grid), options_eqdf_box, 0, 0, 1, 1);

	options_eqe_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	options_eqe = gtk_label_new(_("File preset extension:"));
	gtk_box_append(GTK_BOX(options_eqe_box), options_eqe);
	eqconfwin_options_eqef_entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(eqconfwin_options_eqef_entry), 20);
	gtk_widget_set_size_request(eqconfwin_options_eqef_entry, 55, -1);
	gtk_box_append(GTK_BOX(options_eqe_box), eqconfwin_options_eqef_entry);
	gtk_grid_attach(GTK_GRID(options_grid), options_eqe_box, 1, 0, 1, 1);
	instructions =
		gtk_label_new(_("If \"Auto\" is enabled on the equalizer, xmms "
				"will try to load equalizer presets like this:\n"
				"1: Look for a preset file in the directory of the "
				"file we are about to play.\n"
				"2: Look for a directory preset file in the same "
				"directory.\n"
				"3: Look for a preset saved with the "
				"\"auto-load\" feature\n"
				"4: Finally, try to load the \"default\" preset"));
	gtk_label_set_justify(GTK_LABEL(instructions), GTK_JUSTIFY_LEFT);
	gtk_box_append(GTK_BOX(options_vbox), instructions);
	gtk_widget_set_hexpand(instructions, TRUE);
	gtk_widget_set_vexpand(instructions, TRUE);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), options_vbox, gtk_label_new(_("Options")));

        /*
         * OK, Cancel & Apply
         */

	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_END becomes a homogeneous
	 * box aligned to the end of the window. */
	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(hbox), TRUE);
	gtk_widget_set_halign(hbox, GTK_ALIGN_END);

	gtk_box_append(GTK_BOX(vbox), hbox);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(equalizerwin_conf_ok_cb), NULL);
	gtk_box_append(GTK_BOX(hbox), ok);
	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), window);
	gtk_box_append(GTK_BOX(hbox), cancel);
	apply = gtk_button_new_with_label(_("Apply"));
	g_signal_connect(apply, "clicked", G_CALLBACK(equalizerwin_conf_apply_cb), NULL);
	gtk_box_append(GTK_BOX(hbox), apply);

	gtk_editable_set_text(GTK_EDITABLE(eqconfwin_options_eqdf_entry), cfg.eqpreset_default_file);
	gtk_editable_set_text(GTK_EDITABLE(eqconfwin_options_eqef_entry), cfg.eqpreset_extension);

	/* gtk_widget_show_all() + gtk_widget_grab_default(ok). */
	gtk_window_set_default_widget(GTK_WINDOW(window), ok);
	gtk_window_present(GTK_WINDOW(window));

	return window;
}
