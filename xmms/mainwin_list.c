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

void mainwin_list_entry_free(gpointer data)
{
	MainwinListEntry *entry = data;

	g_free((gchar *) entry->queue);
	g_free((gchar *) entry->title);
	g_free(entry);
}

gint mainwin_list_row_pos(GtkListBoxRow * row)
{
	if (!row)
		return -1;
	return GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row),
						 "xmms-list-pos")) - 1;
}

GtkListBoxRow *mainwin_list_row_new(const gchar * queue,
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

GtkScrolledWindow *mainwin_list_scrolled(GtkListBox * list)
{
	GtkWidget *ancestor;

	ancestor = gtk_widget_get_ancestor(GTK_WIDGET(list),
					   GTK_TYPE_SCROLLED_WINDOW);
	return ancestor ? GTK_SCROLLED_WINDOW(ancestor) : NULL;
}

void mainwin_list_scroll_into_view(GtkListBox * list)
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

void mainwin_list_move_selection(GtkListBox * list, gint step)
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

gint mainwin_list_entry_compare(gconstpointer a, gconstpointer b)
{
	const MainwinListEntry *ea = *(const MainwinListEntry * const *) a;
	const MainwinListEntry *eb = *(const MainwinListEntry * const *) b;

	return strcmp(ea->title, eb->title);
}
