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
#include "xmms.h"
#include <X11/Xlib.h>
#include <X11/Xresource.h>
#include <sys/ipc.h>
#include <ctype.h>
#ifdef HAVE_FTS_H
#include <fts.h>
#endif


/*
 * find_file_recursively() by J�rg Schuler Wed, 17 Feb 1999 23:50:52
 * +0100 Placed under GPL version 2 or (at your option) any later
 * version
 */
/*
 * find <file> in directory <dirname> or subdirectories.  return
 * pointer to complete filename which has to be freed by calling
 * "g_free()" after use. Returns NULL if file could not be found.
 */
gchar *find_file_recursively(const char *dirname, const char *file)
{
	DIR *dir;
	struct dirent *dirent;
	char *result, *found;
	struct stat buf;

	if ((dir = opendir(dirname)) == NULL)
		return NULL;

	while ((dirent = readdir(dir)) != NULL)
	{
		/* Don't scan "." and ".." */
		if (!strcmp(dirent->d_name, ".") ||
		    !strcmp(dirent->d_name, ".."))
			continue;
		/* We need this in order to find out if file is directory */
		found = g_strconcat(dirname, "/", dirent->d_name, NULL);
		if (stat(found, &buf) != 0)
		{
			/* Error occured */
			g_free(found);
			closedir(dir);
			return NULL;
		}
		if (!S_ISDIR(buf.st_mode))
		{
			/* Normal file -- maybe just what we are looking for? */
			if (!strcasecmp(dirent->d_name, file))
			{
				if (strlen(found) > FILENAME_MAX)
				{
					/* No good! File + path too long */
					g_free(found);
					closedir(dir);
					return NULL;
				}
				else
				{
					closedir(dir);
					return found;
				}
			}
		}
		g_free(found);
	}
	rewinddir(dir);
	while ((dirent = readdir(dir)) != NULL)
	{
		/* Don't scan "." and ".." */
		if (!strcmp(dirent->d_name, ".") ||
		    !strcmp(dirent->d_name, ".."))
			continue;
		/* We need this in order to find out if file is directory */
		found = g_strconcat(dirname, "/", dirent->d_name, NULL);
		if (stat(found, &buf) != 0)
		{
			/* Error occured */
			g_free(found);
			closedir(dir);
			return NULL;
		}
		if (S_ISDIR(buf.st_mode))
		{
			/* Found directory -- descend into it */
			result = find_file_recursively(found, file);
			if (result != NULL)
			{	/* Found file there -- exit */
				g_free(found);
				closedir(dir);
				return result;
			}
		}
		g_free(found);
	}
	closedir(dir);
	return NULL;
}

void del_directory(const char *dirname)
{
#ifdef HAVE_FTS_H
	char * const argv[2] = { (char *) dirname, NULL };
	FTS *fts;
	FTSENT *p;

	fts = fts_open(argv, FTS_PHYSICAL, NULL);
	while ((p = fts_read(fts)) != NULL) {
		switch (p->fts_info) {
		case FTS_D:
			break;
		case FTS_DNR:
		case FTS_ERR:
			break;
		case FTS_DP:
			rmdir(p->fts_accpath);
			break;
		default:
			unlink(p->fts_accpath);
			break;
		}
	}
	fts_close(fts);
#else /* !HAVE_FTS_H */
	DIR *dir;
	struct dirent *dirent;
	char *file;

	if ((dir = opendir(dirname)) != NULL)
	{
		while ((dirent = readdir(dir)) != NULL)
		{
			if (strcmp(dirent->d_name, ".") && strcmp(dirent->d_name, ".."))
			{
				file = g_strdup_printf("%s/%s", dirname, dirent->d_name);
				if (unlink(file) == -1)
					if (errno == EISDIR)
						del_directory(file);
				g_free(file);
			}
		}
		closedir(dir);
	}
	rmdir(dirname);
#endif /* !HAVE_FTS_H */
}

/* The pixel-replication scaler (create_scaled_image) and the indexed
 * frame expander (util_expand_indexed_frame) are gone: each skinned
 * window now owns a 1x ARGB32 surface and its GtkDrawingArea scales it
 * with cairo_scale(), so there is no second, hand-scaled copy of the
 * background to maintain. See widget_surface_paint(). */

