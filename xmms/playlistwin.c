/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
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
#include "libxmms/dirbrowser.h"
#include "libxmms/util.h"
/* XSetWMProperties: gtk_window_set_wmclass() is gone in GTK4. */
#include <X11/Xutil.h>

GtkWidget *playlistwin;
static GtkWidget *playlistwin_url_window = NULL;
/* GTK4 menus (xmms-gtk4-trq): GtkItemFactory is gone. Each menu is a
 * GMenu model; every item activates through its own GSimpleAction in
 * one group inserted on the window, so the old gtk_widget_set_sensitive()
 * rules map onto g_simple_action_set_enabled(). Menus pop as
 * GtkPopoverMenu anchored on a one-pixel rect at the pointer - GTK4 has
 * no absolute menu positioning, so a menu opens beside the pointer
 * instead of with its top-left exactly on it (menus are outside the D4
 * pixel gate). */
static GSimpleActionGroup *playlistwin_menu_actions;
static GMenu *playlistwin_sort_menu, *playlistwin_sub_menu;
static GMenu *playlistwin_popup_menu, *playlistwin_save_menu;
/* One asynchronous GtkFileDialog at a time, mirroring the static
 * GtkFileSelection pointers the port replaced. */
static GtkFileDialog *playlistwin_save_filesel, *playlistwin_load_filesel;
static GtkWidget *playlistwin_sort_popover, *playlistwin_sub_popover;
static GtkWidget *playlistwin_popup_popover;
/* Row under the right-click, as gtk_item_factory_popup_data_from_widget()
 * used to carry into the callbacks; 0 means "via accelerator". */
static gint playlistwin_popup_pos;

/* The playlist's 1x composition surface and the GtkDrawingArea that
 * paints it at the skin scale; replaces the GdkPixmap backing store, its
 * hand-scaled copy and gdk_window_set_back_pixmap(). */
static cairo_surface_t *playlistwin_bg;
static GtkWidget *playlistwin_area = NULL;
static int playlistwin_resizing, playlistwin_resize_x, playlistwin_resize_y;
static int playlistwin_save_type;

gboolean playlistwin_focus = FALSE;

PlayList_List *playlistwin_list = NULL;
PButton *playlistwin_shade, *playlistwin_close;
static PlaylistSlider *playlistwin_slider = NULL;
static TextBox *playlistwin_time_min, *playlistwin_time_sec;
static TextBox *playlistwin_info, *playlistwin_sinfo;
static SButton *playlistwin_srew, *playlistwin_splay;
static SButton *playlistwin_spause, *playlistwin_sstop;
static SButton *playlistwin_sfwd, *playlistwin_seject;
static SButton *playlistwin_sscroll_up, *playlistwin_sscroll_down;
Vis *playlistwin_vis;

static GList *playlistwin_wlist = NULL;
static gboolean playlistwin_vis_enabled = FALSE;

static struct {
	int w, h;
} playlistwin_resizeq = {-1, -1};

struct overwrite_data {
	char *filename;
	int pls;
	GtkWidget *fsel;
};

extern TButton *mainwin_pl;

enum
{
	ADD_URL, ADD_DIR, ADD_FILE,
	SUB_MISC, SUB_ALL, SUB_CROP, SUB_SELECTED,
	SEL_INV, SEL_ZERO, SEL_ALL,
	MISC_SORT, MISC_FILEINFO, MISC_MISCOPTS, MISC_QUEUE,
	PLIST_NEW, PLIST_SAVE, PLIST_LOAD,
	SEL_LOOKUP, MISC_QUEUE_MANAGER
};

static void playlistwin_sort_menu_callback(gpointer cb_data, guint action, GtkWidget * w);
static void playlistwin_sub_menu_callback(gpointer cb_data, guint action, GtkWidget * w);
static void playlistwin_save_type_cb(gpointer cb_data, guint action, GtkWidget * w);
static void playlistwin_set_hints(void);
static void playlistwin_set_shade(gboolean shaded);
static void playlistwin_popup_menu_callback(gpointer cb_data, guint action, GtkWidget * w);
static void playlistwin_draw_frame(void);
static void playlistwin_pop_menu(GtkWidget ** slot, GMenu * model,
				 gint x_root, gint y_root);

static void playlistwin_paint(GtkDrawingArea *area, cairo_t *cr, gint width,
			      gint height, gpointer data)
{
	/* The skin scale applied here is the rectangle half of the
	 * playlist double-scaling; playlist_list_set_font()'s
	 * percent = scale * PLAYLIST_SCALE is the font half. Both are
	 * pinned, measured against the reference, by
	 * tests/test-playlist-font-scale.c and the golden baselines. */
	widget_surface_paint(cr, playlistwin_bg,
			     util_to_logical_scale(cfg.doublesize + 1));
}


enum
{
	PLAYLISTWIN_SORT_BYTITLE, PLAYLISTWIN_SORT_BYFILENAME,
	PLAYLISTWIN_SORT_BYPATH, PLAYLISTWIN_SORT_BYDATE,
	PLAYLISTWIN_SORT_SEL_BYTITLE, PLAYLISTWIN_SORT_SEL_BYFILENAME,
	PLAYLISTWIN_SORT_SEL_BYPATH, PLAYLISTWIN_SORT_SEL_BYDATE,
	PLAYLISTWIN_SORT_RANDOMIZE, PLAYLISTWIN_SORT_REVERSE,
	PLAYLISTWIN_SORT_SEL_RANDOMIZE,
};

enum {
	PLAYLISTWIN_SAVE_EXTENSION = 0, PLAYLISTWIN_SAVE_M3U, PLAYLISTWIN_SAVE_PLS
};

enum
{
	PLAYLISTWIN_REMOVE_DEAD_FILES, PLAYLISTWIN_PHYSICALLY_DELETE
};

static void playlistwin_update_info(void)
{
	char *text, *sel_text, *tot_text;
	gulong selection, total;
	gboolean selection_more, total_more;

	playlist_get_total_time(&total, &selection, &total_more, &selection_more);

	if (selection > 0 || (selection == 0 && !selection_more))
	{
		if (selection > 3600)
			sel_text = g_strdup_printf("%lu:%-2.2lu:%-2.2lu%s", selection / 3600, (selection / 60) % 60, selection % 60, (selection_more ? "+" : ""));
		else
			sel_text = g_strdup_printf("%lu:%-2.2lu%s", selection / 60, selection % 60, (selection_more ? "+" : ""));
	}
	else
		sel_text = g_strdup("?");
	if (total > 0 || (total == 0 && !total_more))
	{
		if (total > 3600)
			tot_text = g_strdup_printf("%lu:%-2.2lu:%-2.2lu%s", total / 3600, (total / 60) % 60, total % 60, total_more ? "+" : "");
		else
			tot_text = g_strdup_printf("%lu:%-2.2lu%s", total / 60, total % 60, total_more ? "+" : "");
	}
	else
		tot_text = g_strdup("?");
	text = g_strconcat(sel_text, "/", tot_text, NULL);
	textbox_set_text(playlistwin_info, text);
	g_free(text);
	g_free(tot_text);
	g_free(sel_text);
}

static void playlistwin_update_sinfo(void)
{
	char *posstr, *timestr, *title, *info, *dots;
	int pos, time, max_len;

	pos = get_playlist_position();
	title = playlist_get_songtitle(pos);
	time = playlist_get_songtime(pos);

	if (!title)
	{
		textbox_set_text(playlistwin_sinfo, "");
		return;
	}

	if (cfg.show_numbers_in_pl)
		posstr = g_strdup_printf("%d. ", pos + 1);
	else
		posstr = g_strdup("");

	max_len = (cfg.playlist_width - 35) / 5 - strlen(posstr);

	if (time != -1)
	{
		timestr = g_strdup_printf(" %d:%-2.2d", time / 60000,
					  (time / 1000) % 60);
		max_len -= strlen(timestr);
	}
	else
		timestr = g_strdup("");

	if (cfg.convert_underscore)
	{
		char *tmp;
		while ((tmp = strchr(title, '_')) != NULL)
			*tmp = ' ';
	}
	if (cfg.convert_twenty)
	{
		char *tmp, *tmp2;
		while ((tmp = strstr(title, "%20")) != NULL)
		{
			tmp2 = tmp + 3;
			*(tmp++) = ' ';
			while (*tmp2)
				*(tmp++) = *(tmp2++);
			*tmp = '\0';
		}
	}

	if (strlen(title) > max_len)
	{
		max_len -= 3;
		dots = "...";
	}
	else
		dots = "";

	info = g_strdup_printf("%s%-*.*s%s%s", posstr, max_len, max_len,
			       title, dots, timestr);
	g_free(posstr);
	g_free(title);
	g_free(timestr);

	textbox_set_text(playlistwin_sinfo, info);
	g_free(info);
}

gboolean playlistwin_item_visible(int index)
{
	if (index >= playlistwin_list->pl_first &&
	    index < (playlistwin_list->pl_first + playlistwin_list->pl_num_visible))
		return TRUE;
	return FALSE;
}

int playlistwin_get_toprow(void)
{
	if (playlistwin_list)
		return (playlistwin_list->pl_first);
	return (-1);
}

void playlistwin_set_toprow(int toprow)
{
	if (playlistwin_list)
		playlistwin_list->pl_first = toprow;
	playlistwin_update_list();
}

void playlistwin_update_list(void)
{
	g_return_if_fail(playlistwin_list != NULL);

	draw_widget(playlistwin_list);
	draw_widget(playlistwin_slider);
	playlistwin_update_info();
	playlistwin_update_sinfo();
}

static void playlistwin_create_mask(void)
{
	/* The GTK2 shape mask was a full-window 1-bit rectangle - the
	 * default X shape, i.e. a no-op whenever the window had not been
	 * shaped smaller - applied with gtk_widget_shape_combine_mask(),
	 * which GTK4 removed. GTK4 windows are never shaped, so the
	 * default is exactly what the mask produced. Applying real shapes
	 * (96c's handoff: the A1 rasters in skin.c) is xmms-gtk4-gh9;
	 * this is where playlistwin's would go. */
}

void playlistwin_set_shade_menu_cb(gboolean shaded)
{
	cfg.playlist_shaded = shaded;
	if (!cfg.show_wm_decorations)
		dock_shade(dock_window_list, playlistwin, PLAYLIST_HEIGHT);
	else
		util_set_default_window_size(GTK_WINDOW(playlistwin),
					     PLAYLIST_WIDTH, PLAYLIST_HEIGHT);

	if (shaded)
	{
		show_widget(playlistwin_sinfo);
		playlistwin_shade->pb_nx = 128;
		playlistwin_shade->pb_ny = 45;
		playlistwin_shade->pb_px = 150;
		playlistwin_shade->pb_py = 42;
		playlistwin_close->pb_nx = 138;
		playlistwin_close->pb_ny = 45;
	}
	else
	{
		hide_widget(playlistwin_sinfo);
		playlistwin_shade->pb_nx = 157;
		playlistwin_shade->pb_ny = 3;
		playlistwin_shade->pb_px = 62;
		playlistwin_shade->pb_py = 42;
		playlistwin_close->pb_nx = 167;
		playlistwin_close->pb_ny = 3;
	}

	playlistwin_create_mask();
	playlistwin_set_hints();
	draw_playlist_window(TRUE);
}

