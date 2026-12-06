/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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

void xmms_drop_dest_set(GtkWidget *widget, GCallback drop_cb)
{
	GtkDropTarget *target;
	/* GDK_TYPE_FILE_LIST expands to gdk_file_list_get_type() under
	 * GTK4, so the type list cannot be a file-scope constant; as an
	 * automatic it is initialised at runtime. */
	GType drop_types[XMMS_DROP_N_GTYPES] = { GDK_TYPE_FILE_LIST,
						G_TYPE_STRING };

	target = gtk_drop_target_new(G_TYPE_INVALID,
				     GDK_ACTION_COPY | GDK_ACTION_MOVE);
	gtk_drop_target_set_gtypes(target, drop_types,
				   XMMS_DROP_N_GTYPES);
	g_signal_connect(target, "drop", drop_cb, NULL);
	gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(target));
}

gchar *xmms_drop_text(const GValue *value)
{
	if (G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST))
	{
		GSList *node, *files;
		GString *text;

		files = gdk_file_list_get_files(g_value_get_object(value));
		if (!files)
			return NULL;

		text = g_string_new(NULL);
		for (node = files; node; node = g_slist_next(node))
		{
			gchar *uri = g_file_get_uri(node->data);

			if (!uri)
				continue;
			if (text->len)
				g_string_append_c(text, '\n');
			g_string_append(text, uri);
			g_free(uri);
		}
		g_slist_free(files);
		return g_string_free(text, FALSE);
	}
	if (G_VALUE_HOLDS(value, G_TYPE_STRING))
	{
		const gchar *text = g_value_get_string(value);

		return (text && *text) ? g_strdup(text) : NULL;
	}
	return NULL;
}