static char *read_string(const char *filename, const char *section, const char *key, gboolean comment)
{
	FILE *file;
	char *buffer, *ret_buffer = NULL;
	int found_section = 0, off = 0, len = 0;
	struct stat statbuf;

	if (!filename)
		return NULL;

	if ((file = fopen(filename, "r")) == NULL)
		return NULL;

	if (stat(filename, &statbuf) < 0)
	{
		fclose(file);
		return NULL;
	}

	buffer = g_malloc(statbuf.st_size);
	fread(buffer, 1, statbuf.st_size, file);
	while (!ret_buffer && off < statbuf.st_size)
	{
		while (off < statbuf.st_size &&
		       (buffer[off] == '\r' || buffer[off] == '\n' ||
			buffer[off] == ' ' || buffer[off] == '\t'))
			off++;
		if (off >= statbuf.st_size)
			break;
		if (buffer[off] == '[')
		{
			int slen = strlen(section);
			off++;
			found_section = 0;
			if (off + slen + 1 < statbuf.st_size &&
			    !strncasecmp(section, &buffer[off], slen))
			{
				off += slen;
				if (buffer[off] == ']')
				{
					off++;
					found_section = 1;
				}
			}
		}
		else if (found_section && off + strlen(key) < statbuf.st_size &&
			 !strncasecmp(key, &buffer[off], strlen(key)))
		{
			off += strlen(key);
			while (off < statbuf.st_size &&
			       (buffer[off] == ' ' || buffer[off] == '\t'))
				off++;
			if (off >= statbuf.st_size)
				break;
			if (buffer[off] == '=')
			{
				off++;
				while (off < statbuf.st_size &&
				       (buffer[off] == ' ' ||
					buffer[off] == '\t'))
					off++;
				if (off >= statbuf.st_size)
					break;
				len = 0;
				while (off + len < statbuf.st_size &&
				       buffer[off + len] != '\r' &&
				       buffer[off + len] != '\n' &&
				       (!comment ||
					buffer[off + len] != ';'))
					len++;
				ret_buffer = g_strndup(&buffer[off], len);
				off += len;
			}
		}
		while (off < statbuf.st_size &&
		       buffer[off] != '\r' && buffer[off] != '\n')
			off++;
	}

	g_free(buffer);
	fclose(file);
	return ret_buffer;
}

char *read_ini_string(const char *filename, const char *section, const char *key)
{
	return read_string(filename, section, key, TRUE);
}

char *read_ini_string_no_comment(const char *filename, const char *section, const char *key)
{
	return read_string(filename, section, key, FALSE);
}

GArray *string_to_garray(const gchar * str)
{
	GArray *array;
	gint temp;
	const gchar *ptr = str;
	gchar *endptr;

	array = g_array_new(FALSE, TRUE, sizeof (gint));
	for (;;)
	{
		temp = strtol(ptr, &endptr, 10);
		if (ptr == endptr)
			break;
		g_array_append_val(array, temp);
		ptr = endptr;
		while (!isdigit(*ptr) && (*ptr) != '\0')
			ptr++;
		if (*ptr == '\0')
			break;
	}
	return (array);
}

GArray *read_ini_array(const gchar * filename, const gchar * section, const gchar * key)
{
	gchar *temp;
	GArray *a;

	if ((temp = read_ini_string(filename, section, key)) == NULL)
		return NULL;
	a = string_to_garray(temp);
	g_free(temp);
	return a;
}

void glist_movedown(GList * list)
{
	gpointer temp;

	if (g_list_next(list))
	{
		temp = list->data;
		list->data = list->next->data;
		list->next->data = temp;
	}
}

void glist_moveup(GList * list)
{
	gpointer temp;

	if (g_list_previous(list))
	{
		temp = list->data;
		list->data = list->prev->data;
		list->prev->data = temp;
	}
}

void util_move_popup_window(GtkWidget *window, gint x, gint y)
{
	GdkSurface *surface;

	/* GTK4 dropped gtk_window_move() and offers no other way to place
	 * a window at absolute coordinates, so this is a direct XMoveWindow
	 * on the native surface - the same Xlib route the rest of the
	 * migration takes (see the epic's X11 decision). The callers
	 * realize first; on an unmapped window XMoveWindow is applied when
	 * the window maps, which is exactly what gtk_window_move() did. */
	surface = gtk_native_get_surface(GTK_NATIVE(window));
	if (!surface)
		return;
	XMoveWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
		    GDK_SURFACE_XID(surface), x, y);
}

/* --- GTK4 menu popups -------------------------------------------------
 *
 * util_menu_popup() replaces util_item_factory_popup[_with_data]().
 * GTK2 popped a GtkItemFactory menu at absolute root coordinates
 * (gtk_menu_popup() + util_menu_position(), which clamped the menu to
 * the screen); GTK4 removed both GtkItemFactory and absolute menu
 * positioning, so the menu is a GMenu model shown by a GtkPopoverMenu.
 *
 * The popover is parented on the toplevel window that contains the
 * requested point, which is the window the menu was opened from: a
 * popover stacks with its parent, so this keeps the menu above the
 * window the user clicked (parenting it to the main window would let
 * the playlist or equalizer cover it). The anchor is a one-pixel rect
 * at the requested root point, translated into that window's
 * coordinates; GTK4 flips and clamps the popover to the screen, which
 * is what util_menu_position() did by hand. GTK4 only lays a popover
 * out when it is shown, so a fresh one is created for every pop -
 * reusing a mapped popover leaves it where it was last shown.
 *
 * Mouse button and event time are gone: a popover takes no button to
 * open with and takes its dismissal timing from GTK itself. */