static void playlistwin_shade_toggle(void)
{
	playlistwin_set_shade(!cfg.playlist_shaded);
}

static void playlistwin_set_shade(gboolean shaded)
{
	/* GTK2 set the check item in mainwin's Options menu and the
	 * item's callback ran playlistwin_set_shade_menu_cb(); setting
	 * the state is silent now, so the work runs here (the same
	 * split kzl took in equalizerwin_set_shade()). */
	mainwin_menu_set_checked("opt-playlist-shade", shaded);
	playlistwin_set_shade_menu_cb(shaded);
}

void playlistwin_raise(void)
{
	GdkSurface *surface;

	if (!cfg.playlist_visible)
		return;
	/* gdk_window_raise() is gone; XRaiseWindow stacks without the
	 * focus change gtk_window_present() makes. */
	surface = gtk_native_get_surface(GTK_NATIVE(playlistwin));
	if (surface)
		XRaiseWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
			     GDK_SURFACE_XID(surface));
}

static void playlistwin_release(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	/* While the playlist popup is up its pointer grab (GTK2) sent every
	 * release to the popup, which destroyed it and fired the selected
	 * item. Without a grab API the popup polls the button itself (see
	 * playlist_popup.c); a release that lands here closes it the same
	 * way. */
	if (playlist_popup_open())
	{
		playlist_popup_destroy();
		return;
	}

	if (event->button == 3)
		return;

	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);

	/* gdk_pointer_ungrab() + gdk_flush() removed with the grab: see
	 * mainwin_release and widget.c. */
	if (playlistwin_resizing)
		playlistwin_resizing = FALSE;
	else if (dock_is_moving(playlistwin))
		dock_move_release(playlistwin);
	else
	{
		handle_release_cb(playlistwin_wlist, widget, event);
		playlist_popup_destroy();
		draw_playlist_window(FALSE);
	}
}

void playlistwin_scroll(int num)
{
	playlistwin_list->pl_first += num;
	playlistwin_update_list();
}

static void playlistwin_scroll_up_pushed(void)
{
	playlistwin_list->pl_first -= 3;
	playlistwin_update_list();
}

static void playlistwin_scroll_down_pushed(void)
{
	playlistwin_list->pl_first += 3;
	playlistwin_update_list();
}

static void playlistwin_select_all(void)
{
	playlist_select_all(TRUE);
	playlistwin_list->pl_prev_selected = 0;
	playlistwin_list->pl_prev_min = 0;
	playlistwin_list->pl_prev_max = get_playlist_length()-1;
	playlistwin_update_list();
}

static void playlistwin_select_none(void)
{
	playlist_select_all(FALSE);
	playlistwin_list->pl_prev_selected = -1;
	playlistwin_list->pl_prev_min = -1;
	playlistwin_update_list();
}

static void playlistwin_inverse_selection(void)
{
	playlist_select_invert_all();
	playlistwin_list->pl_prev_selected=-1;
	playlistwin_list->pl_prev_min=-1;
	playlistwin_update_list();
}

static void playlistwin_resize(int width, int height)
{
	int bx, by, nw, nh;
	cairo_surface_t *oldbg;
	gboolean dummy;

	bx = (width - 275) / 25;
	nw = (bx * 25) + 275;
	if (nw < 275)
		nw = 275;

	if (!cfg.playlist_shaded)
	{
		by = (height - 58) / 29;
		nh = (by * 29) + 58;
		if (nh < 116)
			nh = 116;
	}
	else
		nh = cfg.playlist_height;

	if (nw == cfg.playlist_width && nh == cfg.playlist_height)
		return;

	cfg.playlist_width = nw;
	cfg.playlist_height = nh;

	resize_widget(playlistwin_list, cfg.playlist_width - 31, cfg.playlist_height - 58);
	move_widget(playlistwin_slider, cfg.playlist_width - 15, 20);
	resize_widget(playlistwin_sinfo, cfg.playlist_width - 35, 14);
	playlistwin_update_sinfo();
	move_widget(playlistwin_shade, cfg.playlist_width - 21, 3);
	move_widget(playlistwin_close, cfg.playlist_width - 11, 3);
	move_widget(playlistwin_time_min, cfg.playlist_width - 82, cfg.playlist_height - 15);
	move_widget(playlistwin_time_sec, cfg.playlist_width - 64, cfg.playlist_height - 15);
	move_widget(playlistwin_info, cfg.playlist_width - 143, cfg.playlist_height - 28);
	move_widget(playlistwin_srew, cfg.playlist_width - 144, cfg.playlist_height - 16);
	move_widget(playlistwin_splay, cfg.playlist_width - 138, cfg.playlist_height - 16);
	move_widget(playlistwin_spause, cfg.playlist_width - 128, cfg.playlist_height - 16);
	move_widget(playlistwin_sstop, cfg.playlist_width - 118, cfg.playlist_height - 16);
	move_widget(playlistwin_sfwd, cfg.playlist_width - 109, cfg.playlist_height - 16);
	move_widget(playlistwin_seject, cfg.playlist_width - 100, cfg.playlist_height - 16);
	move_widget(playlistwin_sscroll_up, cfg.playlist_width - 14, cfg.playlist_height - 35);
	move_widget(playlistwin_sscroll_down, cfg.playlist_width - 14, cfg.playlist_height - 30);
	resize_widget(playlistwin_slider, 8, cfg.playlist_height - 58);
	if (cfg.playlist_width >= 350)
	{
		move_widget(playlistwin_vis, cfg.playlist_width - 223, cfg.playlist_height - 26);
		if (playlistwin_vis_enabled)
			show_widget(playlistwin_vis);
	}
	else
		hide_widget(playlistwin_vis);

	oldbg = playlistwin_bg;
	playlistwin_bg = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
						    cfg.playlist_width,
						    cfg.playlist_height);
	widget_list_change_surface(playlistwin_wlist, playlistwin_bg);
	playlistwin_create_mask();

	playlistwin_draw_frame();
	draw_widget_list(playlistwin_wlist, &dummy, TRUE);
	clear_widget_list_redraw(playlistwin_wlist);
	playlistwin_queue_redraw();
	cairo_surface_destroy(oldbg);
}

static gboolean playlistwin_resize_handler(gpointer data)
{
	/* GDK_THREADS_ENTER/LEAVE are gone: GTK4 has no GTK lock. */
	playlistwin_resize(playlistwin_resizeq.w, playlistwin_resizeq.h);

	playlistwin_resizeq.w = -1;
	playlistwin_resizeq.h = -1;

	return FALSE;
}

static void playlistwin_queue_resize(int width, int height)
{
	if (playlistwin_resizeq.w == -1)
		g_idle_add_full(G_PRIORITY_HIGH_IDLE,
				playlistwin_resize_handler, NULL, NULL);

	playlistwin_resizeq.w = width;
	playlistwin_resizeq.h = height;
}

static void playlistwin_motion(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	/* The popup's grab used to swallow this motion; the popup tracks
	 * the pointer itself now (playlist_popup.c). */
	if (playlist_popup_open())
		return;

	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);

	if (playlistwin_resizing)
	{
		playlistwin_resize(event->x + playlistwin_resize_x,
				   event->y + playlistwin_resize_y);
		/* GTK2's gdk_window_set_hints(MIN|MAX) pinned the size
		 * against the WM during the drag; the window is
		 * undecorated on this path, and gtk_window_set_default_size
		 * both applies the size here and keeps GTK's idea of it
		 * current (verified: it resizes a mapped window). */
		util_set_default_window_size(GTK_WINDOW(playlistwin),
					     PLAYLIST_WIDTH, PLAYLIST_HEIGHT);
		playlistwin_create_mask();
		playlistwin_queue_redraw();
		draw_playlist_window(TRUE);
	}
	else if (dock_is_moving(playlistwin))
	{
		dock_move_motion(playlistwin, event);
	}
	else
	{
		handle_motion_cb(playlistwin_wlist, widget, event);
		draw_playlist_window(FALSE);
	}
	/* GTK2 discarded the backlog of MotionNotify events here
	 * (gdk_flush() + XCheckMaskEvent). GTK4 owns the event queue and
	 * there is nothing to discard: every dispatched motion carries its
	 * own coordinates, so the drag converges on the same final
	 * position. */
}

/* gtk_widget_destroyed() is gone; GtkWidget::destroy survives, so this
 * is its body: clear a static widget pointer when the widget dies. */
static void playlistwin_widget_destroyed(GtkWidget *widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void playlistwin_show_filebrowser(void)
{
	static GtkWidget *filebrowser;
	if (filebrowser != NULL)
		return;

	/* util_create_filebrowser() is the GTK4 browser window (util.c,
	 * xmms-gtk4-s9m); it presents itself. */
	filebrowser = util_create_filebrowser(FALSE);
	g_signal_connect(filebrowser, "destroy",
			 G_CALLBACK(playlistwin_widget_destroyed), &filebrowser);
}



static void playlistwin_url_ok_clicked(GtkWidget * w, GtkWidget * entry)
{
	const char *text;
	char *temp, *stripped;

	/* gtk_editable_get_text() returns the editable's own (const)
	 * buffer; strip a copy, as the GTK2 in-place g_strstrip() did. */
	text = gtk_editable_get_text(GTK_EDITABLE(entry));
	if (text && *text)
	{
		stripped = g_strdup(text);
		g_strstrip(stripped);
		if(strstr(stripped, ":/") == NULL && stripped[0] != '/')
			temp = g_strconcat("http://", stripped, NULL);
		else
			temp = g_strdup(stripped);
		playlist_add_url_string(temp);
		g_free(temp);
		g_free(stripped);
	}
	gtk_window_destroy(GTK_WINDOW(playlistwin_url_window));
}

void playlistwin_show_add_url_window(void)
{
	if(!playlistwin_url_window)
	{
		playlistwin_url_window = util_create_add_url_window(_("Enter URL to add:"), playlistwin_url_ok_clicked, NULL);
		gtk_window_set_transient_for(GTK_WINDOW(playlistwin_url_window), GTK_WINDOW(playlistwin));
		g_signal_connect(playlistwin_url_window, "destroy",
				 G_CALLBACK(playlistwin_widget_destroyed),
				 &playlistwin_url_window);
		gtk_window_present(GTK_WINDOW(playlistwin_url_window));
	}

}

static void playlistwin_add_dir_handler(char * dir)
{
	g_free(cfg.filesel_path);
	cfg.filesel_path = g_strdup(dir);
	playlist_add_dir(dir);
}

static void playlistwin_show_dirbrowser(void)
{
	static GtkWidget *dir_browser;

	if (dir_browser)
		return;

	dir_browser = xmms_create_dir_browser(_("Select directory to add:"),
					      cfg.filesel_path,
					      GTK_SELECTION_MULTIPLE,
					      playlistwin_add_dir_handler);
	g_signal_connect(dir_browser, "destroy",
			 G_CALLBACK(playlistwin_widget_destroyed), &dir_browser);
	gtk_window_set_transient_for(GTK_WINDOW(dir_browser),
				     GTK_WINDOW(playlistwin));
	gtk_widget_show(dir_browser);
}

static void playlistwin_fileinfo(void)
{
	/*
	 * Show the first selected file, or the
	 * current file if nothing is selected
	 */
	GList *list = playlist_get_selected();
	if (list != NULL)
	{
		playlist_fileinfo(GPOINTER_TO_INT(list->data));
		g_list_free(list);
	}
	else
		playlist_fileinfo_current();
}

/* gtk_widget_set_sensitive() on a menu item becomes
 * g_simple_action_set_enabled() on the item's action. */
static void playlistwin_menu_set_sensitive(const gchar *name,
					   gboolean sensitive)
{
	GAction *action;

	action = g_action_map_lookup_action(G_ACTION_MAP(playlistwin_menu_actions),
					    name);
	if (action)
		g_simple_action_set_enabled(G_SIMPLE_ACTION(action), sensitive);
}

static void playlistwin_set_sensitive_popupmenu(void)
{
	gboolean set;

	set = playlist_get_num_selected() > 0;

	playlistwin_menu_set_sensitive("remove-selected", set);
	playlistwin_menu_set_sensitive("read-extended-info", set);
	playlistwin_menu_set_sensitive("physically-delete", set);
}

static void playlistwin_set_sensitive_sortmenu(void)
{
	gboolean set;

	set = playlist_get_num_selected() > 1;

	playlistwin_menu_set_sensitive("sort-sel-by-title", set);
	playlistwin_menu_set_sensitive("sort-sel-by-filename", set);
	playlistwin_menu_set_sensitive("sort-sel-by-path", set);
	playlistwin_menu_set_sensitive("sort-sel-by-date", set);
	playlistwin_menu_set_sensitive("sort-sel-randomize", set);
}

static void playlistwin_dialog_response_destroy(GtkDialog *dialog,
						gint response,
						gpointer data)
{
	gtk_window_destroy(GTK_WINDOW(dialog));
}

static void playlistwin_save_playlist_error(char* path, GtkWidget *filesel)
{
	GtkWidget *dialog, *label, *ok;
	char *text;

	text = g_strdup_printf(_("Error writing playlist \"%s\": %s"),
			       path, strerror(errno));
	dialog = gtk_dialog_new_with_buttons(_("Unable to write playlist!"),
					     GTK_WINDOW(filesel), 0,
					     _("OK"), GTK_RESPONSE_OK, NULL);
	label = gtk_label_new(text);
	g_free(text);
	gtk_widget_set_margin_start(label, 10);
	gtk_widget_set_margin_end(label, 10);
	gtk_widget_set_margin_top(label, 10);
	gtk_widget_set_margin_bottom(label, 10);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       label);

	ok = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog),
						GTK_RESPONSE_OK);
	gtk_window_set_default_widget(GTK_WINDOW(dialog), ok);
	g_signal_connect(dialog, "response",
			 G_CALLBACK(playlistwin_dialog_response_destroy), NULL);

	gtk_widget_show(dialog);
}

