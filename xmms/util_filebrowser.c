/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen <havardk@xmms.org>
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
#include "util_filebrowser.h"

#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "xmms.h"

typedef struct
{
	GtkWidget *window;
	GtkWidget *path_entry;
	GtkWidget *dir_list;
	GtkWidget *file_list;
	gchar *current_dir;
	gboolean play_button;
}
UtilFileBrowser;

#define FILEBROWSER_WINDOW_KEY "xmms-util-filebrowser"
#define FILEBROWSER_ROW_PATH_KEY "xmms-util-filebrowser-path"

static gint util_find_compare_func(gconstpointer a, gconstpointer b)
{
	return strcasecmp(a, b);
}

static UtilFileBrowser *filebrowser_from_window(GtkWidget * window)
{
	return g_object_get_data(G_OBJECT(window), FILEBROWSER_WINDOW_KEY);
}

static void filebrowser_free(gpointer data)
{
	UtilFileBrowser *fb = data;

	g_free(fb->current_dir);
	g_free(fb);
}

static gchar *filebrowser_normalize_dir(const gchar * path)
{
	gchar *dir;

	dir = g_strdup(path && *path ? path : "/");
	if (dir[strlen(dir) - 1] != '/')
	{
		gchar *slashed = g_strconcat(dir, "/", NULL);

		g_free(dir);
		dir = slashed;
	}
	return dir;
}

static gchar *filebrowser_parent_dir(const gchar * dir)
{
	gchar *parent, *slash;
	gsize len;

	parent = g_strdup(dir);
	len = strlen(parent);
	while (len > 1 && parent[len - 1] == '/')
		parent[--len] = '\0';
	if (parent[len - 1] == '/')
		return parent;
	slash = strrchr(parent, '/');
	if (slash)
	{
		slash[1] = '\0';
		return parent;
	}
	g_free(parent);
	return g_strdup("../");
}

static void filebrowser_append_row(GtkListBox * list, const gchar * name,
				   const gchar * path)
{
	GtkWidget *row, *label;

	row = gtk_list_box_row_new();
	label = gtk_label_new(name);
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
	g_object_set_data_full(G_OBJECT(row), FILEBROWSER_ROW_PATH_KEY,
			       g_strdup(path), g_free);
	gtk_list_box_append(list, row);
}

static void filebrowser_clear_list(GtkListBox * list)
{
	for (;;)
	{
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(list, 0);

		if (!row)
			break;
		gtk_list_box_remove(list, GTK_WIDGET(row));
	}
}

static void filebrowser_changed(UtilFileBrowser * fb)
{
	GList *virtual_entries, *dirs = NULL, *files = NULL, *node;
	GDir *dir;
	const gchar *name;

	filebrowser_clear_list(GTK_LIST_BOX(fb->dir_list));
	filebrowser_clear_list(GTK_LIST_BOX(fb->file_list));

	virtual_entries = input_scan_dir(fb->current_dir);
	if (virtual_entries)
	{
		gchar *parent = filebrowser_parent_dir(fb->current_dir);

		filebrowser_append_row(GTK_LIST_BOX(fb->dir_list), "./",
				       fb->current_dir);
		filebrowser_append_row(GTK_LIST_BOX(fb->dir_list), "../",
				       parent);
		g_free(parent);
		for (node = virtual_entries; node; node = g_list_next(node))
		{
			filebrowser_append_row(GTK_LIST_BOX(fb->file_list),
					       node->data, node->data);
			g_free(node->data);
		}
		g_list_free(virtual_entries);
		return;
	}

	{
		gchar *parent = filebrowser_parent_dir(fb->current_dir);

		filebrowser_append_row(GTK_LIST_BOX(fb->dir_list), "..",
				       parent);
		g_free(parent);
	}

	dir = g_dir_open(fb->current_dir, 0, NULL);
	if (dir)
	{
		while ((name = g_dir_read_name(dir)) != NULL)
		{
			gchar *full = g_strconcat(fb->current_dir, name, NULL);

			if (g_file_test(full, G_FILE_TEST_IS_DIR))
				dirs = g_list_prepend(dirs, full);
			else
				files = g_list_prepend(files, full);
		}
		g_dir_close(dir);
	}
	dirs = g_list_sort(dirs, util_find_compare_func);
	files = g_list_sort(files, util_find_compare_func);
	for (node = dirs; node; node = g_list_next(node))
	{
		const gchar *path = node->data;
		const gchar *slash = strrchr(path, '/');
		const gchar *basename = slash ? slash + 1 : path;
		gchar *shown = g_strconcat(basename, "/", NULL);

		filebrowser_append_row(GTK_LIST_BOX(fb->dir_list), shown, path);
		g_free(shown);
	}
	for (node = files; node; node = g_list_next(node))
	{
		const gchar *path = node->data;
		const gchar *slash = strrchr(path, '/');
		const gchar *basename = slash ? slash + 1 : path;

		filebrowser_append_row(GTK_LIST_BOX(fb->file_list), basename,
				       path);
	}
	g_list_free_full(dirs, g_free);
	g_list_free_full(files, g_free);
}

