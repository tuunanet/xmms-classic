/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2002  Haavard Kvaalen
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

#include "config.h"

#include "../xmms/i18n.h"

#include <sys/types.h>
#include <sys/stat.h>

#include <dirent.h>
#include <unistd.h>

#include <string.h>

#include <gtk/gtk.h>
#include <stdio.h>

/* XPM */
static char *folder[] =
{
	"16 16 16 1",
	" 	c None",
	".	c #f4f7e4",
	"X	c #dee4b5",
	"o	c #e1e7b9",
	"O	c #c6cba4",
	"+	c #dce2b8",
	"@	c #e9e9ec",
	"#	c #d3d8ae",
	"$	c #d8daca",
	"%	c #b2b2b5",
	"&	c #767862",
	"*	c #e3e6c3",
	"=	c #1b1b1a",
	"-	c #939684",
	";	c #555555",
	":	c #000000",
	"                ",
	"                ",
	"  ::::          ",
	" :.@@O:         ",
	":-&&&&&:::::    ",
	":.@@@@@*$O#O=   ",
	":@*+XXXX+##O:   ",
	":.*#oooXXXXX:   ",
	":@+XoXXXXXX#:   ",
	":@*ooXXXXXX#:   ",
	":@**XXXXXXX#:   ",
	":@*XXXXXXXX%:   ",
	":$.*OOOOOO%-:   ",
	" ;:::::::::::   ",
	"                ",
	"                "};

/* Icon by Jakub Steiner <jimmac@ximian.com> */

/* XPM */
static char *ofolder[] =
{
	"16 16 16 1",
	" 	c None",
	".	c #a9ad93",
	"X	c #60634d",
	"o	c #dee4b5",
	"O	c #9ca085",
	"+	c #0c0d04",
	"@	c #2f2f31",
	"#	c #3b3d2c",
	"$	c #c8cda2",
	"%	c #e6e6e9",
	"&	c #b3b5a5",
	"*	c #80826d",
	"=	c #292a1c",
	"-	c #fefef6",
	";	c #8f937b",
	":	c #000000",
	"                ",
	"                ",
	"  ::::          ",
	" :-%%&:         ",
	":-;;;OX:::::    ",
	":-;;;;O;O;&.:   ",
	":-*X##@@@@@=#:  ",
	":%*+-%%ooooooO: ",
	":%X;%ooooooo.*: ",
	":.+-%oooooooO:  ",
	":*O-oooooooo*:  ",
	":O-oooooooo.:   ",
	":*-%$$$$$$OX:   ",
	" :::::::::::    ",
	"                ",
	"                "};

/* Folder icons, converted from the XPM data above on first use. */
static GdkTexture *folder_texture = NULL, *ofolder_texture = NULL;

/*
 * One directory in the browser.  The GtkCTree kept this data as row
 * user data; under GTK4 it is a plain GObject so it can be the item of
 * a GtkTreeListModel.
 */
typedef struct _DirNode DirNode;
typedef struct _DirNodeClass DirNodeClass;

struct _DirNode
{
	GObject parent_instance;

	char *name;
	char *path;
};

struct _DirNodeClass
{
	GObjectClass parent_class;
};

#define DIR_TYPE_NODE (dir_node_get_type())

G_DEFINE_TYPE(DirNode, dir_node, G_TYPE_OBJECT)

static void
dir_node_finalize(GObject *object)
{
	DirNode *node = (DirNode *) object;

	g_free(node->name);
	g_free(node->path);

	G_OBJECT_CLASS(dir_node_parent_class)->finalize(object);
}

static void
dir_node_class_init(DirNodeClass *klass)
{
	GObjectClass *object_class = G_OBJECT_CLASS(klass);

	object_class->finalize = dir_node_finalize;
}

static void
dir_node_init(DirNode *node)
{
	node->name = NULL;
	node->path = NULL;
}

static DirNode *
dir_node_new(const char *name, const char *path)
{
	DirNode *node = g_object_new(DIR_TYPE_NODE, NULL);

	node->name = g_strdup(name);
	node->path = g_strdup(path);

	return node;
}

static gint
dir_node_compare(gconstpointer a, gconstpointer b)
{
	/* Same order gtk_ctree_sort_node() produced after each scan. */
	return strcmp(((const DirNode *) a)->name, ((const DirNode *) b)->name);
}

/*
 * GtkTreeListModelCreateModelFunc: scan a directory when its row first
 * needs to know whether it can be expanded.  Returns NULL for a leaf
 * (no subdirectories), which is what GtkCTree's is_leaf flag meant.
 */