static void playlistwin_check_overwrite_response(GtkDialog *dialog,
						 gint response,
						 gpointer user_data)
{
	struct overwrite_data *data = user_data;

	if (response == GTK_RESPONSE_OK)
	{
		if (!playlist_save(data->filename, data->pls))
			playlistwin_save_playlist_error(data->filename,
							data->fsel);
		/* The GtkFileDialog has already closed by the time the
		 * save runs, so there is nothing to hide on success. */
	}
	/* GTK2 freed data on save and cancel and leaked it on a failed
	 * save; freeing here on every path is the same code without the
	 * leak. The filename is ours too: GTK2 borrowed it from the
	 * GtkFileSelection that outlived the dialog, while
	 * g_file_get_path() hands out a fresh string. */
	g_free(data->filename);
	g_free(data);
	gtk_window_destroy(GTK_WINDOW(dialog));
}

static void playlistwin_check_overwrite(GtkWidget *filesel, char *filename, int pls)
{
	GtkWidget *dialog, *label, *overwrite;
	char *text;
	struct overwrite_data *data;

	data = g_malloc0(sizeof (*data));
	data->filename = filename;
	data->pls = pls;
	data->fsel = filesel;

	dialog = gtk_dialog_new_with_buttons(_("File exists!"),
					     GTK_WINDOW(filesel), 0,
					     _("Overwrite"), GTK_RESPONSE_OK,
					     _("Cancel"), GTK_RESPONSE_CANCEL,
					     NULL);

	text = g_strdup_printf(_("%s already exists."), filename);
	label = gtk_label_new(text);
	g_free(text);
	gtk_widget_set_margin_start(label, 10);
	gtk_widget_set_margin_end(label, 10);
	gtk_widget_set_margin_top(label, 10);
	gtk_widget_set_margin_bottom(label, 10);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       label);

	overwrite = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog),
						       GTK_RESPONSE_OK);
	gtk_window_set_default_widget(GTK_WINDOW(dialog), overwrite);
	g_signal_connect(dialog, "response",
			 G_CALLBACK(playlistwin_check_overwrite_response),
			 data);

	gtk_widget_show(dialog);
}

/* Folder to start a playlist file dialog in: playlist_path is usually
 * a directory with a trailing slash (the save/load flows store the
 * directory), but older configs carry the playlist file itself. */
static GFile *playlistwin_path_folder(const gchar * path)
{
	gchar *trimmed;
	GFile *folder;
	gsize len;

	if (!path || !*path)
		return NULL;
	trimmed = g_strdup(path);
	len = strlen(trimmed);
	while (len > 1 && trimmed[len - 1] == '/')
		trimmed[--len] = '\0';
	if (!g_file_test(trimmed, G_FILE_TEST_IS_DIR))
	{
		gchar *dir = g_path_get_dirname(trimmed);

		g_free(trimmed);
		trimmed = dir;
	}
	folder = g_file_new_for_path(trimmed);
	g_free(trimmed);
	return folder;
}

/* The body of the old playlistwin_save_filesel_ok(), with the path
 * handed over by GtkFileDialog's save callback. Takes ownership of
 * filename: the overwrite dialog keeps it until the user answers. */
static void playlistwin_save_to(char *filename)
{
	char *slash;
	struct stat statd;
	int len;
	gboolean pls = FALSE;

	if (util_filebrowser_is_dir(filename))
	{
		g_free(filename);
		return;
	}

	if ((slash = strrchr(filename, '/')) != NULL)
		len = slash - filename + 1;
	else
		len = strlen(filename);

	if (playlistwin_save_type == PLAYLISTWIN_SAVE_EXTENSION)
	{
		char *ext;
		int error = FALSE;
		if ((ext = strrchr(filename, '.')) != NULL && ext > slash)
		{
			if (!strcmp(ext, ".pls"))
				pls = TRUE;
			else if (strcmp(ext, ".m3u"))
				error = TRUE;
		}
		else
			error = TRUE;
		if (error)
		{
			char *m;
			GtkWidget *w;
			m = g_strdup_printf(_("Unknown file type for %s.\n"
					      "The filename of the playlist should end "
					      "in either \".m3u\" or \".pls\"."),
					    filename);
			w = xmms_show_message(_("Unable to save playlist"), m,
					      _("OK"), TRUE, NULL, NULL);
			gtk_window_set_transient_for(GTK_WINDOW(w),
						     GTK_WINDOW(playlistwin));

			g_free(m);
			g_free(filename);
			return;
		}
	}
	else if (playlistwin_save_type == PLAYLISTWIN_SAVE_PLS)
		pls = TRUE;

	g_free(cfg.playlist_path);
	cfg.playlist_path = g_strndup(filename, len);

	if (stat(filename, &statd) == 0)
	{
		/* The overwrite dialog keeps filename until the user
		 * answers (its response handler frees it). */
		playlistwin_check_overwrite(playlistwin, filename, pls);
		return;
	}
	if (!playlist_save(filename, pls))
		playlistwin_save_playlist_error(filename, playlistwin);
	g_free(filename);
}

static void playlistwin_save_filesel_response(GObject * source,
					      GAsyncResult * result,
					      gpointer data)
{
	GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
	GFile *file;
	char *filename;

	file = gtk_file_dialog_save_finish(dialog, result, NULL);
	playlistwin_save_filesel = NULL;
	if (file)
	{
		filename = g_file_get_path(file);
		g_object_unref(file);
		if (filename)
			playlistwin_save_to(filename);
	}
	g_object_unref(dialog);
}

static void playlistwin_load_filesel_response(GObject * source,
					      GAsyncResult * result,
					      gpointer data)
{
	GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
	GFile *file;
	char *filename, *text, *tmp;

	file = gtk_file_dialog_open_finish(dialog, result, NULL);
	playlistwin_load_filesel = NULL;
	if (file)
	{
		filename = g_file_get_path(file);
		g_object_unref(file);
		if (filename)
		{
			text = g_strdup(filename);
			if ((tmp = strrchr(text, '/')) != NULL)
				*(tmp + 1) = '\0';
			g_free(cfg.playlist_path);
			cfg.playlist_path = g_strdup(text);
			g_free(text);

			playlist_clear();
			mainwin_clear_song_info();
			mainwin_set_info_text();

			playlist_load(filename);
			g_free(filename);
		}
	}
	g_object_unref(dialog);
}

static void playlistwin_show_sub_misc_menu(void)
{
	WidgetEvent event;

	playlistwin_menu_set_sensitive("physically-delete",
				       playlist_get_num_selected() > 0);
	/* gdk_window_get_pointer(NULL, ...) is gone: ask GDK where the
	 * pointer is now (the drag-menu popup owns it at this moment). */
	memset(&event, 0, sizeof(event));
	widget_event_update_pointer(playlistwin, &event);
	playlistwin_popup_pos = 0;
	playlistwin_pop_menu(&playlistwin_sub_popover, playlistwin_sub_menu,
			     event.x_root, event.y_root);
}

static void playlistwin_show_load_filesel(void)
{
	GtkFileDialog *dialog;

	if (playlistwin_load_filesel)
		return;
	dialog = gtk_file_dialog_new();
	playlistwin_load_filesel = dialog;
	gtk_file_dialog_set_title(dialog, _("Load playlist"));
	if (cfg.playlist_path)
	{
		GFile *folder = playlistwin_path_folder(cfg.playlist_path);

		if (folder)
		{
			gtk_file_dialog_set_initial_folder(dialog, folder);
			g_object_unref(folder);
		}
	}
	gtk_file_dialog_open(dialog, GTK_WINDOW(playlistwin), NULL,
			     playlistwin_load_filesel_response, NULL);
}

static void playlistwin_save_type_selected(GtkDropDown * dropdown,
					   GParamSpec * pspec, gpointer data)
{
	guint selected = gtk_drop_down_get_selected(dropdown);

	if (selected != GTK_INVALID_LIST_POSITION)
		playlistwin_save_type = selected;
}

/* Save flow, two steps: GTK2 parked a GtkOptionMenu in the file
 * dialog's "Save options" frame, but GTK4's GtkFileDialog chrome
 * cannot be extended, so the type chooser is a small dialog of its
 * own. It reads trq's playlistwin_save_menu model for its rows, and
 * "Save..." opens the GtkFileDialog. */
static void playlistwin_save_options_response(GtkDialog * dialog,
					      gint response, gpointer data)
{
	if (response == GTK_RESPONSE_OK && !playlistwin_save_filesel)
	{
		GtkFileDialog *filesel;

		filesel = gtk_file_dialog_new();
		playlistwin_save_filesel = filesel;
		gtk_file_dialog_set_title(filesel, _("Save playlist"));
		if (cfg.playlist_path)
		{
			GFile *folder = playlistwin_path_folder(cfg.playlist_path);

			if (folder)
			{
				gtk_file_dialog_set_initial_folder(filesel,
								   folder);
				g_object_unref(folder);
			}
		}
		gtk_file_dialog_save(filesel, GTK_WINDOW(playlistwin), NULL,
				     playlistwin_save_filesel_response, NULL);
	}
	gtk_window_destroy(GTK_WINDOW(dialog));
}