static GtkWidget *util_menu_popover = NULL;
static gchar *util_menu_action_prefix = NULL;
static GActionGroup *util_menu_action_group = NULL;

/* The models address their items as "<prefix>.<name>", and a popover
 * resolves that through the window it is parented on - which is the
 * window the menu was opened from, not necessarily the one that owns
 * the menu. mainwin's menus are popped from all three skinned windows,
 * so the group is installed on whichever window the pop lands on. */
void util_menu_set_action_group(const gchar * prefix, GActionGroup * group)
{
	g_free(util_menu_action_prefix);
	util_menu_action_prefix = g_strdup(prefix);
	g_clear_object(&util_menu_action_group);
	if (group)
		util_menu_action_group = g_object_ref(group);
}

static GtkWidget *util_menu_popup_parent(guint x_root, guint y_root)
{
	GList *windows, *node;
	GtkWidget *parent = NULL, *fallback = NULL;

	windows = gtk_window_list_toplevels();
	for (node = windows; node; node = node->next)
	{
		GtkWidget *window = node->data;
		gint wx, wy;

		if (!gtk_widget_get_visible(window))
			continue;
		if (!fallback)
			fallback = window;
		widget_surface_root_origin(window, &wx, &wy);
		if (x_root >= (guint) MAX(wx, 0) && y_root >= (guint) MAX(wy, 0) &&
		    x_root < wx + gtk_widget_get_width(window) &&
		    y_root < wy + gtk_widget_get_height(window))
		{
			parent = window;
			break;
		}
	}
	g_list_free(windows);

	/* No window under the point (the caller used coordinates of its
	 * own): fall back to any visible toplevel rather than dropping
	 * the menu. */
	return parent ? parent : fallback;
}

void util_menu_popup(GMenu *menu, guint x_root, guint y_root)
{
	GtkWidget *parent;
	GdkRectangle rect;
	gint wx, wy;

	if (!menu)
		return;
	parent = util_menu_popup_parent(x_root, y_root);
	if (!parent)
		return;
	if (util_menu_action_prefix && util_menu_action_group)
		gtk_widget_insert_action_group(parent, util_menu_action_prefix,
					       util_menu_action_group);

	/* The parent owns the popover's only reference, so unparenting
	 * destroys it - and so does destroying the window it hangs on
	 * (mainwin_recreate()). A weak pointer keeps the static honest
	 * either way. */
	if (util_menu_popover)
		gtk_widget_unparent(util_menu_popover);
	util_menu_popover = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
	g_object_add_weak_pointer(G_OBJECT(util_menu_popover),
				  (gpointer *) &util_menu_popover);
	gtk_widget_set_parent(util_menu_popover, parent);
	gtk_popover_set_has_arrow(GTK_POPOVER(util_menu_popover), FALSE);

	widget_surface_root_origin(parent, &wx, &wy);
	rect.x = (gint) x_root - wx;
	rect.y = (gint) y_root - wy;
	rect.width = 1;
	rect.height = 1;
	gtk_popover_set_pointing_to(GTK_POPOVER(util_menu_popover), &rect);
	gtk_popover_popup(GTK_POPOVER(util_menu_popover));
}

static gint util_find_compare_func(gconstpointer a, gconstpointer b)
{
	return strcasecmp(a, b);
}

/* --- add-URL window ----------------------------------------------------
 *
 * GTK2's GtkCombo (entry plus history dropdown) becomes an entry with
 * a GtkDropDown of the same cfg.url_history beside it. The ok/enqueue
 * callbacks keep the shape the old GtkSignalFunc slots had: called
 * with the button and the URL entry.
 */
static void util_add_url_callback(GtkWidget * w, GtkWidget * entry)
{
	gchar *text;
	GList *node;

	text = gtk_editable_get_text(GTK_EDITABLE(entry));
	if (!g_list_find_custom(cfg.url_history, text, util_find_compare_func))
	{
		cfg.url_history = g_list_prepend(cfg.url_history, g_strdup(text));
		while (g_list_length(cfg.url_history) > 30)
		{
			node = g_list_last(cfg.url_history);
			g_free(node->data);
			cfg.url_history = g_list_delete_link(cfg.url_history,
							     node);
		}
	}
}