static GListModel *
dir_node_create_children(gpointer item, gpointer data)
{
	DirNode *parent = item;
	GListStore *store;
	GList *children = NULL, *l;
	DIR *dir;
	struct dirent *dirent;

	(void) data;

	dir = opendir(parent->path);
	if (!dir)
		return NULL;

	while ((dirent = readdir(dir)) != NULL)
	{
		struct stat statbuf;
		char *full_path, *child_path;
		DirNode *child;

		/* Don't show hidden dirs, nor . and .. */
		if (dirent->d_name[0] == '.')
			continue;

		full_path = g_strconcat(parent->path, dirent->d_name, NULL);
		if (stat(full_path, &statbuf) != -1 &&
		    S_ISDIR(statbuf.st_mode))
		{
			child_path = g_strconcat(full_path, "/", NULL);
			child = dir_node_new(dirent->d_name, child_path);
			g_free(child_path);
			children = g_list_prepend(children, child);
		}
		g_free(full_path);
	}
	closedir(dir);

	children = g_list_sort(children, dir_node_compare);

	store = g_list_store_new(DIR_TYPE_NODE);
	for (l = children; l; l = l->next)
		g_list_store_append(store, l->data);
	g_list_free_full(children, g_object_unref);

	if (g_list_model_get_n_items(G_LIST_MODEL(store)) == 0)
	{
		g_object_unref(store);
		return NULL;
	}

	return G_LIST_MODEL(store);
}

static void
dir_folder_icon(GtkImage *image, GtkTreeListRow *row)
{
	GdkTexture *texture;

	texture = gtk_tree_list_row_get_expanded(row) ? ofolder_texture
						      : folder_texture;
	gtk_image_set_from_paintable(image, GDK_PAINTABLE(texture));
}

static void
dir_row_expanded_cb(GObject *object, GParamSpec *pspec, gpointer data)
{
	(void) pspec;

	dir_folder_icon(GTK_IMAGE(data), GTK_TREE_LIST_ROW(object));
}

static void
dir_factory_setup(GtkSignalListItemFactory *factory, GObject *object,
		  gpointer data)
{
	GtkWidget *expander, *box, *image, *label;

	(void) factory;
	(void) data;

	expander = gtk_tree_expander_new();
	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	image = gtk_image_new();
	label = gtk_label_new(NULL);
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_box_append(GTK_BOX(box), image);
	gtk_box_append(GTK_BOX(box), label);
	gtk_tree_expander_set_child(GTK_TREE_EXPANDER(expander), box);
	gtk_list_item_set_child(GTK_LIST_ITEM(object), expander);
}

static void
dir_factory_bind(GtkSignalListItemFactory *factory, GObject *object,
		 gpointer data)
{
	GtkListItem *list_item = GTK_LIST_ITEM(object);
	GtkTreeListRow *row;
	GtkWidget *expander, *box, *image, *label;
	DirNode *node;

	(void) factory;
	(void) data;

	row = gtk_list_item_get_item(list_item);
	if (!row)
		return;

	expander = gtk_list_item_get_child(list_item);
	gtk_tree_expander_set_list_row(GTK_TREE_EXPANDER(expander), row);

	box = gtk_tree_expander_get_child(GTK_TREE_EXPANDER(expander));
	image = gtk_widget_get_first_child(box);
	label = gtk_widget_get_next_sibling(image);

	node = gtk_tree_list_row_get_item(row);
	gtk_label_set_text(GTK_LABEL(label), node->name);
	g_object_unref(node);

	dir_folder_icon(GTK_IMAGE(image), row);
	g_signal_connect(row, "notify::expanded",
			 G_CALLBACK(dir_row_expanded_cb), image);
}

static void
dir_factory_unbind(GtkSignalListItemFactory *factory, GObject *object,
		   gpointer data)
{
	GtkListItem *list_item = GTK_LIST_ITEM(object);
	GtkTreeListRow *row;
	GtkWidget *expander, *box, *image;

	(void) factory;
	(void) data;

	/* The item is still set while "unbind" runs. */
	row = gtk_list_item_get_item(list_item);
	if (!row)
		return;

	expander = gtk_list_item_get_child(list_item);
	box = gtk_tree_expander_get_child(GTK_TREE_EXPANDER(expander));
	image = gtk_widget_get_first_child(box);

	g_signal_handlers_disconnect_by_func(row, dir_row_expanded_cb, image);
}

static GtkTreeListRow *
dir_browser_find_child(GtkTreeListRow *row, const char *name)
{
	guint i;

	for (i = 0; ; i++)
	{
		GtkTreeListRow *child;
		DirNode *node;
		gboolean match;

		child = gtk_tree_list_row_get_child_row(row, i);
		if (!child)
			break;

		node = gtk_tree_list_row_get_item(child);
		match = (g_strcmp0(node->name, name) == 0);
		g_object_unref(node);

		if (match)
			return child;

		g_object_unref(child);
	}

	return NULL;
}