static void playlistwin_show_save_filesel(void)
{
	GtkWidget *dialog, *box, *label, *dropdown;
	GtkStringList *types;
	guint i, n, items;

	/*
	 * I18N: "Save options" here is "options for saving, not "save
	 * the options"
	 */
	dialog = gtk_dialog_new_with_buttons(_("Save options"),
					     GTK_WINDOW(playlistwin),
					     GTK_DIALOG_MODAL |
					     GTK_DIALOG_DESTROY_WITH_PARENT,
					     _("_Cancel"), GTK_RESPONSE_CANCEL,
					     _("_Save..."), GTK_RESPONSE_OK,
					     NULL);

	/* Flatten playlistwin_save_menu's two sections - "By extension"
	 * then m3u/pls - into the dropdown's rows; the indexes line up
	 * with the PLAYLISTWIN_SAVE_* enum. */
	types = gtk_string_list_new(NULL);
	n = g_menu_model_get_n_items(G_MENU_MODEL(playlistwin_save_menu));
	for (i = 0; i < n; i++)
	{
		GMenuModel *section;
		guint j;

		section = g_menu_model_get_item_link(G_MENU_MODEL(playlistwin_save_menu),
						     i, G_MENU_LINK_SECTION);
		if (!section)
			continue;
		items = g_menu_model_get_n_items(section);
		for (j = 0; j < items; j++)
		{
			const gchar *item_label = NULL;

			if (g_menu_model_get_item_attribute(section, j,
							    G_MENU_ATTRIBUTE_LABEL,
							    "s", &item_label))
				gtk_string_list_append(types, item_label);
		}
		g_object_unref(section);
	}
	dropdown = gtk_drop_down_new(G_LIST_MODEL(types), NULL);
	items = g_list_model_get_n_items(G_LIST_MODEL(types));
	g_object_unref(types);
	if (playlistwin_save_type < items)
		gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown),
					   playlistwin_save_type);
	g_signal_connect(dropdown, "notify::selected",
			 G_CALLBACK(playlistwin_save_type_selected), NULL);

	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_margin_start(box, 10);
	gtk_widget_set_margin_end(box, 10);
	gtk_widget_set_margin_top(box, 10);
	gtk_widget_set_margin_bottom(box, 10);
	label = gtk_label_new(_("Determine file type:"));
	gtk_box_append(GTK_BOX(box), label);
	gtk_box_append(GTK_BOX(box), dropdown);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       box);

	g_signal_connect(dialog, "response",
			 G_CALLBACK(playlistwin_save_options_response), NULL);
	gtk_window_present(GTK_WINDOW(dialog));
}

static void playlistwin_save_type_cb(gpointer cb_data, guint action, GtkWidget * w)
{
	playlistwin_save_type = action;
}

static void playlistwin_popup_handler(int item)
{
	switch (item)
	{
		/* Add button */
		case ADD_URL:
			playlistwin_show_add_url_window();
			break;
		case ADD_DIR:
			playlistwin_show_dirbrowser();
			break;
		case ADD_FILE:
			playlistwin_show_filebrowser();
			break;

		/* Sub Button */
		case SUB_MISC:
			playlistwin_show_sub_misc_menu();
			break;
		case SUB_ALL:
			playlist_clear();
			mainwin_clear_song_info();
			mainwin_set_info_text();
			break;
		case SUB_CROP:
			playlist_delete(TRUE);
			break;
		case SUB_SELECTED:
			playlist_delete(FALSE);
			break;

		/* Select button */
		case SEL_INV:
			playlistwin_inverse_selection();
			break;
		case SEL_ZERO:
			playlistwin_select_none();
			break;
		case SEL_ALL:
			playlistwin_select_all();
			break;

		/* Misc button */
		case MISC_SORT: {
			WidgetEvent event;

			playlistwin_set_sensitive_sortmenu();
			/* gdk_window_get_pointer(NULL, ...) is gone:
			 * ask GDK where the pointer is now (the
			 * drag-menu popup owns it at this moment). */
			memset(&event, 0, sizeof(event));
			widget_event_update_pointer(playlistwin, &event);
			playlistwin_popup_pos = 0;
			playlistwin_pop_menu(&playlistwin_sort_popover,
					     playlistwin_sort_menu,
					     event.x_root, event.y_root);
			break;
		}
		case MISC_FILEINFO:
			playlistwin_fileinfo();
			break;
		case MISC_MISCOPTS:
			break;

		/* Playlist button */
		case PLIST_NEW:
			playlist_clear();
			mainwin_clear_song_info();
			mainwin_set_info_text();
			break;
		case PLIST_SAVE:
			playlistwin_show_save_filesel();
			break;
		case PLIST_LOAD:
			playlistwin_show_load_filesel();
			break;
	}
}

static gboolean inside_sensitive_widgets(int x, int y)
{
	return (inside_widget(x, y, playlistwin_list) ||
		inside_widget(x, y, playlistwin_slider) ||
		inside_widget(x, y, playlistwin_close) ||
		inside_widget(x, y, playlistwin_shade) ||
		inside_widget(x, y, playlistwin_time_min) ||
		inside_widget(x, y, playlistwin_time_sec) ||
		inside_widget(x, y, playlistwin_info) ||
		inside_widget(x, y, playlistwin_vis) ||
		inside_widget(x, y, playlistwin_srew) ||
		inside_widget(x, y, playlistwin_splay) ||
		inside_widget(x, y, playlistwin_spause) ||
		inside_widget(x, y, playlistwin_sstop) ||
		inside_widget(x, y, playlistwin_sfwd) ||
		inside_widget(x, y, playlistwin_seject) ||
		inside_widget(x, y, playlistwin_sscroll_up) ||
		inside_widget(x, y, playlistwin_sscroll_down));
}

#define REGION_L(x1,x2,y1,y2)			\
(event->x >= (x1) && event->x < (x2) &&		\
 event->y >= cfg.playlist_height - (y1) &&	\
 event->y < cfg.playlist_height - (y2))
#define REGION_R(x1,x2,y1,y2)			\
(event->x >= cfg.playlist_width - (x1) &&	\
 event->x < cfg.playlist_width - (x2) &&	\
 event->y >= cfg.playlist_height - (y1) &&	\
 event->y < cfg.playlist_height - (y2))

static void playlistwin_paste_ready(GObject * source, GAsyncResult * res,
				    gpointer user_data);