/* Fills the entry from the history dropdown, then clears the
 * dropdown's selection so the same URL can be picked again. */
static void util_add_url_history_selected(GtkDropDown * drop,
					  GParamSpec * pspec, gpointer data)
{
	GtkWidget *entry = data;
	guint index = gtk_drop_down_get_selected(drop);
	GListModel *model;
	gpointer item;

	if (index == GTK_INVALID_LIST_POSITION)
		return;
	model = gtk_drop_down_get_model(drop);
	item = g_list_model_get_item(model, index);
	if (!item)
		return;
	gtk_editable_set_text(GTK_EDITABLE(entry),
			      gtk_string_object_get_string(GTK_STRING_OBJECT(item)));
	g_object_unref(item);
	gtk_drop_down_set_selected(drop, GTK_INVALID_LIST_POSITION);
}

GtkWidget * util_create_add_url_window(const gchar * caption,
				       UtilUrlEntryFunc ok_func,
				       UtilUrlEntryFunc enqueue_func)
{
	GtkWidget *win, *vbox, *bbox, *ok, *enqueue, *cancel;
	GtkWidget *url_box, *entry, *history_drop;
	GtkStringList *history;
	GList *node;

	win = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(win), caption);
	/* gtk_window_set_position(GTK_WIN_POS_MOUSE) is gone: GTK4
	 * leaves placement to the window manager. */
	gtk_window_set_default_size(GTK_WINDOW(win), 400, -1);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(win), vbox);

	/* The old GtkCombo paired the entry with a dropdown of
	 * cfg.url_history; the dropdown sits beside the entry now. */
	url_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	entry = gtk_entry_new();
	gtk_widget_set_hexpand(entry, TRUE);
	gtk_box_append(GTK_BOX(url_box), entry);
	if (cfg.url_history)
	{
		history = gtk_string_list_new(NULL);
		for (node = cfg.url_history; node; node = g_list_next(node))
			gtk_string_list_append(history, node->data);
		history_drop = gtk_drop_down_new(G_LIST_MODEL(history), NULL);
		g_object_unref(history);
		g_signal_connect(history_drop, "notify::selected",
				 G_CALLBACK(util_add_url_history_selected),
				 entry);
		gtk_box_append(GTK_BOX(url_box), history_drop);
	}
	gtk_box_append(GTK_BOX(vbox), url_box);
	g_signal_connect(entry, "activate", G_CALLBACK(util_add_url_callback),
			 entry);
	g_signal_connect(entry, "activate", G_CALLBACK(ok_func), entry);
	gtk_window_set_focus(GTK_WINDOW(win), entry);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(util_add_url_callback),
			 entry);
	g_signal_connect(ok, "clicked", G_CALLBACK(ok_func), entry);
	gtk_box_append(GTK_BOX(bbox), ok);

	if (enqueue_func)
	{
		/* I18N: "Enqueue" here means "Add to playlist" */
		enqueue = gtk_button_new_with_label(_("Enqueue"));
		g_signal_connect(enqueue, "clicked",
				 G_CALLBACK(util_add_url_callback), entry);
		g_signal_connect(enqueue, "clicked", G_CALLBACK(enqueue_func),
				 entry);
		gtk_box_append(GTK_BOX(bbox), enqueue);
	}

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), win);
	gtk_box_append(GTK_BOX(bbox), cancel);

	/* GTK2 flagged the buttons GTK_CAN_DEFAULT and grabbed ok;
	 * GTK4 has one default widget per window. */
	gtk_window_set_default_widget(GTK_WINDOW(win), ok);
	return win;
}

/* --- file browser ------------------------------------------------------
 *
 * GTK2's GtkFileSelection is gone, and GTK4's GtkFileDialog cannot
 * carry the "Add selected files" / "Add all files in directory"
 * buttons or list a directory an input plugin has hijacked (the CDDA
 * case the old filebrowser_changed() served), so the browser is a
 * plain window: a path entry, a directory list, a file list and the
 * buttons. What GtkFileSelection answered through its internals -
 * current directory, selection, typed path - is read back from these
 * widgets instead.
 */

typedef struct
{
	GtkWidget *window;
	GtkWidget *path_entry;
	GtkWidget *dir_list;
	GtkWidget *file_list;
	gchar *current_dir;	/* always ends in '/' (root stays "/") */
	gboolean play_button;
}
UtilFileBrowser;

#define FILEBROWSER_WINDOW_KEY "xmms-util-filebrowser"
#define FILEBROWSER_ROW_PATH_KEY "xmms-util-filebrowser-path"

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