/*
 * Walk current_path from the root, expanding every intermediate node the
 * way gtk_ctree_expand() did.  Returns the selected row (a reference),
 * falling back to the root when the path does not fully resolve.
 */
static GtkTreeListRow *
dir_browser_navigate(GtkTreeListModel *model, const char *path)
{
	GtkTreeListRow *root, *row, *child, *selected = NULL;
	char **parts;
	guint i;

	root = gtk_tree_list_model_get_row(model, 0);
	if (!root)
		return NULL;

	/* The root was expanded unconditionally at creation. */
	gtk_tree_list_row_set_expanded(root, TRUE);

	row = g_object_ref(root);

	if (path && *path)
	{
		parts = g_strsplit(path, "/", 0);
		for (i = 0; parts[i] != NULL; i++)
		{
			if (parts[i][0] == '\0')
				continue;

			child = dir_browser_find_child(row, parts[i]);
			if (!child)
				break;

			if (parts[i + 1] && gtk_tree_list_row_is_expandable(child))
			{
				gtk_tree_list_row_set_expanded(child, TRUE);
				g_object_unref(row);
				row = child;
			}
			else
			{
				g_object_unref(row);
				row = NULL;
				selected = child;
				break;
			}
		}
		g_strfreev(parts);
	}

	if (!selected)
	{
		/* Unresolved path: same fallback as the GtkCTree had. */
		g_object_unref(row);
		selected = root;
	}

	return selected;
}

/*
 * Resolve path without changing any expansion state; used when the
 * window is re-shown to scroll back to the initially selected row.
 */
static GtkTreeListRow *
dir_browser_lookup(GtkTreeListModel *model, const char *path)
{
	GtkTreeListRow *row, *child;
	char **parts;
	guint i;

	row = gtk_tree_list_model_get_row(model, 0);
	if (!row || !path || !*path)
		return row;

	parts = g_strsplit(path, "/", 0);
	for (i = 0; parts[i] != NULL; i++)
	{
		if (parts[i][0] == '\0')
			continue;

		child = dir_browser_find_child(row, parts[i]);
		if (!child)
			break;

		g_object_unref(row);
		row = child;
	}
	g_strfreev(parts);

	return row;
}

static void
dir_browser_activated(GtkColumnView *view, guint position, gpointer data)
{
	void (*handler) (char *) = data;
	GtkTreeListRow *row;
	DirNode *node;

	if (!handler)
		return;

	row = g_list_model_get_item(
		G_LIST_MODEL(gtk_column_view_get_model(view)), position);
	if (!row)
		return;

	node = gtk_tree_list_row_get_item(row);
	handler(node->path);
	g_object_unref(node);
	g_object_unref(row);
}

static void
dir_browser_ok_clicked(GtkWidget *widget, gpointer data)
{
	GtkWidget *view = data;
	GtkWidget *window = GTK_WIDGET(gtk_widget_get_root(view));
	GtkSelectionModel *selection;
	void (*handler) (char *);
	GtkBitset *selected;
	guint i, n;

	selection = gtk_column_view_get_model(GTK_COLUMN_VIEW(view));
	handler = g_object_get_data(G_OBJECT(view), "xmms-handler");

	if (window)
		gtk_widget_set_visible(window, FALSE);

	selected = gtk_selection_model_get_selection(selection);
	n = g_list_model_get_n_items(G_LIST_MODEL(selection));
	for (i = 0; i < n; i++)
	{
		if (gtk_bitset_contains(selected, i))
		{
			GtkTreeListRow *row;
			DirNode *node;

			row = g_list_model_get_item(G_LIST_MODEL(selection), i);
			if (!row)
				continue;

			node = gtk_tree_list_row_get_item(row);
			if (handler)
				handler(node->path);
			g_object_unref(node);
			g_object_unref(row);
		}
	}
	gtk_bitset_unref(selected);

	if (window)
		gtk_window_destroy(GTK_WINDOW(window));
}

static void
dir_browser_cancel_clicked(GtkWidget *widget, gpointer data)
{
	gtk_window_destroy(GTK_WINDOW(data));
}

static void
dir_browser_map(GtkWidget *widget, gpointer data)
{
	GtkTreeListModel *model = data;
	const char *path;
	GtkTreeListRow *row;

	path = g_object_get_data(G_OBJECT(widget), "xmms-selected-path");
	if (!path)
		return;

	row = dir_browser_lookup(model, path);
	if (row)
	{
		gtk_column_view_scroll_to(GTK_COLUMN_VIEW(widget),
					  gtk_tree_list_row_get_position(row),
					  NULL, GTK_LIST_SCROLL_FOCUS, NULL);
		g_object_unref(row);
	}
}