static void playlistwin_press(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	int xpos, ypos;
	int scale = cfg.doublesize + 1;

	/* While the playlist popup is up, its pointer grab (GTK2) dropped
	 * presses; the popup owns the interaction until the release. */
	if (playlist_popup_open())
		return;

	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);

	dock_get_widget_pos(playlistwin, &xpos, &ypos);
	if (event->button == 1 && !cfg.show_wm_decorations &&
	    ((!cfg.playlist_shaded && event->x > cfg.playlist_width - 20 &&
	      event->y > cfg.playlist_height - 20) ||
	     (cfg.playlist_shaded &&
	      event->x >= cfg.playlist_width - 31 &&
	      event->x < cfg.playlist_width - 22)))
	{
		if (hint_move_resize_available())
		{
			hint_move_resize(playlistwin, event->x_root,
					 event->y_root, FALSE);
		}
		else
		{
			playlistwin_resizing = TRUE;
			playlistwin_resize_x = cfg.playlist_width - event->x;
			playlistwin_resize_y = cfg.playlist_height - event->y;
			playlistwin_raise();
		}
	}
	else if (event->button == 1 && REGION_L(12, 37, 29, 11))
	{
		int nx[] = {0, 0, 0}, ny[] = {111, 130, 149};
		int sx[] = {23, 23, 23}, sy[] = {111, 130, 149};
		int barx = 48, bary = 111;

		playlist_popup(xpos + 12 * scale,
			       ypos + (cfg.playlist_height - (3 * 18) - 11) * scale, 3,
			       nx, ny, sx, sy, barx, bary,
			       ADD_URL, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_L(41, 66, 29, 11))
	{
		int nx[] = {54, 54, 54, 54}, ny[] = {168, 111, 130, 149};
		int sx[] = {77, 77, 77, 77}, sy[] = {168, 111, 130, 149};
		int barx = 100, bary = 111;

		playlist_popup(xpos + 41 * scale,
			       ypos + (cfg.playlist_height - (4 * 18) - 11) * scale,  4,
			       nx, ny, sx, sy, barx, bary,
			       SUB_MISC, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_L(70, 95, 29, 11))
	{
		int nx[] = {104, 104, 104}, ny[] = {111, 130, 149};
		int sx[] = {127, 127, 127}, sy[] = {111, 130, 149};
		int barx = 150, bary = 111;

		playlist_popup(xpos + 70 * scale,
			       ypos + (cfg.playlist_height - (3 * 18) - 11) * scale, 3,
			       nx, ny, sx, sy, barx, bary,
			       SEL_INV, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_L(99, 124, 29, 11))
	{
		int nx[] = {154, 154, 154}, ny[] = {111, 130, 149};
		int sx[] = {177, 177, 177}, sy[] = {111, 130, 149};
		int barx = 200, bary = 111;

		playlist_popup(xpos + 99 * scale,
			       ypos + (cfg.playlist_height - (3 * 18) - 11) * scale, 3,
			       nx, ny, sx, sy, barx, bary,
			       MISC_SORT, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_R(46, 23, 29, 11))
	{
		int nx[] = {204, 204, 204}, ny[] = {111, 130, 149};
		int sx[] = {227, 227, 227}, sy[] = {111, 130, 149};
		int barx = 250, bary = 111;

		playlist_popup(xpos + (cfg.playlist_width - 46) * scale,
			       ypos + (cfg.playlist_height - (3 * 18) - 11) * scale, 3,
			       nx, ny, sx, sy, barx, bary,
			       PLIST_NEW, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_R(82, 54, 15, 9))
	{
		if (cfg.timer_mode == TIMER_ELAPSED)
			cfg.timer_mode = TIMER_REMAINING;
		else
			cfg.timer_mode = TIMER_ELAPSED;
	}
	else if (event->button == 2 && (event->n_press == 1) &&
		inside_widget(event->x, event->y, playlistwin_list))
	{
		gdk_clipboard_read_text_async(gdk_display_get_primary_clipboard
					      (gdk_display_get_default()),
					      NULL, playlistwin_paste_ready,
					      NULL);
	}
	else if (cfg.playlist_width >= 350 && REGION_R(223, 151, 26, 10))
	{
		if (event->button == 1)
		{
			cfg.vis_type++;
			if (cfg.vis_type > VIS_OFF)
				cfg.vis_type = VIS_ANALYZER;
			mainwin_vis_set_type(cfg.vis_type);
		}
		else if (event->button == 3)
		{
			/* The event already carries the root coordinates
			 * GTK2 queried the pointer for. */
			util_menu_popup(mainwin_vis_menu, event->x_root,
					event->y_root);
		}
	}
	else if (event->button == 1 && event->n_press == 1 &&
		 !inside_sensitive_widgets(event->x, event->y) &&
		 (cfg.easy_move || event->y < 14))
	{
		if (hint_move_resize_available())
		{
			hint_move_resize(playlistwin, event->x_root,
					 event->y_root, TRUE);
		}
		else
		{
			playlistwin_raise();
			dock_move_press(dock_window_list, playlistwin,
					event, FALSE);
		}
	}
	else if (event->button == 1 && event->n_press == 2 &&
		 !inside_sensitive_widgets(event->x, event->y) && event->y < 14)
	{
		playlistwin_set_shade(!cfg.playlist_shaded);
		if(dock_is_moving(playlistwin))
			dock_move_release(playlistwin);
	}
	else if (event->button == 3)
	{
		if (!inside_widget(event->x, event->y, playlistwin_list))
			/*
			 * Pop up the main menu a few pixels down to avoid
			 * anything to be selected initially.
			 */
			util_menu_popup(mainwin_general_menu,
					event->x_root, event->y_root + 2);
		else
		{
			int pos, sensitive;

			pos = playlist_list_get_playlist_position(playlistwin_list,
								  event->x, event->y);
			if (pos != -1)
				pos++;
			sensitive = pos != -1;

			playlistwin_menu_set_sensitive("view-file-info",
						       sensitive);
			playlistwin_menu_set_sensitive("queue", sensitive);

			playlistwin_set_sensitive_sortmenu();
			playlistwin_set_sensitive_popupmenu();

			playlistwin_popup_pos = pos;
			playlistwin_pop_menu(&playlistwin_popup_popover,
					     playlistwin_popup_menu,
					     event->x_root, event->y_root + 5);
		}
	}
	else if (event->button == 4) /* Scrollwheel up */
		playlistwin_scroll(-3);
	else if(event->button == 5) /* Scrollwheel down */
		playlistwin_scroll(3);
	else
	{
		handle_press_cb(playlistwin_wlist, widget, event);
		draw_playlist_window(FALSE);
	}
	/* No gdk_pointer_grab(): GTK4.22 has no public grab API, and the
	 * implicit pointer-focus grab keeps motion and release on this
	 * window while the button is held. See widget.c. */
}

/* Mouse wheel events arrive as GDK scroll events under GTK2 (the X
 * wheel buttons 4/5 never surface as button presses), so this keeps
 * the GTK1 wheel path alive: three list rows per notch, and the
 * window-level skinned buttons keep handling clicks as before. */
static gboolean playlistwin_scroll_event(GtkWidget * widget,
					 WidgetEvent * event,
					 gpointer callback_data)
{
	if (cfg.playlist_shaded)
		return FALSE;

	if (event->direction == GDK_SCROLL_UP)
		playlistwin_scroll(-3);
	else if (event->direction == GDK_SCROLL_DOWN)
		playlistwin_scroll(3);
	else
		return FALSE;

	return TRUE;
}

static void playlistwin_focus_in(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	playlistwin_close->pb_allow_draw = TRUE;
	playlistwin_shade->pb_allow_draw = TRUE;
	playlistwin_focus = TRUE;
	draw_playlist_window(TRUE);
}

static void playlistwin_focus_out(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	playlistwin_close->pb_allow_draw = FALSE;
	playlistwin_shade->pb_allow_draw = FALSE;
	playlistwin_focus = FALSE;
	draw_playlist_window(TRUE);
}

/* Records cfg.playlist_x/y from the window's root position. The resize
 * adapter and the ConfigureNotify hook in mainwin_xevent both call it;
 * the hook is what a plain WM move reaches. */
void playlistwin_record_position(void)
{
	if (!gtk_widget_get_visible(playlistwin))
		return;
	/* gdk_window_get_deskrelative_origin() is gone: it subtracted the
	 * screen viewport offset, which is zero on a viewport-less
	 * desktop, so the root origin is what it returned there - the
	 * call the decorated and undecorated branches both make. */
	widget_surface_root_origin(playlistwin, &cfg.playlist_x,
				   &cfg.playlist_y);
}

static gboolean playlistwin_configure(GtkWidget * window, WidgetEvent *event, gpointer data)
{
	/* Fires on resize only: the move half of the old configure-event
	 * arrives through the ConfigureNotify branch of mainwin_xevent,
	 * the StructureNotify hook this comment used to ask for. Both
	 * paths record through playlistwin_record_position(). */
	if (!gtk_widget_get_visible(window))
		return FALSE;

	if (cfg.show_wm_decorations || hint_move_resize_available())
	{
		gint scale = cfg.doublesize + 1;

		if (event->width / scale != cfg.playlist_width ||
		    (event->height / scale != cfg.playlist_height &&
		     event->height != 14 * scale))
			playlistwin_queue_resize(event->width / scale,
						 event->height / scale);
	}

	playlistwin_record_position();

	return FALSE;
}

/* Queues the whole playlist for display. Replaces set_back_pixmap() +
 * gdk_window_clear(): the window paints its composition surface. */
void playlistwin_queue_redraw(void)
{
	widget_queue_draw_area(playlistwin_area, 0, 0, cfg.playlist_width,
			       cfg.playlist_shaded ? 14 : cfg.playlist_height,
			       cfg.doublesize + 1);
}

/* Recomposes the playlist background and queues the rect the vis strip
 * covered; WidgetClearCb is how the strip asks for it. The background is
 * a single skin composition, so recomposing it is the restore. */
static void playlistwin_restore_background(gint x, gint y, gint width,
					   gint height)
{
	if (!playlistwin_bg)
		return;
	playlistwin_draw_frame();
	widget_queue_draw_area(playlistwin_area, x, y, width, height,
			       cfg.doublesize + 1);
}

/* Rescales the playlist window to the player's scale (extra_scale is
 * the Config.doublesize value: 0 = 1x, 1 = 2x, 2 = 3x). Rebuilds the
 * geometry hints, shape mask, backing pixmap and the embedded vis. */
void playlistwin_set_scale(gint extra_scale)
{
	gint scale = extra_scale + 1;

	/* Reload the list font so the text tracks the new skin scale. */
	playlist_list_set_font(cfg.playlist_font, cfg.playlist_font_scale);
	playlistwin_set_hints();
	dock_resize(dock_window_list, playlistwin, PLAYLIST_WIDTH, PLAYLIST_HEIGHT);
	util_set_default_window_size(GTK_WINDOW(playlistwin),
				     PLAYLIST_WIDTH, PLAYLIST_HEIGHT);
	playlistwin_create_mask();
	playlistwin_queue_redraw();
	draw_playlist_window(TRUE);
}

/* Not static: main.c's ClientMessage poll dispatches to it (the other * two handlers were exported the same way by xmms-gtk4-9hg). */
gint playlistwin_client_event(GtkWidget *w, WidgetEvent *event, gpointer data)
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

static int playlistwin_delete(GtkWidget * w, gpointer data)
{
	playlistwin_show(FALSE);
	return TRUE;
}

static void playlistwin_set_hints(void)
{
	gint scale = cfg.doublesize + 1;
	gint min_height;

	if (!cfg.show_wm_decorations && !hint_move_resize_available())
		return;

	/* GTK4 removed gtk_window_set_geometry_hints() (GdkGeometry,
	 * GDK_HINT_*). The minimum size survives as the widget size
	 * request, which GTK4 turns into the WM's minimum-size hint.
	 * Base size, the 25x29 resize increments and the unbounded
	 * maximum have no GTK4 equivalent - and none are needed to keep
	 * the size lattice: playlistwin_resize() snaps every configure
	 * to the 25x29 grid itself, so only the WM's interactive
	 * feedback loses the stepping. Restoring that would need
	 * XSetWMNormalHints behind GTK4's back, which GTK4 overwrites on
	 * the next size change; that is xmms-gtk4-gh9's X11 layer if
	 * the smoke test asks for it. */
	min_height = cfg.playlist_shaded ? 14 * scale : 116 * scale;
	gtk_widget_set_size_request(playlistwin,
				    util_to_logical(275 * scale),
				    util_to_logical(min_height));
}

static void playlistwin_physically_delete_cb(GtkWidget *widget, gpointer data)
{
	GList *node, *selected_list = data;
	int deleted = 0, length;
	char *message = NULL;

	length = g_list_length(selected_list);
	node = selected_list;
	while (node)
	{
		GList *next = g_list_next(node);
		if (unlink(node->data) == 0)
			deleted++;
		else
		{
			if (length == 1)
				message = g_strdup_printf(_("Failed to delete \"%s\": %s."), (char *) selected_list->data, strerror(errno));

			/* The unlink failed, we dont want to remove
			   the file from the playlist either */
			selected_list = g_list_remove_link(selected_list, node);
			g_free(node->data);
			g_list_free_1(node);
		}
		node = next;
	}

	playlist_delete_filenames(selected_list);
	g_list_foreach(selected_list, (GFunc)g_free, NULL);
	g_list_free(selected_list);

	if (length > 1 && deleted < length)
		message = g_strdup_printf(_("%d of %d files successfully deleted."), deleted, length);

	if (message)
	{
		xmms_show_message(_("XMMS: Files deleted"), message, _("OK"), FALSE, NULL, NULL);
		g_free(message);
	}
}

static void playlistwin_physically_delete_response(GtkDialog *dialog,
						   gint response,
						   gpointer data)
{
	if (response == GTK_RESPONSE_OK)
		playlistwin_physically_delete_cb(NULL, data);
	else
	{
		/* GTK2 leaked the list on cancel; free it here. */
		g_list_foreach(data, (GFunc) g_free, NULL);
		g_list_free(data);
	}
	gtk_window_destroy(GTK_WINDOW(dialog));
}

static void playlistwin_physically_delete(void)
{
	GtkWidget *dialog, *label;
	GList *node, *selected_list = NULL;
	char *text;
	int length;

	PL_LOCK();
	for (node = get_playlist(); node != NULL; node = g_list_next(node))
	{
		PlaylistEntry *entry = node->data;
		/*
		 * We do not want to try to unlink url's
		 */
		if (entry->selected && !strstr(entry->filename, ":/"))
			selected_list = g_list_prepend(selected_list,
						       g_strdup(entry->filename));
	}
	PL_UNLOCK();
	selected_list = g_list_reverse(selected_list);


	if (!selected_list)
		return;

	dialog = gtk_dialog_new_with_buttons(_("XMMS: Delete files?"), NULL,
					     GTK_DIALOG_MODAL,
					     _("OK"), GTK_RESPONSE_OK,
					     _("Cancel"), GTK_RESPONSE_CANCEL,
					     NULL);

	length = g_list_length(selected_list);
	if (length > 1)
		text = g_strdup_printf(_("Really delete %d files?"), length);
	else
		text = g_strdup_printf(_("Really delete: \"%s\"?"), (char *) selected_list->data);

	label = gtk_label_new(text);
	g_free(text);
	gtk_widget_set_margin_start(label, 15);
	gtk_widget_set_margin_end(label, 15);
	gtk_widget_set_margin_top(label, 15);
	gtk_widget_set_margin_bottom(label, 15);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       label);

	gtk_window_set_default_widget(GTK_WINDOW(dialog),
				      gtk_dialog_get_widget_for_response(
					      GTK_DIALOG(dialog),
					      GTK_RESPONSE_OK));
	g_signal_connect(dialog, "response",
			 G_CALLBACK(playlistwin_physically_delete_response),
			 selected_list);

	gtk_widget_show(dialog);
}

static void playlistwin_keypress_up_down_handler(PlayList_List *pl, gboolean up, guint state)
{
	if ((state & GDK_ALT_MASK) && (state & GDK_SHIFT_MASK))
		return;
	if (!(state & GDK_ALT_MASK))
		playlist_select_all(FALSE);

	if (pl->pl_prev_selected == -1 ||
	    (!playlistwin_item_visible(pl->pl_prev_selected) &&
	     !(state & (GDK_SHIFT_MASK | GDK_ALT_MASK) &&
	       pl->pl_prev_min != -1)))
	{
		pl->pl_prev_selected = pl->pl_first;
	}
	else if (state & GDK_SHIFT_MASK)
	{
		if (pl->pl_prev_min == -1)
		{
			pl->pl_prev_max = pl->pl_prev_selected;
			pl->pl_prev_min = pl->pl_prev_selected;
		}
		pl->pl_prev_max += (up ? -1 : 1);
		pl->pl_prev_max =
			CLAMP(pl->pl_prev_max, 0, get_playlist_length() - 1);

		pl->pl_first = MIN(pl->pl_first, pl->pl_prev_max);
		pl->pl_first = MAX(pl->pl_first, pl->pl_prev_max -
				   pl->pl_num_visible + 1);
		playlist_select_range(pl->pl_prev_min, pl->pl_prev_max, TRUE);
		return;
	}
	else if (state & GDK_ALT_MASK)
	{
		if (up)
			playlist_list_move_up(pl);
		else
			playlist_list_move_down(pl);

		if (pl->pl_prev_min != -1)
		{
			if (pl->pl_prev_min < pl->pl_first)
				pl->pl_first = pl->pl_prev_min;
			else if (pl->pl_prev_max >= (pl->pl_first + pl->pl_num_visible))
				pl->pl_first = pl->pl_prev_max - pl->pl_num_visible + 1;
		}
		return;
	}
	else if (up)
		pl->pl_prev_selected--;
	else
		pl->pl_prev_selected++;

	pl->pl_prev_selected =
		CLAMP(pl->pl_prev_selected, 0, get_playlist_length() - 1);

	if (pl->pl_prev_selected < pl->pl_first)
		pl->pl_first--;
	else if (pl->pl_prev_selected >= (pl->pl_first + pl->pl_num_visible))
		pl->pl_first++;

	playlist_select_range(pl->pl_prev_selected, pl->pl_prev_selected, TRUE);
	pl->pl_prev_min = -1;

}

static gboolean playlistwin_keypress(GtkWidget * w, WidgetEvent * event, gpointer data)
{
	guint keyval;
	gboolean refresh = TRUE;

	if (cfg.playlist_shaded)
	{
		mainwin_keypress(mainwin, event, NULL);
		return TRUE;
	}

	switch (keyval = event->keyval)
	{
		case GDK_KEY_KP_Up:
		case GDK_KEY_KP_Down:
		case GDK_KEY_Up:
		case GDK_KEY_Down:
			playlistwin_keypress_up_down_handler(
				playlistwin_list,
				keyval == GDK_KEY_Up || keyval == GDK_KEY_KP_Up,
				event->state);
			break;
		case GDK_KEY_Page_Up:
			playlistwin_scroll(-playlistwin_list->pl_num_visible);
			break;
		case GDK_KEY_Page_Down:
			playlistwin_scroll(playlistwin_list->pl_num_visible);
			break;
		case GDK_KEY_Home:
			playlistwin_list->pl_first = 0;
			break;
		case GDK_KEY_End:
			playlistwin_list->pl_first = get_playlist_length() - playlistwin_list->pl_num_visible;
			break;
		case GDK_KEY_Return:
		case GDK_KEY_KP_Enter:
			if (playlistwin_list->pl_prev_selected > -1)
			{
				playlist_set_position(playlistwin_list->pl_prev_selected);
				if (!get_input_playing())
					playlist_play();
			}
			refresh = FALSE;
			break;
		case GDK_KEY_Delete:
			if (event->state & GDK_CONTROL_MASK)
				playlist_delete(TRUE);
			else
				playlist_delete(FALSE);
			refresh = FALSE;
			break;
		case GDK_KEY_Insert:
			if(event->state & GDK_SHIFT_MASK)
				playlistwin_show_dirbrowser();
			else if(event->state & GDK_ALT_MASK)
				playlistwin_show_add_url_window();
			else
				playlistwin_show_filebrowser();
			refresh=FALSE;
			break;
		default:
			/* The three right-click menu accelerators that
			 * GTK2 fired through this window's accel group
			 * (Q, <control>3, <alt>Q - see the old entry
			 * table). GTK4 has no accel groups on plain
			 * windows; match them here. pos 0 reproduces the
			 * NULL popup data the accelerator activation
			 * passed. */
			if (keyval == GDK_KEY_3 &&
			    (event->state & GDK_CONTROL_MASK) &&
			    !(event->state & GDK_ALT_MASK))
			{
				playlistwin_popup_pos = 0;
				playlistwin_popup_menu_callback(NULL,
								MISC_FILEINFO,
								NULL);
			}
			else if (keyval == GDK_KEY_Q &&
				 (event->state & GDK_ALT_MASK) &&
				 !(event->state & GDK_CONTROL_MASK))
			{
				playlistwin_popup_pos = 0;
				playlistwin_popup_menu_callback(NULL,
								MISC_QUEUE_MANAGER,
								NULL);
			}
			else if (keyval == GDK_KEY_Q &&
				 !(event->state & (GDK_CONTROL_MASK |
						   GDK_ALT_MASK)))
			{
				playlistwin_popup_pos = 0;
				playlistwin_popup_menu_callback(NULL,
								MISC_QUEUE,
								NULL);
			}
			else
				mainwin_keypress(mainwin, event, NULL);
			refresh = FALSE;
			break;
	}
	if (refresh)
		playlistwin_update_list();

	return TRUE;
}

static void playlistwin_draw_frame(void)
{
	int w, h, y, i, c;
	SkinIndex src;
	cairo_t *cr;

	cr = cairo_create(playlistwin_bg);
	w = cfg.playlist_width;
	h = cfg.playlist_height;
	src = SKIN_PLEDIT;

	if (cfg.playlist_shaded)
	{
		skin_draw_pixmap(cr, src, 72, 42, 0, 0, 25, 14);
		c = (w - 75) / 25;
		for (i = 0; i < c; i++)
			skin_draw_pixmap(cr, src, 72, 57, (i * 25) + 25, 0, 25, 14);
		skin_draw_pixmap(cr, src, 99, (!playlistwin_focus && cfg.dim_titlebar) ? 57 : 42, w - 50, 0, 50, 14);
	}
	else
	{
		if (playlistwin_focus || !cfg.dim_titlebar)
			y = 0;
		else
			y = 21;
		/* Titlebar left corner */
		skin_draw_pixmap(cr, src, 0, y, 0, 0, 25, 20);
		c = (w - 150) / 25;
		/* Titlebar, left and right of the title */
		for (i = 0; i < c / 2; i++)
		{
			skin_draw_pixmap(cr, src, 127, y, (i * 25) + 25, 0, 25, 20);
			skin_draw_pixmap(cr, src, 127, y, (i * 25) + (w / 2) + 50, 0, 25, 20);
		}
		if (c & 1)
		{
			skin_draw_pixmap(cr, src, 127, y, ((c / 2) * 25) + 25, 0, 12, 20);
			skin_draw_pixmap(cr, src, 127, y, (w / 2) + ((c / 2) * 25) + 50, 0, 13, 20);
		}

		/* Titlebar title */
		skin_draw_pixmap(cr, src, 26, y, (w / 2) - 50, 0, 100, 20);
		/* Titlebar, right corner */
		skin_draw_pixmap(cr, src, 153, y, w - 25, 0, 25, 20);

		/* Left and right side */
		for (i = 0; i < (h - 58) / 29; i++)
		{
			skin_draw_pixmap(cr, src, 0, 42, 0, (i * 29) + 20, 12, 29);
			skin_draw_pixmap(cr, src, 32, 42, w - 19, (i * 29) + 20, 19, 29);
		}
		/* Bottom left corner (menu buttons) */
		skin_draw_pixmap(cr, src, 0, 72, 0, h - 38, 125, 38);
		c = (w - 275) / 25;
		/* Visualization window */
		if (c >= 3)
		{
			c -= 3;
			skin_draw_pixmap(cr, src, 205, 0, w - 225, h - 38, 75, 38);
		}
		/* Bottom blank parts */
		for (i = 0; i < c; i++)
			skin_draw_pixmap(cr, src, 179, 0, (i * 25) + 125, h - 38, 25, 38);
		/* Bottom right corner (playbuttons etc) */
		skin_draw_pixmap(cr, src, 126, 72, w - 150, h - 38, 150, 38);
	}

	cairo_destroy(cr);
}

void draw_playlist_window(gboolean force)
{
	gboolean redraw;
	GList *wl;
	Widget *w;
	gint scale = cfg.doublesize + 1;

	if (force)
	{
		playlistwin_draw_frame();
		lock_widget_list(playlistwin_wlist);
		draw_widget_list(playlistwin_wlist, &redraw, TRUE);

	}
	else
	{
		lock_widget_list(playlistwin_wlist);
		draw_widget_list(playlistwin_wlist, &redraw, FALSE);
	}
	if (redraw || force)
	{
		if (force)
			widget_queue_draw_area(playlistwin_area, 0, 0,
					       cfg.playlist_width,
					       cfg.playlist_shaded ? 14 : cfg.playlist_height,
					       scale);
		else
		{
			/* Only the widgets that actually redrew recompose
			 * their rect; everything else in the surface is
			 * already current. */
			wl = playlistwin_wlist;
			while (wl)
			{
				w = (Widget *) wl->data;
				if (w->redraw && w->visible)
				{
					widget_queue_draw_area(playlistwin_area,
							       w->x, w->y,
							       w->width, w->height,
							       scale);
					w->redraw = FALSE;
				}
				wl = wl->next;
			}
		}
	}
	unlock_widget_list(playlistwin_wlist);
}

static void playlistwin_sort_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
		case PLAYLISTWIN_SORT_BYTITLE:
			playlist_sort_by_title();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_BYFILENAME:
			playlist_sort_by_filename();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_BYPATH:
			playlist_sort_by_path();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_BYDATE:
			playlist_sort_by_date();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_BYTITLE:
			playlist_sort_selected_by_title();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_BYFILENAME:
			playlist_sort_selected_by_filename();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_BYPATH:
			playlist_sort_selected_by_path();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_BYDATE:
			playlist_sort_selected_by_date();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_REVERSE:
			playlist_reverse();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_RANDOMIZE:
			playlist_random();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_RANDOMIZE:
			playlist_randomize_selected();
			playlistwin_update_list();
			break;
	}
}

static void playlistwin_sub_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
		case PLAYLISTWIN_REMOVE_DEAD_FILES:
			playlist_remove_dead_files();
			break;
		case PLAYLISTWIN_PHYSICALLY_DELETE:
			playlistwin_physically_delete();
			break;
	}
}