gboolean util_filebrowser_is_dir(const gchar * path)
{
	struct stat buf;

	if (!path || !*path)
		return TRUE;
	return stat(path, &buf) == 0 && S_ISDIR(buf.st_mode);
}

static void filebrowser_navigate(UtilFileBrowser * fb, const gchar * path)
{
	gchar *dir = filebrowser_normalize_dir(path);

	g_free(fb->current_dir);
	fb->current_dir = dir;
	gtk_editable_set_text(GTK_EDITABLE(fb->path_entry), dir);
	filebrowser_changed(fb);
}

static void filebrowser_entry_changed(GtkEditable * entry, gpointer data)
{
	UtilFileBrowser *fb = filebrowser_from_window(data);
	const gchar *text = gtk_editable_get_text(entry);

	if (!text || !*text)
		filebrowser_changed(fb);
}

static void filebrowser_entry_activated(GtkEntry * entry, gpointer data)
{
	UtilFileBrowser *fb = filebrowser_from_window(data);
	const gchar *text = gtk_editable_get_text(GTK_EDITABLE(entry));

	if (!text || !*text)
	{
		filebrowser_changed(fb);
		return;
	}
	if (util_filebrowser_is_dir(text))
		filebrowser_navigate(fb, text);
}

static void filebrowser_add_files(UtilFileBrowser * fb)
{
	GList *rows, *node;
	gboolean added = FALSE;

	rows = gtk_list_box_get_selected_rows(GTK_LIST_BOX(fb->file_list));
	for (node = rows; node; node = g_list_next(node))
	{
		const gchar *path = g_object_get_data(G_OBJECT(node->data),
						      FILEBROWSER_ROW_PATH_KEY);

		if (path)
		{
			playlist_add((gchar *) path);
			added = TRUE;
		}
	}
	g_list_free(rows);

	if (added)
	{
		g_free(cfg.filesel_path);
		cfg.filesel_path = g_strdup(fb->current_dir);
	}
	else
	{
		const gchar *text;

		text = gtk_editable_get_text(GTK_EDITABLE(fb->path_entry));
		if (text && *text && !util_filebrowser_is_dir(text))
		{
			gchar *dir = g_path_get_dirname(text);

			g_free(cfg.filesel_path);
			cfg.filesel_path = g_strconcat(dir, "/", NULL);
			g_free(dir);
			playlist_add((gchar *) text);
			added = TRUE;
		}
	}
	if (added)
		gtk_list_box_unselect_all(GTK_LIST_BOX(fb->file_list));
	playlistwin_update_list();
}

static void filebrowser_add(GtkWidget * w, gpointer data)
{
	UtilFileBrowser *fb = filebrowser_from_window(data);
	const gchar *text;

	if (!gtk_list_box_get_selected_row(GTK_LIST_BOX(fb->file_list)))
	{
		text = gtk_editable_get_text(GTK_EDITABLE(fb->path_entry));
		if (!text || !*text || util_filebrowser_is_dir(text))
			return;
	}
	filebrowser_add_files(fb);
	gtk_window_destroy(GTK_WINDOW(fb->window));
}

static void filebrowser_play(GtkWidget * w, gpointer data)
{
	UtilFileBrowser *fb = filebrowser_from_window(data);
	const gchar *text;

	if (!gtk_list_box_get_selected_row(GTK_LIST_BOX(fb->file_list)))
	{
		text = gtk_editable_get_text(GTK_EDITABLE(fb->path_entry));
		if (!text || !*text || util_filebrowser_is_dir(text))
			return;
	}
	playlist_clear();
	filebrowser_add_files(fb);
	gtk_window_destroy(GTK_WINDOW(fb->window));
	playlist_play();
}

static void filebrowser_dir_activated(GtkListBox * list, GtkListBoxRow * row,
				      gpointer data)
{
	UtilFileBrowser *fb = filebrowser_from_window(data);
	const gchar *path;

	if (!row)
		return;
	path = g_object_get_data(G_OBJECT(row), FILEBROWSER_ROW_PATH_KEY);
	if (path)
		filebrowser_navigate(fb, path);
}

static void filebrowser_file_activated(GtkListBox * list,
				       GtkListBoxRow * row, gpointer data)
{
	UtilFileBrowser *fb = filebrowser_from_window(data);

	if (fb->play_button)
		filebrowser_play(GTK_WIDGET(fb->window), fb->window);
	else
		filebrowser_add(GTK_WIDGET(fb->window), fb->window);
}