/* The path the entry and the listings work from: non-empty, with one
 * trailing slash so row paths are a plain concatenation. */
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

/* Parent of a normalized directory: "/a/b/" -> "/a/", "/a/" -> "/",
 * "/" -> "/". */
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
	/* A single-component relative directory: the parent of cwd. */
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

/* Repopulate both listings from the current directory. An input plugin
 * (the CDDA plugin) can hijack the directory: its entries replace the
 * file listing, with "./" and "../" as the only rows in the directory
 * list - the same rows GtkFileSelection showed in that case. */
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
	/* Sorted like the GtkFileSelection listing was; the paths share
	 * the current directory as a prefix, so sorting them sorts the
	 * names. */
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

/* GTK2's odd "empty current directory reads as a directory" contract,
 * kept so the ok handlers skip instead of acting on nothing: an empty
 * path or a real directory is a directory. */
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

/* Clearing the entry refreshed the listing in GtkFileSelection; keep
 * that, and let "activate" do the navigation. */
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

/* Add the selected files (or, with nothing selected, a typed file
 * path, as GtkFileSelection did) and remember where they came from. */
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
		/* Nothing selected: act on a typed file path and do
		 * nothing while the entry names a directory, like the
		 * old ok handler did. */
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

/* Double-clicking a file was the ok button in GtkFileSelection. */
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
	/* Before any signal can fire: the handlers resolve the window
	 * back to this struct through the data key. */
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

/*
 * Rewrite a fully-specified XLFD with its pixel size (field 7) and point
 * size (field 8, decipoints) scaled to scale/100. The X server derives
 * the actual bitmap size from the point size and resolution, so both
 * fields must move together. Returns NULL when the name is not a fully
 * specified XLFD (an alias such as "fixed" or a wildcard pattern), or
 * when scale is 100; the caller then loads the name unchanged.
 */
static gchar *util_font_scale_xlfd(const gchar *name, gint scale)
{
	gchar **fields;
	gchar *scaled = NULL;
	gchar *pixel_str, *point_str;
	gchar *end;
	glong pixel, point;
	guint n_fields;

	fields = g_strsplit(name, "-", 0);
	n_fields = g_strv_length(fields);
	/*
	 * A full XLFD starts with a dash and has 14 fields; the
	 * registry-encoding field may contain dashes, so only require
	 * the count lower bound. Fields: ""(0) foundry(1) family(2)
	 * weight(3) slant(4) setwidth(5) add-style(6) pixel(7) point(8).
	 */
	if (n_fields < 14 || fields[0][0] != '\0')
		goto out;

	pixel = strtol(fields[7], &end, 10);
	if (end == fields[7] || *end != '\0' || pixel < 1)
		goto out;
	point = strtol(fields[8], &end, 10);
	if (end == fields[8] || *end != '\0' || point < 1)
		goto out;

	pixel = MAX((pixel * scale + 50) / 100, 1);
	point = MAX((point * scale + 50) / 100, 1);
	pixel_str = g_strdup_printf("%ld", pixel);
	point_str = g_strdup_printf("%ld", point);
	g_free(fields[7]);
	g_free(fields[8]);
	fields[7] = pixel_str;
	fields[8] = point_str;
	scaled = g_strjoinv("-", fields);

out:
	g_strfreev(fields);
	return scaled;
}

/*
 * playlist_font_scale a first launch should seed for a skin scale.
 *
 * The ladder percent is playlist_font_scale * PLAYLIST_SCALE, and the
 * window paints its 1x composition at PLAYLIST_SCALE again, so the
 * scale reaches the text twice. Keeping the font on its native rung and
 * letting the paint do all the enlarging puts percent in [100,104], the
 * band where the 6x12 default rewrites to a size that still renders its
 * own bitmaps; the smallest playlist_font_scale whose product reaches
 * 100 is the ceiling of 100 / skin_scale. skin_scale here is the
 * integer ladder step (cfg.doublesize + 1, which is PLAYLIST_SCALE), 1,
 * 2 or 3, not the skin_scale config coefficient.
 *
 * So 100 at 1x (percent 100), 50 at 2x (percent 100), 34 at 3x
 * (percent 102). The flat 100 this replaces crossed 200 percent from 2x
 * up, where util_font_snap_default() hands over the 10x20 font and the
 * rows jump to 21px. */
gint util_playlist_font_scale_for_skin_scale(gint skin_scale)
{
	gint scale = MAX(skin_scale, 1);

	return CLAMP((100 + scale - 1) / scale,
		     XMMS_MIN_PLAYLIST_FONT_SCALE,
		     XMMS_MAX_PLAYLIST_FONT_SCALE);
}