GtkWidget *xmms_create_dir_browser(char *title, char *current_path, GtkSelectionMode mode, void (*handler) (char *))
{
	GtkWidget *window, *vbox, *scrolled, *view, *sep, *bbox, *ok, *cancel;
	GtkListItemFactory *factory;
	GtkColumnViewColumn *column;
	GtkSelectionModel *selection;
	GtkTreeListModel *tree_model;
	GListStore *root_store;
	DirNode *root;
	GtkTreeListRow *selected;
	GdkPixbuf *pixbuf;

	window = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(window), 300, 400);
	gtk_window_set_title(GTK_WINDOW(window), title);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(window), vbox);

	scrolled = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
				       GTK_POLICY_AUTOMATIC,
				       GTK_POLICY_AUTOMATIC);
	gtk_box_append(GTK_BOX(vbox), scrolled);
	gtk_widget_set_vexpand(scrolled, TRUE);

	if (!folder_texture)
	{
		pixbuf = gdk_pixbuf_new_from_xpm_data((const char **) folder);
		folder_texture = gdk_texture_new_for_pixbuf(pixbuf);
		g_object_unref(pixbuf);

		pixbuf = gdk_pixbuf_new_from_xpm_data((const char **) ofolder);
		ofolder_texture = gdk_texture_new_for_pixbuf(pixbuf);
		g_object_unref(pixbuf);
	}

	root_store = g_list_store_new(DIR_TYPE_NODE);
	root = dir_node_new("/", "/");
	g_list_store_append(root_store, root);
	g_object_unref(root);

	tree_model = gtk_tree_list_model_new(G_LIST_MODEL(root_store), FALSE,
					     FALSE, dir_node_create_children,
					     NULL, NULL);

	switch (mode)
	{
		case GTK_SELECTION_MULTIPLE:
			selection = GTK_SELECTION_MODEL(
				gtk_multi_selection_new(G_LIST_MODEL(tree_model)));
			break;
		case GTK_SELECTION_NONE:
			selection = GTK_SELECTION_MODEL(
				gtk_no_selection_new(G_LIST_MODEL(tree_model)));
			break;
		default: /* GTK_SELECTION_SINGLE, GTK_SELECTION_BROWSE */
			selection = GTK_SELECTION_MODEL(
				gtk_single_selection_new(G_LIST_MODEL(tree_model)));
			break;
	}

	/* The selection model and the view consume the references to the
	 * models above; gtk_column_view_get_model() hands them back. */
	view = gtk_column_view_new(selection);

	factory = gtk_signal_list_item_factory_new();
	g_signal_connect(factory, "setup", G_CALLBACK(dir_factory_setup), NULL);
	g_signal_connect(factory, "bind", G_CALLBACK(dir_factory_bind), NULL);
	g_signal_connect(factory, "unbind", G_CALLBACK(dir_factory_unbind), NULL);

	column = gtk_column_view_column_new(NULL, factory);
	gtk_column_view_column_set_expand(column, TRUE);
	gtk_column_view_append_column(GTK_COLUMN_VIEW(view), column);
	g_object_unref(column);

	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), view);

	g_object_set_data(G_OBJECT(view), "xmms-handler", handler);
	g_signal_connect(view, "activate", G_CALLBACK(dir_browser_activated),
			 handler);
	g_signal_connect(view, "map", G_CALLBACK(dir_browser_map), tree_model);

	sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(vbox), sep);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);

	ok = gtk_button_new_with_label(_("OK"));
	gtk_box_append(GTK_BOX(bbox), ok);
	g_signal_connect(ok, "clicked", G_CALLBACK(dir_browser_ok_clicked),
			 view);

	cancel = gtk_button_new_with_label(_("Cancel"));
	gtk_box_append(GTK_BOX(bbox), cancel);
	g_signal_connect(cancel, "clicked",
			 G_CALLBACK(dir_browser_cancel_clicked), window);

	gtk_box_append(GTK_BOX(vbox), bbox);
	gtk_window_set_default_widget(GTK_WINDOW(window), ok);

	selected = dir_browser_navigate(tree_model, current_path);
	if (selected)
	{
		DirNode *node = gtk_tree_list_row_get_item(selected);

		g_object_set_data_full(G_OBJECT(view), "xmms-selected-path",
				       g_strdup(node->path), g_free);
		gtk_selection_model_select_item(
			gtk_column_view_get_model(GTK_COLUMN_VIEW(view)),
			gtk_tree_list_row_get_position(selected), TRUE);

		g_object_unref(node);
		g_object_unref(selected);
	}

	return window;
}