static void filebrowser_add_selected_files(GtkWidget * w, gpointer data)
{
	UtilFileBrowser *fb = filebrowser_from_window(data);

	filebrowser_add_files(fb);
	gtk_list_box_unselect_all(GTK_LIST_BOX(fb->file_list));
}

static void filebrowser_add_all_files(GtkWidget * w, gpointer data)
{
	UtilFileBrowser *fb = filebrowser_from_window(data);

	gtk_list_box_select_all(GTK_LIST_BOX(fb->file_list));
	filebrowser_add_files(fb);
	gtk_list_box_unselect_all(GTK_LIST_BOX(fb->file_list));
}

GtkWidget * util_create_filebrowser(gboolean play_button)
{
	UtilFileBrowser *fb;
	GtkWidget *vbox, *lists, *dir_scroll, *file_scroll;
	GtkWidget *bbox, *button;
	gchar *start_dir;

	fb = g_new0(UtilFileBrowser, 1);
	fb->play_button = play_button;
	fb->window = gtk_window_new();
	g_object_set_data_full(G_OBJECT(fb->window), FILEBROWSER_WINDOW_KEY,
			       fb, filebrowser_free);
	gtk_window_set_title(GTK_WINDOW(fb->window),
			     play_button ? _("Play files") : _("Load files"));
	gtk_window_set_default_size(GTK_WINDOW(fb->window), 500, 350);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(fb->window), vbox);

	fb->path_entry = gtk_entry_new();
	g_signal_connect(fb->path_entry, "activate",
			 G_CALLBACK(filebrowser_entry_activated), fb->window);
	g_signal_connect(fb->path_entry, "changed",
			 G_CALLBACK(filebrowser_entry_changed), fb->window);
	gtk_box_append(GTK_BOX(vbox), fb->path_entry);

	lists = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_hexpand(lists, TRUE);
	gtk_widget_set_vexpand(lists, TRUE);
	gtk_box_append(GTK_BOX(vbox), lists);

	dir_scroll = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(dir_scroll),
				       GTK_POLICY_AUTOMATIC,
				       GTK_POLICY_AUTOMATIC);
	fb->dir_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(fb->dir_list),
					GTK_SELECTION_SINGLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(dir_scroll),
				      fb->dir_list);
	gtk_widget_set_size_request(dir_scroll, 150, -1);
	gtk_widget_set_hexpand(dir_scroll, TRUE);
	gtk_widget_set_vexpand(dir_scroll, TRUE);
	g_signal_connect(fb->dir_list, "row-activated",
			 G_CALLBACK(filebrowser_dir_activated), fb->window);
	gtk_box_append(GTK_BOX(lists), dir_scroll);

	file_scroll = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(file_scroll),
				       GTK_POLICY_AUTOMATIC,
				       GTK_POLICY_AUTOMATIC);
	fb->file_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(fb->file_list),
					GTK_SELECTION_MULTIPLE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(file_scroll),
				      fb->file_list);
	gtk_widget_set_hexpand(file_scroll, TRUE);
	gtk_widget_set_vexpand(file_scroll, TRUE);
	g_signal_connect(fb->file_list, "row-activated",
			 G_CALLBACK(filebrowser_file_activated), fb->window);
	gtk_box_append(GTK_BOX(lists), file_scroll);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	button = gtk_button_new_with_label(_("Add selected files"));
	g_signal_connect(button, "clicked",
			 G_CALLBACK(filebrowser_add_selected_files),
			 fb->window);
	gtk_box_append(GTK_BOX(bbox), button);

	button = gtk_button_new_with_label(_("Add all files in directory"));
	g_signal_connect(button, "clicked",
			 G_CALLBACK(filebrowser_add_all_files), fb->window);
	gtk_box_append(GTK_BOX(bbox), button);

	button = gtk_button_new_with_label(play_button ? _("Play")
					   : _("Add"));
	gtk_widget_add_css_class(button, "suggested-action");
	g_signal_connect(button, "clicked",
			 G_CALLBACK(play_button ? filebrowser_play
			 : filebrowser_add),
			 fb->window);
	gtk_box_append(GTK_BOX(bbox), button);

	button = gtk_button_new_with_label(_("Close"));
	g_signal_connect_swapped(button, "clicked",
				 G_CALLBACK(gtk_window_destroy), fb->window);
	gtk_box_append(GTK_BOX(bbox), button);

	start_dir = cfg.filesel_path ? cfg.filesel_path : g_get_current_dir();
	fb->current_dir = filebrowser_normalize_dir(start_dir);
	if (!cfg.filesel_path)
		g_free(start_dir);
	gtk_editable_set_text(GTK_EDITABLE(fb->path_entry), fb->current_dir);
	filebrowser_changed(fb);

	gtk_window_present(GTK_WINDOW(fb->window));
	return fb->window;
}