/*
 * Scale a font name, which may be a single XLFD or a comma-separated
 * fontset string. Each XLFD entry scales independently; aliases (e.g.
 * "fixed") pass through unscaled. Returns NULL when nothing changes
 * (scale of 100, or an unscaleable name).
 */
gchar *util_font_scale_name(const gchar *name, gint scale)
{
	gchar **entries;
	gchar *entry_scaled;
	gint i;

	g_return_val_if_fail(name != NULL, NULL);

	if (scale < XMMS_MIN_PLAYLIST_FONT_SCALE)
		scale = XMMS_MIN_PLAYLIST_FONT_SCALE;
	else if (scale > XMMS_MAX_PLAYLIST_FONT_SCALE)
		scale = XMMS_MAX_PLAYLIST_FONT_SCALE;
	if (scale == 100)
		return NULL;

	if (!strchr(name, ','))
		return util_font_scale_xlfd(name, scale);

	entries = g_strsplit(name, ",", 0);
	for (i = 0; entries[i] != NULL; i++)
	{
		entry_scaled = util_font_scale_xlfd(entries[i], scale);
		if (entry_scaled)
		{
			g_free(entries[i]);
			entries[i] = entry_scaled;
		}
	}
	return g_strjoinv(",", entries);
}

const gchar *util_font_resolve_default(const gchar *name)
{
	if (!name)
		return NULL;
	if (!strcmp(name, XMMS_LEGACY_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_FIXED_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_PROPORTIONAL_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_SEMICONDENSED_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_LATIN1_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_DEFAULT_PLAYLIST_FONT))
		return XMMS_DEFAULT_PLAYLIST_FONT;
	if (!strcmp(name, XMMS_LEGACY_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_INTERIM_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_INTERIM_FIXED_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_INTERIM_PROPORTIONAL_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_INTERIM_LATIN1_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_DEFAULT_MAINWIN_FONT))
		return XMMS_DEFAULT_MAINWIN_FONT;
	return NULL;
}

/*
 * HiDPI snap for the known defaults. Bitmap XLFDs cannot upscale, so
 * at skin scales of 2x and above the naive rewrite of the 6x12
 * default asks for a 24px semicondensed that no font ships (the
 * family tops out at 13px). The 10x20 fixed font is the largest real
 * bitmap font and exists in both encodings. Custom font strings never
 * snap; their callers retry unscaled instead.
 */
const gchar *util_font_snap_default(const gchar *canonical, gint scale_percent)
{
	if (canonical && !strcmp(canonical, XMMS_DEFAULT_PLAYLIST_FONT) &&
	    scale_percent >= 200)
		return XMMS_HIDPI_PLAYLIST_FONT;
	return NULL;
}

/*
 * Bitmap display filter: rewrite typographic punctuation that the X11
 * UTF-8 locale conversion folds into ISO8859-1 C1 bytes — where the
 * bitmap fixed fonts' glyphs vary in quality by size (the 10x20 draws
 * U+2019 as a cent-sign-like mark) — into their ASCII counterparts.
 * The skinned UI draws with classic bitmap fixed fonts, so ASCII
 * punctuation is the native look; the underlying strings keep their
 * real characters, this only affects what is drawn. Everything else,
 * including all other valid UTF-8, passes through untouched.
 */
gchar *util_filter_text(const gchar *text)
{
	static const struct
	{
		const gchar from[3];
		const char to;
	} map[] = {
		{ "\xe2\x80\x98", '\'' }, /* ‘ */
		{ "\xe2\x80\x99", '\'' }, /* ’ */
		{ "\xe2\x80\x9a", ','  }, /* ‚ */
		{ "\xe2\x80\x9c", '"'  }, /* “ */
		{ "\xe2\x80\x9d", '"'  }, /* ” */
		{ "\xe2\x80\x9e", '"'  }, /* „ */
		{ "\xe2\x80\x93", '-'  }, /* – */
		{ "\xe2\x80\x94", '-'  }, /* — */
		{ "\xe2\x88\x92", '-'  }, /* − */
	};
	GString *out;
	const guchar *p;
	gboolean replaced;
	guint i;

	if (!text)
		return NULL;

	out = g_string_sized_new(strlen(text) + 8);
	for (p = (const guchar *) text; *p; p++)
	{
		replaced = FALSE;
		if (*p == 0xe2 && p[1] && p[2])
		{
			if (!memcmp(p, "\xe2\x80\xa6", 3)) /* … */
			{
				g_string_append(out, "...");
				p += 2;
				continue;
			}
			for (i = 0; i < G_N_ELEMENTS(map); i++)
			{
				if (!memcmp(p, map[i].from, 3))
				{
					g_string_append_c(out, map[i].to);
					p += 2;
					replaced = TRUE;
					break;
				}
			}
		}
		if (!replaced)
			g_string_append_c(out, *p);
	}
	return g_string_free(out, FALSE);
}

