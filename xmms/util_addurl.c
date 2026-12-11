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
#include "util_addurl.h"

#include <string.h>
#include <strings.h>

#include "xmms.h"

static gint util_find_compare_func(gconstpointer a, gconstpointer b)
{
	return strcasecmp(a, b);
}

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
	gtk_window_set_default_size(GTK_WINDOW(win), 400, -1);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(win), vbox);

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

	gtk_window_set_default_widget(GTK_WINDOW(win), ok);
	return win;
}