void playlistwin_hide_timer(void)
{
	textbox_set_text(playlistwin_time_min, "   ");
	textbox_set_text(playlistwin_time_sec, "  ");
}

void playlistwin_vis_enable(void)
{
	playlistwin_vis_enabled = TRUE;
	if (cfg.playlist_width >= 350)
		show_widget(playlistwin_vis);
}

void playlistwin_vis_disable(void)
{
	playlistwin_vis_enabled = FALSE;
	hide_widget(playlistwin_vis);
	draw_playlist_window(TRUE);
}

void playlistwin_set_time(int time, int length, TimerMode mode)
{
	char *text, sign;

	if (mode == TIMER_REMAINING && length != -1)
	{
		time = length - time;

		sign = '-';
	}
	else
		sign = ' ';

	time /= 1000;

	if (time < 0)
		time = 0;
	if (time > 99 * 60)
		time /= 60;

	text = g_strdup_printf("%c%-2.2d", sign, time / 60);
	textbox_set_text(playlistwin_time_min, text);
	g_free(text);
	text = g_strdup_printf("%-2.2d", time % 60);
	textbox_set_text(playlistwin_time_sec, text);
	g_free(text);
}

/* Dropping on the playlist inserts at the row under the pointer when the
 * drop lands on the list, and appends otherwise - the old
 * "drag-data-received" behaviour, with the same skin-coordinate test. */