/*
 * Load a bitmap font honouring the use_fontsets preference, without
 * any fallback rewriting. Returns NULL when nothing loads; callers
 * decide on fallbacks (snap ladder, unscaled retry, classic "fixed").
 *
 * use_fontsets used to choose between an X core font and an X
 * fontset. Both orders reached the same glyphs in practice: a
 * comma-separated name always ended up in the fontset path (a single
 * XLoadQueryFont cannot carry a comma) and a single name resolved to
 * the same font either way. The in-process loader therefore treats a
 * comma-separated name as a fallback chain unconditionally; the key
 * survives as configuration (epic decision D8) with the same
 * observable behaviour and no more charset-warning noise.
 */
BitmapFont *util_font_try_load(const gchar *name)
{
	if (!name || !*name)
		return NULL;
	return bitmap_font_load(name);
}

BitmapFont *util_font_load(char *name)
{
	BitmapFont *font;
	const gchar *default_name;

	/* Migrate the historical defaults to the current one. */
	default_name = util_font_resolve_default(name);
	font = util_font_try_load(default_name ? default_name : name);

	if (!font)
	{
		g_warning("Failed to open font: \"%s\".", name);
		font = bitmap_font_load("fixed");
	}

	return font;
}

#ifdef ENABLE_NLS
char* util_menu_translate(const char *path, void *func_data)
{
	char *translation = gettext(path);

	if (!translation || *translation != '/')
	{
		g_warning("Bad translation for menupath: %s", path);
		translation = (char*) path;
	}

	return translation;
}
#endif

void util_set_cursor(GtkWidget *window)
{
	static GdkCursor *cursor;

	if (!window)
	{
		/* Shutdown: drop the one cursor every window shares. */
		if (cursor)
		{
			g_object_unref(cursor);
			cursor = NULL;
		}
		return;
	}
	if (!cursor)
		cursor = gdk_cursor_new_from_name("left_ptr", NULL);
	if (!cursor)
		return;
	gtk_widget_set_cursor(window, cursor);
}

void util_dump_menu_rc(void)
{
	/* TODO use https://developer.gnome.org/gtk2/stable/gtk2-Resource-Files.html ?
	char *filename = g_strconcat(g_get_home_dir(), "/.xmms/menurc", NULL);
	gtk_item_factory_dump_rc(filename, NULL, FALSE);
	g_free(filename);
	*/
}

void util_read_menu_rc(void)
{
	/* TODO use https://developer.gnome.org/gtk2/stable/gtk2-Resource-Files.html ?
	char *filename = g_strconcat(g_get_home_dir(), "/.xmms/menurc", NULL);
	gtk_item_factory_parse_rc(filename);
	g_free(filename);
	*/
}

/* Escape closes a dialog: destroy the window and claim the key; every
 * other key passes through to the dialog's own widgets. Shaped as a
 * WidgetEventReturnCb, so widget_connect_key() takes it directly from
 * the player and from the plugin dialogs that used to keep their own
 * copies of this handler. */
gboolean util_dialog_keypress_cb(GtkWidget *w, WidgetEvent *event, gpointer data)
{
	if (event && event->keyval == GDK_KEY_Escape)
	{
		gtk_window_destroy(GTK_WINDOW(w));
		return TRUE;
	}

	return FALSE;
}

/* Strict Xft.dpi value parse: unusable values fall back to the default
 * 96 DPI instead of triggering HiDPI scaling. */
gint util_xft_dpi_parse(const gchar *value)
{
	gdouble dpi;
	gchar *end;
	gchar *trimmed;
	gboolean usable;

	if (value == NULL)
		return XMMS_DEFAULT_DPI;

	trimmed = g_strstrip(g_strdup(value));
	dpi = g_ascii_strtod(trimmed, &end);
	usable = (end != trimmed && *end == '\0' &&
		  dpi > 0 && dpi <= XMMS_MAX_SANE_DPI);
	g_free(trimmed);

	if (!usable)
		return XMMS_DEFAULT_DPI;

	return (gint) (dpi + 0.5);
}

gint util_xft_dpi_from_rdb(const gchar *rdb)
{
	XrmDatabase database;
	gchar *type;
	XrmValue value;
	gint dpi = XMMS_DEFAULT_DPI;

	if (rdb == NULL)
		return dpi;

	XrmInitialize();
	database = XrmGetStringDatabase((char *) rdb);
	if (database != NULL)
	{
		if (XrmGetResource(database, "Xft.dpi", "Xft.Dpi",
				   &type, &value) &&
		    value.addr != NULL && value.size > 0)
			dpi = util_xft_dpi_parse(value.addr);
		XrmDestroyDatabase(database);
	}

	return dpi;
}