static gboolean playlistwin_drop(GtkDropTarget * target, const GValue * value,
				 gdouble x, gdouble y, gpointer user_data)
{
	gchar *text = xmms_drop_text(value);
	guint pos;

	if (!text)
		return FALSE;

	/* GtkDropTarget hands over widget (logical) pixels; the widget
	 * list is in 1x skin pixels. */
	x /= util_to_logical_scale(cfg.doublesize + 1);
	y /= util_to_logical_scale(cfg.doublesize + 1);
	if (inside_widget(x, y, playlistwin_list))
	{
		pos = ((y - ((Widget *) playlistwin_list)->y) / playlistwin_list->pl_fheight) + playlistwin_list->pl_first;
		if (pos > get_playlist_length())
			pos = get_playlist_length();
		playlist_ins_url_string(text, pos);
	}
	else
		playlist_add_url_string(text);

	g_free(text);
	return TRUE;
}

static void playlistwin_close_cb(void)
{
	playlistwin_show(FALSE);
}

static void playlistwin_create_widgets(void)
{
	playlistwin_sinfo = create_textbox(&playlistwin_wlist, playlistwin_bg, 4, 4, cfg.playlist_width - 35, FALSE, SKIN_TEXT);
	if (!cfg.playlist_shaded)
		hide_widget(playlistwin_sinfo);
	if (cfg.playlist_shaded)
		playlistwin_shade = create_pbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 21, 3, 9, 9, 128, 45, 150, 42, playlistwin_shade_toggle, SKIN_PLEDIT);
	else
		playlistwin_shade = create_pbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 21, 3, 9, 9, 157, 3, 62, 42, playlistwin_shade_toggle, SKIN_PLEDIT);
	playlistwin_shade->pb_allow_draw = FALSE;
	playlistwin_close = create_pbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 11, 3, 9, 9, cfg.playlist_shaded ? 138 : 167, cfg.playlist_shaded ? 45 : 3, 52, 42, playlistwin_close_cb, SKIN_PLEDIT);
	playlistwin_close->pb_allow_draw = FALSE;
	playlistwin_list = create_playlist_list(&playlistwin_wlist, playlistwin_bg, 12, 20, cfg.playlist_width - 31, cfg.playlist_height - 58);
	playlist_list_set_font(cfg.playlist_font, cfg.playlist_font_scale);
	playlistwin_slider = create_playlistslider(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 15, 20, cfg.playlist_height - 58, playlistwin_list);
	playlistwin_time_min = create_textbox(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 82, cfg.playlist_height - 15, 15, FALSE, SKIN_TEXT);
	playlistwin_time_sec = create_textbox(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 64, cfg.playlist_height - 15, 10, FALSE, SKIN_TEXT);
	playlistwin_info = create_textbox(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 143, cfg.playlist_height - 28, 85, FALSE, SKIN_TEXT);
	playlistwin_vis = create_vis(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 223, cfg.playlist_height - 26, 72);
	playlistwin_vis->vs_clear_cb = playlistwin_restore_background;
	hide_widget(playlistwin_vis);

	playlistwin_srew = create_sbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 144, cfg.playlist_height - 16, 8, 7, playlist_prev);
	playlistwin_splay = create_sbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 138, cfg.playlist_height - 16, 10, 7, mainwin_play_pushed);
	playlistwin_spause = create_sbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 128, cfg.playlist_height - 16, 10, 7, input_pause);
	playlistwin_sstop = create_sbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 118, cfg.playlist_height - 16, 9, 7, mainwin_stop_pushed);
	playlistwin_sfwd = create_sbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 109, cfg.playlist_height - 16, 8, 7, playlist_next);
	playlistwin_seject = create_sbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 100, cfg.playlist_height - 16, 9, 7, mainwin_eject_pushed);
	playlistwin_sscroll_up = create_sbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 14, cfg.playlist_height - 35, 8, 5, playlistwin_scroll_up_pushed);
	playlistwin_sscroll_down = create_sbutton(&playlistwin_wlist, playlistwin_bg, cfg.playlist_width - 14, cfg.playlist_height - 30, 8, 5, playlistwin_scroll_down_pushed);

}

/* Middle-click paste. GTK2 asked X for the PRIMARY selection with
 * gtk_selection_convert() and got the answer in "selection_received";
 * GTK4 dropped the widget selection API, so the same paste reads PRIMARY
 * through the display's primary clipboard (xmms-gtk4-zxd). The result
 * arrives on the main context, so playlist_add_url_string() still runs on
 * the main thread. */
static void playlistwin_paste_ready(GObject * source, GAsyncResult * res,
				    gpointer user_data)
{
	GError *error = NULL;
	gchar *text;

	text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), res,
					      &error);
	if (error)
	{
		g_error_free(error);
		return;
	}
	if (text)
	{
		playlist_add_url_string(text);
		g_free(text);
	}
}

static void playlistwin_create_gtk(void)
{
	GdkSurface *surface;

	playlistwin = gtk_window_new();
	dock_add_window(dock_window_list, playlistwin);
	/* gtk_window_set_policy(resizable, allow_shrink, allow_grow):
	 * GTK2 honoured only the resizable flag; the undecorated window
	 * is not user-resizable (our own drag resizes it), the decorated
	 * one is. gtk_widget_set_app_paintable() is gone: the drawing
	 * area below paints its content. */
	gtk_window_set_resizable(GTK_WINDOW(playlistwin),
				 cfg.show_wm_decorations);
	if (!cfg.show_wm_decorations)
		gtk_window_set_decorated(GTK_WINDOW(playlistwin), FALSE);
	gtk_window_set_title(GTK_WINDOW(playlistwin), _("XMMS Playlist"));
	gtk_window_set_transient_for(GTK_WINDOW(playlistwin), GTK_WINDOW(mainwin));
	if (cfg.playlist_x != -1 && cfg.save_window_position)
		dock_set_uposition(playlistwin, cfg.playlist_x, cfg.playlist_y);
	util_set_default_window_size(GTK_WINDOW(playlistwin),
				     PLAYLIST_WIDTH, PLAYLIST_HEIGHT);
	/* GTK4 has no event masks: controllers receive their events
	 * regardless, so gtk_widget_set_events() is gone. */
	gtk_widget_realize(playlistwin);
	/* gtk_window_set_wmclass() is gone in GTK4; set WM_CLASS
	 * directly (XSetWMProperties), the same direct-Xlib route util.c
	 * takes for window moves. */
	surface = gtk_native_get_surface(GTK_NATIVE(playlistwin));
	if (surface)
	{
		XClassHint *class_hint = XAllocClassHint();

		class_hint->res_name = "XMMS_Playlist";
		class_hint->res_class = "xmms";
		XSetWMProperties(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
				 GDK_SURFACE_XID(surface), NULL, NULL, NULL, 0,
				 NULL, NULL, class_hint);
		XFree(class_hint);
	}
	hint_set_skip_winlist(playlistwin);
	playlistwin_set_hints();
	util_set_cursor(playlistwin);

	/* The menu actions live on the window so the popovers below (and
	 * their submenus) resolve "pl.*" through the widget hierarchy. */
	gtk_widget_insert_action_group(playlistwin, "pl",
				       G_ACTION_GROUP(playlistwin_menu_actions));

	/* The GTK2 event signals are replaced by the WidgetEvent adapters
	 * (widget.c), attached to the window in bubble phase so events
	 * targeted at the drawing area reach them. The configure adapter
	 * hangs on the drawing area below: GTK4 has no configure-event
	 * and the size comes from GtkDrawingArea::resize. There is no
	 * client-event signal under GTK4 - ClientMessage delivery belongs
	 * to xmms-gtk4-gh9. */
	widget_connect_close(playlistwin, playlistwin_delete, NULL);
	widget_connect_click(playlistwin, playlistwin_press, playlistwin_release, NULL);
	widget_connect_motion(playlistwin, playlistwin_motion, NULL);
	widget_connect_scroll(playlistwin, playlistwin_scroll_event, NULL);
	widget_connect_focus(playlistwin, playlistwin_focus_in, playlistwin_focus_out, NULL);
	widget_connect_key(playlistwin, playlistwin_keypress, NULL);
	xmms_drop_dest_set(playlistwin, G_CALLBACK(playlistwin_drop));

	/* The playlist renders through one GtkDrawingArea: widgets compose
	 * into playlistwin_bg at 1x and this scales it to the skin scale
	 * on paint. It replaces set_back_pixmap(). */
	playlistwin_area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(playlistwin_area),
				       playlistwin_paint, NULL, NULL);
	gtk_window_set_child(GTK_WINDOW(playlistwin), playlistwin_area);
	widget_connect_configure(playlistwin_area, playlistwin_configure, NULL);
	playlistwin_create_mask();
}

/* --- GTK4 menu machinery -------------------------------------------
 * One GSimpleAction per item, all in the "pl" group inserted on the
 * window; the models below are static for the window's lifetime. */

static void playlistwin_sort_action(GSimpleAction * action,
				    GVariant * parameter, gpointer data)
{
	playlistwin_sort_menu_callback(NULL, GPOINTER_TO_INT(data), NULL);
}

static void playlistwin_sub_action(GSimpleAction * action,
				   GVariant * parameter, gpointer data)
{
	playlistwin_sub_menu_callback(NULL, GPOINTER_TO_INT(data), NULL);
}

static void playlistwin_save_action(GSimpleAction * action,
				    GVariant * parameter, gpointer data)
{
	playlistwin_save_type_cb(NULL, GPOINTER_TO_INT(data), NULL);
}

static void playlistwin_popup_action(GSimpleAction * action,
				     GVariant * parameter, gpointer data)
{
	playlistwin_popup_menu_callback(NULL, GPOINTER_TO_INT(data), NULL);
}

static void playlistwin_add_action(const gchar * name, gint value,
				   GCallback activate)
{
	GSimpleAction *action = g_simple_action_new(name, NULL);

	g_signal_connect(action, "activate", activate, GINT_TO_POINTER(value));
	g_action_map_add_action(G_ACTION_MAP(playlistwin_menu_actions),
				G_ACTION(action));
	g_object_unref(action);
}

/* Sections are how GtkPopoverMenu draws separators (unlabeled section
 * after items = separator line), so each group of items around an old
 * "<Separator>" entry becomes its own section. */
static void playlistwin_build_menus(void)
{
	GMenu *menu, *section, *branch;

	playlistwin_menu_actions = g_simple_action_group_new();

	/* Sort menu: Sort List, Selection, separator, Randomize, Reverse */
	menu = g_menu_new();
	branch = g_menu_new();
	g_menu_append(branch, _("By Title"), "pl.sort-by-title");
	g_menu_append(branch, _("By Filename"), "pl.sort-by-filename");
	g_menu_append(branch, _("By Path + Filename"), "pl.sort-by-path");
	g_menu_append(branch, _("By Date"), "pl.sort-by-date");
	g_menu_append_submenu(menu, _("Sort List"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	g_menu_append(branch, _("Sort By Title"), "pl.sort-sel-by-title");
	g_menu_append(branch, _("Sort By Filename"), "pl.sort-sel-by-filename");
	g_menu_append(branch, _("Sort By Path + Filename"), "pl.sort-sel-by-path");
	g_menu_append(branch, _("Sort By Date"), "pl.sort-sel-by-date");
	g_menu_append(branch, _("Randomize"), "pl.sort-sel-randomize");
	g_menu_append_submenu(menu, _("Selection"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	g_menu_append(branch, _("Randomize List"), "pl.sort-randomize");
	g_menu_append(branch, _("Reverse List"), "pl.sort-reverse");
	g_menu_append_section(menu, NULL, G_MENU_MODEL(branch));
	playlistwin_sort_menu = menu;

	playlistwin_add_action("sort-by-title", PLAYLISTWIN_SORT_BYTITLE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-by-filename", PLAYLISTWIN_SORT_BYFILENAME,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-by-path", PLAYLISTWIN_SORT_BYPATH,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-by-date", PLAYLISTWIN_SORT_BYDATE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-by-title",
			       PLAYLISTWIN_SORT_SEL_BYTITLE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-by-filename",
			       PLAYLISTWIN_SORT_SEL_BYFILENAME,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-by-path", PLAYLISTWIN_SORT_SEL_BYPATH,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-by-date",
			       PLAYLISTWIN_SORT_SEL_BYDATE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-randomize",
			       PLAYLISTWIN_SORT_SEL_RANDOMIZE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-randomize", PLAYLISTWIN_SORT_RANDOMIZE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-reverse", PLAYLISTWIN_SORT_REVERSE,
			       (GCallback) playlistwin_sort_action);

	/* Remove > Misc submenu */
	menu = g_menu_new();
	g_menu_append(menu, _("Remove Dead Files"), "pl.remove-dead-files");
	g_menu_append(menu, _("Physically Delete Files"),
		      "pl.physically-delete");
	playlistwin_sub_menu = menu;
	playlistwin_add_action("remove-dead-files",
			       PLAYLISTWIN_REMOVE_DEAD_FILES,
			       (GCallback) playlistwin_sub_action);
	playlistwin_add_action("physically-delete",
			       PLAYLISTWIN_PHYSICALLY_DELETE,
			       (GCallback) playlistwin_sub_action);

	/* Right-click menu: info/queue items, separator, Add, Remove,
	 * Selection, Sort (the sort model), Playlist */
	menu = g_menu_new();
	g_menu_append(menu, _("View File Info"), "pl.view-file-info");
	g_menu_append(menu, _("Queue - Unqueue"), "pl.queue");
	g_menu_append(menu, _("Queue manager"), "pl.queue-manager");

	section = g_menu_new();

	branch = g_menu_new();
	g_menu_append(branch, _("File"), "pl.add-file");
	g_menu_append(branch, _("Directory"), "pl.add-directory");
	g_menu_append(branch, _("Url"), "pl.add-url");
	g_menu_append_submenu(section, _("Add"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	g_menu_append(branch, _("Selected"), "pl.remove-selected");
	g_menu_append(branch, _("Crop"), "pl.remove-crop");
	g_menu_append(branch, _("All"), "pl.remove-all");
	g_menu_append_submenu(branch, _("Misc"),
			      G_MENU_MODEL(playlistwin_sub_menu));
	g_menu_append_submenu(section, _("Remove"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	g_menu_append(branch, _("Select All"), "pl.select-all");
	g_menu_append(branch, _("Select None"), "pl.select-none");
	g_menu_append(branch, _("Invert Selection"), "pl.invert-selection");
	{
		GMenu *tail = g_menu_new();

		g_menu_append(tail, _("Read Extended Info"),
			      "pl.read-extended-info");
		g_menu_append_section(branch, NULL, G_MENU_MODEL(tail));
	}
	g_menu_append_submenu(section, _("Selection"), G_MENU_MODEL(branch));

	g_menu_append_submenu(section, _("Sort"),
			      G_MENU_MODEL(playlistwin_sort_menu));

	branch = g_menu_new();
	g_menu_append(branch, _("Load List"), "pl.plist-load");
	g_menu_append(branch, _("Save List"), "pl.plist-save");
	g_menu_append(branch, _("New List"), "pl.plist-new");
	g_menu_append_submenu(section, _("Playlist"), G_MENU_MODEL(branch));

	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
	playlistwin_popup_menu = menu;

	playlistwin_add_action("view-file-info", MISC_FILEINFO,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("queue", MISC_QUEUE,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("queue-manager", MISC_QUEUE_MANAGER,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("add-file", ADD_FILE,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("add-directory", ADD_DIR,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("add-url", ADD_URL,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("remove-selected", SUB_SELECTED,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("remove-crop", SUB_CROP,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("remove-all", SUB_ALL,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("select-all", SEL_ALL,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("select-none", SEL_ZERO,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("invert-selection", SEL_INV,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("read-extended-info", SEL_LOOKUP,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("plist-load", PLIST_LOAD,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("plist-save", PLIST_SAVE,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("plist-new", PLIST_NEW,
			       (GCallback) playlistwin_popup_action);

	/* Save-dialog file type menu: the model the save dialog's
	 * GtkDropDown reads its rows from (s9m). */
	menu = g_menu_new();
	section = g_menu_new();
	g_menu_append(section, _("By extension"), "pl.save-by-extension");
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
	section = g_menu_new();
	g_menu_append(section, "m3u", "pl.save-m3u");
	g_menu_append(section, "pls", "pl.save-pls");
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
	playlistwin_save_menu = menu;
	playlistwin_add_action("save-by-extension",
			       PLAYLISTWIN_SAVE_EXTENSION,
			       (GCallback) playlistwin_save_action);
	playlistwin_add_action("save-m3u", PLAYLISTWIN_SAVE_M3U,
			       (GCallback) playlistwin_save_action);
	playlistwin_add_action("save-pls", PLAYLISTWIN_SAVE_PLS,
			       (GCallback) playlistwin_save_action);
}

/* Pop (or re-pop) one of the window's menus as a GtkPopoverMenu
 * anchored on a one-pixel rect at the pointer. GTK4 has no absolute
 * menu positioning, so the menu lands adjacent to the pointer rather
 * than with its top-left exactly on it; the popover is created once per
 * menu and reused (its lifetime is the drawing area's - recreate clears
 * the statics). */
static void playlistwin_pop_menu(GtkWidget ** slot, GMenu * model,
				 gint x_root, gint y_root)
{
	GdkRectangle rect;
	gint wx, wy;

	if (!*slot)
	{
		*slot = gtk_popover_menu_new_from_model(G_MENU_MODEL(model));
		gtk_widget_set_parent(GTK_WIDGET(*slot), playlistwin_area);
		gtk_popover_set_has_arrow(GTK_POPOVER(*slot), FALSE);
	}
	widget_surface_root_origin(playlistwin_area, &wx, &wy);
	rect.x = x_root - wx;
	rect.y = y_root - wy;
	rect.width = 1;
	rect.height = 1;
	gtk_popover_set_pointing_to(GTK_POPOVER(*slot), &rect);
	gtk_popover_popup(GTK_POPOVER(*slot));
}

void playlistwin_create(void)
{
	playlistwin_build_menus();
	playlistwin_bg = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
						   cfg.playlist_width,
						   cfg.playlist_height);

	playlistwin_create_gtk();
	playlistwin_create_widgets();

	playlistwin_update_info();
}

void playlistwin_recreate(void)
{
	dock_window_list = g_list_remove(dock_window_list, playlistwin);
	/* The popovers are children of the old drawing area and die with
	 * it; create_gtk() clears the statics below. */
	playlistwin_sort_popover = NULL;
	playlistwin_sub_popover = NULL;
	playlistwin_popup_popover = NULL;
	gtk_window_destroy(GTK_WINDOW(playlistwin));
	playlistwin_create_gtk();
}


void playlistwin_show(gboolean show)
{
	/* GTK2 set the check item in mainwin's General menu and the
	 * item's callback ran real_show()/real_hide(); setting the
	 * state is silent now, so the work runs here (the same split
	 * kzl took in equalizerwin_show()). */
	mainwin_menu_set_checked("gen-show-playlist", show);
	if (show)
		playlistwin_real_show();
	else
		playlistwin_real_hide();
}

void playlistwin_real_show(void)
{
	if (!pposition_broken && cfg.playlist_x != -1 &&
	    cfg.save_window_position && cfg.show_wm_decorations)
		dock_set_uposition(playlistwin, cfg.playlist_x, cfg.playlist_y);
	gtk_widget_show(playlistwin);
	if (pposition_broken && cfg.playlist_x != -1 && cfg.save_window_position)
		dock_set_uposition(playlistwin, cfg.playlist_x, cfg.playlist_y);
	util_set_default_window_size(GTK_WINDOW(playlistwin),
				     PLAYLIST_WIDTH, PLAYLIST_HEIGHT);
	draw_playlist_window(TRUE);
	tbutton_set_toggled(mainwin_pl, TRUE);
	cfg.playlist_visible = TRUE;
	playlistwin_set_toprow(0);
	playlist_check_pos_current();
	hint_set_always(cfg.always_on_top);
	hint_set_sticky(cfg.sticky);
	hint_set_skip_winlist(playlistwin);
}

void playlistwin_real_hide(void)
{
	gtk_widget_hide(playlistwin);
	cfg.playlist_visible = FALSE;
	tbutton_set_toggled(mainwin_pl, FALSE);
}

static void playlistwin_popup_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	/* GTK2 read the row under the cursor from the popup's item data
	 * (gtk_item_factory_popup_data_from_widget); the right-click
	 * handler stores it here before popping, and 0 means the
	 * accelerator path. */
	int pos = playlistwin_popup_pos;
	switch (action)
	{
		case MISC_FILEINFO:
			if (pos == 0)
				/* We got here via an accelerator */
				playlistwin_fileinfo();
			else if (pos != -1)
				playlist_fileinfo(pos - 1);
			break;
		case MISC_QUEUE:
			if (pos == 0 || (pos != -1 && playlist_is_position_selected(pos - 1)))
				/* We got here via an accelerator or by right-clicking on a selection */
				playlist_queue_selected();
			else if (pos != -1)
				playlist_queue_position(pos - 1);
			break;
		case MISC_QUEUE_MANAGER:
			mainwin_queue_manager();
			break;
		case SEL_LOOKUP:
			playlist_read_info_selection();
			break;
		default:
			playlistwin_popup_handler(action);
	}
}