gint util_get_xft_dpi(void)
{
	Display *display;
	gint dpi;

	display = XOpenDisplay(NULL);
	if (display == NULL)
		return XMMS_DEFAULT_DPI;
	dpi = util_xft_dpi_from_rdb(XResourceManagerString(display));
	XCloseDisplay(display);

	return dpi;
}

/* Continuous size coefficient for a display resolution relative to
 * the QHD baseline, where the classic 1x skinned UI is the accepted
 * default (3840x2160 yields 1.5, 2560x1440 yields 1.0). The tighter
 * axis wins so unusual aspect ratios do not over-scale. */
gdouble util_skin_coefficient_for_resolution(gint width, gint height)
{
	gdouble by_width = width / (gdouble) XMMS_SKIN_BASE_WIDTH;
	gdouble by_height = height / (gdouble) XMMS_SKIN_BASE_HEIGHT;

	return MIN(by_width, by_height);
}

/* Maps a size coefficient onto an integer skin scale (1x up to
 * XMMS_SKIN_MAX_SCALE), so 1.5 rounds up to 2 and 2.5 to 3;
 * coefficients beyond the renderer cap saturate. */
gint util_skin_scale_for_coefficient(gdouble coefficient)
{
	gint scale = (gint) (coefficient + 0.5);

	return CLAMP(scale, 1, XMMS_SKIN_MAX_SCALE);
}

gint util_skin_scale_for_dpi(gint dpi)
{
	return util_skin_scale_for_coefficient(dpi / (gdouble) XMMS_DEFAULT_DPI);
}

/* Automatic startup scale for a display: the strongest of the
 * display-resolution and Xft.dpi signals decides, so a desktop that
 * reports no (or too low a) DPI still scales up on a framebuffer
 * well above the QHD baseline. */
gint util_skin_scale_for_display(gint width, gint height, gint dpi)
{
	gdouble resolution = util_skin_coefficient_for_resolution(width, height);
	gdouble by_dpi = dpi / (gdouble) XMMS_DEFAULT_DPI;

	return util_skin_scale_for_coefficient(MAX(resolution, by_dpi));
}

/* The skin's geometry is device (X) pixels: XResizeWindow, the shape
 * masks and the dock bookkeeping all speak that unit, and it is the unit
 * skin_scale is documented in ("doublesize (550x232)"). GTK4's size and
 * paint APIs take logical pixels instead, smaller by the surface scale
 * factor on a HiDPI display, so handing them the device size makes every
 * window come up that factor too large. At a surface scale of 2,
 * skin_scale=1.5 asks for 550 and gets 1100. Read the factor from the
 * monitor rather than a GdkSurface because the skinned windows set their
 * size before they are realized. Monitor 0 stands in for the surface the
 * window will get, so size, paint and hit testing always divide by one
 * agreed factor; on a mixed-DPI X11 setup a window on another monitor
 * follows the primary one's scale instead of its own. */
static gint util_device_scale(void)
{
	GdkDisplay *display = gdk_display_get_default();
	GListModel *monitors;
	GdkMonitor *monitor;
	gint scale;

	if (!display)
		return 1;
	monitors = gdk_display_get_monitors(display);
	if (g_list_model_get_n_items(monitors) == 0)
		return 1;
	monitor = g_list_model_get_item(monitors, 0);
	if (!monitor)
		return 1;
	scale = gdk_monitor_get_scale_factor(monitor);
	g_object_unref(monitor);
	return MAX(scale, 1);
}

/* Device pixels to the logical pixels GTK4's size APIs expect. Truncates
 * rather than rounding: a window must never come out wider than the
 * shape mask generated for it, or the last column would be left
 * unshaped. */
gint util_to_logical(gint device_px)
{
	return device_px / util_device_scale();
}

/* Skin scale (1x/2x/3x) as the cairo multiplier that fills a
 * util_to_logical() window from its 1x surface. */
gdouble util_to_logical_scale(gdouble skin_scale)
{
	return skin_scale / util_device_scale();
}

/* Size for a skinned window, which every caller holds in device pixels.
 * GTK4's size API wants logical pixels, so the conversion happens here
 * rather than at each of the nine call sites, where forgetting it is
 * exactly the bug this function exists to prevent. */
void util_set_default_window_size(GtkWindow *window, gint device_width,
				  gint device_height)
{
	gtk_window_set_default_size(window, util_to_logical(device_width),
				    util_to_logical(device_height));
}
